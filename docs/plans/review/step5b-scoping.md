# Step 5b scoping: remove the old Python path (plan §12.3 "5b", §12.4, §14 "5b", O10; L60, L62 (g), (3), L63 (2), L139, L141)

Read-only investigation at `e028815` (branch `main`, tree clean). Inputs: `LEDGER.md` (L1–L157, backlog B1–B55, open
questions Q15, Q16, Q18, Q44, Q45, step log), plan rev 3 §9.3 (`:274`), §12.3 (`:345-360`), §12.4, §14 migration rule
(`:435`) and "5b" exit (`:471`), O10 (`:503`), T15/T20 (`:534`, `:539`), `review/step5a-scoping.md` and
`review/step4f-scoping.md` (shape), `review/step5a3-implementation-report.md`, and the code: `app/pybind_parse.cpp`,
`src/pybind/{edit_bindings.h,pdf_reader.h,pdf_writer.h,utils/pybind11_json.h}`, `src/parse/config.h`,
`src/engine/docling_editor.h`, `docling_pdf/{pdf_parser,pdf_editor,pdf_errors,_pdf_document,_pdf_images}.py`,
`docling_pdf/_native.pyi`, `tests/{pdf_builder,rendering_regression,groundtruth_page,outline_fixtures}.py`, all 117
`tests/test_*.py` files (AST scan of imports and attribute uses), `tests/conformance/*.tsv`, `scripts/`,
`pyproject.toml`, `uv.lock`, `CMakeLists.txt`, `local_build.py`, `.github/workflows/*.yml`, `MANIFEST.in`, `README.md`,
`docs/`. Line numbers are at `e028815`.

No build and no test ran. The only scratch file is `/tmp/step5b-scoping/inventory.tsv` (the per-file import scan).

**What the ledger already settles (not re-asked).** L63 (2): each legacy Python test is ported or deleted, never both
kept. L62 (g): the deprecated contraction fields go together with their `run_scaling` flags and pybind11 setters;
`test_unit_render_worker_exit.py` goes with `DoclingThreadedPdfParser`; every script importing the legacy parser is
checked, first `scripts/inspect_rendering.py`. L62 (3): no Windows VM from 4b to 5b; one VM session at 5c. L46: the
throughput investigation runs at 5c. L139: references only change shape, nothing is skipped or adjusted. L141: pydantic
`AnyUrl` stays a test-only dependency. L88: the raw `/AcroForm` dump stays in legacy `get_annotations` *until 5b*. L70:
`do_thread_safe` and `release_native_memory_every_n_pages` are not exposed in the new API. L7: `_native` binds the SDK
only. Q18 (structure tree shape) is open and was deferred by the user to "when it is needed"; 5b is when it is needed.

Terms: **legacy path** = the pybind11 module `docling_pdf.pdf_parsers` plus `docling_pdf/pdf_parser.py`; **native
path** = `docling_pdf._native` (nanobind over the C++ SDK and the C ABI); **reference** = stored groundtruth under
`.references/docling-pdf-dataset/`.

## 1. Inventory and gap table

### 1.1 The §12.3 "5b" items

| Item | Where | Callers today | Replaced by the new API? |
|---|---|---|---|
| pybind11 module `pdf_parsers` | `app/pybind_parse.cpp` (1426 lines, `PYBIND11_MODULE` `:476`) | `pdf_parser.py:48-94`, `pdf_editor.py:25-28` (`_legacy`), ~90 test files, 9 scripts | Yes for parsing, render, crop, images, `DocumentInfo` (corpus parity 4b.3, 4c.3, 4d.3). **No** for the three items marked below |
| `DecodePageConfig` binding incl. deprecated setters | `pybind_parse.cpp:480-529`, setters `:513-517` | `pdf_parser.py:430-470` | Yes (`_native.DecodeConfig`), deprecated fields have no successor by design |
| Page-object classes `PdfCell`, `PdfShape`, `PdfImage`, ... | `pybind_parse.cpp:534-745` | `_to_*_from_decoder` | Yes (`CellTable`, `ShapeTable`, `BitmapTable`) |
| `page_storage` bindings | `pybind_parse.cpp:747-853` | `PageParseResult` | Yes, except: |
| ↳ `export_render_instructions_json` | `:816`, visitor `:68` | `rendering_regression.py:143`, `scripts/inspect_rendering.py`, 10 test files | **No** (no public or private native route) |
| ↳ `export_bitmap_artifacts` | `:823`, visitor `~:228-345` (raw bytes; PNG re-encode via `ccitt::encode_debug_png`, JPEG via `jpeg::write_jpeg_from_raw_pixels_to_memory`) | `rendering_regression.py:74`, bitmap tests | **No** |
| ↳ `render_image` | `:830` | `PageParseResult.get_image` | Yes (eager render / `Page.render`, proven equal 4c.3) |
| Timing keys, `get_number_of_pages`, `set_loglevel` | `:855-910` | `pdf_parser.py`, scripts (`set_loglevel`, page count) | Yes (`_native.set_log_level`, `document_info().page_count` / `PdfEditor`) |
| `_threaded_pdf_parser` | `:981-1175`; `get_structure` `:1105`, `get_annotations` `:1110` | `DoclingThreadedPdfParser` | Yes, **except the document dump** (form, structure tree, normalised `meta_xml`) |
| `_threaded_pdf_renderer` | `:1285-1414` | `DoclingThreadedPdfParser` render | Yes. The C++ renderer engine stays (`app/run_scaling.cpp:8,1173`) |
| `register_edit_bindings` (`pdf_reader`, `pdf_writer`, `pdf_editor`) | `src/pybind/edit_bindings.h:1014-1030` | `pdf_editor.py:267-284` (`PdfEditor.annotations`), 2 string checks in tests | **No** for `annotations` (`edit_bindings.h:965` → `docling_editor::annotations()`, `docling_editor.h:1231`); the rest yes (4f) |
| `pdf_reader.h`, `pdf_writer.h`, `utils/pybind11_json.h` | `src/pybind/` | only the module | n/a (deleted with it) |
| `_to_*_from_decoder`, `segmented_page_from_decoder` | `pdf_parser.py:526-831`, `:831` | `PageParseResult.get_page` `:1070` | Yes (native tables; L139 references via 5a's writer) |
| `ContentLevel`, `ContentConfig`, `DecodeConfig` | `pdf_parser.py:378`, `:386`, `:417` | tests, 2 benchmark scripts | Yes (`_native` configs) |
| pydantic models `PdfAnnotations`, `PdfStructure*`, `PdfMarkedContentTag`, `Timings` | `pdf_parser.py:107-288` | `get_annotations`, `get_structure`, `get_marked_content`, tests | Marked content yes (`CellTable.mcid`, `artifact_type`, `artifact_subtype`); **structure no** (Q18); timings yes |
| Deprecated `decode_config` fields | `src/parse/config.h:40-47`, JSON `:136-143`, `:180-183` | `run_scaling.cpp:295-299`, flags `:1059-1063`, `pdf_parser.py:430-434`, `scripts/benchmarking/run_performance_benchmarking.py:521-525` | Dead: no engine code reads them (grep of `src/`, `include/`). Deleting is behaviour-neutral; `from_json` ignores unknown keys, so an old JSON with them still loads |

`docling_pdf/__init__.py` re-exports nothing from `pdf_parser`. `pdf_errors.py` (`PdfLoadError`, `PdfLoadErrorCategory`,
`PdfPasswordError`) is used by `_pdf_document.py:31-33,147-167` and `pdf_editor.py:48-49` and **stays** (see §7, L65).

### 1.2 Runtime and build dependencies on docling-core, pydantic, pybind11, Pillow

| Dependency | Where | After 5b |
|---|---|---|
| docling-core | `pyproject.toml` runtime `docling-core>=2.99.0,<3.0.0`; `pdf_parser.py:21-39`; 15 test files (5a.3 report §3.1), lazy in `pdf_builder.py:186`, `rendering_regression.py:1051`; `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py` (builds docling-core pages); `_performance_runtime.py` PACKAGES list; `uv.lock` (2.103.1, pulls pillow, pydantic, pydantic-settings) | Gone from runtime, tests and scripts (exit gate), except as decided for the benchmark replay (U6) |
| pydantic | `pyproject.toml` runtime `pydantic>=2.0.0`; `pdf_parser.py:41`; `tests/groundtruth_page.py:43` (`AnyUrl`, L141), `:332` (`record_from_legacy_page`, pydantic dump); ruff `classmethod-decorators = ["pydantic.validator"]` (`pyproject.toml:152`) | Dev group only, for `groundtruth_page.py:43` (L141). `:332` goes with the legacy adapter. The ruff setting can go |
| pybind11 | build-system requires (`pyproject.toml:43`), `build` group (`:56`), `CMakeLists.txt:419-437` (`find_package(pybind11 CONFIG REQUIRED)`, `pybind11_add_module(pdf_parsers ...)`), `local_build.py:10` (`import pybind11`), `:15-25` (`get_pybind11_cmake_args`, called `:131`), `:61` (`-DPYBIND11_FINDPYTHON=ON`, Windows cross-compile only); `checks.yml:71,99,137,148-156`; `regression.yml:63`; comments `cmake/extlib_blend2d.cmake:88`, `src/resources.h:57`, `src/parse/pdf_decoders/page.h:41`; README badge `:6` | Gone. `DOCLING_PDF_BUILD_PYTHON` (`CMakeLists.txt:310`) stays: it gates nanobind too and the C ABI install rules read it (`:339`); only its description changes |
| Pillow | runtime `pillow>=10.0.0,<14.0.0`; `pdf_parser.py:40` (eager); after 5b only lazy: `pdf_editor.py:241`, `_pdf_document.py:327`, `_pdf_images.py:151`; tests (`rendering_regression.py` BOX resampling, image comparisons); matplotlib and pdfplumber (perf group) also need it | U5 (O10) |

## 2. The legacy tests: port or delete (L63 (2))

The AST scan finds 87 test files that import legacy APIs; three more depend on them indirectly
(`test_regression_pypdfium_cited_pages.py` imports `render_page` in a subprocess string, `test_unit_performance_report.py`
and `test_unit_text_extraction_quality.py` test scripts that use the legacy module): **about 90 files**. Helpers to
change: `tests/pdf_builder.py` (`render_page` `:123`, `parse_results` `:168`, `loaded_page_count` `:211`,
`parse_annotations` `:235`, `parse_page` `:257`, all on `DoclingThreadedPdfParser`), `tests/rendering_regression.py`
(`page_bitmap_artifacts` `:74`, `normalized_render_instructions` `:143`, `write_renderer_groundtruth` `:281`,
`region_image` `:1045`), `tests/groundtruth_page.py` (`record_from_legacy_page` `:332`), `tests/outline_fixtures.py`
(docstring). Two string checks stay as they are (`test_unit_pdf_editor.py:2604-2611`, `test_unit_pdf_compat.py:436`:
they assert the legacy names are absent).

Port size (attribute uses across files): `render_page(` 115 in 39 files, `region_image(` 80/16, `.textline_cells` 77/26,
`.word_cells` 72/16, `get_image(` 68/29, `.rect.` 56/19, `get_page()` 54/33, `parse_results(` 39/25, `parse_page(` 37/15,
`.char_cells` 35/17, `_export_` 17/10. Most ports are mechanical once `pdf_builder.py` returns native-backed pages
with the same helper names.

| Group | Files | Proposal | Reason | Covering new-API test | Flag |
|---|---|---|---|---|---|
| G1 Legacy lifecycle | `test_unit_threaded_cancellation.py` (6), `test_unit_threaded_page_range.py` (6), `test_unit_load_failure.py` (5), `test_unit_worker_containment.py` (1), `test_unit_render_worker_exit.py` (1) | **Delete** (19 tests) | They test `DoclingThreadedPdfParser`'s own queueing, ranges and failure surface | `tests/conformance/slice.tsv` rows (cancel, ranges, load errors), native parser unit tests, C++ `worker_containment` ctest; L62 (g) names the last file | U8 (L60) |
| G2 Legacy-API tests inside the regression files | `test_regression_threaded_parse.py` (14 API tests + reference test on the legacy oracle), `test_regression_threaded_render.py` (~18 API tests), `test_regression_parse.py` (bytesio, two-docs, boundary types, `get_annotations`, annotations-truth skip, 4 bitmap-materialization tests, word-cells-without-char-cells), `test_regression_native_parity.py` (3 legacy-parity tests), `test_unit_groundtruth_page.py::test_writer_and_legacy_adapter_agree` | **Delete** (~45 tests) | Legacy API or legacy-vs-native parity, which loses its subject | The native writer/comparator reference tests (5a), conformance TSVs | U8 |
| G3 Real-file behaviour in the same files | `test_regression_parse.py` TOC tests (→ `document_info().outline()`), `test_fillable_form_widget_field_identity` (→ `WidgetTable`); `test_regression_threaded_render.py::{test_matplotlib_table_repro_renders_subpixel_ruling_lines, test_inline_image_mask_renders_dotted_blue_separator, test_rendered_pages_match_groundtruth}`; the render-mode reference test as a renderable-request run of the native comparator; `test_regression_native_parity.py::test_editor_page_matches_parser_page_on_the_corpus` (native only); `test_regression_pypdfium_render.py`, `test_regression_pypdfium_cited_pages.py` | **Port** | They check document behaviour, not the legacy API | n/a (they become the cover) | H3 for the render-mode test |
| G4 Feature and decoder unit tests | ~70 files: fonts, encodings, images, clipping, shading, patterns, soft masks, transparency, text contraction, page count (nested tree, unicode path), `test_unit_resource_lookup.py` (→ `_native.__file__`), `test_unit_unicode_paths.py`, `test_unit_load_failure_reason.py` (6 tests: none has a TSV row for the "next load is not tainted" and missing-file cases), `test_unit_pdf_editor_safety.py::test_parser_opens_a_unicode_path` | **Port** via native-backed helpers | Engine behaviour that only these tests prove | n/a | none |
| G5 Need the render instructions or bitmap artifacts | `test_unit_bitmap_artifacts.py`, `test_unit_image_decode.py`, `test_unit_runlength_images.py`, `test_unit_builtin_encoding.py`, `test_unit_font_fallback.py`, `test_unit_vertical_writing.py`, `test_unit_type3_fonts.py`, `test_regression_embedded_fonts.py` (its `RenderConfig`/`DecodePageConfig` attribute tests delete with G2) | **Port if U1 = (a1) or (a2)**; otherwise rewrite on pixels where possible and delete the rest | They read `_export_render_instructions_json` / `_export_bitmap_artifacts` | none on the public API | U1 |
| G6 Need the document dump | `test_unit_structure_tree.py` (6), `test_unit_structure_classmap.py` (13), `test_regression_structure_classmap.py` (1), `test_unit_signed_form_json.py` (2), `test_unit_acroform_widgets.py::test_dictionary_keys_that_are_not_utf8_keep_the_form`, `test_unit_pdf_editor.py` (`:2310` assertion, `test_clone_keeps_document_level_content` ×3) | **Port to whatever U2/U3/U4 keep; delete what they drop** | They read `get_structure` / `get_annotations` / `PdfEditor.annotations` | none today | U2, U3, U4 |
| G7 Logging premise gone | `test_unit_pdf_editor_safety.py::test_editor_construction_and_import_preserve_parser_logging` (B55) | Port to the native log level, or delete | Its premise (the legacy module's log state) disappears | — | H4 |
| G8 Tooling tests | `test_unit_performance_*.py`, `test_unit_text_extraction_quality.py` | Follow U6 per script | They test scripts | — | U6 |

## 3. Special cases

### (a) Render references read through private exports

The full-page PNG family moves to the public render (eager or `Page.render`, proven equal on the corpus in 4c.3). Three
families have **no** public or private native route; their visitors live only in `app/pybind_parse.cpp`:

| Family (`groundtruth/render/`) | Files | Size | Writer today | Comparator |
|---|---|---|---|---|
| `pages/` (PNG) | 1021 | 526M | `result.get_image()` | pixels; moves to native render |
| `instructions/` | 1021 | 89M | `_export_render_instructions_json` | `compare_render_instructions` (`:333`) |
| `bitmaps/` | 1021 | 4.2M | `_export_bitmap_artifacts` | `compare_bitmap_artifacts` (`:686`, `BITMAP_STABLE_KEYS` `:626`, raw/encoded sha256, PIL BOX `raw_profile` for JPX) |
| `bitmap_data/` | 498 | 588M | same | exact bytes |

Options:
- (a1) A public diagnostic export in the C ABI and all four languages. Largest; freezes a debug shape into the v1 API.
- (a2) **Recommended.** A private, undocumented C entry (JSON text plus byte buffers) bound only as underscore names in
  `_native`, for tests and `scripts/inspect_rendering.py`. The two visitors are moved from pybind11 dicts to
  `nlohmann::json`; before the pybind11 module is deleted, a one-time check proves the new export byte-equal to the old
  one on the corpus. Every reference is still read and every comparator runs unchanged (L139). It bends L7 ("binds the
  SDK only") by one private entry: the user should know that.
- (a3) Move the instruction and bitmap comparisons into a C++ ctest. Keeps the API clean; the PIL BOX `raw_profile` has
  to be reimplemented in C++, which risks an "adjusted" comparison.
- (a4) Drop the three families and their comparisons. Conflicts with L139 (the user listed "bitmaps cropped or
  extracted" as a reference family); only the user can choose it.

### (b) `PdfEditor.annotations`, the parser's document dump, Q18

Deleting pybind11 removes the only route to the document dump: the AcroForm dump, the structure tree and the normalised
`meta_xml`. Both the parser's `get_annotations()`/`get_structure()` and `PdfEditor.annotations` (`pdf_editor.py:267-284`,
which re-opens the bytes in the legacy `pdf_editor` to call `docling_editor::annotations()`) lose it. The C ABI has
only a page-level `dpdf_page_view_annotations` (`include/docling_pdf.h:883`). `DocumentInfo` has language, marked,
outline and XMP, but no structure and no form, so the §12.4 line "`get_annotations` → `DocumentInfo`" is incomplete.
Unless Q18 is answered, the structure tree leaves the public API in 5b.

- Q18 (structure tree): (i) tables (the 4d.S design; a full slice), (ii) **recommended:** one JSON text in today's shape
  (small: the engine already builds it), (iii) drop.
- `PdfEditor.annotations`: (i) **recommended:** keep it through one native JSON-text read of the existing
  `docling_editor::annotations()` (no engine change), (ii) rebuild it in Python from `info()` (loses form and structure),
  (iii) drop it.
- The parser's raw form dump (L88): **recommended:** drop it (page widgets and `get_fields` cover forms); or add it as
  JSON text with (b)(i).

### (c) L141 against the plan's exit

The 5b exit (`:471`) says "no `docling_core` or `pydantic` import in the repository; `pyproject.toml` has no
`docling-core`, `pydantic` or `pybind11`". L141 keeps pydantic `AnyUrl` in `tests/groundtruth_page.py:43`. Amend the exit:
no `docling_core` import anywhere; no `pydantic` import outside `tests/groundtruth_page.py`; pydantic only in the dev
group. This follows L141, so it is a host amendment (H1), not a user question.

### (d) Pillow (O10)

All three remaining runtime uses are lazy imports in conversion helpers (§9.3 calls them Python conveniences).
Options: (i) keep Pillow a runtime dependency; (ii) **recommended:** an optional extra `docling-pdf[pil]`, with a clear
`ImportError` message at the three call sites and Pillow added to the dev group. A user who only parses text no longer
pulls Pillow; a user calling `to_pil()` must install the extra (a visible change, belongs in the migration note).

### (e) Docs

To change: `README.md` badge `:6`; "Decode and content configs" `:78-101` (describes `ContentConfig`, the legacy configs;
`do_remove_duplicate_cells` text should move to the native `DecodeConfig`); v7→v8 migration `:113-144` (presents
`DoclingThreadedPdfParser` as the way to parse: needs a v8 line "the legacy parser is gone, use `docling_pdf.Parser`");
v6→v7 `:145-170` (history; keep or shorten, host); "Parallel parsing" `:171-236` (a DTPP example; rewrite on
`Parser`); `docs/api/spec.md:181,228,762,1052,1159` (legacy comparisons, reword as history); `docs/editing.md:104`
(`annotations`, per U3); `docs/performance_benchmarks/python-binding-gate.md:13` (frozen spec, per U6);
`tests/README.md:346-348` (`_export_*`, per U1); comments `src/resources.h:57`, `src/parse/pdf_decoders/page.h:41`,
`cmake/extlib_blend2d.cmake:88`.

### (f) Dependence on the unpublished 5a dataset

5b ports the reference tests that read `.references/docling-pdf-dataset/`, which is local until publication (Q45). The
5a pin bump (after publication) touches the same files (`tests/constants.py`, the three reference-test files,
`rendering_regression.py`). The two must be serialised: either publication lands before 5b.3 starts, or 5b ports
against the local folder and the pin bump rebases on top. CI cannot run the reference tests until then; nothing in 5b
changes that. If U1 changes the writer of the instruction/bitmap families, the re-written files must be byte-equal to
the published ones (part of the (a2) check), so publication does not have to wait for 5b.

## 4. What 5b must not touch

- `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`: the C++ fields stay (used by
  `run_scaling.cpp:300,302,1067`, `docling_threaded_base.h:278,892`, `tests/cpp/probe_retained_memory.cpp:66`,
  `test_stream_state_lifetimes.cpp:132`). Only the Python and pybind11 setters go, with their files.
- The C++ renderer engine `docling_threaded_renderer` and the parser/renderer split (still used by `run_scaling`).
- The C ABI and SDK, except the additions U1/U2/U3 decide.
- `docling_editor::annotations()` (`docling_editor.h:1231`), `pdf_decoder<DOCUMENT>::get_annotations()`
  (`document.h:216`): engine code, reached by the native route if U2/U3 keep it.
- `ed.page(n)`, `pdf_errors.py`, `populate_json_objects` (used in `page.h`; not in L62 (g)'s list).
- `DOCLING_PDF_BUILD_PYTHON` as an option (description only).
- The two "legacy names absent" string checks (`test_unit_pdf_editor.py:2604-2611`, `test_unit_pdf_compat.py:436`).
- Reference data: no file under `.references/` is re-written except, under (a2), byte-equal.

## 5. Verification (L40, L62 (3))

- Each port batch: run the ported files only, before and after (the old test green on the legacy path, the ported one
  green on the native path, same assertions).
- (a2) and (b): one-time corpus check, native export byte-equal to the pybind11 export (instructions JSON, bitmap
  records, retained bytes; annotations JSON), run while the module still exists. This is the proof that lets the
  deletion go; record the counts.
- Deletion sub-step: the repository-wide gate (`grep -rn docling_core`, `pydantic` outside `groundtruth_page.py`,
  `pybind11`, `pdf_parsers`, `pdf_parser`), a clean build from scratch without pybind11 installed, the full suite once
  (38 min at 5a.3), pre-commit (mypy over `docling_pdf tests scripts`) once, and a wheel build plus a fresh-venv import
  check without docling-core, pydantic and Pillow installed.
- Windows: no VM. 5b changes no MSVC compile code; only `local_build.py` (`import pybind11`, `get_pybind11_cmake_args`,
  `-DPYBIND11_FINDPYTHON=ON` in the cibuildwheel cross-compile path) changes, and that is proven at 5c's single VM session
  (L62 (3)). RHEL: `checks.yml`'s RHEL job runs `test_regression_threaded_parse.py` and `test_regression_parse.py`; its
  file list and `ls`/link checks change with the deletion, checked by the CI run, not a local replay.

## 6. Proposed split (serial; each sub-step builds and passes; deletions last)

1. **5b.1 Native additions decided by U1–U4**: the private render-diagnostic export and the annotations/structure JSON,
   each with its one-time equivalence check against the still-present pybind11 output. Seam: nothing deleted yet.
2. **5b.2 Helpers and parse-side ports**: native-backed `pdf_builder.py` helpers with the same names, then G4 in
   batches. Seam: legacy and native helpers coexist only inside the helper file.
3. **5b.3 Render-side ports**: `region_image`, `rendering_regression.py` writers/readers on the native route, G3 render
   tests, G5. Serialised with the 5a pin bump (§3 (f)).
4. **5b.4 Legacy tests**: delete G1/G2 (per U8), port G6 per U2–U4, G7 per H4.
5. **5b.5 Scripts and tooling** per U6, one script per decision; their tests (G8).
6. **5b.6 Deletions**: `pdf_parser.py`, `app/pybind_parse.cpp`, `src/pybind/`, the deprecated `config.h` fields and
   `run_scaling` flags, the editor's `_legacy` import, CMake/`local_build.py`/CI/`pyproject.toml`/`uv.lock`/ruff
   setting, Pillow per U5; then docs and README; then the gate, the full suite and pre-commit once.

## 7. Decisions

### (a) User decisions (asked one by one, in this order)

1. **U1 (Q46) Render instructions and bitmap references.** Three reference families can only be produced and checked
   through the old module. Options: a public diagnostic export; a private test-only export; move the checks to C++; drop
   them. **Recommend the private test-only export**: every reference stays checked, the public API stays clean, at the
   cost of one hidden entry point.
2. **U2 (Q18) Structure tree.** Without a decision it disappears from the public API. Options: tables; one JSON text in
   today's shape; drop. **Recommend one JSON text** (small, the engine already builds it).
3. **U3 (Q47) `PdfEditor.annotations`.** Options: keep it through one native read of the existing editor function;
   rebuild from `info()` (loses form and structure); drop. **Recommend keep.**
4. **U4 (Q48) The parser's raw form dump (L88).** Options: drop (page widgets and `get_fields` cover forms); keep as JSON
   text. **Recommend drop.**
5. **U5 (Q49) Pillow (O10).** Options: keep it required; make it an optional extra `docling-pdf[pil]`. **Recommend the
   optional extra** (all uses are already lazy).
6. **U6 (Q50) Scripts, one by one (L60).** `scripts/inspect_rendering.py` (**port**, needs U1); `run_performance_benchmarking.py`
   (**port** to `Parser`); `run_performance_benchmarking_with_docling_settings.py` (builds docling-core pages; it is the
   "replay" in the published benchmarks and the frozen spec `python-binding-gate.md`; options: port to `Parser` and mark
   the old numbers as historical, keep it in a separate environment outside the gate, delete; **recommend port**);
   `run_performance_analysis.py`, `run_quality_benchmarking.py` (port or delete each); the small `set_loglevel` /
   page-count uses in `run_editing_benchmark.py`, `run_text_extraction_quality.py`,
   `refresh_performance_benchmarks.sh:324-362`, `_performance_runtime.py:52` (**port**).
7. **U7 (Q51) Memory release interval.** After 5b no Python caller can set `release_native_memory_every_n_pages`
   (Docling's replay used 128); L70 kept it out of the new API. Options: accept the loss; add it to the native
   `DecodeConfig`. **Recommend accept**, with a backlog entry (B57).
8. **U8 Test deletions (L60).** Approve deleting G1 (19 tests, 5 files) and G2 (~45 tests in 5 files), group by group,
   each with its covering test named in §2.

### (b) Host decisions (recommended; the user may override)

- H1: amend the 5b exit to L141 (§3 (c)) inline in the plan, with a ledger entry.
- H2: the private export (if U1) is named with a leading underscore in `_native`, absent from `_native.pyi`'s public
  section and from the spec.
- H3: the render-mode reference test becomes a renderable-request run of the native comparator.
- H4: G7 ports to the native log level (keeps the "construction does not change logging" claim).
- H5: README v6→v7 stays as history, shortened; v7→v8 gains the legacy-parser line.
- H6: order with the 5a publication per §3 (f).

## 8. Plan and ledger text that is overclaimed or stale

- L65 says `PdfLoadError`/`PdfPasswordError` go in 5b; the native document and editor raise them, so `pdf_errors.py`
  stays.
- §12.3 lists no successor for the instruction and bitmap reference families, nor for `PdfEditor.annotations`.
- §12.4 "`get_annotations` → `DocumentInfo`" is incomplete: no form, no structure.
- The 5b exit conflicts with L141 (pydantic).
- L60's "the memory fields go with the legacy `DecodeConfig` in 5b" holds for the Python and pybind11 setters only; the
  C++ fields stay.
- L46's "like-for-like drivers at 5c" assumes a legacy driver in the tree; after 5b the old side can only be docling-parse
  v7 from PyPI in its own environment.
- L88's "until 5b" leaves the form dump's fate open (U4).

## 9. Findings while scoping (L42) and risks

**Findings.**
- F1 (introduced by the plan, exit-blocking): the instruction and bitmap reference families have no writer or reader
  after 5b (U1). New backlog B56 if (a4) is chosen.
- F2 (introduced, exit-blocking for the public API): the structure tree, the form dump and `PdfEditor.annotations` have no
  route after 5b (U2–U4).
- F3 (pre-existing): the deprecated `config.h` fields are dead in the engine; deleting them changes no output.
- F4 (pre-existing, legacy): B37 (legacy crop bug), B41 (`meta_xml` normalisation), B52 (`page_annotations`
  `UnicodeDecodeError`) close with the deletion; note them as closed, not fixed. Under U3 (i), check that the native
  read of `annotations()` does not re-introduce B52's decode error (JSON text, decoded with `errors="strict"` on valid
  UTF-8 only).
- F5 (pre-existing): B55 (editor logging test times out under load) is G7's test; H4 decides it.
- F6: no Python route for the memory release interval after 5b (U7; B57 if accepted).

**Risks.**
1. Size: ~90 test files and ~650 attribute uses; the helper-first port keeps most edits mechanical, but 5b.2–5b.4 are
   the bulk of the step.
2. (a2)'s byte-equality check must run before 5b.6; once the module is gone the proof cannot be made.
3. The 5a pin bump and 5b.3 touch the same files; unserialised, one silently undoes the other.
4. CI cannot run the reference tests until the dataset is published (Q45); a broken port can pass CI.
5. Removing Pillow from the runtime set breaks `to_pil()` for users who do not install the extra.
6. The published benchmark "replay" becomes non-reproducible in the tree once docling-core is gone (U6).
