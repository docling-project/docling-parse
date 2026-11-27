Verdict: **APPROVE**

No findings.

- `numeric.h:73-82`: every accepted hex conversion consumes `x`/`X`; every accepted infinity or NaN spelling consumes `n`/`N`. Signs, case, payloads, and trailing text cannot bypass the check. This matches [glibc’s implementation](https://raw.githubusercontent.com/bminor/glibc/master/stdlib/strtod_l.c), [musl’s implementation](https://git.musl-libc.org/cgit/musl/tree/src/internal/floatscan.c), Apple’s installed libc documentation, and [MSVC’s documented grammar](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/strtod-strtod-l-wcstod-wcstod-l).
- `1%note` and `10/Name` regain their numeric-prefix conversion and correct consumed lengths. Traced all callers: Type 3 benefits; Type 4 retains full-token validation; the remaining callers introduce no regression.
- The tests bite: saved logs show both the glyph fixture and direct checks fail with the old helper. The glyph assertion checks one cell and its exact bounds before comma-locale availability is tested, without timing assumptions.
- Independently reran the existing native test and direct probe: both passed under `de_DE.UTF-8`. Their saved source snapshots match `bbba30d`.
- The code changes and report stay within L36.

Not checked: fresh builds or full-suite reruns. No files were changed.