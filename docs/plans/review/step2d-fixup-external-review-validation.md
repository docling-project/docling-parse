# Step 2d fix-up: validation of the Codex review

Scope: ledger L36, on `review/step2d-fixup-external-review-codex.md` (REQUEST CHANGES, one P2), at `6224622` (code as at `f134e79`/`04c9e83`). Done on macOS arm64 (libc++) and in a CentOS Stream 10 arm64 container (GCC 14.4.1, glibc 2.39).

## Classification

| Finding | Verdict |
| --- | --- |
| P2: whole-string `x`/`X`/`n`/`N` rejection drops valid Type 3 text | **legitimate**, reproduced; also wider than the review states (below) |
| Amend `step2d-fixup-report.md:20` ("no caller change") | legitimate in substance. That report is not rewritten; the fix-up 2 report records the correction |

## Reproduction

A throwaway program (`/tmp/step2df2/repro.cpp`: the helpers of `tests/cpp/test_locale.cpp` and a `main` that prints the parse) was built as the `locale_numeric` target of a no-Python build of `04c9e83`, once with `numeric.h` from `d604575` (before L35) and once with it from `f134e79`. The PDF is the fixture of `test_character_bbox_uses_actual_charproc_bounds` (identity `/FontMatrix`, `/FontBBox [-10 -10 10 10]`, width 1), with the CharProc

```text
1 0 -10 -10 10 10 d1
0 -0.2 0.6 1<comment>
re f
```

Characters in `original/cells`, with the box:

| `<comment>` | `d604575` helper | `f134e79` helper | proposed fix (a) |
| --- | --- | --- | --- |
| none | 1, `[50, 30, 110, 130]` | 1, same | 1, same |
| `%note` | 1, same | **0** | 1, same |
| `%abc` | 1, same | 1, same | 1, same |
| `%x` | 1, same | **0** | 1, same |
| `%X` | 1, same | **0** | 1, same |
| `%N` | 1, same | **0** | 1, same |

The box is 60 × 100, as the pytest expects. This matches Codex's 1 → 0 result. (The first `d604575` run wrote `%x` and `%X` to one file on the case-insensitive disk; `%x` and `%X` were rerun separately at `f134e79` and with the fix.)

## The two fixes

**(a) Host: check only the converted prefix.** In `numeric.h`, `length = end - str.c_str()`, and the throw condition becomes `length == 0 or str.find_first_of("xXnN") < length`.

Why it keeps L35's rule. `strtod` in the C locale converts only three forms: a decimal (digits, sign, `.`, `e`/`E`), a hex float (it needs `0x`/`0X`), and `inf`/`infinity`/`nan`/`nan(...)` (each has an `n`/`N`). So a conversion that is not a plain decimal always has an `x`/`X`/`n`/`N` inside `[str, end)`. Characters after `end` were never converted. The C standard fixes this grammar for the C locale, so it is the same on libc++/macOS libc, glibc, musl and MSVC's `_strtod_l`.

Direct checks under `de_DE.UTF-8` (`/tmp/step2df2/direct.cpp`, the helper alone), the same results on macOS libc++ and on glibc 2.39:

| Input | `f134e79` | fix (a) |
| --- | --- | --- |
| `0x10`, `0X10`, `0X1p3`, `0x1p3`, `inf`, `INF`, `-INF`, `infinity`, `INFINITY`, `nan`, `NaN`, `NaN(123)`, `nan(0x7)`, `-nan`, `infx`, `""`, `abc`, `%note` | rejected | rejected |
| `1%note`, `1%x`, `1%X`, `1%N` | **throws** | 1, consumed 1 |
| `0.6%N` | **throws** | 0.6, consumed 3 |
| `10/Name` | **throws** | 10, consumed 2 |
| `0x` | **throws** | 0, consumed 1 (`strtod` reads only `0`) |
| `72.5`, `1.5abc` (consumed 3), `1e3`, `-0.25` | ok | ok, unchanged |

Total: 7 problems at `f134e79` and 0 with the fix, on both C libraries.

**(b) Codex: strip comments in the Type 3 analyzers.** This would touch two tokenizers in `page_font.h`: the `cm` scan before `BI` and the vector analyzer. It would also need to keep `%` inside strings and inline-image bytes. And it fixes comments only. `10/Name` above shows that any trailing text holding one of the four letters also throws at `f134e79`, but converted its prefix before L35. Examples are a name or delimiter that follows a number without whitespace, which PDF allows. (a) restores the pre-L35 prefix behaviour for all of these in one line of the shared helper.

## Other callers with trailing text

- `page_font.h:3503` (`cm` before `BI`), `:3543` and `:3567` (inline-image dictionary values and `/Decode`), `:3654` (vector analyzer): whitespace-split tokens, so a number may carry a comment or delimiter. These are the exposed callers, and (a) covers all of them.
- `pdf_function.h:734` (Type 4): keeps its own `consumed == token.size()` check. `1%x` still fails there (consumed 1 of 3), and `0x10` fails in the helper.
- `base_font.h:414-482` (AFM metrics): `;`/space split and stripped. Bundled files; same prefix behaviour as before L35.
- `stream_decoder.h:367-395`: regex-matched numeric strings; no trailing text.
- `locale_safe_numeric_value`: QPDF's `getRealValue()`, a bare number.

## Choice

**(a).** It is correct (the prefix check rejects exactly the conversions that L35 meant to reject, on every libc), smaller (one condition in one place), and it is the root cause. It also fixes the trailing-delimiter cases that (b) would miss. The regression goes into `tests/cpp/test_locale.cpp`: the direct cases above, plus the comment CharProc keeping one character with its 60 × 100 box.
