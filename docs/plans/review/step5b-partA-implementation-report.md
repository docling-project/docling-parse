# Step 5b Part A: implementation report

Part A (L176) covers the former 5b.3, 5b.4 and 5b.5. The work was done on
`main` with no push. Python runs used
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, with the in-tree
binaries at ebca1ab. The tests still read the local
`.references/docling-pdf-dataset/` (L175).

**Verdict:** partly done. The former 5b.3 and 5b.4 are complete. Of the
former 5b.5, the analysis and quality scripts, `inspect_rendering.py` and the
small log-level and page-count uses are ported. Two scripts are not ported
yet: `run_performance_benchmarking_with_docling_settings.py` (the replay)
and `run_performance_benchmarking.py`, with their G8 test and the
historical marking. §9 lists them.

## 1. Commits

The range is `3119292..HEAD`: four commits, each passing its tests and the
pre-commit hook.

| Commit | Prefix | Content |
|---|---|---|
| 502973d | `test(5b.3)` | Render helpers on the native API; render tests, G3 and G5 ported |
| d2e5246 | `test(5b.4)` | G1 and G2 deleted (L164); G6 ported; G7 marked legacy |
| 32b45ea | `feat(5b.5)` | Analysis, quality, `inspect_rendering` and small uses ported |
| (this) | `docs(5b)` | This report, plus the analysis help texts |

## 2. Files per group

### Former 5b.3 (502973d)

**Helpers.**
- `tests/pdf_builder.py`: new `RenderedPage` and `render_results()`.
  `render_page()` is rebuilt on them. A page is rendered eagerly, and later
  renders keep the same options.
- `tests/rendering_regression.py`:
  - `render_export(page)` turns the private L158 export
    (`_native._page_render_export`) into the legacy shapes.
  - `page_bitmap_artifacts` and `normalized_render_instructions` read that
    export; `write_renderer_groundtruth` gets the native data through them.
  - `region_image` uses the native `RenderConfig.crop`, converted from top-left
    to the bottom-left cell frame. 4c.3 proved the crop pixel-equal to the
    legacy crop on the corpus.

**G3 render tests.**
- `test_regression_threaded_render.py`:
  - the render-mode reference test runs the native comparator on a renderable
    request (H3);
  - the groundtruth render test uses a native per-document run;
  - the matplotlib subpixel and inline-mask tests read `page.shapes()` and the
    visible images. A probe showed 12/12 subpixel shapes and the same separator
    masks.
- `test_regression_pypdfium_render.py`: native run per document.
- `test_regression_embedded_fonts.py`: render, export and cache tests.
- Colour and image tests: `test_unit_colorspace`, `shading`, `transparency`
  and `soft_masks`.
- Text tests: `builtin_encoding`, `font_fallback`, `image_decode`,
  `runlength_images`, `type3_fonts` and `vertical_writing`.
- Workflow tests: `overprinted_text` and `unicode_paths` (both subprocess
  scripts).

**G5 export readers.** The instruction and bitmap readers in the tests above
go through `render_export`. 5b.1 proved the export byte-equal to the legacy
dumps.

### Former 5b.4 (d2e5246)

**G1, whole files deleted (L164).**
- `test_unit_threaded_cancellation.py`
- `test_unit_threaded_page_range.py`
- `test_unit_load_failure.py`
- `test_unit_worker_containment.py`
- `test_unit_render_worker_exit.py`

**G2, whole files deleted (L164).**
- `test_regression_threaded_parse.py`
- `test_regression_native_parity.py`

**G2, tests deleted from files that stay.**
- `test_regression_threaded_render.py`: 18 API tests and their helpers.
- `test_regression_parse.py`: 11 tests and the `verify_annotations_recursive`
  helper.
- `test_unit_groundtruth_page.py`: `test_writer_and_legacy_adapter_agree`
  (2 parameters).
- `test_regression_embedded_fonts.py`: the 2 attribute tests.

**Legacy scaffolding removed.**
- `groundtruth_page.record_from_legacy_page`.
- `SAMPLE_PDF` and `LARGE_SAMPLE_PDF` in `tests/constants.py`. Only the
  deleted G2 tests used them.

**G6 structure tests.**
- `test_unit_structure_classmap.py` and `test_regression_structure_classmap.py`
  read the L159 structure-tree JSON through new helpers in `pdf_builder.py`:
  `structure_tree`, `structure_elements` and `structure_bbox`.
- `test_unit_structure_tree.py`: three tests ported. Three tests stay on the
  legacy path (A-D1, §4).
- Marked content is read from the native char cells: those with `mcid >= 0`,
  or with an artifact type (`marked_content()`). A probe found this equal to
  legacy `get_marked_content()` on every structure fixture.

**G6 form tests (L165).**
- `test_unit_signed_form_json.py`, the signature field: widgets plus the
  editor's `get_fields()`.
- The same file's concurrency test now calls `document_info()` from two
  threads during a native run. It checks the number of structure-tree
  elements, a check the legacy test did not have.
- `test_unit_acroform_widgets.py`, the non-UTF-8 name: widgets plus
  `get_fields()`.
- `test_unit_pdf_editor.py`, the clone test: document info, fields and
  outline.

**G6 dropped dumps (L160, L161).**
- The `isinstance(editor.annotations, dict)` line is removed from
  `test_unit_pdf_editor.py`. The property itself is left for Part B.

**G7.** `test_unit_pdf_editor_safety.py::test_editor_construction_and_import_preserve_parser_logging`
stays on the legacy path (A-D2, §4).

### Former 5b.5 (32b45ea)

- `scripts/benchmarking/run_performance_analysis.py` (L163 b):
  - Timings come from `Page.timings()` through a small local `Timings` class.
  - The static key list is a script copy of `pdf_timings::get_static_keys`,
    marked `shortcut:`, because the native API does not expose it.
  - A materialize switch now means "compute" (`keep_*` / `create_*`).
  - The render replay always keeps shapes and bitmaps, because the native
    renderable request needs them.
  - A load or page-range error gives empty rows, as before.
  - Sample check (5 pages, `--top` and `--nth --render`): the same CSV header
    and the same timing keys. Two keys differ on single pages, legacy non-zero
    and native zero, which is timer resolution.
- `scripts/benchmarking/run_quality_benchmarking.py` (L163 c):
  - Decoding and rendering use the native `Parser`, `RenderConfig` and
    `Page.render`.
  - Text is the joined char cells.
  - The page count uses `dp.page_count`.
  - On samples, the output equals the legacy path: text on 8 pages and pixels
    on 4 pages, rendered with `render_shadings` both on and off.
- `scripts/inspect_rendering.py`: native eager render plus the L158 export. The
  output PNG is byte-equal to the legacy output on a sample.
- Small uses:
  - `run_editing_benchmark.py` and `run_text_extraction_quality.py` call
    `dp.set_log_level(dp.LogLevel.fatal)`.
  - `refresh_performance_benchmarks.sh` gets the page count from
    `dp.page_count`, and `dp.Error` gives -1.
  - `refresh_performance_benchmarks.sh` and `_performance_runtime.py` check
    for the extension with `find_spec("docling_pdf._native")`.

## 3. Before/after counts per batch

`before.log` is the run of the untouched tree at 3119292. The comparison is
per file, by outcome, with `/tmp/step5bA/scripts/cmp.py`.

| Batch | Files | Before | After | Change explained |
|---|---|---|---|---|
| 1 (5b.3) | 49 (ported files plus users of `pdf_builder` and `rendering_regression`) | 1640 passed, 1 skipped, 2 failed | 1640 passed, 1 skipped, 2 failed | No file changed. Both failures are pre-existing (§7). |
| 2 (5b.4) | 18 | 383 passed, 5 skipped | 307 passed | See the breakdown below. |
| 3 (5b.5) | 5 G8 files | 188 passed, 2 failed | 188 passed, 2 failed | Unchanged. The same 2 pre-existing failures. |

Batch 2 breakdown: 81 tests were deleted, and every one is an approved G1 or
G2 deletion.

| File | Before | After | Reason |
|---|---|---|---|
| G1 files | 29 passed, 1 skipped | gone | G1 deleted |
| `test_regression_threaded_parse.py` | 15 passed | gone | G2 deleted |
| `test_regression_native_parity.py` | 3 skipped | gone | G2 deleted |
| `test_regression_threaded_render.py` | 22 | 4 | 18 G2 tests deleted |
| `test_regression_parse.py` | 19 passed, 1 skipped | 9 passed | 11 G2 tests deleted |
| `test_unit_groundtruth_page.py` | 88 | 86 | 1 G2 test with 2 parameters deleted |
| `test_regression_embedded_fonts.py` | 10 | 8 | 2 G2 attribute tests deleted |

The other 6 files have the same counts as before, and their tests now run on
the native values.

## 4. Differences (for the user, all at once)

| ID | File / test | Expected (legacy) | Actual (native) | Options |
|---|---|---|---|---|
| A-D1 | `tests/test_unit_structure_tree.py`: `test_structure_tree_is_read_with_attributes_and_kids`, `test_names_in_pdfdoc_encoding_are_transcoded`, `test_pdf2_structure_resolves_roles_with_their_namespaces` | The pydantic helpers resolve roles: `heading.resolved_type(role_map) == "/H1"`, `resolved_type == "/P"`, and `resolve_role` with the `role_map_ns` tuples. | The L159 JSON has the raw `type` and the `role_map` / `role_map_ns` lists, but no resolver. | (a) Accept native: assert the raw types and the map entries, and drop the resolution assertions. (b) Keep as an API gap: a role resolver over the JSON. |
| A-D2 | `tests/test_unit_pdf_editor_safety.py::test_editor_construction_and_import_preserve_parser_logging` | After the editor, a legacy file load still logs `by reading into memory` (`document.h:261`). | `Source.from_file` reads the file into a buffer, so the native load logs `start processing buffer of size N by qpdf ...` (`document.h:300`) and `#-pages: 3` instead. | (a) Accept native: assert the native info line with `dp.set_log_level(info)`, then editor fatal, then a native load. (b) Keep as an API gap. |
| A-D3 | `scripts/benchmarking/run_performance_analysis.py --nth`, the Count and Std Dev columns (a script, not a test) | Legacy `Timings.raw_data` has one value per occurrence, so a key timed several times shows its count and spread. | `Page.timings()` sums the repeats into one value per key: Count is 1 and Std Dev is 0. The sums and the key set are the same. | (a) Accept native: per-key sums only. (b) API gap: per-occurrence timings in the timing table. |

Until the user decides, A-D1 and A-D2 stay on the legacy path, each with a
`# legacy path (Part A) ... difference A-Dn` comment. Because of A-D1,
`legacy_parse_results` and `parse_annotations` stay in `pdf_builder.py`.

Mappings, not differences (same data, a different source):
- `region_image` uses the native crop (proven equal in 4c.3).
- Marked-content tags come from the char cells (probe equal).
- The signed-form concurrency test adds a structure-tree count check.
- The clone test reads info, fields and outline (L165).
- The writer round-trip coverage of `test_writer_and_legacy_adapter_agree` goes
  with the approved G2 deletion.
- The analysis render replay keeps shapes and bitmaps (sample timing keys
  equal).

## 5. Deletion proposals outside the approved scope (L168)

These helpers were already unused before Part A, so I did not delete them.
Each would go only with the user's approval.
- `tests/pdf_builder.py::exponential_function`: no caller anywhere. It is a
  dead PDF-function builder.
- `tests/rendering_regression.py::row_ink_profile` and `column_ink_profile`:
  no caller anywhere. They are dead image-measurement helpers.

## 6. Commands and final results

Commands used:
- Per batch: `pytest -rA -p no:cacheprovider -n 4|6 <files>` with
  `DOCLING_PDF_RESOURCES` set, compared with
  `python3 /tmp/step5bA/scripts/cmp.py before.log <after.log> <filelist>`.
- Hooks: `UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files`.

Final run: one run of every touched test file, plus the users of `pdf_builder`,
`rendering_regression` and `groundtruth_page`, plus the G8 files.
The run covered 96 files with `-n 6`, at 32b45ea plus the help-text change:
**2332 passed, 2 skipped, 2 failed**, in 9 min 21 s.
- The 2 failures are the pre-existing launcher cache tests (§7).
- One skip is in `test_unit_font_fallback.py:117`: it needs an Arabic fallback
  fixture. It also skipped before Part A.
- The other skip is in `test_unit_shared_resource_images.py:74`: it reads
  `/proc`, which this Mac does not have.

Pre-commit on the final tree: all hooks pass. That covers ruff, ruff-format,
mypy and the repository hooks.

## 7. Candidate backlog items (L42)

- **Pre-existing (environment):**
  `tests/test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`,
  parameters `[compatible-…]` and `[after-sync-…]`. Both fail with
  "Incompatible CMake cache: PYTHON_EXECUTABLE", before and after Part A.
- **Pre-existing:** `exponential_function`, `row_ink_profile` and
  `column_ink_profile` are unused (§5).
- **Introduced, fixed:** after the port, the analysis script's materialize help
  texts still said "into SegmentedPdfPage". They are updated in the report
  commit.

## 8. Notes for Part B

- `.github/workflows/checks.yml:166` runs the deleted
  `test_regression_threaded_parse.py`.
- Other places refer to deleted files or `_export_*`:
  - `tests/README.md` (about lines 134–348);
  - `docs/api/spec.md:1050`;
  - `scripts/benchmarking/README.md:448`, which describes the materialize
    switches.
- Legacy imports that remain:
  - `tests/test_regression_locale_safety.py:597` imports
    `docling_pdf.pdf_parser`;
  - `tests/test_unit_pdf_editor.py::test_load_errors_are_the_parser_s_classes`
    uses `pdf_parser`;
  - the heavy-module check in `test_unit_pdf_editor.py:2621` lists
    `docling_pdf.pdf_parser`.
- `tests/test_regression_native_export_equality.py` goes with the pybind11
  module.
- The `PdfEditor.annotations` property is deleted in Part B (L160).
- `legacy_parse_results` and `parse_annotations` in `pdf_builder.py` go once
  A-D1 is decided. A-D1 (a) leaves them unused; A-D1 (b) needs the resolver
  first.
- `tests/outline_fixtures.py:9` and `tests/groundtruth_io.py:20` mention
  `DoclingThreadedPdfParser` and docling-core in docstrings only.

## 9. Remaining list (for the next agent)

1. **Port `run_performance_benchmarking_with_docling_settings.py`** (the
   replay, L163 a). It needs:
   - the native `Parser`, without docling-core page building;
   - its `ThreadedDoclingParsePageBackend` and the pypdfium backend, which
     build docling-core `SegmentedPdfPage` objects;
   - a statement in the script header and output that the replay runs with the
     engine default memory release interval (B57). The current header says
     "every 128 pages".
2. **Port its G8 test:**
   `tests/test_unit_performance_report.py::test_replay_config_suppression_preserves_parser_initialization`.
   It execs `print_settings` with a fake `DoclingThreadedPdfParser`.
3. **Mark the published replay numbers as historical.** They include
   docling-core page building. They are in `docs/performance_benchmarks.md`,
   `docs/performance_benchmarks/python-binding-gate.md` and the
   `bo767`/`bo20` `index.md` pages. Check what
   `tests/test_unit_performance_docs.py` and `run_performance_report.py`
   generate or check first.
4. **Port `run_performance_benchmarking.py`.** It has legacy uses in three
   places:
   - the page count (`page_counts`, about line 163);
   - the config tables (`_decode_config`, `_content_config`, `config_tables`,
     `_stage_timings`, lines 459–594). Native has no `DecodeConfig` fields such
     as `do_sanitization` or `horizontal_cell_tolerance`, and
     `make_page_decoder_s` has no native timing. Record any loss as a
     difference.
   - the threaded run (`run_docling_threaded`, lines 1024–1090). Materialize
     there built docling-core pages, so the measured work changes; record
     that.

   Callers that pass its switches: `refresh_performance_benchmarks.sh:518`
   and `run_performance_report.py:1309`. Its G8 users are in
   `tests/test_unit_performance_memory.py` and `test_unit_performance_report.py`.
5. Before/after run of the G8 files for the work above, then a `feat(5b.5)`
   commit. After that, add a short addendum to this report, or write a new one.

Scratch files are under `/tmp/step5bA/`: logs, file lists, `cmp.py` and the
sample CSV `ana/pages.csv`.
