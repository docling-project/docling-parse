# Step 1b.2 (delete the non-threaded facade): implementation report

- Scope: ledger L17 (the 1b.2 half of step 1b) and L18 (H1, H2), plan rev 3 §12.2 and §14 "1b", ledger R2 and R5, E B4 and §4.1.
- Base: `00c662d` on `main`. Result: `ef7027a..a4c815f` (4 commits), then this report as the last commit.
- Verdict: **done.** The facade is gone: `DoclingPdfParser`, `PdfDocument`, the native `pdf_parser` class with its legacy statics, `src/pybind/docling_parser.h`, and the random-access cache in `pdf_decoder<DOCUMENT>`, including its `do_thread_safe=false` branch and the duplicated `get_meta_xml`/`get_table_of_contents`. Also gone: `visualize.py`, `docs/visualisations/`, their README section and the README's facade examples. Every facade test and arm from the 1b.1 report §7 is deleted (L18 H1), and `test_annotations_match_groundtruth` now skips (L18 H2). The two C++ probes that called the cache now use `make_thread_safe_page_decoder`. Each commit was checked with the full suite and ctest. Every surviving test gives the same result as at the baseline, and the pass count drops by exactly the deleted tests (§3).
- §12.2 held. No symbol it calls dead still had a live caller. One count is off: only **two** C++ probes called the cache, not three (D1).

## 1. Environment

| Item | Value |
|---|---|
| Host | macOS 27.0, arm64 |
| Compiler | Apple clang (as in 1b.1) |
| Python | 3.15.0 (uv `.venv`), pybind11 3.1.0, pytest 9.1.1, from `uv.lock` |
| Dependencies | bundled (`USE_SYSTEM_DEPS=OFF`, the default) |
| Regression corpus | HF `docling-project/regression-dataset-for-docling-parse` @ `7f1cfbf1e6a91d6cbc5683e74b4d2004cbda10d0`, already downloaded |

## 2. Commands

1. **Clean build (baseline):** `rm -rf build externals docling_parse/*.so && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-parse` (5:38 wall). **Incremental rebuild** after the native commit: `BUILD_THREADS=14 uv run --no-sync python local_build.py` (4:57).
2. **All native targets and ctest**, in `/tmp/step1b2/build-cpp`: `uv run --no-sync cmake -S . -B /tmp/step1b2/build-cpp -DCMAKE_BUILD_TYPE=Release -DDOCLING_PARSE_BUILD_THREADED_TESTS=ON -DDOCLING_PARSE_BUILD_STRUCTURE_TESTS=ON -DDOCLING_PARSE_BUILD_MEMORY_PROBE=ON -DDOCLING_PARSE_BUILD_BLEND2D_TESTS=ON -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=.venv/bin/python3 -Dpybind11_DIR=$(.venv/bin/python -m pybind11 --cmakedir)`, then `cmake --build /tmp/step1b2/build-cpp --parallel 12` and `ctest --test-dir /tmp/step1b2/build-cpp --no-tests=error --output-on-failure`. The baseline tree was configured and built from `00c662d` before any edit. For the native commit, the same tree was rebuilt incrementally: `pdf_parsers`, `run_scaling.exe`, `structure_concurrency`, `test_memory_on_lines`, `threaded_cancellation` and the three stream/clip regressions were all recompiled and relinked.
3. **Full Python suite:** `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`. The sorted `SKIPPED`/`FAILED` lines of each run were diffed against the baseline's.
4. **Test IDs:** `uv run --no-sync pytest tests/ -q --collect-only -p no:cacheprovider | grep :: | sort`, at the baseline and after commit 1, then diffed.
5. **Dataset hashes:** `cd tests/data && find groundtruth regression -type f -print0 | sort -z | xargs -0 shasum -a 256` (8111 files), at the baseline and at the end.
6. **Native probes** (not in ctest), run at the baseline and after the native commit:
   - `structure_concurrency` on an 8-page tagged PDF. The fixture helper named in `.plans/completed/pr-337-improvement-results.md` (`tests/structure_fixtures.py`) no longer exists, so `/tmp/step1b2/tools/make_tagged.py` builds one with `tests/pdf_builder.build_pdf`: one `/P` element with MCID 0 per page. The parser reads 8 pages and 8 elements from it.
   - `test_memory_on_lines`: `generate dash-each 2000`, then `measure decode` and `measure skip-shapes`.
7. **Other checks:** `ruff check` and `ruff format --check` on every changed Python file. `ruff check --isolated --select F401` before and after each change: the project config ignores F401, so this check finds newly unused imports. `mypy docling_parse/pdf_parser.py`. `uv run --no-sync python scripts/tools/update_performance_docs.py --check`. A `run_scaling.exe --mode parse-without-bitmaps --threads 1,2` smoke run.

## 3. Results: baseline vs final

| Check | Baseline (`00c662d`, clean build) | After |
|---|---|---|
| ctest (9 tests: 3 stream/clip regressions, 5 × `blend2d_*`, `threaded_cancellation`) | 9/9 | 9/9 after each of commits 1-4 (rebuilt for commit 4) |
| `pytest tests/` collected | 1324 | 1298 (from commit 1 on) |
| `pytest tests/` | **1308 passed, 2 failed, 14 skipped** (565 s) | commit 1 `ef7027a`: **1281 / 2 / 15** (562 s); commit 2 `c532ff6`: 1281 / 2 / 15 (570 s); commit 3 `2a2edf1`: 1281 / 2 / 15 (565 s); commit 4 `a4c815f`, rebuilt: 1281 / 2 / 15 (564 s) |
| `SKIPPED`/`FAILED` lines | 16 | the baseline's 16 plus one: the new H2 skip. Identical at commits 1-4 |
| `structure_concurrency` (8-page tagged PDF) | rc 0, 3 of 3 runs | rc 0, 5 of 5 runs |
| `test_memory_on_lines measure decode` / `skip-shapes` | rc 0 | rc 0. Shape counts, subpaths, points, segments, dash and clip entries and geometry bytes are equal to the baseline's in both modes. RSS after decode: +0.21 MB / +0.15 MB (D2) |
| dataset hash manifest (8111 files) | sha256 `5c0e2098458e5dc0b699444d3f47a5dda89436a7e555425f87ecefd606e3b41d` | identical (`diff` empty) |
| `update_performance_docs.py --check` | — | OK, 53 files, 3,750,797 B |
| `mypy docling_parse/pdf_parser.py` | — | no issues |

The 2 failures are the same as in 1a and 1b.1, and they depend on the environment: `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`.

### 3.1 Accounting for the drop

Collected IDs go from 1324 to 1298 (−26): **27 IDs deleted, 1 added.** The added ID comes from a rename: a parametrisation was dropped. Every deleted ID passed at the baseline: no baseline `SKIPPED` line disappeared or changed its count.

| File | Deleted test IDs | n |
|---|---|---|
| `test_regression_parse.py` | E §4.1's six: `test_load_lazy_or_eager`, `test_serialize_and_reload`, `test_list_loaded_keys_lifecycle`, `test_get_page_individually`, `test_unload_individual_pages`, `test_lazy_vs_eager_pages_identical`; plus `test_content_escalation_redecodes_page`, `test_threaded_parser_annotations_match_single_threaded` | 8 |
| `test_regression_threaded_parse.py` | `test_threaded_results_match_sequential` (L18 H1) | 1 |
| `test_unit_damaged_pages.py` | `test_truncated_document_raises_on_the_lost_page_when_not_threaded`, `test_lost_resources_object_raises_when_not_threaded[False]`, `[True]` | 3 |
| `test_unit_load_failure.py` | `test_bytesio_garbage_raises_at_load`, `test_valid_document_still_loads` | 2 |
| `test_unit_load_failure_reason.py` | the `[plain]` arm of its 6 parametrised tests | 6 |
| `test_unit_page_count.py` | `test_counting_leaves_the_parser_untouched` | 1 |
| `test_unit_structure_classmap.py` | `test_class_only_attributes_reach_public_structure[serial]` and `[threaded]`, replaced by the unparametrised `test_class_only_attributes_reach_public_structure` (+1) | 2 |
| `test_unit_structure_tree.py` | `test_threaded_parser_serves_the_same_structure` | 1 |
| `test_unit_unicode_paths.py` | `test_parse_from_non_ascii_package_directory[…-serial]` for its 3 directory names | 3 |
| **Total** | | **27** |

- **Passed:** 1308 − 27 deleted + 1 renamed − 1 (H2 now skips) = **1281**.
- **Skipped:** 14 + 1 = **15**.
- **Failed:** 2, unchanged.

Two §7 entries were facade **halves** inside a test that also checks the threaded parser. Only the facade half was removed, so the test ID survives and still passes:
- `test_unit_acroform_widgets.py::test_acroform_widget_contract_matches_threaded_parser`: the threaded half asserts the expected widget contract itself, and it is the only threaded coverage of that contract.
- `test_unit_damaged_pages.py::test_repaired_resource_free_pages_are_accepted` (6 IDs): its last three lines, the facade arm.

## 4. Commits

| Hash | Subject | Files |
|---|---|---|
| `ef7027a` | test(1b.2): delete the facade tests and arms; skip the annotations truth check when absent | M `tests/test_regression_parse.py`, `tests/test_regression_threaded_parse.py`, `tests/test_unit_acroform_widgets.py`, `tests/test_unit_damaged_pages.py`, `tests/test_unit_load_failure.py`, `tests/test_unit_load_failure_reason.py`, `tests/test_unit_page_count.py`, `tests/test_unit_structure_classmap.py`, `tests/test_unit_structure_tree.py`, `tests/test_unit_unicode_paths.py` (10 files, +49/−397) |
| `c532ff6` | refactor(1b.2): delete visualize.py, docs/visualisations and the README facade examples | D `docling_parse/visualize.py`, D `docs/visualisations/*` (30 PNGs), M `README.md` (32 files, +4/−395) |
| `2a2edf1` | refactor(1b.2): delete DoclingPdfParser and PdfDocument | M `docling_parse/pdf_parser.py` (−457) |
| `a4c815f` | refactor(1b.2): delete the native pdf_parser binding, docling_parser.h and the decoder cache; port the probes | M `app/pybind_parse.cpp`, M `src/parse/pdf_decoders/document.h`, D `src/pybind/docling_parser.h`, M `src/pybind/docling_editor.h` (comment), M `tests/cpp/test_memory_on_lines.cpp`, M `tests/cpp/test_structure_concurrency.cpp`, M `tests/cpp/run_memory_on_lines.py` (7 files, +16/−1107) |

Order: callers before deletion, so every commit is a working tree.
1. Tests.
2. `visualize.py` and the README: these were the last users of the Python facade.
3. The Python facade.
4. The native binding it wrapped.

Commits 1-3 change no native code and ran on the baseline build. Commit 4 was rebuilt (both builds) before its suite ran.

Every commit uses the configured identity, made with `git commit -s -m … --trailer "Co-Authored-By: …"` (L15). Nothing was pushed. No branch, worktree or config edit was made.

## 5. What changed

**Tests (commit 1).**
- Whole facade tests deleted (§3.1).
- **Parametrisation arms removed cleanly.**
  - `test_unit_load_failure_reason.py`: `_plain_parser` is gone, `PARSERS` keeps `threaded` and `renderer`, and the `isinstance` branch of `_page_count` is gone with it. The remaining one-liner was inlined as `parser.page_count(loaded)` (2 call sites).
  - `test_unit_structure_classmap.py`: the `threaded` parameter of `_read_structure` and the `serial` branch are gone, so the test is no longer parametrised.
  - `test_unit_unicode_paths.py`: the subprocess script loses its `serial` branches, and `parser_kind` keeps `threaded` and `rendered`.
- Imports now unused were removed. `ruff --select F401` shows no new unused import in any changed test file.
- No orphan private helper or constant remains: each one defined in a changed file is still referenced.
- The module docstrings of `test_unit_damaged_pages.py`, `test_unit_page_count.py` and `test_unit_acroform_widgets.py` no longer describe the deleted parser.
- **L18 H2.** `test_annotations_match_groundtruth` counts the documents it compared, and it calls `pytest.skip("no annotations groundtruth for any of these documents in the pinned dataset (annotations/TOC truth has no in-repo writer, R2)")` when that count is zero. The loop, the comparison and the `continue` are unchanged. The skip sits after the loop rather than at the `continue`, so a document that does have truth is still compared. `import pytest` was added to the file.

**`visualize.py` and README (commit 2).**
- Deleted `docling_parse/visualize.py` and `docs/visualisations/` (30 PNGs).
- README:
  - The intro sentence that pointed at the images is shortened, and the `visualize.py` instructions and image table (`:12-56`) are gone.
  - The `DoclingPdfParser` example is gone. So is the `pdf_doc.get_page(…, content_config=…)` re-decode example, which only `PdfDocument` supported.
  - "Sequential parsing" is renamed "Decode and content configs". The section keeps the config bullets and the duplicate-removal text, which hold for the threaded parser too.
  - In the v6 → v7 migration, "override `content_config` on `get_page(...)` … on the sequential path this may re-decode that page" becomes "on `result.get_page(...)` … you can only materialize entities the batch already computed".
- `pyproject.toml`, `setup.py` and `MANIFEST.in` do not name `visualize.py` or `docs/visualisations` (no entry point, script or package-data entry). The module was shipped only because the package includes every module, so there was nothing to remove there.

**Python facade (commit 3).**
- `pdf_parser.py`: `PdfDocument` and `DoclingPdfParser` (old `:979-1433`) are deleted, along with the `pdf_parser` import from the extension and `typing.Tuple`, which only the facade used.
- Every module-level helper the facade called is still used by `PageParseResult`/`DoclingThreadedPdfParser`, per a per-symbol count.
- `docling_core`'s `PdfMetaData` import is now unused but was kept (D4).

**Native (commit 4).**
- `app/pybind_parse.cpp`:
  - The whole `pybind11::class_<docling::docling_parser>(m, "pdf_parser")` block is deleted, together with its `get_number_of_pages*` statics, `set_loglevel_with_label`, `get_page_decoder`, `get_meta_xml` and `get_table_of_contents` (old `:849-1095`).
  - So is the `#include <pybind/docling_parser.h>`.
  - The module functions `get_number_of_pages`, `get_number_of_pages_from_bytesio` and `set_loglevel` (1b.1) stay.
- `src/pybind/docling_parser.h` is deleted.
- `pdf_decoder<DOCUMENT>` (`document.h`, −213 lines):
  - Deleted: both `decode_document` overloads, the cached `decode_page` with its `do_thread_safe` branch, `has_page_decoder`, `get_page_decoder`, `unload_page`, `unload_pages`, `update_timings` (called only by the cached `decode_page`), the `page_decoders` map and its initialisers, `get_meta_xml`, `get_table_of_contents`, and `annots_field`, which only those two used.
  - The `json_annots` comment no longer names the deleted getters.
  - Kept: `get_thread_safe_page_buffer`, `make_thread_safe_page_decoder`, `ensure_page_content_present`, `get_annotations`, `get_structure`, `get_document_timings`, `with_qpdf`, the loaders and the timings.
- `docling_editor.h:1078`: a comment that contrasted the editor with `docling_parser::get_page_decoder` now states only the editor's own reason.

## 6. The C++ probes' port

Only `tests/cpp/test_memory_on_lines.cpp` and `tests/cpp/test_structure_concurrency.cpp` called the cache (D1). Both now use the threaded parser's per-page sequence from `docling_threaded_parser.h:61-87`: `make_thread_safe_page_decoder(page, config.keep_qpdf_warnings)`, then `decode_page(config)`.

- **`test_memory_on_lines`** (`measure`):
  - `config.do_thread_safe = false` and `document.decode_page(0, config)` became that sequence. It is followed by `create_word_cells`/`create_line_cells` when the config asks for them, as the old cached `decode_page` did, so `decode_work_s` covers the same steps.
  - The `if(not page)` check was removed. The old `decode_page` returned null only for an out-of-range page. The factory throws there instead (`qpdf_pages.at`), and `main` already reports exceptions.
  - `run_memory_on_lines.py` records the probe's settings in its run metadata. Its `"do_thread_safe": False` became `True` to match.
- **`structure_concurrency`:**
  - The main thread still decodes every page while eight reader threads call `get_structure()`, `get_annotations()` and `get_document_timings()`.
  - The page decode now copies each page out of the shared QPDF under the document mutex, where it used to decode directly from that QPDF. The probe therefore still exercises concurrent first reads against the code that touches the shared QPDF, which is the only code path left. Its comment says so.
  - The probe checks only char cells, so it does not build words or lines. The old cached call did, by default.
- **Result** (§3):
  - `structure_concurrency` passes 5 of 5 runs.
  - `test_memory_on_lines` reports the same shape content in both modes. RSS is slightly higher: the thread-safe decoder parses its own QPDF from the buffer (D2).

## 7. Deviations and judgment calls

- **D1 (two probes, not three).** §12.2 and E §4.2 name three C++ probes. Only two called the cache. The third, `tests/cpp/test_stream_state_lifetimes.cpp:132`, sets `config.do_thread_safe = false` on a config it hands straight to `pdf_decoder<STREAM>`. That decoder never reads the flag, before or after this step, so there was nothing to port and the line was left alone. The `do_thread_safe` field itself stays until 4a (§12.3). After this step no native code reads it, so `DecodeConfig.do_thread_safe` and `DecodePageConfig.do_thread_safe` are inert options.
- **D2 (probe measurement changes).** `test_memory_on_lines` now measures the thread-safe decode path, so its RSS after decode rose by 0.21 MB (`decode`) and 0.15 MB (`skip-shapes`) on the 2000-line fixture. Its decode times differ too. A comparison against a memory-probe run from before this step therefore compares two decode paths. The shape content is identical.
- **D3 (facade halves kept as threaded tests).** The acroform contract test and `test_repaired_resource_free_pages_are_accepted` keep their names and their threaded halves (§3.1). The acroform test's name, "…matches_threaded_parser", now reads as "the threaded parser meets the contract". It was not renamed, to keep its ID.
- **D4 (`PdfMetaData` import kept).** It became unused in `pdf_parser.py`, but the module already carries about 30 unused imports that act as re-exports, and F401 is ignored project-wide. Removing it could break a `from docling_parse.pdf_parser import PdfMetaData` elsewhere, and keeping it costs nothing. `typing.Tuple` was removed.
- **D5 (README heading).** "Sequential parsing" was renamed "Decode and content configs" rather than deleted, because its non-facade text (the config split and duplicate removal) has no other home in the README.
- **D6 (exit regex).** See §8.
- **D7 (process).** In commit 1, my deletion helper first dropped the two `@pytest.mark.parametrize` decorators of `test_repaired_resource_free_pages_are_accepted`: they belong to the function after a deleted one. The test-ID diff caught it before the suite ran. The decorators were restored and the commit is correct: the 6 IDs are present and pass.

## 8. Exit checks (§14 1b)

**Grep, as given:** `git grep -nP '\bDoclingPdfParser\b|(?<!pdfium\.)(?<!pypdfium2\.)\bPdfDocument\b|docling_parser\.h|visualize|\bpdf_parser\b(?!s)' -- . ':!docs/plans' ':!.plans/completed' ':!CHANGELOG.md'` gives **70 hits, none a facade symbol.** By class:

- **64: the module name `docling_parse.pdf_parser`** (the module that keeps `DoclingThreadedPdfParser`, the configs and the error types).
  - 43 imports or module references in 38 `tests/test_*.py` files, `tests/pdf_builder.py` (5), `scripts/benchmarking/*` (10), `scripts/inspect_rendering.py` (1) and `README.md:86` (the threaded example).
  - Among the 43: `tests/test_unit_pdf_editor.py:2483`, the module name as a string in a check of which modules the editor import loads, and `:2493`, `from docling_parse import pdf_parser`.
  - Docstrings in `docling_parse/_pdf_document.py:9` and `docling_parse/pdf_errors.py:4-5`, and the comment in `src/parse/qpdf/load_error.h:13`.
- **1: a local alias of that module:** `tests/test_unit_pdf_editor.py:2495`, `pdf_parser.PdfLoadError`.
- **2: pypdfium2 stub:** `tests/test_unit_performance_report.py:1248,1266`, a fake `pypdfium2.PdfDocument` class that the regex's lookbehinds cannot see.
- **3: English words, not `visualize.py`:** "visualizes" (`src/render/blend2d_renderer.h:102`) and "visualizer", meaning docling-core's (`tests/README.md:289`, `tests/test_regression_parse.py:151`).

**Adapted grep** (my change, so that a clean tree prints only the stub and the alias): `visualize` became `\bvisualize\b|visualisations/`, and `\bpdf_parser\b(?!s)` became `(?<!docling_parse\.)(?<!docling_parse/)(?<!import )\bpdf_parser\b(?!s)`. It prints exactly 3 lines, `test_unit_pdf_editor.py:2495` and `test_unit_performance_report.py:1248,1266`, all classified above.

The `(?<!import )` lookbehind would also hide the native import form, so I ran a second grep for it: `git grep -nP 'pdf_parsers\.pdf_parser\b|pdf_parsers import[^\n]*\bpdf_parser\b(?!s)|"pdf_parser"|\.pdf_parser\('` prints nothing. Of the deleted native cache symbols (`decode_document|has_page_decoder|get_page_decoder|unload_pages?|get_meta_xml|update_timings|docling_parser`), the only one left in `src app tests` is the timing-key string `"decode_document"` in `pdf_timings.h:542`. That is a different symbol, discussed in §9.

**The other exit items:**
- **Threaded regression against the unchanged truth:** `tests/test_regression_threaded_parse.py`, run verbosely at the end. Its parity gate `test_threaded_reference_documents_from_filenames` passed, and so did every test in the file. Both regression files together, run verbosely: 34 passed, 1 skipped (H2), 536 s (`pytest-regression-final.log`, §10).
- **The ported `test_regression_parse.py`:** passed, including the writer `test_reference_documents_from_filenames` in compare mode, which runs on `DoclingThreadedPdfParser` (1b.1). `test_annotations_match_groundtruth` skips with the H2 reason.
- **Dataset hashes:** unchanged (§3).
- **`has_tasks`/`get_task`:** still bound (`_threaded_pdf_parser.has_tasks/get_task` exist in the rebuilt module), and still used by `iterate_results` (`pdf_parser.py:1605-1606`). `tests/test_unit_threaded_cancellation.py` (6 tests) and the C++ `threaded_cancellation` pass.
- **Also kept:** `get_thread_safe_page_buffer` (`document.h`, still called by `make_thread_safe_page_decoder` and named in an editor comment), `make_thread_safe_page_decoder` (threaded parser, renderer, `run_scaling.cpp`), `USE_SYSTEM_DEPS` (`CMakeLists.txt` and 10 `cmake/extlib_*.cmake`), and every §12.3 item.
- **Build and ctest:** every configured target rebuilt, and ctest passes 9/9. `run_scaling.exe` smoke-runs.
- **The rebuilt extension** has no `pdf_parser` attribute. It still has `get_number_of_pages`, `get_number_of_pages_from_bytesio`, `set_loglevel` and `_threaded_pdf_parser`.

## 9. For the host or user (outside this step's scope, not changed)

- **README "Use the CLI" block** (`README.md`, under "Parallel parsing"). It documents `docling-parse -h` / `usage: docling-parse [-h] -p PDF`. That console script was `docling_parse.run:main`, whose entry point was removed from `pyproject.toml` in `eed5080` (upstream #86). No entry point exists, and this step did not create the block: it predates the facade work. A candidate for 2a's README pass.
- **Timing keys with no producer.** `TIMING_KEY_DECODE_DOCUMENT` (`"decode_document"`) and `TIMING_PREFIX_DECODE_PAGE` (`"decode_page "`) are still exported by `pdf_parsers` and imported by `pdf_parser.py`, and they sit in `pdf_timings.h`'s key hierarchy. The deleted cache was their only producer. They are part of the timing vocabulary, not of the facade, so they were left alone. A candidate for 4b (`Page::timings()`).
- **`do_thread_safe` is now inert** (D1). It is removed in 4a as planned (§12.3). Until then, setting it to `False` does nothing.
- **Memory-probe comparisons** across this step mix two decode paths (D2).

## 10. Not verified

- **Platforms:** Linux (GCC), Windows/MSVC, the wheel matrix, GitHub CI and the system-library build were not run. Only macOS arm64 with clang was tested.
- **Probes:** `structure_concurrency` was not run under ThreadSanitizer. Its header recommends TSan for a full audit; this step ran it plain only. `run_memory_on_lines.py` (the probe's batch driver) was linted but not run.
- **Benchmark scripts:** none touched, none run, except the `run_scaling.exe` smoke run.
- **Tooling:** `pre-commit run --all-files` was not run. `mypy` covered `docling_parse/pdf_parser.py` only.
- **Suite settings, as in 1a and 1b.1:** `DOCLING_PARSE_CJK_FALLBACK_FONT` unset, `-n 8` instead of CI's `-n 2`.
- **Logs**, under `/tmp/step1b2/`, outside the repo: `pytest-{baseline,c1,c2,c3,c4}.log`, `ctest-*.log`, `ids-{baseline,c1}.txt`, `manifest-{baseline,final}.txt`, `mem-{baseline,c4}-*.jsonl`, `grep-given-final.txt`, `pytest-regression-final.log`.
