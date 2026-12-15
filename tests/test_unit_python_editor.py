"""The one Python editor: `docling_pdf.PdfEditor`, the native editor plus the
source forms, `open`, `write`, the Pillow import, `encrypt`'s `allow_*` names
and the "#rrggbb" colours (plan step 5c part 2, L184 (2), L219)."""

import copy
import io
import json
import pickle
import time

import pytest

import docling_pdf as dp
from docling_pdf import PdfEditor


def make_pdf(texts, *, password=None) -> bytes:
    with PdfEditor() as editor:
        for page_no, text in enumerate(texts, start=1):
            editor.insert_blank_page(page_no, width=200 + page_no, height=300)
            editor.draw_text(page_no, text=text, x=20, y=150)
        if password is not None:
            editor.encrypt(user_password=password)
        return bytes(editor.to_bytes())


THREE = make_pdf(["alpha", "beta", "gamma"])
SECRET = make_pdf(["hidden"], password="pw")


def texts(editor) -> list[str]:
    return [editor.page(n).text() for n in range(1, editor.page_count() + 1)]


def test_editor_opens_every_source_form(tmp_path):
    path = tmp_path / "three.pdf"
    path.write_bytes(THREE)
    stream = io.BytesIO(THREE)
    stream.seek(0, io.SEEK_END)  # read from the start, wherever it stands
    with PdfEditor(THREE) as first:
        forms = [
            str(path),
            path,
            THREE,
            bytearray(THREE),
            memoryview(THREE),
            stream,
            dp.Source.from_bytes(THREE),
            first,
        ]
        for source in forms:
            with PdfEditor(source) as editor:
                assert texts(editor) == ["alpha", "beta", "gamma"], type(source)
        with PdfEditor(source=first.source()) as editor:  # live bug 1: a Source
            assert editor.page_count() == 3
    assert not stream.closed
    with pytest.raises(TypeError):
        PdfEditor(42)


def test_editor_passwords_go_with_the_non_source_forms(tmp_path):
    with PdfEditor(SECRET, password="pw") as editor:
        assert texts(editor) == ["hidden"]
    with PdfEditor(dp.Source.from_bytes(SECRET, "pw")) as editor:
        assert texts(editor) == ["hidden"]
    with pytest.raises(dp.PasswordError):
        PdfEditor(SECRET)
    with pytest.raises(ValueError, match="own password"):
        PdfEditor(dp.Source.from_bytes(SECRET, "pw"), password="pw")


def test_append_takes_every_source_form(tmp_path):
    path = tmp_path / "three.pdf"
    path.write_bytes(THREE)
    with PdfEditor(THREE) as other, PdfEditor() as editor:
        editor.append(path, [3])
        editor.append(THREE, page_nos=[2])
        editor.append(io.BytesIO(THREE), [1])
        editor.append(dp.Source.from_bytes(THREE), [3])  # live bug 1: a Source
        editor.append(other, [2], before_page_no=1)
        editor.append(SECRET, password="pw")
        assert texts(editor) == ["beta", "gamma", "beta", "alpha", "gamma", "hidden"]


def test_editor_refuses_copies():
    # copy.copy(editor).close() used to close the original
    with PdfEditor(THREE) as editor:
        for copier in (copy.copy, copy.deepcopy, pickle.dumps):
            with pytest.raises(TypeError):
                copier(editor)
        assert not editor.is_closed and editor.page_count() == 3
        view = editor.get_page(page_no=1)
        other = copy.copy(view)
        view.close()
        assert view.is_closed and not other.is_closed and other.page_no == 1
        with pytest.raises(dp.ClosedError):
            view.page_no
    # a copied view keeps its editor's document after the editor closed
    assert editor.is_closed and other.page_no == 1


def test_page_numbers_are_positional_and_one_based():
    with PdfEditor(THREE) as editor:
        assert editor.get_page(1).page_no == 1
        editor.rotate_page(1, angle=90)
        editor.set_page_rotation(2, angle=180)
        editor.set_page_label(1, 3, style=dp.PageLabelStyle.roman_lower)
        editor.move_page(3, 1)
        assert texts(editor) == ["gamma", "alpha", "beta"]
        assert [editor.get_page(n).rotation for n in (1, 2, 3)] == [0, 90, 180]
        assert editor.add_table_of_contents(1) == []  # no outline in THREE
        assert dp._native.PdfEditor.add_table_of_contents(editor, 1) == []
        assert editor.add_table_of_contents(before_page_no=1) == []
        editor.remove_page(page_no=1)  # keywords still work
        assert editor.page_count() == 2
        for call in (
            lambda: editor.get_page(0),
            lambda: editor.rotate_page(0, angle=90),
        ):
            with pytest.raises(dp.InvalidArgumentError):
                call()
        with pytest.raises(TypeError):
            editor.set_page_label(1, 3, "/r")  # the style stays keyword-only


def test_the_obvious_arguments_are_positional(tmp_path):
    """IPY2 (L244): the one or two obvious arguments go by position too."""
    path = tmp_path / "out.pdf"
    with PdfEditor(THREE) as editor:
        editor.rotate_page(1, 90)
        editor.set_page_rotation(2, 180)
        assert [editor.get_page(n).rotation for n in (1, 2)] == [90, 180]
        editor.add_attachment("a.txt", b"data")
        assert editor.get_attachment("a.txt") == b"data"
        assert editor.remove_attachment("a.txt")
        editor.add_js("app.alert('hi');")
        editor.set_page_layout(dp.PageLayout.two_column_left)
        editor.set_page_mode(dp.PageMode.use_outlines)
        editor.add_metadata({"/Subject": "s"})
        editor.set_xmp_metadata(None)
        editor.set_viewer_preferences({"/HideToolbar": True})
        editor.add_annotation(1, {"/Subtype": "/Text", "/Rect": [0, 0, 9, 9]})
        assert editor.remove_annotations("/Text") == 1
        editor.add_text_field(1, name="f", rect=(20, 250, 180, 270))
        assert editor.update_form_field_values({"f": "v"}) == 1
        editor.remove_form_field("f")
        editor.add_page(editor.get_page(1))
        editor.remove_outline_item(editor.add_outline_item(title="x", page_no=1))
        assert json.loads(editor.get_object(1))
        editor.encrypt("pw", "owner")
        dp._native.PdfEditor.encrypt(editor, "pw", "owner")
        editor.write_to_path(path)
    with PdfEditor(path, password="pw") as editor:
        assert editor.page_count() == 4


def test_rect_inputs_take_a_rect():
    """IPY1 (L244): a Rect goes wherever the editor takes a rect."""

    def rects(editor) -> list[list[float]]:
        return [a["/Rect"] for a in json.loads(editor.get_page(1).annotations)]

    with PdfEditor(THREE) as editor:
        editor.set_page_box(1, box=dp.PageBox.crop, bounds=dp.Rect(10, 20, 150, 250))
        editor.set_page_box(2, box=dp.PageBox.crop, bounds=editor.get_page(1).cropbox)
        box = editor.get_page(2).cropbox
        assert (box.x0, box.y0, box.x1, box.y1) == (10, 20, 150, 250)
        user = dp.Rect(10, 40, 60, 60)
        editor.add_link(1, rect=user, target_page_no=2)
        editor.add_uri(1, uri="https://example.org", rect=user)
        assert rects(editor) == [[10, 40, 60, 60]] * 2
        assert editor.remove_links() == 2
        editor.add_text_field(1, name="t", rect=user)
        editor.add_checkbox(1, name="c", rect=user)
        editor.add_choice_field(1, name="ch", rect=user, options=["a"])
        editor.add_radio_group(
            1, name="r", buttons={"on": user, "off": (70, 40, 90, 60)}
        )
        editor.add_signature_field(1, name="s", rect=user)
        editor.update_form_field(name="t", rect=dp.Rect(0, 0, 50, 20))
        assert rects(editor) == [[0, 0, 50, 20]] + [[10, 40, 60, 60]] * 3 + [
            [70, 40, 90, 60],
            [10, 40, 60, 60],
        ]


def test_write_to_a_path_and_to_a_stream(tmp_path):
    class Trickle(io.BytesIO):
        def write(self, data):  # one byte per call
            return super().write(bytes(data[:1]))

    class Broken(io.BytesIO):
        def write(self, data):
            return 0

    with PdfEditor(THREE) as editor:
        editor.rotate_page(1, angle=90)
        editor.write(tmp_path / "out.pdf")
        stream = Trickle()
        editor.write(stream)
        assert not stream.closed
        assert stream.getvalue() == (tmp_path / "out.pdf").read_bytes()
        with pytest.raises(dp.WriteError) as caught:
            editor.write(Broken())
        assert caught.value.category is dp.ErrorCategory.write
        with pytest.raises(TypeError):
            editor.write(42)
    with PdfEditor(tmp_path / "out.pdf") as written:
        assert written.get_page(1).rotation == 90


def test_images_become_pages():
    image = pytest.importorskip("PIL.Image")
    picture = image.new("RGB", (40, 20), (255, 0, 0))
    with PdfEditor.from_images([picture, picture], margin=5) as editor:
        assert isinstance(editor, PdfEditor) and editor.page_count() == 2
        box = editor.get_page(1).mediabox
        assert (box.x1 - box.x0, box.y1 - box.y0) == (50, 30)
        views = editor.add_image(
            picture, before_page_no=1, page_size=dp.PageSizeName.a4
        )
        assert [view.page_no for view in views] == [1]
        with pytest.raises(TypeError):
            editor.add_image(picture, page_size="no such size")


def test_open_replaces_the_document_with_the_editor_options():
    with PdfEditor(THREE, read_only=True) as editor:
        view = editor.get_page(1)
        editor.open(SECRET, password="pw")
        assert texts(editor) == ["hidden"]
        with pytest.raises(dp.InvalidEditError):
            editor.rotate_page(1, angle=90)  # still read-only
        assert view.page_no == 1  # a view of the previous document
        with pytest.raises(dp.PasswordError):
            editor.open(SECRET)
        assert texts(editor) == ["hidden"]


def test_encrypt_takes_the_allow_names_or_the_permission_bits():
    from docling_pdf.compat.pypdf import PdfReader

    with PdfEditor(THREE) as editor:
        editor.encrypt(user_password="pw", allow_print="low", allow_modify=False)
        with PdfReader(editor.source()) as reader:
            granted = reader.permissions
        assert granted["print"] and not granted["print_high_quality"]
        assert not granted["modify"] and granted["extract"]
        with PdfReader(editor.source()) as reader:
            assert reader.encryption["permissions"] & 0xF3C == 0xF3C - 0x808
        editor.encrypt(user_password="pw", permissions=0x4)
        with PdfReader(editor.source()) as reader:
            assert not reader.permissions["modify"]
        with pytest.raises(ValueError, match="not both"):
            editor.encrypt(user_password="pw", permissions=0x4, allow_extract=False)
        with pytest.raises(ValueError, match="allow_print"):
            editor.encrypt(user_password="pw", allow_print="high")


def test_colours_take_the_hex_form():
    with PdfEditor(THREE) as editor:
        editor.draw_text(1, text="red", x=20, y=50, color="#ff0000")
        item = editor.add_outline_item(title="green", page_no=1, color="#00ff00")
        assert json.loads(editor.get_object(object_id=item))["/C"] == [0, 1, 0]
        editor.update_outline_item(item_id=item, color="#0000ff")
        assert json.loads(editor.get_object(object_id=item))["/C"] == [0, 0, 1]
        with pytest.raises(ValueError, match="rrggbb"):
            editor.draw_text(1, text="x", x=1, y=1, color="#fff")


def test_links_and_text_field_conveniences():
    with PdfEditor(THREE) as editor:
        editor.add_uri(1, uri="https://example.org", rect=(10, 10, 60, 30))
        editor.add_link(1, rect=(10, 40, 60, 60), target_page_no=2)
        link = json.loads(editor.get_page(1).annotations)[0]
        assert link["/A"]["/URI"] == "https://example.org"
        assert link["/Border"] == [0, 0, 0]
        assert editor.remove_links() == 2
        assert json.loads(editor.get_page(1).annotations) == []
        assert editor.get_form_text_fields() == {}
        editor.add_text_field(1, name="name", rect=(20, 250, 180, 270), value="Ada")
        editor.add_checkbox(1, name="agree", rect=(20, 200, 40, 220))
        assert editor.get_form_text_fields() == {"name": "Ada"}


def test_unencrypted_output_is_reproducible():
    # B127: the trailer /ID is a digest of the content, so the same edit a second later gives the same bytes
    def edit() -> bytes:
        with PdfEditor(THREE) as editor:
            editor.remove_page(2)
            return bytes(editor.to_bytes())

    first = edit()
    time.sleep(1.1)  # qpdf's clock-based /ID changes each second
    assert edit() == first and b"/ID [" in first
