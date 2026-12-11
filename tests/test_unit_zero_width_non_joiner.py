#!/usr/bin/env python
# SPDX-License-Identifier: MIT
"""The zero-width non-joiner (U+200C) is kept inside Persian words.

In Persian the non-joiner is part of the spelling: «می‌کند» and «میکند» are
different strings, and «هم‌مرز» without it reads as «هممرز». It must be kept
between two letters, also when the PDF paints it as a cell of its own, and
dropped where it joins nothing (next to a space or at the end of a word).
"""

from typing import NamedTuple

import pytest

import docling_pdf as dp
from tests.pdf_builder import content_stream, parse_results, simple_page_pdf

# code -> (unicode, width in 1/1000 em)
GLYPHS = {
    "m": ("0645", 500),  # meem
    "y": ("06CC", 500),  # farsi yeh
    "k": ("06A9", 500),  # keheh
    "n": ("0646", 500),  # noon
    "d": ("062F", 500),  # dal
    "h": ("0647", 500),  # heh
    "S": ("0634", 500),  # sheen
    "j": ("200C", 0),  # zero-width non-joiner
    " ": ("0020", 500),
}


def _font_objects() -> list:
    codes = sorted(GLYPHS, key=ord)
    first, last = ord(codes[0]), ord(codes[-1])
    widths = " ".join(
        str(GLYPHS[chr(c)][1]) if chr(c) in GLYPHS else "0"
        for c in range(first, last + 1)
    )
    bfchars = "\n".join(f"<{ord(c):02X}> <{GLYPHS[c][0]}>" for c in codes)
    cmap = (
        "/CIDInit /ProcSet findresource begin\n"
        "12 dict begin\nbegincmap\n"
        "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
        "/CMapName /Test-UCS def\n/CMapType 2 def\n"
        "1 begincodespacerange\n<00> <FF>\nendcodespacerange\n"
        f"{len(codes)} beginbfchar\n{bfchars}\nendbfchar\n"
        "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend"
    )
    return [
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica "
        f"/FirstChar {first} /LastChar {last} /Widths [{widths}] "
        "/ToUnicode 6 0 R >>",
        content_stream(cmap),
    ]


def _text(codes: str) -> str:
    return "".join(chr(int(GLYPHS[code][0], 16)) for code in codes)


def _parse(runs: list[tuple[float, float, str]]):
    """Paints each run (x, y, codes in visual order) as one text object."""
    content = " ".join(
        f"BT /F1 12 Tf 1 0 0 1 {x} {y} Tm ({codes}) Tj ET" for x, y, codes in runs
    )
    pdf = simple_page_pdf(
        content,
        resources="/Font << /F1 5 0 R >>",
        media_box="[0 0 300 100]",
        extra_objects=_font_objects(),
    )
    page = parse_results(pdf, page_numbers=[1])[1].page
    return Cells(
        list(page.cells(dp.CellKind.word_cells)),
        list(page.cells(dp.CellKind.line_cells)),
    )


class Cells(NamedTuple):
    word_cells: list
    textline_cells: list


# The runs in paint order, then the expected words and line in logical order.
# With a font size of 12, each letter is 6 wide and the non-joiner 0.
@pytest.mark.parametrize(
    "runs, words, line",
    [
        # «می‌کند» in one run, the non-joiner between «ی» and «ک»
        ([(100, 70, "dnkjym")], ["myjknd"], "myjknd"),
        # «می‌کند» with the non-joiner painted as a glyph of its own, just
        # before the run «می» and where its «ی» starts
        (
            [(118, 70, "j"), (118, 70, "ym"), (100, 70, "dnk")],
            ["myjknd"],
            "myjknd",
        ),
        # a non-joiner before a space joins nothing: «می شد»
        ([(100, 70, "dS jym")], ["my", "Sd"], "my Sd"),
        # a non-joiner at the end of the line joins nothing: «شده»
        ([(100, 70, "jhdS")], ["Sdh"], "Sdh"),
    ],
)
def test_non_joiner_is_kept_only_between_letters(runs, words, line):
    page = _parse(runs)
    assert sorted(cell.text for cell in page.word_cells) == sorted(
        _text(word) for word in words
    )
    assert [cell.text for cell in page.textline_cells] == [_text(line)]
