# Step 2e fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout.

## Context
- `docs/plans/LEDGER.md` **L41** (this fix-up's scope) and **L42** (a port, not a bug hunt: only bugs this fix-up
  introduces, or critical ones, are findings; anything pre-existing or upstream belongs in the Post-v1 backlog,
  report it as such in one line).
- The validated review: `docs/plans/review/step2e-external-review-codex.md`,
  `docs/plans/review/step2e-external-review-validation.md`.
- Review only `git diff 1dded5d..2eb7624 -- src tests` (`src/parse/qpdf/outline_helper.h`,
  `tests/outline_fixtures.py`, `tests/test_unit_pdf_editor_navigation.py`, `tests/test_unit_damaged_pages.py`)
  and the report `docs/plans/review/step2e-fixup-report.md`.

## Check
1. F1: outline cycles at depth 51 can no longer exhaust memory on qpdf 11.8; acyclic outlines and qpdf 12 behave
   as before; the depth-51 test bites (report: `std::bad_alloc` with the old header).
2. F2: the named-destination helper is returned as a prvalue; no dangling reference remains.
3. F3: the damaged-page skips apply only when `DOCLING_PDF_TEST_SYSTEM_QPDF == "11"`.
4. Nothing beyond L41.

Known and not to re-report: B1 (quadratic shared-child outlines) is in the backlog; not verified on x86_64,
CI, MSVC; F2 has no test (only visible with copy elision disabled).

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES; then findings with severity, `file:line`, evidence,
fix, and whether each is introduced by this fix-up. No findings is a valid answer. The host writes your stdout to
`docs/plans/review/step2e-fixup-external-review-codex.md`.
