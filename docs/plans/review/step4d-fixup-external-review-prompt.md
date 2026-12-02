# Step 4d fix-up check prompt (a failing DocumentInfo section fails the call, L97)

You are an independent reviewer of one fix-up of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions. Print your review to stdout only.

## Context
- Your earlier review of step 4d: `docs/plans/review/step4d-external-review-codex.md` (REQUEST CHANGES, P1: section
  failures return a successful, incomplete snapshot). Its validation: `docs/plans/review/step4d-external-review-validation.md`.
- `docs/plans/LEDGER.md` **L97**: the user chose to fail the whole `document_info` call when a section fails; qpdf
  errors keep their category via the existing load mapping, other errors give `UNKNOWN` naming the section,
  `bad_alloc` is rethrown. Also L40 (verification sized to the claim), L42 (port, not bug hunt).
- The fix-up: `git log --oneline 002278e..0c4a717`, `git diff 002278e..0c4a717` (`6c913a5` the fix and spec,
  `2cafe4d` the `docinfo_damaged.pdf` fixture and the `info call unsupported` row in the C, C++, Python and Rust
  runners, `0c4a717` the report `docs/plans/review/step4d-fixup-report.md`).

## Check
1. `read_section` in `src/capi/docling_pdf.cpp`: every section's failure now fails the call, no snapshot or handle
   leaks on that path, `bad_alloc` reaches the outer handler as `INTERNAL`, the status mapping is right for qpdf
   errors, and nothing that used to succeed on an undamaged document now fails (the 466-file corpus had no failing
   section).
2. The spec edits (`docs/api/spec.md` §5.1, the error column, error categories, §10 fixture list) match the code.
3. The fixture and the new row in all four runners: does the row prove the claim, and does it pass vacuously
   anywhere (the bite was run in C, C++ and Rust, not Python)?
4. Anything the fix-up introduces beyond L97.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, introduced / pre-existing classification, and a concrete fix. Keep it short. The host writes your stdout to
`docs/plans/review/step4d-fixup-external-review-codex.md`.
