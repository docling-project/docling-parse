"""docling_pdf._native.PdfEditor: what the Python editor's tests and the editor rows cannot show.

The rows of tests/conformance/editor.tsv and editor4f.tsv run in test_unit_native_conformance.py; the
compat and Python-editor behaviour is tested in test_unit_pdf_compat.py and test_unit_pdf_editor.py.
The tests here check the native editor directly: an overlay reading its source's unsaved edits,
str against bytes passwords, dict input, os.PathLike, and the lifetime rules.
"""

import gc
import json
from pathlib import Path

import pytest

from docling_pdf import _native as dp
from tests.pdf_builder import simple_page_pdf
from tests.test_unit_pdf_editor import BLUE, THREE, WHITE, color_at, rendered

CONFORMANCE = Path(__file__).parent / "conformance"

dp.set_log_level(dp.LogLevel.fatal)


def editor(data: bytes, **options: bool) -> dp.PdfEditor:
    return dp.PdfEditor(source=dp.Source.from_bytes(data), **options)


def box(r: dp.Rect) -> tuple[float, float, float, float]:
    return (r.x0, r.y0, r.x1, r.y1)


def test_overlay_clips_to_the_unsaved_crop_box_of_its_source():
    stamp = editor(simple_page_pdf("0 0 1 rg 0 0 200 200 re f"))
    stamp.set_page_box(page_no=1, box=dp.PageBox.crop, bounds=(60, 60, 150, 150))
    stamp.set_page_box(page_no=1, box=dp.PageBox.trim, bounds=(100, 100, 125, 125))
    ed = editor(simple_page_pdf(""))
    # the view reads the stamp's current, edited document, not its saved bytes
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


# ---- add_annotation -------------------------------------------------------------


def test_add_annotation_returns_the_annotation():
    ed = editor(THREE)
    note = {"/Subtype": "/Text", "/Rect": [50, 200, 70, 220], "/Contents": "Nöte ✓"}
    created = json.loads(ed.add_annotation(page_no=2, annotation=note))
    # "index": its position in /Annots (5c part 2)
    assert created == {**note, "/Type": "/Annot", "index": 0}
    assert json.loads(ed.get_page(page_no=2).annotations) == [created]
    with editor(ed.to_bytes().tobytes()) as again:
        assert json.loads(again.get_page(page_no=2).annotations) == [created]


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
