# Step 2e fix-up (L41): report

- Scope: ledger L41, exactly its three items (L42: nothing else). Source: `review/step2e-external-review-validation.md`.
- Base: `1dded5d` on `main`. Commits as the configured user with sign-off; nothing pushed; `LEDGER.md` and
  `HOST-PROMPT.md` not edited.

## Commits

| Commit | Change |
|---|---|
| `43931be` fix(2e) | `src/parse/qpdf/outline_helper.h`: **(1)** the pre-scan no longer stops at `depth > 50`; it walks the depth-51 sibling list too and expands only when `depth <= 50`, as qpdf 11 does, so a `/Next` cycle among a depth-50 item's children is cut. **(2)** `return QPDFOutlineDocumentHelper(qpdf);` after the `#endif` (prvalue, guaranteed elision) instead of returning the named local by copy; the restore guard still runs after the helper is built. `tests/outline_fixtures.py`: `build_deep_outline_cycle()` (a 50-item `/First` chain, the depth-51 item's `/Next` pointing to itself). `tests/test_unit_pdf_editor_navigation.py`: `test_outline_cycle_below_the_depth_limit_is_read` (the editor reads 51 levels, the deepest is `depth 51`). |
| `19ac998` test(2e) | `tests/test_unit_damaged_pages.py`: the trailer skip applies only when `DOCLING_PDF_TEST_SYSTEM_QPDF == "11"` (L38's variable, set by the CentOS job's test step), so a bundled build fails instead of skipping. |

Diff stat (`1dded5d..19ac998`, excluding host docs): 4 files, +62/−13 (`outline_helper.h` +7/−12,
`outline_fixtures.py` +34, `test_unit_damaged_pages.py` +5/−1, `test_unit_pdf_editor_navigation.py` +10/−1).

## Verification (L40: only what proves the claims)

| Where | Command | Result |
|---|---|---|
| macOS, bundled qpdf 12.4.2 (incremental `BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`) | `pytest tests/test_unit_pdf_editor_navigation.py tests/test_unit_pdf_editor.py tests/test_unit_damaged_pages.py` | **124 passed** |
| same | `pytest tests/test_regression_parse.py -k "outline or table_of_contents"` | **7 passed** |
| arm64 `quay.io/centos/centos:stream10`, `--memory 8g`, system build (`USE_SYSTEM_DEPS=ON`, `ldd`: `/lib64/libqpdf.so.29`, qpdf-devel 11.8.0-5.el10), wheel installed, tests out of tree, `ulimit -v 6000000` | `DOCLING_PDF_TEST_SYSTEM_QPDF=11 pytest` on the same three unit files | **112 passed, 12 skipped** (all 12 "qpdf < 12 does not recover a file without a trailer"); the depth-51 test passes |
| same | `DOCLING_PDF_TEST_SYSTEM_QPDF=11 pytest tests/test_regression_parse.py -k "outline or table_of_contents"` | **7 passed** |
| same | `pytest tests/test_unit_damaged_pages.py`, variable **unset** | **12 failed, 5 passed**: the skips are gone |
| bite, same container | old header (`1dded5d`) put back, incremental wheel rebuild, `ulimit -v 4000000`, `pytest tests/test_unit_pdf_editor_navigation.py -k "depth_limit or cyclic_outline"` | the new test **fails** (`PdfEditError: std::bad_alloc`); the existing cyclic-outline test passes |
| macOS, once at the end | full `pytest tests/ -n 8 --dist loadfile` | **1292 passed, 2 failed, 15 skipped** (baseline 1291/2/15 plus the new test; the 2 failures are the known baseline pair, `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]` and `[after-sync-…]`) |
| same | `ctest` (fresh `/tmp/v2e/mac/build-final`, threaded/structure/memory-probe/Blend2D tests on) | **13/13** |
| same | no-Python `build-native` (the `checks.yml` configure and targets), `ctest` | **5/5** |
| same | `uv run pre-commit run --all-files` | **green** (rc 0) |

The container was removed afterwards (`docker ps -a` empty). Finding 2 is not covered by a test: it shows only with
copy elision disabled (the validation reproduced it with `-fno-elide-constructors`: segfault before, correct
destination after); with default flags GCC elides the copy, so no regular test can bite.

## Found, not fixed (L42)

- `src/parse/qpdf/outline_helper.h:51` / qpdf `QPDFOutlineObjectHelper.cc` (11.8 and 12.4.2): an outline whose
  parents all point `/First` at one shared chain grows quadratically (P×M kid helpers); a 380 KB file
  (P = M = 2000) took 2.1 GB RSS on bundled qpdf 12. Not introduced by 2e (already in L41 "Later (3b)").

## Not verified

x86_64; CI (Q16); MSVC (the qpdf < 12 branch is compiled only by the system-qpdf build); the CentOS job's other
steps and the two regressions in full (not touched by this fix-up).
