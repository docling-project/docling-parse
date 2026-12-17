#!/usr/bin/env python3
"""
Analyze slowest pages from a per-page CSV and extract detailed timings
from docling-pdf to help identify bottlenecks.

Input is a per-page CSV written by `scripts/benchmarking/run_performance_benchmarking.py --pages-csv`.  Rows
carry `backend`, `task` and `threads`, so `--backend`/`--task`/`--threads`
narrow a mixed file down to the series worth drilling into.

What this script does:
  1) Reads a CSV and finds the top N slowest successful pages.
  2) Loads those documents with docling-pdf via the typed pipeline.
  3) Retrieves detailed stage timings from the underlying parser.
  4) Outputs results based on mode:
     --top: CSV with static timings per pdf-page, plus an aggregate breakdown
     --nth: Table with all timings (static + dynamic) showing sum, avg, std, count

Usage examples:
  python scripts/benchmarking/run_performance_analysis.py scripts/benchmarking/results/pages.csv --top 25 --loglevel fatal
  python scripts/benchmarking/run_performance_analysis.py scripts/benchmarking/results/pages.csv --nth 7
  python scripts/benchmarking/run_performance_analysis.py pages.csv --top 25 --task parse --threads 1
"""

from __future__ import annotations

import argparse
import csv
import math
import statistics
import time
from collections import defaultdict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List

from _common import TASK_RENDER, PageRow, ensure_parent_dir, read_page_rows
from tabulate import tabulate

# -------------- Data types --------------

# The engine's fixed timing keys (`pdf_timings::get_static_keys` in
# src/parse/utils/pdf_timings.h); any other key a page reports is dynamic.
# shortcut: a copy of the C++ list, which the native API does not expose;
# update both together.
STATIC_TIMING_KEYS = frozenset(
    {
        "cmap-parse-endbfchar",
        "cmap-parse-endbfrange",
        "cmap-parse-endcodespacerange",
        "cmap-parse-total",
        "content_decode_total",
        "content_parse_interprete_total",
        "create_line_cells",
        "create_line_cells.copy_cells",
        "create_line_cells.remove_duplicate_cells",
        "create_line_cells.sanitize_bbox",
        "create_word_cells",
        "create_word_cells.copy_cells",
        "create_word_cells.erase_spaces",
        "create_word_cells.remove_duplicate_cells",
        "create_word_cells.sanitize_bbox",
        "decode_annots",
        "decode_contents",
        "decode_dimensions",
        "decode_document",
        "decode_fonts",
        "decode_fonts_total",
        "decode_grphs",
        "decode_grphs_total",
        "decode_page",
        "decode_resources",
        "decode_xobjects",
        "decode_xobjects_total",
        "do_form_machinery_total",
        "do_image_total",
        "do_image_total.ccitt",
        "do_image_total.decode_array",
        "do_image_total.indexed",
        "do_image_total.jbig2",
        "do_image_total.jpeg",
        "do_image_total.jpx",
        "do_image_total.soft_mask",
        "extract_annots_json",
        "extract_doc_annotations",
        "extract_structure",
        "font: font-chars",
        "font: font-cmap",
        "font: font-cmap-resources",
        "font: font-cmap-stream-decode",
        "font: init-copy",
        "font: init-metrics",
        "form_parse_interprete_total",
        "interprete_ops_total",
        "parse_stream_total",
        "process_document_from_bytesio",
        "process_document_from_file",
        "qpdf_build_thread_safe_buffer",
        "qpdf_process",
        "render_page",
        "render_page.bitmap",
        "render_page.bitmap.paint",
        "render_page.bitmap.prepare",
        "render_page.bitmap.prepare.convert",
        "render_page.bitmap.prepare.downsample",
        "render_page.get_canvas",
        "render_page.set_size",
        "render_page.shading",
        "render_page.shape",
        "render_page.soft_mask",
        "render_page.text",
        "render_page.text.draw",
        "render_page.text.font_resolve",
        "render_page.text.glyph_metrics",
        "render_page.widget",
        "rotate_contents",
        "sanitise_contents",
        "sanitise_contents.copy_cells",
        "sanitise_contents.sanitize_bbox",
        "sanitize_cells",
        "sanitize_cells.remove_duplicate_cells",
        "sanitize_cells.sanitize_text",
        "sanitize_orientation",
        "to_json_page",
    }
)


@dataclass
class Timings:
    """A page's timings from `Page.timings()`: one summed value per step."""

    data: Dict[str, float] = field(default_factory=dict)

    def get(self, key: str, default: float = 0.0) -> float:
        return self.data.get(key, default)

    def get_static_timings(self) -> Dict[str, float]:
        return {k: v for k, v in self.data.items() if k in STATIC_TIMING_KEYS}

    def get_dynamic_timings(self) -> Dict[str, float]:
        return {k: v for k, v in self.data.items() if k not in STATIC_TIMING_KEYS}


# The parser worker's whole-page steps (5c part 3, L231): outside the decode tree, so not
# counted with the stages below.
WORKER_STEPS = {"make_page_decoder", "page_total"}


@dataclass
class PageTimings:
    filename: str
    page_number: int
    elapsed_original: float
    timings: Timings = field(default_factory=Timings)


DECODE_PAGE_CHILDREN = [
    "to_json_page",
    "extract_annots_json",
    "decode_dimensions",
    "decode_resources",
    "decode_contents",
    "decode_annots",
    "rotate_contents",
    "sanitize_orientation",
    "sanitize_cells",
    "sanitise_contents",
]

RENDER_PAGE_CHILDREN = [
    "render_page.set_size",
    "render_page.text",
    "render_page.bitmap",
    "render_page.shape",
    "render_page.shading",
    "render_page.widget",
    "render_page.get_canvas",
]

TIMING_CHILDREN = {
    "pipeline": [
        "decode_page",
        "create_word_cells",
        "create_line_cells",
        "render_page",
    ],
    "render_page": RENDER_PAGE_CHILDREN,
    "render_page.text": [
        "render_page.text.font_resolve",
        "render_page.text.glyph_metrics",
        "render_page.text.draw",
    ],
    "decode_page": DECODE_PAGE_CHILDREN,
    "sanitize_cells": [
        "sanitize_cells.remove_duplicate_cells",
        "sanitize_cells.sanitize_text",
    ],
    "sanitise_contents": [
        "sanitise_contents.copy_cells",
        "sanitise_contents.sanitize_bbox",
    ],
    "create_line_cells": [
        "create_line_cells.copy_cells",
        "create_line_cells.sanitize_bbox",
        "create_line_cells.remove_duplicate_cells",
    ],
    "decode_contents": [
        "content_decode_total",
        "content_parse_interprete_total",
        "interprete_ops_total",
        "decode_xobjects_total",
        "decode_grphs_total",
        "decode_fonts_total",
        "parse_stream_total",
        "form_parse_interprete_total",
        "do_form_machinery_total",
        "do_image_total",
    ],
    "do_image_total": [
        "do_image_total.jpeg",
        "do_image_total.jpx",
        "do_image_total.jbig2",
        "do_image_total.ccitt",
        "do_image_total.indexed",
        "do_image_total.decode_array",
        "do_image_total.soft_mask",
    ],
    "decode_fonts_total": [
        "font: init-copy",
        "font: init-metrics",
        "font: font-cmap",
        "font: font-cmap-stream-decode",
        "font: font-cmap-resources",
        "font: font-chars",
    ],
    "font: font-cmap": ["cmap-parse-total"],
    "cmap-parse-total": [
        "cmap-parse-endbfchar",
        "cmap-parse-endbfrange",
        "cmap-parse-endcodespacerange",
    ],
}

TOP_LEVEL_TIMING_KEYS = set(TIMING_CHILDREN["pipeline"])
NESTED_TIMING_KEYS = {
    child
    for parent, children in TIMING_CHILDREN.items()
    if parent != "pipeline"
    for child in children
}


# -------------- IO helpers --------------


def get_sorted_candidates(
    rows: List[PageRow],
    min_sec: float | None = None,
    *,
    backend: str | None = None,
    task: str | None = None,
    threads: int | None = None,
) -> List[PageRow]:
    """Successful pages sorted by elapsed time descending."""
    cands = [
        r
        for r in rows
        if r.success and r.page_number > 0 and math.isfinite(r.elapsed_s)
    ]
    if backend is not None:
        cands = [r for r in cands if r.backend == backend]
    if task is not None:
        cands = [r for r in cands if r.task == task]
    if threads is not None:
        cands = [r for r in cands if r.threads == threads]
    if min_sec is not None:
        cands = [r for r in cands if r.elapsed_s >= min_sec]
    cands.sort(key=lambda r: r.elapsed_s, reverse=True)
    return cands


def timestamped_out_path(prefix: str = "analysis") -> Path:
    ts = time.strftime("%Y%m%d-%H%M%S")
    return Path("scripts") / "benchmarking" / "results" / f"{prefix}_{ts}.csv"


# -------------- Config helpers --------------


def _add_bool_value_arg(
    parser: argparse.ArgumentParser,
    name: str,
    *,
    default: bool,
    help: str,
) -> None:
    parser.add_argument(
        f"--{name}",
        choices=["true", "false"],
        default="true" if default else "false",
        help=f"{help} (default: {str(default).lower()})",
    )


def _arg_was_passed(argv: List[str], name: str) -> bool:
    option = f"--{name}"
    return any(arg == option or arg.startswith(f"{option}=") for arg in argv)


def _parse_bool_arg(value: str) -> bool:
    return value.lower() == "true"


def _decode_options_from_args(args: argparse.Namespace) -> dict[str, bool]:
    return {
        "keep_char_cells": _parse_bool_arg(args.keep_char_cells),
        "keep_shapes": _parse_bool_arg(args.keep_shapes),
        "keep_bitmaps": _parse_bool_arg(args.keep_bitmaps),
        "create_word_cells": _parse_bool_arg(args.create_word_cells),
        "create_line_cells": _parse_bool_arg(args.create_line_cells),
    }


def _materialization_options_from_args(args: argparse.Namespace) -> dict[str, bool]:
    return {
        "materialize_char_cells": _parse_bool_arg(args.materialize_char_cells),
        "materialize_word_cells": _parse_bool_arg(args.materialize_word_cells),
        "materialize_line_cells": _parse_bool_arg(args.materialize_line_cells),
        "materialize_shapes": _parse_bool_arg(args.materialize_shapes),
        "materialize_bitmaps": _parse_bool_arg(args.materialize_bitmaps),
        "materialize_bitmap_bytes": _parse_bool_arg(args.materialize_bitmap_bytes),
    }


def _request_options(
    decode_options: dict[str, bool], materialization_options: dict[str, bool]
) -> dict[str, bool]:
    """The native `PageRequest` options for the decode and materialize switches.

    A materialized kind is computed, as before; the native page has no
    separate materialize step (it built docling-core objects).
    """
    keep_bitmaps = (
        decode_options["keep_bitmaps"] or materialization_options["materialize_bitmaps"]
    )
    return {
        "keep_char_cells": decode_options["keep_char_cells"]
        or materialization_options["materialize_char_cells"],
        "create_word_cells": decode_options["create_word_cells"]
        or materialization_options["materialize_word_cells"],
        "create_line_cells": decode_options["create_line_cells"]
        or materialization_options["materialize_line_cells"],
        "keep_shapes": decode_options["keep_shapes"]
        or materialization_options["materialize_shapes"],
        "keep_bitmaps": keep_bitmaps,
        "keep_image_bytes": keep_bitmaps
        and materialization_options["materialize_bitmap_bytes"],
    }


def print_effective_config(request_options: dict[str, bool]) -> None:
    rows = [[key, str(value).lower()] for key, value in sorted(request_options.items())]
    print("\nEffective page request options:")
    print(tabulate(rows, headers=["field", "value"]))


# -------------- Timing extraction --------------


def _resolve_render_scale(csv_path: Path, args) -> float | None:
    """Render replay scale, or None to analyse decode-only.

    Explicit --render wins. Otherwise turn it on when the rows being analysed
    are render rows, since analysing those without rendering reports a fraction
    of the time the CSV recorded and silently omits the dominant stage.
    """
    if args.render is not None:
        return float(args.render)

    if args.task == "parse":
        return None

    try:
        tasks = {r.task for r in read_page_rows(csv_path)}
    except Exception:
        return None

    if tasks == {TASK_RENDER}:
        print(
            "CSV holds only render rows: replaying through the render pipeline "
            "at scale 2.0 (override with --render SCALE, disable with "
            "--task parse)."
        )
        return 2.0

    return None


def analyze_pages_threaded(
    pages_by_file: Dict[str, List[PageRow]],
    request_options: dict[str, Any],
    scale: float | None,
    loglevel: str,
) -> List[PageTimings]:
    """Re-run the selected pages through the native parser, one worker.

    With `scale`, through the *render* pipeline: analysing a render CSV
    without rendering reports only decoding and leaves rasterisation -- the
    majority of the time in that CSV -- unaccounted. Without it, decode only,
    and the timings are the page decoder's own. One worker keeps the per-page
    timings free of contention.
    """
    import docling_pdf as dp

    dp.set_log_level(getattr(dp.LogLevel, loglevel))
    eager = None if scale is None else dp.RenderConfig(scale=scale)
    if eager is not None:  # a renderable request must keep what the renderer draws
        request_options = dict(request_options, keep_shapes=True, keep_bitmaps=True)

    results: List[PageTimings] = []
    for filename, pages in pages_by_file.items():
        wanted = sorted({r.page_number for r in pages})
        elapsed_by_page = {r.page_number: r.elapsed_s for r in pages}
        parser = dp.Parser(threads=1, max_pending_results=4)
        # Only a load or page-selection failure gives empty rows, as the legacy
        # load did; option and run errors propagate.
        try:
            doc = parser.load(dp.Source.from_file(filename))
            loaded = 1 <= wanted[0] and wanted[-1] <= parser.page_count(doc)
        except dp.Error:
            loaded = False
        if not loaded:
            for r in pages:
                results.append(
                    PageTimings(
                        filename=r.doc_key,
                        page_number=r.page_number,
                        elapsed_original=r.elapsed_s,
                    )
                )
            continue

        request = dp.PageRequest.pages(
            doc, wanted, eager is not None, eager=eager, **request_options
        )
        timings_by_page = {
            result.page_number: (
                Timings(
                    {
                        t.step: t.seconds
                        for t in result.page.timings()
                        if t.step not in WORKER_STEPS
                    }
                )
                if result
                else Timings()
            )
            for result in parser.run([request])
        }
        for page_no, timings in timings_by_page.items():
            results.append(
                PageTimings(
                    filename=filename,
                    page_number=page_no,
                    elapsed_original=elapsed_by_page.get(page_no, 0.0),
                    timings=timings,
                )
            )

    return results


def analyze_pages(
    csv_path: Path,
    top_n: int | None,
    request_options: dict[str, bool],
    min_sec: float | None = None,
    *,
    nth: int | None = None,
    loglevel: str = "fatal",
    backend: str | None = None,
    task: str | None = None,
    threads: int | None = None,
    render_scale: float | None = None,
) -> List[PageTimings]:
    rows = read_page_rows(csv_path)
    cands = get_sorted_candidates(
        rows, min_sec, backend=backend, task=task, threads=threads
    )

    selected: List[PageRow] = []
    # If nth is specified, analyze only that single page
    if nth is not None:
        if nth <= 0:
            raise ValueError(f"--nth must be >= 1 (got {nth})")
        if nth > len(cands):
            raise ValueError(
                f"--nth {nth} exceeds number of candidate pages {len(cands)}"
            )
        selected = [cands[nth - 1]]
    elif top_n and top_n > 0:
        selected = cands[:top_n]

    if not selected:
        return []

    # Group target pages by document for efficient load
    pages_by_file: Dict[str, List[PageRow]] = defaultdict(list)
    for r in selected:
        pages_by_file[r.doc_key].append(r)

    # A render CSV has to be replayed through the render pipeline, or the
    # rasterisation it measured stays invisible.
    return analyze_pages_threaded(
        pages_by_file, request_options, render_scale, loglevel
    )


# -------------- Output: --top mode (CSV with static timings) --------------


def ordered_static_timing_keys() -> List[str]:
    ordered: List[str] = []

    def add_children(parent: str) -> None:
        for key in TIMING_CHILDREN.get(parent, []):
            if key not in ordered:
                ordered.append(key)
            add_children(key)

    add_children("pipeline")
    for key in sorted(STATIC_TIMING_KEYS - set(ordered)):
        ordered.append(key)
    return ordered


def write_static_timings_csv(out_path: Path, pages: List[PageTimings]) -> None:
    """Write CSV with static timing keys, one row per page."""
    ensure_parent_dir(out_path)

    timing_keys = ordered_static_timing_keys()

    header = ["filename", "page_number", "elapsed_original_sec", *timing_keys]

    with out_path.open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        for p in pages:
            row = [p.filename, p.page_number, f"{p.elapsed_original:.9f}"]
            for k in timing_keys:
                v = p.timings.get(k, 0.0)
                row.append(f"{v:.9f}" if v else "")
            w.writerow(row)


def print_top_summary(pages: List[PageTimings]) -> None:
    """Print summary for --top mode."""
    if not pages:
        print("No pages analyzed.")
        return

    print(f"\nAnalyzed {len(pages)} pages.")
    print(f"decode_page timing keys: {DECODE_PAGE_CHILDREN}")


def print_aggregate_breakdown(pages: List[PageTimings]) -> None:
    """Average cost and share of each timing bucket across the selection.

    Percentages are branch-local to avoid double-counting nested timers. The
    `% original` column keeps the link to the per-page cost from
    run_performance_benchmarking.py.
    """
    analysed = [p for p in pages if p.timings.data]
    if not analysed:
        return

    total_elapsed = sum(p.elapsed_original for p in analysed)
    totals = {
        key: sum(p.timings.get(key, 0.0) for p in analysed)
        for key in STATIC_TIMING_KEYS
    }

    root_total = sum(totals.get(key, 0.0) for key in TIMING_CHILDREN["pipeline"])
    rows = []
    seen: set[str] = set()

    def add_scope(parent: str) -> None:
        children = TIMING_CHILDREN.get(parent, [])
        sibling_total = sum(totals.get(key, 0.0) for key in children)
        for key in children:
            key_total = totals.get(key, 0.0)
            if key_total <= 0.0:
                continue
            seen.add(key)
            parent_pct = (
                key_total / sibling_total * 100.0 if sibling_total > 0.0 else 0.0
            )
            original_pct = (
                key_total / total_elapsed * 100.0 if total_elapsed > 0.0 else 0.0
            )
            pipeline_pct = key_total / root_total * 100.0 if root_total > 0.0 else 0.0
            rows.append(
                [
                    parent,
                    key,
                    f"{key_total:.6f}",
                    f"{key_total / len(analysed):.6f}",
                    f"{parent_pct:.2f}%",
                    f"{pipeline_pct:.2f}%",
                    f"{original_pct:.2f}%",
                ]
            )

    for scope in TIMING_CHILDREN:
        add_scope(scope)

    for key in sorted(STATIC_TIMING_KEYS - seen - NESTED_TIMING_KEYS):
        key_total = totals.get(key, 0.0)
        if key_total <= 0.0:
            continue
        original_pct = (key_total / total_elapsed * 100.0) if total_elapsed > 0 else 0.0
        rows.append(
            [
                "(unmapped)",
                key,
                f"{key_total:.6f}",
                f"{key_total / len(analysed):.6f}",
                "",
                "",
                f"{original_pct:.2f}%",
            ]
        )

    if not rows:
        return
    print(f"\nTiming breakdown across {len(analysed)} analysed pages:")
    print(
        tabulate(
            rows,
            headers=[
                "scope",
                "timing_key",
                "total_sec",
                "avg_sec",
                "% parent",
                "% pipeline",
                "% original",
            ],
        )
    )
    print(
        "\nPercentages are not meant to sum down the whole table: nested rows are "
        "shown as a share of their parent branch."
    )


# -------------- Output: --nth mode (table with all timings) --------------


def print_nth_table(page: PageTimings) -> None:
    """Print detailed table for a single page with all timings."""
    print(f"\n{'=' * 80}")
    print(f"File: {page.filename}")
    print(f"Page: {page.page_number}")
    print(f"Original elapsed: {page.elapsed_original:.6f} sec")
    print(f"{'=' * 80}\n")

    timings = page.timings

    if not timings.data:
        print("No timing data available.")
        return

    # Collect all timing data with statistics
    table_data = []

    # Get all keys, separating static and dynamic
    all_keys = list(timings.data.keys())
    static_keys = [k for k in all_keys if k in STATIC_TIMING_KEYS]
    dynamic_keys = [k for k in all_keys if k not in STATIC_TIMING_KEYS]

    # Sort each group
    static_keys.sort()
    dynamic_keys.sort()

    def add_timing_row(key: str, is_static: bool):
        """Add a row for the given timing key."""
        values = [timings.get(key, 0.0)]  # the native table sums repeats

        total = sum(values)
        count = len(values)
        avg = total / count if count > 0 else 0.0
        std = statistics.stdev(values) if count > 1 else 0.0

        key_type = "static" if is_static else "dynamic"
        table_data.append(
            [key, key_type, f"{total:.6f}", f"{avg:.6f}", f"{std:.6f}", count]
        )

    # Add static timings first
    for key in static_keys:
        add_timing_row(key, is_static=True)

    # Add separator row if we have both static and dynamic
    if static_keys and dynamic_keys:
        table_data.append(["---", "---", "---", "---", "---", "---"])

    # Add dynamic timings
    for key in dynamic_keys:
        add_timing_row(key, is_static=False)

    # Print table
    headers = ["Timing Key", "Type", "Total (sec)", "Average (sec)", "Std Dev", "Count"]
    print(tabulate(table_data, headers=headers, tablefmt="grid"))

    # Print totals
    print(
        "\nSum of reported static timings "
        f"(nested; not wall time): {sum(timings.get_static_timings().values()):.6f} sec"
    )
    print(
        "Sum of reported dynamic timings "
        f"(nested; not wall time): {sum(timings.get_dynamic_timings().values()):.6f} sec"
    )
    print(f"decode_page timer: {timings.get('decode_page', 0.0):.6f} sec")


# -------------- Main --------------


def main(argv: List[str]) -> int:
    ap = argparse.ArgumentParser(
        description="Analyze slowest pages and extract detailed parser timings"
    )
    ap.add_argument(
        "csv",
        help="Per-page CSV (from scripts/benchmarking/run_performance_benchmarking.py --pages-csv)",
    )
    ap.add_argument(
        "--top",
        type=int,
        default=None,
        help="Analyze top N slowest pages, output CSV with static timings",
    )
    ap.add_argument(
        "--nth",
        type=int,
        default=None,
        help="Analyze the Nth slowest page (1-based), show detailed table",
    )
    ap.add_argument(
        "--min-sec",
        type=float,
        default=None,
        help="Optional minimum elapsed_sec threshold",
    )
    ap.add_argument(
        "--loglevel",
        choices=["fatal", "error", "warning", "info"],
        default="fatal",
        help="Docling parser log level",
    )
    ap.add_argument(
        "--out",
        type=str,
        default=None,
        help=(
            "Output CSV path for --top mode (defaults under "
            "scripts/benchmarking/results)"
        ),
    )
    ap.add_argument("--backend", default=None, help="Keep only this backend")
    ap.add_argument("--task", default=None, help="Keep only this task")
    ap.add_argument(
        "--render",
        nargs="?",
        type=float,
        const=1.0,
        default=None,
        metavar="SCALE",
        help=(
            "Replay the selected pages through the render pipeline instead of "
            "the decode-only one, so the render_page.* timings are reported "
            "alongside decode_page.*. Bare --render uses scale 2.0; pass the "
            "scale the CSV was produced with. Auto-enabled when every selected "
            "row has task=render."
        ),
    )
    ap.add_argument(
        "--threads", type=int, default=None, help="Keep only this thread count"
    )
    _add_bool_value_arg(
        ap,
        "keep-char-cells",
        default=True,
        help="Populate character cells and emit text render instructions",
    )
    _add_bool_value_arg(
        ap,
        "create-word-cells",
        default=False,
        help="Create word cells during decoding",
    )
    _add_bool_value_arg(
        ap,
        "create-line-cells",
        default=False,
        help="Create line cells during decoding",
    )
    _add_bool_value_arg(
        ap,
        "keep-shapes",
        default=False,
        help="Keep vector shape cells",
    )
    _add_bool_value_arg(
        ap,
        "keep-bitmaps",
        default=False,
        help="Keep bitmap resources/cells",
    )
    _add_bool_value_arg(
        ap,
        "materialize-char-cells",
        default=False,
        help="Materialize character cells (native parser: computes them)",
    )
    _add_bool_value_arg(
        ap,
        "materialize-word-cells",
        default=False,
        help="Materialize word cells (native parser: computes them)",
    )
    _add_bool_value_arg(
        ap,
        "materialize-line-cells",
        default=True,
        help="Materialize line cells (native parser: computes them)",
    )
    _add_bool_value_arg(
        ap,
        "materialize-shapes",
        default=False,
        help="Materialize vector shapes (native parser: computes them)",
    )
    _add_bool_value_arg(
        ap,
        "materialize-bitmaps",
        default=True,
        help="Materialize bitmap locations (native parser: computes them)",
    )
    _add_bool_value_arg(
        ap,
        "materialize-bitmap-bytes",
        default=False,
        help="Keep bitmap image bytes when bitmaps are kept",
    )

    args = ap.parse_args(argv)
    if args.task == "parse" and not _arg_was_passed(argv, "materialize-bitmaps"):
        args.materialize_bitmaps = "false"

    request_options = _request_options(
        _decode_options_from_args(args),
        _materialization_options_from_args(args),
    )

    # Validate arguments
    if args.top is None and args.nth is None:
        print("Error: Must specify either --top or --nth")
        return 2

    if args.top is not None and args.nth is not None:
        print("Error: Cannot specify both --top and --nth")
        return 2

    csv_path = Path(args.csv)
    if not csv_path.exists():
        print(f"CSV not found: {csv_path}")
        return 2

    try:
        pages = analyze_pages(
            csv_path,
            top_n=args.top,
            request_options=request_options,
            min_sec=args.min_sec,
            nth=args.nth,
            loglevel=args.loglevel,
            backend=args.backend,
            task=args.task,
            threads=args.threads,
            render_scale=_resolve_render_scale(csv_path, args),
        )
    except ValueError as e:
        print(f"Error: {e}")
        return 2

    if not pages:
        print("No pages met the criteria or failed to parse timings.")
        return 1

    # Output based on mode
    if args.nth is not None:
        # --nth mode: print detailed table
        print_effective_config(request_options)
        print_nth_table(pages[0])
    else:
        # --top mode: write CSV with static timings
        out_path = (
            Path(args.out) if args.out else timestamped_out_path(prefix="analysis")
        )
        write_static_timings_csv(out_path, pages)
        print_top_summary(pages)
        print_effective_config(request_options)
        print_aggregate_breakdown(pages)
        print(f"\nWrote static timings CSV: {out_path}")

    return 0


if __name__ == "__main__":
    import sys

    raise SystemExit(main(sys.argv[1:]))
