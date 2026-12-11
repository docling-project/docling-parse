# Step 4c fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md` **L85** (the fix-up decisions, including why finding 2 gets a spec sentence and backlog B38
  instead of a crop-only code change) and L84 (4c's state before it).
- The review being answered: `docs/plans/review/step4c-external-review-codex.md`; its validation:
  `docs/plans/review/step4c-external-review-validation.md`.
- The fix-up: `git log --oneline bfe5d80..20a0ea8`, `git diff bfe5d80..20a0ea8` (`29aadb4` setters, `ce69478` spec
  §1.7, `6841afb` the TSan case, `20a0ea8` report `docs/plans/review/step4c-fixup-report.md`).

## Check
1. Do the three setter sites in `src/capi/docling_pdf.cpp` now reject every value that is not finite (and positive
   for scale, non-negative for the stroke width) **after** conversion to float, with no other behaviour change? Does
   the new TSV row test that in all four runners? Are the C header comments (`include/docling_pdf.h`, still "finite
   and > 0" / "finite, >= 0") and spec §7 consistent with the code?
2. Is the spec §1.7 sentence accurate and enough, given L85's reasoning for finding 2?
3. Does `same_page_concurrency` in `tests/cpp/test_run_lifecycle.cpp` now exercise `dpdf_page_encoded_image` from
   several threads on one page (including a JPEG re-encode), so that a shared-state bug there would show under TSan?
4. Did the fix-up change anything else, or miss a place?

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings with file:line, evidence and a fix.
Keep it short. The host writes your stdout to `docs/plans/review/step4c-fixup-external-review-codex.md`.
