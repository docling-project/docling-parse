APPROVE WITH CHANGES

1. **[P3, non-blocking] The old image-sample claim remains in comments.** `tests/conformance/slice.tsv:220` still says “a parse-only page decodes no image samples”; `docs/plans/review/step4b3-implementation-report.md:264` repeats it. Inline images still defilter transport filters and can retain samples (`src/parse/pdf_states/bitmap.h:487–501`). **Fix:** qualify these statements as applying to image XObjects; update the broad b8 wording at `src/capi/docling_pdf.cpp:914` too.

Otherwise, the fix matches L77:

- `src/capi/docling_pdf.cpp:892–896` adds exactly the intended refusal. Every request passes validation before `start_run` at line 922. Existing shapes/bitmaps refusals receive the expanded diagnostic.
- TSV rows 233 and 234 reach the intended query/refusal paths in all four runners; all **215 rows pass** in C, C++, Python and Rust.
- A live Python probe checked all 16 renderable/cell combinations: only renderable/all-off fails; the seven accepted renderable combinations produce identical pixels. A later invalid request is refused and the parser remains usable.
- The corrected spec/header/Rust sentences match the XObject and rotated `page_boundary` paths. No unrelated implementation change found.

Not rerun: builds, full suite, sanitizers or other platforms. Runtime checks used existing binaries; no files changed.