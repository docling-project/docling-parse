#!/usr/bin/env python
"""Tests for embedded font extraction and rendering.

The fixture ``tests/data/regression/2508.13113v2.pdf`` embeds two kinds of
font programs:

- raw Type 1 (``/FontFile``: NimbusRomNo9L, CMR/CMSY/CMTT/CMMI TeX fonts) on
  the text pages (e.g. page 1) — Blend2D cannot load these, so the renderer
  draws them as FreeType-decomposed outline paths;
- TrueType (``/FontFile2``: DejaVu Serif/Sans subsets) inside the figure Form
  XObjects on pages 8, 17, 20, 21 and 22 — Blend2D loads these natively, so
  the embedded face is used for drawing directly.
"""

from typing import Any

import pytest
from PIL import Image as PILImage

import docling_pdf as dp
from tests.pdf_builder import RenderedPage, parse_results, render_results
from tests.rendering_regression import render_export

ARXIV_PDF = "tests/data/regression/2508.13113v2.pdf"

TYPE1_ONLY_PAGE = 1  # only /FontFile (Type 1) fonts
TRUETYPE_PAGE = 21  # /FontFile2 DejaVu subsets inside figure XObjects


def _render(page_numbers: list[int], **render_options) -> dict[int, PILImage.Image]:
    """The pages rendered on the native parser, the decode defaults kept."""
    results = render_results(ARXIV_PDF, page_numbers=page_numbers, **render_options)
    return {n: result.get_image() for n, result in results.items()}


def _render_page(page_number: int, **render_options) -> PILImage.Image:
    rendered = _render([page_number], **render_options)
    assert list(rendered) == [page_number]
    return rendered[page_number]


def _is_blank(image: PILImage.Image) -> bool:
    lo, hi = image.convert("L").getextrema()
    return lo == hi


def test_embedded_truetype_changes_rendering():
    """An embedded TrueType face must actually be used for drawing.

    With resolve_fonts=False the only alternatives are the hardcoded fallback
    font or the bbox outline, so using the embedded DejaVu subsets on the
    figure page must change the output on every platform. (With
    resolve_fonts=True the system resolver may find the same DejaVu family
    and produce near-identical pixels, which would make this test flaky.)
    """
    embedded_on = {"resolve_fonts": False, "use_embedded_fonts": True}
    embedded_off = {"resolve_fonts": False, "use_embedded_fonts": False}

    image_on = _render_page(TRUETYPE_PAGE, **embedded_on)
    image_off = _render_page(TRUETYPE_PAGE, **embedded_off)

    assert not _is_blank(image_on)
    assert not _is_blank(image_off)
    assert image_on.size == image_off.size
    assert image_on.tobytes() != image_off.tobytes()


def test_embedded_type1_changes_rendering():
    """Type 1 embedded fonts render through the FreeType outline path.

    Blend2D rejects raw /FontFile programs, so the renderer decomposes their
    glyph outlines with FreeType instead of substituting a system font. With
    resolve_fonts=False the alternative is the hardcoded fallback font, so
    using the embedded CM/Nimbus outlines must change the output on every
    platform — and must not crash on the TeX subset fonts.
    """
    embedded_on = {"resolve_fonts": False, "use_embedded_fonts": True}
    embedded_off = {"resolve_fonts": False, "use_embedded_fonts": False}

    image_on = _render_page(TYPE1_ONLY_PAGE, **embedded_on)
    image_off = _render_page(TYPE1_ONLY_PAGE, **embedded_off)

    assert not _is_blank(image_on)
    assert not _is_blank(image_off)
    assert image_on.size == image_off.size
    assert image_on.tobytes() != image_off.tobytes()


def test_embedded_fonts_render_all_font_pages():
    """Smoke test: every embedded-font-bearing page renders successfully.

    Covers the .notdef fallback (subset fonts missing glyphs must not produce
    blank cells or crashes) across Type 1, TrueType and mixed pages.
    """
    pages = [1, 2, 8, 9, 17, 21]
    rendered = _render(pages)  # a failed page raises its error

    assert sorted(rendered) == pages
    for page_number, image in rendered.items():
        assert not _is_blank(image), f"page {page_number} rendered blank"


def _export_text_instructions(page_number: int) -> list:
    page = parse_results(
        ARXIV_PDF, page_numbers=[page_number], renderable=True, eager=dp.RenderConfig()
    )[page_number].page

    exported = render_export(page)[0]
    return [row for row in exported["instructions"] if row["type"] == "text"]


def test_extraction_attaches_embedded_font_metadata():
    """Text instructions carry embedded font metadata (never the bytes)."""
    rows = _export_text_instructions(TYPE1_ONLY_PAGE)
    assert len(rows) > 0

    embedded_rows = [row for row in rows if row["has_embedded_font"]]
    assert len(embedded_rows) > 0, "no instruction carries an embedded font"

    for row in embedded_rows:
        embedded = row["embedded_font"]
        assert embedded["source_key"] in (
            "/FontDescriptor/FontFile",
            "/FontDescriptor/FontFile2",
            "/FontDescriptor/FontFile3",
            "/FontFile",
            "/FontFile2",
            "/FontFile3",
        )
        assert embedded["byte_size"] > 0
        assert embedded["cache_key"] != ""
        assert "bytes" not in embedded

    # page 1 embeds only raw Type 1 programs
    formats = {row["embedded_font"]["format"] for row in embedded_rows}
    assert formats == {"TYPE1"}


def _differences_and_shown_codes(
    page_number: int,
) -> tuple[dict[str, dict[int, str]], list[tuple[str, int]]]:
    """The page's /Differences maps and the codes its text operators show.

    Read with pypdf, independently of the parser: per font resource the
    code-to-glyph-name map of its /Encoding /Differences array, and the
    (font resource, code) of every byte the page's Tj/TJ/'/" operators show,
    in content-stream order. Every font on the test page is a simple font and
    its text sits directly in the page content, so one byte is one code.
    """
    from pypdf import PdfReader
    from pypdf.generic import (
        ArrayObject,
        ByteStringObject,
        ContentStream,
        DictionaryObject,
        TextStringObject,
    )

    page = PdfReader(ARXIV_PDF).pages[page_number - 1]
    fonts: Any = page["/Resources"]["/Font"]  # type: ignore[index]

    differences: dict[str, dict[int, str]] = {}
    for font_key, font in fonts.items():
        encoding: Any = font.get_object().get("/Encoding")
        encoding = encoding.get_object() if encoding is not None else None
        # a named encoding has no /Differences
        if not isinstance(encoding, DictionaryObject) or "/Differences" not in encoding:
            continue
        names: dict[int, str] = {}
        code = 0
        entries = encoding["/Differences"].get_object()
        assert isinstance(entries, ArrayObject), (
            f"{font_key}: /Differences is not an array"
        )
        for item in entries:
            if isinstance(item, int):
                code = item
            else:
                names[code] = str(item)[1:]
                code += 1
        differences[font_key] = names

    shown: list[tuple[str, int]] = []
    font_key = ""
    for operands, operator in ContentStream(page.get_contents(), None).operations:
        if operator == b"Tf":
            font_key = str(operands[0])
        elif operator in (b"Tj", b"'", b'"'):
            shown += [(font_key, code) for code in operands[-1].original_bytes]
        elif operator == b"TJ":
            for item in operands[0]:
                if isinstance(item, (TextStringObject, ByteStringObject)):
                    shown += [(font_key, code) for code in item.original_bytes]

    return differences, shown


def test_char_codes_match_the_content_stream():
    """Every text instruction carries the code the content stream shows.

    The exported (font, character code) sequence must equal the bytes of the
    page's text operators read independently, so a dropped, duplicated,
    reordered or mis-decoded code fails.
    """
    pytest.importorskip("pypdf", reason="reading the page independently needs pypdf")
    rows = _export_text_instructions(TYPE1_ONLY_PAGE)
    _, shown = _differences_and_shown_codes(TYPE1_ONLY_PAGE)

    exported = [(row["font_key"], row["char_code"]) for row in rows]
    assert len(shown) > 0
    first = next((i for i, (a, b) in enumerate(zip(exported, shown)) if a != b), None)
    assert first is None, (
        f"instruction {first}: exported {exported[first]}, content stream {shown[first]}"
    )
    assert len(exported) == len(shown), (
        f"{len(exported)} instructions, {len(shown)} codes in the content stream"
    )


def test_glyph_names_match_the_differences_encodings():
    """Cells of fonts with /Encoding /Differences carry the array's glyph name.

    The page-1 NimbusRomNo9L fonts carry a /Differences array; each of their
    cells must expose the name that array assigns to its code, read
    independently from the PDF. The page is known to use the fi ligature and
    the lslash, emdash and dagger glyphs, which must come through by name.
    """
    pytest.importorskip("pypdf", reason="reading the page independently needs pypdf")
    rows = _export_text_instructions(TYPE1_ONLY_PAGE)
    differences, _ = _differences_and_shown_codes(TYPE1_ONLY_PAGE)
    assert {"/F107", "/F116", "/F134"} <= set(differences)

    checked = 0
    for row in rows:
        names = differences.get(row["font_key"], {})
        if row["char_code"] not in names:
            continue
        assert row["glyph_name"] == names[row["char_code"]], (
            f"{row['font_key']} code {row['char_code']}: glyph_name "
            f"{row['glyph_name']!r}, /Differences {names[row['char_code']]!r}"
        )
        checked += 1
    assert checked > 0, "no instruction of a /Differences font was checked"

    text_by_glyph = {row["glyph_name"]: row["text"] for row in rows}
    assert text_by_glyph.get("fi") == "fi"
    assert text_by_glyph.get("lslash") == "ł"
    assert text_by_glyph.get("emdash") == "—"
    assert text_by_glyph.get("dagger") == "†"


def test_path_and_bytes_sources_render_identically():
    """The same PDF loaded from a path and from bytes renders identically.

    Both documents are loaded into one parser and render the embedded
    TrueType page; the source route must not change the pixels. This does
    not observe whether the second document reuses cached font faces.
    """
    parser = dp.Parser(threads=1, max_pending_results=32)
    path_key = parser.load(dp.Source.from_file(ARXIV_PDF))
    with open(ARXIV_PDF, "rb") as f:
        bytes_key = parser.load(dp.Source.from_bytes(f.read()))
    requests = [
        dp.PageRequest.pages(key, [TRUETYPE_PAGE], True, eager=dp.RenderConfig())
        for key in (path_key, bytes_key)
    ]

    images: dict[int, PILImage.Image] = {}
    for result in parser.run(requests):  # a failed page raises its error
        images[result.document] = RenderedPage(result.page).get_image()

    assert set(images) == {path_key, bytes_key}
    assert images[path_key].tobytes() == images[bytes_key].tobytes()
