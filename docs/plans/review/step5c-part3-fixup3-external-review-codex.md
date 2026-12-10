**Verdict: APPROVE.**

Both fixes implement L258 correctly. I found no introduced or exit-blocking defect. One upstream issue belongs in the backlog under L42.

1. **P2 should fix — Annotation appearances discard pattern bitmaps.**  
   **Classification: upstream; non-blocking backlog.**

   Evidence: `src/parse/pdf_decoders/page.h:1290` supplies an empty appearance-page dimension, preventing the tile path selected at `src/parse/pdf_decoders/stream.h:1613`. The resulting replayed bitmap instructions are then discarded: `src/parse/pdf_decoders/page.h:1400–1429` transfers shapes, shadings and text, but no bitmaps.

   Reproduction: place the magnified overlapping pattern inside a `/Square` annotation’s `/AP/N`, including an empty `/Shading` resource so its `/Pattern` resources load. Docling-pdf produces white; pdfium paints the pattern, differing on **28,224 pixels** at scale 1. I reproduced the white result in **7.28.0** too. Route equality here is therefore vacuous and does not exercise Q106.

   **Fix later:** preserve appearance bitmap instructions and image rows, initialize the appearance dimensions appropriately, and add a nonblank annotation-pattern route test. Load `/Pattern` independently of `/Shading` (`page.h:1275–1283`).

The requested fixes otherwise check out:

- **Q106:** `render_instructions.h:906` preserves the re-decoder for every translated bitmap. Its closure owns the image by value and retains its buffers (`bitmap.h:626–630`); decoding produces local samples, and render caches remain local to each renderer. I found no unsafe shared mutable decode state.
- **Route equality:** no remaining mismatch was found in the exercised page, nested-pattern, form, soft-mask or crop paths. Canvas/scale form still reaches sample selection through `blend2d_renderer.h:118` and the tile floor at `:4223`; the documented pixel-rounding exception remains applicable.
- **Logging:** `native.cpp:137` initializes the maximum from the first dropped record. Ordinary delivery and overflow retain signed unknown levels. Rust’s existing `Fatal` fallback remains explicitly documented.
- **U1 and documentation:** C, C++, Python and Rust route wiring agrees. The spec and reports match the changes. Stub generation performed entirely in memory was byte-identical.
- **Tests and privacy:** no existing expectation, tolerance or skip was weakened. Pixel hashes are asserted before either optional import, and CI installs pinned pypdfium2. All **30 existing PDF/bin fixtures** are byte-identical. Commit-message and changed-blob privacy scans were clean under L201/L215.

What I ran:

- Focused Python checks: **1,279 passed, 26 skipped, eight file-writing cases deselected**, with bytecode disabled, `-p no:cacheprovider` and memory capture. Both pdfium comparisons ran.
- In-memory overlap probes: **360 route/form/crop comparisons**, including nested patterns, forms, soft masks, overlap on both axes and sheared placement; **48 concurrent renders after parser closure** passed.
- Negative controls: the pre-fix package failed the reported **ten conformance rows** and both magnified-cell tests.
- Log probes: ordinary unknown levels and six overflow cases passed, including signed 32-bit endpoints. The pre-fix package reproduced the `info` overflow defect.
- Live 7.28.0 replay reproduced every committed legacy hash and both pdfium distance constants. Magnified-cell distances improved from **1,480,059 → 53,808** and **12,521,973 → 0**.
- Git status and the inventory of **21,591 protected files** remained unchanged.

Not rerun: fresh builds, full corpus/native conformance, Windows, Rust 1.75 or sanitizers. Annotation-pattern coverage remains limited by finding 1.