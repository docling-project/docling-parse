# Step 3a second fix-up external review prompt

You are an independent reviewer of a small, test-only fix-up in the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md` **L50** (decisions on your previous fix-up check) and L42 (port, not bug hunt).
- Your previous check: `docs/plans/review/step3a-fixup-external-review-codex.md`; its validation:
  `docs/plans/review/step3a-fixup-external-review-validation.md`.
- The change: `git show 3c4295b` (only `tests/cpp/test_page_finalization.cpp`); report
  `docs/plans/review/step3a-fixup2-report.md`.

## Check
1. Does `check_page_frame()` fail when `finalize()` drops any of `page_frame_angle`, `page_frame_delta` or
   `page_frame_origin` (`src/parse/pdf_decoders/page.h` `finalize()`), on the two pages it uses? Is its expected
   value independent of the state under test (not computed from the finalized storage itself)?
2. Did the change introduce anything wrong or weaken an existing check?

Only this change is in scope. The other parts of your previous finding 2 were classified over-cautious or noise in
L50; do not re-raise them unless you show a concrete defect `finalize()` can have that the test misses.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings with file:line, evidence and a concrete
fix, or "no findings". The host writes your stdout to `docs/plans/review/step3a-fixup2-external-review-codex.md`.
