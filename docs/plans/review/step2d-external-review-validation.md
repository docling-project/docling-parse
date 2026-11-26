# Step 2d external review: validation

Validates `step2d-external-review-codex.md` (Codex, REQUEST CHANGES) against the code at `8535cd3` (diff `629e58f..8535cd3`). Scope: ledger L33, plan §13.3, §14 2d; HOST-PROMPT rule 7. Every experiment ran in scratch trees under `/tmp/v2d/` (`git archive` of `629e58f` = **old**, `8535cd3` = **new**, new + candidate fix = **fix**). They were compiled with the flags and libraries of the implementer's no-Python build (`/tmp/step2d/bite/src/build`, QPDF 12.4.2, Apple clang/libc++). The libstdc++ checks ran in `quay.io/centos/centos:stream10` with GCC 14.4. Nothing in git was changed except this file.

| # | Finding | Classification | Recommendation |
| --- | --- | --- | --- |
| 1 | out-of-range reals fail the page | **LEGITIMATE** (a 2d regression at the routed sites, and the same problem at older sites) | **fix now**, in `locale_safe_stod` |
| 2 | lint bypassed by whitespace | **LEGITIMATE-MINOR** (the `\s*` tweak is enough; `--multiline` is over-cautious) | fix now (regex only) |
| 3 | Windows constructor not exception-safe | **LEGITIMATE-MINOR** (practically unreachable) | fix now in the same header edit (reorder 3 lines); otherwise 2e |

## Finding 1: numeric conversion can fail an otherwise readable page

**Claim confirmed on a crafted PDF, old vs new.** The test PDF has one text page ("Hello world") and an **unused** tiling pattern in `/Resources`, with `/XStep` set to the value in the first column. Driver: `/tmp/v2d/work/driver.cpp`, which runs `docling_threaded_parser` on the file and prints, per page, `success` and whether "Hello" was extracted.

| `/XStep` | old (`629e58f`) | new (`8535cd3`) | fix |
| --- | --- | --- | --- |
| `10.0` | success, text | success, text | success, text |
| `9`×310 `.0` (overflow) | success, text | **success=0** `locale_safe_stod: no valid conversion for "999…"` | success, text |
| `0.` 323 zeros `5` (subnormal) | success, text | **success=0** (same error) | success, text |
| `-0.` 400 zeros `1` (underflow to −0) | success, text | **success=0** (same error) | success, text |

The fix column was the same under `LC_ALL=de_DE.UTF-8`.

- **Cause.** The site is `src/parse/pdf_resources/page_pattern.h:182`. It used QPDF's `getNumericValue()`, which is `atof()`, and that returns ±HUGE_VAL, the subnormal or ±0 without failing. 2d routed it through `locale_safe_numeric_value` → `locale_safe_stod`. That function reads an `istringstream` and throws whenever `failbit` is set (`src/parse/utils/numeric.h:60`). `num_get` sets `failbit` on range errors. The same applies to every routed `getNumericValue()` site of 2d: the pattern, shading, function, image `/Decode`, Type3 `/FontMatrix` and the editor sites. In the editor's object JSON, the error becomes a `pdf_edit_error` instead of a value.
- **Older sites have the same problem.** The 46 sites that already used the helper before 2d behave the same way. Example: a page whose `/MediaBox` llx is the subnormal above (`page_dimension.h:288`) fails on **old** and new, and parses on **fix**. The two `std::stod` sites that 2d routed (`base_font.h:422-425`, `pdf_function.h:734`) threw `out_of_range` before 2d as well, so they did not regress.
- **The behaviour depends on the platform.** Codex did not note this. `/tmp/v2d/work/num.cpp` reads each value with a classic-imbued stream:

| input | libc++ (macOS) | libstdc++ (GCC 14, RHEL 10) | `atof` / `strtod_l` "C" |
| --- | --- | --- | --- |
| overflow | fail, `inf` | fail, `DBL_MAX` | `inf` |
| subnormal | **fail** | ok, 4.94e-324 | 4.94e-324 |
| −underflow | **fail** | ok, −0 | −0 |
| `0x10` | **ok, 16, all 4 chars consumed** | ok, 0, 1 char consumed | 16 |
| `inf` | fail | fail | inf |

So on Linux, underflow does not fail the page and overflow does. On macOS both fail. The report's statement that the Type-4 parser "rejects `0x10`" holds only on libstdc++: on libc++ the stream reads the whole token as 16, so the full-token check passes. Neither the report nor the review caught this.

**Minimal safe behaviour.** Return what `strtod` returns in the C locale, i.e. what `atof` returned before 2d: ±HUGE_VAL, the subnormal or ±0, with no throw on `ERANGE`. Throw only when nothing converts. This must apply in **`locale_safe_stod` itself** (`numeric.h:52`). That one change covers every caller: `locale_safe_numeric_value`, the rectangle and matrix helpers, the stream decoder, the fonts and the Type-4 parser. There is no need for per-resource rejection or clamping. Pre-2d `atof` did not clamp, and downstream code already received these values. Candidate, as tested in `/tmp/v2d/fix`:

```cpp
inline double locale_safe_stod(const std::string& str, std::size_t* consumed = nullptr)
{
  // strtod in the C locale: out-of-range values give what atof gives there
  // (+-HUGE_VAL, a subnormal or +-0) instead of failing the page
#if defined(_WIN32)
  static const _locale_t c_locale = _create_locale(LC_NUMERIC, "C");
  char* end = nullptr;
  const double value = _strtod_l(str.c_str(), &end, c_locale);
#else
  static const locale_t c_locale = newlocale(LC_NUMERIC_MASK, "C", static_cast<locale_t>(0));
  char* end = nullptr;
  const double value = strtod_l(str.c_str(), &end, c_locale);
#endif
  // hex, inf and nan are not PDF numbers
  if (end == str.c_str() or str.find_first_of("xXnN") != std::string::npos)
    {
      throw std::invalid_argument("locale_safe_stod: no valid conversion for \"" + str + "\"");
    }
  if (consumed != nullptr)
    {
      *consumed = static_cast<std::size_t>(end - str.c_str());
    }
  return value;
}
```

It also needs `#include <cstdlib>`; `<sstream>` and `<locale>` are then unused by the helper. The `xXnN` line is needed. Without it, `strtod` would let the Type-4 parser accept `0x10`, `inf` and `nan` on every platform, and `inf`/`nan` literals would feed NaNs into function evaluation. With it, the rejection described in the report holds uniformly. `strtod_l` is declared on macOS by the `<xlocale.h>` include the header already has, and on glibc under g++'s default `_GNU_SOURCE`: the experiment compiled and ran on both. The wheel matrix skips musllinux (`wheels.yml:114,168,225`). The Windows branch is compiled first in 2e, like the guard.

Verification of the candidate:
- The crafted PDFs above all parse in the C and `de_DE` locales.
- `tests/cpp/test_locale.cpp` built against the fix tree passes: `ok under de_DE.UTF-8`, rc 0.
- `num.cpp` gives identical values on libc++ and libstdc++.

Not run with the fix: the full pytest suite, ctest, and the corpus. They belong to the fix round.

**Tests to add (small).**
- Add the unused pattern with a 310-digit `/XStep` to the generated PDF of `tests/cpp/test_locale.cpp`. Its `require(result.success, …)` then catches the page loss under both locales. That is one resource entry and one object.
- Add a few direct `locale_safe_stod` asserts in the same test, on the main thread while the process `LC_NUMERIC` is the comma locale (no guard is active there): `"72.5"` → 72.5, the overflow → `inf`, the subnormal > 0, the underflow → −0 with the sign bit set, and `"abc"`, `"0x10"`, `"inf"` throwing. The `72.5` assert also closes the gap the report admits ("routing alone is not bitten") for the helper itself.

## Finding 2: ordinary whitespace bypasses the lint

Confirmed, with the regex from `.pre-commit-config.yaml:45` run through Python `re`, which is what pygrep uses:

| text | current | with `(\.\|->)\s*(names)\s*\(` per line | same, `--multiline` |
| --- | --- | --- | --- |
| `x.getNumericValue()` | hit | hit | hit |
| `x.getNumericValue ()` | **miss** | hit | hit |
| `x. getNumericValue()` | **miss** | hit | hit |
| `x` ⏎ `.getNumericValue()` | hit | hit | hit |
| `x.getNumericValue` ⏎ `()` | miss | miss | hit |
| `std::stod (s)` | hit | hit | hit |

The tweaked regex finds **0 hits** in the current tree, run over the same file set. The member-call-with-space style occurs on 3 lines in `src/`, so the bypass is plausible. A call wrapped before `.member(` is already caught. Only a line break between the name and `(` needs `--multiline`, which is unrealistic. **Fix now: insert the two `\s*`. Skip `--multiline`** (over-cautious). Comments and integer `sscanf` matches are known limits of a grep lint, as Codex says. No action.

## Finding 3: the Windows construction is not exception-safe

Confirmed by reading `numeric.h:154-160`. The member initializer switches the thread to per-thread mode (`:155`) before `previous = …` (`:158`) assigns a `std::string`. If that allocation throws, the destructor does not run and the thread stays in per-thread mode. Its `LC_NUMERIC` is still unchanged at that point, because `setlocale` has not run. The window is real but practically unreachable: it takes a `bad_alloc` on a locale name of about 20 bytes. Fix: copy first, then switch, and initialise `int previous_mode = -1;` at the member:

```cpp
c_numeric_locale_scope()
{
  const char* current = std::setlocale(LC_NUMERIC, nullptr);
  previous = current == nullptr ? "C" : current;
  previous_mode = _configthreadlocale(_ENABLE_PER_THREAD_LOCALE);
  std::setlocale(LC_NUMERIC, "C");
}
```

Reading the locale before the switch gives the same name, because the per-thread copy starts from the global locale. **Fix now if the Finding 1 commit edits `numeric.h` anyway**: it costs nothing, and 2e compiles it either way. Otherwise it can wait for 2e, where this branch is compiled first. Either way it is uncompiled until 2e.

## Reviewer notes

- **Inventory, output side, POSIX guard, release version.** Spot-checked, agreed. `duplocale`/`newlocale` ownership and the restore are correct, including the failure paths.
- **Guard not at the parser's caller-thread entries.** Agreed that this is no defect. Within the parser and engine, the QPDF helpers that parse reals internally (`fixCopiedAnnotations`, `QPDFFormFieldObjectHelper`) run in the page decoder, which runs on guarded workers (`document.h:421-422`, `page.h:1563`), or in editor methods inside `guarded()` (`docling_editor.h:1321,1446,1660`, reached from `duplicate_page`/`append_pages`/the overlay path, which all wrap in `guarded`). L33 makes the guard conditional on a demonstrated need, so this is a recorded deviation from the §13.3 text, for the host to note in the ledger. It is not a user decision. 3b installs the guard at the C ABI entries.
- **"Routing alone untested."** Should be addressed by the direct asserts in Finding 1 (one line); no separate finding.
- **Missed by both sides:** the stream-based helper behaves differently on libc++ and libstdc++ (underflow, `0x10`; table in Finding 1). The `strtod_l` fix removes the difference.

## Changes to apply now (one fix commit, then the usual checks)

1. `src/parse/utils/numeric.h`: switch `locale_safe_stod` to C-locale `strtod_l`/`_strtod_l` as above: no throw on range, throw on no conversion or on `x`/`n`, `consumed` taken from `end`.
2. `tests/cpp/test_locale.cpp`: add the unused-pattern object with the overflow `/XStep` to the generated PDF. Add the direct `locale_safe_stod` asserts under the comma locale on the unguarded main thread.
3. `.pre-commit-config.yaml:45`: change `(\.|->)(names)\(` to `(\.|->)\s*(names)\s*\(`.
4. `numeric.h` Windows constructor: reorder as in Finding 3.
5. `step2d-implementation-report.md` §6: update the deviation note. Out-of-range reals give the `atof` values again. `0x10`/`inf`/`nan` are rejected on every platform; before the fix, libc++ accepted `0x10`.

Checks: pytest, ctest including the no-Python build, pre-commit, and the `de_DE` corpus. Bite check: with the old `locale_safe_stod`, the new test must fail.

## Decisions for the user

None. Every item is a correctness fix within L33, or host scope.

Not checked: Windows compile of either Windows branch (2e), the full suite with the fix, and renderer output under a comma locale. Risk: `newlocale` returning null (ENOMEM at first use) would be undefined behaviour in glibc `strtod_l`. This is accepted as an out-of-memory crash path.
