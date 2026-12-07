What this change does: Introduces a docling-pdf-owned reference format, public-API writer, comparator, and dataset converter. The existing converted corpus is faithful, but two introduced failure paths need fixing.

**Verdict: REQUEST CHANGES.** Two P2 findings; no P1 findings.

1. **P2 — The textline count check changed meaning. Classification: introduced, 5a.3.**

   Evidence: [tests/test_regression_parse.py:140](<repo>/tests/test_regression_parse.py:140). The old test counted the predicted export’s **list entries**. The new test splits the serialized prediction on `TEXTLINE_SEPARATOR`, so separator text inside a cell becomes another entry.

   Reproduced with an in-memory PDF whose `/ActualText` contains `left\t<|special_separator|>\nright`: each cell kind contains one cell, but the new predicted count is two. Against an identical stored export, the old count check fails and the new check passes. Conversely, a stored cell containing whitespace-equivalent `left <|special_separator|> right` passes the old check and `normalize_text`, but fails the new count check.

   **Fix:** Set `len_pred_lines = len(record[kind]["text"])`. Keep splitting the stored export as before. Add one separator-containing case. This restores the original check without changing the format.

2. **P2 — Failed dataset builds are marked successful and accepted. Classification: introduced, 5a.2/5a.3.**

   Evidence: [build_docling_pdf_dataset.py:109](<repo>/scripts/tools/build_docling_pdf_dataset.py:109), [line 138](<repo>/scripts/tools/build_docling_pdf_dataset.py:138), [line 196](<repo>/scripts/tools/build_docling_pdf_dataset.py:196), and [tests/data_utils.py:64](<repo>/tests/data_utils.py:64).

   Source-integrity errors are recorded but the affected files are still copied or converted. Refused references are omitted. Both paths nevertheless write `manifest.json` and return zero; `ensure_docling_pdf_dataset()` accepts that manifest merely because it exists.

   Reproduced with all writes redirected into memory:

   - One refused reference: zero converted, one refused, exit **0**, dataset accepted.
   - Source-integrity failures: nonempty `not_at_revision`, exit **0**, dataset accepted.

   A source-integrity failure can therefore admit altered references despite the pinned-source check. This does **not** affect the current folder: its complete inventory verified successfully.

   **Fix:** Return nonzero when `refused` or `not_at_revision` is nonempty, and reject manifests containing either error collection in `ensure_docling_pdf_dataset()`. Preserve the diagnostic details. Add a small failure-path test.

The remaining review checks passed within the validation below:

- The page comparator preserves counts, truth-crop-derived epsilon, strict `< eps`, whitespace normalization, and exact checks on the retained fields. Placeholder removal is checked as L140 requires; bitmap-data removal follows L147. URI normalization matches the installed old model’s pydantic validator.
- The historical harness compares three verdicts per table and page, checks rounded writer/converter equality, and checks native versus legacy textline exports. Stored-text equality is an informational counter rather than an assertion; the reported count supports the finite-corpus claim. Finding 1 shows why that claim cannot establish equivalence for every possible input.
- The remaining module-level docling-core imports serve legacy-parser tests and are consistent with L137’s narrowed scope. Importing `tests.groundtruth_page` alone loaded no docling-core modules.
- Both writers use the missing-reference rule. Deletions replace the old reference path or implement L139’s approved smoke-check removal; I found no dangling caller or additional actionable over-engineering.
- Publication and the pin change remain outstanding under L142; this review does not certify 5a complete.

Validation performed:

- **83 unit cases passed**, with five temporary-file cases deselected, using `-B`, `-s`, and `-p no:cacheprovider`.
- Verified all **8,111 dataset artifacts**: 7,090 byte-identical copies, 1,021 exact conversions, manifest hashes/sizes, source hashes and pinned download metadata.
- Ran an in-memory public-parser corpus check: **466 documents, 1,021 pages**, exact rounded records, **3,063 byte-identical textline exports**, and document-info smoke checks; all passed.
- Reconstructed the historical perturbation harness from Git in memory: **912 cases passed**, including the qpdf-11 exception. Only diagnostic writes were suppressed.
- Checked empty tables, rotated fixtures, NaN rejection, rejection exactly at epsilon, the missing-reference rule’s four states, and both findings.
- Git remained clean; file inventories, sizes and modification times under `.references/`, `tests/data/`, and `.pytest_cache/` remained unchanged.

Not checked: full suite, full historical corpus harness, fresh pixel rendering, CI, Windows, or RHEL. Temporary-file tests could not run under the read-only sandbox.  
Risk: fix both introduced paths before accepting the port as mechanically equivalent; no files were changed or created.

