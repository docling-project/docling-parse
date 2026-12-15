"""Single-page rendering uses the current editor state and one-based page numbers."""

import gc

import pytest

import docling_pdf as dp
from docling_pdf import PdfEditor
from tests import editor_reads as er
from tests.pdf_builder import (
    build_pdf,
    simple_page_objects,
    simple_page_pdf,
    stream_object,
)
from tests.test_unit_pdf_editor import BLUE, RED, THREE, WHITE, color_at, rendered


def test_render_page_uses_one_based_page_numbers():
    with PdfEditor(source=THREE) as editor:
        assert er.rendered_page(editor, 1, 2.0).size == (400, 600)
        assert er.rendered_page(editor, 3).size == (220, 300)
        assert editor.is_modified is False
        with pytest.raises(dp.Error):
            er.rendered_page(editor, 4)


def _native_pixel(image: dp.Image, x: int, y: int) -> tuple[int, ...]:
    start = (y * image.width + x) * 4
    return tuple(image.pixels.tobytes()[start : start + 4])


def test_render_page_includes_unsaved_changes_and_owns_its_pixels():
    source = simple_page_pdf("1 0 0 rg 20 20 40 40 re f")
    with PdfEditor(source=source) as editor:
        page = editor.page(1, True)
        before = page.render(1.0)  # the native image, read again after the close
        assert _native_pixel(before, 30, 170) == (255, 0, 0, 255)
        pixels = before.pixels  # a view of the native buffer
        editor.rotate_page(page_no=1, angle=90)
        after = er.rendered_page(editor, 1)
        assert after.getpixel((30, 30)) == (255, 0, 0, 255)
        assert after.getpixel((30, 170)) == (255, 255, 255, 255)
    assert editor.is_closed
    del editor, page
    gc.collect()
    assert (before.width, before.height) == (200, 200)
    assert _native_pixel(before, 30, 170) == (255, 0, 0, 255)
    assert _native_pixel(before, 30, 30) == (255, 255, 255, 255)
    assert pixels.tobytes() == before.pixels.tobytes()


def test_render_form_clips_to_bbox_in_transformed_form_space():
    source = simple_page_pdf(
        "q 1 0 0 1 10 20 cm /Fm Do Q 1 0 0 rg 125 130 20 20 re f",
        resources="/XObject << /Fm 5 0 R >>",
        extra_objects=[
            stream_object(
                "/Type /XObject /Subtype /Form /BBox [10 10 50 50] "
                "/Matrix [1 0 0 1 40 25]",
                b"0 0 1 rg 0 0 200 200 re f",
            )
        ],
    )
    with PdfEditor(source=source) as editor:
        image = er.rendered_page(editor, 1).convert("RGB")
    for result in (image, rendered(source)):
        assert color_at(result, 62, 62) == BLUE
        assert color_at(result, 55, 62) == WHITE
        assert color_at(result, 105, 62) == WHITE
        assert color_at(result, 62, 50) == WHITE
        assert color_at(result, 130, 135) == RED


def test_render_annotation_uses_its_image_resources_and_paint_order():
    image_dictionary = (
        "/Type /XObject /Subtype /Image /Width 1 /Height 1 "
        "/ColorSpace /DeviceRGB /BitsPerComponent 8"
    )
    objects = simple_page_objects(
        "",
        resources="/XObject << /Im0 8 0 R >>",
        extra_objects=[
            "<< /Type /Annot /Subtype /Stamp /Rect [40 50 120 110] /AP << /N 6 0 R >> >>",
            stream_object(
                "/Type /XObject /Subtype /Form /BBox [0 0 20 20] "
                "/Resources << /XObject << /Im0 7 0 R >> >>",
                b"q 20 0 0 20 0 0 cm /Im0 Do Q 1 0 0 rg 10 0 10 20 re f",
            ),
            stream_object(image_dictionary, bytes(BLUE)),
            stream_object(image_dictionary, bytes(RED)),
        ],
    )
    objects[2] = objects[2].replace(
        "/Contents 4 0 R", "/Contents 4 0 R /Annots [5 0 R]"
    )
    source = build_pdf(objects)

    with PdfEditor(source=source) as editor:
        image = er.rendered_page(editor, 1).convert("RGB")
    for result in (image, rendered(source)):
        assert color_at(result, 60, 75) == BLUE
        assert color_at(result, 100, 75) == RED
        assert color_at(result, 35, 75) == WHITE


@pytest.mark.parametrize("page_no", [0, -1])
def test_render_page_rejects_invalid_page_numbers(page_no):
    with PdfEditor(source=THREE) as editor, pytest.raises(dp.InvalidArgumentError):
        er.rendered_page(editor, page_no)


@pytest.mark.parametrize("scale", [0, -1, float("inf"), float("nan")])
def test_render_page_rejects_invalid_scales(scale):
    with PdfEditor(source=THREE) as editor, pytest.raises(dp.InvalidArgumentError):
        er.rendered_page(editor, 1, scale)
