# Step 2d second fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout.

## Context
- `docs/plans/LEDGER.md` **L36** (this fix-up), L35, L33.
- The finding it answers: `docs/plans/review/step2d-fixup-external-review-codex.md`; its validation
  `docs/plans/review/step2d-fixup-external-review-validation.md`.
- Review only `git diff 6224622..bbba30d` (`src/parse/utils/numeric.h`, `tests/cpp/test_locale.cpp`) and the
  report `docs/plans/review/step2d-fixup2-report.md`.

## Check
1. `locale_safe_stod` now rejects `x`/`X`/`n`/`N` only inside the converted prefix `[str, end)`. Is every hex
   float, `inf`/`infinity` and `nan`/`nan(...)` form that `strtod_l` accepts in the C locale (glibc, libc++,
   musl, MSVC `_strtod_l`) still rejected? Do tokens with trailing text (`1%note`, `10/Name`, as the Type 3
   analyzers at `src/parse/pdf_resources/page_font.h:3503,3543,3567,3654` pass them) now convert as before L35?
   Any other caller affected?
2. The regression tests bite and are deterministic.
3. Nothing beyond L36.

Known and not to re-report: the parser's caller-thread `load`/page count stay unguarded (L35); not verified on
Windows, CI; on Linux only the helper itself ran.

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES; then findings with severity, `file:line`, evidence,
fix. No findings is a valid answer. The host writes your stdout to
`docs/plans/review/step2d-fixup2-external-review-codex.md`.
