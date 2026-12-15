#!/usr/bin/env python
"""Tests for threaded parse-and-render mode."""

import glob
import os
from pathlib import Path
from types import TracebackType
from typing import Any

import pytest

import docling_pdf as dp
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.groundtruth_io import (
    groundtruth_exists,
    load_segmented_page,
    must_write_reference,
)
from tests.pdf_builder import RenderedPage, render_results, visible_image_boxes
from tests.rendering_regression import (
    ImageTolerance,
    compare_bitmap_artifacts,
    compare_images,
    compare_render_instructions,
    format_image_comparison_table,
    image_comparison_failed,
    measure_image_comparison,
    renderer_groundtruth_exists,
    write_renderer_groundtruth,
)
from tests.test_regression_parse import (
    GROUNDTRUTH_FOLDER,
    REGRESSION_FOLDER,
    segmented_page,
    verify_SegmentedPdfPage,
)

RENDERER_IMAGE_TOLERANCE = ImageTolerance(
    pixel_threshold=12,
    mean_abs_error=10.0,  # cut-off that works on the CI. would be better ~2-3
    changed_pixels_ratio=0.15,  # cut-off that works on the CI, would be better ~0.02
)

# Documents whose CJK text is drawn with a face that is not in the PDF.
#
# They name fonts nobody outside their country of origin has -- /Batang,
# /Gulim, /宋体, /楷体_GB2312, /HGMarugothicMPRO -- and embed none of them, so
# the renderer must substitute. What it substitutes is a property of the host:
# macOS, where this groundtruth was written, has Hiragino / AppleGothic /
# PingFang; Linux has Noto CJK. Two different typefaces drawing the same page
# differ far more than a rendering change ever would, and no amount of work on
# our side converges them -- see .plans/completed/cjk_system_font_fallback_freetype.md.
#
# They are still compared, at a tolerance wide enough for the substitution and
# no wider, so a page that stops rendering CJK at all (which is what a host
# with no loadable CJK face produces: a grid of .notdef boxes) still fails.
# Everything else keeps the tight tolerance; loosening it globally would have
# retired the signal on the ~200 pages that do not substitute anything.
FONT_SUBSTITUTED_DOCUMENTS = frozenset(
    {
        "1019970077588-3.pdf",
        "1020000079773-1.pdf",
        "1020000086635-2.pdf",
        "1020010076157-4.pdf",
        "11273518440839632455_002.pdf",
        "15523818099946337472-5.pdf",
        "2020020019307-7.pdf",
        "4d0b77de7cfa5295_0005.pdf",
        "7829021aca2be7b4_0002.pdf",
    }
)

SUBSTITUTED_FONT_IMAGE_TOLERANCE = ImageTolerance(
    pixel_threshold=12,
    mean_abs_error=20.0,
    changed_pixels_ratio=0.30,
)


def _image_tolerance_for(document: str) -> ImageTolerance:
    if document in FONT_SUBSTITUTED_DOCUMENTS:
        return SUBSTITUTED_FONT_IMAGE_TOLERANCE
    return RENDERER_IMAGE_TOLERANCE


def _write_matplotlib_table_repro_pdf(path: Path, linewidth: float = 0.4) -> None:
    matplotlib = pytest.importorskip("matplotlib")
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, ax = plt.subplots(figsize=(8.27, 11.69))
    ax.axis("off")
    ax.text(
        0.5,
        0.95,
        "Contacts available for customer meetings",
        ha="center",
        fontsize=14,
    )
    rows = [
        ["Area of expertise", "Product Management", "Product Marketing"],
        ["Document Cloud", "Vamsi Vutukuru", "Nora Yau"],
        ["Acrobat", "Alex Chen", "Maria Lopez"],
        ["Sign", "Sam Patel", "Lena Frei"],
    ]
    table = ax.table(
        cellText=rows[1:],
        colLabels=rows[0],
        loc="center",
        cellLoc="center",
    )
    table.auto_set_font_size(False)
    table.set_fontsize(11)
    table.scale(1, 2.2)
    for cell in table.get_celld().values():
        cell.set_linewidth(linewidth)
    fig.savefig(path)
    plt.close(fig)


def test_matplotlib_table_repro_renders_subpixel_ruling_lines(tmp_path: Path):
    pdf_path = tmp_path / "table_repro.pdf"
    _write_matplotlib_table_repro_pdf(pdf_path, linewidth=0.4)

    result = render_results(
        str(pdf_path), page_numbers=[1], decode={"keep_glyphs": True}, scale=1.0
    )[1]

    subpixel_shapes = [
        shape
        for shape in result.page.shapes()
        if 0.0 < shape.line_width < 1.0 and len(shape.x) >= 4
    ]
    assert len(subpixel_shapes) >= 12

    image = result.get_image().convert("RGB")
    dark_pixels = 0
    for y in range(image.height // 3, image.height * 2 // 3):
        for x in range(image.width // 8, image.width * 7 // 8):
            pixel = image.getpixel((x, y))
            assert isinstance(pixel, tuple)
            r, g, b = pixel[:3]
            if max(r, g, b) < 160:
                dark_pixels += 1

    assert dark_pixels > 500


def test_inline_image_mask_renders_dotted_blue_separator():
    pdf_path = (
        Path("tests/data/regression")
        / "dln_5db56eedc88aada588e42fcd8795b61cef1b384b57f66e86a11803530534b02c.pdf"
    )

    result = render_results(
        str(pdf_path), page_numbers=[1], decode={"keep_glyphs": True}, scale=2.0
    )[1]

    # the visible images, each by its visible box where it has one
    separator_masks = [
        image
        for image, box in zip(
            [i for i in result.page.images() if i.is_visible],
            visible_image_boxes(result.page),
            strict=True,
        )
        if abs(box.b - 610.5) < 0.01 and abs(box.t - 611.5) < 0.01
    ]
    assert len(separator_masks) == 2
    assert sorted(mask.image_width for mask in separator_masks) == [509, 1992]

    image = result.get_image().convert("RGB")
    blue_pixels = 0
    dark_pixels = 0
    for y in range(360, 363):
        for x in range(140, 1150):
            pixel = image.getpixel((x, y))
            assert isinstance(pixel, tuple)
            r, g, b = pixel[:3]
            if b > 120 and r < 100 and g > 40:
                blue_pixels += 1
            if (r + g + b) / 3 < 245:
                dark_pixels += 1

    assert blue_pixels > 300
    assert dark_pixels > 500


def test_render_reference_documents_from_filenames():
    """Render all regression PDFs and verify parse output against groundtruth:
    the native comparator on renderable requests."""
    pdf_docs = sorted(glob.glob(REGRESSION_FOLDER))
    assert len(pdf_docs) > 0, "len(pdf_docs)==0 -> nothing to test"

    dp.set_log_level(dp.LogLevel.fatal)
    parser = dp.Parser(threads=4, max_pending_results=32)

    test_results: list[tuple[str, str, str, bool, str]] = []
    first_failure: tuple[BaseException, TracebackType | None] | None = None

    for pdf_doc_path in pdf_docs:
        rname = os.path.basename(pdf_doc_path)
        try:
            doc = parser.load(dp.Source.from_file(pdf_doc_path))
        except Exception as exc:
            if first_failure is None:
                first_failure = (exc, exc.__traceback__)
            test_results.append((rname, "N/A", "parser", False, str(exc)))
            continue

        # restricted documents never render the pages that are not verified
        selection = PARSER_PAGE_RESTRICTIONS.get(rname)
        options: dict[str, Any] = {"keep_glyphs": True, "eager": dp.RenderConfig()}
        request = (
            dp.PageRequest.all(doc, True, **options)
            if selection is None
            else dp.PageRequest.pages(doc, selection, True, **options)
        )
        pages: dict[int, Any] = {}
        for result in parser.run([request]):
            if result:
                pages[result.page_number] = result.page
                assert RenderedPage(result.page).get_image().mode == "RGBA"
            else:
                err = AssertionError(str(result.error))
                if first_failure is None:
                    first_failure = (err, err.__traceback__)
                test_results.append(
                    (rname, str(result.page_number), "render", False, str(result.error))
                )
        parser.unload(doc)

        if not pages:
            err = AssertionError(f"No results found for {pdf_doc_path}")
            if first_failure is None:
                first_failure = (err, err.__traceback__)
            test_results.append((rname, "N/A", "render", False, str(err)))
            continue

        for page_no, pred_page in sorted(pages.items()):
            fname = os.path.join(
                GROUNDTRUTH_FOLDER, rname + f".page_no_{page_no}.py.json"
            )

            if not groundtruth_exists(fname):
                err = AssertionError(f"missing groundtruth file: {fname}")
                if first_failure is None:
                    first_failure = (err, err.__traceback__)
                test_results.append((rname, str(page_no), "all", False, str(err)))
                continue

            failures = []
            try:
                verify_SegmentedPdfPage(
                    load_segmented_page(fname),
                    segmented_page(pred_page),
                    filename=fname,
                )
            except Exception as exc:
                failures = [("all", str(exc))]
            for part, msg in failures:
                err = AssertionError(msg)
                if first_failure is None:
                    first_failure = (err, err.__traceback__)
                test_results.append((rname, str(page_no), part, False, msg))
            if not failures:
                test_results.append((rname, str(page_no), "all", True, ""))
        del pages

    parser.close()
    failed = [
        (doc, page, mode, err) for doc, page, mode, ok, err in test_results if not ok
    ]
    if first_failure is not None:
        failure, tb = first_failure
        raise failure.with_traceback(tb)

    # assert on the count: `assert not failed` would inline every error message
    # of every failing page into the pytest report
    num_failed = len(failed)
    assert num_failed == 0, f"{num_failed} page(s) failed: " + ", ".join(
        f"{doc}@{page}[{mode}]" for doc, page, mode, _ in failed
    )


@pytest.mark.groundtruth
def test_rendered_pages_match_groundtruth(update_groundtruth: bool):
    """Compare Blend2D threaded-render output with renderer groundtruth artifacts."""
    pdf_docs = sorted(glob.glob(REGRESSION_FOLDER))
    assert len(pdf_docs) > 0, "len(pdf_docs)==0 -> nothing to test"

    # the route the references were written on: glyphs kept, an eager render at
    # scale 2 (which also sets the image decode resolution)
    dp.set_log_level(dp.LogLevel.fatal)
    parser = dp.Parser(threads=4, max_pending_results=32)
    options: dict[str, Any] = {
        "keep_glyphs": True,
        "eager": dp.RenderConfig(scale=2.0),
    }

    checked_pages = 0
    first_failure: tuple[BaseException, TracebackType | None] | None = None
    failures: list[str] = []
    image_comparisons = []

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
            page_no = page_result.page_number
            if not page_result:
                err = AssertionError(str(page_result.error))
                if first_failure is None:
                    first_failure = (err, err.__traceback__)
                failures.append(f"{rname}@{page_no}[render]")
                continue

            result = RenderedPage(page_result.page, scale=2.0)
            try:
                if must_write_reference(
                    renderer_groundtruth_exists(rname, page_no),
                    update_groundtruth,
                    f"render reference of {rname}@{page_no}",
                ):
                    write_renderer_groundtruth(rname, page_no, result)
                else:
                    compare_render_instructions(rname, page_no, result)
                    compare_bitmap_artifacts(rname, page_no, result)
                    tolerance = _image_tolerance_for(rname)
                    comparison = measure_image_comparison(
                        rname,
                        page_no,
                        result.get_image(),
                        tolerance=tolerance,
                    )
                    image_comparisons.append(comparison)
                    if image_comparison_failed(comparison, tolerance=tolerance):
                        compare_images(
                            rname,
                            page_no,
                            result.get_image(),
                            tolerance=tolerance,
                        )
            except Exception as exc:
                if first_failure is None:
                    first_failure = (exc, exc.__traceback__)
                failures.append(f"{rname}@{page_no}[groundtruth]")
            else:
                checked_pages += 1
            del result, page_result
        parser.unload(doc)

    parser.close()

    if image_comparisons:
        print(format_image_comparison_table(image_comparisons))

    if first_failure is not None:
        failure, tb = first_failure
        raise failure.with_traceback(tb)

    num_failures = len(failures)
    assert num_failures == 0, f"{num_failures} rendered page(s) failed: " + ", ".join(
        failures
    )
    assert checked_pages > 0
