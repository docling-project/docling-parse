"""The editor's pages list the text that leaves no ink by its visibility.

Upstream #501 adds `PdfEditor.get_invisible_text_cells(page_no, unit)`; in
docling-pdf (Q122) the same list is a filter on the cells of `editor.page(n)`:
the rows whose `visibility` is not `TextVisibility.painted`. These are
upstream's cases on that filter; see tests/test_unit_text_visibility.py for how
each glyph's visibility is decided. Upstream's argument checks of the removed
call (an unknown unit, a page past the end) have no counterpart.
"""

from __future__ import annotations

import pytest

import docling_pdf as dp
from tests.pdf_builder import simple_page_pdf


def _pdf(content: str) -> bytes:
    return simple_page_pdf(
        content,
        resources="/Font << /F1 5 0 R >>",
        media_box="[0 0 612 792]",
        extra_objects=["<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"],
    )


def _text(word: str, y: float, x: float = 72) -> str:
    return f"BT /F1 12 Tf {x} {y} Td ({word}) Tj ET"


# Tr is text state, part of the graphics state, and outlives ET (ISO 32000-1,
# 9.3.1): q/Q keeps the 3 Tr of "Hidden" from applying to the text after it.
HIDDEN_PAGE = _pdf(
    f"{_text('Shown', 700)}\n"
    "q BT /F1 12 Tf 72 600 Td 3 Tr (Hidden) Tj ET Q\n"
    f"q 0 0 50 50 re W n {_text('Outside', 500)} Q\n"
    f"{_text('Covered', 400)} 1 g 60 390 200 30 re f"
)


def _invisible(editor, page_no=None, kind=dp.CellKind.line_cells):
    """(page_no, cell) of every cell that leaves no ink, in page order: the documented filter."""
    page_nos = [page_no] if page_no else range(1, editor.page_count() + 1)
    found = []
    for n in page_nos:
        with editor.page(n) as page:
            cells = page.cells(kind)
            found += [
                (n, c) for c in cells if c.visibility != dp.TextVisibility.painted
            ]
    return found


def _found(cells) -> list[tuple[int, str, str]]:
    return sorted((n, c.text, c.visibility.name.replace("_", "-")) for n, c in cells)


def test_lines_that_leave_no_ink_are_returned_with_the_reason():
    with dp.PdfEditor(source=HIDDEN_PAGE) as editor:
        cells = _invisible(editor, page_no=1)
        assert _found(cells) == [
            (1, "Covered", "occluded"),
            (1, "Hidden", "invisible"),
            (1, "Outside", "clipped-out"),
        ]
        hidden = next(c for _, c in cells if c.text == "Hidden")
        assert hidden.rendering_mode == 3
        assert hidden.r_x0 == pytest.approx(72, abs=0.5)
        assert hidden.y0 < 600 < hidden.y1


def test_words_and_chars_are_available_too():
    with dp.PdfEditor(source=HIDDEN_PAGE) as editor:
        words = _invisible(editor, page_no=1, kind=dp.CellKind.word_cells)
        chars = _invisible(editor, page_no=1, kind=dp.CellKind.char_cells)
        invisible = dp.TextVisibility.invisible

        assert [c.text for _, c in words if c.visibility == invisible] == ["Hidden"]
        assert (
            "".join(c.text for _, c in chars if c.visibility == invisible) == "Hidden"
        )


def test_a_word_partly_under_a_later_fill_is_visible_but_its_covered_glyph_is_not():
    # Helvetica at 12 pt: only "H" (72 to 80.7) lies under the fill.
    source = _pdf(f"{_text('Half', 700)} 1 g 0 0 85 792 re f")
    with dp.PdfEditor(source=source) as editor:
        assert _invisible(editor, page_no=1, kind=dp.CellKind.word_cells) == []
        chars = _invisible(editor, page_no=1, kind=dp.CellKind.char_cells)

        assert [(c.text, c.visibility) for _, c in chars] == [
            ("H", dp.TextVisibility.occluded)
        ]


def test_the_whole_document_is_covered_in_page_order_including_unsaved_pages():
    second = _pdf("BT /F1 12 Tf 72 700 Td 3 Tr (Second) Tj ET")
    with dp.PdfEditor(source=HIDDEN_PAGE) as editor:
        editor.append(source=second)
        cells = _invisible(editor)

        assert [n for n, _ in cells] == sorted(n for n, _ in cells)
        assert (2, "Second", "invisible") in _found(cells)
        assert len([n for n, _ in cells if n == 1]) == 3


def test_a_page_without_hidden_text_returns_nothing():
    with dp.PdfEditor(source=_pdf(_text("Shown", 700))) as editor:
        assert _invisible(editor) == []
