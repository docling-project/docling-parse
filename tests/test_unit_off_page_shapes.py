# SPDX-License-Identifier: MIT

"""Drop disjoint shapes without clipping or reordering visible geometry."""

import docling_pdf as dp
from tests.pdf_builder import build_pdf, content_stream, parse_results

_INSIDE = "100 120 m 140 120 l S"
_ABOVE_CROP = "100 260 m 140 260 l S"
_ABOVE_MEDIA = "100 320 m 140 320 l S"
_FULL_BLEED = "40 30 320 220 re f"
_EDGE_RULE = "50 80 m 50 110 l S"


def _shape_bounds(
    ops: str, boundary_type: dp.PageBoundary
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
    shapes = parse_results(pdf, page_boundary=boundary_type)[1].page.shapes()
    return [
        (min(x), min(y), max(x), max(y))
        for x, y in zip(
            (v.tolist() for v in shapes.x()), (v.tolist() for v in shapes.y())
        )
    ]


def test_crop_box_drops_disjoint_shapes_and_preserves_order_and_coordinates():
    # All four corners of the full-bleed rectangle are outside the crop box.
    # The overlap still matters, and even a zero-width rule on the edge stays.
    assert _shape_bounds(
        "\n".join([_ABOVE_CROP, _INSIDE, _ABOVE_MEDIA, _FULL_BLEED, _EDGE_RULE]),
        dp.PageBoundary.crop,
    ) == [(50, 80, 90, 80), (-10, -10, 310, 210), (0, 40, 0, 70)]


def test_media_box_keeps_shapes_outside_only_the_crop_box():
    assert _shape_bounds(
        "\n".join([_ABOVE_MEDIA, _ABOVE_CROP]), dp.PageBoundary.media
    ) == [(100, 260, 140, 260)]
