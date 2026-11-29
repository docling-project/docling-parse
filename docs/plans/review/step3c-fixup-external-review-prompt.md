# Step 3c fix-up external review prompt

You are an independent reviewer of a small fix-up in the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md` **L58** (the fix-up decisions) and L42.
- Your previous review: `docs/plans/review/step3c-external-review-codex.md`; its validation:
  `docs/plans/review/step3c-external-review-validation.md`.
- The fix-up: `git show f8e27b0` (`MANIFEST.in`, `src/python/native.cpp`, `docling_pdf/_native.pyi`,
  `tests/test_unit_native_conformance.py`) and the report `docs/plans/review/step3c-fixup-report.md`.

## Check
1. Does the sdist now contain every file a wheel build from it needs (both public headers, and anything else the
   C API or `_native` build reads that `MANIFEST.in` still omits)?
2. Does `CellTable.close()` and `__exit__` now release every reference the table holds to page storage, on every
   path (rows accessed or not, closed twice, closed while rows survive), without breaking surviving `Cell` rows or
   other tables? Does the same pattern (a cache of owning columns) exist on any other wrapper that the fix missed?
3. Does the new test bite on the old code and pass on the new one on macOS and Linux as written?
4. Did the fix-up introduce anything wrong or weaken an existing check?

Only the fix-up is in scope; do not re-review step 3c.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings with file:line, evidence and a concrete
fix, or "no findings". The host writes your stdout to `docs/plans/review/step3c-fixup-external-review-codex.md`.
