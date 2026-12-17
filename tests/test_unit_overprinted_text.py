#!/usr/bin/env python
"""Duplicate removal preserves legitimate repeated letters and distinct text.

The default removes exact copies even across intervening lines, plus nearby
same-line glyph copies and nearly coincident complete words and lines.
Opting out preserves drawing passes. Controls preserve distinct text under
both settings. Cleanup behaves the same with and without cached lines, in
sequential, threaded and rendering workflows.
"""

from __future__ import annotations

import pytest

import docling_pdf as dp
from tests.pdf_builder import parse_results, simple_page_pdf

HELVETICA = "/Font << /F1 5 0 R >>"
FONT_OBJECT = (
    "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"
)
FIRST = "ALPHA BETA GAMMA"
SECOND = "DELTA EPSILON ZETA"


def _pdf(draws: list[tuple[float, float, str]]) -> bytes:
    content = "".join(
        f"BT /F1 12 Tf {x} {y} Td ({text}) Tj ET\n" for x, y, text in draws
    )
    return simple_page_pdf(
        content,
        resources=HELVETICA,
        media_box="[0 0 612 792]",
        extra_objects=[FONT_OBJECT],
    )


def _page(pdf: bytes, remove_duplicates: bool = True) -> dp.Page:
    return parse_results(
        pdf, remove_duplicate_cells=remove_duplicates, page_numbers=[1]
    )[1].page


def _lines(draws: list[tuple[float, float, str]], remove_duplicates: bool) -> list[str]:
    page = _page(_pdf(draws), remove_duplicates)
    return [cell.text for cell in page.cells(dp.CellKind.line_cells)]


@pytest.fixture(params=[False, True], ids=["preserve", "deduplicate"])
def remove_duplicates(request) -> bool:
    return request.param


def test_a_line_painted_three_times_in_succession(remove_duplicates):
    expected = [FIRST] if remove_duplicates else [FIRST] * 3
    assert _lines([(72, 700, FIRST)] * 3, remove_duplicates) == expected


def test_dense_overprinting_keeps_one_complete_line():
    text = "Committee Participant benefits illegible"
    page = _page(_pdf([(72, 700, text)] * 1024))
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == [text]
    assert "".join(cell.text for cell in page.cells(dp.CellKind.char_cells)) == text


@pytest.mark.parametrize("offset", [0.0, 0.3])
def test_a_single_letter_painted_twice(offset):
    page = _page(_pdf([(72, 700, "A"), (72 + offset, 700, "A")]))
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == ["A"]
    assert [cell.text for cell in page.cells(dp.CellKind.char_cells)] == ["A"]


@pytest.mark.parametrize("adjustment", [667, 650], ids=["exact", "shifted"])
def test_overlapping_letters_inside_one_text_show(adjustment, remove_duplicates):
    content = f"BT /F1 12 Tf 72 100 Td [(A) {adjustment} (ABC)] TJ ET"
    page = _page(
        simple_page_pdf(content, resources=HELVETICA, extra_objects=[FONT_OBJECT]),
        remove_duplicates,
    )
    expected = "ABC" if remove_duplicates else "AABC"
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == [expected]


@pytest.mark.parametrize("clipped_stroke", [False, True])
def test_stroke_and_fill_interleaved_with_text(clipped_stroke):
    stroke = "BT /F1 12 Tf 1 Tr 1 0 0 1 80.004 100 Tm (B) Tj ET"
    if clipped_stroke:
        stroke = f"q 0 0 150 150 re W n {stroke} Q"
    content = (
        f"BT /F1 12 Tf 1 0 0 1 72 100 Tm (A) Tj ET {stroke} "
        "BT /F1 12 Tf 0 Tr 1 0 0 1 80.004 100 Tm (BC) Tj ET"
    )
    page = _page(
        simple_page_pdf(content, resources=HELVETICA, extra_objects=[FONT_OBJECT])
    )
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == ["ABC"]


def test_distinct_source_quotes_keep_both_glyphs_after_normalization():
    content = r"BT /F1 12 Tf 72 100 Td [(\224) 320 (\223)] TJ ET"
    page = _page(
        simple_page_pdf(content, resources=HELVETICA, extra_objects=[FONT_OBJECT])
    )
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == ['""']


def test_coincident_tagged_digits_keep_their_character_cells(remove_duplicates):
    content = (
        "/P << /MCID 0 >> BDC BT /F1 12 Tf 72 100 Td (0) Tj ET EMC "
        "/P << /MCID 1 >> BDC BT /F1 12 Tf 72 100 Td (0) Tj ET EMC"
    )
    page = _page(
        simple_page_pdf(content, resources=HELVETICA, extra_objects=[FONT_OBJECT]),
        remove_duplicates,
    )
    expected = "0" if remove_duplicates else "00"
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == [expected]
    assert [cell.text for cell in page.cells(dp.CellKind.char_cells)] == ["0", "0"]


def test_shifted_paint_pass_can_continue_into_the_next_fragment():
    page = _page(
        _pdf(
            [
                (72, 700, "AB"),
                (71.76, 699.76, "AB"),
                (72, 699.76, "AB"),
                (71.76, 700, "ABC"),
            ]
        )
    )
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == ["ABC"]


def test_stroke_and_fill_preserve_distinct_overlapping_labels():
    content = (
        "BT /F1 12 Tf 1 Tr 1 0 0 1 72 100 Tm (ALPHA) Tj ET "
        "BT /F1 12 Tf 0 Tr 1 0 0 1 72 100 Tm (ALPINE) Tj ET"
    )
    page = _page(
        simple_page_pdf(content, resources=HELVETICA, extra_objects=[FONT_OBJECT])
    )
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == [
        "ALPHA",
        "ALPINE",
    ]


def _show(content: str) -> dp.Page:
    return _page(
        simple_page_pdf(
            content,
            resources=HELVETICA,
            media_box="[0 0 612 792]",
            extra_objects=[FONT_OBJECT],
        )
    )


def _texts(page: dp.Page, kind: dp.CellKind) -> list[str]:
    return [c.text for c in page.cells(kind)]


# Helvetica advances at 10 pt: "(Exercise" is 41.67 pt and the space 2.78 pt.
REPAINTED_NUMBER = {
    "Tj-Td-Tj": "BT /F1 10 Tf 72 700 Td (\\(Exercise 32) Tj {x:.3f} 0 Td "
    "(32\\) was proposed) Tj ET",
    "TJ-TD-TJ": "BT /F1 10 Tf 72 700 Td [(\\(Exercise) -396.4 (32)] TJ {x:.3f} 0 TD "
    "[(32\\)) -396.5 (was proposed)] TJ ET",
    "one-TJ": "BT /F1 10 Tf 72 700 Td [(\\(Exercise 32) {back:g} "
    "(32\\) was proposed)] TJ ET",
}


@pytest.mark.parametrize("offset", [0.0, 0.02], ids=["exact", "shifted"])
@pytest.mark.parametrize("shape", REPAINTED_NUMBER)
def test_a_repainted_number_that_continues_the_line_is_read_once(shape, offset):
    to_number = 44.45 if shape == "Tj-Td-Tj" else 41.67 + 3.964
    content = REPAINTED_NUMBER[shape].format(
        x=to_number + offset, back=1112 - 100 * offset
    )
    page = _show(content)
    assert _texts(page, dp.CellKind.line_cells) == ["(Exercise 32) was proposed"]
    assert _texts(page, dp.CellKind.word_cells) == [
        "(Exercise",
        "32)",
        "was",
        "proposed",
    ]


@pytest.mark.parametrize("offset", [0.0, 0.02], ids=["exact", "shifted"])
def test_a_repainted_digit_does_not_fuse_into_the_next_word(offset):
    page = _show(
        f"BT /F1 10 Tf 72 700 Td (\\(Exercise 2) Tj {44.45 + offset:.2f} 0 Td "
        "(2\\);) Tj ET"
    )
    assert _texts(page, dp.CellKind.line_cells) == ["(Exercise 2);"]


def test_a_number_repeated_at_its_own_advance_is_kept():
    page = _show("BT /F1 10 Tf 72 700 Td (\\(Exercise 32 ) Tj (32\\) was) Tj ET")
    assert _texts(page, dp.CellKind.line_cells) == ["(Exercise 32 32) was"]


def test_a_show_overprinting_only_part_of_the_glyphs_before_it_is_kept():
    # PHI starts on the P of ALPHA, but its I is not the A drawn there.
    page = _show("BT /F1 10 Tf 72 700 Td (ALPHA) Tj 12.23 0 Td (PHI) Tj ET")
    assert "".join(_texts(page, dp.CellKind.char_cells)) == "ALPHAPHI"


def test_partial_copies_across_an_intervening_line_keep_every_letter():
    page = _show(
        "BT /F1 12 Tf 72 700 Td (ENFORCED FOR ALL ACCESS) Tj ET\n"
        "BT /F1 12 Tf 72 680 Td (Another line in between) Tj ET\n"
        "BT /F1 12 Tf 0.01 Tc 72 700 Td (ENFORCED FOR ALL ACCESS) Tj 0 Tc ET\n"
        "BT /F1 12 Tf 72 600 Td (S) Tj ET\n"
        "BT /F1 12 Tf 99.348 600 Td (ifi) Tj ET\n"
        "BT /F1 12 Tf 72 580 Td (Another line in between) Tj ET\n"
        "BT /F1 12 Tf 72 600 Td (Specifies that the row permission is enabled) Tj ET\n"
    )
    assert _texts(page, dp.CellKind.line_cells) == [
        "ENFORCED FOR ALL ACCESS",
        "Another line in between",
        "S ifi",
        "Another line in between",
        "Specifies that the row permission is enabled",
    ]


def test_a_block_painted_three_times(remove_duplicates):
    block = [(72, 700, FIRST), (72, 660, SECOND)]

    expected = [FIRST, SECOND]
    if not remove_duplicates:
        expected *= 3
    assert _lines(block * 3, remove_duplicates) == expected


def test_the_same_line_at_two_positions_is_kept_twice(remove_duplicates):
    assert _lines([(72, 700, FIRST), (72, 660, FIRST)], remove_duplicates) == [
        FIRST,
        FIRST,
    ]


def test_a_block_repeated_at_another_position_is_kept(remove_duplicates):
    draws = [(72, 700, FIRST), (72, 660, SECOND), (72, 620, FIRST), (72, 580, SECOND)]

    assert _lines(draws, remove_duplicates) == [FIRST, SECOND, FIRST, SECOND]


def test_a_copy_shifted_by_one_point_is_kept(remove_duplicates):
    assert _lines([(72, 700, FIRST), (73, 700, FIRST)], remove_duplicates) == [
        FIRST,
        FIRST,
    ]


@pytest.mark.parametrize("offset", [0.0, 0.3])
def test_a_different_word_overlapping_within_tolerance_keeps_its_letters(
    remove_duplicates, offset
):
    """B and P are equally wide, so the A and T of both words lie 0.3 apart."""
    lines = _lines(
        [(72, 700, "BAT"), (72, 660, SECOND), (72 + offset, 700, "PAT")],
        remove_duplicates,
    )

    assert sorted(lines) == sorted(["BAT", SECOND, "PAT"])


def test_different_comparison_operators_are_both_kept(remove_duplicates):
    assert _lines(
        [(72, 700, "LIMIT >= 42"), (72, 660, "LIMIT > 42")], remove_duplicates
    ) == [
        "LIMIT >= 42",
        "LIMIT > 42",
    ]


# the engine always sanitizes: only the do_sanitization=True half ports (L173 D2)
def test_shifted_line_is_deduplicated_after_contraction(remove_duplicates):
    draws = [(72, 700, FIRST), (72, 660, SECOND), (72.01, 700.01, FIRST)]
    page = _page(_pdf(draws), remove_duplicates)
    # The intervening line prevents tolerant character cleanup, and no glyph
    # is exactly repeated. Only the word/line passes can remove this copy.
    chars = page.cells(dp.CellKind.char_cells)
    assert "".join(c.text for c in chars) == FIRST + SECOND + FIRST
    expected_lines = [FIRST, SECOND]
    expected_words = FIRST.split() + SECOND.split()
    if not remove_duplicates:
        expected_lines.append(FIRST)
        expected_words.extend(FIRST.split())
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == expected_lines
    assert [c.text for c in page.cells(dp.CellKind.word_cells)] == expected_words


def test_word_deduplication_keeps_distinct_complete_lines(remove_duplicates):
    draws = [(72, 700, "TOKEN ALPHA"), (72, 660, SECOND), (72.01, 700.01, "TOKEN BETA")]
    page = _page(_pdf(draws), remove_duplicates)
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == [
        "TOKEN ALPHA",
        SECOND,
        "TOKEN BETA",
    ]
    words = [c.text for c in page.cells(dp.CellKind.word_cells)]
    assert words.count("TOKEN") == (1 if remove_duplicates else 2)
    assert "ALPHA" in words and "BETA" in words


def test_rotated_shifted_line_is_deduplicated(remove_duplicates):
    content = (
        "BT /F1 12 Tf 0 1 -1 0 300 200 Tm (ALPHA BETA) Tj ET\n"
        "BT /F1 12 Tf 0 1 -1 0 320 200 Tm (OTHER LINE) Tj ET\n"
        "BT /F1 12 Tf 0 1 -1 0 300.01 200.01 Tm (ALPHA BETA) Tj ET\n"
    )
    pdf = simple_page_pdf(
        content,
        resources=HELVETICA,
        media_box="[0 0 612 792]",
        extra_objects=[FONT_OBJECT],
    )
    page = _page(pdf, remove_duplicates)
    expected = ["ALPHA BETA", "OTHER LINE"]
    if not remove_duplicates:
        expected.append("ALPHA BETA")
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == expected
    assert [c.text for c in page.cells(dp.CellKind.word_cells)].count("ALPHA") == (
        1 if remove_duplicates else 2
    )


def test_small_words_are_not_removed_for_partial_overlap(remove_duplicates):
    content = (
        "BT /F1 1 Tf 72 700 Td (WORD) Tj ET\n"
        "BT /F1 12 Tf 72 660 Td (OTHER LINE) Tj ET\n"
        "BT /F1 1 Tf 72.25 700.25 Td (WORD) Tj ET\n"
    )
    pdf = simple_page_pdf(
        content,
        resources=HELVETICA,
        media_box="[0 0 612 792]",
        extra_objects=[FONT_OBJECT],
    )
    page = _page(pdf, remove_duplicates)
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == [
        "WORD",
        "OTHER LINE",
        "WORD",
    ]
    assert [c.text for c in page.cells(dp.CellKind.word_cells)].count("WORD") == 2


def test_different_clips_preserve_overlapping_text(remove_duplicates):
    content = (
        "q 0 0 300 792 re W n BT /F1 12 Tf 72 700 Td (TOKEN) Tj ET Q\n"
        "BT /F1 12 Tf 72 660 Td (OTHER LINE) Tj ET\n"
        "q 0 0 400 792 re W n BT /F1 12 Tf 72.01 700.01 Td (TOKEN) Tj ET Q\n"
    )
    pdf = simple_page_pdf(
        content,
        resources=HELVETICA,
        media_box="[0 0 612 792]",
        extra_objects=[FONT_OBJECT],
    )
    page = _page(pdf, remove_duplicates)
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == [
        "TOKEN",
        "OTHER LINE",
        "TOKEN",
    ]
    assert [c.text for c in page.cells(dp.CellKind.word_cells)].count("TOKEN") == 2


def test_different_fonts_preserve_overlapping_text(remove_duplicates):
    content = (
        "BT /F1 12 Tf 72 700 Td (.) Tj ET\n"
        "BT /F1 12 Tf 72 660 Td (OTHER LINE) Tj ET\n"
        "BT /F2 12 Tf 72.01 700.01 Td (.) Tj ET\n"
    )
    pdf = simple_page_pdf(
        content,
        resources="/Font << /F1 5 0 R /F2 6 0 R >>",
        media_box="[0 0 612 792]",
        extra_objects=[
            FONT_OBJECT,
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>",
        ],
    )
    page = _page(pdf, remove_duplicates)
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == [
        ".",
        "OTHER LINE",
        ".",
    ]
    assert [c.text for c in page.cells(dp.CellKind.word_cells)].count(".") == 2


# the engine always sanitizes: only the do_sanitization=True half ports (L173 D2)
@pytest.mark.parametrize("offset", [0.0, 0.3], ids=["exact", "nearby"])
def test_default_removes_copies(offset):
    def chars(draws):
        page = parse_results(_pdf(draws), page_numbers=[1])[1].page
        return [c.text for c in page.cells(dp.CellKind.char_cells)]

    single = chars([(72, 700, FIRST)])
    repeated = chars([(72, 700, FIRST), (72 + offset, 700, FIRST)])
    assert repeated == single


def test_omitted_decode_config_removes_copies():
    page = _page(_pdf([(72, 700, FIRST)] * 2))
    assert [c.text for c in page.cells(dp.CellKind.line_cells)] == [FIRST]


@pytest.mark.parametrize("size", [12, 2, 1, 0.8, 0.5])
@pytest.mark.parametrize("copies", [1, 2], ids=["single-pass", "fake-bold"])
def test_small_text_keeps_repeated_letters(size, copies):
    text = "Committee Participant benefits illegible"
    run = f"/F1 {size} Tf 50 400 Td ({text}) Tj"
    content = f"BT 0 Tr {run} ET\n"
    if copies == 2:
        content = f"BT 1 Tr {run} ET\n" + content
    pdf = simple_page_pdf(
        content,
        resources=HELVETICA,
        media_box="[0 0 612 792]",
        extra_objects=[
            "<< /Type /Font /Subtype /Type1 /BaseFont /Times-Roman "
            "/Encoding /WinAnsiEncoding >>"
        ],
    )
    assert [c.text for c in _page(pdf).cells(dp.CellKind.line_cells)] == [text]


# only the do_sanitization=True half ports; no DecodeConfig to round-trip (L173 D2)
@pytest.mark.parametrize("offset", [0.0, 0.3], ids=["exact", "nearby"])
def test_explicit_setting_controls_both_scans(remove_duplicates, offset):
    single = _page(_pdf([(72, 700, FIRST)]), remove_duplicates)
    repeated = _page(
        _pdf([(72, 700, FIRST), (72 + offset, 700, FIRST)]), remove_duplicates
    )
    expected = [c.text for c in single.cells(dp.CellKind.char_cells)]
    if not remove_duplicates:
        expected *= 2
    assert [c.text for c in repeated.cells(dp.CellKind.char_cells)] == expected


@pytest.mark.parametrize("render", [False, True], ids=["parser", "renderer"])
def test_threaded_workflows_honor_duplicate_setting(remove_duplicates, render):
    block = [(72, 700, FIRST), (72, 660, SECOND)]
    shifted = [(x + 0.01, y + 0.01, text) for x, y, text in block]
    pdf = _pdf(block + shifted)
    expected = _page(pdf, remove_duplicates)
    assert [c.text for c in expected.cells(dp.CellKind.line_cells)] == (
        [FIRST, SECOND] if remove_duplicates else [FIRST, SECOND] * 2
    )
    parser = dp.Parser(threads=2, max_pending_results=2)
    doc = parser.load(dp.Source.from_bytes(pdf))
    request = dp.PageRequest.all(
        doc,
        render,
        remove_duplicate_cells=remove_duplicates,
        eager=dp.RenderConfig() if render else None,
    )
    results = list(parser.run([request]))
    assert len(results) == 1
    page = results[0].page  # raises the page's error
    for kind in (
        dp.CellKind.char_cells,
        dp.CellKind.word_cells,
        dp.CellKind.line_cells,
    ):
        assert [c.text for c in page.cells(kind)] == [
            c.text for c in expected.cells(kind)
        ]
    if render:
        image = page.render(dp.RenderConfig())
        assert (image.width, image.height) == (612, 792)
