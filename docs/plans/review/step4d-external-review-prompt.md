# Step 4d external review prompt (DocumentInfo in C, C++, Python, Rust; structure tree not yet included)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L87–L90** (4d decisions: L87 XMP is the raw packet bytes; L88 no form in `DocumentInfo`
  in 4d, Docling's form need is the 4b page `WidgetTable`; L89/L90 the structure tree is left out until the user
  answers Q18 and gets its own slice and review; host b1–b18 of the scoping as amended), **L91, L93–L96** (sub-step
  outcomes and accepted deviations: `docinfo.tsv` as its own file, `DPDF_DESTINATION_NONE`,
  `marked` read through the structure reader, `file_size`, the `INFO` table name, Python's shared call lock, row-view
  names), **L70** (the user's principle: "not to change things that don't need changing"), L62 ((3) verification
  budget), L63, L54 (SDK borrowing rule), L40, **L42 (port, not bug hunt)**, L60, the step-log row "4d", the Post-v1
  backlog (B41, B42 are from the 4d scoping).
- `docs/plans/standalone-multilanguage-bindings.md` §4 (`DocumentInfo`), §6, §8, §10 (destination and label rows),
  **§14 "4d"** (exit).
- `docs/plans/review/step4d-scoping.md` (where it differs from L87–L94, the ledger wins) and
  `docs/plans/review/step4d-docling-form-check.md` (why there is no form).
- The implementation: `git log --oneline 7750a71..8316f10`, `git diff 7750a71..8316f10 -- . ':!docs/plans'`
  (4d.1 `17ea89a..b7e08e3` handle, builder, typed outline walk, destination record, language, XMP, marked in C/C++;
  4d.2 `7fc98b5..a208d67` editor-read sections in C/C++, ASan/UBSan, the TSan case; 4d.3 `78710b5..177b5a4` Python
  and the corpus parity run; 4d.4 `654a198..8316f10` Rust and final checks). Host ledger commits are interleaved and are
  not part of the implementation.
- Reports: `docs/plans/review/step4d1-implementation-report.md`, `step4d2-…`, `step4d3-…`,
  `step4d4-implementation-report.md`.

## Check
1. **The builder** (one C-layer function over `QPDF&`, scoping b3): it calls the existing readers without editing
   them (`structure.h`, `src/edit`); snapshot semantics (b2: built at the call, detached, survives `unload`, callable
   during runs and from any thread); failure handling (a failing section is an error, never a crash or a partial
   silent result); memory held.
2. **The outline** (`pdf_outline`): the typed walk, `get()` formatting today's JSON from it (claimed byte-identical
   on the 466-file corpus), `read_destination` split out with its body unchanged; the destination record (b5's
   0-based integer page on the new surface only, b6's fields, `DPDF_DESTINATION_NONE`, items without a resolvable
   page).
3. **C ABI** (`include/docling_pdf.h`, `src/capi/`): `dpdf_parser_document_info`, retain/release, the getters,
   table kinds 9–14, `DPDF_DTYPE_I64 6`, the crypt and destination enums, the `dpdf_table` second owner; validation
   of `page_label(n)`; ABI-additive only; the export list (108 functions).
4. **Concurrency**: `document_info` during a run and from several threads in C/C++ (the TSan case in
   `tests/cpp/test_run_lifecycle.cpp` and its bites) and in Python (the shared call lock: a second thread waits while
   another is blocked in `next()`; is that sound and is it what spec and b2 promise?); Rust `Clone + Send + Sync`.
5. **C++ SDK** (`include/docling_pdf.hpp`): `DocumentInfo`, its tables and `Encryption`; the L54 borrowing rule.
6. **Python** (`src/python/native.cpp`, `docling_pdf/_native.pyi`, `docling_pdf/__init__.py`): owners of the row
   views and memoryviews, the I64 `q` memoryview, GIL handling, re-exports.
7. **Rust** (`rust/`): every new `unsafe` block, the `Send`/`Sync` markers, the regenerated bindgen output, MSRV 1.75.
8. **Tests and proofs**: `tests/conformance/docinfo.tsv` rows and `docinfo.pdf` (rows that pass vacuously, sections
   with no row), the corpus parity test in `tests/test_regression_native_parity.py` (what it proves and does not;
   the by-design XMP and integer-page counts; fields no legacy reader has), the sanitizer and TSan bites.
9. **Spec and plan** (`docs/api/spec.md`): consistent with the code, incl. §1.4 "which calls block" and the cost of
   `document_info` (the whole structure tree is built to read `marked`, ~0.7 s on the worst corpus file).
10. **Scope (L42, L60, L63, L70)**: anything added beyond 4d, anything the 4d exit needs that is missing (apart from
    the structure tree, open by the user's choice), anything deleted that the new API does not replace,
    over-engineering.

## Caveats known to the host
- The structure tree is **not** in `DocumentInfo` yet (Q18 open, L89); form is out by the user's decision (L88). Do
  not report either as missing.
- Not verified in 4d (L62 (3)): Windows/MSVC, Linux, native x86-64, CI (never run, Q16), the RHEL system-library
  build.
- The legacy path stays untouched by decision (b14): `get_annotations`, `PdfAnnotations`, the editor bindings, the
  Python wrappers, the compat module; the editor's legacy outline reader goes with `PdfEditor.outline` (4e/4f).
  Items in scoping §1.3 belong to 4e/4f.
- The parser intentionally has no random-access page reader (L62 directive); do not recommend one.
- Known backlog: B1–B42 in the ledger.
- Classify each finding as introduced by 4d (say which sub-step) / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4d-external-review-codex.md`.
