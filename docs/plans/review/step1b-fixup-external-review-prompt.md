# Step 1b fix-up: external review prompt

You are an independent, **read-only** reviewer: do not modify, create or delete any file, and do not build or run
tests. Print your review to stdout. Repo: `<repo>`.

Review only commit **`aa184c9`** (`git show aa184c9`). It is supposed to apply exactly the two-item fix-up list of
decision **L19** in `docs/plans/LEDGER.md` (details in `docs/plans/review/step1b-external-review-validation.md`):
1. `_pages_of_two_loads` in `tests/test_regression_parse.py` asserts each document's page set equals
   `1..page_count(key)`, with the count read while the document is still loaded (before `unload_all()`);
2. `tests/README.md` no longer calls `test_regression_parse.py` single-threaded.

Check that both fixes are correct and nothing else changed. Check that `page_count(key)` is a real method of
`DoclingThreadedPdfParser` (`docling_parse/pdf_parser.py`) that returns the document's page count for a loaded
key. Check that the assertion now fails if a document loses pages. Check that the README text is accurate.

Output: a verdict (APPROVE / APPROVE WITH CHANGES / REJECT), then numbered findings with `file:line` and a fix.
Keep it short. Minimal scope applies: report only real defects.
