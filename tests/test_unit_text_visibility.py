#!/usr/bin/env python
"""Each glyph says whether it leaves ink on the page, and if not, why.

A glyph's `visibility` is decided from the graphics state it is shown in and
from what the page paints afterwards (ISO 32000-1):

- `invisible`: text rendering mode 3 neither fills nor strokes (9.3.6);
- `clip-only`: mode 7 only adds the glyph to the clip (9.3.6), unless a later
  paint inside that clip shows it;
- `clipped-out`: the glyph lies entirely outside the clip in force (8.5.4);
- `transparent`: every paint its mode uses has constant alpha 0 (11.6.4.4);
- `occluded`: a later opaque paint covers it entirely (8.1); switched off with
  `DecodeConfig(do_detect_occluded_text=False)`;
- `painted` otherwise.

The text rendering mode starts at 0, fill (9.3.1, Table 104).

A word or line is clipped out or occluded only when none of its glyphs is
painted: a clip or a cover that cuts through a word leaves it whole. A word
that a cover hides entirely forms its own line.

docling-core's PdfTextCell does not carry the visibility yet, so these tests
read the native cells of the page decoder.
"""

from __future__ import annotations

from dataclasses import dataclass
from io import BytesIO

from docling_parse.pdf_parser import ContentConfig, DecodeConfig, DoclingPdfParser
from tests.pdf_builder import simple_page_pdf, stream_object

HELVETICA = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"

GRAY_PIXEL = stream_object(
    "/Type /XObject /Subtype /Image /Width 1 /Height 1 "
    "/ColorSpace /DeviceGray /BitsPerComponent 8",
    b"\x80",
)
STENCIL_PIXEL = stream_object(
    "/Type /XObject /Subtype /Image /Width 1 /Height 1 "
    "/ImageMask true /BitsPerComponent 1",
    b"\x00",
)

FULL_PAGE = "0 0 612 792 re"


@dataclass
class Cells:
    chars: list[tuple[str, str, int]]
    words: list[tuple[str, str]]
    lines: list[tuple[str, str]]

    def char_visibility(self) -> set[str]:
        return {visibility for _, visibility, _ in self.chars}


def _decode(
    content: str,
    *,
    resources: str = "",
    image: bytes | None = None,
    **decode,
) -> Cells:
    extra_objects: list[str | bytes] = [HELVETICA]
    resources = f"/Font << /F1 5 0 R >> {resources}"
    if image is not None:
        extra_objects.append(image)
        resources += " /XObject << /Im1 6 0 R >>"

    pdf = simple_page_pdf(
        content,
        resources=resources,
        media_box="[0 0 612 792]",
        extra_objects=extra_objects,
    )
    doc = DoclingPdfParser(loglevel="fatal").load(
        BytesIO(pdf), decode_config=DecodeConfig(keep_glyphs=True, **decode)
    )
    try:
        decoder = doc._ensure_page_decoder(1, ContentConfig())
        return Cells(
            chars=[
                (c.text, c.visibility, c.rendering_mode)
                for c in decoder.get_char_cells()
                if c.text.strip()
            ],
            words=[(c.text, c.visibility) for c in decoder.get_word_cells()],
            lines=[(c.text, c.visibility) for c in decoder.get_line_cells()],
        )
    finally:
        doc.unload()


def _text(word: str, x: float = 72, y: float = 700, size: float = 12) -> str:
    return f"BT /F1 {size} Tf {x} {y} Td ({word}) Tj ET"


# -- the initial rendering mode ------------------------------------------------


def test_text_without_tr_is_filled():
    cells = _decode(_text("Word"))

    assert {mode for _, _, mode in cells.chars} == {0}
    assert cells.char_visibility() == {"painted"}


# -- rendering modes -----------------------------------------------------------


def test_mode_3_is_invisible_and_mode_7_is_clip_only():
    cells = _decode(
        "BT /F1 12 Tf 72 700 Td 3 Tr (Hidden) Tj ET\n"
        "BT /F1 12 Tf 72 600 Td 7 Tr (Outline) Tj ET"
    )

    assert cells.lines == [("Hidden", "invisible"), ("Outline", "clip-only")]


def test_clip_only_text_painted_through_by_a_later_fill_is_painted():
    """`2021578.pdf` p35 draws decorative text with 7 Tr and then fills it."""
    cells = _decode(
        f"BT /F1 40 Tf 72 600 Td 7 Tr (Dream) Tj ET\n0 0 1 rg {FULL_PAGE} f"
    )

    assert cells.char_visibility() == {"painted"}
    assert {mode for _, _, mode in cells.chars} == {7}
    assert cells.lines == [("Dream", "painted")]


def test_the_fill_that_shows_clip_only_text_does_not_occlude_it():
    cells = _decode(
        f"BT /F1 40 Tf 72 600 Td 7 Tr (Dream) Tj ET\n0 0 1 rg {FULL_PAGE} f",
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"painted"}


def test_clip_only_text_whose_clip_is_restored_before_the_fill_stays_clip_only():
    cells = _decode(
        f"q BT /F1 40 Tf 72 600 Td 7 Tr (Dream) Tj ET Q\n0 0 1 rg {FULL_PAGE} f"
    )

    assert cells.char_visibility() == {"clip-only"}


def test_clip_only_text_away_from_the_fill_stays_clip_only():
    cells = _decode(
        "BT /F1 40 Tf 72 600 Td 7 Tr (Dream) Tj ET\n0 0 1 rg 0 0 10 10 re f"
    )

    assert cells.char_visibility() == {"clip-only"}


def test_a_fill_reaches_only_the_clip_only_glyphs_it_covers():
    # Helvetica at 40 pt: "D" is about 29 pt wide, so a fill up to x = 100
    # covers the first glyph only.
    cells = _decode("BT /F1 40 Tf 72 600 Td 7 Tr (DD) Tj ET\n0 0 1 rg 0 0 100 792 re f")

    assert [v for _, v, _ in cells.chars] == ["painted", "clip-only"]


# -- clipping ------------------------------------------------------------------


def test_text_entirely_outside_its_clip_is_clipped_out():
    """`page_98.pdf` (#134) crops a placed page and leaves its header outside."""
    cells = _decode(f"q 0 0 300 300 re W n {_text('Header')} Q")

    assert cells.char_visibility() == {"clipped-out"}
    assert cells.lines == [("Header", "clipped-out")]


def test_text_partly_outside_its_clip_stays_painted():
    cells = _decode(f"q 0 0 90 792 re W n {_text('Partial')} Q")

    assert "painted" in cells.char_visibility()
    assert "clipped-out" in cells.char_visibility()
    # the word keeps its whole string, as text clipped to a table cell does
    assert cells.words == [("Partial", "painted")]


def test_text_after_the_clip_is_restored_is_painted():
    cells = _decode(f"q 0 0 300 300 re W n Q {_text('Visible')}")

    assert cells.char_visibility() == {"painted"}


# -- constant alpha ------------------------------------------------------------


def test_filled_text_at_zero_fill_alpha_is_transparent():
    cells = _decode(
        f"/G0 gs {_text('Ghost')}",
        resources="/ExtGState << /G0 << /ca 0 >> >>",
    )

    assert cells.char_visibility() == {"transparent"}


def test_fill_and_stroke_text_with_a_visible_stroke_is_painted():
    cells = _decode(
        "/G0 gs BT /F1 12 Tf 72 700 Td 2 Tr (Outlined) Tj ET",
        resources="/ExtGState << /G0 << /ca 0 /CA 1 >> >>",
    )

    assert cells.char_visibility() == {"painted"}


# -- occlusion -----------------------------------------------------------------


def test_text_under_a_later_opaque_fill_is_occluded():
    """`TSX_TSB_2004.pdf` p21 (#76) paints an opaque picture over a table."""
    content = f"{_text('Covered')} 1 g {FULL_PAGE} f"

    assert _decode(content, do_detect_occluded_text=True).char_visibility() == {
        "occluded"
    }
    # on by default, and can be switched off
    assert _decode(content).char_visibility() == {"occluded"}
    assert _decode(content, do_detect_occluded_text=False).char_visibility() == {
        "painted"
    }


def test_text_over_an_earlier_fill_is_painted():
    cells = _decode(
        f"1 g {FULL_PAGE} f 0 g {_text('Above')}", do_detect_occluded_text=True
    )

    assert cells.char_visibility() == {"painted"}


def test_text_under_a_translucent_fill_is_painted():
    cells = _decode(
        f"{_text('Tinted')} /G0 gs 1 g {FULL_PAGE} f",
        resources="/ExtGState << /G0 << /ca 0.5 >> >>",
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"painted"}


def test_text_under_a_multiply_fill_is_painted():
    cells = _decode(
        f"{_text('Highlighted')} /G0 gs 1 1 0 rg {FULL_PAGE} f",
        resources="/ExtGState << /G0 << /BM /Multiply >> >>",
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"painted"}


def test_text_partly_under_a_later_fill_is_painted():
    cells = _decode(
        f"{_text('Half')} 1 g 0 0 80 792 re f", do_detect_occluded_text=True
    )

    assert cells.char_visibility() == {"painted"}


def test_a_word_partly_under_a_later_fill_stays_whole_and_painted():
    """`bb286f3945cca859_0004.pdf` p1 fills a header band over part of a word."""
    # Helvetica at 12 pt: "H" ends at x = 80.7 and "a" at 87.3, so a fill up
    # to x = 85 covers the first glyph only.
    cells = _decode(
        f"{_text('Half')} 1 g 0 0 85 792 re f", do_detect_occluded_text=True
    )

    assert [v for _, v, _ in cells.chars] == [
        "occluded",
        "painted",
        "painted",
        "painted",
    ]
    assert cells.words == [("Half", "painted")]
    assert cells.lines == [("Half", "painted")]


def test_text_painted_again_over_its_cover_is_painted():
    """`11867823218465466809_003.pdf` p15 covers its header and paints it again."""
    cells = _decode(
        f"{_text('Header')} 1 g 60 690 200 30 re f 0 g {_text('Header')}",
        do_detect_occluded_text=True,
    )

    assert cells.words == [("Header", "painted")]
    assert cells.lines == [("Header", "painted")]


def test_text_under_a_fill_whose_clip_is_not_a_rectangle_is_painted():
    # The triangle's box covers the text, the triangle does not.
    cells = _decode(
        f"{_text('Beside', x=400)} q 0 0 m 612 0 l 0 792 l h W n 1 g {FULL_PAGE} f Q",
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"painted"}


def test_text_under_a_later_opaque_image_is_occluded():
    cells = _decode(
        f"{_text('Scanned')} q 612 0 0 792 0 0 cm /Im1 Do Q",
        image=GRAY_PIXEL,
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"occluded"}


def test_text_under_a_stencil_mask_is_painted():
    cells = _decode(
        f"{_text('Stencil')} q 612 0 0 792 0 0 cm /Im1 Do Q",
        image=STENCIL_PIXEL,
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"painted"}


def test_text_under_an_image_inside_a_rectangular_clip_elsewhere_is_painted():
    cells = _decode(
        f"{_text('Outside')} q 300 0 312 792 re W n 612 0 0 792 0 0 cm /Im1 Do Q",
        image=GRAY_PIXEL,
        do_detect_occluded_text=True,
    )

    assert cells.char_visibility() == {"painted"}


# -- words and lines -----------------------------------------------------------


def test_occluded_and_painted_text_on_one_baseline_are_separate_lines():
    """`redp5110_sampled.pdf` p5 covers "Chapter 1." left of the chapter title."""
    cells = _decode(
        f"{_text('Covered')} 1 g 60 690 70 30 re f 0 g {_text('Shown', x=140)}",
        do_detect_occluded_text=True,
    )

    assert [text for text, v in cells.lines if v == "occluded"] == ["Covered"]
    assert [text for text, v in cells.lines if v == "painted"] == ["Shown"]
