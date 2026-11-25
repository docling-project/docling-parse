# Step 1a (legacy removal): implementation report

- Scope: plan rev 3 §12.1 (delete/edit/keep list) and §14 "1a" (exit checks); ledger L4, L10 Q8, L11, L12, L13, step 0b items E1–E3.
- Base: `238dc17` on `main`. Result: `616512c..321e0b5` (5 commits), then this report as the last commit.
- Verdict: **done.** Every §12.1 item was applied. The §14 grep gate prints nothing. All remaining targets build from clean, and every test result matches the baseline exactly. One mechanical build fix was needed outside the §12.1 list (D1 below). Three stale references outside §12.1 were left alone and are reported for a host decision (H1–H3).

## 1. Environment

| Item | Value |
|---|---|
| Host | macOS 27.0.1, arm64, 16 logical CPUs |
| Compiler | Apple clang 21.0.0 (clang-2100.3.34.2) |
| CMake | 4.4.4 (from the uv environment) |
| Python | 3.15.0 (uv `.venv`, picked by `uv sync`) |
| pybind11 / pytest | 3.1.0 / 9.1.1 (from `uv.lock`) |
| Dependencies | bundled (`USE_SYSTEM_DEPS=OFF`, the default) |
| Regression corpus | HF `docling-project/regression-dataset-for-docling-parse` @ `7f1cfbf1e6a91d6cbc5683e74b4d2004cbda10d0` (pinned in `tests/constants.py`), 2.6 GB, downloaded once with `ensure_test_data_downloaded()` |

## 2. Build and test procedure

Where it comes from: `setup.py` (`build_py` runs `local_build.py`), `local_build.py` (CMake configure, then `cmake --build build --target=install`, which copies `pdf_parsers*.so` into `docling_parse/`), `CMakeLists.txt` (the optional native test targets), and `.github/workflows/checks.yml` / `regression.yml`. CI runs `pytest tests/test_unit_*.py`, the `threaded_cancellation` ctest, `uv build`, `scripts/tools/update_performance_docs.py --check` and `pytest tests/test_regression_*.py`.

1. **Python extension and default CMake targets (clean):**
   `rm -rf build externals docling_parse/*.so && BUILD_THREADS=14 uv sync --frozen --all-extras [--reinstall-package docling-parse]`.
   Incremental rebuild after each commit: `BUILD_THREADS=14 uv run --no-sync python local_build.py`.
2. **Every native target, including all optional C++ tests,** in a separate build tree:
   ```
   uv run --no-sync cmake -S . -B /tmp/step1a/build-cpp -DCMAKE_BUILD_TYPE=Release \
     -DDOCLING_PARSE_BUILD_THREADED_TESTS=ON -DDOCLING_PARSE_BUILD_STRUCTURE_TESTS=ON \
     -DDOCLING_PARSE_BUILD_MEMORY_PROBE=ON -DDOCLING_PARSE_BUILD_BLEND2D_TESTS=ON \
     -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=<venv python> -Dpybind11_DIR=<python -m pybind11 --cmakedir>
   uv run --no-sync cmake --build /tmp/step1a/build-cpp --parallel 14
   uv run --no-sync ctest --test-dir /tmp/step1a/build-cpp --no-tests=error --output-on-failure
   ```
3. **Full Python suite:** `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`. `--no-sync` keeps `uv run` from re-syncing or rebuilding the package. The rebuild is always explicit (step 1).
4. **Unit subset** (the CI `checks.yml` gate): `uv run --no-sync pytest tests/test_unit_*.py -q -n 8 -p no:cacheprovider`.
5. **CI doc check:** `uv run --no-sync python scripts/tools/update_performance_docs.py --check`.

Order for each commit: apply the change, stage it, run steps 1 (incremental), 2, 3 and 5, and commit only when everything matches the baseline. Commit 1 is the one exception (see D4).

## 3. Results: baseline vs final

Baseline = `238dc17` before any change, clean build. Final = `321e0b5` after deleting `build/`, `externals/`, the C++ build tree and `docling_parse/*.so` and building again from clean.

| Suite | Baseline | Final |
|---|---|---|
| Python build (`uv sync`, clean, includes externals) | OK, 7:06 wall. Targets: `parse.exe`, `parse_fonts.exe`, `render.exe`, `analyse.exe`, `run_scaling.exe`, `libparse.a`, `pdf_parsers` | OK, 5:44 wall. Targets: `run_scaling.exe`, `pdf_parsers` (`docling_pdf_core` is INTERFACE, so it produces no artifact) |
| C++ build, all options ON (clean) | OK, 418 s | OK, 350 s |
| ctest (9 tests: `stream_callback_regression`, `stream_state_lifetime_regression`, `clip_history_regression`, 5 × `blend2d_*`, `threaded_cancellation`) | 9/9 passed, 1.4 s | 9/9 passed, 1.5 s |
| `pytest tests/` (full) | 1308 passed, **2 failed**, 14 skipped, 585 s | 1308 passed, **2 failed**, 14 skipped, 569 s |
| of which `tests/test_unit_*.py` | 1176 passed, 2 failed, 14 skipped | 1176 passed, 2 failed, 14 skipped |
| of which non-unit (128 `test_regression_*` + 4 in the dataset's own `tests/data/tools/test_groundtruth_diff.py`) | 132 passed | 132 passed |
| `update_performance_docs.py --check` | OK, 70 files, 5,881,593 B | OK, 53 files, 3,750,797 B (the two deleted asset directories are gone) |
| `uv build --sdist` | not measured | 11 MB, no `tests/data/` entry (A13 works) |

The 14 skip reasons are identical in baseline and final (the sorted `SKIPPED` lines diff clean): docling-core without `PdfTextCell.clip_bbox`, Linux/Windows-only tests, and the font-fallback fixture.

**Baseline failures (pre-existing, environment-specific, not fixed):**
`tests/test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`. The launcher under test reports `Incompatible CMake cache: PYTHON_EXECUTABLE is '…/pytest-…'` instead of the diagnostic the test expects. It fails the same way at every commit and at the final state.

Per-commit runs: every commit gave the same numbers (1308/2/14 for pytest, 9/9 for ctest, perf docs OK). Logs are in `/tmp/step1a/` (not committed).

## 4. Commits

| Hash | Subject | Files |
|---|---|---|
| `616512c` | refactor(1a): delete legacy docs, benchmark assets, export_dclx and planned notes | D `docs/PDF32000_2008.pdf`, D `docs/legacy/` (7), D `docs/performance_benchmarks/amd_ryzen_7_9800x3d_8-core_processor_performance-dataset-bo767/` (10), D `docs/performance_benchmarks/apple_m3_max_performance-dataset-bo767_render/` (7), D `scripts/export_dclx.py`, D `.plans/planned/` (2), M `README.md` (`docs/legacy` link, was `:329`), M `docs/performance_benchmarks.md` (`docs/legacy` link, `:127`) |
| `edcbcc0` | refactor(1a): drop CLI apps, naive renderer, plib::parser and bitmap exporter | D `app/{parse,render,analyse,parse_fonts,page_images}.cpp`, D `src/render/naive_renderer.h` (same commit as `render.cpp`), D `src/parse/parser.h`, D `src/parse/utils/bitmap/bitmap_exporter.h`, M `src/render.h`, M `src/render/template_renderer.h` (`NAIVE` dropped, `BLEND2D` kept), M `src/parse.h`, M `app/run_scaling.cpp` (now includes `<cxxopts.hpp>`), M `CMakeLists.txt` (app targets except `run_scaling.exe`; commented `docling_parse` lines; `parse` STATIC → `docling_pdf_core` INTERFACE, linked by `pdf_parsers` and `threaded_cancellation`) |
| `183fde5` | refactor(1a): remove qpdf 10 compat shim, qpdf v10/v11 and pybind11 cmake, RHEL 9 CI | D `src/parse/qpdf/qpdf_compat.h`, M `stream_decoder.h`, `annots.h`, `stream_filters.h`, `page_font.h`, `page_xobject_image.h` (include dropped), M `pdf_decoders/stream.h` plus the files above (`to_shared_ptr(expr)` → `expr`: 13 sites, including the `page_font.h:1828` comment), D `cmake/extlib_qpdf_v10.cmake`, `cmake/extlib_qpdf_v11.cmake`, `cmake/extlib_pybind11.cmake`, M `CMakeLists.txt` (commented v11 include), D `.github/workflows/rhel.yml`, D `.github/scripts/build_rhel.sh`, M `.github/workflows/ci.yml` (`rhel-build` job) |
| `04ce2be` | refactor(1a): drop legacy sanitize_bbox, populate_range_mapping_legacy and get_document_timings bindings | M `src/parse/page_item_sanitators/cells.h` (declaration and doc comment, definition), M `src/parse/pdf_resources/page_font/cmap.h` (declaration `:84`, commented-out definition `:493`, commented call `:901`), M `app/pybind_parse.cpp` (3 bindings) |
| `321e0b5` | docs(1a): prune tests/data from sdist, drop stale tests/tools and parse.exe references | M `MANIFEST.in`, M `tests/README.md`, M `tests/constants.py`, M `tests/groundtruth_io.py`, M `tests/regression_page_selection.py`, M `README.md` (the `parse.exe` section `:341-360`; the build command stays) |

Every commit uses the configured identity, carries `Signed-off-by` for that identity only, and ends with the `Co-Authored-By` line. Nothing was pushed, and no branch or worktree was created.

## 5. Deviations from §12.1 and judgment calls

- **D1 (mechanical build fix, outside the list).** `src/parse.h` gains `#include <unordered_set>` in its std include block (`edcbcc0`). After `<cxxopts.hpp>` moved out of `parse.h`, `app/run_scaling.cpp` stopped compiling: `src/parse/utils/string.h:238,290,407,422` uses `std::unordered_set`, and only cxxopts had included it, indirectly. `pdf_parsers` still compiled because pybind11 headers include it. I put it in `parse.h` because the project's headers have no includes of their own and rely on that aggregator's std list. The commit message records this.
- **D2 (CMake detail of the INTERFACE target).** `docling_pdf_core` keeps the old target's `add_dependencies(... ${DEPENDENCIES})`, `target_include_directories(... INTERFACE ${DEPENDENCIES})` (verbatim) and `target_link_libraries(... INTERFACE ${DEPENDENCIES} ${LIB_LINK})`. `POSITION_INDEPENDENT_CODE` is dropped because it does not apply to an INTERFACE target with no sources. `add_dependencies` on an INTERFACE library needs CMake ≥ 3.19, while `cmake_minimum_required` says 3.12. The build dependency in `pyproject.toml` is `cmake>=3.27`, so this has no practical effect.
- **D3 (doc-edit extent).** "Stale `tests/tools/` references" is read as "delete the references" (E A12 offered delete or restore, and §12.1 files A12 under REMOVE-NOW). In `tests/README.md` the whole "Re-encoding without re-parsing" subsection goes (old `:213-237`, a superset of the listed `:220-235`), because its heading, intro and two-step advice only describe the deleted tool. The groundtruth-pruning paragraph (`:589-598`) keeps its first sentence, which is still true, and drops the tool sentence and code block. `:315` is rewritten to "Stdlib-only." and the `tools/` bullet (`:321-324`) is removed. In `tests/regression_page_selection.py` the "Generated by …; do not edit by hand" and "Re-run the script" sentences go.
- **D4 (process).** Commit 1 (`616512c`, docs and data only, no code) was committed before its verification run. The run that followed was green and matched the baseline exactly. From commit 2 on, every commit was verified on the staged tree first.
- **Grouping.** The two `docs/legacy` link removals are in commit 1 with the `docs/legacy/` deletion, not in the last commit as the suggested grouping had it. This avoids an intermediate commit with dangling links, which `update_performance_docs.py --check` and `test_unit_performance_docs.py` check. The cxxopts `NOTE` comment moved with the include into `run_scaling.cpp` ("json.hpp (included by parse.h) …"). The trailing blank line left in `parse.h` was trimmed.

## 6. Exit checks (§14 1a)

- **Grep gate.** The exact command from §14 (`git grep -nE '…' -- . ':!docs/plans' ':!.plans/completed' ':!CHANGELOG.md'`) at `321e0b5` gives **no output**, exit 1. At `238dc17` it matched 29 files, all in §12.1's delete/edit list.
- **Deleted paths gone.** `git ls-files -- <path> | wc -l` is 0 for each of: `app/{parse,render,analyse,parse_fonts,page_images}.cpp`, `src/render/naive_renderer.h`, `src/parse/parser.h`, `src/parse/utils/bitmap/bitmap_exporter.h`, `src/parse/qpdf/qpdf_compat.h`, `cmake/extlib_qpdf_v10.cmake`, `cmake/extlib_qpdf_v11.cmake`, `cmake/extlib_pybind11.cmake`, `.github/workflows/rhel.yml`, `.github/scripts/build_rhel.sh`, `docs/PDF32000_2008.pdf`, `docs/legacy`, both `docs/performance_benchmarks/{amd…,apple…}` directories, `scripts/export_dclx.py`, `.plans/planned`.
- **Keep.**
  - `get_thread_safe_page_buffer`: 3 hits in `src/parse/pdf_decoders/document.h` and 1 in `src/pybind/docling_editor.h`; `document.h` is unchanged since `238dc17`, and `make_thread_safe_page_decoder` (`:545`) still uses it.
  - `USE_SYSTEM_DEPS`: per-file counts in `CMakeLists.txt`, `local_build.py` and every remaining `cmake/extlib_*.cmake` match `238dc17`; the only difference is the deleted `extlib_qpdf_v11.cmake`. `git diff 238dc17 HEAD -- cmake/ local_build.py` shows only the three deleted files.
  - `run_scaling.exe`: still a target, builds, and `--help` runs.
- **All remaining targets build** from clean (see §3), and the tests match the baseline (see §3).

## 7. For the host or user (not changed, outside §12.1)

- **H1.** `tests/README.md:567` still says "`prune_groundtruth.py` matches on the `<pdf-name>.page_no_<n>` prefix". This stale reference to the deleted tool was not in the §12.1 list, and the gate misses it because it has no `tests/tools/` prefix. Suggested fix: drop that sentence.
- **H2.** `src/parse/pdf_resources/page_font/cmap.h:778-779` still has `// Legacy implementations:` and `//populate_range_mapping(begin, end, tgts, csr_range, _map);`, a commented call to a 5-argument overload that no longer exists. §12.1 listed only `:901`.
- **H3.** `tests/README.md:126` still describes the selection rule ("drawn from a generator seeded with the document name"), but the generator no longer exists in the repo, so `tests/regression_page_selection.py` is now maintained by hand (as `38bf252` already did). Restoring the tools or documenting the manual procedure is a separate decision (E A12).

## 8. Not verified

- System-library build (`USE_SYSTEM_DEPS=ON`, RHEL 10 / qpdf 11.8): not built. The `to_shared_ptr` unwrap relies on qpdf ≥ 11 returning `std::shared_ptr<Buffer>` (the shim's own passthrough comment says the same). The RHEL 10 job lands in step 2e (L12 D2).
- Linux (GCC) and Windows (MinGW amd64, MSVC arm64) builds, the wheel matrix, and GitHub CI: none were run. Only macOS arm64 with clang was tested.
- `pre-commit run --all-files`: not run, because it rewrites files. Instead `ruff check` and `ruff format --check` were run on the three edited Python files, and both pass. mypy was not run.
- `structure_concurrency` and `test_memory_on_lines` were built but not run. They are manual harnesses outside CI and ctest. `structure_concurrency` needs a tagged fixture PDF, and `dln-v1.pdf` returns 1, untagged, at baseline.
- The baseline's full suite was run with `-n 8 --dist loadfile`, not CI's `-n 2`, and without `DOCLING_PARSE_CJK_FALLBACK_FONT`. The same settings were used at every commit and at the final state.
