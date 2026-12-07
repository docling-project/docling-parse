#!/usr/bin/env python
"""Targeted regressions for adaptive character-to-word contraction."""

from io import BytesIO
from pathlib import Path

import pytest

import docling_pdf as dp
from tests.pdf_builder import parse_results

DATA = Path(__file__).parent / "data" / "regression"


@pytest.mark.parametrize(
    ("options", "copies"),
    [
        pytest.param({}, 1, id="default"),
        pytest.param({"remove_duplicate_cells": False}, 2, id="preserve"),
        pytest.param({"remove_duplicate_cells": True}, 1, id="deduplicate"),
    ],
)
def test_coupon_overprinted_offer(options, copies):
    """The coupon paints SAVE $1 twice at exactly the same position."""
    page = parse_results(
        DATA / "7143857365833452481-1.pdf",
        **options,
        page_numbers=[1],
    )[1].page
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]
    assert lines.count("SAVE $1") == copies
    assert lines.count("NOW!") == copies
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]
    assert words.count("NOW!") == copies


def test_small_glyphs_preserve_repeated_letters():
    page = _page("ligatures_01.pdf", 1)
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]
    assert any("pupils is the interpupillary distance." in line for line in lines)
    assert any("oblique illuminator cap and remove" in line for line in lines)
    assert any("follow the following" in line for line in lines)
    assert "On/Off" in lines


def test_fake_bold_is_read_once():
    page = _page("duplicate_bold_text_01.pdf", 1)
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]
    assert lines.count("Preface") == 1
    assert len(page.cells(dp.CellKind.char_cells)) == 670
    assert len(page.cells(dp.CellKind.word_cells)) == 112
    assert len(lines) == 12


def test_clipped_overprints_keep_complete_text():
    page = _page("redp5110_sampled.pdf", 10)
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]
    sentence = "Specifies that the row permission is to be initially disabled"
    assert lines.count("ENFORCED FOR ALL ACCESS") == 1
    assert lines.count(sentence) == 1
    assert not any(line.startswith(("NFORCED", "pecifies", "S ifi")) for line in lines)
    assert "disabled" in words
    assert not {"NFORCED", "pecifies", "sabled"}.intersection(words)


def test_offset_overprints_preserve_chart_headings():
    page = _page("07f5395c8b3e7d1c_0001.pdf", 1)
    lines = {" ".join(cell.text.split()) for cell in page.cells(dp.CellKind.line_cells)}
    assert {
        "1. GDP 成長率と需要項目別寄与度 (%)",
        "2. GDP成長率産業別寄与度(%)",
        "3. 工業生産/固定資本投資(%)",
        "4. 消費者物価指数とリファイナンスレート (%)",
        "5. 消費者物価指数とマネーサプライ推移(%)",
        "6. 小売売上高/ 実質賃金/失業率(%)",
    } <= lines


def _pdf_with_code_32_period() -> BytesIO:
    """Map source byte 32 to a dot through /ToUnicode."""
    cmap = (
        b"/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
        b"/CMapName /Repro def\n/CMapType 2 def\n"
        b"1 begincodespacerange\n<00> <FF>\nendcodespacerange\n"
        b"1 beginbfchar\n<20> <002E>\nendbfchar\n"
        b"endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n"
    )
    content = b"BT /F1 24 Tf 72 700 Td <3820383331> Tj ET"

    def stream(data: bytes) -> bytes:
        return f"<< /Length {len(data)} >>\nstream\n".encode() + data + b"\nendstream"

    objects = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] "
        b"/Resources << /Font << /F1 4 0 R >> >> /Contents 6 0 R >>",
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /ToUnicode 5 0 R >>",
        stream(cmap),
        stream(content),
    ]
    pdf = bytearray(b"%PDF-1.7\n")
    offsets = []
    for number, obj in enumerate(objects, 1):
        offsets.append(len(pdf))
        pdf += f"{number} 0 obj\n".encode() + obj + b"\nendobj\n"
    xref = len(pdf)
    pdf += f"xref\n0 {len(objects) + 1}\n0000000000 65535 f \n".encode()
    for offset in offsets:
        pdf += f"{offset:010d} 00000 n \n".encode()
    pdf += (
        f"trailer\n<< /Size {len(objects) + 1} /Root 1 0 R >>\n"
        f"startxref\n{xref}\n%%EOF\n"
    ).encode()
    return BytesIO(pdf)


def test_source_code_32_can_decode_to_a_visible_glyph():
    page = parse_results(_pdf_with_code_32_period())[1].page
    assert [cell.text for cell in page.cells(dp.CellKind.word_cells)] == ["8.831"]


def _page(filename: str, page_no: int, *, keep_glyphs: bool = False):
    return parse_results(
        DATA / filename,
        keep_glyphs=keep_glyphs,
        page_numbers=[page_no],
    )[page_no].page


def test_newspaper_uses_local_dilation_for_word_boundaries():
    page = _page("newspaper-00.pdf", 1)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]

    start = words.index("Heute")
    assert words[start : start + 6] == ["Heute", "lest", "ihr", "die", "letzte", "Aus-"]
    assert "Heute lest ihr die letzte Aus-" in lines
    assert all(" " not in word for word in words)


def test_short_headings_keep_inferred_word_boundaries():
    page = _page("2305.03393v1-pg9.pdf", 1)
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]

    assert "5.1 Hyper Parameter Optimization" in lines
    assert "5.2 Quantitative Results" in lines


def test_letter_spaced_text_with_space_glyphs_stays_whole():
    # The Portuguese table is letter-spaced and its lines carry suppressed
    # space glyphs: the opened letter gaps must not split its words.
    table = _page("14289803404128846560-14.pdf", 14)
    assert "Tinta" in [cell.text for cell in table.cells(dp.CellKind.line_cells)]


def test_positioned_prose_and_headers_keep_word_boundaries():
    paper = _page("2203.01017v2.pdf", 1)
    assert any(
        "custom OCR decoders" in cell.text
        for cell in paper.cells(dp.CellKind.line_cells)
    )

    details = _page("2203.01017v2.pdf", 6)
    assert "5.1. Implementation Details" in [
        cell.text for cell in details.cells(dp.CellKind.line_cells)
    ]

    layout = _page("2206.01062.pdf", 3)
    assert any(
        "DocLayNet: A Large Human-Annotated Dataset for Document-Layout Analysis"
        in cell.text
        for cell in layout.cells(dp.CellKind.line_cells)
    )


def test_first_toc_leader_dot_does_not_attach_to_heading():
    page = _page("redp5110_sampled.pdf", 2)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]

    assert "Roles" in words
    assert "Roles." not in words


def test_elsevier_reference_words_do_not_contract_together():
    page = _page("elsevier-00.pdf", 9)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]
    lines = [cell.text for cell in page.cells(dp.CellKind.line_cells)]

    assert "References" in lines
    reference_start = words.index("Cristianini,")
    assert words[reference_start : reference_start + 6] == [
        "Cristianini,",
        "N.,",
        "Taylor,",
        "J.S.,",
        "2000.",
        "An",
    ]
    assert all(" " not in word for word in words)


def _rect(cell) -> tuple[float, ...]:
    return (
        cell.r_x0,
        cell.r_y0,
        cell.r_x1,
        cell.r_y1,
        cell.r_x2,
        cell.r_y2,
        cell.r_x3,
        cell.r_y3,
    )


def test_suppressed_glyphs_still_contribute_to_word_and_line_geometry():
    filename = "9acb62b4-4449-48d0-8127-f2be26349a6a-6.pdf"
    hidden = _page(filename, 1, keep_glyphs=False)
    visible = _page(filename, 1, keep_glyphs=True)

    visible_word_rects = {_rect(cell) for cell in visible.cells(dp.CellKind.word_cells)}
    visible_line_rects = {_rect(cell) for cell in visible.cells(dp.CellKind.line_cells)}
    assert all(
        _rect(cell) in visible_word_rects
        for cell in hidden.cells(dp.CellKind.word_cells)
    )
    assert all(
        _rect(cell) in visible_line_rects
        for cell in hidden.cells(dp.CellKind.line_cells)
    )
    assert all(
        "GLYPH<" not in cell.text for cell in hidden.cells(dp.CellKind.char_cells)
    )
    assert all(
        "GLYPH<" not in cell.text for cell in hidden.cells(dp.CellKind.word_cells)
    )
    assert all(
        "GLYPH<" not in cell.text for cell in hidden.cells(dp.CellKind.line_cells)
    )


def test_absolute_table_positions_break_words_even_when_the_line_has_spaces():
    sports = _page("11096950916667132630-5.pdf", 2)
    sports_words = [cell.text for cell in sports.cells(dp.CellKind.word_cells)]
    assert "SRZoe" not in sports_words
    assert "JRAmy" not in sports_words
    assert "Zoe" in sports_words
    assert "Amy" in sports_words

    safety = _page("10869285887791127292_005.pdf", 9)
    safety_words = [cell.text for cell in safety.cells(dp.CellKind.word_cells)]
    assert "hoursWater" not in safety_words
    assert "hoursRainbow" not in safety_words
    assert "hours" in safety_words
    assert "Water" in safety_words


def test_math_limits_contract_with_the_base_operator_geometry():
    page = _page("2508.13113v2.pdf", 4)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]

    assert "∑Kj=1" in words


def test_positioned_math_components_do_not_absorb_preceding_prose():
    page = _page("stream_parameter_misinterpretation_01.pdf", 1)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]

    assert words.count("where") == 2
    assert all(not word.startswith("where√") for word in words)
    assert any("√" in word and len(word) > 1 for word in words)


def test_decimal_codepoint_glyph_names_recover_cover_text():
    page = _page("298064347821956345-83.pdf", 1)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]

    assert "März" in words
    assert "piqueteros" in words
    assert "cacerolazos" in words
    assert "&" in words
    assert all("GLYPH<" not in cell.text for cell in page.cells(dp.CellKind.char_cells))


def test_standard_symbol_glyph_indices_recover_table_characters():
    page = _page("PDF32000_2008.pdf", 678)
    characters = {cell.text for cell in page.cells(dp.CellKind.char_cells)}

    assert {"⊥", "φ", "ϕ", "∏", "∑", "√", "∪"} <= characters  # noqa: RUF001
    assert all("GLYPH<" not in cell.text for cell in page.cells(dp.CellKind.char_cells))


def test_distant_vertical_figure_labels_do_not_contract():
    cases = [
        ("2203.01017v2.pdf", 1, {"22"}),
        ("2203.01017v2.pdf", 3, {"010K", "per.Graph"}),
        ("2206.01062.pdf", 3, {"8%Scientific", "Laws16%"}),
        ("2206.01062.pdf", 5, {"are:(1)", "ABCD"}),
    ]

    for filename, page_no, forbidden in cases:
        words = {
            cell.text for cell in _page(filename, page_no).cells(dp.CellKind.word_cells)
        }
        assert forbidden.isdisjoint(words)


def test_suppressed_only_aggregates_are_not_public_text_cells():
    for filename, page_no in [
        ("10976580690960943929_004.pdf", 4),
        ("16134591854657313890-2.pdf", 2),
        ("298064347821956345-83.pdf", 1),
        ("5462902444445925132-4.pdf", 3),
    ]:
        hidden = _page(filename, page_no, keep_glyphs=False)
        assert all(cell.text for cell in hidden.cells(dp.CellKind.word_cells))
        assert all(cell.text for cell in hidden.cells(dp.CellKind.line_cells))


def test_visible_unmapped_glyphs_still_create_words_and_lines():
    page = _page("10976580690960943929_004.pdf", 1)

    assert len(page.cells(dp.CellKind.word_cells)) > 40
    assert len(page.cells(dp.CellKind.line_cells)) > 10
    assert all(cell.text for cell in page.cells(dp.CellKind.word_cells))
    assert all(cell.text for cell in page.cells(dp.CellKind.line_cells))
    assert any("\ufffd" in cell.text for cell in page.cells(dp.CellKind.word_cells))
    assert all("GLYPH<" not in cell.text for cell in page.cells(dp.CellKind.word_cells))
    assert all(cell.text.strip() for cell in page.cells(dp.CellKind.word_cells))


def test_arabic_marks_contract_with_their_base_letter():
    """The /F13 Arial subset maps four codes to U+0020 (widths 278, 333, 333
    and 375). Selecting one of them by unordered-map iteration order made the
    reported space width platform dependent, and that width is the advance
    fallback for zero-advance combining marks, so the marks were split off
    their base letter on one platform and kept on the other."""
    page = _page("17791c05056ff856_0022.pdf", 1)
    words = [cell.text for cell in page.cells(dp.CellKind.word_cells)]

    assert "ْرا" in words  # sukun + reh + alef
    assert words.count("ْب") == 3  # sukun + beh
