# Step 2d second fix-up report

Scope: ledger L36, on top of `6224622`. Verdict: **done on macOS arm64**. The helper's direct checks also ran on glibc 2.39. Windows, a full Linux build and CI are not verified.

## Commits

Each commit is `git commit -s` as the configured user, with the `Co-Authored-By` trailer. Nothing was pushed.

| Commit | Content |
| --- | --- |
| `d7fc98d` docs(2d): validate the Codex fix-up review | `step2d-fixup-external-review-validation.md`: P2 legitimate and reproduced; fix (a) chosen |
| `d091b41` fix(locale): reject hex, inf and nan only in the converted prefix | the fix and its regression |
| this report | |

Diff `6224622..d091b41`: 3 files, +98/−5. The code part is 2 files, +32/−5 (`src/parse/utils/numeric.h` 10, `tests/cpp/test_locale.cpp` 27).

## Changes

- **`locale_safe_stod`**: `length = end - str.c_str()`. The helper throws when `length == 0 or str.find_first_of("xXnN") < length`, and `consumed` is set to `length`. Text after the converted number is ignored again, as it was before L35. Hex, `inf` and `nan` always put one of the four letters inside the converted prefix, so they stay rejected; the validation document gives the reasoning. No caller changes.
- **Test**: `check_locale_safe_stod()` now also rejects `0X1p3`, `INF`, `infinity` and `NaN(123)`, and it checks `1%note` → 1 (consumed 1), `1%x` → 1 (1) and `0.6%N` → 0.6 (3). The new `check_type3_comment()` runs first, in the C locale, so it also runs where no comma locale is installed. It parses the Type 3 bounds fixture (identity `/FontMatrix`) with the CharProc `0 -0.2 0.6 1%note re f`, and requires one cell at `[50, 30, 110, 130]`.
- **Correction to `step2d-fixup-report.md`**: its sentence "the narrower throw set needs no caller change" was wrong for whitespace-tokenized callers (`page_font.h:3503`, `:3543`, `:3567`, `:3654`). This fix handles those callers in the helper, so the statement holds again. That report is left unchanged.

## Validation (phase 1)

Details are in `step2d-fixup-external-review-validation.md`. Comment CharProc, characters extracted:

| Helper | none | `%note` | `%abc` | `%x` | `%X` | `%N` |
| --- | --- | --- | --- | --- | --- | --- |
| `d604575` | 1 | 1 | 1 | 1 | 1 | 1 |
| `f134e79` | 1 | **0** | 1 | **0** | **0** | **0** |
| fix | 1 | 1 | 1 | 1 | 1 | 1 |

The `d604575` `%x` and `%X` runs shared one output file on the case-insensitive disk, so they were not checked separately.

Direct helper checks gave 7 problems at `f134e79` and 0 with the fix, on macOS libc++ and on GCC 14.4.1 / glibc 2.39 (CentOS Stream 10 arm64 container). `10/Name` and `0x` also threw at `f134e79`, so trailing text other than comments was affected too.

## Bite check

Scratch no-Python build (`/tmp/step2df/native/src`, `git archive 04c9e83`), target `locale_numeric`:

| Variant | Result |
| --- | --- |
| old test, `f134e79` helper | pass |
| new test, `f134e79` helper | **fail** rc=1: `the Type 3 glyph after a comment: []` |
| new test without `check_type3_comment()` (direct checks only), `f134e79` helper | **fail** rc=1: `locale_safe_stod threw: … "1%note"` |
| direct checks only, fix | pass |
| new test, fix | pass |

Both new parts fail with the old helper (2 of 2), and both pass with the fix (2 of 2).

## Commands and results

Scripts: `/tmp/step2df2/{all,check,native}.sh`, adapted from fix-up 1's. Log: `/tmp/step2df2/all.log`.

| Check | Expected | Result |
| --- | --- | --- |
| `pre-commit run --files numeric.h test_locale.cpp` before `d091b41` | green | green |
| Clean `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf` | ok | ok |
| Fresh CMake build `/tmp/step2df2/build-final` (threaded, structure, memory-probe and Blend2D tests on), `ctest --no-tests=error --output-on-failure` | 13/13 | **13/13** |
| `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs` | 1290 / 2 / 15 | **1290 passed, 2 failed, 15 skipped** (563 s). The FAILED/SKIPPED lines are identical to fix-up 1's (`diff` empty): the 2 `test_unit_performance_report::test_incremental_launcher_checks_cache_before_building` cases |
| `uv run --no-sync pre-commit run --all-files` | green | **green** |
| `native.sh d091b41`: `git archive`, no Python on `PATH`, `-DDOCLING_PDF_BUILD_PYTHON=OFF` and Python/pybind11 discovery disabled | 5/5 | **5/5**, 0 libpython links |
| Corpus: native `locale_numeric` over `tests/data/{regression,cases,forms}/*.pdf`, C vs `de_DE.UTF-8` | 0 differ | **486 files, 0 differ** (199 s) |

The full checks ran on `d091b41`. `d7fc98d` is documentation only.

## Not verified

- Windows: `_strtod_l` follows the same C-locale grammar, but it was not compiled or run (2e).
- A full Linux build of the parser: only the helper's direct checks ran on glibc.
- CI (no push). The read-only Codex check that L36 schedules is the host's step and was not run here.
