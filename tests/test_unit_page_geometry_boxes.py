#!/usr/bin/env python
"""The page geometry reports the page's own /BleedBox, /TrimBox and /ArtBox.

Each of the three boxes defaults to the crop box only when the page does not
declare it (ISO 32000-1, 14.11.2). A page that does declare them must report
its own values in `Page.geometry`, in the page frame (5c part 2, L197): less the crop
box's origin, which `to_user_space` adds back.
"""

import docling_pdf as dp
from tests.pdf_builder import build_pdf, content_stream, parse_results

MEDIA_BOX = (0.0, 0.0, 300.0, 400.0)
CROP_BOX = (10.0, 10.0, 290.0, 390.0)
BLEED_BOX = (15.0, 15.0, 285.0, 385.0)
TRIM_BOX = (20.0, 20.0, 280.0, 380.0)
ART_BOX = (30.0, 40.0, 270.0, 360.0)


def _pdf_array(box: tuple[float, float, float, float]) -> str:
    return "[" + " ".join(f"{v:g}" for v in box) + "]"


def _page_pdf(*, with_print_boxes: bool) -> bytes:
    boxes = f"/MediaBox {_pdf_array(MEDIA_BOX)} /CropBox {_pdf_array(CROP_BOX)}"
    if with_print_boxes:
        boxes += (
            f" /BleedBox {_pdf_array(BLEED_BOX)}"
            f" /TrimBox {_pdf_array(TRIM_BOX)}"
            f" /ArtBox {_pdf_array(ART_BOX)}"
        )
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            f"<< /Type /Page /Parent 2 0 R {boxes} /Contents 4 0 R >>",
            content_stream("0 0 1 rg 50 50 100 100 re f"),
        ]
    )


def _box(bbox) -> tuple[float, float, float, float]:
    return (bbox.x0, bbox.y0, bbox.x1, bbox.y1)


def _frame(box: tuple[float, float, float, float]) -> tuple[float, float, float, float]:
    """A stored box in the page frame of a crop-box decode (/Rotate 0)."""
    return (
        box[0] - CROP_BOX[0],
        box[1] - CROP_BOX[1],
        box[2] - CROP_BOX[0],
        box[3] - CROP_BOX[1],
    )


def _parse_threaded(pdf_bytes: bytes) -> dp.Page:
    results = list(parse_results(pdf_bytes).values())
    assert len(results) == 1 and results[0]
    return results[0].page


def test_declared_print_boxes_are_reported():
    page = _parse_threaded(_page_pdf(with_print_boxes=True))
    dimension = page.geometry

    assert _box(dimension.media) == _frame(MEDIA_BOX)
    assert _box(dimension.crop) == (0.0, 0.0, 280.0, 380.0)
    assert _box(dimension.bleed) == _frame(BLEED_BOX)
    assert _box(dimension.trim) == _frame(TRIM_BOX)
    assert _box(dimension.art) == _frame(ART_BOX)
    assert _box(page.to_user_space(dimension.art)) == ART_BOX


def test_declared_print_boxes_are_reported_by_threaded_parser():
    dimension = _parse_threaded(_page_pdf(with_print_boxes=True)).geometry

    assert _box(dimension.bleed) == _frame(BLEED_BOX)
    assert _box(dimension.trim) == _frame(TRIM_BOX)
    assert _box(dimension.art) == _frame(ART_BOX)


def test_missing_print_boxes_default_to_crop_box():
    dimension = _parse_threaded(_page_pdf(with_print_boxes=False)).geometry

    assert _box(dimension.crop) == _frame(CROP_BOX)
    assert _box(dimension.bleed) == _frame(CROP_BOX)
    assert _box(dimension.trim) == _frame(CROP_BOX)
    assert _box(dimension.art) == _frame(CROP_BOX)
