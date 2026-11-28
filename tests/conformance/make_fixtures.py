#!/usr/bin/env python
"""Writes the committed conformance inputs (slice.pdf, not_a_pdf.bin).

Run from the repository root: `uv run python tests/conformance/make_fixtures.py`.
The files are committed so the conformance rows need neither Python nor the
regression corpus; rerun this only to change them, then update slice.tsv.
"""

from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

from tests.pdf_builder import build_pdf, content_stream  # noqa: E402

FONT = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"

# Page 1: text, a filled black rectangle, a stroked line. Page 2: /Rotate 90, one word.
PAGE_1 = (
    "BT /F1 12 Tf 72 700 Td (Hello world) Tj ET\n"
    "0 0 0 rg 100 500 200 100 re f\n"
    "0 0 0 RG 2 w 100 400 m 400 400 l S\n"
)
PAGE_2 = "BT /F1 12 Tf 72 700 Td (Rotated) Tj ET\n"


def slice_pdf() -> bytes:
    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R >> >>"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [4 0 R 6 0 R] /Count 2 >>",
            FONT,
            page + " /Contents 5 0 R >>",
            content_stream(PAGE_1),
            page + " /Rotate 90 /Contents 7 0 R >>",
            content_stream(PAGE_2),
        ]
    )


if __name__ == "__main__":
    (HERE / "slice.pdf").write_bytes(slice_pdf())
    (HERE / "not_a_pdf.bin").write_bytes(b"this is not a PDF\n")
