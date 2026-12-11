#!/usr/bin/env python
"""Deciding which clip-only glyphs a later paint shows costs about linear time in the page's text objects.

Upstream #501's tracker scanned every text-clip region for every clip-only glyph, and every region in force for
every paint, so a 32 KB page of `BT 7 Tr (A) Tj ET` objects took half a minute (upstream port review, finding 4,
Q132). Each page below must cost about what the same page costs with ordinary text (Tr 0), which the tracker
skips. Occlusion detection is off on both, so its own (capped) work does not widen the bound.
"""

from __future__ import annotations

import time
import zlib

import docling_pdf as dp
from tests.pdf_builder import build_pdf, parse_results, stream_object


def _page(body: str) -> bytes:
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
    """The best of three parses (scheduling noise only adds time), and the glyphs' visibilities."""
    best = float("inf")
    for _ in range(3):
        start = time.perf_counter()
        page = parse_results(pdf, page_numbers=[1], detect_occluded_text=False)[1].page
        best = min(best, time.perf_counter() - start)
    return best, {c.visibility for c in page.cells(dp.CellKind.char_cells)}


def _assert_about_as_fast_as_ordinary_text(
    body: str, visibility: dp.TextVisibility
) -> None:
    """`body` with `{mode}` as Tr 7 against the same with Tr 0."""
    ordinary, _ = _seconds(_page(body.format(mode=0)))
    clipping, seen = _seconds(_page(body.format(mode=7)))

    assert seen == {visibility}
    assert clipping < 2 * ordinary + 0.25, (clipping, ordinary)


def test_many_text_clips_in_force_and_paints_cost_about_as_much_as_ordinary_text():
    """40,000 clips left in force, then 40,000 paints: the paints and the restores (quadratic: 5 s).

    More paints are in force than a clip keeps, so each clip counts as painted everywhere."""
    body = (
        "BT /F1 12 Tf {mode} Tr 72 100 Td (A) Tj ET\n" * 40_000
        + "0 0 1 1 re f\n" * 40_000
    )
    _assert_about_as_fast_as_ordinary_text(body, dp.TextVisibility.painted)


def test_finding_a_glyphs_clip_costs_about_as_much_as_ordinary_text():
    """64,000 balanced clips, never painted: the per-glyph region lookup alone (a scan of all regions: 2 s)."""
    body = "q BT /F1 12 Tf {mode} Tr 72 100 Td (A) Tj ET Q\n" * 64_000
    _assert_about_as_fast_as_ordinary_text(body, dp.TextVisibility.clip_only)
