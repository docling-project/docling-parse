# Step 2a fix-up: external review prompt

You are an independent, **read-only** reviewer. Do not modify, create or delete any file, and do not build,
install or run tests. Print your review to stdout. Repo: `<repo>`.

Review only commits **`4d77cd1`** and **`1f56087`** (`git show 4d77cd1 1f56087`). They are supposed to apply
exactly decision **L22** in `docs/plans/LEDGER.md`, with the version decision **L21**. The details are in
`docs/plans/review/step2a-external-review-validation.md`.
1. `tests/test_regression_parse.py`: `assert page_numbers is not None` narrows the type, so mypy no longer
   reports errors. Runtime behaviour is unchanged: is the assert always true on that branch?
2. Version `8.0.0` in `pyproject.toml` and `CMakeLists.txt`. `uv.lock` changes only the root version line.
3. Commit `1f56087` carries `!` and a `BREAKING CHANGE:` footer. Under `[tool.semantic_release]` in
   `pyproject.toml` (`version_source = "tag_only"`, angular parser), semantic-release would compute 8.0.0 from
   the latest `v7.*` tag.
4. The README v7→v8 entry: check every statement against the code. That covers the package and import rename,
   `PdfReader`/`PdfWriter` moving to `docling_pdf.compat.pypdf`, `pdf_reader`/`pdf_writer` modules gone, and
   the `DOCLING_PARSE_*_FALLBACK_FONT` → `DOCLING_PDF_*` rename (read in `src/render/blend2d_font_resolver.h`).
5. The comment-table realignment in `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py`
   is whitespace or comment only.
6. Nothing else changed.

Output: a verdict (APPROVE / APPROVE WITH CHANGES / REJECT), then numbered findings with `file:line` and a fix.
Keep it short. Minimal scope applies: report only real defects.
