# Through Step 5b — performance and memory

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - "Repeated OCR crops": the 72.4 ms for 7.28.0 includes its ~50 ms first render of a process, so the probe did not measure the crop route. With Docling's real calls, per-crop rendering is 2.2× slower than 7.28.0, and render once and slice 1.08× ([6a §1.5](audit-6a-render-geometry-options.md#15-why-per-crop-rendering-is-slow-now-and-why-the-two-earlier-audits-disagreed)).
> - "What remains worth optimizing", last bullet: the owner made the memory-release option public (L184 (3)).

## What had been measured

Step 3a measured the old Python model-building path at 67.6% of the then-current native driver's page throughput on all of bo767. Step 3c measured boundary access patterns in isolation. Ledger L45/L46 removed the numeric release gates and scheduled the completed-path comparison at 5c. The native driver still calls the internal renderer with allocator release every 128 pages. The public replay uses the parser with no periodic release. This difference confounds estimates of the binding cost. [Ledger decisions](../LEDGER.md), [historical methodology](../../performance_benchmarks/python-binding-gate.md), [native driver](../../../app/run_scaling.cpp#L295).

## Fresh public-client comparison

Three standalone clients read the same in-memory PDF content on a Mac with Apple M3 Max, 64 GiB and macOS 27.0.1. The old client imports the installed Docling Parse 7.28.0 macOS arm64 wheel at the fork base `2c1d106` and uses its public threaded API. Both Python clients run CPython 3.12.15. The current Python client rebuilds only `_native` for that interpreter from HEAD `f8ff92f`. It and the C++ SDK client both load the same bundled Release dylib from the end of 5b. The only post-build change under `src/`, `include/` or `docling_pdf/` was a comment. The old wheel's bundled dependencies and build flags can differ, so the cross-version improvement compares shipped client paths. The current Python/C++ comparison isolates public API consumption against the same engine, compiler build and assets.

Selected every 31st PDF from the sorted bo767 revision `221c19e716d6ede5d18fd1560bc938ab19cc1a70`, starting at index zero. That fixes 25 complete documents and 2,387 pages, with source hashes in [sample digests](bench/through-5b/sample-digests.tsv). Queue bound 32, one parser per document, allocator release disabled, crop boundary, archive files read before each document's timer. Timers include construction, load, all result consumption, unload and teardown. Each client reads the words and lines and sums their first-corner coordinates. The render profile also gets the eager RGBA canvas at scale 1, consumes its dimensions and samples red channels on a grid. The old public API has to materialize page models and hand each canvas to PIL. The new clients use columns and buffer views. No Docling backend, display, file output, or RGB conversion in the timed path. Per-repetition runtime order rotates and each observation runs in a fresh process. Peak RSS is macOS `getrusage(RUSAGE_SELF).ru_maxrss`, including runtime startup. [Python client](bench/through-5b/client.py), [C++ client](bench/through-5b/client.cpp), [raw measurements](bench/through-5b/measurements.txt).

Wall time in seconds, peak RSS in GiB. Three fresh processes per 12-thread condition, one each for the serial checks.

| Work | Threads | Old Python s | New Python s | New C++ s | RSS old / new / C++ |
|---|---:|---:|---:|---:|---:|
| Text | 1 | 17.181 | 16.845 | 16.700 | 0.55 / 0.33 / 0.30 |
| Text | 12 | 6.363 (6.149–6.439) | 2.821 (2.797–3.347) | 3.002 (2.966–3.403) | 1.39 / 0.56 / 0.56 |
| Text + eager render | 1 | 39.566 | 40.215 | 40.375 | 0.62 / 0.41 / 0.38 |
| Text + eager render | 12 | 9.989 (8.894–10.349) | 5.950 (5.142–5.965) | 5.914 (5.359–6.190) | 1.74 / 0.92 / 0.91 |

At 12 parser threads the new Python client was **2.26× faster on text, 1.68× on text plus render**, with peak RSS down about **60% and 47%** respectively. Median throughput was 375 → 846 pages/s on text and 239 → 401 pages/s on text plus render. In paired repetitions, Python reached 102–106% of C++ throughput for text and 99–104% for text plus render. The spread puts the two current clients in the same throughput range. The serial timings were close for all clients. Python's own timed consumption dropped from 4.84 to 0.16 s for text at 12 threads, while the C++ consumer took 0.08 s. The old consumer spent 5.89 s on the render profile, against 0.37 s in the current Python client.

Every included run returned 2,387 pages, 721,824 cells and matching aggregate UTF-8 CRC and coordinate sums. The render runs also matched the canvas area and sampled red channels. This establishes a gain for the measured client and corpus slice. The consumers do less work than the historical all-corpus replay and the measurements omit Docling's OCR, RGB conversion and model materialization. The old wheel uses its default FATAL logging. The two current clients use ERROR, which makes the current paths emit diagnostics on a few PDFs. The raw file includes the initial 12-thread text triplet that overlapped the parity run and two unpaired serial render observations from the original schedule. Those five rows are excluded from the table.

## Repeated OCR crops

The old Python `get_image()` retains the last nondefault-scale canvas specifically to amortize crop requests. The current native crop API uses the eager canvas at its configured size and re-renders the whole page before each cut when the requested size differs. Docling's current OCR loop calls the backend once per crop. On bo767 `1000367.pdf` page 1, twelve crops at 3× after eager 1× took **72.4 ms** through the old API, **162.3 ms** through repeated native crops, and **20.7 ms** when the current client rendered 3× once and cropped its retained canvas. These are medians of three fresh processes per API. The full crop SHA-256 matched in all nine runs. Preserve per-page canvas reuse in the downstream adapter before evaluating OCR throughput. [Crop client](bench/through-5b/crop_probe.py), [raw crop runs](bench/through-5b/crop-probe.txt), [native render and cut](../../../src/capi/docling_pdf.cpp#L503), [Docling OCR call](../../../../docling_release/docling/models/stages/ocr/easyocr_model.py#L328).

## What remains worth optimizing

- Step 3a.2's 2,190-page retention measurement removed 2.38 MB/page of decoder machinery, from 9.47 to 7.09 MB/page, plus an unchanged 1.98 MB/page for the eager image. Decoded bitmap samples plus retained stream bytes were 68% of the remaining live page storage on that sample. Numeric and pixel export avoid a boundary copy, while text columns allocate Python strings. The renderer also performs its original Blend2D-to-RGBA allocation and channel conversion. [Retained measurement](step3a2-implementation-report.md#7-retained-memory-bo767), [Python string copy](../../../src/python/native.cpp#L388), [renderer copy](../../../src/render/blend2d_renderer.h#L5269).
- One retained cell column keeps its entire `page_storage` alive, including the underlying render instructions for a renderable request. Use the smallest content request and consume results promptly. Profile bitmap ownership and in-flight work before redesigning numeric columns or exposing allocator trimming. The result count bound limits queued results, with additional pages in each worker and consumer. It carries no byte budget. [Table storage](../../../src/capi/docling_pdf.cpp#L1926), [worker publication](../../../src/engine/docling_threaded_base.h#L926).
- Maintain a public SDK benchmark as the native reference and preserve the internal driver for engine diagnostics. Use matching release behavior and client work when publishing comparative claims, then measure the downstream Docling adapter separately. B57's allocator release remains active only in native internal callers such as `run_scaling`, and the default public setting is zero. Tune it against memory pressure on the target deployment before making it cross-language public. [B57](../LEDGER.md), [release hook](../../../src/engine/docling_threaded_base.h#L887).

## Hardening evidence

Targeted ASan/UBSan and TSan runs covered page finalization, ABI/view lifetimes and error ownership, cancellation and renderer/editor concurrency. Several reports deliberately broke ownership or synchronization and reproduced a sanitizer failure. In the Python owner test, the first mutation passed because an unrelated view kept the page alive and the reads were invisible to ASan. The repaired test released all extra owners and used an intercepted copy, then caught the use-after-free. Earlier runs explicitly disabled leak detection and suppressed dependency findings. The renderer TSan route left Blend2D, FreeType, QPDF and libjpeg uninstrumented. The tracked workflow builds regression and ABI tests. I found no tracked sanitizer or fuzz job, 5b sanitizer rerun, or release-wide leak clearance. This audit's macOS `leaks --atExit` smoke could not obtain the process task port. Make the release check a reproducible platform job with leak detection, a representative corpus and actual consumer lifetime churn. Keep the existing per-slice proofs. [ASan fixes and flags](step3c3-implementation-report.md#3-linux-arm64-asanubsan), [TSan routes and limits](step4c1-implementation-report.md#41-tsan-macos-once-and-bites), [5b verification](step5b-partB-implementation-report.md), [workflow](../../../.github/workflows/checks.yml).

## Reproduce on this Mac

Rebuild the tiny client and wrapper in scratch. The host already has the bo767 snapshot, an existing end-of-5b Release dylib and the old wheel in Docling's CPython 3.12 environment. The CMake invocation uses only the installed nanobind headers and sources. Binaries are generated in scratch.

```bash
repo=<repo>
probe_dir="$(mktemp -d /tmp/docling-pdf-through-5b-rerun.XXXXXX)"
cp "$repo"/docs/plans/review/bench/through-5b/{CMakeLists.txt,client.cpp,client.py,crop_probe.py,run.sh,manifest.tsv} "$probe_dir/"
mkdir "$probe_dir/package"
cp -R "$repo/docling_pdf" "$probe_dir/package/"
cmake -S "$probe_dir" -B "$probe_dir/build" -DCMAKE_BUILD_TYPE=Release \
  -Drepo="$repo" -DPython_EXECUTABLE=/opt/homebrew/opt/python@3.12/bin/python3.12 \
  -Dnanobind_DIR="$("$repo/.venv/bin/python" -m nanobind --cmake_dir)"
cmake --build "$probe_dir/build" --parallel 2
clang++ -O3 -std=c++20 -I "$repo/include" "$probe_dir/client.cpp" \
  -L "$probe_dir/package/docling_pdf" -ldocling_pdf -lz \
  -Wl,-rpath,"$probe_dir/package/docling_pdf" -o "$probe_dir/client"
"$probe_dir/run.sh" 2>"$probe_dir/diagnostics.log"
```

For the crop test, run `crop_probe.py <old|new|new-reuse> <first PDF from manifest.tsv>` under the same Python executable and environment exports as in [run.sh](bench/through-5b/run.sh).

Measured native dylib SHA-256 `adb8c298a58cc31c1aec69d49cd972a0c7fa3bd844d77395c9c9ca7891e89216`, old wheel extension SHA-256 `0c15668310fa0fa4ed5c994070ee47c14263703845753bbee17471bd9f10102f`, rebuilt CP312 wrapper SHA-256 `511c8fc9f6468cd4f7ccb76db2a74ab496396377f92af213dbb4f622bc067df1`. There was no code change in the project or install into an existing environment.
