#!/usr/bin/env python
"""Tests for locale-independent PDF coordinate parsing.

Validates that docling-pdf produces correct results regardless of
the system's LC_NUMERIC setting — specifically for locales that use
',' as the decimal separator (French, German, Portuguese, etc.).

This addresses: https://github.com/docling-project/docling/issues/1455

Test structure:
  - Unit tests:        locale_safe_stod via Python-accessible paths
  - Integration tests: full page parsing under hostile locale
  - Edge-case tests:   boundary values, negative numbers, scientific notation
  - Regression tests:  coordinate stability across locale switches
"""

import glob
import locale
import os
import platform
import re
import subprocess
import sys
from contextlib import contextmanager
from typing import Generator, List, Optional, Tuple

import pytest

import docling_pdf as dp
from docling_pdf import PdfEditor
from tests import editor_reads as er
from tests.pdf_builder import build_pdf, loaded_page_count, parse_results, stream_object

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

REGRESSION_FOLDER = "tests/data/regression/*.pdf"

# Locales that use ',' as decimal separator.  We try several because
# availability varies across OS / Docker images.
COMMA_LOCALES = [
    "fr_FR.UTF-8",
    "fr_FR.utf8",
    "de_DE.UTF-8",
    "de_DE.utf8",
    "pt_BR.UTF-8",
    "pt_BR.utf8",
    "es_ES.UTF-8",
    "es_ES.utf8",
    "it_IT.UTF-8",
    "it_IT.utf8",
]


def _find_comma_locale() -> str | None:
    """Return the first available locale that uses ',' as decimal separator."""
    for loc in COMMA_LOCALES:
        try:
            locale.setlocale(locale.LC_NUMERIC, loc)
            conv = locale.localeconv()
            if conv.get("decimal_point") == ",":
                # Reset before returning
                locale.setlocale(locale.LC_NUMERIC, "C")
                return loc
        except locale.Error:
            continue
    # Reset in case we changed it
    try:
        locale.setlocale(locale.LC_NUMERIC, "C")
    except locale.Error:
        pass
    return None


COMMA_LOCALE = _find_comma_locale()

# Skip entire module if no comma-decimal locale is available
requires_comma_locale = pytest.mark.skipif(
    COMMA_LOCALE is None,
    reason="No comma-decimal locale available (tried: fr_FR, de_DE, pt_BR, es_ES, it_IT)",
)


@contextmanager
def hostile_locale() -> Generator[str, None, None]:
    """Context manager that sets LC_NUMERIC to a comma-decimal locale.

    Restores the original locale on exit regardless of exceptions.
    """
    assert COMMA_LOCALE is not None, "No comma-decimal locale available"

    saved = locale.getlocale(locale.LC_NUMERIC)
    locale.setlocale(locale.LC_NUMERIC, COMMA_LOCALE)

    # Verify the locale is actually active
    conv = locale.localeconv()
    assert conv["decimal_point"] == ",", (
        f"Expected ',' decimal separator under {COMMA_LOCALE}, "
        f"got '{conv['decimal_point']}'"
    )

    try:
        yield COMMA_LOCALE
    finally:
        try:
            locale.setlocale(locale.LC_NUMERIC, saved)
        except locale.Error:
            locale.setlocale(locale.LC_NUMERIC, "C")


def _get_regression_pdfs() -> List[str]:
    """Return sorted list of regression PDF paths."""
    return sorted(glob.glob(REGRESSION_FOLDER))


def _parse_first_page(pdf_path: str) -> Tuple:
    """Parse page 1 of a PDF and return (page, geometry, cells)."""
    page = _first_page(pdf_path)
    return page, page.geometry, page.cells(dp.CellKind.char_cells)


def _box_polygon(box) -> list:
    """The corners of an axis box, as docling-core's rect of it listed them."""
    return [(box.x0, box.y0), (box.x1, box.y0), (box.x1, box.y1), (box.x0, box.y1)]


def _cell_polygon(cell) -> list:
    return [
        (cell.r_x0, cell.r_y0),
        (cell.r_x1, cell.r_y1),
        (cell.r_x2, cell.r_y2),
        (cell.r_x3, cell.r_y3),
    ]


def _first_page(source):
    return parse_results(source, page_numbers=[1])[1].page


# ---------------------------------------------------------------------------
# Unit tests — locale_safe_stod behaviour via coordinate parsing
# ---------------------------------------------------------------------------


class TestLocaleIndependentParsing:
    """Verify that float parsing in the C++ layer is locale-independent."""

    @requires_comma_locale
    def test_page_dimensions_under_comma_locale(self):
        """Page dimensions must not be truncated under French locale.

        This is the core bug: a page width of 612.0 points would be
        parsed as 612 (or 0) when LC_NUMERIC uses comma.
        """
        pdfs = _get_regression_pdfs()
        assert len(pdfs) > 0, "No regression PDFs found"

        # Parse under C locale first (baseline)
        locale.setlocale(locale.LC_NUMERIC, "C")
        baseline_pdf = pdfs[0]
        _, baseline_dim, _ = _parse_first_page(baseline_pdf)

        # Now parse under hostile locale
        with hostile_locale():
            _, hostile_dim, _ = _parse_first_page(baseline_pdf)

        # Dimensions must match exactly
        baseline_rect = _box_polygon(baseline_dim.crop)
        hostile_rect = _box_polygon(hostile_dim.crop)

        for i in range(4):
            assert abs(baseline_rect[i][0] - hostile_rect[i][0]) < 0.001, (
                f"X coordinate mismatch at vertex {i}: "
                f"baseline={baseline_rect[i][0]}, hostile={hostile_rect[i][0]}"
            )
            assert abs(baseline_rect[i][1] - hostile_rect[i][1]) < 0.001, (
                f"Y coordinate mismatch at vertex {i}: "
                f"baseline={baseline_rect[i][1]}, hostile={hostile_rect[i][1]}"
            )

    @requires_comma_locale
    def test_nonzero_fractional_dimensions(self):
        """Page dimensions must retain their fractional part.

        The pre-fix bug would truncate 612.0 → 612 (benign) but
        595.276 → 595 (wrong by 0.276 points, visible at high DPI).
        Compare parsed dimensions under C vs comma locale — they must
        agree exactly. (Absolute thresholds break on PDFs with
        unusual coordinate origins, e.g. broken_media_box_v01.pdf.)
        """
        pdfs = _get_regression_pdfs()
        assert len(pdfs) > 0

        for pdf_path in pdfs[:5]:  # test first 5 for speed
            locale.setlocale(locale.LC_NUMERIC, "C")
            _, baseline_dim, _ = _parse_first_page(pdf_path)
            baseline = baseline_dim.crop

            with hostile_locale():
                _, hostile_dim, _ = _parse_first_page(pdf_path)
                hostile = hostile_dim.crop

            # docling-core's l, t, r, b of the crop box
            for attr in ("x0", "y1", "x1", "y0"):
                assert abs(getattr(baseline, attr) - getattr(hostile, attr)) < 1e-6, (
                    f"crop_bbox.{attr} mismatch in {pdf_path}: "
                    f"baseline={getattr(baseline, attr)} hostile={getattr(hostile, attr)}"
                )

    @requires_comma_locale
    def test_text_cell_coordinates_under_comma_locale(self):
        """Text cell bounding boxes must be correct under comma locale."""
        pdfs = _get_regression_pdfs()
        assert len(pdfs) > 0

        # Find a PDF with text cells
        test_pdf = None
        for pdf_path in pdfs:
            _, _, cells = _parse_first_page(pdf_path)
            if len(cells) > 0:
                test_pdf = pdf_path
                break

        if test_pdf is None:
            pytest.skip("No regression PDF with text cells found")

        # Baseline
        locale.setlocale(locale.LC_NUMERIC, "C")
        _, _, baseline_cells = _parse_first_page(test_pdf)

        # Hostile
        with hostile_locale():
            _, _, hostile_cells = _parse_first_page(test_pdf)

        assert len(baseline_cells) == len(hostile_cells), (
            f"Cell count differs: {len(baseline_cells)} vs {len(hostile_cells)}"
        )

        for i, (bc, hc) in enumerate(zip(baseline_cells, hostile_cells)):
            b_rect = _cell_polygon(bc)
            h_rect = _cell_polygon(hc)

            for v in range(4):
                assert abs(b_rect[v][0] - h_rect[v][0]) < 0.01, (
                    f"Cell {i} vertex {v} X: {b_rect[v][0]} vs {h_rect[v][0]}"
                )
                assert abs(b_rect[v][1] - h_rect[v][1]) < 0.01, (
                    f"Cell {i} vertex {v} Y: {b_rect[v][1]} vs {h_rect[v][1]}"
                )

            assert bc.text == hc.text, f"Cell {i} text: '{bc.text}' vs '{hc.text}'"


# ---------------------------------------------------------------------------
# Integration tests — full parsing pipeline under hostile locale
# ---------------------------------------------------------------------------


class TestFullPipelineLocaleResilience:
    """End-to-end parsing of real PDFs under comma-decimal locale."""

    @requires_comma_locale
    def test_all_regression_pdfs_parse_without_error(self):
        """Every regression PDF must parse without exception under French locale."""
        pdfs = _get_regression_pdfs()
        assert len(pdfs) > 0

        failures = []
        with hostile_locale():
            for pdf_path in pdfs:
                try:
                    results = parse_results(pdf_path)
                    assert sorted(results) == list(
                        range(1, loaded_page_count(pdf_path) + 1)
                    ), "every page must produce a result"

                    for page_no in sorted(results):
                        page = results[page_no].page
                        # Accessing dimension forces coordinate parsing
                        _ = page.geometry
                        _ = page.cells(dp.CellKind.char_cells)

                except Exception as e:
                    failures.append((os.path.basename(pdf_path), str(e)))

        assert len(failures) == 0, (
            f"{len(failures)} PDFs failed under {COMMA_LOCALE}:\n"
            + "\n".join(f"  {name}: {err}" for name, err in failures)
        )

    @requires_comma_locale
    def test_page_count_consistent_across_locales(self):
        """Page count must not depend on locale."""
        pdfs = _get_regression_pdfs()[:10]

        locale.setlocale(locale.LC_NUMERIC, "C")
        c_counts = {}
        for pdf_path in pdfs:
            c_counts[pdf_path] = loaded_page_count(pdf_path)

        with hostile_locale():
            for pdf_path in pdfs:
                hostile_count = loaded_page_count(pdf_path)
                assert hostile_count == c_counts[pdf_path], (
                    f"{os.path.basename(pdf_path)}: "
                    f"C locale={c_counts[pdf_path]}, hostile={hostile_count}"
                )

    @requires_comma_locale
    def test_shapes_consistent_across_locales(self):
        """Shape coordinates (graphics state) must be locale-independent."""
        pdfs = _get_regression_pdfs()

        # Find a PDF with shapes
        test_pdf = None
        for pdf_path in pdfs:
            page = _first_page(pdf_path)
            if len(page.shapes()) > 0:
                test_pdf = pdf_path
                break

        if test_pdf is None:
            pytest.skip("No regression PDF with shapes found")

        locale.setlocale(locale.LC_NUMERIC, "C")
        baseline_shapes = _first_page(test_pdf).shapes()

        with hostile_locale():
            hostile_shapes = _first_page(test_pdf).shapes()

        assert len(baseline_shapes) == len(hostile_shapes), (
            f"Shape count: {len(baseline_shapes)} vs {len(hostile_shapes)}"
        )

        for i, (bs, hs) in enumerate(zip(baseline_shapes, hostile_shapes)):
            assert abs(bs.line_width - hs.line_width) < 0.001, (
                f"Shape {i} line_width: {bs.line_width} vs {hs.line_width}"
            )
            # one row per shape: docling-core split a shape into its subpaths
            bpoints, hpoints = list(zip(bs.x, bs.y)), list(zip(hs.x, hs.y))
            assert len(bpoints) == len(hpoints), (
                f"Shape {i} point count: {len(bpoints)} vs {len(hpoints)}"
            )
            for j, ((bx, by), (hx, hy)) in enumerate(zip(bpoints, hpoints)):
                assert abs(bx - hx) < 0.01, f"Shape {i} point {j} X: {bx} vs {hx}"
                assert abs(by - hy) < 0.01, f"Shape {i} point {j} Y: {by} vs {hy}"


# ---------------------------------------------------------------------------
# Edge-case tests — boundary values in numeric parsing
# ---------------------------------------------------------------------------


class TestNumericEdgeCases:
    """Verify correct handling of edge-case numeric values in PDFs."""

    @requires_comma_locale
    def test_bytesio_loading_under_comma_locale(self):
        """Loading from BytesIO must work under comma locale."""
        from io import BytesIO

        pdfs = _get_regression_pdfs()
        assert len(pdfs) > 0

        with hostile_locale():
            with open(pdfs[0], "rb") as f:
                data = BytesIO(f.read())

            page = _first_page(data)

            # Must not raise, and dimension must be valid
            assert page.geometry.crop.x1 > 0

    @requires_comma_locale
    def test_multi_page_document_all_pages_valid(self):
        """All pages of a multi-page PDF must parse correctly."""
        pdfs = _get_regression_pdfs()

        # Find multi-page PDF
        multi_page_pdf = None
        for pdf_path in pdfs:
            if loaded_page_count(pdf_path) > 1:
                multi_page_pdf = pdf_path
                break

        if multi_page_pdf is None:
            pytest.skip("No multi-page regression PDF found")

        with hostile_locale():
            results = parse_results(multi_page_pdf)
            assert sorted(results) == list(
                range(1, loaded_page_count(multi_page_pdf) + 1)
            )

            for page_no in sorted(results):
                page = results[page_no].page
                dim = page.geometry

                # Every page must have positive dimensions
                assert dim.crop.x1 > 0, f"Page {page_no}: crop.x1 = {dim.crop.x1}"
                assert dim.crop.y1 > 0, f"Page {page_no}: crop.y1 = {dim.crop.y1}"

    @requires_comma_locale
    def test_widgets_and_hyperlinks_under_comma_locale(self):
        """Widgets and hyperlinks must parse the same as under the C locale.

        Compares page 1 of the first regression PDF with a widget and of the
        first with a hyperlink: same annotation count, the same box to 1e-6
        and the same text fields.
        """
        pending = {
            "widgets": ("field_name", "field_type", "field_flags", "text"),
            "hyperlinks": ("uri",),
        }

        for pdf_path in _get_regression_pdfs():
            locale.setlocale(locale.LC_NUMERIC, "C")
            baseline_page = _first_page(pdf_path)
            kinds = [k for k in pending if len(getattr(baseline_page, k)()) > 0]
            if not kinds:
                continue

            with hostile_locale():
                hostile_page = _first_page(pdf_path)

            name = os.path.basename(pdf_path)
            for kind in kinds:
                baseline = list(getattr(baseline_page, kind)())
                hostile = list(getattr(hostile_page, kind)())
                assert len(hostile) == len(baseline), (
                    f"{name}: {len(hostile)} {kind} under {COMMA_LOCALE}, "
                    f"{len(baseline)} under C"
                )
                for i, (b, h) in enumerate(zip(baseline, hostile)):
                    for attr in ("x0", "y0", "x1", "y1"):
                        assert abs(getattr(b, attr) - getattr(h, attr)) < 1e-6, (
                            f"{name} {kind}[{i}].{attr}: "
                            f"C={getattr(b, attr)} hostile={getattr(h, attr)}"
                        )
                    for attr in pending[kind]:
                        assert getattr(h, attr) == getattr(b, attr), (
                            f"{name} {kind}[{i}].{attr}: "
                            f"C={getattr(b, attr)!r} hostile={getattr(h, attr)!r}"
                        )
                del pending[kind]

            if not pending:
                return

        pytest.skip(f"No regression PDF with {' or '.join(pending)} found")


# ---------------------------------------------------------------------------
# Regression tests — exact coordinate reproducibility
# ---------------------------------------------------------------------------


class TestCoordinateReproducibility:
    """Verify coordinates are bit-for-bit identical across locale switches.

    This catches subtle bugs where values are "close" but not exact,
    which would cause downstream layout analysis to drift.
    """

    @requires_comma_locale
    def test_coordinate_stability_across_repeated_locale_switches(self):
        """Parse same PDF under alternating locales — results must be identical."""
        pdfs = _get_regression_pdfs()
        assert len(pdfs) > 0
        test_pdf = pdfs[0]

        results = []
        for i in range(4):
            if i % 2 == 0:
                locale.setlocale(locale.LC_NUMERIC, "C")
            else:
                locale.setlocale(locale.LC_NUMERIC, COMMA_LOCALE)

            page = _first_page(test_pdf)
            dim = page.geometry

            results.append(
                {
                    "crop_r": dim.crop.x1,
                    "crop_t": dim.crop.y1,
                    "crop_l": dim.crop.x0,
                    "crop_b": dim.crop.y0,
                    "n_cells": len(page.cells(dp.CellKind.char_cells)),
                }
            )

        # Restore
        locale.setlocale(locale.LC_NUMERIC, "C")

        # All 4 results must be identical
        for i in range(1, 4):
            for key in results[0]:
                assert results[i][key] == results[0][key], (
                    f"Iteration {i} diverged on {key}: "
                    f"{results[i][key]} != {results[0][key]}"
                )

    @requires_comma_locale
    def test_cell_text_content_unaffected_by_locale(self):
        """Text content extraction must not depend on locale.

        While the primary bug is coordinate corruption, we verify that
        the text itself is also identical.
        """
        pdfs = _get_regression_pdfs()

        test_pdf = None
        for pdf_path in pdfs:
            _, _, cells = _parse_first_page(pdf_path)
            if len(cells) > 5:
                test_pdf = pdf_path
                break

        if test_pdf is None:
            pytest.skip("No PDF with enough text cells")

        locale.setlocale(locale.LC_NUMERIC, "C")
        _, _, c_cells = _parse_first_page(test_pdf)

        with hostile_locale():
            _, _, h_cells = _parse_first_page(test_pdf)

        c_text = "".join(c.text for c in c_cells)
        h_text = "".join(c.text for c in h_cells)

        assert c_text == h_text, "Text content differs between locales"


# ---------------------------------------------------------------------------
# Editor under a comma locale (the same PDF as tests/cpp/test_locale.cpp)
# ---------------------------------------------------------------------------

# Real numbers in the page boxes, /UserUnit, a Type3 /FontMatrix, the text
# state, a form widget's /Rect and its /DA font size, and a link's /Rect.
# Two pages, so the parser copies each page into a PDF of its own.
REAL_NUMBER_PDF = build_pdf(
    [
        b"<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [6 0 R] /DA (/Helv 0 Tf 0 g)"
        b" /DR << /Font << /Helv 5 0 R >> >> >> >>",
        b"<< /Type /Pages /Kids [3 0 R 10 0 R] /Count 2 >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612.5 792.25]"
        b" /TrimBox [10.5 10.25 600.75 780.5] /UserUnit 1.5"
        b" /Resources << /Font << /F1 5 0 R /T3 7 0 R >> >> /Contents 4 0 R /Annots [6 0 R 9 0 R] >>",
        stream_object(
            "",
            b"BT /F1 12.5 Tf 0.25 Tc 72.5 700.25 Td (Hello world) Tj ET\n"
            b"BT /T3 10.5 Tf 72.5 650.5 Td (aa) Tj ET",
        ),
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
        b"<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /V (value) /F 4 /P 3 0 R"
        b" /Rect [100.5 600.25 300.75 620.5] /DA (/Helv 10.5 Tf 0 g) >>",
        b"<< /Type /Font /Subtype /Type3 /FontBBox [0 0 750 750] /FontMatrix [0.001 0 0 0.001 0 0]"
        b" /CharProcs << /a 8 0 R >> /Encoding << /Type /Encoding /Differences [97 /a] >>"
        b" /FirstChar 97 /LastChar 97 /Widths [750.5] /Resources << >> >>",
        stream_object("", b"750.5 0 0 0 750 750 d1 0 0 750 750 re f"),
        b"<< /Type /Annot /Subtype /Link /Rect [72.5 690.25 140.75 712.5]"
        b" /A << /S /URI /URI (https://example.com/) >> >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300.5 400.25] >>",
    ]
)


def _edit_real_number_pdf() -> Tuple:
    """Read and edit through QPDF's page, annotation and form helpers, then write."""
    with (
        PdfEditor(source=REAL_NUMBER_PDF) as editor,
        PdfEditor(source=REAL_NUMBER_PDF) as other,
    ):
        page = editor.get_page(page_no=1)
        boxes = [(r.x0, r.y0, r.x1, r.y1) for r in (page.mediabox, page.trimbox)]
        read = (boxes, page.user_unit, er.fields(editor))
        editor.update_form_field_values(fields={"name": "2.5"})
        editor.overlay_page(page_no=1, source_page=other.get_page(page_no=1), fit=True)
        editor.scale_page(page_no=1, sx=1.5, sy=0.75)
        edited = er.fields(editor)
        editor.flatten_annotations()
        # QPDF's /ID changes with every write
        written = re.sub(
            rb"/ID \[<[0-9a-f]+><[0-9a-f]+>\]", b"/ID", bytes(editor.to_bytes())
        )
    return read, edited, written


class TestEditorUnderCommaLocale:
    @requires_comma_locale
    def test_edit_matches_c_locale_and_keeps_the_locale(self):
        locale.setlocale(locale.LC_NUMERIC, "C")
        expected = _edit_real_number_pdf()

        with hostile_locale():
            actual = _edit_real_number_pdf()
            assert locale.setlocale(locale.LC_NUMERIC) == COMMA_LOCALE
            assert locale.localeconv()["decimal_point"] == ","

        assert actual[0] == expected[0]
        assert actual[1] == expected[1]
        assert actual[2] == expected[2]


# ---------------------------------------------------------------------------
# Importing docling_pdf
# ---------------------------------------------------------------------------


class TestImportKeepsLocale:
    """Importing docling_pdf leaves the process locale alone."""

    @requires_comma_locale
    def test_import_keeps_numeric_locale(self):
        code = (
            "import locale; "
            f"locale.setlocale(locale.LC_NUMERIC, {COMMA_LOCALE!r}); "
            "import docling_pdf; "
            "print(locale.setlocale(locale.LC_NUMERIC))"
        )
        result = subprocess.run(
            [sys.executable, "-c", code], check=True, capture_output=True, text=True
        )
        assert result.stdout.splitlines()[-1] == COMMA_LOCALE
