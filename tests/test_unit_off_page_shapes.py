# SPDX-License-Identifier: MIT

"""Drop disjoint shapes without clipping or reordering visible geometry."""

from io import BytesIO

from docling_core.types.doc.page import PdfPageBoundaryType

from docling_parse.pdf_parser import DoclingPdfParser
from tests.pdf_builder import build_pdf, content_stream

_INSIDE = "100 120 m 140 120 l S"
_ABOVE_CROP = "100 260 m 140 260 l S"
_ABOVE_MEDIA = "100 320 m 140 320 l S"
_FULL_BLEED = "40 30 320 220 re f"
_EDGE_RULE = "50 80 m 50 110 l S"


def _shape_bounds(
    ops: str, boundary_type: PdfPageBoundaryType
) -> list[tuple[float, float, float, float]]:
    pdf = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 400 300]"
            " /CropBox [50 40 350 240] /Contents 4 0 R >>",
            content_stream(ops),
        ]
    )
    parser = DoclingPdfParser(loglevel="fatal")
    doc = parser.load(BytesIO(pdf), boundary_type=boundary_type)
    try:
        bounds = []
        for shape in doc.get_page(1).shapes:
            x, y = zip(*shape.points)
            bounds.append((min(x), min(y), max(x), max(y)))
        return bounds
    finally:
        doc.unload()


def test_crop_box_drops_disjoint_shapes_and_preserves_order_and_coordinates():
    # All four corners of the full-bleed rectangle are outside the crop box.
    # The overlap still matters, and even a zero-width rule on the edge stays.
    assert _shape_bounds(
        "\n".join([_ABOVE_CROP, _INSIDE, _ABOVE_MEDIA, _FULL_BLEED, _EDGE_RULE]),
        PdfPageBoundaryType.CROP_BOX,
    ) == [(50, 80, 90, 80), (-10, -10, 310, 210), (0, 40, 0, 70)]


def test_media_box_keeps_shapes_outside_only_the_crop_box():
    assert _shape_bounds(
        "\n".join([_ABOVE_MEDIA, _ABOVE_CROP]), PdfPageBoundaryType.MEDIA_BOX
    ) == [(100, 260, 140, 260)]
