# Step 4b external review prompt (page content and queries in C, C++, Python, Rust)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L68–L71** (go and 4b decisions: A1 per-request `keep_shapes` opt-out; A4 scope cuts and
  `user_unit`; L70 the decode option set, shape points as per-row spans plus bounds columns, and the user's principle
  "not to change things that don't need changing"; L71 cell switches as options, host b1–b15), **L73–L76** (sub-step outcomes and accepted deviations; L74 D1: `max_num_lines`/`max_num_bitmaps` not exposed because
  no decoder reads them), L62 (verification budget (3), the no-random-access directive), **L63** (test growth rules),
  L57 (strided columns, no text arena), L54 (SDK borrowing rule), L40, **L42 (port, not bug hunt)**, L60 (no unrelated
  deletions), the step-log row "4b", the Post-v1 backlog (B31–B33 are from 4b).
- `docs/plans/standalone-multilanguage-bindings.md` §3, **§4 (object model, `Page`)**, §5, §8, §10, **§14 "4b"** (exit:
  conformance on the regression corpus, amended by L62 (3): the corpus once through the common engine, the shared TSV
  in every language).
- `docs/plans/review/step4b-scoping.md` (where it differs from L68–L71, the ledger wins).
- The implementation: `git log --oneline 26e8284..b99804f`, `git diff 26e8284..b99804f -- . ':!docs/plans'`
  (4b.1 `641c10f..20fa1f8` C/C++ content tables and geometry; 4b.2 `8a6576c..7b88b6e` text, shape queries, decode
  options; 4b.3 `d8628e7..f9c9d97` Python and the corpus parity test; 4b.4 `643c40a..b99804f` Rust and final checks). Host
  ledger commits are interleaved and are not part of the implementation.
- Reports: `docs/plans/review/step4b1-implementation-report.md`, `step4b2-…`, `step4b3-…`,
  `step4b4-implementation-report.md`.

## Check
1. **Core changes** (`src/parse/page_items/page_shape.h`, `page_dimension.h`, `src/parse/pdf_decoders/page_storage.h`,
   the text layout move into `text_layout.h` and the editor's call site): behaviour unchanged for every existing
   caller? Is each change needed by the new API (L70)?
2. **C ABI** (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`): the new cell fields, shape fields and bounds,
   image/widget/hyperlink/timing tables, geometry and `rotation` (the applied `/Rotate`), `user_unit`; lazily built
   span columns and page-owned text under `std::call_once` (safe for the concurrent readers spec §1.4 allows? lifetime
   of the returned spans?); the box tables of `shape_lines`/`connected_shape_bounds` and their argument checks;
   per-request `decode_config` construction: defaults equal to today's for a request that sets nothing, every option
   reaching the decoder, `MISSING_CONTENT` for switched-off content (shapes, bitmaps, each cell level, and `intersects`
   with each mask), `keep_shapes=false`/`keep_bitmaps=false` with `renderable` refused, parse-only requests no longer
   decoding image samples (b8) without changing output; the export list.
3. **C++ SDK** (`include/docling_pdf.hpp`): the new tables, `Geometry`, `DecodeOptions`, `TextMode`, box tables; the
   L54 borrowing rule enforced for every new view (deleted `&&` overloads, static asserts).
4. **Python** (`src/python/native.cpp`, `docling_pdf/_native.pyi`, `docling_pdf/__init__.py`): row views and
   memoryview columns retaining their owner; GIL released around `text` and the queries; keyword-only decode options;
   stub consistency.
5. **Rust** (`rust/`): soundness of every new `unsafe` block, borrowed views tied to their owner, `compile_fail`
   doctests for the new views, regenerated bindgen output, MSRV 1.75.
6. **Tests and proofs**: `tests/conformance/slice.tsv` and `content.pdf` with the four runners (rows that pass
   vacuously? rows that do not show an option takes effect?); `tests/cpp/test_run_lifecycle.cpp`'s new concurrent
   first-read case and the reported TSan bites; the ASan/UBSan run; `tests/test_regression_native_parity.py` (does an
   exact comparison against the legacy decoder of the same engine prove the field mapping? what can it not see? the
   counted `angle` versus `rotation` difference).
7. **Spec** (`docs/api/spec.md`): consistent with the code in all four columns; which calls block or are one-time
   costs; who owns the text span; the option list matches the C ABI.
8. **Scope (L42, L60, L63, L70)**: anything added beyond 4b, anything the 4b exit needs that is missing, anything
   deleted that the new API does not replace, a TSV verb that checks no API behaviour, over-engineering.

## Caveats known to the host
- Not verified in 4b (L62 (3)): Windows/MSVC, Linux, native x86-64, CI (never run, Q16), the RHEL system-library
  build.
- `annotations()` and `diagnostics()` are out of 4b by decision (L69 A4); `encoded_images()` and rendering are 4c;
  `DocumentInfo` is 4d.
- `DoclingThreadedPdfParser`, `PageParseResult` and the pybind11 module stay until 5b; `release_native_memory_every_n_pages`,
  `native_memory.h`, `do_thread_safe` and the parser/renderer split are not touched (L60).
- The parser intentionally has no random-access page reader (L62 directive); do not recommend one.
- Known backlog: B1–B33 in the ledger.
- Classify each finding as introduced by 4b (say which sub-step) / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4b-external-review-codex.md`.
