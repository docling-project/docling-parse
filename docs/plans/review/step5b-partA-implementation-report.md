# Step 5b Part A: implementation report

Part A (L176) covers the former 5b.3, 5b.4 and 5b.5. The work was done on
`main` with no push. Python runs used
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, with the in-tree
binaries at ebca1ab. The tests still read the local
`.references/docling-pdf-dataset/` (L175).

**Verdict:** done. The former 5b.3, 5b.4 and 5b.5 are complete. A second
agent finished the §9 remaining list: the replay and
`run_performance_benchmarking.py` are ported, with the replay's G8 test, and
the published replay numbers are marked historical. It found four new
differences, A-D4 to A-D7 (§4). Nothing remains (§9).

## 1. Commits

The range is `3119292..HEAD`: eight Part A commits, each passing its tests
and the pre-commit hook. The host's ledger commit 57c11d6 sits between
94f2663 and 890d23e.

| Commit | Prefix | Content |
|---|---|---|
| 502973d | `test(5b.3)` | Render helpers on the native API; render tests, G3 and G5 ported |
| d2e5246 | `test(5b.4)` | G1 and G2 deleted (L164); G6 ported; G7 marked legacy |
| 32b45ea | `feat(5b.5)` | Analysis, quality, `inspect_rendering` and small uses ported |
| 94f2663 | `docs(5b)` | This report, plus the analysis help texts |
| 890d23e | `feat(5b.5)` | The replay on the native `Parser`, without docling-core; its G8 test |
| c45d3b0 | `feat(5b.5)` | The published replay numbers marked historical |
| 78a3bdf | `feat(5b.5)` | `run_performance_benchmarking.py` on the native `Parser` |
| (this) | `feat(5b.5)` | This report's addendum (§1, §3, §4, §8, §9) |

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
- `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py`
  (890d23e, L163 a):
  - The threaded backend reads the native page: line and word cell tables,
    `images()`, `shape_lines()`, `connected_shape_bounds()`, `shapes()`,
    `intersects()` and the eager render. Character cells are computed and not
    read, as at Docling's COMPUTE level.
  - The PDFium backend keeps every PDFium call. Small local `BoundingBox`,
    `Size`, `TextCell` and `SegmentedPage` types replace the docling-core
    models. The `BoundingBox` methods follow docling-core's.
  - The replay passes Docling's settings as `Parser` and `PageRequest`
    options, with an eager `RenderConfig(scale=1.0)`. The header and the help
    text state the engine-default memory release (none, B57) and that the
    numbers published before 5b are historical.
  - Probe on a 6-page sample, legacy against ported: every per-page JSONL row
    of both backends and both thread counts is equal. The methods `consume()`
    does not call are equal too: text in a rect, content intersection, thin
    shapes, visible cells, bitmap and shape boxes, cropped images and a
    re-render at scale 2.
  - The provenance no longer lists docling-core.
  - G8: `test_replay_config_suppression_preserves_parser_initialization`
    fakes `dp.Parser` and keeps its assertions: one parser is constructed
    also when suppressed, the suppressed output is empty, and otherwise both
    settings tables are printed.
- Published replay numbers (c45d3b0, L163 a):
  - `tests/test_unit_performance_docs.py` and `update_performance_docs.py`
    check the result pages. Each `index.md` is a generated page, recorded by
    digest in its `publication.json`, and `--check` (run by a test) rejects a
    changed page. Text outside the `<!-- performance:... -->` slots survives a
    refresh.
  - A note outside the slots marks the replay rows historical on the four
    result pages; their manifests carry the new `index.md` digests.
  - The same note is in `docs/performance_benchmarks.md` and at the top of
    the frozen spec `python-binding-gate.md`.
  - `run_performance_report.py` generates the slot text. It is unchanged
    (§8).
- `scripts/benchmarking/run_performance_benchmarking.py` (78a3bdf, L163):
  - The page count uses `dp.page_count`; unreadable PDFs are left out, as
    before.
  - The config tables show the page-request options and the native render
    config (A-D4). The request options come from
    `run_performance_analysis._request_options`, so both scripts map the
    switches the same way.
  - The threaded run loads every document, then starts one native run, with
    an eager render in render mode. The per-stage columns come from
    `Page.timings()` (A-D5).
  - Sample (8 pages, `--mode all`, threads 1 and 2, pypdfium2 reference): the
    CSV has the same 64 rows, successes and image sizes. The launcher's flag
    set (render, `--bytesio`) and the memory worker path also run.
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
| 4 (§9 list) | 5 G8 files | 188 passed, 2 failed | 188 passed, 2 failed | Unchanged per file. The ported G8 test passes with its 2 parameters. The same 2 pre-existing failures (§7). |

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
| A-D4 | The printed config tables (scripts, not tests): the replay's `print_settings`; `run_performance_benchmarking.py`'s `config_tables` | The replay printed the engine's effective decode config, read back from C++, and the render config with `glyph_bbox_cache_capacity`. The benchmark printed a Decode config table (`do_sanitization`, `enforce_same_font`, `horizontal_cell_tolerance`, the three merge factors, `max_num_lines`, `max_num_bitmaps`, `do_thread_safe`, `release_native_memory_every_n_pages`, `keep_glyphs`, `keep_qpdf_warnings`) and content levels (SKIP, COMPUTE, COMPUTE_AND_MATERIALIZE). | The native API has no decode config to read: the scripts print the page-request options they pass (booleans, `page_boundary` `crop`, `max_pending_results`) and the native `RenderConfig` fields. `glyph_bbox_cache_capacity` is not a native field; `canvas_width`/`canvas_height` show 0, not -1. | (a) Accept native: print the options passed. (b) API gap: a read-back of a request's effective decode config. |
| A-D5 | `run_performance_benchmarking.py`, the docling-pdf per-page CSV columns | `elapsed_s` was the engine's per-page `total_s` (labelled "C++ page timings"), so the per-page statistics were the cost of one page also under threads. `make_page_decoder_s` was measured. `render_page_s` excluded canvas extraction. | The native API has no per-page total and no `make_page_decoder` timing. `elapsed_s` is the wall clock between results (equal to `wall_gap_s`, labelled "wall clock per page"); under threads it is an arrival gap. `make_page_decoder_s` is 0. The other stages come from `Page.timings()`; native `render_page` includes canvas extraction. On the sample, `decode_page_s` sums agree (0.1557 against 0.1540 s); `render_page_s` is higher (0.121 against 0.072 s), which includes A-D7. | (a) Accept native: wall clock per page, no decoder-creation stage. (b) API gap: the per-page total and `make_page_decoder` in the native timing table (the engine measures both; the C ABI does not pass them on). |
| A-D6 | `run_performance_benchmarking.py`, the measured work of the docling-pdf rows | A materialize switch built docling-core pages for each result inside the wall time. Documents were loaded while the threaded parser already worked on earlier ones. A render did not force shapes or bitmaps. | A materialize switch computes its kind; nothing is built (as in the analysis script, §2). The run starts after every document is loaded, because a native parser cannot load during a run. A renderable request keeps shapes and bitmaps, which the native API requires. The eager image still becomes a PIL image. | (a) Accept native: the workload as described. (b) Read the native tables of each materialized kind inside the timed loop, as the counterpart of building pages. |
| A-D7 | Both ported scripts, the first rendering series or document of a process | Each legacy renderer warmed its font resolver when it was constructed: outside the benchmark's wall clock, and inside each replay document's timed construction. | The first native render of a process costs more: a probe shows about 45 ms more for the first 3-page run than for later runs, most likely the lazy warm-up of the process-wide font resolver (not traced). That cost falls into the benchmark's first measured series, or into the replay's first document (labelled `first-document-in-run`). | (a) Accept native. (b) API gap: an explicit warm-up or initialization call. |

**A-D1 and A-D2 are ported, option (a), as the user accepted (L177).**
- A-D1: the three structure-tree tests read the L159 JSON. They assert the
  raw types, the `role_map` / `role_map_ns` entries and every other value as
  before. Only the role-resolution assertions are dropped: `resolved_type` and
  `resolve_role`. In their place, the PDF 2.0 test asserts each child's raw
  type and namespace.
- A-D2: the editor logging test sets `dp.set_log_level(info)`, opens an editor
  at fatal, then does a native load, and asserts the native info line
  `start processing buffer of size`. Without the info level, the line does not
  appear.
- `legacy_parse_results` and `parse_annotations` are removed from
  `pdf_builder.py`; nothing else used them.
- Counts: the two test files went 39 → 39 passed. The 89 users of
  `pdf_builder` went 2056 passed and 2 skipped before and after, with no change in any file.

A-D3 to A-D7 are in scripts, which already run on the native values; no test
depends on them.

Mappings, not differences (same data, a different source):
- `region_image` uses the native crop (proven equal in 4c.3).
- Marked-content tags come from the char cells (probe equal).
- The signed-form concurrency test adds a structure-tree count check.
- The clone test reads info, fields and outline (L165).
- The writer round-trip coverage of `test_writer_and_legacy_adapter_agree` goes
  with the approved G2 deletion.
- The analysis render replay keeps shapes and bitmaps (sample timing keys
  equal).
- The replay builds no docling-core models and runs with the engine-default
  memory release: decided by L163 and B57, and stated in its header.
- The replay keeps `enforce_same_font=True` as the engine default (the native
  API has no switch) and passes the queue size 32 that Docling inherited.
- `run_performance_benchmarking.py --bytesio`: the CSV `doc_key` is the path.
  The legacy parser keyed a `BytesIO` by a hash of its bytes, against the
  code's own intent to join rows on the plain path.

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

Addendum (§9 list), at 78a3bdf:
- G8 files, before (at 94f2663) and after:
  `pytest -rA -p no:cacheprovider -n 4 <the 5 G8 files>`, compared with
  `cmp.py` (§3, batch 4). `tests/test_unit_performance_docs.py` is among them.
- Samples: the replay on a 6-page selection (`--backend both --threads 1,4`);
  the benchmark on 8 pages (`--mode all --threads 1,2 --scale 1`), with the
  launcher's render flags and `--bytesio`, and with `--memory-mode peak`.
- `update_performance_docs.py --check`: passes.
- `UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files`: all hooks pass.
  No full suite (L40).

## 7. Candidate backlog items (L42)

- **Pre-existing (environment):**
  `tests/test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`,
  parameters `[compatible-…]` and `[after-sync-…]`. Both fail with
  "Incompatible CMake cache: PYTHON_EXECUTABLE", before and after Part A.
- **Pre-existing:** `exponential_function`, `row_ink_profile` and
  `column_ink_profile` are unused (§5).
- **Introduced, fixed:** after the port, the analysis script's materialize help
  texts still said "into SegmentedPdfPage". They are updated in the report
  commit. The same texts in `run_performance_benchmarking.py` are updated in
  78a3bdf.
- **Pre-existing:** in `run_performance_benchmarking.py`,
  `backend_runs_from_page_rows`, `complete_existing_comparison_rows`,
  `run_comparison` and `write_markdown_report` have no caller. They are not
  touched; `backend_runs_from_page_rows` still labels docling-pdf rows "C++
  page timings".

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
- `legacy_parse_results` and `parse_annotations` are already removed (L177,
  §4).
- `tests/outline_fixtures.py:9` and `tests/groundtruth_io.py:20` mention
  `DoclingThreadedPdfParser` and docling-core in docstrings only.
- `docling-core` is still in three package-version lists, which fail once it
  is uninstalled: `_performance_runtime.py:23` (`PACKAGES`),
  `recover_performance_benchmarks.py:71` and
  `refresh_performance_benchmarks.sh:391`.
- `run_performance_report.py` generates the result pages' method text (about
  lines 846–985, 1105–1125 and 1365–1395). It still describes the
  docling-core workloads: word/line and segmented-page models, a 128-page
  memory release, character models built by the Python consumer. The same
  holds for the workload paragraphs of `docs/performance_benchmarks.md` and
  `scripts/benchmarking/README.md` (the materialize switches and the
  `make_page_decoder_s` column). A new publication with the ported scripts
  needs this text updated first.
- The four `publication.json` files carry hand-updated `index.md` digests
  (c45d3b0). The publisher recomputes them on the next refresh.
- The ported scripts no longer import docling-core: the repository-wide gate
  can include `scripts/`.

## 9. Remaining list

All items are done; nothing remains.

1. **Done (890d23e).** `run_performance_benchmarking_with_docling_settings.py`
   runs on the native `Parser` without docling-core. Its header and help
   text state the engine-default memory release (B57).
2. **Done (890d23e).** Its G8 test,
   `tests/test_unit_performance_report.py::test_replay_config_suppression_preserves_parser_initialization`,
   fakes `dp.Parser`.
3. **Done (c45d3b0).** The published replay numbers are marked historical,
   after checking what `test_unit_performance_docs.py`,
   `update_performance_docs.py` and `run_performance_report.py` generate and
   check (§2).
4. **Done (78a3bdf).** `run_performance_benchmarking.py`: the page count, the
   config tables (A-D4), the stage timings (A-D5) and the threaded run (A-D6)
   are on the native API.
5. **Done.** The before/after run of the G8 files is in §3, batch 4. The
   addendum is in this report.

Scratch files are under `/tmp/step5bA/`; the second agent's are under
`/tmp/step5bA/c2/`: G8 logs, the sample selection and PDFs, the legacy and
ported outputs, and the probes `probe_backend.py`, `probe_pdfium.py` and
`probe_warm.py`.
