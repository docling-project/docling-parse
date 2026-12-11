# Step 3b fix-up external review prompt

You are an independent reviewer of a small fix-up in the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md` **L54** (the fix-up decisions, including option (b) for finding 1) and L42.
- Your previous review: `docs/plans/review/step3b-external-review-codex.md`; its validation:
  `docs/plans/review/step3b-external-review-validation.md`.
- The fix-up: `git show 25347ee` (`include/docling_pdf.hpp`, `tests/c/c_consumer.c`,
  `tests/cpp/test_sdk_conformance.cpp`, `docs/api/spec.md` §1.8, plan §3 rule 2) and the report
  `docs/plans/review/step3b-fixup-report.md` (`b508773`).

## Check
1. **Borrowed views:** can any SDK accessor still hand out a span, `string_view`, pointer, row view or iterator
   from a temporary owner (column, image, page, run), on clang, GCC and MSVC? Do the deleted `&&` overloads break
   any legitimate use (range-for over a temporary column, chained calls on a named column)? Do the static asserts
   actually test what they claim? Do the spec and plan sentences state the borrowing rule correctly?
2. **Error sequencing:** is every native call in the SDK and in `tests/c/c_consumer.c` now sequenced before its
   error detail is read, with no leak of `dpdf_error_t` on any path (including the new NULL guard)? Does the new
   message test assert a native message reaching the C++ exception?
3. Did the fix-up introduce anything wrong or weaken an existing check?

Only the fix-up is in scope; do not re-review step 3b.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings with file:line, evidence and a concrete
fix, or "no findings". The host writes your stdout to `docs/plans/review/step3b-fixup-external-review-codex.md`.
