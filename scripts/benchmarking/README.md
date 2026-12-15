# Benchmarking tools

For the current publication workflow, use one launcher:

```sh
bash scripts/benchmarking/refresh_performance_benchmarks.sh
# Include cross-package parsing/rendering and repeated measurements:
REPEATS=3 RUN_COMPARISON=1 bash scripts/benchmarking/refresh_performance_benchmarks.sh
```

See [the performance page](../../docs/performance_benchmarks.md) for workload
contracts, timing boundaries and publication placeholders. The launcher rebuilds
the native executable and Python extension, verifies the pinned corpus, runs
each native/replay profile in a fresh process, and writes a unique output bundle.
It does not update the documentation. Full runs can take hours.

| Entry point | Role | Inputs | Outputs |
|---|---|---|---|
| `refresh_performance_benchmarks.sh` | Build and run the publication workflow | Pinned HF dataset; environment settings shown by `--help` | Raw measurements, provenance, generated report and PNGs |
| `run_performance_report.py` | Validate and summarize a launcher bundle | Bundle containing `metadata.json` | `report/summary.md`, CSV tables, PNGs |
| `recover_performance_benchmarks.py` | Resume missing configurations and reuse validated results | Existing bundle; normally invoked through `RECOVER_FROM` | New bundle with linked completed artifacts and resumed results |
| `run_performance_benchmarking_with_docling_settings.py` | Standalone backend replay | PDFs or pinned HF revision | `report.json` and page metadata JSONL |
| `run_performance_benchmarking.py` | Python API scaling and cross-package measurement | PDFs or HF dataset | Console tables and per-page CSV |
| `run_performance_eval.py` | Explore Python comparison page timings | Comparison per-page CSV | Histograms, scaling/correlation PNGs, document statistics |
| `run_performance_analysis.py` | Replay slow pages for detailed native timings | Comparison per-page CSV and original PDFs | Analysis CSV or detailed timing table |
| `run_editing_benchmark.py` | Measure Editor performance at several sizes | Generated PDFs with text, widgets, links and bookmarks | JSONL with open, operation and write times plus peak RSS |
| `run_quality_benchmarking.py` | Compare text and raster quality | PDFs or HF dataset | Quality CSVs and comparison visualizations |
| `run_text_extraction_quality.py` | Compare plain and layout text extraction | PDFs or the pinned regression corpus | F1 histograms and a report with raw text links |

## Editing benchmark

```sh
python scripts/benchmarking/run_editing_benchmark.py \
  --sizes 16 128 512 --samples 3 --iterations 10 > editing.jsonl
```

Run against the locally built extension on macOS or Linux. Each sample runs
in a fresh process with the same logging and font initialization.
The first phase opens the source and initializes the destination when
needed. The second measures the edits or lookups. The third writes one PDF
to disk. RSS is the worker's peak across all three phases. The output holds
medians for each workload and size. Append and append-with-outline each copy
the full source once per sample. The other workloads repeat the selected
operation up to `--iterations` times.

For the PR #467 editing refactor, the comparison used commit `4d4cfd9` and
the Step 6 changes on macOS arm64. Values below are the median operation
times in milliseconds over three samples. Each page contributes one widget,
one link, and one bookmark. The 16-, 128-, and 512-page fixtures contain
134, 1,030, and 4,102 PDF objects respectively.

| Workload | 16 pages | 128 pages | 512 pages | Peak RSS at 512 pages (MiB) |
|---|---:|---:|---:|---:|
| Delete | 0.63 → 0.59 | 3.25 → 3.29 | 12.07 → 12.12 | 49.2 → 49.0 |
| Append | 0.77 → 0.80 | 5.56 → 5.57 | 22.81 → 21.17 | 62.0 → 61.3 |
| Append with bookmarks | 0.86 → 0.90 | 5.80 → 6.01 | 23.61 → 22.17 | 62.8 → 62.2 |
| Form lookup | 3.46 → 0.23 | 68.34 → 2.83 | 877.56 → 31.18 | 54.7 → 54.0 |
| Rotate and extract | 8.17 → 2.24 | 42.76 → 2.80 | 166.50 → 4.92 | 60.3 → 49.8 |
| Encrypted metadata | 173.61 → 0.45 | 195.36 → 2.82 | 269.74 → 10.86 | 54.6 → 50.5 |
| Empty append | 2.22 → 0.01 | 13.33 → 0.02 | 52.98 → 0.02 | 74.9 → 51.0 |

At 512 pages, opening took 2.7–2.9 ms on both revisions. The final write
after rotate and extract rose from 0.93 ms to 13.18 ms, and the write
after encrypted metadata reads rose from 1.24 ms to 15.50 ms. Those operations
now defer serialization to the write phase.

## Text extraction quality

Compare `PdfEditor` and pypdf on the 957 scheduled pages of the pinned
regression corpus. The `perf` group includes the benchmark dependencies.

```sh
uv sync --group perf
uv run --no-sync python scripts/benchmarking/run_text_extraction_quality.py \
  --pinned --output scratch-text-extraction-f1
```

For a local PDF or directory, pass its path in place of `--pinned` and add
`--recursive` to include subdirectories. Choose a new output directory for
each run.

Open `report.md` for a Layout section and a Plain section. Each has an F1
histogram and a page table sorted by descending F1. The table links
directly to `docling.txt` and `pypdf.txt` under the mode, PDF name, and page
number. It also shows the source file name and one-based page number, with
a link to that page of the original PDF. If extraction fails, the row
appears as `N/A` at the bottom and links to the backend's error file.

F1 measures overlap between unique whitespace-delimited tokens after
Unicode NFC normalization. Two empty outputs score 1.0, and one empty
output scores 0.0. The linked text files preserve spacing and reading
order. Lone Unicode surrogates are escaped in the files and replaced with
U+FFFD for scoring.

## Install and rebuild

For individual tools:

```sh
uv sync --group build --group dev --group perf
# Rebuild the extension after C++ changes:
uv run --no-sync python local_build.py
uv run --no-sync cmake --build build --target run_scaling.exe --parallel 8
# The standalone executable finds the assets only through this variable:
export DOCLING_PDF_RESOURCES="$PWD/docling_pdf/pdf_resources"
```

The launcher defaults to `BUILD_MODE=incremental`: existing `build/` and
`externals/` are retained. It configures/builds/installs the Python extension and
checks/builds the standalone executable; CMake recompiles affected targets and
reuses unchanged ones. Both checks run before any measurements.

The launcher checks cached repository, Python, SDK and compiler paths before
dependency synchronization, and again afterwards in case Python changed. An
incompatible cache stops the run with a `BUILD_MODE=clean` instruction.
Use clean mode after SDK/toolchain changes or bundled dependency pin/patch
upgrades: it archives existing directories as `OUT/previous-build` and
`OUT/previous-externals`, then builds from scratch. It selects the current macOS
SDK and preserves old outputs rather than deleting them. Failed
commands print their exit status, log path and final 40 log lines before stopping.
Each experiment displays its number, repetition, backend and thread count. Live
runner output includes its existing page progress bar and is also saved in full.
Completion messages show command elapsed time, separate from benchmark wall time.
The launcher defaults to `BENCHMARK_OUTPUT=compact`: live progress, short run
headers, result tables and error messages remain visible, while repeated config
tables and native timing tables are suppressed. Use `BENCHMARK_OUTPUT=full` to
restore the full benchmark output. Setup/build output is unaffected.

Standalone runners retain their full output by default. All three accept
`--suppress-config`; the native executable also accepts `--suppress-timings`.
With `--enable-timing --suppress-timings`, native timing summaries go to
`<timing-csv>.summary.log`, including exact wall time, stage totals, the timing
tree and slowest pages/documents. The report reads that file when present and
also supports older console-only logs. Timing collection and CSV data are
unchanged. Config suppression retains the replay's untimed parser initialization.

```sh
# Force a fresh dependency and native build when needed.
BUILD_MODE=clean DATASET=bo20 \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh

BENCHMARK_OUTPUT=full DATASET=bo20 \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh
```

The `perf` group includes the five
reference packages, Matplotlib, PDFium and R-tree support. Selected comparison
backends that cannot import are skipped by the old measurement runner; the new
bundle report rejects the resulting incomplete suite.

## Native rendering quick check

```sh
BUILD_MODE=clean THREADS=12 sh ./scripts/benchmarking/refresh_performance_benchmarks.sh --native-render-only
```

The quick check runs native C++ rendering without word or line cell creation.
It uses the default pinned `bo767` corpus and saves metadata, logs, and timing
CSVs under `OUT`. The flag takes precedence over `RUN_COMPARISON` and skips
both Python replays and full-suite reporting.

## Publication bundle and plots

```sh
bash scripts/benchmarking/refresh_performance_benchmarks.sh --help
# Use a new output path; existing paths are rejected to prevent CSV appends.
THREADS=1,4,8 REPEATS=1 OUT=scratch-performance-new-run \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh
```

Choose the corpus with `DATASET=bo20`, `DATASET=bo767` (default), or
`DATASET=bo10k`. Each selects the matching
`docling-project/performance-dataset-<name>` repository and a pinned revision:

| Dataset | Default revision | PDFs | Pages |
|---|---|---:|---:|
| `bo20` | `65b9971b3fa939fe4ef89be678237e6928049b67` | 20 | 496 |
| `bo767` | `221c19e716d6ede5d18fd1560bc938ab19cc1a70` | 767 | 54,730 |
| `bo10k` | `f85e203f95879e2f5d77059a6bfeffe667cd359e` | 10,000 | 213,538 |

```sh
# Smaller corpus and a 12-thread-only run; builds incrementally by default.
DATASET=bo20 THREADS=12 \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh

DATASET=bo10k \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh
```

`DATASET_REVISION` overrides the selected repository's default pin. The requested
revision, resolved commit, repository, file hashes and counts are recorded in
`metadata.json`. Default snapshots are checked against the counts above.
The historical Bo767 snapshot `c684df54de2081a6de1192cee12713b54759c6bb`
contained 753 PDFs / 54,584 pages; its existing reports retain those inputs.
Compare runs with matching corpus revisions and file identities.

## Optional process memory measurements

Memory collection is opt-in on macOS and Linux. `off` retains the existing
execution path; `peak` adds each backend process's OS RSS high-water mark;
`profile` also samples current RSS from a separate monitor. Both modes work for
native scaling, PDFium/Docling settings replay, and cross-package comparisons.

```sh
# OS peaks, without polling for an RSS timeline.
REPEATS=3 THREADS=1,4,8,12 RUN_COMPARISON=0 DATASET=bo20 \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh --memory-mode peak

# OS peaks plus current RSS samples, nominally every 50 ms.
REPEATS=3 THREADS=1,4,8,12 RUN_COMPARISON=0 DATASET=bo20 \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh \
    --memory-mode profile --memory-interval-ms 50
```

`MEMORY_MODE=peak|profile|off` and `MEMORY_INTERVAL_MS=50` are equivalent
environment settings; explicit CLI values take precedence. The interval must
be a positive integer. Shorter intervals add monitoring work. Collection is
optional because its overhead should be measured on the actual workload.
Use matching settings and several repetitions for timing comparisons.

Peaks cover one process and all its threads over its entire lifetime, including
imports, PDF loading, result collection and teardown. They exclude the monitor,
`uv`, and log piping. They are RSS, not allocator/heap usage or the sum of a
process tree. macOS uses `wait4.ru_maxrss` in bytes; Linux uses the same field
converted from KiB. Existing backend timing boundaries are preserved, so the
peak's lifetime is broader than the reported native processing timer. The
monitor's elapsed time is recorded separately and includes polling delay.

Current RSS comes from macOS `proc_pidinfo` or Linux `/proc/PID/statm` in the
external monitor, so native code holding Python's GIL does not stop sampling.
Samples use a monotonic process clock; they include startup and are not aligned
to page events. The OS peak and sampled maximum are separate values: polling
can miss short spikes. A sufficiently short run may produce no samples while
still producing an OS peak. Repeated traces are plotted independently.

With memory enabled, comparison backend/thread series each run in a fresh
Python process. With memory off, comparisons retain their historical shared
process. This changes cache isolation as well as enabling meaningful individual
peaks; do not attribute timing differences between these modes solely to the
sampler. The standalone comparison runner accepts the same two flags. Its
measured series are the registered reference backends and threaded Docling
configurations.

Outputs include:

- Native/replay `*.memory.json` sidecars with PID, executed command, OS peak,
  measurement scope, completion status, method and sample metadata.
- Profile `*.memory.rss.csv` files with elapsed seconds, RSS bytes and PID.
- Comparison `memory/` artifacts alongside series checkpoints, including
  worker requests/results and the corresponding memory sidecars.
- `report/memory_runs.csv`, `memory_summary.csv`, peak-versus-threads figures,
  and per-series RSS timeline figures. In `report/summary.md`, the `Parallel
  Scaling` section contains native and Python scaling tables, followed by
  `Process Memory` with peak-memory tables and figures. Elapsed-time RSS plots
  are in `report/memory_traces.md`, linked from the summary with a return link.

Timing tables use compact task labels, with full descriptions listed once below
each table. Peak-RSS and throughput axes start at `(0, 0)`. Throughput plots
retain measured points and add dashed ideal-scaling guides. For each backend
with multiple counts, the guide starts at the origin and passes through its
lowest measured thread count and throughput. That count is the baseline for
Docling's speedup and parallel efficiency, where it has 100% efficiency.

Missing observations are reported as unavailable. Older replay results already
contain a process peak; reports expose it as `existing`, even with collection
off. This does not manufacture peaks for native/other historical runs or create
a historical timeline. OS peaks remain available in failed-run artifacts for
diagnosis, but failed measurements cannot become successful report rows.
Checkpoint reuse checks memory settings and hashes of sidecars and timelines.

Recovery accepts the same flags:

```sh
uv run --no-sync python scripts/benchmarking/recover_performance_benchmarks.py \
  /absolute/path/to/completed-or-interrupted-bundle \
  --memory-mode profile --memory-interval-ms 50
```

Recovery retains the original native/replay results and their original memory
settings; it measures only new comparison series with the requested settings.
It cannot add memory observations to earlier core runs. Compatible checkpoints
and their memory artifacts are copied together. Changed settings or missing
artifacts cause affected comparisons to be recollected. Existing strict
core-binary/package provenance checks still apply; use a fresh refresh to
measure a newly rebuilt extension. Report regeneration reads saved artifacts
and does not rerun benchmarks.

## Reference preflight, checkpoints and recovery

The perf dependency group pins **PyMuPDF 1.27.2.3**. Version 1.28.2 aborts in
MuPDF display-list construction on **Bo767 `1293644.pdf`, page 3**. The pinned
version was checked on all 453 pages with text extraction, rasterization and PIL
conversion. See [the matching upstream report](https://github.com/pymupdf/PyMuPDF/issues/5149).
When `RUN_COMPARISON=1`, the launcher probes this page in a disposable subprocess
before any corpus measurements if the PDF is present in the selected dataset.
A native abort or timeout fails the preflight with the document/page and package
version, instead of wasting the preceding scaling runs.

Comparison runs checkpoint each completed backend/thread series with its wall
time, page CSV, CSV hash, source/package provenance and input/settings identity.
Saving happens after that series' timer stops. The launcher supplies
`--checkpoint-dir`; standalone comparison runs can use the same option and add
`--resume` to reuse matching complete checkpoints. A failed backend's partial
pages are not treated as a completed measurement.

To recover a failed refresh without repeating completed native/replay measurements:

```sh
RECOVER_FROM=/absolute/path/to/scratch-performance-refresh-RUN \
  bash scripts/benchmarking/refresh_performance_benchmarks.sh
```

Recovery creates a **new** bundle using the source dataset/revision, repetitions,
thread counts, workload settings and comparison enablement. `REPEATS`, `THREADS`,
`DATASET` and `RUN_COMPARISON` environment settings do not override the source.
Memory mode and sampling interval are inherited too; you do not need to repeat
`--memory-mode profile --memory-interval-ms 50` for an originally profiled run.

Each native profile/thread/repetition and each replay backend/thread/repetition
is validated independently. Completed configurations are linked unchanged;
missing or incomplete configurations restart from their beginning. Partial
page-level timings are never combined with a fresh measurement. The original
bundle is untouched: **keep it**, including any earlier bundles it links to.
Recovery prints which configurations it will reuse and which it must run.

Recovery synchronizes dependencies while retaining the installed local project;
it does not rebuild native targets. Machine, Python, core packages, native
binary/extension hashes, QPDF and dataset hashes must match. Resuming core work
also requires unchanged measurement/monitor scripts and recorded runtime
settings (including fallback fonts). Explicit memory flags must match original
core instrumentation while core work remains incomplete. Once core work is
complete, explicit memory flags may change comparison instrumentation.

The original source/build identity remains intact. Resumed replay measurements
have artifact-specific source provenance in `recovered_replay_provenance`, so
unrelated documentation/tooling edits do not invalidate resumed measurements.
Changed measurement scripts still require a new full run. Mid-run commits of
original changes retain the report's exact-patch equivalence validation.

Cross-package comparisons run only if the source requested them. When enabled,
compatible completed checkpoints are reused; changed source/reference versions
or memory settings cause affected comparisons to be recollected. Original
metadata is retained as `original-metadata.json`, and `comparison_provenance`
records the environment for recovered comparisons separately.

If recovery is interrupted, use its newly printed recovery directory as
`RECOVER_FROM` so completed resumed work is retained. `OUT` may select a new output
directory; `BUILD_MODE=clean` is incompatible with recovery because recorded core
binaries must remain unchanged.

You can also inspect the completed core results independently:

```sh
uv run --no-sync python scripts/benchmarking/run_performance_report.py \
  /absolute/path/to/scratch-performance-refresh-RUN --core-only
```

This validates all requested native/replay profiles and writes `report-core/`,
clearly labeling comparisons as excluded. The normal report still requires the
complete comparison suite and rejects missing profiles or mixed provenance.

For a finished comparison whose report failed, regenerate directly without
recovery or benchmark reruns:

```sh
uv run --no-sync python scripts/benchmarking/run_performance_report.py \
  /absolute/path/to/scratch-performance-recovery-RUN
```

A reference series with page errors is listed under **Excluded reference
comparisons**, with attempted/successful/failed page counts. Its timings remain
in `excluded_comparisons.csv`, and document/page/error details are written to
`comparison_errors.csv`. All repetitions of that series are excluded from
performance tables, speedups and figures. Reporting requires full attempted-page
coverage, matching checkpoint provenance and checksums; missing pages and native
errors still fail validation. Original CSVs, checkpoints and metadata are retained.

Native stage timers and CSV output are enabled. Every repetition runs both
`render-only` (word/line cell construction disabled) and `render-with-text`
(both enabled), with separate fresh processes for each profile/thread count.
`run_scaling` runs on the public C++ SDK (`include/docling_pdf.hpp`; step 5c
part 3): one `Parser` per document, each PDF loaded from memory (read before its
timer), a page range per request for `--max-pages`, the render mode as an eager
render, the same queue bound, and the same content read as the replay (word and
line cells, bitmap bounds, both shape queries and an RGB copy of the canvas).
Its per-page `total_s` and `make_page_decoder_s` are the pages' `page_total` and
`make_page_decoder` timing steps. The CSV schema stays 2, with two shifts inside
their stages against the engine-based runs: `decode_page_s` and
`create_word_cells_s` / `create_line_cells_s` are the decoder's own timer of that
step, not the engine's timer around the call (a little shorter), and
`render_page_s` now includes the canvas copy, which the engine's value left out.
A failed page has no timings, so its `make_page_decoder_s` is 0. The ported
replay runs on the native `Parser`
with the engine-default memory release (none); `run_scaling` releases every 128
pages. Native and replay wall times are both
sums of document timers from parser construction through unload. The frozen
comparison is [the Python-binding gate spec](../../docs/performance_benchmarks/python-binding-gate.md). Comparison wall time comes from the exact completed-series checkpoint,
including document loading. Older bundles without checkpoints use rounded console
wall times. The report checks console rounding against checkpoint timings,
including older tables rounded to six significant digits. These remain separate
result series.

Every output bundle preserves `metadata.json`, exact commands, build logs,
tests, raw native CSV/log pairs, replay JSON/JSONL and optional comparison CSVs.
To regenerate tables and figures:

```sh
uv run --no-sync python scripts/benchmarking/run_performance_report.py \
  scratch-performance-new-run
```

Results go to `INPUT/report`, or the directory supplied by `--output-dir`.
The report validates complete page sets, repetitions and native log/CSV sums.
It writes `summary.md`, `summary.csv`, `runs.csv`, phase CSVs, optional canvas
checks, and runtime/scaling/phase/distribution PNGs.
Native CSVs are stored under `native/<profile>/r*/t*.csv`. Profiles are recorded
in metadata, and native baselines, stage totals and histograms stay separate.
New native figures use `native_render_only_*` and `native_render_with_text_*`;
legacy bundles keep their original single profile and figure names.

The generated `Figures` section places C++ before Python, with explicit workload
subtitles for images, text geometry and bitmap bounding boxes. Each plot has a
caption, and each profile includes shell commands that reproduce its measurements
with fresh output paths. A complete launcher command regenerates the whole bundle.

Native histograms use page worker elapsed. Replay histograms use document
totals: its page JSONL stores outputs, not per-page timings. Phase bars show the
run nearest each median total. Error bars show observed minimum–maximum wall
time, not confidence intervals.

## Individual Python API comparison

The currently supported modes are `parse-without-bitmap`, `parse-with-bitmap`,
`render`, `default` (parse without bitmap bytes plus render), and `all`.

```sh
uv run --group perf python scripts/benchmarking/run_performance_benchmarking.py \
  ./pdfs --mode render --threads 1,4,8,12 --scale 1 \
  --max-concurrent-results 32 --3rd-party-backends all --only-threaded \
  --output-dir scratch-comparison-new-run
```

Inputs may be a local PDF/directory or an HF dataset ID. This runner has no
revision flag: for a pinned comparison, pass the same snapshot directory used by
the other runners, as the launcher does. Add `--recursive` for nested local PDFs.

Supported flags include:

- `--3rd-party-backends`: `all`, `none`, or a semicolon-separated list of
  `pymupdf;pypdfium2;pdfplumber;pdfminer.six;pypdf`.
- `--only-threaded`: no effect; kept so recorded command lines still run (the
  sequential Docling parse baseline it skipped was removed). Reference
  packages are controlled by `--3rd-party-backends`.
- `--threads`, `--scale`, `--max-concurrent-results`, `--max-pages`,
  `--pdf-selection`, `--bytesio`, `--output-dir`.
- `--keep-char-cells`, `--create-word-cells`, `--create-line-cells`,
  `--keep-shapes`, `--keep-bitmaps`.
- `--materialize-char-cells`, `--materialize-word-cells`,
  `--materialize-line-cells`, `--materialize-shapes`,
  `--materialize-bitmaps`. On docling-pdf each computes its kind; the native
  page has no separate materialize step.

Boolean flags take `true` or `false`. Bitmap-byte export is selected by the
experiment mode; it has no separate CLI switch. Third-party packages are
excluded from the bitmap-byte-export mode.

The runner writes `<cpu>_<input-name>_<mode>.csv` under the supplied output
directory and prints the result/configuration tables to stdout. Capture stdout
as a log to retain the corpus wall times. It currently does not write a
Markdown report. There are no `--compare`, `--other`, `--pages-csv` or
`--mode both` options.

## Backend-settings replay

```sh
uv run --group perf python \
  scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py \
  docling-project/performance-dataset-bo767 \
  --dataset-revision 221c19e716d6ede5d18fd1560bc938ab19cc1a70 \
  --backend threaded --threads 8 --output-dir scratch-replay-new-run
```

Choose `--backend pdfium`, `threaded` or `both`. A comma-separated thread
list is supported, but use separate invocations for independent process/RSS
measurements. `--threads default` uses accelerator environment resolution;
explicit counts are labeled scaling overrides.

Outputs contain source/package/configuration provenance, per-document phase
timings, API/output counters and streamed page metadata. The replay reads the
native word/line cell tables (no docling-core page models), separators and RGB
images and excludes model
inference and Docling framework construction. See the script header for the
pinned source inspection and limitations. Native CSV, replay JSONL and comparison
CSV are different formats; they must not be passed interchangeably to plotting
tools.

## Existing page-level exploration tools

`_common.py` defines the comparison `PageRow` schema:

```text
backend,task,threads,doc_key,page_number,success,elapsed_s,wall_gap_s,
image_width,image_height,make_page_decoder_s,decode_page_s,
create_word_cells_s,create_line_cells_s,render_page_s,error_message
```

docling-pdf rows of `run_performance_benchmarking.py` take `elapsed_s` from the
wall clock between results and report `make_page_decoder_s` as 0: the C ABI
passes neither the per-page total nor that stage (B58).

```sh
uv run --group perf python scripts/benchmarking/run_performance_eval.py \
  scratch-comparison-new-run/COMPARISON.csv --viz-dir scratch-comparison-plots

uv run --group perf python scripts/benchmarking/run_performance_analysis.py \
  scratch-comparison-new-run/COMPARISON.csv --backend docling-pdf \
  --task 'parse+render' --threads 8 --top 20 --render 1.0
```

Replace `COMPARISON.csv` with the filename printed by the measurement runner.
Evaluation generates histograms, hexbins, per-document statistics and scaling
plots. Its scaling plots sum arrival gaps, which omit document loading and may
omit native processing already performed during submission. They do not share
the corpus-wall boundary of the publication tables. Use
`run_performance_report.py` for publication runtime and efficiency figures.

Docling page durations are the wall time between results; reference page
durations are wall measurements around page operations. Neither distribution is the
amortized `corpus wall / page count`. Equal-size renders are not automatically
pixel-equivalent.

Analysis replays pages and requires the original files. Pass the measured scale
and content/decode flags explicitly; defaults may differ from the original run.

## Quality benchmarking

Run the pinned regression page selection for rendering and text extraction.
Use `-m` or `--mode` to select `render`, `text`, or `both` (the default).

```sh
./scripts/benchmarking/refresh_quality_benchmarks.sh
./scripts/benchmarking/refresh_quality_benchmarks.sh ./pdfs --mode=render
./scripts/benchmarking/refresh_quality_benchmarks.sh --dataset bo20 --max-pages 10 -m text
./scripts/benchmarking/refresh_quality_benchmarks.sh ./pdfs --recursive --max-pages 10 \
  --text-backends pypdfium2,pypdf
./scripts/benchmarking/refresh_quality_benchmarks.sh --update-docs
```

Open `report.md` for the summary, image panels, per-page metrics and extracted
text. Set `--text-examples` to choose how many pages with the lowest text F1
to show per mode. Each sample includes every enabled text extractor, and its
rank uses the lowest token F1 against Docling. Full-resolution render comparisons
above tolerance are saved under `panels/problems/` as
`<normalized-pixel-delta>-<filename>-<page>.png`, with the delta shown to four
decimal places on a scale from 0 to 1. By default, results go to a new
`scratch-quality-refresh-YYYY-MM-DD-HH-MM-SS` directory in the repository root.
Pass `--output-dir` or set `OUT` to specify a new directory. Set `UV_NO_SYNC=1`
to reuse an environment that already has
the benchmark dependencies. Rebuild the native extension with `local_build.py`
after changing C++ code.

Select `--dataset regression` (the default), `bo20`, `bo767`, or `bo10k`.
Each Bo dataset uses the same revision as the performance launcher.
`--max-pages` caps comparisons after resolving the selected snapshot.

Publish a completed quality run from its saved report and figures.

```sh
./scripts/benchmarking/refresh_quality_benchmarks.sh --from-run scratch-quality-refresh-RUN
./scripts/benchmarking/refresh_quality_benchmarks.sh --from-run scratch-quality-refresh-RUN --update-docs
```

Repeat `--from-run` to publish multiple runs. The publisher checks coverage
against the dataset pin and saved comparison CSVs. It copies the report and
figures from `publication/` without rerunning comparisons. Saved regression runs
must record the page limit in `metadata.json`. Earlier Bo runs can use the full
pinned dataset counts.

With `--update-docs`, an uncapped pinned run publishes a compact summary,
charts, image panels and text excerpts. The regression report goes under
`docs/quality_benchmarks/latest/`. Bo reports use `docs/quality_benchmarks/<dataset>/`.
Single-mode publications use the same directory name with a `-render` or
`-text` suffix.

For individual comparisons, run the standalone quality benchmark.

```sh
uv run --group perf python scripts/benchmarking/run_quality_benchmarking.py ./pdfs
uv run --group perf python scripts/benchmarking/run_quality_benchmarking.py ./pdfs \
  --compare render --reference-renderer pypdfium2 --renderers docling-pdf,pymupdf
```

The default input is the pinned regression dataset in `tests.constants`.
Outputs include `render_quality.csv`, `text_quality.csv`, render comparison
panels and quality-distribution plots. Quality evidence is separate from the
performance refresh; the launcher's damaged-page preflight is not a complete
render-quality regression run.

## Publish performance documentation

Publish a completed launcher/recovery bundle without rerunning measurements:

```sh
uv run python scripts/tools/update_performance_docs.py --performance-run-dir scratch-performance-refresh-RUN
uv run python scripts/tools/update_performance_docs.py --performance-run-dir scratch-performance-refresh-RUN --apply
python3 scripts/tools/update_performance_docs.py --check
```

Preview is the default: it prints Markdown diffs, file byte sizes and total/net size.
The publisher validates raw results through `ReportInputs`, then stages summary
plots and tables through the report generator's structured publication interface.
It does not copy or parse an existing `report/summary.md`. A bundle's original
linked recovery artifacts and dataset files must remain available as required by
report validation. No builds, benchmark reruns or downloads occur.

Results live at `docs/performance_benchmarks/<dataset>/<setup>/index.md`. The setup
is inferred from CPU, architecture, RAM and OS. Use `--setup-id lowercase-slug` for
older bundles with missing machine metadata. An explicit ID cannot overwrite a
publication recording a different machine. `--allow-older` explicitly permits an
older run to replace a newer one; collection order uses the launcher timestamp in
the directory name, falling back to metadata file modification time for custom names.
Thread sweep, dataset revision, workload settings and package versions are recorded
in each publication rather than silently merged with prior measurements.

New pages use `scripts/tools/update_performance_docs_artifacts/performance_page_template.md`. Sections between
`<!-- performance:NAME:start -->` and `<!-- performance:NAME:end -->` are generated;
text outside markers is retained. Supported slots are `title`, `setup`, `interpretation`,
`native`, `replay`, `comparison`, `memory` and `provenance`; the entry page uses
`availability`. Absent slots are skipped with a message; malformed/duplicate markers
fail. Omitted comparisons/memory are labeled not collected; an incomplete expected
suite fails validation. Updating a migrated historical snapshot replaces it with
the current template because it predates placeholders.

Only images referenced by a result page enter the publication. Peak-memory summaries
are included; diagnostic RSS timelines, raw CSV/JSONL and logs remain local.
`publication.json` records owned files and hashes; obsolete owned assets are removed
on replacement, and unowned files are preserved. Compact provenance records input
identity, source/build hashes, packages, workload settings and memory methods.

Hard limits live in `scripts/tools/update_performance_docs_artifacts/performance_docs_limits.json`: 100 KiB per
Markdown/JSON, 500 KiB per image, 5 MiB per publication and 25 MiB across the entire
performance tree plus entry page. All limits and links are checked against staged
output before writing. `--check` requires only the Python standard library and
runs in CI; it also detects modified or missing generated files. Limits have no
CLI bypass: change the reviewed configuration when policy needs to change.
