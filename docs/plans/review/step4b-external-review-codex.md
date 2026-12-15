REQUEST CHANGES

1. **[P2, blocking] A renderable request can silently discard all text.** [src/capi/docling_pdf.cpp:892](<repo>/src/capi/docling_pdf.cpp:892) rejects disabled shapes/bitmaps but accepts all three cell switches disabled. The pre-existing early return in `src/parse/pdf_states/text.h:622` then skips text instructions too. Reproduced on `slice.pdf`, page 1: `renderable=True, keep_char_cells=False, create_word_cells=False, create_line_cells=False` reports renderable and renders successfully, but the text region drops from 157 dark pixels to zero.
   
   **Classification:** introduced by **4b.2** at the API boundary; underlying decoder coupling is pre-existing. **Fix:** reject this combination with `INVALID_ARGUMENT`, document it, and add one shared TSV refusal row. No decoder rewrite needed.

2. **[P3, non-blocking] The b8 specification overstates image-sample avoidance.** [docs/api/spec.md:356](<repo>/docs/api/spec.md:356) promises that parse-only pages decode no image samples. XObjects respect the new flag, but `src/parse/pdf_states/bitmap.h:487–501` unconditionally defilters inline images and retains decoded samples when the filters are transport-only, such as FlateDecode. The new parse-only TSV rows check metadata, so they cannot establish the stated allocation/work guarantee.
   
   **Classification:** documentation overclaim introduced by **4b.2**; inline-image behavior is pre-existing/upstream. **Fix:** narrow the claim to XObjects and record inline-image sample avoidance for 4c/post-v1 under L42.

3. **[P3, non-blocking] Geometry documentation incorrectly fixes the cell size to CropBox.** [include/docling_pdf.h:254](<repo>/include/docling_pdf.h:254), `docs/api/spec.md:427`, and `rust/docling-pdf/src/page.rs:37` say the size is the crop box after rotation. With `page_boundary=media`, `content.pdf` page 2 correctly returns **612 × 792**, while its crop remains **590 × 760**; TSV row 243 already requires this.
   
   **Classification:** introduced by **4b.1**, left inconsistent when **4b.2** added boundary selection; Rust repeats it in **4b.4**. **Fix:** describe the size as the selected page boundary after rotation, CropBox by default.

Existing binaries passed all 214 TSV rows in C, C++, Python and Rust, plus one lifecycle iteration. Rust’s three unrepresentable-enum rows check expectations only, as documented. Ownership, `call_once`, SDK borrowing restrictions, Python owners, Rust lifetimes, and the 66-function binding/export surface showed no further defect.

Corpus parity supports adapter field mapping and default-path equivalence against the same engine. It cannot establish independent decoder correctness or option-combination correctness; the shared text implementation also limits algorithm independence. The 30 `angle`/`rotation` differences are intentional and separately checked against editor rotation.

Not rerun: corpus, sanitizers, full suite, MSRV compilation or platform builds; sanitizer conclusions remain report-based, including the indirect TSan text bite. No files changed.

