# Step 2d fix-up report

Scope: ledger L35 (from `step2d-external-review-validation.md`), on top of `d604575`. Verdict: **done on macOS arm64**. Windows, Linux and CI are not verified. This report replaces the §6 update of `step2d-implementation-report.md`, which is left unchanged. Where that report's §6 says the Type-4 parser rejects `0x10`/`inf`/`nan`, it now holds on every platform. Out-of-range reals now give the `atof` values again instead of throwing.

## Commits

Every commit is `git commit -s` as the configured user with the `Co-Authored-By` trailer, and none was pushed.

| Commit | Content |
| --- | --- |
| `37888bb` fix(locale): convert reals with strtod_l in the C locale, keep out-of-range values | L35 (1) and (2) |
| `64dc085` fix(locale): make the Windows numeric locale guard exception-safe | L35 (4) |
| `04c9e83` build(lint): allow whitespace around the method name in the locale lint | L35 (3) |
| this report | L35 (5) |

Code diff `d604575..04c9e83`: 3 files, +91/−23 (`.pre-commit-config.yaml` 2, `src/parse/utils/numeric.h` 51, `tests/cpp/test_locale.cpp` 61).

## Changes

- **`locale_safe_stod`** (`numeric.h`) now converts with `strtod_l` in a static `newlocale(LC_NUMERIC_MASK, "C", 0)` locale, or with `_strtod_l` and `_create_locale(LC_NUMERIC, "C")` on Windows. It returns what that conversion gives (±HUGE_VAL, a subnormal or ±0) and never throws on `ERANGE`. It throws `std::invalid_argument` when nothing converts or when the token contains `x`/`X`/`n`/`N`. If the locale cannot be created, it throws a `std::runtime_error` naming the failed call instead of passing a null locale. `consumed` comes from `end`, and the Type-4 parser's full-token check is unchanged. `<sstream>`/`<locale>` were replaced by `<cstdlib>`. All callers catch `std::exception` or let it propagate to the page error, so the narrower throw set needs no caller change.
- **Windows guard**: the constructor copies the current `LC_NUMERIC` name first, then switches to per-thread mode and sets `"C"`. `previous_mode` defaults to `-1`. The code is uncompiled until 2e.
- **Lint**: `(\.|->)\s*(names)\s*\(`. Checked with Python `re` against the hook's `files`/`exclude`: it hits `x.getNumericValue ()`, `x. getNumericValue()`, `p-> getRect ()` and `std::stod (s)`, and does not hit `x.getNumericValueX()`. **0 hits over the 124 matched tracked files.** `--multiline` was skipped, as the validation recommends.
- **Test**: the generated PDF's page 1 gains an unused tiling pattern (object 11, `/Pattern << /P1 11 0 R >>`) with `/XStep` = 310 nines `.0`, `/YStep` = the subnormal `0.`+323 zeros+`5` and a `/Matrix` e-component = `-0.`+400 zeros+`1`. The `require(result.success, …)` catches a lost page under both locales. `check_locale_safe_stod()` runs on the unguarded main thread right after the comma locale is chosen. It checks:
  - ordinary reals: `72.5`, `-0.25`, `1e3`;
  - `1.5abc` with consumed = 3;
  - overflow → +inf, negative overflow → −inf;
  - subnormal in (0, 1e-300);
  - underflow → 0 with the sign bit set;
  - throws for `""`, `abc`, `0x10`, `0X10`, `inf`, `-INF`, `nan`, `NaN`.

## Bite check

Script `/tmp/step2df/bite.sh`: a no-Python build (`-DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON`, Release) of `git archive d604575`, target `locale_numeric`, `DOCLING_PDF_RESOURCES` set.

| Variant | Result |
| --- | --- |
| old test, old `numeric.h` | pass (`ok under de_DE.UTF-8`) |
| new test, old `numeric.h` | **fail** rc=1: `page 0: … locale_safe_stod: no valid conversion for "-0.000…"` (already in the C-locale reference parse) |
| new test without the direct checks (pattern only), old `numeric.h` | **fail**, same |
| new test without the pattern (direct checks only), old `numeric.h` | **fail**: `locale_safe_stod threw: … "1.5abc"` (libc++'s `num_get` swallows the hex letters) |
| same, also without the `1.5abc` line, old `numeric.h` | **fail**: `locale_safe_stod threw: … "999…"` (overflow) |
| same, new `numeric.h` | pass |
| new test, new `numeric.h` | pass |

Result: 4 failing variants out of 4 with the old helper, and 3 of 3 passing with the fix.

## Commands and results

| Check | Expected | Result |
| --- | --- | --- |
| `pre-commit run --all-files` at each of the three code commits | green | green ×3 |
| `/tmp/step2df/check.sh final`: clean `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf` | ok | ok |
| Fresh CMake build `/tmp/step2df/build-final` (2c flags: threaded, structure, memory-probe, Blend2D tests on), `ctest --no-tests=error --output-on-failure` | 13/13 | **13/13** |
| `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs` | 1290 / 2 / 15 | **1290 passed, 2 failed, 15 skipped** (564 s). The FAILED/SKIPPED lines are identical to 2d's (`diff` empty): the 2 `test_unit_performance_report::test_incremental_launcher_checks_cache_before_building` cases |
| `uv run --no-sync pre-commit run --all-files` (final tree) | green | **green** |
| `/tmp/step2df/native.sh 04c9e83`: `git archive`, no Python on `PATH`, `-DDOCLING_PDF_BUILD_PYTHON=OFF` + `CMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}`, the `checks.yml` targets + `locale_numeric` | 5/5 | **5/5**, 0 libpython links |
| Corpus: `locale_numeric` from the no-Python build over `tests/data/{regression,cases,forms}/*.pdf`, C vs `de_DE.UTF-8` | 0 differ | **486 files, 0 differ** (`ok under de_DE.UTF-8`, 200 s) |

The full checks ran on the final tree only. The two intermediate code commits compile to the same macOS objects: `64dc085` changes only the `_WIN32` branch, and `04c9e83` changes only the lint. Each of them passed pre-commit.

## Deviations

- L35 (5) was done as this separate report, not as an edit to the implementation report's §6. The brief allowed either, and the last commit had to be this file.
- The validator's "unused-pattern page" is one resource entry on the existing page 1 plus one object, as `step2d-external-review-validation.md` specifies. The editor part of the test needs exactly 2 pages, so no third page was added. All three out-of-range values sit in the one pattern.
- The direct checks also cover `1.5abc`/consumed and negative overflow, which were not in the list. They are cheap, and the first one turned out to bite on libc++ by itself.

## Not verified

- Windows: `_strtod_l`/`_create_locale` and the reordered guard are uncompiled until 2e.
- Linux/glibc `strtod_l`. The validator compiled the candidate on GCC 14 / CentOS Stream 10; it was not rebuilt here.
- CI (no push).
- The one read-only Codex check that L35 schedules after the full checks. That is the host's step and was not run here.
