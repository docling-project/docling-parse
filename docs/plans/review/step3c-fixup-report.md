# Step 3c fix-up after the Codex external review

Review: `step3c-external-review-codex.md`; validation: `step3c-external-review-validation.md` (both findings
LEGITIMATE, introduced by 3c). macOS arm64.

| Commit | Content |
|---|---|
| `2374296` | validation |
| `f8e27b0` | `MANIFEST.in`: `recursive-include include *.h *.hpp`; `src/python/native.cpp`: `cell_table::close()` (base `close()` + `columns.reset()`), bound as `CellTable.close` and `__exit__`; regenerated `docling_pdf/_native.pyi` (two new entries); `tests/test_unit_native_conformance.py`: `test_closed_cell_table_releases_its_page[close,exit]` |

## Finding 1 (sdist headers)

- Before: the sdist (980 entries) has no `include/`; `uv build --wheel <sdist>` (isolated) fails after the
  externals build with `src/capi/docling_pdf.cpp:8:10: fatal error: 'docling_pdf.h' file not found`.
- After: the sdist has `include/docling_pdf.h` and `include/docling_pdf.hpp` (983 entries; the only
  difference). A wheel built from it in isolation succeeds (cp312, uv's default interpreter outside the tree);
  installed into a clean 3.12 venv, `docling_pdf._native` imports from site-packages and parses
  `tests/conformance/slice.pdf`.
- The local sdist and that wheel also carry the stale in-tree `*cpython-315*` binaries: B13, pre-existing,
  not addressed (the manifest line does not touch it).

## Finding 2 (closed `CellTable` retains its page)

- Probe (native heap in use, one 60 000-word page, everything but the closed table dropped):
  `t[0]; t.close()` and `t[0]; with t:` held **242.98 MB** before the fix, **1.80 MB** (the no-row baseline)
  after; a surviving `row = t[0]` still holds the page (242.98 MB) and reads `row.text`, as intended.
- New test: measures the heap growth of a closed, row-accessed table on a 2000-word page with a surviving row
  and without one; requires the second below a tenth of the first. **Bite:** on the pre-fix module both
  cases failed with `(14687984, 14687984)`. After the fix: pass. Uses `malloc_zone_statistics` (macOS) or
  `mallinfo2` (glibc >= 2.33), skips elsewhere (Windows, older glibc).

## Verification

- `_native` rebuilt (`cmake --build build --target install`); `tests/test_unit_native_conformance.py`:
  **60 passed** (58 + 2 new).
- `uv run pre-commit run --all-files`: green (ruff format reflowed the new test once).
- ctest not run: no CMake change. No full suite, no sanitizers: the ASan exit test's read path is unchanged.
- Scratch under `/tmp/dpdf3cfix` deleted.

## Not verified

- The test's glibc branch did not run here (no Linux run); it runs on Linux CI.
- CI not run (no push); plain `uv build` in `checks.yml` / `wheels.yml` should now pass the sdist-to-wheel step.
