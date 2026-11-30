# Step 4b fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md` **L77** (the fix-up decisions) and L76 (4b's state before it).
- The review being answered: `docs/plans/review/step4b-external-review-codex.md`; its validation:
  `docs/plans/review/step4b-external-review-validation.md`.
- The fix-up: `git log --oneline 3b3e249..6f5f909`, `git diff 3b3e249..6f5f909` (`4c2f7f3` code, `ceafc59` docs,
  `6f5f909` report `docs/plans/review/step4b-fixup-report.md`).

## Check
1. Does `4c2f7f3` refuse exactly the combination L77 (1) names (renderable with `keep_char_cells`,
   `create_word_cells` and `create_line_cells` all off), with no other behaviour change? Is the check placed so every
   request in a run is validated before anything starts? Do TSV row 233 (now `renderable=0`) and the new refusal row
   test what they claim in all four runners?
2. Are the corrected sentences (spec, `include/docling_pdf.h`, `include/docling_pdf.hpp`, `rust/docling-pdf/src/page.rs`)
   now true to the code (parse-only image samples: XObjects only; size: the `page_boundary` box after `/Rotate`)?
3. Did the fix-up change anything else, or miss a place that states the old claims?

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings with file:line, evidence and a fix.
Keep it short. The host writes your stdout to `docs/plans/review/step4b-fixup-external-review-codex.md`.
