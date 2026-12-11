# Step 5a fix-up check (read-only)

You are an independent reviewer, in the repository at the current working directory (branch `main`). **Do not
modify, create or delete any file. Do not commit.** Read code, run read-only commands, and run tests only if they
write nothing into the repository tree (use `-p no:cacheprovider`; `.references/` and `tests/data` must stay as they
are). Your stdout is the review.

## Context

Step 5a of the docling-pdf refactoring moved the regression references to a docling-pdf-owned format. Your earlier
review (`docs/plans/review/step5a-external-review-codex.md`) found two P2 issues. They were validated in
`docs/plans/review/step5a-external-review-validation.md`, and the fix-up decisions are ledger **L153**
(`docs/plans/LEDGER.md`); the result is L154. Report: `docs/plans/review/step5a-fixup-report.md`.

## Scope

Only the fix-up commits `git log --oneline 73bb774..ba1898d` (`6b01b79`, `ad3a348`, `5cd0e2a`, `ba1898d`):

1. Does `6b01b79` restore the old per-cell textline count exactly (compare with
   `git show f746e56~1:tests/test_regression_parse.py`)? Any regression elsewhere in that test?
2. Does `ad3a348` make a build with `refused` or `not_at_revision` entries exit non-zero, and does
   `ensure_docling_pdf_dataset()` reject such a manifest while still accepting the current
   `.references/docling-pdf-dataset/manifest.json`? Is the new unit test sound? Any new way a bad folder is
   accepted, or a good one refused?
3. Is the `tests/README.md` change accurate?
4. Did the fix-up introduce anything else (a regression, a dead path, over-engineering)?

Known and accepted (do not report unless you disagree with the reasoning): no separator-containing test for the
textline count (L153); backlog B53 (manifest stale after `--update-groundtruth`), B54 (stored-export separator),
B55 (an unrelated editor test's timeout under full-suite load).

## Output

A verdict (APPROVE / APPROVE WITH CHANGES / REQUEST CHANGES) and numbered findings, each with a severity (P1/P2/P3),
file:line evidence, introduced / pre-existing / upstream, and a concrete fix. Say what you ran. It is written to
`docs/plans/review/step5a-fixup-external-review-codex.md` from your stdout.
