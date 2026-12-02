# Step 4e external review prompt (PdfEditor core in C, C++, Python, Rust)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L99** (the user's 4e decisions: the uniform editor API is today's Python `PdfEditor`
  — names, keyword parameters, 1-based page numbers resolved at call time, page views as the only handles — plus
  `page(n)`, `info()`, `source()`, raw objects and the open options; no `PageHandle` model; no legacy Python rebase in
  4e; 4e covers plain-value operations only, PDF syntax / JSON specs / images / TOC / encryption and passwords are 4f;
  no write sink; form fields and page annotations as JSON text, pages +1), **L100** (host b1–b16), **L101–L106**
  (sub-step outcomes and accepted deviations, incl. the split into 4e.2a/b/c, the D9 append-at-end race fix, page
  views as arguments and results, the narrower `page(n)` parity claim with B44/B45), **L70** (the user's principle:
  "not to change things that don't need changing"), L62 ((3) verification budget), L63, L54 (SDK borrowing rule),
  L40, **L42 (port, not bug hunt)**, L60, the step-log row "4e", the Post-v1 backlog (B43–B45 from 4e).
- `docs/plans/standalone-multilanguage-bindings.md` §7.1, §7.2, §8 (closure audit, editor-path items), §9,
  **§14 "4e"** (read with L99's amendments: the partial legacy rebase and its exit fall away).
- `docs/plans/review/step4e-scoping.md` (where it differs from L99–L106, the ledger wins).
- The implementation: `git log --oneline e2a6a28..6d7d420`, `git diff e2a6a28..6d7d420 -- . ':!docs/plans'`
  (4e.1 `316492e..73796dc` editor core in C/C++; 4e.2a `77530b2..575957d` page edits, append, overlay; 4e.2b
  `b2f273a..fc9d44f` document/form/annotation/attachment/script edits, editor reads, page views; 4e.2c
  `0134fea..320c47a` views as arguments and results; 4e.3 `6df73d7..d8ebcf9` Python and the corpus parity run; 4e.4
  `7f79bb9..6d7d420` Rust and final checks). Host ledger commits are interleaved and are not part of the
  implementation.
- Reports: `docs/plans/review/step4e1-implementation-report.md`, `step4e2a-…`, `step4e2b-…`, `step4e2c-…`,
  `step4e3-…`, `step4e4-implementation-report.md`.

## Check
1. **Lifetime** (C ABI `src/capi/`, `include/docling_pdf.h`): `dpdf_editor_t` refcounting; a page from `page(n)`,
   an `info()`, a `source()`/`to_bytes()` buffer and a page view after the editor is released; views keeping their
   editor alive; the new release functions (`dpdf_text_release`, `dpdf_bytes_release`, `dpdf_page_views_release`);
   the b5 finalization proof and its bite.
2. **Locking and concurrency**: every call serialised by the editor lock; cross-editor views (resolved under the
   source editor's lock, then the edit under this editor's lock, never both — any deadlock, lost update or stale view
   accepted?); the D9 fix (`before_page_no = 0` resolved under the lock); `STALE_HANDLE` exactly where today's Python
   raises its stale error; Python's `close()` waiting for in-flight calls and the GIL release; Rust `Send + Sync`
   with `&self` edits.
3. **Atomicity per failure class** (spec §11): refused edits leave bytes and generation unchanged; B43's
   `is_modified` flip documented; partial failures stated honestly.
4. **API uniformity (U1, L99)**: C, C++, Python and Rust names and parameters against today's Python
   `docling_pdf/pdf_editor.py`; 1-based pages everywhere, incl. error messages (U8); the differing `to_bytes()` return
   (C `dpdf_source_t`, C++ byte column, Python memoryview, Rust `Source`); error codes 10–12 and their mapping (D4,
   D7: reads and out-of-range pages → `INVALID_ARGUMENT`, edits → `INVALID_EDIT`).
5. **Scope (L99 Q24, L42, L60, L70)**: anything 4f-scope that slipped in (PDF syntax, JSON specs, images,
   passwords); anything 4e needs that is missing; legacy path untouched (`docling_editor.h` only additive, the
   pybind11 editor, `docling_pdf/pdf_editor.py`, the compat module); over-engineering.
6. **Python** (`src/python/native.cpp`, `docling_pdf/_native.pyi`, `docling_pdf/__init__.py`): owners of memoryviews
   and views, error types, the stub, what is re-exported (the editor class itself is not, b2).
7. **Rust** (`rust/`): every new `unsafe` block, borrowed buffers (L54), the regenerated bindgen output (177
   functions), MSRV 1.75.
8. **Tests and proofs**: `tests/conformance/editor.tsv` and `editor.pdf` (rows that pass vacuously, operations with
   no row), the ported F1/F3/F4/raw-object/`is_modified` tests (`tests/test_unit_native_editor.py`), the racing
   `close()` test, the corpus parity test of `page(n)` (what it proves, the two named route differences B44/B45), the
   sanitizer and TSan bites.
9. **Spec** (`docs/api/spec.md` §1.3, §10, §11, §12): consistent with the code.

## Caveats known to the host
- By the user's decisions (L99): no `PageHandle`s, no write sink, no legacy rebase, plain-value operations only;
  do not report the 4f items as missing (encryption/passwords, `set_viewer_preferences`, `add_annotation`, JSON-spec
  outline/form edits, images/TOC, a view's `images`, F5).
- Not verified in 4e (L62 (3)): Windows/MSVC, Linux, native x86-64, CI (never run, Q16), the RHEL system-library
  build. The Rust crate was not run under a sanitizer.
- Known backlog: B1–B45 in the ledger.
- Classify each finding as introduced by 4e (say which sub-step) / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4e-external-review-codex.md`.
