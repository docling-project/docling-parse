"""docling_pdf._native.PdfEditor (step 4e.3): the tests ported from the legacy editor and the
compat module (plan §14 4e exit), the lifetime rules and close() racing a call.

The rows of tests/conformance/editor.tsv run in test_unit_native_conformance.py. The ported
tests sit next to their legacy originals, which stay as they are until 4f moves the legacy
class (L99 Q23):

- F1 strict open: test_unit_pdf_compat.py test_strict_reader_rejects_repaired_input;
- F3 overlay expand and crop: test_writer_merge_expands_transformed_media_box,
  test_writer_merge_clips_to_transformed_crop_box;
- F4 remove without detaching: test_remove_page_clean_controls_stray_references;
- raw objects and is_modified: test_unit_pdf_editor.py test_editor_shows_raw_objects,
  test_bookmark_style_and_position (the reads; building the bookmarks is 4f),
  test_editor_reads_until_first_change.

F2 (append under a new bookmark), F6 (preserve_page_labels) and F7 (read_only) have no legacy
test; editor.tsv's rows check them. F5 (add_annotation's result) is 4f (PDF-syntax input, L99 Q24).
"""

import copy
import gc
import json
import pickle
import re
import subprocess
import sys
from io import BytesIO
from pathlib import Path

import pytest

from docling_pdf import _native as dp
from docling_pdf.pdf_editor import PdfEditor as LegacyEditor
from tests.pdf_builder import simple_page_pdf
from tests.test_unit_native_conformance import _slow_pdf
from tests.test_unit_pdf_editor import (
    BLUE,
    BLUE_SQUARE,
    THREE,
    WHITE,
    color_at,
    rendered,
)

CONFORMANCE = Path(__file__).parent / "conformance"

dp.set_log_level(dp.LogLevel.fatal)


def editor(data: bytes, **options: bool) -> dp.PdfEditor:
    return dp.PdfEditor(source=dp.Source.from_bytes(data), **options)


def box(r: dp.Rect) -> tuple[float, float, float, float]:
    return (r.x0, r.y0, r.x1, r.y1)


# ---- F1, F3, F4 (test_unit_pdf_compat.py) ------------------------------------


def test_strict_open_rejects_repaired_input():
    damaged = re.sub(rb"startxref\n[0-9]+", b"startxref\n0", THREE)
    assert editor(damaged).page_count() == 3
    with pytest.raises(dp.DamagedError):
        editor(damaged, strict=True)


def test_overlay_expands_the_media_box():
    base = simple_page_pdf("")
    ed = editor(base)
    stamp = editor(BLUE_SQUARE).get_page(page_no=1)
    ed.overlay_page(
        page_no=1, source_page=stamp, ctm=(0, 1, -1, 0, 100, 80), crop=True, expand=True
    )
    assert box(ed.get_page(page_no=1).mediabox) == (-100, 0, 200, 280)
    assert rendered(ed.to_bytes().tobytes()).size == (300, 280)

    ed = editor(base)
    ed.overlay_page(
        page_no=1, source_page=stamp, ctm=(1, 0, 0, 1, 35, -5), crop=True, expand=True
    )
    assert box(ed.get_page(page_no=1).mediabox) == (0, -5, 235, 200)


def test_overlay_clips_to_the_transformed_crop_box():
    stamp = editor(simple_page_pdf("0 0 1 rg 0 0 200 200 re f"))
    stamp.set_page_box(page_no=1, box="crop", bounds=(60, 60, 150, 150))
    stamp.set_page_box(page_no=1, box="trim", bounds=(100, 100, 125, 125))
    ed = editor(simple_page_pdf(""))
    # the view reads the stamp's current, edited document (4e.2c)
    ed.overlay_page(
        page_no=1,
        source_page=stamp.get_page(page_no=1),
        ctm=(1, 0, 0, 1, 35, -5),
        crop=True,
    )
    image = rendered(ed.to_bytes().tobytes())
    assert color_at(image, 105, 70) == BLUE
    assert color_at(image, 80, 65) == WHITE
    assert color_at(image, 192, 80) == WHITE


@pytest.mark.parametrize("clean", [False, True])
def test_remove_page_clean_controls_stray_references(clean):
    pypdf = pytest.importorskip("pypdf")
    source = pypdf.PdfWriter(clone_from=BytesIO(THREE))
    source.root_object[pypdf.generic.NameObject("/CustomPage")] = source.pages[
        1
    ].indirect_reference
    data = BytesIO()
    source.write(data)
    ed = editor(data.getvalue())
    ed.remove_page(
        page_no=2, clean=clean, detach_references=clean
    )  # as the compat writer
    reader = pypdf.PdfReader(BytesIO(ed.to_bytes().tobytes()))
    target = (
        reader.trailer["/Root"]
        .get("/CustomPage", pypdf.generic.NullObject())
        .get_object()
    )
    if clean:
        assert isinstance(target, pypdf.generic.NullObject)
    else:
        assert target["/Type"] == "/Page"


# ---- raw objects and is_modified (test_unit_pdf_editor.py) -------------------


def test_editor_shows_raw_objects():
    with editor(THREE) as ed:
        trailer = json.loads(ed.trailer)
        assert trailer["/Size"] > 0
        assert "/Root" in trailer

        catalog = json.loads(ed.root_object)
        assert catalog["/Type"] == "/Catalog"
        assert catalog["/Pages"]["/Count"] == 3

        # object 3 of the fixture is its font
        assert json.loads(ed.get_object(object_id=3)) == {
            "/Type": "/Font",
            "/Subtype": "/Type1",
            "/BaseFont": "/Helvetica",
        }

        with pytest.raises(dp.InvalidArgumentError):
            ed.get_object(object_id=9999)
        with pytest.raises(
            dp.InvalidArgumentError
        ):  # legacy: ValueError before the call
            ed.get_object(object_id=0)

        # reading objects is not an edit
        assert ed.is_modified is False


def test_raw_bookmark_style_and_position():
    # Building the bookmarks (add_outline_item, update_outline_item: JSON specs) is 4f; the
    # legacy editor builds them, the new one reads them.
    document = LegacyEditor(source=THREE)
    item = document.add_outline_item(
        title="Styled",
        page_no=2,
        color="#ff0000",
        bold=True,
        italic=True,
        top=200,
        zoom=2,
    )
    document.add_outline_item(title="Child", page_no=3, parent=item)
    document.update_outline_item(item_id=item, is_open=False)

    with editor(document.to_bytes()) as ed:
        outline = ed.info().outline()
        entry = outline[0]
        assert len(outline) == 2 and entry.level == 0
        assert entry.open is False
        assert entry.page == 2

        raw = json.loads(ed.get_object(object_id=entry.object))
        assert raw["/C"] == [1, 0, 0]
        assert raw["/F"] == 3  # italic and bold
        assert raw["/Dest"][1:] == ["/XYZ", None, 200, 2]
        # one child, folded away
        assert raw["/Count"] == -1

    document.update_outline_item(item_id=item, color=None, bold=False, italic=False)
    with editor(document.to_bytes()) as ed:
        raw = json.loads(ed.get_object(object_id=ed.info().outline()[0].object))
        assert "/C" not in raw
        assert "/F" not in raw


def test_editor_reads_until_first_change():
    with editor(THREE) as ed:
        assert ed.is_modified is False
        assert ed.page(1).text() == "alpha"
        assert ed.is_modified is False

        ed.rotate_page(page_no=1, angle=90)
        assert ed.is_modified is True
        assert ed.page(1).text() == "alpha"


@pytest.mark.parametrize("password", [None, "wrong"])
def test_append_password_error_says_whether_a_password_was_given(password):
    # as the legacy append and the native open (4e review finding 1)
    source = dp.Source.from_file(CONFORMANCE / "encrypted.pdf", password)
    with editor(THREE) as ed, pytest.raises(dp.PasswordError) as excinfo:
        ed.append(source=source)
    assert excinfo.value.password_supplied is (password is not None)


# ---- lifetime and copy rules (spec §1.2, §1.9) -------------------------------


@pytest.mark.parametrize("edited", [False, True])
def test_page_info_and_view_outlive_the_editor(edited):
    file = (CONFORMANCE / "slice.pdf").read_bytes()
    ed = editor(file)
    if edited:
        ed.set_page_box(page_no=1, box="crop", bounds=(0, 0, 612, 792))
    page = ed.page(1, renderable=True)
    x0 = page.cells(dp.CellKind.word_cells).r_x0
    pixels = page.render(1.0).pixels.tobytes()
    info = ed.info()
    view = ed.get_page(page_no=2)
    data = ed.source().bytes
    written = ed.to_bytes()

    ed.close()
    with pytest.raises(dp.ClosedError):
        ed.page_count()
    del ed
    gc.collect()  # the wrapper is gone; page, info, view and bytes hold what they need

    assert page.cells(dp.CellKind.word_cells).text() == ["Hello", "world"]
    assert x0[0] == pytest.approx(72.0, abs=0.01)
    assert page.render(1.0).pixels.tobytes() == pixels
    assert info.pdf_version == "1.7" and info.page_label(2) == "2"
    assert (view.page_no, view.rotation) == (2, 90)  # the view retains its editor
    assert box(view.mediabox) == (0, 0, 612, 792)
    assert '"/Subtype"' not in view.annotations  # a page without annotations: []
    assert (data.tobytes() == file) is not edited
    assert dp.page_count(dp.Source.from_bytes(written.tobytes())) == 2


def test_copy_rules():
    ed = editor(THREE)
    view = ed.get_page(page_no=1)
    with pytest.raises(TypeError):
        copy.copy(ed)
    with pytest.raises(TypeError):
        copy.deepcopy(ed)
    with pytest.raises(TypeError):
        pickle.dumps(ed)
    other = copy.copy(view)
    view.close()
    assert view.is_closed and not other.is_closed and other.page_no == 1
    with pytest.raises(dp.ClosedError):
        view.page_no
    with ed:
        pass
    assert ed.is_closed and other.page_no == 1


# ---- close() racing a call (scoping §10 risk 6, 4a.3's guard) ----------------

_CLOSE_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
ed = dp.PdfEditor(source=dp.Source.from_bytes(sys.stdin.buffer.read()))
got = {}
def worker():
    got["page"] = ed.page(1)  # a decode well over a second, without the GIL
    got["done"] = time.monotonic()
helper = threading.Thread(target=worker)
helper.start()
time.sleep(0.3)  # the worker is inside page(1)
asked = time.monotonic()
ed.close()
closed = time.monotonic()
helper.join()
assert asked < got["done"], "page(1) held the GIL"
assert closed >= got["done"], "close() did not wait for the call"
assert ed.is_closed
try:
    ed.page_count()
    raise AssertionError("a call after close()")
except dp.ClosedError:
    pass
assert len(got["page"].cells(dp.CellKind.word_cells)) > 0  # the page outlives the editor
print(f"{closed - asked:.3f}")
"""


def test_close_waits_for_a_call_on_another_thread():
    # Bite: close() without the call mutex releases the editor under the decode: it returns
    # before the call (or the child crashes).
    out = subprocess.run(
        [sys.executable, "-c", _CLOSE_CHILD],
        input=_slow_pdf(),
        check=True,
        timeout=60,
        capture_output=True,
    ).stdout
    assert float(out.split()[-1]) > 0.1  # close() waited for the rest of the decode
