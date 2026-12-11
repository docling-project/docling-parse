# External check prompt: the 0.x version step's fix-up

You are an independent reviewer. Work **read-only** in the repository root (the current directory). Do not modify,
create or delete any file; write your answer to stdout only.

## Context

The 0.x version step (commits `3d8f226`, `dbcda7c`, report `e080226`) set docling-pdf's version to `0.1.0` and
reworded the "ABI 1" freeze to `1.0.0` (`docs/plans/LEDGER.md` rows L290, L312). Your earlier review
(`docs/plans/review/0x-version-external-review-codex.md`) had two findings. The validation is
`docs/plans/review/0x-version-external-review-validation.md`:

1. Paths in the report: classified over-cautious. All are `/tmp/step0x/…`; ledger row L215 allows a generic scratch
   folder under `/tmp` named after a step (only `/private/tmp/…` and session-style folders such as `/tmp/claude-…`
   are banned).
2. "(v8)" in `tests/test_regression_locale_safety.py:594`: fixed in `f78d752` by dropping "(v8)".

## What to check

Only commit `f78d752` (`git show f78d752`):

- Is the fix right and complete for finding 2? Is any other current-behaviour "v8" or "8.x" mention of docling-pdf
  left in the tracked tree, outside ledger rows, review reports and the benchmark records (which are history)?
- Is the validation's reasoning for finding 1 correct against L215?
- Does the commit add anything private (local machine paths other than `/tmp/<step>/` folders, host or VM names,
  private repository names, personal data, credentials) or break anything?

## Output

A verdict (APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES), then numbered findings, if any, each with severity,
`file:line`, evidence and the fix. Keep it short. The host writes your stdout to
`docs/plans/review/0x-version-fixup-check-codex.md`.
