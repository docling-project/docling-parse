<!-- performance:title:start -->
# Performance results: Bo767 / Apple M3 Max / 64 GiB / macOS
<!-- performance:title:end -->

[Methodology and all setups](../../../performance_benchmarks.md).

> **Results from an in-development build.** The rows on this page were measured
> on 2026-11-27 on an in-development `docling-pdf` 8.0.0 build, on the engine and
> Python binding that `docling-pdf` has since replaced. The replay built
> docling-core page models and released native memory every 128 pages, so new
> runs are not comparable with these rows.

<!-- performance:setup:start -->
## Setup

Run: `scratch-performance-refresh-20261127-103104-3a1`; collected 2026-11-27T10:31:04.

CPU: **Apple M3 Max**; architecture: arm64; RAM: 64 GiB; OS: macOS-27.0.1-arm64-arm-64bit-Mach-O.

Dataset: `docling-project/performance-dataset-bo767` at `221c19e716d6ede5d18fd1560bc938ab19cc1a70`; 767 PDFs / 54,730 pages.

Repetitions: 3; threads: [12]; render scale: 1.0; queue capacity: 32.

Values are medians with observed min-max ranges. One repetition provides no variability estimate. Speedup and efficiency use the lowest measured Docling thread count for each workload and task.
<!-- performance:setup:end -->

<!-- performance:interpretation:start -->

<!-- performance:interpretation:end -->

<!-- performance:native:start -->
## Native C++ scaling

| Backend     | Version   | Task             | Threads   | Runs   | Wall median (s)   | Min-max (s)     | Pages/s   | Speedup vs Docling baseline   | Efficiency   |
|-------------|-----------|------------------|-----------|--------|-------------------|-----------------|-----------|-------------------------------|--------------|
| docling-pdf | 8.0.0     | render-only      | 12        | 3      | 178.926           | 178.864-181.640 | 305.9     | 1.00x (12t)                   | 100.0%       |
| docling-pdf | 8.0.0     | render-with-text | 12        | 3      | 178.091           | 177.698-178.786 | 307.3     | 1.00x (12t)                   | 100.0%       |

### Render page-images

Timing: native wall_s; sum of document timers (engine construction, load from memory through unload); includes consumption and CSV.

![native render only runtime](assets/native_render_only_runtime.png)

![native render only scaling](assets/native_render_only_scaling.png)

![native render only phases](assets/native_render_only_phases.png)

![native render only distribution](assets/native_render_only_distribution.png)

Stage totals sum overlapping worker elapsed time, not corpus wall or CPU time. Distributions describe native page-worker or replay document durations, not end-to-end page latency.

<details>
<summary>Reproduce these measurements</summary>

```bash
set -euo pipefail
PDF_ROOT=~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf
REPRO_OUT=$(mktemp -d "$PWD/scratch-performance-reproduce-XXXXXX")
export DOCLING_PDF_RESOURCES="${DOCLING_PDF_RESOURCES:-$PWD/docling_pdf/pdf_resources}"
observe() {
  local memory_output=$1; shift
  .venv/bin/python scripts/benchmarking/_performance_memory.py --memory-mode profile --memory-interval-ms 50 \
    --output "${memory_output}.memory.json" -- "$@"
}
for ((r=1; r<=3; r++)); do
  for t in 12; do
    observe "$REPRO_OUT/r${r}-t${t}" ./build/run_scaling.exe "$PDF_ROOT" -v WARNING --recursive --mode render \
      --threads "$t" --max-concurrent-results 32 --scale 1.0 \
      --create-word-cells=false --create-line-cells=false \
      --enable-timing --timing-csv "$REPRO_OUT/r${r}-t${t}.csv" \
      2>&1 | tee "$REPRO_OUT/r${r}-t${t}.log"
  done
done
```

</details>

### Render page-images and construct word/line text geometry

Timing: native wall_s; sum of document timers (engine construction, load from memory through unload); includes consumption and CSV.

![native render with text runtime](assets/native_render_with_text_runtime.png)

![native render with text scaling](assets/native_render_with_text_scaling.png)

![native render with text phases](assets/native_render_with_text_phases.png)

![native render with text distribution](assets/native_render_with_text_distribution.png)

Stage totals sum overlapping worker elapsed time, not corpus wall or CPU time. Distributions describe native page-worker or replay document durations, not end-to-end page latency.

<details>
<summary>Reproduce these measurements</summary>

```bash
set -euo pipefail
PDF_ROOT=~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf
REPRO_OUT=$(mktemp -d "$PWD/scratch-performance-reproduce-XXXXXX")
export DOCLING_PDF_RESOURCES="${DOCLING_PDF_RESOURCES:-$PWD/docling_pdf/pdf_resources}"
observe() {
  local memory_output=$1; shift
  .venv/bin/python scripts/benchmarking/_performance_memory.py --memory-mode profile --memory-interval-ms 50 \
    --output "${memory_output}.memory.json" -- "$@"
}
for ((r=1; r<=3; r++)); do
  for t in 12; do
    observe "$REPRO_OUT/r${r}-t${t}" ./build/run_scaling.exe "$PDF_ROOT" -v WARNING --recursive --mode render \
      --threads "$t" --max-concurrent-results 32 --scale 1.0 \
      --create-word-cells=true --create-line-cells=true \
      --enable-timing --timing-csv "$REPRO_OUT/r${r}-t${t}.csv" \
      2>&1 | tee "$REPRO_OUT/r${r}-t${t}.log"
  done
done
```

</details>
<!-- performance:native:end -->

<!-- performance:replay:start -->
## Python scaling with Docling settings

| Backend     | Version   | Task   | Threads   | Runs   | Wall median (s)   | Min-max (s)     | Pages/s   | Speedup vs Docling baseline   | Efficiency   |
|-------------|-----------|--------|-----------|--------|-------------------|-----------------|-----------|-------------------------------|--------------|
| docling-pdf | 8.0.0     | render | 12        | 3      | 264.630           | 259.826-264.973 | 206.8     | 1.00x (12t)                   | 100.0%       |

### Page-images, word/line text geometry and bitmap bounding boxes

Timing: sum of document total_s; includes construction/load, processing and unload.

![replay runtime](assets/replay_runtime.png)

![replay scaling](assets/replay_scaling.png)

![replay phases](assets/replay_phases.png)

![replay distribution](assets/replay_distribution.png)

Stage totals sum overlapping worker elapsed time, not corpus wall or CPU time. Distributions describe native page-worker or replay document durations, not end-to-end page latency.

<details>
<summary>Reproduce these measurements</summary>

```bash
set -euo pipefail
PDF_ROOT=~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf
REPRO_OUT=$(mktemp -d "$PWD/scratch-performance-reproduce-XXXXXX")
observe() {
  local memory_output=$1; shift
  .venv/bin/python scripts/benchmarking/_performance_memory.py --memory-mode profile --memory-interval-ms 50 \
    --output "${memory_output}.memory.json" -- "$@"
}
for ((r=1; r<=3; r++)); do
  for t in 12; do
    observe "$REPRO_OUT/r${r}-t${t}" .venv/bin/python scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py "$PDF_ROOT" \
      --backend threaded --threads "$t" --dataset-revision 221c19e716d6ede5d18fd1560bc938ab19cc1a70 \
      --output-dir "$REPRO_OUT/r${r}-t${t}" 2>&1 | tee "$REPRO_OUT/r${r}-t${t}.log"
  done
done
```

</details>
<!-- performance:replay:end -->

<!-- performance:comparison:start -->
## Python cross-package comparison

Not collected in this run.
<!-- performance:comparison:end -->

<!-- performance:memory:start -->
## Process Memory

OS high-water marks cover one backend process and all its threads, including startup, loading and teardown. They exclude the monitor/logger and are not parser-only heap sizes. Timing retains each workload's existing boundaries. Missing observations are unavailable, never zero.

| Workload   | Backend     | Task             | Threads   | Peaks/runs   | Median MiB   | Min MiB   | Largest peak MiB   | Capture   |
|------------|-------------|------------------|-----------|--------------|--------------|-----------|--------------------|-----------|
| native     | docling-pdf | render-only      | 12        | 3/3          | 5876.75      | 5741.83   | 5929.47            | profile   |
| native     | docling-pdf | render-with-text | 12        | 3/3          | 5844.81      | 5840.44   | 5859.39            | profile   |
| replay     | threaded    | render           | 12        | 3/3          | 6820.66      | 6610.83   | 7116.95            | profile   |

`existing` denotes a previously recorded replay RUSAGE_SELF peak. Reused runs have no new timeline. Peak/profile comparison series run in fresh processes; memory-off comparisons retain their historical shared-process execution. Compare timing only under matching instrumentation and isolation. Sampled maxima are separate from OS peaks and can miss short spikes. Methods and scopes are recorded in publication provenance.


![Process peak RSS; median and observed range](assets/memory_native_render-only.png)

![Process peak RSS; median and observed range](assets/memory_native_render-with-text.png)

![Process peak RSS; median and observed range](assets/memory_replay_render.png)
<!-- performance:memory:end -->

<!-- performance:provenance:start -->
## Provenance

[Dataset, source, build, packages and memory methods](provenance.json). Raw measurements and detailed RSS timelines remain in the local run bundle.
<!-- performance:provenance:end -->
