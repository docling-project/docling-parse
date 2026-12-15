# Step 1b.1 (move every caller off the non-threaded facade): implementation report

- Scope: ledger L17 (1b.1 half of step 1b), plan rev 3 §12.2 and §14 "1b", ledger R2 and R5, E §1.3 and §4.1.
- Base: `24de063` on `main`. Result: `bad0104..2a8a379` (6 commits), then this report as the last commit.
- Verdict: **done, with one item for the host (H1).** Every caller outside the facade's own tests, `visualize.py` and the top-level README now uses the threaded parser or the new module functions. Nothing of the facade was deleted. The ported writer gives byte-identical output to the facade writer, and its content equals the committed truth exactly. Each commit was checked with the full suite, and every result matches the baseline. H1: E §4.1's list of the facade's own tests is incomplete. I left 13 more tests or test arms on the facade because each one tests the facade itself or compares it with the threaded parser. They are listed in §7 for 1b.2.
- The host session restarted once, after commit `22d2abc`. The suite run for commit 4 was killed at 92%. I checked the uncommitted files byte for byte against my snapshot, re-ran the suite from the start, and only then committed (`94e81e3`).

## 1. Environment

| Item | Value |
|---|---|
| Host | macOS 27.0, arm64, 16 logical CPUs |
| Compiler | Apple clang 21.0.0 (clang-2100.3.34.2) |
| Python | 3.15.0 (uv `.venv`); pybind11 3.1.0, pytest 9.1.1 (from `uv.lock`) |
| Dependencies | bundled (`USE_SYSTEM_DEPS=OFF`, the default) |
| Regression corpus | HF `docling-project/regression-dataset-for-docling-parse` @ `7f1cfbf1e6a91d6cbc5683e74b4d2004cbda10d0` (`tests/data/.hf_revision`), already downloaded |

## 2. Commands

As in the 1a report (§2), with fresh trees:

1. **Clean build** (the old `build/` pointed at a cmake from a uv temp directory that no longer exists):
   `rm -rf build externals docling_parse/*.so && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-parse` (5:46 wall).
   Incremental rebuild after the native change: `BUILD_THREADS=14 uv run --no-sync python local_build.py` (5:03).
2. **All native targets and ctest**, in `/tmp/step1b1/build-cpp`:
   `uv run --no-sync cmake -S . -B /tmp/step1b1/build-cpp -DCMAKE_BUILD_TYPE=Release -DDOCLING_PARSE_BUILD_THREADED_TESTS=ON -DDOCLING_PARSE_BUILD_STRUCTURE_TESTS=ON -DDOCLING_PARSE_BUILD_MEMORY_PROBE=ON -DDOCLING_PARSE_BUILD_BLEND2D_TESTS=ON -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=.venv/bin/python3 -Dpybind11_DIR=$(python -m pybind11 --cmakedir)`, then `cmake --build /tmp/step1b1/build-cpp --parallel 12` and `ctest --test-dir /tmp/step1b1/build-cpp --no-tests=error --output-on-failure`. The baseline was built from `24de063` with the native edits stashed.
3. **Full Python suite:** `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`. The sorted `SKIPPED`/`FAILED` lines of every run were diffed against the baseline's.
4. **Dataset hashes:** `cd tests/data && find groundtruth regression -type f -print0 | sort -z | xargs -0 shasum -a 256` (8111 files), at baseline and at the end.
5. **CI doc check:** `uv run --no-sync python scripts/tools/update_performance_docs.py --check`.
6. **Lint:** `ruff check` and `ruff format --check` on every changed Python file.

The only native change is in commit 1. It was rebuilt (step 1, incremental) and run through step 2 before that commit. Commits 2-6 are Python or shell only, so they ran on the same build.

## 3. Results: baseline vs final

| Suite | Baseline (`24de063`, clean build) | After the change |
|---|---|---|
| Python build | OK, 5:46 wall | OK (incremental, commit 1) |
| ctest (9 tests: 3 stream/clip regressions, 5 × `blend2d_*`, `threaded_cancellation`) | 9/9 passed | 9/9 passed (commit 1, the only native change) |
| `pytest tests/`, commit 1 `bad0104` | 1308 passed, 2 failed, 14 skipped (574 s) | 1308 / 2 / 14 (562 s) |
| commit 2 `6a1b8c4` | | 1308 / 2 / 14 (569 s) |
| commit 3 `22d2abc` | | 1308 / 2 / 14 (571 s) |
| commit 4 `94e81e3` | | 1308 / 2 / 14 (571 s) |
| commit 5 `f2bde7f` | | 1308 / 2 / 14 (573 s) |
| commit 6 `2a8a379` (final) | | 1308 / 2 / 14 (567 s) |
| threaded parity gate `test_threaded_reference_documents_from_filenames` | passed | passed at every commit (truth unchanged) |
| writer `test_reference_documents_from_filenames`, compare mode | passed (facade) | passed (threaded, from commit 3 on) |
| dataset hash manifest (8111 files) | sha256 `5c0e2098458e5dc0b699444d3f47a5dda89436a7e555425f87ecefd606e3b41d` | identical (`diff` of the two manifests is empty) |
| `update_performance_docs.py --check` | — | OK, 53 files, 3,750,797 B |

The 2 failures and 14 skips are the same as in 1a. The failures are `tests/test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`. They depend on the environment (the launcher reports `Incompatible CMake cache: PYTHON_EXECUTABLE …`). The sorted `SKIPPED`/`FAILED` lines are identical to the baseline's at commits 1-4. From commit 5 on they are identical once the line numbers are ignored: `test_unit_clipped_cell_text.py` got 12 lines shorter, so its 8 docling-core `clip_bbox` skips report new line numbers. The total stays at 1324: no test was added or removed, and one was renamed (D5).

## 4. Commits

| Hash | Subject | Files |
|---|---|---|
| `bad0104` | feat(1b.1): module-level page count and log level | M `app/pybind_parse.cpp`, M `src/pybind/docling_threaded_base.h`, M `tests/test_unit_page_count.py`, M `tests/test_unit_load_failure_reason.py` |
| `6a1b8c4` | test(1b.1): threaded parse helpers; port pdf_builder.parse_page | M `tests/pdf_builder.py` |
| `22d2abc` | test(1b.1): run the groundtruth writer on the threaded parser | M `tests/test_regression_parse.py` (writer function and its imports only) |
| `94e81e3` | test(1b.1): port the regression tests off the facade | M `tests/test_regression_parse.py`, `tests/test_regression_cell_contraction.py`, `tests/test_regression_locale_safety.py`, `tests/test_regression_structure_classmap.py`, `tests/outline_fixtures.py` (docstring) |
| `f2bde7f` | test(1b.1): port the unit tests off the facade | M 27 `tests/test_unit_*.py` (list in §7) |
| `2a8a379` | refactor(1b.1): benchmark scripts off the facade; drop the sequential arm | M `scripts/benchmarking/{run_performance_benchmarking,run_performance_analysis,run_quality_benchmarking,run_performance_benchmarking_with_docling_settings,run_editing_benchmark,run_text_extraction_quality}.py`, M `scripts/benchmarking/refresh_performance_benchmarks.sh`, M `scripts/benchmarking/README.md` |

Every commit uses the configured identity and was made with `git commit -s -m … --trailer "Co-Authored-By: …"`, so `Signed-off-by` comes before `Co-Authored-By` (L15). Nothing was pushed, and no branch or worktree was created.

## 5. What changed

**Module functions (commit 1).** `docling_parse.pdf_parsers` gains `get_number_of_pages(filename, password=None, keep_qpdf_warnings=False)`, `get_number_of_pages_from_bytesio(bytes_io, password=None, keep_qpdf_warnings=False)` and `set_loglevel(level)`. The two counters are the old static lambdas moved into named functions (`count_pages_from_file`, `count_pages_from_bytesio`, `app/pybind_parse.cpp`). The `pdf_parser` class statics now bind those same functions, so the old entry points keep working, with one implementation, until 1b.2 deletes the class. `set_loglevel` binds a new free function, `docling::set_loglevel_with_label` in `docling_threaded_base.h`, and the threaded base's member now delegates to it. `docling_parser.h` keeps its own copy until 1b.2.

**Groundtruth writer (commit 3, R2).** `test_reference_documents_from_filenames` now uses one `DoclingThreadedPdfParser` per document, with 4 threads, `CROP_BOX` and the same `DecodeConfig`.
- For a restricted document it first counts the pages with `get_number_of_pages`. It then loads with `page_numbers=` set to the restricted pages that exist, so pages that are not verified are still never decoded. The per-page "restricted page … does not exist" results stay as before.
- Results are processed in page order through the unchanged write/compare body.
- A failed page raises from `result.get_page()` and is recorded as a "page" failure, as a failed `get_page()` was before. A scheduled page with no result is recorded as a failure too.
- The `get_table_of_contents()` / `get_meta()` smoke reads become `parser.get_annotations(key)` plus `PdfMetaData(xml=…).initialise()`.
- Groundtruth paths, rounding, textline exports and `--update-groundtruth` are unchanged.

**Tests (commits 2, 4, 5).** `tests/pdf_builder.py` gets three helpers:
- `parse_results(source, *, decode_config, content_config, boundary_type, password, page_numbers)` returns `{page_number: PageParseResult}` from a single-worker threaded parser.
- `loaded_page_count(source)` loads without decoding.
- `parse_annotations(source)` reads the annotations without decoding a page.

`parse_page` keeps its signature and decode config. The facade calls map as follows:
- `get_page(n)` becomes `parse_results(…)[n].get_page()`, which raises for a failed page, as before.
- `next(iterate_pages())` decodes only page 1 (`page_numbers=[1]`).
- `number_of_pages()` becomes `loaded_page_count`.
- `get_structure()`, `get_table_of_contents()` and `get_annotations()` become `get_annotations()` and its `.structure` / `.table_of_contents`.
- `get_page_marked_content(n)` becomes `result.get_marked_content()`.
- A per-call `content_config` becomes the batch `page_content_config`. Where one test reads the same page at two materialisations (the bitmap byte tests, word cells), the batch decodes the richer one and `result.get_page(content_config=…)` lowers it, which the threaded parser supports per result.

**Scripts (commit 6).**
- **Page counts** now use `get_number_of_pages` in `run_performance_benchmarking.py::page_counts`, `run_quality_benchmarking.py::scheduled_pages`, `run_performance_benchmarking_with_docling_settings.py` and `refresh_performance_benchmarks.sh`. An unreadable PDF (-1) raises where the facade's `load` raised, and is left out where the old code skipped it. In `refresh_performance_benchmarks.sh` it fails the existing "readable, nonempty PDFs" check.
- **Log level:** `run_text_extraction_quality.py` uses `set_loglevel`. For `run_editing_benchmark.py` see D3.
- **`run_performance_analysis.py`:** the decode-only analysis now goes through the same single-worker threaded path as the render analysis. It uses `result.get_timings()`, which is the page decoder's own `get_timings()` and `get_timings_raw()`, the same object `get_page_with_timings` returned. The now-dead `extract_timings_for_page` is removed.
- **Sequential arm dropped.** The **sequential `DoclingPdfParser` arm of `run_performance_benchmarking.py` is dropped**: `run_sequential_parse`, the `sequential` parameter and its baseline row. It measured only the facade that 1b.2 deletes. The threaded parser's `threads=1` row in the scaling table already serves as the single-threaded Docling reference. The published numbers come from `run_scaling.exe` and the Docling-settings replay (E §4.1), so no published table loses a row. `--only-threaded` stays as a documented no-op (D6).

## 6. Writer equivalence proof

`/tmp/step1b1/proof/run_writer.py` imports `tests.test_regression_parse`, points `GROUNDTRUTH_FOLDER` at a new empty directory, and calls `test_reference_documents_from_filenames(update_groundtruth=True)` on the pinned dataset. `/tmp/step1b1/proof/compare.py` compares file names, raw bytes and decompressed payloads.

| Run | Output | Writer's result table |
|---|---|---|
| A: facade writer at `24de063` (baseline build) | `/tmp/step1b1/proof/gt-facade`, 4084 files | 1021 pages PASS, 0 FAIL (9:35) |
| B: ported threaded writer (the function committed in `22d2abc`; byte-identical in the final tree) | `/tmp/step1b1/proof/gt-threaded`, 4084 files | 1021 pages PASS, 0 FAIL (9:07) |

- **B vs A: IDENTICAL.** Both have the same 4084 names and no byte differences: the port changes nothing the writer produces.
- **B vs committed truth** (`tests/data/groundtruth/parser`, 4084 files):
  - Both trees have the same 4084 names.
  - All 3063 `.char/.word/.line.txt` files are byte-identical.
  - All 1021 `.py.json.gz` files decompress to identical payloads. They differ in **exactly one byte, byte 9 of the gzip header (the OS field)**: `0x13` in the dataset, `0xff` as written now.
  - A shows exactly the same difference, so it predates the port. The cause is the Python version: `gzip.compress(b"x", 6, mtime=0)[9]` is `0x13` under CPython 3.11.17 and 3.12.15 on this machine, and `0xff` under the venv's 3.15.0.
- The truth was **not regenerated**, and the dataset hash manifest is unchanged.
- The parity gate `tests/test_regression_threaded_parse.py::test_threaded_reference_documents_from_filenames` (`:197-210`) passes against the unchanged truth at every commit. The ported writer passes in compare mode.

## 7. Tests left on the facade for 1b.2

**The facade's own lifecycle tests (E §4.1), not ported:** `tests/test_regression_parse.py::{test_load_lazy_or_eager, test_serialize_and_reload, test_list_loaded_keys_lifecycle, test_get_page_individually, test_unload_individual_pages, test_lazy_vs_eager_pages_identical}`, and `tests/test_regression_threaded_parse.py::test_threaded_results_match_sequential`, which E §4.1 says "loses its purpose and is deleted".

**Beyond E §4.1 (H1).** Each of these tests the facade's own behaviour or compares the facade with the threaded parser. Each has a threaded counterpart already in the suite, except one, noted in the table:

| Test (or arm) | Why it stays | Threaded counterpart |
|---|---|---|
| `test_regression_parse.py::test_content_escalation_redecodes_page` | `PdfDocument` re-decodes on escalation; the threaded parser rejects escalation by design | `test_regression_threaded_parse.py::test_threaded_result_rejects_skipped_entity` |
| `test_regression_parse.py::test_threaded_parser_annotations_match_single_threaded` | facade vs threaded outline; its `_outline` call was inlined so it still loads through the facade | the ported outline tests |
| `test_unit_acroform_widgets.py::test_acroform_widget_contract_matches_threaded_parser` | facade vs threaded widgets; the threaded half asserts the expected values itself | its own threaded half |
| `test_unit_damaged_pages.py::test_truncated_document_raises_on_the_lost_page_when_not_threaded` | facade twin | `test_truncated_document_reports_the_lost_pages` |
| `test_unit_damaged_pages.py::test_lost_resources_object_raises_when_not_threaded[False,True]` | facade twin. The `[False]` arm tests the `do_thread_safe=false` branch that 1b.2 deletes; the threaded path forces `do_thread_safe=true` (`docling_threaded_base.h`) and cannot express it | `test_lost_resources_object_is_reported` |
| `test_unit_damaged_pages.py::test_repaired_resource_free_pages_are_accepted` (its last three lines) | facade arm after the threaded arm | the threaded arm |
| `test_unit_load_failure.py::{test_bytesio_garbage_raises_at_load, test_valid_document_still_loads}` | facade twins | `test_threaded_bytesio_garbage_raises_at_load`, `test_threaded_valid_document_still_loads` |
| `test_unit_load_failure_reason.py`, `plain` parametrisation (and the `isinstance` branch of `_page_count`) | facade arm | the `threaded` and `renderer` arms |
| `test_unit_page_count.py::test_counting_leaves_the_parser_untouched` | facade state (`list_loaded_keys`), checked through the legacy static | none needed: a module function has no parser state |
| `test_unit_structure_classmap.py::test_class_only_attributes_reach_public_structure[serial]` | facade arm (`_read_structure(threaded=False)`; the default is now `True`) | `[threaded]` |
| `test_unit_structure_tree.py::test_threaded_parser_serves_the_same_structure` | facade vs threaded structure | the ported structure tests |
| `test_unit_unicode_paths.py`, `serial` parametrisation of the relocated-package subprocess test | facade arm | `threaded`, `rendered` |

None of these was weakened: each still runs, unchanged, against the facade until 1b.2.

**Ported**, with assertions unchanged unless §8 notes otherwise:
- `tests/pdf_builder.py::parse_page`.
- `test_regression_parse.py`: the writer, `test_fillable_form_widget_field_identity`, `test_load_two_distinct_docs`, `test_load_from_bytesio_{lazy,eager}`, `test_boundary_types`, `test_get_annotations`, the 6 outline tests, `test_table_of_contents_none_for_pdf_without_toc`, `test_annotations_match_groundtruth`, the 4 bitmap materialisation tests and `test_word_cells_materialize_without_char_cells`.
- `test_regression_{cell_contraction,locale_safety,structure_classmap}.py`.
- `test_unit_*.py` (27 files): `acroform_widgets` (2 of 3), `actual_text`, `cjk_fonts`, `clipped_cell_text`, `cmap_encoding`, `control_char_word_space`, `font_name_resolution`, `gid_glyph_names`, `load_failure` (2 of 4), `nul_mapping`, `overprinted_text`, `page_count`, `page_geometry_boxes`, `patterns`, `pdf_editor_safety`, `rotated_cell_contraction`, `rtl_logical_order`, `signed_form_json`, `standard_font_widths`, `structure_classmap`, `structure_tree`, `symbol_font_private_use`, `tounicode_fallback`, `unicode_paths` (2 tests), `vertical_writing`, `word_gap_spaced_runs`, `zero_width_glyphs`. The fixture in `test_unit_load_failure_reason.py` was ported in commit 1.

## 8. Deviations and judgment calls

- **D1 (exit regex).** The given `git grep -nE '…PdfDocument\b|pdf_parsers\.pdf_parser\b'` never matches on this host, because git's POSIX ERE has no `\b`; `PdfDocument\b` does not even find `class PdfDocument:`. I used PCRE instead: `git grep -nP 'DoclingPdfParser|\bPdfDocument\b|pdf_parsers\.pdf_parser\b|pdf_parsers import pdf_parser\b'`. The leading `\b` excludes the editor's `_PdfDocument`. The last alternative adds the native import form `from docling_parse.pdf_parsers import pdf_parser`, which the given regex misses. pypdfium2's `PdfDocument` hits are third-party false positives.
- **D2 (lifecycle list).** E §4.1's list is incomplete; see H1 and §7.
- **D3 (`run_editing_benchmark.py`).** The old `pdf_parser("fatal")` was there, its comment says, for "the same logging **and font initialization** on both revisions".
  - With `set_loglevel` alone, the font load moves into every worker's timed `open_ms`: about 6.5 ms against 0.06 ms, measured on the first `PdfEditor`.
  - Building a `DoclingThreadedPdfParser` instead imports `docling_parse.pdf_parser`, with docling-core, pydantic and PIL, and adds about 70 MB to the reported `peak_rss_mib` (33 MB → 105-111 MB).
  - The script therefore calls `set_loglevel("fatal")` and builds one warm-up `PdfEditor`, whose first construction loads the fonts. Measured: next-editor construction 0.01-0.02 ms, peak RSS 33 MB, the same as before. In the smoke run `peak_rss_mib` is ~37 MB, as before the port.
- **D4 (`test_unit_pdf_editor_safety.py::test_editor_construction_and_import_preserve_parser_logging`).** The subprocess builds `DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="info"))` where it built `pdf_parsers.pdf_parser("info")`. It loads with that parser and expects the same INFO line, which `process_document_from_file` logs on both paths. This keeps the meaning (a parser's level survives editor construction) more faithfully than the module setter would.
- **D5 (rename).** `test_unit_pdf_editor_safety.py::test_legacy_parser_opens_a_unicode_path` becomes `test_parser_opens_a_unicode_path`, because it now exercises the threaded loader.
- **D6 (`--only-threaded`).** The flag stays as a documented no-op in `run_performance_benchmarking.py` and `scripts/benchmarking/README.md`, because recorded command lines pass it: `run_performance_report.py:1302` generates it, `recover_performance_benchmarks.py:368` replays it, and `refresh_performance_benchmarks.sh:512` uses it. The README sentence about the "optional sequential parse baseline" was removed with the arm.
- **D7 (rewrites that keep the meaning, noted for review).**
  - `test_failed_load_leaves_no_stale_key`: the threaded parser has no `list_loaded_keys`, so the test now asserts `parser.unload("key=<sha256 of the bytes>") is False`. `unload` reports whether the key was registered. This ties the test to the BytesIO key format.
  - `test_table_of_contents`: the threaded parser has one accessor, so "`get_table_of_contents()` and `get_annotations()` return one tree" becomes "a second `get_annotations()` returns the cached tree (`is`)".
  - `test_boundary_types` still checks the private `_boundary_type`, now on the result.
  - `test_load_from_bytesio_{lazy,eager}` keep their names. Both now check that BytesIO and path loads give equal pages, since there is no lazy or eager mode any more.
  - `test_unit_overprinted_text.py`: `_page` is threaded, so `test_threaded_workflows_honor_duplicate_setting` no longer compares against the facade. It keeps its explicit expected lines.
  - `test_unit_page_geometry_boxes.py`: `_parse` duplicated `_parse_threaded` and was removed. `test_declared_print_boxes_are_reported_by_threaded_parser` is now a subset of `test_declared_print_boxes_are_reported`.
  - `run_performance_analysis.py`, decode-only: a page number past the end of a document now fails that document's load, so all its pages get empty timings; before, only that page did. This only happens on invalid CSV input.
- **D8 (native refactor).** The log-level mapping in `docling_threaded_base.h` moved into the new free function, so the module function did not need a third copy.

## 9. Exit checks (§14 1b, the 1b.1 part)

- **Grep (D1 regex), remaining hits by file:**
  - **The facade itself:** `docling_parse/pdf_parser.py` (4: `class PdfDocument`, `class DoclingPdfParser`, `-> PdfDocument`, `PdfDocument(`). The native `pdf_parser` binding (`app/pybind_parse.cpp`, `pybind11::class_<docling::docling_parser>(m, "pdf_parser")`) and `docling_parser.h` contain none of these patterns.
  - **Old entry points kept for compatibility:** the `pdf_parser.get_number_of_pages*` statics, inside the binding (no grep hit).
  - **`visualize.py`** (3).
  - **README section that 1b.2 deletes:** `README.md:79,82` (the facade example).
  - **The facade's own tests (§7):** `tests/test_regression_parse.py` (13), `test_regression_threaded_parse.py` (2), `test_unit_acroform_widgets.py` (2), `test_unit_damaged_pages.py` (4), `test_unit_load_failure.py` (3), `test_unit_load_failure_reason.py` (2), `test_unit_page_count.py` (3), `test_unit_structure_classmap.py` (2), `test_unit_structure_tree.py` (2), `test_unit_unicode_paths.py` (2).
  - **False positives:** pypdfium2's `PdfDocument` in 10 files, and a pypdfium2 stub `class PdfDocument` in `test_unit_performance_report.py`.
  - `scripts/` and `docs/` have no hit.
- **Groundtruth writer** runs on the threaded parser (commit 3). The **threaded regression** passes against unchanged truth, and the **dataset hashes** are unchanged (§3, §6).
- **`has_tasks`/`get_task` (R5)** are untouched. `iterate_results` uses them, and both `tests/test_unit_threaded_cancellation.py` and the C++ `threaded_cancellation` pass.
- **Nothing 1b.2 deletes was touched:** `git diff 24de063 -- docling_parse/pdf_parser.py docling_parse/visualize.py src/pybind/docling_parser.h src/parse/pdf_decoders/document.h docs/visualisations README.md` is empty. In the binding, only the page-count statics changed, so that they share the new functions.

## 10. For the host or user

- **H1.** Confirm that 1b.2 deletes the extra facade tests and arms in §7 as well as E §4.1's six, or name any that should get a new threaded replacement instead. All of them already have one, except `test_counting_leaves_the_parser_untouched`, whose property holds by construction for a module function.
- **H2 (pre-existing, outside scope).** `test_regression_parse.py::test_annotations_match_groundtruth` is vacuous at the pinned revision. `form_fields.pdf.json` and `table_of_contents_01.pdf.json` do not exist in `tests/data/groundtruth/parser`, so the loop `continue`s for both documents. This is consistent with R2: annotations/TOC truth has no in-repo writer.
- **H3 (pre-existing, outside scope).** A `--update-groundtruth` refresh under CPython ≥ 3.13 changes byte 9 of all 1021 `.py.json.gz` headers without changing their content (§6). The refresh would then show 1021 LFS changes with no content change.

## 11. Not verified

- **Platforms:** Linux (GCC), Windows, the wheel matrix, GitHub CI and the system-library build were not run. Only macOS arm64 with clang was tested.
- **Benchmark scripts at scale:** not run. Smoke runs only:
  - `run_performance_benchmarking.py` (`parse-without-bitmap`, threads 1 and 2, two corpus PDFs, no third-party backends, with and without `--only-threaded`)
  - `run_performance_analysis.py --nth 1 --task parse` on that CSV
  - `run_quality_benchmarking.scheduled_pages` on one PDF
  - `run_editing_benchmark.py --sizes 2 --samples 1 --iterations 1`
  - `refresh_performance_benchmarks.sh`, `bash -n` only
- **Not run at all:** `run_performance_benchmarking_with_docling_settings.py` and `run_text_extraction_quality.py`. Their changes are a few lines each.
- **Tooling:** mypy and `pre-commit run --all-files` were not run. `ruff check` and `ruff format --check` were run on every changed file.
- **Suite settings, as in 1a:** `DOCLING_PARSE_CJK_FALLBACK_FONT` unset, `-n 8` instead of CI's `-n 2`.
