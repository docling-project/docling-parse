# Step 3a.1 (frozen spec, like-for-like drivers, bo767 baseline): implementation report

- Scope: ledger L44 (A1, A2, B2–B4, B8), L40, L42, L29 finding 5; scoping report §1.1, §2, §5.3, §6 "3a.1", §7 (its null-consumer reference is rejected by L44 A2 and was not built); plan §14 "3a", §15.2.
- Base: `a0a3e44` on `main`. Commits `3ff20f9..e533d82` plus this report, all as Christoph Auer with sign-off. Nothing pushed; no branch or worktree; `LEDGER.md` and the plan not edited; no library change (`src/` untouched, Python API untouched).
- Verdict: **done.** Both drivers now run the same workload; the spec was committed (`7835189`) before the baseline, which ran at that commit; the new Apple M3 Max bo767 page is published by the generator. Measured at 12 threads: **Python/C++ throughput 67.6 % (67.1–68.5 %)**; Python peak RSS 6.66 GiB, C++ 5.71 GiB. The 85 % throughput target looks reachable for the new binding; the 50 % RSS target does not, because the C++ driver alone already peaks at 86 % of today's replay (§5). Three decisions for the user (§6).

## 1. Commits

| Commit | What |
|---|---|
| `3ff20f9` | `app/run_scaling.cpp` drives `docling_threaded_renderer`/`docling_threaded_parser` per document; its private worker, preload and the two options that needed it are deleted. `run_performance_report.py`: new native timing-basis label. |
| `d0b6901` | The Python replay loads each PDF from a `BytesIO` read before its timer. |
| `1a78297` | `tests/cpp/probe_retained_memory.cpp` and its target under `DOCLING_PDF_BUILD_MEMORY_PROBE` (no ctest). |
| `7835189` | **Frozen spec** `docs/performance_benchmarks/python-binding-gate.md`; `docs/performance_benchmarks.md` and `scripts/benchmarking/README.md` describe the new contract; the launcher records `uv.lock`'s SHA-256 and the publisher keeps it. |
| `e533d82` | Generated page `docs/performance_benchmarks/bo767/apple-m3-max-64gib-macos-27-0-1-arm64-arm-64bit-mach-o/` and records under `docs/plans/review/bench/step3a/`. |

Code diff `a0a3e44..7835189`: 10 files, +470/−527 (`run_scaling.cpp` +222/−514).

## 2. The frozen spec

`docs/performance_benchmarks/python-binding-gate.md`, beside the published pages, linked from `docs/performance_benchmarks.md` (the page set's methodology file) and from the benchmarking README. It covers every plan §14 3a item: same pages (bo767 at `221c19e7…`, 767/54,730, ordered identity `2599f474…601a`), order, in-memory loading, document/run structure, threads, queue bound, memory release, decode config (identical printouts required), eager render, consumption on each side, RGB conversion inside the timer, timer scope, repetitions, memory method and RSS reference, the probe, the O1 runs, the recorded hashes/flags/revision/commit and the 8.0.0-dev label. Commit `7835189` precedes every measurement; the bundle records `source_revision 7835189…`, a clean tree.

## 3. What changed in each driver, and why that makes them like for like

| Element | Before | Now, C++ (`run_scaling`) | Now, Python (replay) |
|---|---|---|---|
| Engine | private copy of the worker | `docling::docling_threaded_renderer` (parse modes: `_parser`), the engine pybind11 wraps | same engine through `DoclingThreadedPdfParser` |
| Loading | preload of all 767 documents from disk, untimed | per document `load_document_from_bytesio` on a `std::string` read before the timer | per document `load(BytesIO)` read before the timer (was: by path, disk inside the timer) |
| Structure | all pages of all documents through one pool | one engine per document: construct, load, consume, drain, unload; destroyed after the timer | unchanged (already so) |
| Queue / release | 32 (CLI) / never | default 32 / every 128 pages | 32 / 128 (unchanged) |
| Config | own defaults | engine's effective config, printed from an untimed engine; **identical to Python's** (`bench/step3a/effective-configs.txt`) | unchanged |
| Consumption | nothing read | crop box; every word and line cell (8 coordinates, text, font key/name, rendering mode, direction, widget); bitmap bounds; widget and hyperlink counts; `get_shape_lines(true,true,1e-3)`; `get_connected_shape_bounding_boxes(0.0)`; RGBA→RGB copy of the canvas into a new buffer. Summed into totals printed at the end (`Consumed: …`); the RGB buffer escapes through a `volatile` pointer. | unchanged `consume()`: page size, `get_image` (eager canvas) + `convert("RGB")`, both shape queries, `SegmentedPdfPage`, bitmap rects |
| Timer | corpus wall, preload excluded | Σ document timers (`wall_s`), from engine construction through unload, incl. consumption and the per-page CSV row | Σ document `total_s`, incl. the per-page JSONL row |

With these, both sides make the same native calls on the same engine with the same configuration and structure; what differs is the binding layer: the Python key hash and byte copy in `load`, the result objects, pydantic models, `frombuffer().copy()` and PIL's conversion, and the GIL-holding consumer loop. Evidence that the C++ reads happen: the byte total is identical in all three repetitions (`82314409321`), the coordinate total differs only in the 14th digit (summation order).

`run_scaling` lost `--glyph-cache-diagnostics` (the engine's glyph cache is worker-private) and `--output-dir` (PNG output); the launcher and report already forbade or did not use them. Timing CSV schema 2 is kept; `get_canvas_s`, `save_png_s`, `collect_detail_s` and `worker_queue_wait_s` are now 0 because the engine does not report them (canvas extraction falls into "other").

## 4. Measurements

Bundle `scratch-performance-refresh-20261127-103104-3a1` (local, gitignored; it also holds the archived `previous-build/` and `previous-externals/` of the clean build, several GB, safe to delete after review). Launcher: `BUILD_MODE=clean THREADS=12 REPEATS=3 RUN_COMPARISON=-1 BENCHMARK_OUTPUT=full DATASET=bo767 … --memory-mode profile`; extras by `bench/step3a/run_all.sh` (restart-safe; done markers), under `caffeinate -dims`. `pmset -g log` shows no sleep or wake between 10:31 and 11:21. 12 threads, 3 fresh-process repetitions, no PDFium. All 54,730 pages successful on both sides; document order identical (checked on the smoke set; the report checks page sets).

| Series (12 threads) | Raw (r1, r2, r3) | Median | Range |
|---|---|---|---|
| C++ render-with-text, wall s | 178.786, 178.091, 177.698 | **178.091** (307.3 pages/s) | 177.698–178.786 |
| C++ render-only, wall s (context) | 181.640, 178.864, 178.926 | 178.926 | 178.864–181.640 |
| Python replay, wall s | 264.630, 259.826, 264.973 | **264.630** (206.8 pages/s) | 259.826–264.973 |
| **Python/C++ throughput, paired per repetition** | 0.676, 0.685, 0.671 | **0.676** | 0.671–0.685 |
| C++ render-with-text peak RSS, GiB | 5.722, 5.704, 5.708 | 5.708 | 5.704–5.722 |
| C++ render-only peak RSS, GiB | 5.790, 5.739, 5.607 | 5.739 | 5.607–5.790 |
| **Python replay peak RSS, GiB (the §15.2 reference)** | 6.456, 6.950, 6.661 | **6.661** | 6.456–6.950 |
| Python/C++ peak RSS, paired | 1.128, 1.218, 1.167 | 1.167 | 1.128–1.218 |
| O1 parse-without-bitmaps, shapes on: wall s / peak GiB | 61.171, 61.998, 61.457 / 3.399, 3.465, 3.291 | 61.457 / 3.399 | |
| O1 shapes off: wall s / peak GiB | 58.029, 59.190, 58.201 / 2.480, 2.501, 2.598 | 58.201 / 2.501 | shapes cost +5.6 % time, +0.90 GiB (+36 %) peak RSS |

Retained-memory probe (`probe_retained_memory <bo767> 25 12`, one run): 2,190 pages, 0 errors; heap in use with all page decoders kept 20.74 GB, after freeing them 14.0 MB → **9.47 MB retained per page** (decoder: QPDF, one-page buffer, resources, content), plus **1.98 MB** eager image per page (reported separately, dropped by the probe). Peak RSS 10.4 GB (below the in-use heap: macOS compresses idle pages). At the queue bound that is (32 + 12 + 1) × 11.45 MB ≈ 0.5 GB of live result storage.

Context from the same run: the Python document timers split into 37.8 s construction + load, ~225 s processing, 0.5 s unload; the C++ consumer spent 116.9 s of its 178 s waiting for results (it is worker-bound), so the 86.5 s gap is consumer time on the Python side. The RSS timeline is spiky: median sampled RSS 2.51 GiB (C++) and 3.12 GiB (Python) in r1 against peaks of 5.72 and 6.36 GiB, so the peak is set by transient work on the heaviest pages, not by the 32-page queue.

Result files: `docs/plans/review/bench/step3a/baseline-summary.txt` (the table above, from `analyze.py`), `o1-shapes.json`, `probe.json`, `effective-configs.txt`, `run_all.sh`; the published page and its `provenance.json` (dataset identity `2599f474f8475ac9e51c14c22e2b6d946e99fc57d84fa3ce690e52942f0d601a`, `uv_lock_sha256`, native and extension hashes, script hashes).

## 5. Proposed §15.2 numbers (for the user to confirm)

- **Throughput: keep ≥ 85 %**, defined as the median of 3 repetition-paired ratios Python/C++ under the frozen spec, with no repetition below 83 % (the observed spread is ±0.7 points). Today: 67.6 %. To reach 85 % the Python run must finish in ≤ 209.5 s, i.e. remove about 55 s of the 86.5 s consumer time (about 1 ms of ~1.6 ms per page). Most of that time is per-cell pydantic models and the two image copies before `convert`, which 3c's column and buffer API removes; the RGB conversion stays (B4). Reachable, not certain; 80 % would be the fallback.
- **RSS: replace "≤ 50 % of today's replay"**. 50 % of 6.66 GiB is 3.33 GiB, below the 5.71 GiB the C++ driver needs on the same engine, queue and corpus, and the peak is set by transient per-page work rather than retained results; page finalization (3a.2) removes retained bytes (≈0.5 GB at the queue bound), not the spike. It is unreachable by the binding. Proposed instead, like for like: **Python peak RSS ≤ 110 % of the C++ driver's** at the same commit (today 116.7 %, range 112.8–121.8 %), reference values recorded above.
- **Live retained storage** (the gate's second half): **probe retained bytes per page after 3a.2 ≤ 50 % of 9.47 MB** on the same sample, with the image's 1.98 MB reported separately (the 3a.3 memory gate).

## 6. Decisions for the user

1. The throughput threshold: 85 % as proposed (or 80 %), and its definition (median of paired repetitions, floor 83 %).
2. The RSS gate: drop the unreachable 50 %-of-replay figure for "≤ 110 % of the C++ driver" (or name another).
3. The retained-storage gate: ≤ 50 % of today's 9.47 MB per page after finalization.

## 7. Deviations from the brief

- The first launcher attempt stopped in its cache check, before any measurement: the `build/` cache had an empty `CMAKE_OSX_SYSROOT` (set by an earlier isolated build). The run used `BUILD_MODE=clean`, the launcher's documented remedy; the aborted bundle was deleted.
- The probe binary comes from a separate Python-off build (`/tmp/step3a1/build-native`, own externals, same sources as `7835189`); its printed decode config is identical to Python's. That build also ran ctest.
- Files are read per document before each document's timer, not all before the run: the timer is the same and the RSS stays free of 5.9 GB of preloaded bytes.
- The C++ side converts the canvas to RGB as well, so both end with an RGB copy (the spec states it); Python makes two more copies, which the gate counts as binding cost.
- The page shows package version `8.0.0` (from `pyproject.toml`); the spec's label is "8.0.0-dev at 7835189".
- The PDFium replay arm still loads by path; it is not part of the gate and was not run.
- Two `run_scaling` options removed (§3); the CSV's engine-unreported stage columns are 0.

## 8. Verification (L40)

- Build: `local_build.py` and `run_scaling.exe` (macOS, Apple clang, Release); then the launcher's clean build.
- Benchmark tooling tests `tests/test_unit_performance_{report,memory,runtime,docs}.py`: 181 passed, 2 failed, the known environment failures `test_incremental_launcher_checks_cache_before_building[…]` (as in every report since 1a).
- ctest, Python-off build with threaded, memory-probe, Blend2D and structure tests: **13/13** (includes the 5 Python-off cases).
- Smoke runs on 8 regression PDFs: decode and render configs identical between drivers, same document order, all pages; `-l` page selection; parse mode with shapes off; the probe on the 466-file regression corpus (8.76 MB/page there).
- `update_performance_docs.py --check`: OK. `uv run pre-commit run --all-files`: green.
- Full pytest not run (brief: once at the end of step 3a).

## 9. Not verified

- `run_scaling.cpp` and the probe on Linux and Windows (the wheel builds compile `run_scaling` through `install`; the code is standard C++20, `requires`-expression included). The probe's glibc branch was not compiled.
- No disassembly check that every C++ read survives optimisation; the identical totals across repetitions show the data was read.
- The absolute numbers on other machines; Python 3.15 here versus 3.12 on the old pages (not comparable anyway).
- The 85 % reachability estimate is an inference from the phase split and the C++ consumer's wait time, not a measurement of a new binding.

## 10. Backlog candidates (L42)

| Item | Class |
|---|---|
| `DoclingThreadedPdfParser.load(BytesIO)` reads the whole buffer once for a SHA-256 key, and `read_bytes_io` copies it into `bytes` before the engine's own copy: two extra passes per document on the Python path. For 3c, not a bug. | pre-existing |
| `PageParseResult` builds the RGB image through `frombuffer(...).copy()` then `convert`: two full-page copies after the native one (scoping §2.6). For 3c. | pre-existing |
| Peak RSS on bo767 is a spike (median sampled RSS less than half the peak) on both drivers; which documents cause it was not traced. | pre-existing |
| The bo767 snapshot contains a stray `pdf/1106182.pdf.json`; ignored by every runner. | upstream |
