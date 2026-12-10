#!/usr/bin/env python
"""Deciding which clip-only glyphs a later paint shows costs about linear time in the page's text objects.

Upstream #501's tracker scanned every text-clip region for every clip-only glyph, and every region in force for
every paint, so a 32 KB page of `BT 7 Tr (A) Tj ET` objects took half a minute (upstream port review, finding 4,
Q132). The page below holds many clip-only text objects that stay in force and as many paints; it must cost about
what the same page costs with ordinary text (Tr 0), which the tracker skips.
"""

from __future__ import annotations

import time
import zlib

import docling_pdf as dp
from tests.pdf_builder import build_pdf, parse_results, stream_object

N = 40_000  # the quadratic tracker took about 5 s here (Tr 0: 0.5 s); the linear one 0.3 s


def _page(mode: int) -> bytes:
    body = f"BT /F1 12 Tf {mode} Tr 72 100 Td (A) Tj ET\n" * N + "0 0 1 1 re f\n" * N
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792]"
            " /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
            stream_object("/Filter /FlateDecode", zlib.compress(body.encode(), 9)),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        ]
    )


def _seconds(pdf: bytes) -> tuple[float, set[dp.TextVisibility]]:
    start = time.perf_counter()
    page = parse_results(pdf, page_numbers=[1])[1].page
    seconds = time.perf_counter() - start
    return seconds, {c.visibility for c in page.cells(dp.CellKind.char_cells)}


def test_many_text_clips_and_paints_cost_about_as_much_as_ordinary_text():
    ordinary, _ = _seconds(_page(0))
    clipping, visibility = _seconds(_page(7))

    # more paints in force than a clip keeps: each clip counts as painted everywhere
    assert visibility == {dp.TextVisibility.painted}
    assert clipping < 3 * ordinary + 1.0, (clipping, ordinary)
