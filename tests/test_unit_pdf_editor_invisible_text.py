"""PdfEditor.get_invisible_text_cells returns the text that leaves no ink.

A cell is returned when its visibility is anything but "painted"; see
tests/test_unit_text_visibility.py for how each glyph's visibility is decided.
"""

from __future__ import annotations

import pytest
from docling_core.types.doc.page import BoundingRectangle, TextCellUnit

from docling_parse.pdf_editor import PdfEditor, PdfInvisibleTextCell
from tests.pdf_builder import simple_page_pdf

HELVETICA = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"


def _pdf(content: str) -> bytes:
    return simple_page_pdf(
        content,
        resources="/Font << /F1 5 0 R >>",
        media_box="[0 0 612 792]",
        extra_objects=[HELVETICA],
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


def _found(cells: list[PdfInvisibleTextCell]) -> list[tuple[int, str, str]]:
    return sorted((cell.page_no, cell.text, cell.visibility) for cell in cells)


def test_lines_that_leave_no_ink_are_returned_with_the_reason():
    with PdfEditor(source=HIDDEN_PAGE) as editor:
        cells = editor.get_invisible_text_cells(page_no=1)

    assert _found(cells) == [
        (1, "Covered", "occluded"),
        (1, "Hidden", "invisible"),
        (1, "Outside", "clipped-out"),
    ]
    hidden = next(cell for cell in cells if cell.text == "Hidden")
    assert hidden.unit is TextCellUnit.LINE
    assert hidden.rendering_mode == 3
    assert isinstance(hidden.rect, BoundingRectangle)
    assert hidden.rect.r_x0 == pytest.approx(72, abs=0.5)
    assert hidden.rect.to_bounding_box().b < 600 < hidden.rect.to_bounding_box().t


def test_words_and_chars_are_available_too():
    with PdfEditor(source=HIDDEN_PAGE) as editor:
        words = editor.get_invisible_text_cells(page_no=1, unit="word")
        chars = editor.get_invisible_text_cells(page_no=1, unit=TextCellUnit.CHAR)

    assert [cell.text for cell in words if cell.visibility == "invisible"] == ["Hidden"]
    assert "".join(c.text for c in chars if c.visibility == "invisible") == "Hidden"
    assert {cell.unit for cell in chars} == {TextCellUnit.CHAR}


def test_a_word_partly_under_a_later_fill_is_visible_but_its_covered_glyph_is_not():
    # Helvetica at 12 pt: only "H" (72 to 80.7) lies under the fill.
    source = _pdf(f"{_text('Half', 700)} 1 g 0 0 85 792 re f")
    with PdfEditor(source=source) as editor:
        assert editor.get_invisible_text_cells(page_no=1, unit="word") == []
        chars = editor.get_invisible_text_cells(page_no=1, unit="char")

    assert [(c.text, c.visibility) for c in chars] == [("H", "occluded")]


def test_the_whole_document_is_covered_in_page_order_including_unsaved_pages():
    second = _pdf("BT /F1 12 Tf 72 700 Td 3 Tr (Second) Tj ET")
    with PdfEditor(source=HIDDEN_PAGE) as editor:
        editor.append(source=second)
        cells = editor.get_invisible_text_cells()

    assert [cell.page_no for cell in cells] == sorted(cell.page_no for cell in cells)
    assert (2, "Second", "invisible") in _found(cells)
    assert len([cell for cell in cells if cell.page_no == 1]) == 3


def test_a_page_without_hidden_text_returns_nothing():
    with PdfEditor(source=_pdf(_text("Shown", 700))) as editor:
        assert editor.get_invisible_text_cells() == []


def test_invalid_arguments_are_rejected():
    with PdfEditor(source=HIDDEN_PAGE) as editor:
        with pytest.raises(ValueError):
            editor.get_invisible_text_cells(unit="paragraph")
        with pytest.raises(IndexError):
            editor.get_invisible_text_cells(page_no=2)
