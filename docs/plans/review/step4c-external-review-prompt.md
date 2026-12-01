# Step 4c external review prompt (render, eager render, crop, encoded images in C, C++, Python, Rust)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L79, L80** (4c decisions: A1 the `RenderConfig` option set, A2 `EncodedImage` bytes are
  today's legacy bytes with honest enums, A3 RGBA8 only; host b1–b17: eager render as a per-request option of the
  parser engine, renderer engine untouched, no public `RenderContext`, caches certified in place, decoded samples kept,
  same-page concurrency certified under TSan), **L81–L84** (sub-step outcomes and accepted
  deviations), **L70** (the user's principle: "not to change things that don't need changing"), L62 ((3) verification
  budget, (4) `RenderContext`), L63, L54 (SDK borrowing rule), L40, **L42 (port, not bug hunt)**, L60, the step-log row
  "4c", the Post-v1 backlog (B35–B37 are from the 4c scoping).
- `docs/plans/standalone-multilanguage-bindings.md` §4, **§5**, **§8** (closure audit item 2, now with its 4c text),
  §9, **§14 "4c"** (exit, with the L80 amendment).
- `docs/plans/review/step4c-scoping.md` (where it differs from L79/L80, the ledger wins).
- The implementation: `git log --oneline 6c34b22..387f711`, `git diff 6c34b22..387f711 -- . ':!docs/plans'`
  (4c.1 `1fc9245..f7af3f5` render config, crop, eager render in C/C++; 4c.2 `3a282bd..5c85840` encoded images in
  C/C++; 4c.3 `19b6834..814232f` Python and the corpus parity run; 4c.4 `218ffe7..387f711` Rust and final checks). Host
  ledger commits are interleaved and are not part of the implementation.
- Reports: `docs/plans/review/step4c1-implementation-report.md`, `step4c2-…`, `step4c3-…`,
  `step4c4-implementation-report.md`.

## Check
1. **Engine** (`src/engine/docling_threaded_parser.h`, `docling_threaded_base.h`, `docling_threaded_results.h`): the
   eager-render block in the parser worker; its per-worker caches; behaviour unchanged when no eager config is set
   (the legacy pybind11 path and `run_scaling`); failure handling inside the worker (a render failure is a page error,
   never a fatal or a crash); memory held per page.
2. **C ABI** (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`): the render-config handle and every setter's
   validation; `dpdf_page_render_with_config`; native crop (mapping through the crop box, rounding, empty region);
   eager-image reuse only when canvas size and every option match; the decode target derived from the eager scale;
   `keep_image_bytes`, the encoded-image handle, its owned bytes and enums, `MISSING_CONTENT` rules; refusals
   (eager without `renderable`, eager with a crop); the export list.
3. **Same-page concurrency**: spec §1.4's restriction is lifted for C, C++, Python and (4c.4) Rust (`Page: Clone +
   Sync`). Is that sound: no shared mutable state on a page or in the render path reachable from two threads
   (process-wide font resolver, system-font cache, CMYK memo, the eager result fields)? Does the TSan evidence
   (`tests/cpp/test_run_lifecycle.cpp`, the reported bites) cover it, given TSan does not instrument the bundled
   Blend2D/FreeType? Is `encoded_images()` safe from several threads? (L84 (1): Rust's `Sync` covers it on an uncommitted scratch TSan program; the host plans to commit that case in the fix-up round. Say whether the reasoning in `step4c4-implementation-report.md` §3 holds.)
4. **C++ SDK** (`include/docling_pdf.hpp`): `RenderConfig`, `EncodedImage`; the L54 borrowing rule for the new views.
5. **Python** (`src/python/native.cpp`, `docling_pdf/_native.pyi`, `docling_pdf/__init__.py`): the overloads, the
   memoryview owner of `EncodedImage.bytes`, GIL release around rendering, `RenderConfig.crop` copy semantics.
6. **Rust** (`rust/`): every new `unsafe` block and the `Clone + Sync` markers; borrowed views; the regenerated
   bindgen output; MSRV 1.75.
7. **Tests and proofs**: the TSV rows and fixtures (`images.pdf`), rows that pass vacuously (e.g. render options
   only shown accepted, 4c.1 D3), the reduced-resolution contract row, the ASan/UBSan and TSan runs and their bites,
   `tests/test_regression_native_parity.py` (what an exact comparison against the legacy pipeline of the same engine
   proves and does not; the counted CCITT/OTHER labels).
8. **Spec and plan** (`docs/api/spec.md`, the plan's L80 amendments, §8's closure-audit text): consistent with the
   code; the certification reasons for the CMYK memo and the system-font cache hold.
9. **Scope (L42, L60, L63, L70)**: anything added beyond 4c, anything the 4c exit needs that is missing, anything
   deleted that the new API does not replace, over-engineering.

## Caveats known to the host
- Not verified in 4c (L62 (3)): Windows/MSVC, Linux, native x86-64, CI (never run, Q16), the RHEL system-library
  build.
- The renderer engine (`docling_threaded_renderer.h`) and the parser/renderer split are untouched by decision (L60,
  L80); B23 stays unreachable. No public `RenderContext` (L62 (4)). O10/`to_pil()` moved to 5b.
- `EncodedImage` bytes are the legacy bytes by decision (L79 A2); the 9 % of placements with no usable image is B35
  (post-v1), not a 4c defect.
- The parser intentionally has no random-access page reader (L62 directive); do not recommend one.
- Known backlog: B1–B37 in the ledger.
- Classify each finding as introduced by 4c (say which sub-step) / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4c-external-review-codex.md`.
