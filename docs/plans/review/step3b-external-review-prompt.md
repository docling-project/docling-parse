# Step 3b external review prompt (C ABI slice, header-only C++ SDK, plain-C test)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L51–L53** (go, decisions, open items; L52 overrides the scoping report where they
  differ), L6/L7/L9 (layering), L24 (asset override), L29 (font-table race), L35/B4 (locale guard, closed in L53),
  L40, **L42 (port, not bug hunt)**, the step log row "3b", the Post-v1 backlog.
- `docs/plans/standalone-multilanguage-bindings.md` **§3 normative rules 1–5**, §4, §9.1, §9.2, §13.2 (exported
  symbols), **§14 "3b"** (exit: the C test compiles as C and passes; explicit-release-then-view-use passes under
  ASan; conformance passes through C and C++) and its migration rule, §15.1.
- The implementation: `git log --oneline dbc83d5..480e404`, `git diff dbc83d5..480e404 -- . ':!docs/plans'`
  (3b.1 `7d739f2..d8bb30d`, 3b.2 `50cd468..75ab926`).
- Reports: `docs/plans/review/step3b-scoping.md`, `step3b1-implementation-report.md`,
  `step3b2-implementation-report.md`.

## Check
1. **C ABI** (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`): every function returns a status and catches
   every exception (rule 3, with the b11 exemptions); no C++ type or exception crosses; retain/release and view
   lifetimes per rule 2 (a column or span is valid while its owner is retained; nothing dangles after the last
   release; `close`/`CLOSED` behaviour); 1-based page numbers converted once at the ABI (rule 1); no process-state
   change (rule 5: log level, locale); argument validation (null pointers, `threads`, `max_pending_results`, kinds,
   field names, out-of-range rows); thread safety of handles shared across threads as documented. Is the header
   valid C99 and self-contained?
2. **Engine changes** (`src/engine/`, `src/parse/pdf_resources/page_font.h`, `src/resources.h`): the shared-buffer
   load really copies input once and keeps the buffer alive long enough; the optional log level; the font-table
   mutex (L29) is correct and complete, including `is_initialised()`; the resources setter refuses late or
   invalid calls without a new race. Any behaviour change for the existing Python path?
3. **Build and exports** (`CMakeLists.txt`, the `.exp`/`.map` files, `check_exports`): only `dpdf_*` exported on
   macOS and Linux; the bundled static libraries cannot leak; `DOCLING_PDF_BUILD_C_API` default OFF does not
   affect existing builds; the `checks.yml` step would work as written on GitHub (CI has never run, Q16).
4. **C++ SDK** (`include/docling_pdf.hpp`): written only against the C header; RAII, copy = retain; views own their
   owner and honour stride; `std::span` only for contiguous data; exceptions mapped from categories; no ODR or
   lifetime hazards (temporaries, iterators outliving the run).
5. **Tests and proofs**: do `tests/conformance/` (TSV + committed PDFs), `tests/c/`, `test_sdk_conformance`,
   `font_init_concurrency` and the reported ASan/UBSan, TSan and export-check bites actually prove the 3b exit and
   L29? Are the expected conformance values independent of the code under test?
6. **Spec and scope** (`docs/api/spec.md`): does it match the header and SDK; anything added beyond the slice
   (L42, L52), or anything the exit needs that is missing?

## Caveats known to the host
- No Windows build in 3b (L52 A1); the first MSVC build of the C ABI is in 3c.
- The log callback and the default log level are deferred to 4a (L52 A2, L53). The run covers every loaded
  document, with no selection, cancel or unload (4a). Page errors use category `UNKNOWN` until 4a.
- No sanitizer CI job (Q16, as L48).
- Classify each finding as introduced by 3b / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step3b-external-review-codex.md`.
