# External check of a fix-up: the last upstream port (docling-pdf)

You check, **read-only**, one small doc-only fix-up. Do not modify, create or delete any file. Work only inside the
repository root (the current directory). Write your answer to stdout.

## Context

The last upstream port (`15e69fd..bf38b34`) was reviewed in
`docs/plans/review/last-upstream-port-external-review-codex.md` (verdict APPROVE, one MINOR finding: the scoping
report wrongly said `shape_lines`, `connected_shape_bounds` and `intersects(…, SHAPES)` read the sanitized
`page_shapes`, so #519 would change them). The validation
`docs/plans/review/last-upstream-port-external-review-validation.md` accepted it and corrected the scoping report.

The fix-up to check is commit `1a78458` (the validation file and the corrected
`docs/plans/review/last-upstream-port-scoping.md`). The ledger rows L307 and B129 (`docs/plans/LEDGER.md`, commit after
`1a78458`) record the outcome.

## What to check

1. The corrected text in the scoping report (§1 #519 and the API table row) is now true against the code
   (`src/parse/pdf_decoders/page_storage.h`, `src/parse/page_item_sanitators/page_dimension.h`,
   `src/capi/docling_pdf.cpp` shapes table and bounds).
2. The fix-up introduces no new wrong claim elsewhere in the two files, and the validation's classifications hold.
3. No local machine paths, host names, credentials or personal data in the fix-up.

Keep it short. Output: findings (severity, `file:line`, evidence) or "no findings", then a verdict: APPROVE, APPROVE
WITH CHANGES, or REQUEST CHANGES. The answer is saved as
`docs/plans/review/last-upstream-port-fixup-external-review-codex.md`.
