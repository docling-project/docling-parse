# Step 3a fix-up external review prompt

You are an independent reviewer of a small fix-up of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md` **L49** (the fix-up decisions) and L42 (port, not bug hunt).
- The review and its validation: `docs/plans/review/step3a-external-review-codex.md`,
  `docs/plans/review/step3a-external-review-validation.md`.
- The fix-up: `git show 11357fa` (only `tests/cpp/test_page_finalization.cpp`) and the report
  `docs/plans/review/step3a-fixup-report.md` (`ab40b0d`).

## Check
1. Does the test now compare every table a finished page exposes (page dimension, char/word/line cells, shapes,
   images, widgets, hyperlinks, instructions, page frame) as taken from the decoder **before** `finalize()` with
   the same values from the storage after it, so that dropping any transfer in `finalize()` fails the test?
   Is the dump precise enough to catch a field that moved but changed?
2. Is the eager image now read only after the engine is destroyed, without retaining a borrowed pointer?
3. Did the fix-up introduce anything wrong, or weaken an existing check?

Only the fix-up is in scope. Do not re-review step 3a. The deferrals in L49 (C++ driver consumption → 5c,
`checks.yml` corpus skip → Q16) are decided.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings with file:line, evidence and a concrete
fix, or "no findings". The host writes your stdout to `docs/plans/review/step3a-fixup-external-review-codex.md`.
