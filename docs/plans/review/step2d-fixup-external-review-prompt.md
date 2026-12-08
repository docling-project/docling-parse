# Step 2d fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout.

## Context
- `docs/plans/LEDGER.md` decision **L35** (this fix-up's scope) and L33.
- The validated review: `docs/plans/review/step2d-external-review-codex.md`,
  `docs/plans/review/step2d-external-review-validation.md`.
- Review only `git diff 38bbcea..ea6a18c` (`src/parse/utils/numeric.h`, `tests/cpp/test_locale.cpp`,
  `.pre-commit-config.yaml`) and the report `docs/plans/review/step2d-fixup-report.md`.

## Check
1. `locale_safe_stod` with `strtod_l`/`_strtod_l` in a C locale: returns the C-locale `atof` result for
   out-of-range values; throws only when nothing converts, on `x`/`X`/`n`/`N`, or when the locale cannot be
   created. **The `x`/`n` check looks at the whole input string, not the converted prefix.** Find every caller
   (`git grep -n locale_safe_stod`, and the helpers in `numeric.h` built on it): does any pass a string with
   trailing text (using `consumed`), or a token that legitimately contains those letters after the number, so it
   now throws where it parsed before? Also: leading whitespace now accepted by `strtod`; behaviour on empty
   strings; portability (`strtod_l` declarations on macOS, glibc with and without `_GNU_SOURCE`, musl,
   MSVC `_strtod_l`/`_create_locale`); the function-local static's thread-safety and the never-freed locale.
2. The Windows guard reorder is exception-safe (it is first compiled in 2e).
3. The lint regex still catches the raw forms and does not over-match; the new tests bite and are deterministic.
4. Nothing beyond L35.

Known and not to re-report: the parser's caller-thread `load`/page count stay unguarded (recorded in L35);
not verified on Windows, Linux, CI.

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES; then findings with severity, `file:line`, evidence,
fix. No findings is a valid answer. The host writes your stdout to
`docs/plans/review/step2d-fixup-external-review-codex.md`.
