# Upstream port: the chores lane (#514, #506, #491, #493's tooling)

Second-lane agent of the upstream port (L270), per the owner's Q123 answer (L269). Scoping:
`review/upstream-port-scoping.md` §1, §6 Q123.

## Commits

| Commit | What |
|---|---|
| A `chore(deps): filelock 4.3.3, pypdf 6.21.4 …` | #514 and the pypdf part of #506 |
| B `chore(benchmarks): port the quality-refresh script …` | #491's script and #493's changes to that tooling, plus this report |

## A: dependency bumps

- **#514:** `uv lock --upgrade-package filelock==4.3.3` (4.2.4 → 4.3.3, upstream's version; a plain
  `--upgrade-package filelock` would take 4.4.2, which upstream does not use).
- **#506, pypdf part:** the dev group pins `pypdf==6.21.4` (upstream wrote `>=6.21.4`; docling-pdf keeps the exact
  pin because pypdf is the compatibility reference, `docs/editing.md`). `tests/test_unit_pdf_compat.py` drops pypdf's
  new `xref_stream_maximum_entries` keyword from `PdfReader.__init__`'s expected signature, as upstream does.
  `docs/editing.md` names 6.21.4 and says why the keyword is missing. `uv lock --upgrade-package pypdf`.
- **#506, not ported:** the docling-core ≥ 2.109 bump (docling-pdf does not depend on docling-core: no
  `docling-core` in `pyproject.toml` or `uv.lock`); `scripts/tools/checkout_pr.sh`, `push_pr.sh`,
  `docs/maintainers.md` (Q123: docling-parse's contributor workflow); the rest of upstream's lock refresh (it follows
  upstream's own dependency set).

Test: `tests/test_unit_pdf_compat.py` with pypdf 6.21.4 and filelock 4.3.3 in a separate venv, against a docling-pdf
built from a `git archive` of `ac9cfec`: 42 passed. The same file at `ac9cfec` fails one case
(`PdfReader.__init__`) with pypdf 6.21.4, so the test change is needed.

## B: the quality-refresh script

Ported from upstream's final state (`upstream/main`, i.e. #491 plus #493's changes):

| File | Change |
|---|---|
| `scripts/benchmarking/run_quality_refresh.py` | new; upstream's file on docling-pdf's API: `import docling_pdf as dp`, `ExtractionMode` from `run_text_extraction_quality.py` (docling-pdf's enum, 5b.5) for `PdfExtractionMode`, `dp.set_log_level(dp.LogLevel.fatal)` for `pdf_parsers.pdf_parser("fatal")`, renderer and package name `docling-pdf`, the extension digest from `docling_pdf._native`; `docling-core` dropped from the recorded packages (not installed with docling-pdf, `importlib.metadata.version` would fail) |
| `scripts/benchmarking/refresh_quality_benchmarks.sh` | new; upstream's launcher unchanged (`uv run --project <repo> --locked --group perf`) |
| `scripts/benchmarking/run_text_extraction_quality.py` | #491: `extract_pages` takes a backend map, `write_text_artifact` split out of `save_text`, `write_histogram` takes a title and imports matplotlib lazily; #493: 100-bin log-scale histogram. Merged three-way onto docling-pdf's 5b.5 version (`ExtractionMode`, `editor_text`) |
| `scripts/benchmarking/run_quality_benchmarking.py` | #493: `PageJob.visualization_pdf_name` names the above-tolerance panels `<delta>-<file>-<page>.png` |
| `tests/rendering_regression.py` | #493: `write_comparison_visualization(output_path=...)`, used by the line above (three lines; the core lane's #493 agent can skip this hunk) |
| `scripts/benchmarking/README.md` | #491 and #493's "Quality benchmarking" text |
| `.gitignore` | #491: un-ignore `docs/quality_benchmarks/latest/*.png` and `docs/quality_benchmarks/bo[0-9]*/*.png` |

Not ported now: #491's and #493's `docs/quality_benchmarks.md` and `docs/quality_benchmarks/bo20/`, `bo767/` (the page
is written by the bo20 run below, so it shows docling-pdf's own numbers); #493's CI workflow changes (Q123).

Checks: `ruff format --check`, `ruff check` on the changed Python files, `mypy tests scripts` (140 files, no issue),
`uv lock --check`, and `tests/test_unit_text_extraction_quality.py` (7 passed), all on HEAD plus these changes. The
repository hooks run ruff on whole folders (`pass_filenames: false`), which would format the core lane's open edits,
so the same tools ran on these files only, as the lane rule asks.

Smoke test: `run_quality_refresh.py <2 PDFs> --mode both --text-backends pypdfium2,pypdf` on two BO767 PDFs (4 pages)
with the snapshot build: render, text, report, `publication/` (summary, histograms, four panels, text excerpts) all
written, in 19 s, mostly fixed cost (matplotlib, panels). `publish_docs` was run against a scratch `docs/` with the
marker: it copies the publication to `quality_benchmarks/bo20/` and adds the link under the marker. The published
files hold no local paths (the dataset line shows the HF repository and revision, the hardware line shows the OS
version and CPU count only).

## The bo20 run (after the core lane, L270)

bo20 is the Hugging Face dataset `docling-project/performance-dataset-bo20` at
`65b9971b3fa939fe4ef89be678237e6928049b67` (the performance launcher's pin): 20 PDFs, 496 pages, **359 MB** of
PDFs (`allow_patterns=["pdf/**"]`). It is not in the local HF cache yet; the script downloads it. Expected time:
about 5 to 15 minutes on a 16-CPU Mac plus the download (an estimate from the smoke run, not a measurement).

Steps, from the repository root, once the core lane's binaries are in the tree:

1. Run, with `UV_NO_SYNC=1` so `uv run` does not re-install the editable project:
   `UV_NO_SYNC=1 ./scripts/benchmarking/refresh_quality_benchmarks.sh --dataset bo20 --mode=both --scale 2 --text-backends pypdfium2 --output-dir ./scratch-quality-bo20`
2. Rewrite the top of `docs/quality_benchmarks.md` in the shape of upstream's page, for docling-pdf and bo20 only:
   what is compared (docling-pdf against PDFium, every page of BO20), how quality is measured, a BO20 section with the
   four histograms from `quality_benchmarks/bo20/`, a **BO767** heading that says "Not measured on docling-pdf"
   (backlog B119) with no numbers or images, the reproduce commands for bo20, and a "Detailed reports" section holding
   the `<!-- quality-benchmark-results -->` marker. No upstream number or image is copied. The existing regression
   sections stay or go as the owner decides (upstream replaced them).
3. Publish: `UV_NO_SYNC=1 ./scripts/benchmarking/refresh_quality_benchmarks.sh --from-run ./scratch-quality-bo20 --update-docs`
   (writes `docs/quality_benchmarks/bo20/` and the link under the marker). Scan `bo20/index.md` for private data
   before committing.

## bo20 run

Run at `7137409` (the core lane done, L275) with the in-tree binaries (`docling_pdf/`, agent 3's build of `fe13378`;
no C++ change since; the run records the extension's SHA-256 `3470243a…`):
`UV_NO_SYNC=1 ./scripts/benchmarking/refresh_quality_benchmarks.sh --dataset bo20 --mode=both --scale 2 --text-backends pypdfium2 --output-dir ./scratch-quality-bo20`,
then `--from-run ./scratch-quality-bo20 --update-docs`. **41 s** wall (the dataset was already in the HF cache, so
no download).

Results against PDFium, 496 of 496 pages, 0 unavailable PDFs, 0 size mismatches:

| | Mean | Median | Maximum |
|---|---:|---:|---:|
| Normalized pixel delta | 0.0076 | 0.0067 | 0.0592 |
| Mean absolute error | 1.4023 | 1.2597 | 11.3270 |
| Plain token F1 | 0.9340 | 0.9856 | |
| Layout token F1 (position F1 0.2211) | 0.9367 | 0.9866 | |

31 pages are above the reporting tolerance; the eight worst are all in `1375277.pdf`.

Worth knowing: every number matches upstream's own bo20 page (#493) to four decimals, and the two histogram PNGs
compared are byte-identical. They were measured, not copied: the CSVs name `docling-pdf` as the renderer, the
metadata records `7137409` and the in-tree extension, and the example panels differ from upstream's (they carry
docling-pdf's label). This fits the port's goal of rendering and extracting like upstream main.

The page: `docs/quality_benchmarks.md` now starts with docling-pdf's bo20 sections (method, the four histograms,
"BO767: Not measured on docling-pdf yet" (backlog B119), the reproduce commands, the generated
`quality_benchmarks/bo20/index.md` link under the marker). Kept as they were, below a heading "Earlier results on the
regression suite" (upstream dropped them; the owner decides later): "Text extraction agreement" (pypdf F1 histograms
on the regression page selection) and "Rendering quality" with its subsections Reproducing, How to read a
visualisation, Metrics, Summary, The tail (five page or colour-space write-ups) and Per-page results.
`update_performance_docs.py --check` passes.
