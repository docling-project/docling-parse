# Python-binding gate: frozen comparison spec

This page fixes how the plan §15.2 gates are measured: the Python path against
the C++ API on the same workload, so that the gap between them is the binding.
It was committed (step 3a.1, ledger L44) before the baseline run it governs.
A run that departs from any item below is not a gate measurement.

**Historical (step 5b).** The Python driver below ran on the pybind11
`DoclingThreadedPdfParser`, which 5b removes, and built docling-core pages.
The ported replay runs on the native `Parser` without docling-core and with the
engine-default memory release (none), so it departs from the Python driver,
loading and memory-release items below. Results measured under this spec are
historical.

**Historical (2026-12-09, step 5c part 3).** `run_scaling` now runs on the public
C++ SDK: one `Parser` per document with an eager render, not
`docling_threaded_renderer`, which step 5c part 3 removes. Its CSV keeps schema 2;
`total_s` and `make_page_decoder_s` come from the pages' `page_total` and
`make_page_decoder` timing steps.

## Drivers

| Side | Driver | Engine |
|---|---|---|
| C++ | `build/run_scaling.exe --mode render` (`app/run_scaling.cpp`) | `docling::docling_threaded_renderer` from `src/engine/`, the engine the Python binding wraps |
| Python | `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py --backend threaded` | `docling_pdf.DoclingThreadedPdfParser` with a render config, which wraps the same engine through pybind11 |

The C++ profile used for the gate is `render-with-text` (word and line cells on);
`render-only` stays published as context.

## Frozen items

| Item | Value (both sides unless stated) |
|---|---|
| Pages | `docling-project/performance-dataset-bo767` at `221c19e716d6ede5d18fd1560bc938ab19cc1a70`: all 767 PDFs, all 54,730 pages, no exclusions. Ordered file identity `2599f474…601a` (`provenance.json`). A run with other counts or another identity is invalid. |
| Order | The PDFs under `pdf/` sorted by path, one document after the other; pages of a document in completion order. |
| Loading | From an in-memory buffer. Each file is read into memory **before** its document timer starts (C++ `std::string`, Python `BytesIO`); disk I/O is outside the timer. C++ calls `load_document_from_bytesio`; Python calls `DoclingThreadedPdfParser.load(BytesIO)`, which hashes the bytes for its key and copies them once through the binding (both are binding cost and stay inside). |
| Document/run structure | One engine per document, as Docling does: construct, load, consume every result, drain (`has_tasks`/`get_task`), unload. The engine is destroyed after the timer stops. One untimed engine is constructed first to print the effective configuration (it also does the process-wide initialisation). |
| Threads | 12. |
| Queue bound | `max_concurrent_results = 32`. The consumer holds one page at a time. |
| Native-memory release | `release_native_memory_every_n_pages = 128`. |
| Decode config | The engine's effective config, printed by both drivers (`BENCHMARK_OUTPUT=full`); they must be identical: crop box, sanitisation on, char cells kept, shapes and bitmaps kept, bitmap pixels and font programs extracted, `bitmap_target_pixels_per_unit = 1`, word and line cells created, `enforce_same_font = true`, release every 128 pages. |
| Eager render | Scale 1.0, default render config, rendered by the engine worker. Python takes the image at the configured scale from the eager canvas (`PageParseResult.get_image`, `isclose` path), never from a re-render. |
| Consumption | Python: today's `consume()` unchanged: page size, the RGB image at scale 1, `get_shape_lines()` and `get_connected_shape_bounding_boxes()` at their defaults, the `SegmentedPdfPage` (word and line cells materialised, char cells computed only, shapes computed only, bitmap bounds materialised without bytes, widgets, hyperlinks), bitmap rectangles. C++: the same native data read directly from the page decoder: crop box; every word and line cell (8 rectangle coordinates, text, font key and name, rendering mode, direction, widget flag); bitmap bounds; widget and hyperlink counts; `get_shape_lines(true, true, 1e-3)` and `get_connected_shape_bounding_boxes(0.0)`; the canvas. The C++ reads are summed into totals printed after the run, so the compiler cannot drop them. |
| RGB conversion | Inside the timer on both sides (L44 B4). Python: `frombuffer(...).copy()` then `convert("RGB")`. C++: one RGBA-to-RGB copy into a new buffer, which is summed. Both end with an RGB copy of the scale-1 canvas. |
| Timer scope | Per document, from engine construction through unload: load from memory, every page result, consumption, drain, unload. Gate throughput = pages / Σ document timers. C++ prints this sum as `wall_s`; Python records `total_s` per document (`construction_load_s + page_processing_s + unload_s`). Timed bookkeeping: C++ writes one timing-CSV row per page, Python one JSONL row per page; both draw a progress bar. |
| Processes and repetitions | Each driver in a fresh process per repetition; 3 repetitions; report the median and min–max. |
| Memory | Peak RSS is the OS high-water mark of the driver process (`_performance_memory.py`, profile mode, 50 ms samples). The §15.2 RSS reference is the Python driver's 12-thread peak RSS, median of 3, at the commit of this spec. Live retained storage: `tests/cpp/probe_retained_memory.cpp` (below). |
| Recorded | Source commit and diff hash, `run_scaling.exe` and extension SHA-256, every benchmark script's SHA-256, launcher SHA-256, `uv.lock` SHA-256, package versions, Python and qpdf versions, machine, `native-flags.make` and `CMakeCache.txt`, the dataset repository and requested/resolved revision with the ordered file identity, queue bound, scale, threads, repetitions, memory method, and the effective decode and render configs. |
| Label | `8.0.0-dev at <commit>`: implementation equal to 7.28.0 apart from the port steps 1a–2e (L44 B2). |

## Gate figures

- **Throughput ratio** = Python throughput / C++ throughput, per repetition (both
  drivers run in the same repetition), reported as median and min–max. The
  §15.2 throughput gate compares this ratio with its threshold.
- **RSS**: Python 12-thread peak RSS, median and range; C++ `render-with-text`
  12-thread peak RSS as context.
- **Retained bytes per page**: the probe's figure on the fixed sample.

## Retained-memory probe

`probe_retained_memory <bo767 pdf dir> 25 12`, built with
`-DDOCLING_PDF_BUILD_MEMORY_PROBE=ON`. It renders every 25th page of the sorted
corpus (2,190 pages) with the gate's decode and render configuration, one engine
per document, keeps every page decoder and drops its image (whose bytes it
reports separately). It reports
`(in-use heap with all results kept − in-use heap after freeing them) / pages`,
from `malloc_zone_statistics` on macOS and `mallinfo2` on glibc, after a
native-memory release. Caches that outlive the pages are not counted. The same
probe runs again after page finalization (step 3a.2) as the memory gate.

## Shapes on and off (O1)

`run_scaling.exe --mode parse-without-bitmaps --create-word-cells=true
--create-line-cells=true --keep-shapes=true|false --threads 12
--max-concurrent-results 32 --scale 1`, 3 fresh processes each, under the same
document structure, loading and consumption (no image), with wall time and peak
RSS. Recorded for plan decision O1 (step 4b); not a gate.
