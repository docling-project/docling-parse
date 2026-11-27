Verdict: **REQUEST CHANGES**

1. **P2 — Whole-string rejection drops valid Type 3 text.**  
   `src/parse/utils/numeric.h:72`; affected caller: `src/parse/pdf_resources/page_font.h:3654`.

   The Type 3 analyzers split on whitespace, so a number immediately followed by a legal PDF comment reaches the helper as `1%note`. The old helper converted the numeric prefix; the new whole-string check finds `n` and throws. The vector analyzer catches that exception and substitutes zero.

   **Evidence:** using the existing Type 3 bounds fixture with identity `/FontMatrix`, this CharProc extracts one character with a 60 × 100 box through the existing pre-fix extension:

   ```text
   1 0 -10 -10 10 10 d1
   0 -0.2 0.6 1%note
   re f
   ```

   Through the current extension, it extracts **zero characters**. Removing the comment or changing it to `%abc` restores the character. `%x`, `%N` and `%X` also reproduce the loss. The inline-image matrix caller at `page_font.h:3503` has the same tokenization exposure.

   **Fix:** make the Type 3 analyzers separate PDF comments from numeric operands before calling the helper, preserving L35’s whole-input rejection rule and inline-image bytes. Add a regression asserting unchanged character bounds with the comment present. Amend `docs/plans/review/step2d-fixup-report.md:20`: its claim that no caller changes are needed is incorrect.

Other checks found no additional defects:

- Traced every direct caller and the helpers in `numeric.h`. The only production `consumed` caller is Type 4, which retains full-token validation. Leading whitespace was already accepted by the old stream; empty input still throws.
- Range handling matches the required conversion behavior. Static initialization is thread-safe; retaining one immutable locale for the loaded module’s lifetime is bounded.
- The Windows reorder removes the throwing string copy from the interval after changing thread mode.
- Lint checks passed: nine positive cases, seven negative cases, and zero hits across 124 selected files.
- The existing native `locale_numeric` binary passed under `de_DE.UTF-8`; its numeric header and test source snapshot match `f134e79`. Reported bite-test logs support the regression tests.
- macOS supplies the declaration through the included `xlocale.h`. glibc and musl expose `strtod_l` under GNU feature macros; without `_GNU_SOURCE`, its declaration is unavailable. Normal GNU C++ supplies that macro. MSVC documents the selected APIs and headers. ([glibc](https://raw.githubusercontent.com/bminor/glibc/master/stdlib/stdlib.h), [musl header](https://android.googlesource.com/platform/external/musl/%2B/e8035c3f686db07475eb947494e2d5765c33c958/include/stdlib.h), [GCC](https://raw.githubusercontent.com/gcc-mirror/gcc/master/gcc/config/gnu-user.h), [MSVC conversion](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/strtod-strtod-l-wcstod-wcstod-l), [MSVC locale creation](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/create-locale-wcreate-locale))
- The diff stays within L35.

Not checked: fresh builds, full suites, or Windows/Linux/CI execution. No files were changed.

