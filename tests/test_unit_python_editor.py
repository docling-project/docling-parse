"""The one Python editor: `docling_pdf.PdfEditor`, the native editor plus the
source forms, `write` and the Pillow import (plan step 5c part 2, L184 (2))."""

import copy
import io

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
    # Live bug 2: copy.copy(editor).close() closed the original.
    with PdfEditor(THREE) as editor:
        for copier in (copy.copy, copy.deepcopy):
            with pytest.raises(TypeError):
                copier(editor)
        assert not editor.is_closed and editor.page_count() == 3


def test_page_numbers_are_positional_and_one_based():
    with PdfEditor(THREE) as editor:
        assert editor.get_page(1).page_no == 1
        editor.rotate_page(1, angle=90)
        editor.set_page_rotation(2, angle=180)
        editor.set_page_label(1, 3, style="/r")
        editor.move_page(3, 1)
        assert texts(editor) == ["gamma", "alpha", "beta"]
        assert [editor.get_page(n).rotation for n in (1, 2, 3)] == [0, 90, 180]
        editor.remove_page(page_no=1)  # keywords still work
        assert editor.page_count() == 2
        for call in (
            lambda: editor.get_page(0),
            lambda: editor.rotate_page(0, angle=90),
        ):
            with pytest.raises(dp.InvalidArgumentError):
                call()
        with pytest.raises(TypeError):
            editor.rotate_page(1, 90)  # only the page number is positional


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
        views = editor.add_image(picture, before_page_no=1, page_size="A4")
        assert [view.page_no for view in views] == [1]
        with pytest.raises(dp.InvalidArgumentError):
            editor.add_image(picture, page_size="no such size")
