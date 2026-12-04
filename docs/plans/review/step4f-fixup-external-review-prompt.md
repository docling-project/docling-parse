# Step 4f fix-up: external check prompt

You are an independent reviewer of one fix-up round of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- Your earlier review of step 4f: `docs/plans/review/step4f-external-review-codex.md` (REQUEST CHANGES, 5 findings),
  its validation `docs/plans/review/step4f-external-review-validation.md` (all 5 hold), and the decisions in
  `docs/plans/LEDGER.md` **L132**: D1 the user chose to **refuse** a NUL in editor text in C++ and Python (no C ABI
  change; Rust already refuses); D2 the user chose to fix Windows dangling-link following now, with one Windows VM
  session; findings 2, 3, 5 fixed as host decisions. L42 (port, not bug hunt), L70.
- The fix-up: `git log --oneline d09a6fd..e455f80`, `git diff d09a6fd..e455f80`, and the report
  `docs/plans/review/step4f-fixup-report.md` (per fix: change, test, bite, commands and results on the Mac and on
  Windows ARM64/MSVC over SSH as an ordinary user).

## Check only the fix-up
1. **D1:** every editor string input (C++ `PdfEditor`, Python public `PdfEditor`, compat paths that pass text
   through) refuses a NUL before any mutation, including lookups (`remove_form_field`, `update_form_field_values`
   keys); nothing still truncates silently; refused calls leave the document unchanged; passwords and paths keep their
   earlier rules; the error types match the spec §1.5 text.
2. **Finding 2:** no allocation or other throwing work left outside the exception guard in the five form-field C
   entry points, or elsewhere in the same pattern.
3. **Finding 3:** the TOC validation order matches the pre-4f Python (`8251b15`) for the cases the validation named.
4. **Finding 5:** the schema and the converter now agree; the new test really compares them.
5. **D2:** Windows `write_to_path` follows dangling symbolic links like POSIX (limit, relative targets, the folder
   resolution), refuses junctions and other reparse points, and introduces no TOCTOU or wrong-target write; the spec
   matches.
6. Regressions anywhere the fix-up touched; tests that pass vacuously.

## Caveats known to the host
- The Mac checks ran in fresh build copies under `/tmp/step4f-fixup/` (the usual `/tmp/step3b1` builds were not
  rebuilt). The full Python suite and Rust 1.75 were not rerun for the fix-up. Finding 2 has no test (an allocation
  failure cannot be injected). B51 (one pixel row) fails on Windows as before.
- Classify each finding as introduced by the fix-up / pre-existing, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4f-fixup-external-review-codex.md`.
