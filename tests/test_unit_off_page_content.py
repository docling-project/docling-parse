#!/usr/bin/env python
"""Cells and images outside the page box are dropped in one pass, and nothing else moves.

`page_item_sanitator<PAGE_DIMENSION>::sanitize` (src/parse/page_item_sanitators/
page_dimension.h) keeps the cells and images inside the page boundary and drops the
rest. Erasing each dropped element in place shifts the vector's tail every time, so a
page that draws k cells outside its box among n cost O(n*k). Some PDF generators draw
every earlier page's content outside the box of each later page, and then a page's
parse took seconds per thousand off-page lines. A single stable compaction pass keeps
the same elements, in the same order, with the same coordinates.

The text is core-14 Helvetica with no font program, so only the geometry is in
question: lines inside a 612 x 792 page, and lines above it at y >= 1000.
"""

import time

import docling_pdf as dp
from tests.pdf_builder import (
    cell_box,
    parse_page,
    simple_page_pdf,
    stream_object,
    visible_image_boxes,
)

HELVETICA = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"
LINE = "the quick brown fox jumps over the lazy dog and runs away"


def _page(visible: int, hidden: int, *, images: str = "", extra=None) -> bytes:
    ops = [
        f"BT /F1 8 Tf 20 {770 - 10 * i} Td ({LINE} {i}) Tj ET" for i in range(visible)
    ]
    ops += [
        f"BT /F1 8 Tf 20 {1000 + 10 * i} Td ({LINE} {i}) Tj ET" for i in range(hidden)
    ]
    ops.append(images)
    return simple_page_pdf(
        "\n".join(ops),
        resources="/Font << /F1 5 0 R >> /XObject << /Im1 6 0 R >>",
        media_box="[0 0 612 792]",
        extra_objects=[HELVETICA, extra or stream_object("", b"")],
    )


def _cells(page, kind) -> list:
    return [(cell.text, cell_box(cell)) for cell in page.cells(kind)]


def test_cells_outside_the_page_are_dropped_and_the_rest_are_unchanged():
    clean = parse_page(_page(40, 0))
    noisy = parse_page(_page(40, 300))

    assert len(clean.cells(dp.CellKind.line_cells)) == 40
    for kind in (
        dp.CellKind.char_cells,
        dp.CellKind.word_cells,
        dp.CellKind.line_cells,
    ):
        assert _cells(noisy, kind) == _cells(clean, kind)


def test_many_cells_outside_the_page_parse_in_linear_time():
    # About 100,000 character cells above the page. Erasing them one at a time
    # moved about 5 billion cells and took about a minute; one pass takes well
    # under a second.
    pdf = _page(40, 1_800)

    started = time.monotonic()
    page = parse_page(pdf)
    elapsed = time.monotonic() - started

    assert len(page.cells(dp.CellKind.line_cells)) == 40
    assert elapsed < 10.0, f"parsing took {elapsed:.1f} s"


def test_images_outside_the_page_are_dropped_and_the_rest_are_unchanged():
    image = stream_object(
        "/Type /XObject /Subtype /Image /Width 1 /Height 1 "
        "/ColorSpace /DeviceGray /BitsPerComponent 8",
        b"\x80",
    )
    inside = "q 100 0 0 50 200 300 cm /Im1 Do Q"
    outside = "\n".join(f"q 10 0 0 10 {20 * i} 1000 cm /Im1 Do Q" for i in range(20))

    clean = parse_page(_page(0, 0, images=inside, extra=image))
    noisy = parse_page(
        _page(0, 0, images=f"{outside}\n{inside}\n{outside}", extra=image)
    )

    assert len(visible_image_boxes(clean)) == 1
    assert visible_image_boxes(noisy) == visible_image_boxes(clean)
