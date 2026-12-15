#!/usr/bin/env python
# SPDX-License-Identifier: MIT
"""A code with no Unicode logs an error only when a visible character is lost (Q159).

The font resolver cannot tell a blank glyph from a visible one, so it logs the
code at WARNING. The error comes later, once the blank-glyph check has run: a
blank glyph becomes a correct space and logs no error; a visible glyph becomes
U+FFFD and logs one. Further losses of the same font on the same page log a
warning (Q180).

The fixture is an Identity-H font with no /ToUnicode whose embedded TrueType
program has a blank glyph (GID 1) and a filled box (GID 2), so code 1 and
code 2 reach the two outcomes.
"""

from __future__ import annotations

from io import BytesIO

import pytest

import docling_pdf as dp
from tests.pdf_builder import parse_results, simple_page_pdf, stream_object


def _font() -> bytes:
    pytest.importorskip("fontTools", reason="building the test font needs fontTools")
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen

    box = TTGlyphPen(None)
    box.moveTo((100, 0))
    box.lineTo((100, 700))
    box.lineTo((900, 700))
    box.lineTo((900, 0))
    box.closePath()

    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder([".notdef", "blank", "box"])
    builder.setupGlyf(
        {
            ".notdef": TTGlyphPen(None).glyph(),
            "blank": TTGlyphPen(None).glyph(),
            "box": box.glyph(),
        }
    )
    builder.setupHorizontalMetrics(
        {".notdef": (1000, 0), "blank": (1000, 0), "box": (1000, 100)}
    )
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    out = BytesIO()
    builder.save(out)
    return out.getvalue()


def _page(*codes: int) -> bytes:
    program = _font()
    name = "AAAAAA+DoclingUnmapped"
    shown = "".join(f"{code:04X}" for code in codes)
    return simple_page_pdf(
        f"BT /F1 50 Tf 20 60 Td <{shown}> Tj ET\n",
        resources="/Font << /F1 5 0 R >>",
        extra_objects=[
            f"<< /Type /Font /Subtype /Type0 /BaseFont /{name} "
            "/Encoding /Identity-H /DescendantFonts [6 0 R] >>",
            f"<< /Type /Font /Subtype /CIDFontType2 /BaseFont /{name} "
            "/CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> "
            "/FontDescriptor 7 0 R /DW 1000 /CIDToGIDMap /Identity >>",
            f"<< /Type /FontDescriptor /FontName /{name} /Flags 4 "
            "/FontBBox [0 -200 1000 800] /ItalicAngle 0 /Ascent 800 /Descent -200 "
            "/CapHeight 700 /StemV 80 /FontFile2 8 0 R >>",
            stream_object(f"/Length1 {len(program)}", program),
        ],
    )


def _text_and_records(*codes: int) -> tuple[str, list[tuple[dp.LogLevel, str]]]:
    records: list[tuple[dp.LogLevel, str]] = []
    dp.set_log_level(dp.LogLevel.warning)
    dp.set_log_callback(lambda level, message: records.append((level, message)))
    try:
        page = parse_results(_page(*codes), page_numbers=[1])[1].page
    finally:
        dp.set_log_callback(None)  # delivers what is still queued
        dp.set_log_level(dp.LogLevel.fatal)
    return "".join(page.cells(dp.CellKind.char_cells).text()), records


def _character_errors(
    records: list[tuple[dp.LogLevel, str]], level: dp.LogLevel = dp.LogLevel.error
) -> list[str]:
    # The font's "Unknown CIDSystemInfo" error for Adobe-Identity is another call (B160).
    return [m for lv, m in records if lv == level and "character" in m]


def test_blank_glyph_without_unicode_logs_no_error() -> None:
    text, records = _text_and_records(1)
    assert text == " "
    assert _character_errors(records) == []
    assert any("could not decode character" in m for _, m in records)  # the WARNING


def test_visible_glyph_without_unicode_logs_one_error() -> None:
    text, records = _text_and_records(2)
    assert text == "\ufffd"
    errors = _character_errors(records)
    assert len(errors) == 1, errors
    assert "visible character with no Unicode is lost" in errors[0]


def test_further_losses_of_a_font_on_a_page_log_a_warning() -> None:
    """Q180: the first lost glyph of a font on a page logs ERROR, the next one WARNING."""
    text, records = _text_and_records(2, 2)
    assert text == "\ufffd\ufffd"
    assert len(_character_errors(records)) == 1
    lost = [
        m for m in _character_errors(records, dp.LogLevel.warning) if "is lost" in m
    ]
    assert len(lost) == 1, lost
