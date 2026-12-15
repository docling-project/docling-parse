#!/usr/bin/env python
"""Cross-renderer comparison of the Blend2D render path against pypdfium2.

This mirrors `test_rendered_pages_match_groundtruth`, but the reference image is
produced by pypdfium2 instead of being read from the regression dataset. The
two renderers are independent implementations, so the per-page numbers are a
report and not a contract: this is not a pixel correctness gate and never fails
on pixel differences. It fails when docling-pdf cannot render a page, or when
there is nothing to compare at all.

Three-panel visualizations (pypdfium2 | docling-pdf | amplified difference)
are written to `tests/data/visualizations`; `--render-visualizations` selects
whether that happens for every page, only for pages above tolerance, or never.
The same folder gets `histogram_delta.png` and `histogram_mean_abs_error.png`,
the corpus-wide distribution of both headline metrics, unless the mode is
`none`.
"""

import glob
import os
from pathlib import Path
from typing import Any

import pytest

import docling_pdf as dp
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.pdf_builder import RenderedPage
from tests.rendering_regression import (
    RENDER_VISUALIZATION_FOLDER,
    ImageComparison,
    ImageTolerance,
    flatten_on_white,
    format_image_comparison_table,
    image_comparison_failed,
    measure_image_pair,
    render_pypdfium_page,
    write_comparison_visualization,
    write_metric_histogram,
)
from tests.test_regression_parse import REGRESSION_FOLDER

PYPDFIUM_RENDER_SCALE = 2.0

# Not enforced: this is only the cut-off that decides which pages are reported
# as "above tolerance" and, by default, which ones get a visualization written.
PYPDFIUM_IMAGE_TOLERANCE = ImageTolerance(
    pixel_threshold=12,
    mean_abs_error=9.0,
    changed_pixels_ratio=0.09,
)


def _format_visualization_summary(paths: list[Path]) -> str:
    if not paths:
        return f"No comparison visualizations written to {RENDER_VISUALIZATION_FOLDER}."

    lines = [f"Wrote {len(paths)} comparison visualization(s):"]
    lines.extend(f"  {path}" for path in sorted(paths))
    return "\n".join(lines)


def _write_metric_histograms(comparisons: list[ImageComparison]) -> list[Path]:
    """Write the corpus-level distribution of both headline metrics."""
    written = [
        write_metric_histogram(
            [comparison.normalized_delta for comparison in comparisons],
            metric="delta",
            title="normalized_delta vs pypdfium2",
            xlabel="normalized_delta (0 = identical, 1 = maximally different)",
        ),
        write_metric_histogram(
            [comparison.mean_abs_error for comparison in comparisons],
            metric="mean_abs_error",
            title="mean_abs_error vs pypdfium2",
            xlabel="mean_abs_error (0-255 grey levels)",
            threshold=PYPDFIUM_IMAGE_TOLERANCE.mean_abs_error,
            threshold_label="reporting cut-off",
        ),
    ]
    return [path for path in written if path is not None]


@pytest.mark.pypdfium
def test_report_pixel_differences_against_pypdfium(render_visualizations: str) -> None:
    """Report how far the Blend2D render output is from pypdfium2.

    Pixel differences are only reported; a page docling-pdf fails to render
    fails the test.
    """
    pytest.importorskip(
        "pypdfium2",
        reason="pypdfium2 is required for the cross-renderer comparison",
    )

    pdf_docs = sorted(glob.glob(REGRESSION_FOLDER))
    assert len(pdf_docs) > 0, "len(pdf_docs)==0 -> nothing to test"

    dp.set_log_level(dp.LogLevel.fatal)
    parser = dp.Parser(threads=4, max_pending_results=32)
    options: dict[str, Any] = {
        "keep_glyphs": True,
        "eager": dp.RenderConfig(scale=PYPDFIUM_RENDER_SCALE),
    }

    comparisons: list[ImageComparison] = []
    visualizations: list[Path] = []
    above_tolerance: list[str] = []
    skipped: list[str] = []
    render_errors: list[str] = []

    for pdf_doc_path in pdf_docs:
        rname = os.path.basename(pdf_doc_path)
        doc = parser.load(dp.Source.from_file(pdf_doc_path))
        selection = PARSER_PAGE_RESTRICTIONS.get(rname)
        request = (
            dp.PageRequest.all(doc, True, **options)
            if selection is None
            else dp.PageRequest.pages(doc, selection, True, **options)
        )
        for page_result in parser.run([request]):
            _compare_page(
                page_result,
                pdf_doc_path,
                render_visualizations,
                comparisons,
                visualizations,
                above_tolerance,
                skipped,
                render_errors,
            )
        parser.unload(doc)

    parser.close()

    # The histograms summarise the whole run rather than a single page, so they
    # are written for every mode except "none" -- including the default, where
    # only the above-tolerance pages get their own panel.
    if render_visualizations != "none":
        visualizations.extend(_write_metric_histograms(comparisons))

    print(format_image_comparison_table(comparisons))
    print()
    print(_format_visualization_summary(visualizations))

    if above_tolerance:
        print()
        print(
            f"{len(above_tolerance)} of {len(comparisons)} page(s) above the "
            f"pypdfium2 comparison tolerance (reported, not enforced): "
            + ", ".join(sorted(above_tolerance))
        )

    if skipped:
        print()
        print(f"{len(skipped)} page(s) could not be compared: " + ", ".join(skipped))

    assert not render_errors, (
        f"docling-pdf failed to render {len(render_errors)} page(s): "
        + ", ".join(render_errors)
    )
    assert len(comparisons) > 0, "no page could be compared against pypdfium2"


def _compare_page(
    page_result: dp.PageResult,
    pdf_doc_path: str,
    render_visualizations: str,
    comparisons: list[ImageComparison],
    visualizations: list[Path],
    above_tolerance: list[str],
    skipped: list[str],
    render_errors: list[str],
) -> None:
    """One rendered page against pypdfium2 (the test's loop body)."""
    rname = os.path.basename(pdf_doc_path)
    page_no = page_result.page_number
    if not page_result:
        render_errors.append(f"{rname}@{page_no}[{page_result.error}]")
        return

    try:
        reference = render_pypdfium_page(
            pdf_doc_path,
            page_no,
            scale=PYPDFIUM_RENDER_SCALE,
        )
    except Exception as exc:
        skipped.append(f"{rname}@{page_no}[pypdfium2: {exc}]")
        return

    # both renderers must sit on the same page background before the pixels
    # are comparable at all
    rendered = RenderedPage(page_result.page, scale=PYPDFIUM_RENDER_SCALE)
    actual = flatten_on_white(rendered.get_image())
    expected = flatten_on_white(reference)

    comparison = measure_image_pair(
        rname,
        page_no,
        actual,
        expected,
        tolerance=PYPDFIUM_IMAGE_TOLERANCE,
    )
    comparisons.append(comparison)

    failed = image_comparison_failed(
        comparison,
        tolerance=PYPDFIUM_IMAGE_TOLERANCE,
    )
    if failed:
        above_tolerance.append(f"{rname}@{page_no}")

    if render_visualizations == "all" or (
        render_visualizations == "above-tolerance" and failed
    ):
        visualizations.append(
            write_comparison_visualization(
                rname,
                page_no,
                expected,
                actual,
                comparison.normalized_delta,
            )
        )
