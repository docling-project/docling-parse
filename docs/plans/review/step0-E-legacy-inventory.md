# Step 0 / Investigation E: legacy inventory

- Repo: `docling-pdf` (fork of docling-parse), HEAD `2c1d106` (v7.28.0). Read-only investigation, 2026-11-25.
- Inputs: `docs/plans/LEDGER.md` (directive **U3**: remove the non-threaded parser facade and any other dead or old code), `docs/plans/standalone-multilanguage-bindings.md` rev 2 (§1, §9, §10, §11 Phase 6).
- External consumers checked: local Docling checkouts `docling_release` (`c08a7cc1`, 2026-11-17, `v2.150.1-8`), `docling_pr5538` (2026-11-23), `docling-second` (2026-10-01); `docling-core` (`65f1b1ab`, 2026-10-29); `docling-eval`, `docling-serve`, `docling-jobkit`, `docling-agent`, `docling-mcp`.
- Method: `git ls-files` plus `wc`/`du` for sizes, an include graph over `src/ app/ tests/` (a Python script that resolves `#include`), and `git grep` for callers. Nothing was built or run.

Classes used below:
- **REMOVE-NOW**: nothing that stays depends on it, and tests stay green (at most a one-line edit to a link or an include).
- **REMOVE-AFTER-x**: still needed until successor x exists (a plan phase or section, or a port of tests).
- **KEEP**: the plan needs it.
- **DECIDE**: the user has to answer a question.

---

## 1. Headline findings (the plan should change)

1. **Plan claim C18 is stale. No Docling code uses the non-threaded facade.** Since Docling #4244 (`ca0ecd41`, 2026-09-16), `DoclingParseV2DocumentBackend` and `DoclingParseV4DocumentBackend` are deprecated subclasses of `ThreadedDoclingParseDocumentBackend`:
   ```
   docling_release/docling/backend/docling_parse_v4_backend.py:16: class DoclingParseV4DocumentBackend(ThreadedDoclingParseDocumentBackend):
   docling_release/docling/datamodel/pipeline_options.py:1362: ... We do not support the single threaded DoclingPdfParser ... from docling-parse!
   ```
   `grep -rln 'DoclingPdfParser'` finds the class only in that comment. `docling-core` does not import `docling_parse` at all. The only external user found is a scratch file, `docling-eval/.local/load_dataset_and_call_docling_parse.py`. **So the facade's only remaining dependants are inside this repo: tests, benchmarks and `visualize.py`.** Combined with the rename (U5: older Docling pins `docling-parse<8`, so a new `docling-pdf` package carries no compatibility promise), U3 allows deleting the facade early, before Phase 1, rather than in Phase 6.

2. **Docling uses more of the legacy surface than §9 and C18 list.** These items are missing from the "Retained capabilities" table:
   - `ThreadedDoclingParsePageBackend.get_thin_shape_boxes()` calls `self._result._require_page_decoder().get_page_shapes()` and then `shape.get_x()` / `get_y()` (`docling_release/docling/backend/docling_parse_backend.py:312`). This is a private reach into the **raw page-decoder binding**, which §9 deletes. The table has no successor for "per-path painted shape geometry".
   - `unload()` drains with `while self.parser.has_tasks(): self.parser.get_task()` (line 465). §9 deletes `has_tasks`/`get_task`. The successor is `Run::cancel` or dropping the run, which should be stated.
   - Docling passes `DecodeConfig(enforce_same_font=...)`, a deprecated no-op field, and sets `release_native_memory_every_n_pages` (exposed as a Docling CLI option, `cli/main.py:1544`). §9 deletes both; Docling's CLI option needs a migration note.
   - `ContentConfig` and `ContentLevel` are built by Docling (`_make_docling_parse_page_content_config`). This is known (§9), but the removal has to come after the Docling release that migrates.
   - `docling/backend/docx/drawingml/utils.py` (pr5538) uses `DoclingThreadedPdfParser` + `RenderConfig` only to rasterize LibreOffice output. This is a render-only consumer that the Phase 4 migration has to cover.
   - `docling/utils/pdf_outline.py` imports `PdfTableOfContents` from `docling_parse.pdf_parser`, which re-exports a docling-core type. That re-export disappears when docling-core goes (Phase 6).

3. **The regression oracle runs on the non-threaded facade.** `tests/test_regression_parse.py::test_reference_documents_from_filenames` (`DoclingPdfParser`, `PdfDocument`) is the only writer of parser groundtruth (`--update-groundtruth`), of the `.char/.word/.line.txt` textline exports, and of the annotations/TOC groundtruth. `test_regression_threaded_parse.py` only reads the same `*.py.json` files (`load_segmented_page`). The groundtruth format is **`SegmentedPdfPage` JSON (pydantic, docling-core)**. Deleting the facade, or docling-core, therefore means porting the groundtruth writer first, and the plan has to say what happens to the HF dataset format (`docling-project/regression-dataset-for-docling-parse` @ `7f1cfbf1`). §12 is silent on this.

4. **The test-port cost is large.** 36 test files (~10.1k lines, ~298 test functions) use `DoclingPdfParser`; see the list in §4.6. Most go through one shared helper, `tests/pdf_builder.py::parse_page` (used by 16 files), so porting that helper to the threaded parser removes most of the dependency.

5. **The "static parse library" (§10) is a CLI translation unit.** `CMakeLists.txt`: `add_library(parse STATIC "${TOPLEVEL_PREFIX_PATH}/app/parse.cpp")`. `app/parse.cpp` contains `int main()` and the `plib::parser` driver, and `pdf_parsers` links it. The engine is header-only. In addition, the core umbrella header `src/parse.h:29` includes `<cxxopts.hpp>`, an argument-parsing library the core never uses. §10 has to replace this, not only "make Python optional".

6. **A second legacy facade is missing from §9.** `src/parse/parser.h` (`plib::parser`, 428 lines, JSON in and out) is used only by `app/parse.cpp`. Together with the random-access cache in `pdf_decoder<DOCUMENT>` (see §4.2), it is "old code" in U3's sense.

---

## 2. Summary table

| # | Item | Size | Class |
|---|---|---|---|
| A1 | `src/render/naive_renderer.h` + `NAIVE` enum + include in `src/render.h` | 125 + ~3 lines | REMOVE-NOW |
| A2 | `page_item_sanitator<PAGE_CELLS>::sanitize_bbox(...)` legacy overload (`cells.h`) | ~50 lines | REMOVE-NOW |
| A3 | `cmap_parser::populate_range_mapping_legacy` + commented calls (`cmap.h`) | ~30 lines | REMOVE-NOW |
| A4 | `#include <cxxopts.hpp>` in `src/parse.h` (move to the 4 apps that use it) | 1 line (+4 includes) | REMOVE-NOW |
| A5 | `app/page_images.cpp` + 6 commented-out CMake lines | 183 + 6 | REMOVE-NOW |
| A6 | `get_document_timings` Python bindings (3 classes) | ~15 lines | REMOVE-NOW |
| A7 | `cmake/extlib_qpdf_v10.cmake`, `extlib_qpdf_v11.cmake` (+ commented include), `extlib_pybind11.cmake`; commented-out `docling_parse` module lines in CMakeLists | 182 + ~6 lines | REMOVE-NOW |
| A8 | `.github/workflows/rhel.yml` (no-op job) + its job in `ci.yml` | 36 + 3 lines | REMOVE-NOW (see D4 for `build_rhel.sh`) |
| A9 | `docs/PDF32000_2008.pdf` (byte-identical to the dataset copy) | 21 MB | REMOVE-NOW |
| A10 | `docs/legacy/` (V1/V2 benchmarks; `dln-v1.pdf` duplicates the dataset) + 2 links | 524 KB, 7 files | REMOVE-NOW |
| A11 | Orphan perf dirs `docs/performance_benchmarks/{amd_ryzen_..._performance-dataset-bo767, apple_m3_max_performance-dataset-bo767_render}` | ~2.1 MB, 17 files | REMOVE-NOW |
| A12 | Stale `tests/tools/*` references (deleted in `38bf252`) in `tests/README.md`, `tests/constants.py`, `tests/groundtruth_io.py` | ~12 lines | REMOVE-NOW (doc fix) |
| A13 | `MANIFEST.in: recursive-include tests *` (would put a local 3.4 GB `tests/data` into an sdist) | 1 line | REMOVE-NOW (add `prune tests/data`) |
| B1 | Python `PdfDocument` + `DoclingPdfParser` (`pdf_parser.py:979–1433`) | 455 lines | REMOVE-AFTER test port (T-port) |
| B2 | Native `pdf_parser` class binding (`app/pybind_parse.cpp:776–1072`, without the static page count) | ~260 lines | REMOVE-AFTER T-port; the static page count needs a home (B9) |
| B3 | `src/pybind/docling_parser.h` | 635 lines | REMOVE-AFTER T-port |
| B4 | `pdf_decoder<DOCUMENT>` random-access cache: `decode_page` (cached), `get/has_page_decoder`, `unload_page(s)`, `decode_document`, `do_thread_safe=false` branch, `get_meta_xml`/`get_table_of_contents` (duplicated by `get_annotations`) | ~150 lines | REMOVE-AFTER B3 + D1 (apps) + port of 3 C++ tests |
| B5 | `docling_parse/visualize.py` (shipped in the wheel) | 292 lines | REMOVE-AFTER port to threaded (Phase 4) or DECIDE D6 |
| B6 | pydantic conversion path: `_to_*_from_decoder`, `segmented_page_from_decoder`, `ContentLevel`/`ContentConfig`, the pydantic models in `pdf_parser.py` | ~600 lines | REMOVE-AFTER Phase 4 Docling release + groundtruth comparator port (Phase 6) |
| B7 | Raw `PdfPageDecoder` + item/container getter bindings (`pybind_parse.cpp:404–730`) | ~330 lines | REMOVE-AFTER Phase 3 successor for per-path shapes (missing from the plan) + Phase 4 |
| B8 | `has_tasks`/`get_task`, `_threaded_pdf_parser`/`_threaded_pdf_renderer` split, `release_native_memory_every_n_pages` + `src/pybind/native_memory.h`, `do_thread_safe` | — | REMOVE-AFTER Phase 4 (Docling uses them) |
| B9 | `pdf_parser.get_number_of_pages[_from_bytesio]` static | ~50 lines | REMOVE-AFTER library-level `page_count(Source)` (§9) |
| B10 | Deprecated `decode_config` fields (`config.h:40–47`) + Python `DecodeConfig` mirror | ~40 lines | REMOVE-AFTER Phase 4 (Docling passes `enforce_same_font`) |
| B11 | `setlocale` in `docling_parse/__init__.py` | 35 lines | REMOVE-AFTER D-N11 (Phase 4) |
| B12 | `src/pybind/utils/pybind11_json.h`, pybind11 build bits, `tests/cpp/test_threaded_cancellation.cpp` (`pybind11::embed`) | 230 + … | REMOVE-AFTER Phase 4 (nanobind) / Phase 2 |
| B13 | `docling-core` and `pydantic` dependencies | — | REMOVE-AFTER Phase 6 (B6 + groundtruth) |
| B14 | Duplicate document readers (parse outline vs edit outline, etc.) | — | REMOVE-AFTER Phase 3 (D-R3) |
| B15 | Hot-path `to_json` / `populate_json_objects` | — | REMOVE-AFTER Phase 3; apps use `--populate-json` (D1) |
| D1 | CLI apps `parse.exe`, `render.exe`, `analyse.exe`, `parse_fonts.exe` + `plib::parser` + `bitmap_exporter.h`; `run_scaling.exe` | ~1.9k + 428 + 203; 1527 | DECIDE |
| D2 | Timing of the facade removal (now vs Phase 6) | — | DECIDE |
| D3 | `.plans/` (18 files, 592 KB; `planned/` is stale) | — | DECIDE |
| D4 | `USE_SYSTEM_DEPS` + `qpdf_compat.h` (qpdf 10 shim) + `build_rhel.sh` | — | DECIDE |
| D5 | `scripts/export_dclx.py` (docling-core demo, no references) | 297 | DECIDE |
| D6 | README rewrite and `docs/visualisations/` (2.7 MB of README images made with `visualize.py`) | — | DECIDE |
| D7 | `docs/quality_benchmarks/rendering-examples/` | 146 MB, 145 PNGs (all referenced) | DECIDE |
| D8 | Python 3.10 still in classifiers and CI/wheel matrices (§10 says 3.11+) | — | DECIDE |
| D9 | `pillow` as a hard runtime dependency | — | DECIDE |
| D10 | Upstream-only CI (`cd.yml`, `release.yml`, `.github/scripts/release.sh`, `mergify.yml`, `dco-advisor.yml`, repo-name guards in `ci.yml`) | — | DECIDE (rename) |
| K | Editor stack, threaded orchestration, render debug exporters, benchmarks, regression tooling, all fetched libraries in use | — | KEEP |

---

## 3. REMOVE-NOW: details and evidence

**A1. Naive renderer.** No code instantiates it:
```
$ grep -rn 'renderer<NAIVE>\|<NAIVE>' src app tests   -> only src/render/naive_renderer.h itself
$ cat src/render.h -> #include <render/naive_renderer.h>   (sole includer; render.h used by app/render.cpp, analyse.cpp, run_scaling.cpp)
```
Latent bug: `renderer<NAIVE>::renderer():` (line 43) is a non-`inline` definition in a header, which becomes an ODR violation as soon as two translation units include it. Remove the file, its include in `render.h`, and the enumerator `NAIVE` (keep `BLEND2D`; `template_renderer.h` also has commented `SKIA`/`OPENCV` entries).

**A2. Legacy contraction entry.** `cells.h:150` documents it as "Legacy in-place entry point … tuning parameters … accepted only for source/API compatibility". It has no callers:
```
$ grep -rn 'sanitize_bbox(' src app tests  -> only the declaration (cells.h:170) and definition (cells.h:1634)
```

**A3. Legacy CMap range mapper.**
```
cmap.h:83  // Legacy implementation - kept for comparison ...
cmap.h:899 // Legacy implementations:
cmap.h:901 //populate_range_mapping_legacy(begin, end, mapping, tgts, csr_range, _map);
$ grep -rn populate_range_mapping_legacy src -> decl :84, def :493, commented call :901 only
```

**A4. `cxxopts` in the core header.** `src/parse.h:26–29` includes `<cxxopts.hpp>` ("json.hpp must be included before cxxopts.hpp", PR #248). Only the apps use it (`cxxopts::` in `app/{parse,render,analyse,run_scaling}.cpp`), and they rely on `parse.h` for the include. Move the include into those apps. This removes a CLI dependency from the future C-ABI build.

**A5. `app/page_images.cpp`.** Its target is commented out in all 6 places in `CMakeLists.txt` (`# add_executable(page_images.exe ...`, etc.), so it is never built. It is also the only other user of `parse/qpdf/qpdf_compat.h` outside `src`. Last touched 2026-02-19.

**A6. `get_document_timings` bindings** (`pybind_parse.cpp:1001, 1258, 1539`): `git grep 'get_document_timings' -- '*.py'` returns nothing. The C++ method stays, because `tests/cpp/test_structure_concurrency.cpp` uses it.

**A7. CMake leftovers.** `CMakeLists.txt` includes only `extlib_qpdf_v12.cmake`. `# include(cmake/extlib_qpdf_v11.cmake)` is commented and `extlib_qpdf_v10.cmake` is referenced nowhere. `extlib_pybind11.cmake` is referenced nowhere (`find_package(pybind11 CONFIG REQUIRED)` is used instead):
```
$ grep -rln 'extlib_pybind11\|extlib_qpdf_v10\|extlib_qpdf_v11' --exclude-dir=.git .  -> CMakeLists.txt (commented v11), cmake/extlib_pybind11.cmake (self)
```
Also drop the commented `#pybind11_add_module(docling_parse ...)`, `#add_dependencies(docling_parse ...)` and `#install(TARGETS docling_parse ...)` lines.

**A8. RHEL CI job.** `rhel.yml` comments out the build step. The live job only runs `apt-get install podman`, and `ci.yml` still calls it on every push. Removing the workflow and its `ci.yml` job loses no coverage. (Whether to keep `build_rhel.sh` and system-deps support is D4.)

**A9. `docs/PDF32000_2008.pdf` (21.4 MB).** `shasum` gives `afe8cc6a…` for both this file and `tests/data/regression/PDF32000_2008.pdf` in the upstream checkout's downloaded dataset. Tests use the dataset copy (`tests/constants.py: LARGE_SAMPLE_PDF = f"{REGRESSION_DIR}/PDF32000_2008.pdf"`). The only reference to the docs copy is prose in `.plans/completed/resolve-bookmarks-using-page-aware-PDF-outlines.md:511`. The file is not in the sdist (`MANIFEST.in` has no `docs`). Deleting it shrinks the checkout, not the git history.

**A10. `docs/legacy/`.** This is the "historical V1 vs V2 benchmarks" page. V1 and V2 parsers no longer exist (U3). `docs/legacy/dln-v1.pdf` is byte-identical (`fe257ed8…`) to `tests/data/regression/dln-v1.pdf`. Two links have to be edited: `README.md:329` and `docs/performance_benchmarks.md:127`.

**A11. Orphan performance directories.** `git grep amd_ryzen_7_9800x3d_8-core_processor_performance-dataset-bo767` finds nothing. `apple_m3_max_performance-dataset-bo767_render` is referenced only from `.plans/completed/render-performance-investigation.md`. Current publications live under `docs/performance_benchmarks/{bo20,bo767}/<machine>/`. `scripts/tools/update_performance_docs.py --check` (in CI) only enforces size budgets, so deleting these lowers the tree size and cannot break the check.

**A12. Stale `tests/tools` references.** `tests/tools/` was deleted in `38bf252` (2026-09-11; `git log --diff-filter=D -- tests/tools`). It is still documented in `tests/README.md:129–130, 220–235, 596–598` (`select_regression_pages.py`, `recompress_groundtruth.py`, `prune_groundtruth.py`), in `tests/constants.py:17`, and in the `tests/groundtruth_io.py` docstring. Either delete the references or restore the tools; the regression workflow is worth confirming with the user.

**A13. `MANIFEST.in`.** `recursive-include tests *` pulls an untracked `tests/data` (3.4 GB once the corpus has been downloaded) into any local `uv build --sdist`. Add `prune tests/data`. CI's `checks.yml` runs `uv build` after unit-only tests, which do not download the corpus, so CI is currently unaffected.

**REMOVE-NOW total:** about 580 lines of C++/CMake/CI code, about 24 MB and roughly 26 files of docs and binaries, plus small doc and link edits. None of it touches a public API used by Docling.

---

## 4. REMOVE-AFTER: details and evidence

### 4.1 The non-threaded facade (B1–B3, U3's primary target)

| Piece | Where | Dependants found |
|---|---|---|
| `PdfDocument`, `DoclingPdfParser` | `docling_parse/pdf_parser.py:979–1433` | 36 test files; `visualize.py`; `README.md:75–82`; benchmarks `run_performance_benchmarking.py` (11 refs), `run_performance_analysis.py` (3), `run_quality_benchmarking.py` (2), `run_performance_benchmarking_with_docling_settings.py` (2), `refresh_performance_benchmarks.sh` (2). **No Docling code.** |
| native `pdf_parser` class | `app/pybind_parse.cpp:776–1072` | `pdf_parser.py`; `tests/test_unit_page_count.py` (static page count); `tests/test_unit_pdf_editor_safety.py:345`, `scripts/benchmarking/run_editing_benchmark.py:109` and `run_text_extraction_quality.py:245` only construct it to set the loguru level (successor: library `set_log_level`, D-R4) |
| `docling::docling_parser` | `src/pybind/docling_parser.h` (635) | only `app/pybind_parse.cpp` includes it |

The Python helpers inside `pdf_parser.py` are cleanly separable. A per-symbol count of occurrences inside versus outside lines 979–1433 shows that only `PdfDocument` and `DoclingPdfParser` are facade-only. Everything else (`_load_error`, `_to_annotations`, `segmented_page_from_decoder`, …) is shared with `PageParseResult` / `DoclingThreadedPdfParser`.

**Precondition (T-port).** Port the 36 test files to the threaded parser, starting with `tests/pdf_builder.py::parse_page` (16 users) and the groundtruth writer in `test_regression_parse.py`. `test_threaded_results_match_sequential` (in `test_regression_threaded_parse.py`) loses its purpose and is deleted. Tests specific to the facade's own lifecycle are deleted with it: `test_load_lazy_or_eager`, `test_list_loaded_keys_lifecycle`, `test_unload_individual_pages`, `test_lazy_vs_eager_pages_identical`, `test_get_page_individually`, `test_serialize_and_reload`. Port the benchmark scripts too, or drop their single-threaded docling-parse arm. The published numbers are produced by `run_scaling.exe` and by the Docling-settings replay, which already uses the threaded parser.

### 4.2 Random-access decoder cache (B4)

Callers outside `document.h`:
```
decode_document           -> src/parse/parser.h (plib::parser)
get_page_decoder          -> src/parse/parser.h, app/pybind_parse.cpp (legacy binding)
has_page_decoder          -> src/parse/parser.h
unload_page / unload_pages -> src/pybind/docling_parser.h
get_meta_xml / get_table_of_contents -> docling_parser.h + legacy binding (threaded get_annotations already returns meta_xml + toc)
decode_page (cached)      -> docling_parser.h, app/{render,analyse,run_scaling}.cpp, tests/cpp/{test_memory_on_lines,test_structure_concurrency}.cpp
get_thread_safe_page_buffer -> no callers (dead now)
```
The threaded parser and renderer call `make_thread_safe_page_decoder()` directly, and the editor has its own `decode_page`, so neither uses the cache. The `do_thread_safe=false` branch is reached only from `tests/cpp/*` (3 files), `tests/test_unit_damaged_pages.py:215` (parametrized) and `run_performance_benchmarking.py:623`. Removal follows B3, D1 and porting those three C++ probes. `get_thread_safe_page_buffer` has no callers and can go now (it is included in the "~150 lines").

### 4.3 Pydantic path, raw decoder bindings, materialization tiers (B6, B7, B13)

These match §9, with the additions from finding 2. Docling uses `ContentConfig`/`ContentLevel`, `PageParseResult.get_page()` (→ `SegmentedPdfPage`), `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`, `get_image(scale, cropbox)` and **`_require_page_decoder().get_page_shapes()`**. 19 test files and 4 scripts import `docling_core`, as do `tests/groundtruth_io.py`/`rendering_regression.py` (`load_segmented_page`). The regression comparator (`verify_SegmentedPdfPage`) and the groundtruth JSON both use the `SegmentedPdfPage` schema. Dropping docling-core therefore requires (a) a pydantic-free reader for the existing JSON, or a regenerated dataset in the new `page.fbs`/`PageData` shape, and (b) a decision recorded in §12.

### 4.4 Other §9 items (B8–B12, B14, B15)

These are as the plan describes, with these dependants:
- `has_tasks`/`get_task`: Docling `unload()`, `run_performance_benchmarking_with_docling_settings.py`, `tests/test_unit_threaded_cancellation.py`, `tests/test_regression_threaded_parse.py`.
- `release_native_memory_every_n_pages`: Docling (CLI option), `native_memory.h` (included by `docling_parser.h` and `docling_threaded_base.h`).
- Deprecated config fields: Docling (`enforce_same_font`), `app/{parse,run_scaling}.cpp`, the bindings, `visualize.py`, two benchmarks.
- `populate_json_objects` / `to_json`: set only by `app/parse.cpp:198` and `app/render.cpp:517` (`--populate-json`) and consumed at `page.h:889–898`. They are debug-only today, and their removal depends on D1.
- `pybind11_json.h`: removed with pybind11 (U4).

### 4.5 Static page count (B9)

`pdf_parser.get_number_of_pages[_from_bytesio]` (via `pdflib::pdf_editor_tools::get_number_of_pages`, `src/edit/editor.h:19–90`) is used only by `tests/test_unit_page_count.py` (209 lines). Docling does not use it. It is a §9 retained capability. Before deleting the `pdf_parser` class (B2), move it to a module-level function (or to the planned library-level `page_count(Source)`).

### 4.6 Test files that depend on `DoclingPdfParser` (for the T-port)

`tests/outline_fixtures.py, pdf_builder.py, test_regression_cell_contraction.py, test_regression_locale_safety.py (14 refs), test_regression_parse.py (25), test_regression_structure_classmap.py, test_regression_threaded_parse.py, test_unit_{acroform_widgets, actual_text, cjk_fonts, clipped_cell_text, cmap_encoding, control_char_word_space, damaged_pages, font_name_resolution, gid_glyph_names, load_failure, load_failure_reason, nul_mapping, overprinted_text, page_count, page_geometry_boxes, patterns, pdf_editor_safety, rotated_cell_contraction, rtl_logical_order, signed_form_json, standard_font_widths, structure_classmap, structure_tree, symbol_font_private_use, tounicode_fallback, unicode_paths, vertical_writing, word_gap_spaced_runs, zero_width_glyphs}.py`

---

## 5. KEEP (checked, with evidence)

- **Editor stack** (`src/edit/**`, `src/pybind/docling_editor.h`, `edit_bindings.h`, `pdf_reader.h`, `pdf_writer.h`, `docling_parse/{pdf_editor,pdf_reader,pdf_writer,_pdf_*}.py`). The editor's native calls (`_native.*`, about 75 distinct symbols) touch no legacy parser class, which confirms §9's claim.
- **Threaded orchestration** (`docling_threaded_{base,parser,renderer,results}.h`) stays until Phase 2/4 reshapes it.
- **Render debug exporters** `_export_render_instructions_json` / `_export_bitmap_artifacts`. The render regression depends on them (`tests/rendering_regression.py`; `RENDER_GROUNDTRUTH_INSTRUCTIONS_DIR`, `..._BITMAPS_DIR`) and so do 7 unit tests. This is consistent with §9's "internal debug tooling".
- **Fetched libraries.** Each is in use: qpdf v12, Blend2D (patched fork), FreeType (10 files), lcms2, openjpeg (`jpx_utils.h`), libjpeg (6 files), pdfium-jbig2 (vendored, `src/third_party`, 7 users), utf8cpp (`cells.h`, `string.h`), loguru (15), nlohmann json (50, needed by editor specs D-N5), cxxopts (apps only).
- **Benchmarks and regression tooling.** `scripts/benchmarking/*` is the Phase 0 baseline (the docling-settings replay and the `run_scaling.exe` native numbers). Also kept: `scripts/check_no_blend2d_assertions.py` (used by `wheels.yml`), `scripts/tools/update_performance_docs.py` (used by `checks.yml`), `scripts/tools/update_regression_dataset.py`, `scripts/check_rendering_regression.py` and `scripts/inspect_rendering.py`. The last three are unreferenced but recent manual developer tools that work on the threaded and render paths.
- **Python dependencies.** `pywin32` is used by `_pdf_output.py`. The dev and perf groups are all imported somewhere (tqdm, tabulate, pypdf, pypdfium2, matplotlib, pdfplumber, pdfminer, pymupdf, rtree, huggingface-hub).
- **C++ tests.** `tests/cpp/*.cpp` and `run_memory_on_lines.py` (the memory probe is a Phase 0 input).

---

## 6. DECIDE: questions for the user

- **D1. CLI apps.** §9 says `app/*.cpp` are "independent and not part of this project". Should we (a) delete `parse.exe`, `render.exe`, `analyse.exe`, `parse_fonts.exe` together with `plib::parser` (428 lines) and `bitmap_exporter.h` (203 lines), keeping only `run_scaling.exe` as the native benchmark driver? Or (b) keep all of them as C++ SDK examples, rewritten on the new API in Phase 5? Either way, the `parse` static library must stop being built from `app/parse.cpp`, and `local_build.py` should stop building every executable through `--target=install` during wheel builds (it also passes `-DCMAKE_BUILD_TYPE` twice).
- **D2. When the facade goes.** Docling no longer uses `DoclingPdfParser`/`PdfDocument`, so do we remove it in a dedicated step right after Step 0 (port the tests to threaded, then delete B1–B3, B5), or keep it until Phase 6 as the plan says? The recommendation is the early removal: it shrinks the surface that Phases 1–4 must keep behaving identically.
- **D3. `.plans/`.** Should `.plans/completed/` (16 files, history; cited by a `checks.yml` comment and `tests/test_regression_threaded_render.py`) move to `docs/plans/archive/` or be deleted? `.plans/planned/` (a 2026-10-25 PR-triage snapshot and a cancellation note superseded by #406/#474) looks stale and removable.
- **D4. System dependencies.** Do we keep `USE_SYSTEM_DEPS`? The RHEL build is disabled. Blend2D under system deps is not the patched fork the renderer groundtruth assumes. `src/parse/qpdf/qpdf_compat.h` exists only for qpdf 10. If the answer is no, delete the system-deps branches in `cmake/extlib_*.cmake`, `qpdf_compat.h` and `.github/scripts/build_rhel.sh`.
- **D5. `scripts/export_dclx.py`.** It is a DocLang export demo that depends on docling-core and has no references. Delete it now, or move it to Docling or docling-core?
- **D6. `visualize.py` and the README.** Should `visualize.py` be ported to the threaded parser (it ships in the wheel), or deleted along with `docs/visualisations/` (2.7 MB, produced by it and shown in `README.md:15–60`)? The README also documents `parse.exe` and `DoclingPdfParser`, and will be rewritten for docling-pdf in any case.
- **D7. Quality-benchmark images.** Should the 146 MB of PNGs in `docs/quality_benchmarks/rendering-examples` stay in git, or move to the HF dataset or an artifact store? All 145 are referenced.
- **D8. Python 3.10.** `pyproject.toml` classifiers and the `checks.yml`/`wheels.yml` matrices include 3.10, while §10 targets 3.11+. Drop 3.10 now?
- **D9. Pillow.** Should Pillow stay a hard runtime dependency? It is currently used by `PageParseResult.get_image` and by editor image I/O. U2 (no copies) suggests returning `Image`/`EncodedImage` buffers and making PIL optional.
- **D10. Rename and CI.** After the rename (U5), which of the upstream release and governance workflows (`cd.yml`, `release.yml`, `release.sh`, `mergify.yml`, `dco-advisor.yml`, the `docling-project/docling-parse` repo guards in `ci.yml`) does docling-pdf keep?

---

## 7. Cross-check against the plan

**What §9 keeps but U3 suggests should go:**
- The non-threaded facade is scheduled for Phase 6, but has no external consumer today (D2).
- §9 removes `has_tasks`/`get_task`, `_threaded_*` split and `release_native_memory…` only "after Docling migrates". That is correct, but the specific Docling call sites (finding 2) belong in the Phase 4 migration checklist.
- §9 exempts the apps ("independent") without saying whether they stay in the repo (D1). `plib::parser` is an old JSON facade in core.

**What the plan forgot:**
1. C18 is stale (finding 1).
2. Docling's raw-decoder use (`get_page_shapes` → thin-shape boxes) has no successor in the "Retained capabilities" table.
3. The parser-groundtruth writer, textline exports and annotations/TOC groundtruth run on the facade, and the dataset format is `SegmentedPdfPage` JSON (finding 3, §4.3).
4. The `parse` library is built from `app/parse.cpp` (with `main`), and `cxxopts` is included from the core header (finding 5).
5. `plib::parser` / `src/parse/parser.h` (finding 6).
6. Dead C++ (A1–A3, `get_thread_safe_page_buffer`) and dead CMake/CI (A5, A7, A8).
7. Duplicate binary assets in `docs/` (A9, A10) and orphan publications (A11).
8. Stale `tests/tools` references (A12) and the `MANIFEST.in` sdist hazard (A13).
9. `fontTools` is imported by 3 unit tests (`test_unit_{builtin_encoding,cid_to_gid_map,glyph_proportions}.py`) but declared in no dependency group. It arrives transitively, through matplotlib in the `perf` group. Declare it in `dev`.
10. Python 3.10 is still in the matrices (D8).
11. `visualize.py` ships inside the wheel (B5/D6).

---

## 8. Not checked

- Nothing was built or tested, so "tests stay green" for REMOVE-NOW is inferred from the include and call graphs, not observed.
- Removing A4 (cxxopts) needs the four apps to include `<cxxopts.hpp>` themselves, after `nlohmann/json.hpp` per the PR #248 note.
- Older Docling releases (before 2026-09-16) that pin `docling-parse<8` do use `PdfDocument`. They are unaffected only because docling-pdf ships under a new name. If a `docling-parse` 8.x compatibility shim were ever published, this changes.
- Git history size (423 MiB pack) does not shrink from any deletion here.
