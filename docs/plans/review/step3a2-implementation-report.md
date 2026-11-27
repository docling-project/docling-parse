# Step 3a.2 (page finalization on the parser path): implementation report

- Scope: ledger L44 (B1, B5, B8), L45 (retained memory reported only), L40, L42; scoping report §1.1–§1.3, §4, §5.2 (option (a)), §6 "3a.2"; plan §8, §14 "3a" and the migration rule (the pybind11 `PageParseResult` contract stays until 5b).
- Base: `8dee548` on `main`. Commits `f9b0a9e` (code) plus this report, as Christoph Auer with sign-off. Nothing pushed; no branch or worktree; `LEDGER.md` and the plan not edited.
- Verdict: **done.** Both engine workers move each decoded page into a new internal `pdflib::page_storage` and destroy the decoder (resources, QPDF handles, the one-page QPDF and its buffer) before publishing. `run_scaling` follows automatically: it drives the same engines (3a.1). The Python API is unchanged; Docling's `_require_page_decoder().get_page_shapes()` works. The regression suites pass. Retained memory per page drops **from 9.47 MB to 7.09 MB (−25 %)**. The drop is not larger because what remains is page content the finished page needs, mostly decoded bitmap samples kept for re-rendering (§7).

## 1. Commits

| Commit | What |
|---|---|
| `f9b0a9e` | `page_storage` type, `pdf_decoder<PAGE>::finalize()`, finalization in both workers, the duplicate copies dropped, the pybind11 rebinding, `run_scaling`, the probe and the C++ tests switched to `page_task_result::page`. 18 files, +726/−706 (most of it the query code moving from `page.h` to `page_storage.h`). |
| this report | `docs/plans/review/step3a2-implementation-report.md` |

One code commit instead of several checkpoints: the type, its producer, its two consumers (workers, binding) and the result field change together, and no intermediate state builds both the Python module and the tests.

## 2. The storage type

`src/parse/pdf_decoders/page_storage.h`, `class pdflib::page_storage`, internal (no public `Page`, no C ABI: 3b). It holds by value the members of scoping §1.2 that a finished page reads:

| Member | Note |
|---|---|
| `page_number` | the decoder's original (0-based) page number |
| `page_dimension` | boxes, angle, boundary (plain values) |
| `page_cells` + `char_cells_kept` | **one** char stream. It is the base stream `intersects_with(chars=true)` reads and, when `keep_char_cells` was set, also what `get_char_cells()` returns (otherwise an empty `no_char_cells`). |
| `has_marked_content` | `get_marked_content()` now walks `page_cells` under this flag (same result: the flag is false when chars are not kept) |
| `page_shapes`, `page_images`, `page_widgets`, `page_hyperlinks` | the public tables |
| `word_cells`, `line_cells`, `word/line_cells_created` | |
| `instructions` | render input and the input of the three shape queries |
| `page_frame_angle/delta/origin` | the frame the queries map instruction space into |
| `timings` | including the render timings the renderer worker merged before finalization |

Methods (moved, not copied, from `pdf_decoder<PAGE>`): the getters above, `get_marked_content`, `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`, `to_page_frame_point` (and the private `to_page_frame`), `get_timings`, `get_instructions`, and a debug `get(decode_config)` (§4). The decoder keeps the decode-side getters the editor and the native tests use (`get_word_cells`, `get_line_cells`, `get_instructions`, `get_page_images`, `get_page_shapes`, `get_char_cells`, …), unchanged for the editor path (4e).

`pdf_decoder<PAGE>::finalize()` (`page.h`, end of file) builds the storage with `std::move` of every member above and returns a `shared_ptr<page_storage>`. For the moves to be moves: the five page-item containers (`page_item<PAGE_CELLS|SHAPES|IMAGES|WIDGETS|HYPERLINKS>`) had empty user-declared destructors, which suppress the implicit move operations, so every `std::move` (and every `x = f(x)` in the sanitizers) silently copied. The empty destructors are deleted; a `static_assert(std::is_nothrow_move_assignable_v<…>)` in `page_storage.h` fails if one comes back (checked: a struct with a vector and a user destructor fails the assert, one without passes).

## 3. What is destroyed, and where

| Worker | Finalization | Then |
|---|---|---|
| Parser, `src/engine/docling_threaded_parser.h:89-92` (finalize at `:91-92`) | after word and line cells, inside the per-page `try`, before `total_s` and `success = true` | `page_decoder.reset()` destroys the decoder: its `owned_qpdf_document` (the one-page QPDF), `owned_buffer` (the one-page PDF bytes; the decoder is its only owner, `document.h:490-506`), `qpdf_page` and the six `qpdf_*` resource handles, the six resource objects, `acroform_fonts`, `json_page`/`json_annots`, `page_config` and the transient sanitized line cells |
| Renderer, `src/engine/docling_threaded_renderer.h:177-180` | after the eager render, `get_canvas()` and both timing merges, inside the `try`, before `total_s` and `success = true` | same |

A `bad_alloc` in `finalize()` therefore becomes a page error, as decode errors do (D-R7); `worker_containment` stays green. The decoder's destruction (freeing its QPDF) now happens in the worker and is inside `total_s`; before, it happened wherever the consumer dropped the result. `success = true` moved after finalization in the renderer (it was set before `get_canvas()`; the catch block reset it either way, so the outcome is the same).

The result field is renamed: `page_task_result::page_decoder` (`shared_ptr<pdf_decoder<PAGE>>`) → `page_task_result::page` (`shared_ptr<page_storage>`), `docling_threaded_results.h:35-36`.

## 4. Duplicate copies removed (O5 option (a))

| Copy | Was | Now |
|---|---|---|
| `char_cells` | a full copy of `page_cells` at the end of `decode_page` (`page.h` before: `:991-995`) | not made; `get_char_cells()` returns `page_cells` when chars are kept (decoder and storage) |
| sanitized `shapes`, `images` | copies of `page_shapes`/`page_images` in `sanitise_contents`; only `get()` JSON read them | not made; the members are deleted |
| sanitized `cells` | line cells made in `sanitise_contents`, reused by `create_line_cells` | kept in the decoder (it is the reuse source), not moved to storage |
| `page_shape` segment track (`seg_ops/seg_x/seg_y`) | copied into every kept `page_shapes` item; its only reader is the copy into the shape instruction (now `shape.h:838-844`, read from `curr_shapes`) | `page_shapes.back().clear_segments()` right after the push (`pdf_states/shape.h:833-835`); the instruction keeps its own copy. The current path (`curr_shapes`) keeps its segments for the clip capture. |

Both representations stay: `page_shapes` (flattened per-subpath table, what `get_page_shapes()` returns) and the shape instructions (render geometry and the three queries).

Debug JSON: `page_storage::get()` emits `page_number`, `timings` and the `original` section of the old `pdf_decoder<PAGE>::get()`. The `sanitized` section (copies of the same images and shapes, plus the sanitized line cells) and `annotations` (debug-only `json_annots`) are gone. Its only caller is `tests/cpp/test_locale.cpp`, which compares the parse under the C and a comma locale; it now adds the word and line cells to its JSON, so the line cells the old `sanitized.cells` covered are still compared.

Also deleted: `pdf_decoder<PAGE>::save_pdf_page` (no caller; it was the only reader of `qpdf_page` after decode).

## 5. Python rebinding

`app/pybind_parse.cpp`: `pybind11::class_<pdflib::page_storage, shared_ptr<…>>(m, "PdfPageDecoder")` with every method name, argument name, default and return policy unchanged (`get_page_number`, `get_page_dimension`, `get_char_cells`, `get_marked_content`, `get_word_cells`, `get_line_cells`, `get_page_shapes`, `get_page_images`, `get_page_widgets`, `get_page_hyperlinks`, `has_word_cells`, `has_line_cells`, `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`, `get_timings`, `get_timings_raw`, `get_static_timings`, `get_dynamic_timings`, `export_render_instructions_json`, `export_bitmap_artifacts`, `render_image`). `_PageDecodeResult.get()` and `_PageRenderResult.get()` return `(storage, timings)` as before. `docling_pdf/pdf_parser.py` is untouched.

Dropped bindings: `create_word_cells` and `create_line_cells` (no caller in `docling_pdf/`, `tests/` or `scripts/`; they mutated the page; scoping §6 asks for their removal). No `.pyi` stub lists them.

## 6. Regression and test evidence (macOS 27, Apple M3 Max, Release)

| Check | Result | Baseline |
|---|---|---|
| `pytest tests/test_regression_threaded_parse.py tests/test_regression_parse.py tests/test_regression_threaded_render.py` (regression corpus against groundtruth; threaded parse, parse, threaded render) | **56 passed, 1 skipped** (17 min; the skip is `test_regression_parse.py:1326`'s condition) | — |
| the other seven `tests/test_regression_*.py` (cell contraction, composite-font and embedded-font rendering, locale safety, pypdfium cited pages and render, structure classmap) | **62 passed** | — |
| directly affected unit tests (rerender of reduced bitmaps, render-worker exit, threaded page range, threaded cancellation, text render modes) | 30 passed, 1 skipped | — |
| full `uv run pytest tests/test_unit_*.py` (once, at the end) | **1164 passed / 8 failed / 14 skipped** (1186 collected) | 1292 passed / 2 failed / 15 skipped |
| ctest, Python-off build (`DOCLING_PDF_BUILD_PYTHON=OFF`, threaded, structure, memory-probe and Blend2D tests; a superset of the `checks.yml` five) | **13/13** | 13/13 |
| ctest, Python-on build (fresh `/tmp/step3a2/build-py`, same test options) | **13/13** | 13/13 |
| `uv run pre-commit run --all-files` | **green** | green |
| Python check | `PdfPageDecoder` has `get_page_shapes`, no `create_word_cells` | |

**The full unit suite against the baseline.** All 8 failures are in `tests/test_unit_performance_report.py`, which runs only the benchmark shell tooling and does not touch the extension: the 2 known environment failures (`test_incremental_launcher_checks_cache_before_building[…]`), plus 6 `test_launcher_downloads_selected_repository_and_checks_snapshot_counts[…]` cases that fail with `FileNotFoundError: 'uv.lock'`. Those 6 come from 3a.1: `9cb5cf4` made the launcher hash `uv.lock` (`refresh_performance_benchmarks.sh:392`), and the test's fake repository has no `uv.lock`. Neither file changed here. The collected count (1186, against 1309 in the 2e baseline) does not depend on this change: no test file changed since 2e, and collection does not use the two removed bindings. So it is environment drift since 2e, most likely the switch of `.venv` to CPython 3.15 that 3a.1 recorded. Every test that exercises the extension passes.

Results equal by construction as well: no decode or query algorithm changed. Members move instead of being copied, the dropped copies had no reader, and `get_marked_content` walks the same cells.

## 7. Retained memory per page (probe, before and after; report only, L45)

`probe_retained_memory <bo767> 25 12` (2,190 pages, every 25th page of bo767 at `221c19e7…`, 12 threads, render-with-text, gate configuration), Python-off Release build in `/tmp/step3a1/build-native`, same sample and binary build options both times.

| | Before (HEAD `8dee548`) | After (`f9b0a9e`) |
|---|---|---|
| pages / errors | 2,190 / 0 | 2,190 / 0 |
| heap in use, all results held | 20,745,174,880 B | 15,536,526,112 B |
| heap in use after freeing them | 13,981,616 B | 13,981,616 B |
| **retained bytes per page** | **9,466,298** | **7,087,919 (−25.1 %)** |
| eager image per page (reported separately) | 1,984,901 | 1,984,901 |
| peak RSS | 8.34 GB | 9.86 GB |

The "before" run reproduces 3a.1's 9,466,133 B. Peak RSS is not comparable between runs (macOS compresses idle pages; it moved by 2 GB between identical-code runs in 3a.1 and here).

**Why the drop is not larger.** The decoder machinery (QPDF, buffer, resources, duplicate copies) was 2.38 MB of the 9.47 MB. The rest is content the finished page keeps. A one-off, uncommitted split run of the same probe frees the components of every kept page in turn (another run of the after state, 7.01 MB/page in total):

| Component | Bytes per page | Note |
|---|---|---|
| render instructions | 4,777,219 | of which **3,365,062** decoded bitmap samples (`bitmap_instruction` data and alpha) |
| `page_images` | 996,361 | of which 752,709 are QPDF-`Buffer` stream bytes (raw, codec, decoded), shared with the bitmap redecoders |
| char cells (`page_cells`) | 981,059 | |
| word cells | 154,861 | |
| `page_shapes` | 41,074 | after the segment drop |
| line cells | 23,524 | |
| rest (dimension, widgets, links, timings, storage object) | 39,867 | |

So 68 % of what a page retains is render input (decoded samples plus stream bytes for the re-render path). Shrinking it means not keeping decoded samples on finished pages, re-decoding them on demand from the encoded bytes, which is a render-closure design question (4c, with `RenderContext`), not a dead copy. Recorded as a backlog candidate (§11). `page_shapes` is 0.6 % of retained bytes, so O5 option (b) has no memory case.

## 8. Open closure items for 3a.3 and 4c

| Item | Where | For |
|---|---|---|
| Re-render (`render_image`) builds `renderer<BLEND2D>(config)` with the process-default font resolver and FreeType cache | `app/pybind_parse.cpp:807`; `freetype_font_cache::default_cache()` `src/render/freetype_font_cache.h:72,209`; `blend2d_font_resolver::default_resolver()` `src/render/blend2d_font_resolver.h:46,307`, used at `src/render/blend2d_renderer.h:297,1946,1956` | 4c (`RenderContext`, §8 item 2) |
| `thread_local` CMYK memo used by every render, eager or re-render | `src/render/blend2d_renderer.h:1656-1672` | 4c |
| Bitmap redecoder captures `page_item<PAGE_IMAGE>` by value, with `shared_ptr<Buffer>` stream data (QPDF `Buffer`, heap-owned, not tied to a `QPDF`) | `src/parse/pdf_states/bitmap.h:653-665`; `page_image.h:85-123` | 3a.3 (item 1 audit, ASan run at a finer scale) |
| `page_image::tint_colorspace` keeps a `pdf_resource<PAGE_COLORSPACE>` (decoded vectors and functions, no QPDF handle found) on the page | `src/parse/page_items/page_image.h:110`; `page_colorspace.h:80-94` | 3a.3 (certify as a decoded value, item 1) |
| `page_images` stream buffers, soft masks, palettes, tiling cells (`shared_ptr<pdf_render_instructions>` also cached by the destroyed pattern resource), embedded font blobs: heap-owned by audit reading, not yet proven | scoping §4 item 1 | 3a.3 (ASan/UBSan: decode → finalize → destroy → render and query) |
| No lazy QPDF read found: the storage's queries, `get()` and getters read only its own members; nothing in `page_storage.h` names a QPDF type | `src/parse/pdf_decoders/page_storage.h` | 3a.3 proves it under ASan |

## 9. Deviations

- One code commit, not several checkpoints (§1).
- `char_cells`, the sanitized `shapes`/`images` and the shape segments are not produced at all, rather than produced and dropped at finalization: the same retained result, without the transient copies. This also applies to the editor's own decoder (4e scope) because the decode code is shared; it changes no output there (the editor reads only word and line cells, instructions and page images).
- The page-item containers' empty destructors were deleted, so `std::move` moves (needed for finalization to move rather than copy; also turns existing `x = f(x)` copies in the sanitizers into moves).
- `pdf_decoder<PAGE>::get()` became `page_storage::get()` without the `sanitized` and `annotations` sections (§4).
- Decoder destruction moved inside the worker's `total_s` (§3).
- `create_word_cells`/`create_line_cells` bindings and `save_pdf_page` deleted (scoping §6, no callers).

## 10. Not verified

- **Linux and Windows builds.** The change is standard C++ in headers (`<type_traits>` asserts on `std::vector`-only classes, moves, a new header), no platform-specific code, so no arm64 container build was run (brief: only for platform-sensitive changes).
- ASan/UBSan finalization proof: 3a.3.
- The bo767 throughput benchmark (not run, per brief); the effect of moving decoder destruction into the worker on throughput is unmeasured.
- The split table of §7 comes from an uncommitted probe variant, one run.
- The full unit suite was not rerun at the base commit in today's environment. The comparison with the 2e baseline in §6 rests on the failures being in tooling tests that do not change here.

## 11. Backlog candidates (L42)

| Item | Class |
|---|---|
| Finished pages keep decoded bitmap samples (3.37 MB/page on the bo767 sample, 48 % of retained bytes) plus the encoded stream bytes, for re-rendering. Keeping only encoded bytes and decoding on demand (or dropping samples once the eager render is taken) would roughly halve retained memory; a render-closure decision for 4c. | pre-existing (design) |
| `sanitise_contents` still computes line cells when `create_line_cells` is off and nothing reads them. | pre-existing |
| `populate_json_objects` fills `json_page`/`json_annots`, which nothing reads any more (the debug `get()` that printed `json_annots` moved to storage without it); the option is now a no-op apart from its timings. | pre-existing (no caller ever read it with the option set; now it has no reader at all) |
| `page_item_sanitator<PAGE_DIMENSION>::sanitize(PAGE_SHAPES)` never filters (scoping §7). | pre-existing, upstream |
| `test_launcher_downloads_selected_repository_and_checks_snapshot_counts` (6 cases) fails since `9cb5cf4`: the launcher now hashes `uv.lock`, the test's fake repository lacks one. One-line fixture fix; 3a is reviewed together, so the host may prefer fixing it in 3a.3. | pre-existing (introduced by 3a.1) |
