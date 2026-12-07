# Step 5b Part B (5b.6): deletions and the final gate — implementation report

Work on `main` from `6216602` (Part A done, L180). Mac (Apple clang, the in-tree `.venv`, Python 3.15), scratch under
`/tmp/step5bB/`. No branches, no worktrees, nothing pushed. No Windows VM and no RHEL replay (L62 (3)):
**MSVC/RHEL not verified**. CI cannot run (Q16): the workflow edits are unrun.

## 1. Commits

Range `6216602..<report>`: 9 commits, each as the configured user with sign-off and the Co-Authored-By trailer,
staged by explicit path (`git rm` for each deleted file).

| Commit | Subject | Files |
|---|---|---|
| `fcfcec1` | refactor(5b.6): delete the pybind11 module and the legacy Python parser | 19, +16/−4474 |
| `0039f5b` | refactor(5b.6): drop do_thread_safe and the deprecated decode_config fields | 5, +1/−59 |
| `a6c3b42` | build(5b.6): drop docling-core, runtime pydantic and pybind11 from pyproject | 2, +5/−580 |
| `78259dc` | ci(5b.6): drop the pybind11 module from the workflows | 2, +6/−9 |
| `e289c30` | perf(5b.6): drop docling-core from the package lists; warm-up render (A-D7) | 5, +37/−9 |
| `5316e7a` | docs(5b.6): describe the native path where docs named the legacy parser | 6, +139/−178 |
| `e01c6fb` | test(5b.6): outline fixture docstring names the native Source | 1, +1/−2 |
| `fada198` | build(5b.6): keep jsonschema in the dev group for the schema tests | 2, +189/−0 |
| (this) | docs(5b.6): Part B report | 1 |

`git diff --shortstat 6216602 e01c6fb`: 40 files, +205/−5311.

Checkpoint checks (L40): each code commit got a build (`/tmp/step5bB/build-py`, installed in-tree) and its directly
affected tests, and `UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files` passed before it was made.
One slip: for `e289c30` the formatter hook reformatted `tests/test_unit_performance_runtime.py` and my command chain
committed anyway. I undid that commit (`git reset --soft HEAD~1`, local, nothing pushed), re-ran the hooks (all passed
on the reformatted file), re-ran the file (17 passed) and committed again. The commit in the range is the second one.

## 2. Deletions, each with its reason and approval

| Deleted | Reason | Approved by |
|---|---|---|
| `docling_pdf/pdf_parser.py` (1613 lines) | The legacy Python parser (`DoclingThreadedPdfParser`, `DecodeConfig`/`ContentConfig`/`ContentLevel`, pydantic models, `_to_*_from_decoder`, `segmented_page_from_decoder`). Its last callers moved in 5b.2–5b.5. | Plan §12.3 "5b" row; scoping §1.1, §6 item 6 |
| `app/pybind_parse.cpp` (1116) | The pybind11 module `pdf_parsers`: raw decoder and getter bindings, `DecodePageConfig` incl. deprecated setters, threaded parser/renderer bindings, `_export_*`. Replaced by `_native`; the two export visitors moved to `render_instructions_export.h` in 5b.1 (L158). | Plan §12.3; scoping §1.1; L158 |
| `src/pybind/edit_bindings.h`, `pdf_reader.h`, `pdf_writer.h`, `utils/pybind11_json.h` (4 files) | Only the module included them. | Plan §12.3 (`pybind11_json.h`, `pdf_reader.h`/`pdf_writer.h`); scoping §1.1 |
| CMake target `pdf_parsers` (`find_package(pybind11)`, `pybind11_add_module`, its install) | The module's build. `DOCLING_PDF_BUILD_PYTHON` stays (it gates nanobind and the C ABI install rules); only its description changed. | Scoping §1.2, §4 |
| `local_build.py`: `import pybind11`, `get_pybind11_cmake_args()` and its call, `-DPYBIND11_FINDPYTHON=ON` | pybind11 pieces of the build. The cross-compile path keeps its explicit FindPython hints. | Scoping §1.2, §5 (Windows) |
| `docling_pdf/pdf_editor.py`: the `pdf_parsers as _legacy` import and `PdfEditor.annotations` | The import served only `annotations`; the property was dropped by the user. `docs/editing.md`'s one sentence about it went with it. | L160 (Q47) |
| `tests/test_regression_native_export_equality.py` | The 5b.1 one-time corpus proof against the pybind11 output (0 differences); its subject is gone. | L169 |
| `tests/test_unit_pdf_editor.py::test_load_errors_are_the_parser_s_classes` | It asserted `pdf_parser.PdfLoadError is PdfLoadError`, the alias the deleted module re-exported; nothing is left to check. `pdf_errors.py` itself stays (scoping §1.1, §8). | L180; the module's deletion (plan §12.3) |
| `decode_config::do_thread_safe` (field, print), the forced `= true` in `docling_threaded_base.h`, and its callers (`app/run_scaling.cpp` ×2, `tests/cpp/test_stream_state_lifetimes.cpp`, `tests/cpp/run_memory_on_lines.py`'s probe metadata) | Dead: nothing read it. It was not in the JSON. The benchmarking scripts no longer set it (Part A ported them). Note: `run_memory_on_lines.py --baseline` compares the `probe` metadata, so a baseline written before this commit is refused as "not a controlled comparison"; a new baseline is needed. | L170 (Q53) |
| The five deprecated `decode_config` contraction fields (`enforce_same_font`, `horizontal_cell_tolerance`, `word_space_width_factor_for_merge`, `line_space_width_factor_for_merge`, `…_with_space`), their four `DEFAULT_*` constants, JSON keys and print rows; `run_scaling`'s setters and its five flags `--enforce-same-font`, `--horizontal-cell-tolerance`, `--word-space-factor`, `--line-space-factor`, `--line-space-factor-with-space` | Dead in the engine (scoping F3); `from_json` ignores unknown keys, so an old JSON with them still loads. `run_scaling` now refuses the five flags (`Option 'enforce-same-font' does not exist`); no script passes them. | Plan §12.3 (`config.h:40-47`); L62 (g); scoping §1.1, §6 item 6 |
| pybind11 in `[build-system] requires` and the `build` group; docling-core and pydantic from the runtime dependencies; ruff's `pep8-naming` `classmethod-decorators = ["pydantic.validator"]` | §3 below. | Plan §12.3, §14 "5b" exit (as amended by L141/L166 H1); scoping §1.2 |
| `uv.lock`: docling-core, pybind11 and 20 packages only docling-core pulled | `uv lock`: only removals, no version changed. | As above |
| CI: `pdf_parsers*.so` in the `ls` checks (`checks.yml`, `regression.yml`), `-DCMAKE_DISABLE_FIND_PACKAGE_pybind11=ON`, `pip install … pybind11` and the `pdf_parsers*.so` link check in the RHEL job, the RHEL job's run of the deleted `test_regression_threaded_parse.py` (and its comment) | Required by the deletions (a deleted file, a module that no longer exists). | Part A report §8; scoping §1.2, §5 |
| `docling-core` in the three package-version lists (`_performance_runtime.py` `PACKAGES`, `recover_performance_benchmarks.py:71`, `refresh_performance_benchmarks.sh:391`) and the two recovery-test fixtures mirroring them | The launcher's list calls `importlib.metadata.version`, which fails once docling-core is not installed. | Part A report §8 |

Kept on purpose: `release_native_memory_every_n_pages`, `maybe_release_native_memory`, `native_memory.h` (L170);
`run_scaling`'s 128-page release; the renderer engine and the parser/renderer split; the C ABI, SDK and Rust surface;
`pdf_errors.py`; `populate_json_objects`; `tests/constants.py`'s pin (L175); the three unused helpers (§7);
`setup.py` (it has no pybind11 piece: it runs `local_build.py` for `build_py`); `local_build.py`'s
`-DPYTHON_EXECUTABLE` (§6, P1).

## 3. Packaging

- Runtime `dependencies`: `pillow>=10.0.0,<14.0.0` only (Pillow stays required, L162). docling-core and pydantic left.
- `dev` group: `pydantic>=2.0.0`, with a comment naming `tests/groundtruth_page.py`'s link-uri comparison (L141, H1).
  docling-core is in no group.
- `[build-system] requires` and the `build` group: pybind11 removed; nanobind 3.1.0 stays.
- `dev` group, added after the full suite (`fada198`): `jsonschema>=4.0.0`. It came in through docling-core, and
  without it the nine `test_unit_pdf_editor.py::test_dictionary_schema_accepts_what_the_converter_accepts` cases
  skip (`pytest.importorskip`). They passed in the baseline. `uv lock` re-added jsonschema 4.26.0, attrs,
  jsonschema-specifications, referencing and rpds-py at the versions they had before. Net lock change of Part B:
  17 packages removed.
- ruff: the `[tool.ruff.lint.pep8-naming]` table (only `pydantic.validator`) removed.
- `uv.lock`: `uv lock` removed annotated-doc, attrs, defusedxml, doclang, docling-core, jsonref, jsonschema,
  jsonschema-specifications, latex2mathml, lxml, markdown-it-py, mdurl, pandas, pybind11, pydantic-settings,
  python-dotenv, referencing, rich, rpds-py, shellingham, typer, tzdata. No other change. None of them is imported by
  `docling_pdf`, `tests` or `scripts`.
- The in-tree `.venv` was synced to the new lock (`uv sync --frozen`): 22 packages uninstalled, the project rebuilt.

## 4. Docs

- `README.md`: nanobind badge instead of pybind11; "Decode and content configs" became "Page request options" (the
  native per-request options; `remove_duplicate_cells=False` instead of `DecodeConfig(do_remove_duplicate_cells=False)`);
  "Clipped text" names the native clip columns and `keep_clips=False`; v7→v8 gains the legacy-parser line and the
  `PdfEditor.annotations` line, and loses the `has_tasks`/page-error line (its parser is gone); v6→v7 kept as a
  four-line history (H5); "Parallel parsing" rewritten on `Parser` (run on two corpus PDFs: it works); the font note
  uses `set_log_level`.
- `tests/README.md`: no deleted test files, no `record_from_legacy_page`, `load_failure` → `load_failure_reason`, the
  renderer section names the eager render and `_native._page_render_export` instead of `get_image()`/`_export_*`.
- `docs/api/spec.md`: `:111` (the `pdf_errors` classes stay), `:228` (the RHEL loguru note in the past for
  `pdf_parsers`), `:1050` (`test_regression_native_parity.py` in the past tense). Other "as the legacy parser/editor"
  phrases describe where a behaviour came from and stay.
- `docs/editing.md`: the `annotations` sentence removed (L160).
- `scripts/benchmarking/README.md`: `run_scaling` vs the ported replay (memory release now differs), the materialize
  switches on docling-pdf, the replay's native tables, `elapsed_s`/`make_page_decoder_s` of docling-pdf rows (B58),
  page durations.
- `run_performance_report.py`'s method text and `docs/performance_benchmarks.md`'s workload paragraphs describe the
  native workloads (A-D4–A-D7): native word/line/character tables instead of docling-core models, no memory release in
  the replay, all loads before the run and the warm-up render in the comparison. No published number or result page
  changed; `update_performance_docs.py --check` passes (74 files, 4,615,579 bytes).
- Comments naming the module: `cmake/extlib_blend2d.cmake:88`, `src/resources.h:57`,
  `src/parse/pdf_decoders/page.h:41`, `src/parse/qpdf/load_error.h:13`, `scripts/check_no_blend2d_assertions.py:19`,
  `docling_pdf/pdf_errors.py`'s docstring, `local_build.py`'s two FindPython comments, `tests/outline_fixtures.py:9`.

## 5. A-D7 warm-up

`run_performance_benchmarking.py::_warm_up_render`: before the first measured docling-pdf render series of a process,
one untimed render of the first scheduled page on its own one-thread parser (outside `_Collector`'s clock), once per
process (the memory-mode worker is a fresh process per series, so it warms too, as the old renderer did at
construction). A document that fails is left to the measured run to report. Self-check
(`/tmp/step5bB/scripts/warmup_check.py`): first call builds one parser and takes 0.56 s, the second call builds none;
the same request renders. A 2-PDF render sample (`--mode render --threads 1,2 --scale 1 --3rd-party-backends none`)
ran clean. The replay is unchanged.

## 6. Gate

`git grep -n <term> -- docling_pdf/ tests/ scripts/ src/ app/ CMakeLists.txt setup.py pyproject.toml .github/`
at `e01c6fb`:

| Term | Hit | Explanation |
|---|---|---|
| `docling_core` | `tests/groundtruth_io.py:20` | docstring: the module is stdlib-only, "without pulling in docling_core" (absence) |
| | `tests/test_unit_pdf_editor.py:2621` | the heavy-module check: asserts `docling_core` is not imported |
| `pybind11` | `src/parse/page_items/render_instructions_export.h:9` | history note: the visitors moved here from the pybind11 module in 5b.1 |
| | `tests/test_unit_acroform_widgets.py:185` | history note: issue #391 "used to abort" on the pybind11 boundary |
| `pdf_parsers` | `tests/test_unit_pdf_compat.py:436` | string check that the name is absent (kept, scoping §4) |
| `pdf_parser` | `docling_pdf/_pdf_document.py:14` | docstring: "nothing imports `docling_pdf.pdf_parser`" (absence) |
| | `tests/test_unit_pdf_compat.py:436` | substring of `pdf_parsers` above |
| | 72 hits of `dpdf_parser_*` | C ABI names (`src/capi/docling_pdf.cpp`, `tests/c/c_consumer.c`, `tests/cpp/test_font_init_concurrency.cpp`, a CMake comment); substring only |
| `DoclingThreadedPdfParser` | none | (`tests/outline_fixtures.py:9` fixed in `e01c6fb`) |
| `pydantic` | `tests/groundtruth_page.py:43`, `:106` | the comparator's `AnyUrl` (L141), allowed |
| | `tests/test_unit_groundtruth_page.py:292` | comment in the comparator's test ("pydantic adds the /") |
| | `pyproject.toml:72-73` | the dev-group entry and its comment |
| | `tests/test_unit_pdf_editor.py:2614`, `:2621` | the heavy-module check (absence) |
| | `docling_pdf/_pdf_document.py:13` | docstring (absence) |

No import of `docling_core`, `pybind11`, `pdf_parsers` or `docling_pdf.pdf_parser` anywhere in the gated paths; the
only `pydantic` import is `tests/groundtruth_page.py:43`. Outside the gated paths: `.github/SECURITY.md:33` links
docling-core's security page (not a dependency); `docs/` keeps history notes (`docs/api/spec.md`, the frozen
`docs/performance_benchmarks/python-binding-gate.md`, the README's v7→v8 line, `docs/plans/`).

## 7. Results

All runs are on the final source tree. The only change after the suite is `fada198`, which touches `pyproject.toml`
and `uv.lock` (dev group). Its 9 tests were run after it.

**Clean build without pybind11** (`/tmp/step5bB/clean`, own externals, venv `/tmp/step5bB/venv-build` with
nanobind 3.1.0 and cmake, no pybind11 installed):
- configure and build pass. No line in `CMakeCache.txt` or the build log names pybind11. The only unused variable
  CMake reports is `RESOURCES_PREFIX_PATH`, which is not from this step.
- `ctest`: 14/14 passed.
- C conformance runner (`c_consumer`): 1021 rows, 0 failures. C++ runner (`sdk_conformance`): 1021 rows plus the
  closed-handle checks, 0 failures. The library exports 199 `_dpdf_` symbols.
- `cargo test` with Rust 1.100.1 against the clean library (`CARGO_TARGET_DIR=/tmp/step5bB/cargo-target`): 27 passed.
- bindgen drift check (bindgen 0.66.1 in `ubuntu:noble`, sources piped in through stdin, `--rm`): the output is
  byte-identical to the committed `bindings.rs` (`cmp`). No container is left.

**In-tree binaries:** `uv sync --frozen` uninstalled the 22 packages and rebuilt `docling_pdf/_native*.so` and
`libdocling_pdf.dylib` from the final tree. The import check passes without `DOCLING_PDF_RESOURCES`. `PdfEditor`
has no `annotations`, and `structure_tree` and `_native._page_render_export` are present. After `fada198` the five
jsonschema packages were installed at their locked versions, so the environment matches the lock again.

**Wheel** (`uv build -o /tmp/step5bB/dist`: sdist, then a wheel built from it in isolation; its log never names
pybind11):
- The wheel holds `_native` and `libdocling_pdf` and requires only `pillow<14,>=10`.
- In a fresh venv (`/tmp/step5bB/venv-wheel`), only docling-pdf and Pillow 13.0.0 are installed; `docling_core`,
  `pydantic` and `pybind11` cannot be imported.
- Parsing 6 pages (2859 words), a render and a `PdfEditor` open all work, and no heavy module gets loaded.
- `fada198` changes only the dev group, so the wheel's requirements stay the same.

**Full suite, run once** (`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest tests
-p no:cacheprovider -rfEs`, at `e01c6fb`): **2,377 passed / 2 failed / 13 skipped of 2,392** in 8 min 14 s, peak
resident 7.8 GB (`/usr/bin/time -l`).
- The 2 failures are the known launcher-cache cases,
  `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]` and
  `[after-sync-…]` (pre-existing, environment).
- B55 (`test_editor_construction_and_import_preserve_parser_logging`) passed in this run.
- The 13 skips:
  - 9 are `test_dictionary_schema_accepts_what_the_converter_accepts`, because jsonschema was gone. That is fixed in
    `fada198`, and the 9 pass now.
  - 1 is `test_regression_editor_parity.py:190` (an opt-in corpus run).
  - 1 is `test_unit_font_fallback.py:117` (no fixture).
  - 1 is `test_unit_pdf_output.py:109` (needs `setfacl`).
  - 1 is `test_unit_shared_resource_images.py:74` (needs `/proc`).
- With `fada198` applied, the expected result is 2,386 passed / 2 failed / 4 skipped.

**Against the baseline** (2,467 / 3 / 18 of 2,488 at `5d0261e`):
- Collected: −96 (2,488 → 2,392). Collection runs at `5d0261e`, `6216602` and now (`/tmp/step5bB/collect-*.txt`)
  give 2,488 → 2,395 → 2,392.
  - Part B removed 3: the two tests of the equality file (opt-in) and the alias test.
  - Earlier 5b steps removed 93:
    - G1: −30 (load_failure 6, render_worker_exit 1, threaded_cancellation 14, page_range 8, worker_containment 1).
    - G2: threaded_parse −15, threaded_render −18, regression_parse −11, groundtruth_page −2, embedded_fonts −2,
      native_parity −3. One case moved to editor_parity.
    - 5b.2: load_failure_reason −6, overprinted_text −8, page_count −2.
    - 5b.1: native_conformance +2 and equality +2.
- Failed: 3 → 2, because B55's timeout did not hit this run.
- Skipped: 18 → 13. The 9 jsonschema cases are new skips. The 14 skips that went are inferred from the counts
  (the baseline log has no skip list): 18 − 14 + 9 = 13. They are deleted opt-in and legacy-only cases, so the
  deleted 96 split into 82 passes and 14 skips.
- Passed: 2,467 → 2,377 = −90. Of that, −82 is deleted passes and −9 is the jsonschema cases moving to skipped;
  +1 is B55 passing.

**Correction (review fix-up, `step5b-external-review-validation.md` finding 2).** The totals above stand; their
attribution was wrong. 9 of the 14 skips that went are the clip cases that now run and pass (5b.2 M4), not deleted
tests. The −96 is net: 98 baseline tests deleted, 2 `test_unit_native_conformance.py` cases added (the 5b.1 equality
pair was added and removed again, net 0). So: skips −9 clip, −5 deleted (inferred), +9 jsonschema; passes −93
deleted, +9 clip, −9 jsonschema, +2 conformance, +1 B55.

**Pre-commit, run once on all files** (`UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files`, on the tree with
`fada198`): ruff-format, ruff, mypy, uv-lock and the locale number check all pass.

**Checkpoint checks** are in §1, and the gate is in §6, unchanged by `fada198`.

## 8. Out-of-scope proposals (L168; not done)

- **P1** `local_build.py`'s `-DPYTHON_EXECUTABLE`: no CMake code reads it after the module (CMake prints
  "Manually-specified variables were not used: PYTHON_EXECUTABLE"). Kept because `refresh_performance_benchmarks.sh:228`
  checks it in the CMake cache and `tests/test_unit_performance_report.py` models it. Drop it with that check, if wanted.
- **P2** `docling_editor::annotations()` (`src/engine/docling_editor.h:1231`) has no caller after `PdfEditor.annotations`
  went (L160); `pdf_decoder<DOCUMENT>::get_annotations()` is now used only by it and
  `tests/cpp/test_structure_concurrency.cpp`. Engine code that scoping §4 says not to touch; could go after v1.
- **P3** The three unused helpers stay as the user said (`pdf_builder.exponential_function`,
  `rendering_regression.row_ink_profile`/`column_ink_profile`).
- **P4** Stale comments in files I was told to leave: `app/run_scaling.cpp`'s "As the Python replay (Docling's
  setting), so both drivers release alike" (next to the 128-page release, L170); the replay script's
  "enforce_same_font=True (engine default)" (the field is gone; the replay stays as it is); `src/capi/docling_pdf.cpp:504`
  "(as app/pybind_parse.cpp)" (C ABI file, a history reference).

## 9. Candidate backlog items (L42)

- **Introduced (accepted, documented):** the native driver (`run_scaling`, 128-page release) and the ported replay (no
  release, B57) no longer run the same workload; new native and replay rows are not like-for-like. Written into
  `docs/performance_benchmarks.md` and the benchmarking README; relevant to the L46 investigation at 5c.
- **Introduced (accepted):** `tests/cpp/run_memory_on_lines.py --baseline` refuses a baseline written before `0039f5b`
  (the `probe` metadata lost `do_thread_safe`).
- **Pre-existing:** `MANIFEST.in`'s `recursive-include docling_pdf *.so *.pyd *.dll` packs whatever in-tree binaries
  exist into the sdist; the wheel build rebuilds them, but the sdist is not clean. For 5c's clean-sdist item.
- **Pre-existing:** the in-tree `build/` directory keeps stale pybind11 cache entries from before the deletion
  (harmless; a fresh configure has none, §7).
- **Pre-existing (environment):** the 2 `test_incremental_launcher_checks_cache_before_building` failures; B55's
  editor-logging timeout (§7).

## 10. Not verified

- MSVC (the `local_build.py` cross-compile path without `-DPYBIND11_FINDPYTHON=ON` is proven only at 5c's VM session,
  scoping §5) and RHEL 10 (`checks.yml`'s RHEL job): not run (L62 (3)).
- CI workflows: edited, not run (Q16).
- Rust on 1.75.0: not run (no C ABI change; 1.100.1 ran).
- No sanitizer run: no concurrency or memory claim is made (L40).

## 11. Remaining list

None for Part B. Open for the user or host: P1 and P2 (§8), whether `fada198` (jsonschema as a dev dependency)
stays, and the unverified platforms (§10).
