"""docling_pdf._native.PdfEditor (steps 4e.3, 4f.4): the tests ported from the legacy editor and the
compat module (plan §14 4e exit), the lifetime rules and close() racing a call.

The rows of tests/conformance/editor.tsv run in test_unit_native_conformance.py. The ported
tests sit next to their legacy originals, which stay as they are until 4f moves the legacy
class (L99 Q23):

- F1 strict open: test_unit_pdf_compat.py test_strict_reader_rejects_repaired_input;
- F3 overlay expand and crop: test_writer_merge_expands_transformed_media_box,
  test_writer_merge_clips_to_transformed_crop_box;
- F4 remove without detaching: test_remove_page_clean_controls_stray_references;
- raw objects and is_modified: test_unit_pdf_editor.py test_editor_shows_raw_objects,
  test_bookmark_style_and_position (4f.4: built and read by the native editor),
  test_editor_reads_until_first_change;
- F5 (4f.4) add_annotation returns the annotation: the compat writer's add_annotation
  (_compat.py, report_annotation), with test_unit_pdf_editor.py test_add_read_and_remove_annotations
  and test_add_annotation_validates_its_input.

F2 (append under a new bookmark), F6 (preserve_page_labels) and F7 (read_only) have no legacy
test; editor.tsv's rows check them. editor4f.tsv's rows run in test_unit_native_conformance.py; the
4f.4 tests below check what a row cannot: str against bytes passwords, dict input, os.PathLike.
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
    stamp.set_page_box(page_no=1, box=dp.PageBox.crop, bounds=(60, 60, 150, 150))
    stamp.set_page_box(page_no=1, box=dp.PageBox.trim, bounds=(100, 100, 125, 125))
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


def test_bookmark_style_and_position():
    # 4f.4: the native editor builds the bookmarks too (typed specs, L111); no "#rrggbb" colour
    document = editor(THREE)
    item = document.add_outline_item(
        title="Styled",
        page_no=2,
        color=(1, 0, 0),
        bold=True,
        italic=True,
        top=200,
        zoom=2,
    )
    document.add_outline_item(title="Child", page_no=3, parent=item)
    document.update_outline_item(item_id=item, is_open=False)

    with editor(document.to_bytes().tobytes()) as ed:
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
    with editor(document.to_bytes().tobytes()) as ed:
        raw = json.loads(ed.get_object(object_id=ed.info().outline()[0].object))
        assert "/C" not in raw
        assert "/F" not in raw

    with pytest.raises(dp.InvalidArgumentError):  # legacy: ValueError
        document.add_outline_item(title="both", page_no=1, url="https://example.org")
    with pytest.raises(dp.InvalidArgumentError):
        document.add_outline_item(title="position without page", page_no=None, top=10)
    with pytest.raises(dp.InvalidArgumentError):
        document.add_outline_item(title="bad color", page_no=1, color=(2, 0, 0))


def test_editor_reads_until_first_change():
    with editor(THREE) as ed:
        assert ed.is_modified is False
        assert ed.page(1).text() == "alpha"
        assert ed.is_modified is False

        ed.rotate_page(page_no=1, angle=90)
        assert ed.is_modified is True
        assert ed.page(1).text() == "alpha"


# ---- F5 (the compat writer's add_annotation; test_unit_pdf_editor.py) ------------


def test_add_annotation_returns_the_annotation():
    ed = editor(THREE)
    note = {"/Subtype": "/Text", "/Rect": [50, 200, 70, 220], "/Contents": "Nöte ✓"}
    created = json.loads(ed.add_annotation(page_no=2, annotation=note))
    # "index": its position in /Annots (5c part 2)
    assert created == {**note, "/Type": "/Annot", "index": 0}
    assert json.loads(ed.get_page(page_no=2).annotations) == [created]
    with editor(ed.to_bytes().tobytes()) as again:
        assert json.loads(again.get_page(page_no=2).annotations) == [created]


def test_add_annotation_validates_its_input():
    ed = editor(THREE)
    with pytest.raises(dp.InvalidEditError):  # legacy: PdfEditError
        ed.add_annotation(page_no=1, annotation={"/Rect": [0, 0, 10, 10]})
    with pytest.raises(dp.InvalidEditError):
        ed.add_annotation(page_no=1, annotation={"/Subtype": "/Text"})
    with pytest.raises(dp.InvalidArgumentError):  # legacy: IndexError
        ed.add_annotation(
            page_no=8, annotation={"/Subtype": "/Text", "/Rect": [0, 0, 1, 1]}
        )
    with pytest.raises(TypeError):  # json.dumps, as legacy's _pdf_syntax
        ed.add_annotation(
            page_no=1, annotation={"/Subtype": "/Text", "/Rect": object()}
        )
    with pytest.raises(dp.InvalidArgumentError):  # legacy: ValueError
        ed.add_annotation(
            page_no=1,
            annotation={"/Subtype": "/Text", "/Rect": [0, 0, 1, float("nan")]},
        )
    assert json.loads(ed.get_page(page_no=1).annotations) == []


# ---- what a row cannot express (4f.4) ------------------------------------------


def test_str_and_bytes_passwords():
    # a str is text, prepared for the revision; bytes are used as given (spec §4, b3)
    data = (CONFORMANCE / "encrypted.pdf").read_bytes()
    for password in ("secret", b"secret"):
        assert (
            dp.PdfEditor(source=dp.Source.from_bytes(data, password)).page_count() == 1
        )
        assert dp.page_count(dp.Source.from_bytes(data, password)) == 1

    ed = editor(THREE)
    ed.encrypt(
        user_password="ﬁ", owner_password=b"owner"
    )  # U+FB01: SASLprep gives "fi"
    written = ed.to_bytes().tobytes()
    for opens in ("ﬁ", b"fi", "fi", b"owner"):
        assert (
            dp.PdfEditor(source=dp.Source.from_bytes(written, opens)).page_count() == 3
        )
    with pytest.raises(dp.PasswordError):
        dp.PdfEditor(
            source=dp.Source.from_bytes(written, "ﬁ".encode())
        )  # bytes: not prepared
    assert dp.page_count(ed.source()) == 3  # source() carries the user password

    ed = editor(THREE)
    ed.encrypt(user_password=b"\xe9", algorithm=dp.EncryptionAlgorithm.rc4_128)
    written = ed.to_bytes().tobytes()
    assert (
        dp.PdfEditor(source=dp.Source.from_bytes(written, "é")).page_count() == 3
    )  # Latin-1
    assert dp.PdfEditor(source=dp.Source.from_bytes(written, b"\xe9")).page_count() == 3

    with pytest.raises(TypeError):  # neither str nor bytes
        dp.Source.from_bytes(data, 1)
    with pytest.raises(TypeError):
        ed.encrypt(user_password=None)
    with pytest.raises(dp.InvalidArgumentError):  # NUL, refused natively
        ed.encrypt(user_password="a\0b")


def test_xmp_packet_as_str_or_bytes():
    ed = editor(THREE)
    ed.set_xmp_metadata(packet='<?xml encoding="utf-16"?><x/>')
    info = ed.info()
    assert info.xmp.tobytes() == '<?xml encoding="utf-16"?><x/>'.encode("utf-16")
    assert info.xmp_text == '<?xml encoding="utf-16"?><x/>'
    ed.set_xmp_metadata(packet=b"<x>\xff</x>")
    assert ed.info().xmp_text == "<x>\ufffd</x>"
    ed.set_xmp_metadata(packet=None)
    assert ed.info().xmp is None and ed.info().xmp_text is None


def test_dict_input():
    ed = editor(THREE)
    # names, text keys, nesting, tuples and numbers: a dict as today's Python passes it
    ed.set_viewer_preferences(
        preferences={
            "HideToolbar": True,
            "/Direction": "/R2L",
            "/PrintPageRange": (1, 2),
        }
    )
    assert json.loads(ed.info().viewer_preferences) == {
        "/Direction": "/R2L",
        "/HideToolbar": True,
        "/PrintPageRange": [1, 2],
    }
    created = json.loads(
        ed.add_annotation(
            page_no=1,
            annotation={
                "/Subtype": "/Link",
                "/Rect": (1, 2, 3.5, 4),
                "/A": {"/S": "/URI", "/URI": "/not-a-name"},
            },
        )
    )
    assert created["/A"] == {
        "/S": "/URI",
        "/URI": "/not-a-name",
    }  # a text key: a string
    assert created["/Rect"] == [1, 2, 3.5, 4]
    ed.set_viewer_preferences(preferences=None)
    assert ed.info().viewer_preferences is None
    for bad in ('{"/HideToolbar": true}', [("/HideToolbar", True)]):
        with pytest.raises(TypeError):  # a dict only
            ed.set_viewer_preferences(preferences=bad)


def test_typed_updates_tell_none_from_not_given():
    ed = editor(THREE)
    item = ed.add_outline_item(title="A", page_no=2, color=(0, 0, 1))
    ed.update_outline_item(item_id=item, title="B")  # color not given: kept
    assert json.loads(ed.get_object(object_id=item))["/C"] == [0, 0, 1]
    ed.update_outline_item(item_id=item, color=None)  # None: removed
    assert "/C" not in json.loads(ed.get_object(object_id=item))
    with pytest.raises(TypeError):  # None is no title
        ed.update_outline_item(item_id=item, title=None)
    with pytest.raises(TypeError):
        ed.update_outline_item(item_id=item, color=(1, 0))

    ed.add_text_field(page_no=1, name="t", rect=(10, 10, 60, 30), tooltip="tip")
    ed.update_form_field(name="t", read_only=True)  # tooltip not given: kept
    assert json.loads(ed.get_fields())["t"]["alternate_name"] == "tip"
    ed.update_form_field(name="t", tooltip=None)  # None: removed
    assert json.loads(ed.get_fields())["t"]["alternate_name"] == "t"
    ed.add_radio_group(
        page_no=1, name="r", buttons={"b": (1, 1, 5, 5), "a": [6, 1, 10, 5]}
    )
    radio = json.loads(ed.get_fields())["r"]
    assert radio["rects"] == [[1, 1, 5, 5], [6, 1, 10, 5]]  # in the dict's order


def test_write_to_path_takes_a_pathlike(tmp_path):
    ed = editor(THREE)
    ed.encrypt(user_password="user")
    target = tmp_path / "café.pdf"
    ed.write_to_path(path=target)  # os.PathLike
    ed.write_to_path(path=str(target))  # str, replacing it
    assert dp.page_count(dp.Source.from_file(target, "user")) == 3
    assert [p.name for p in tmp_path.iterdir()] == ["café.pdf"]
    with pytest.raises(dp.WriteError):
        ed.write_to_path(path=tmp_path)  # a folder
    with pytest.raises(dp.InvalidArgumentError):
        ed.write_to_path(path="")
    with pytest.raises(TypeError):
        ed.write_to_path(path=None)


def test_images_take_prepared_pictures():
    ed = dp.PdfEditor()
    gray = dp.Picture(
        width=2,
        height=2,
        colorspace=dp.Colorspace.gray,
        data=bytes([0, 255, 255, 0]),
        dpi=(144, 144),
    )
    pages = ed.add_images(pictures=[gray, gray], margin=0)
    assert [p.page_no for p in pages] == [1, 2]
    assert box(pages[0].mediabox) == (0, 0, 1, 1)  # 2 px at 144 dpi: 1 pt
    # a bad second picture adds no page
    with pytest.raises(dp.InvalidEditError):
        ed.add_images(pictures=[gray, dp.Picture(width=1, height=1, data=b"x")])
    with pytest.raises(TypeError):  # Q84: a typed value set
        dp.Picture(width=1, height=1, colorspace="lab", data=b"x")
    assert ed.page_count() == 2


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
        ed.set_page_box(page_no=1, box=dp.PageBox.crop, bounds=(0, 0, 612, 792))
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
