# Lazy page render differs from the eager render on pages with embedded JPEG images

Read-only investigation (5c part 3, side finding from the Docling integration tests). Built from a clone at
`eebadf9` in `/tmp/step5c3/lazy-render/build` (Release, C API and threaded tests on); Python from a package copy;
docling-parse 7.28.0 in `/tmp/step5c3/lazy-render/venv-728`. Scripts in `/tmp/step5c3/lazy-render/scripts/`
(`old728.py`, `new.py`, `compare.py`, `test_lazy_equals_eager.py`), images in `/tmp/step5c3/lazy-render/out/`, the
prototype fix in `/tmp/step5c3/lazy-render/fix-prototype.diff` (local only).

## 1. Reproduced

`2206.01062.pdf` (`<dataset>/regression/`), pages 1, 4, 5, 9, at scales 1 and 2 (Docling asks for scale 1, then for
`images_scale`; its threaded backend renders eagerly at `render_scale`).

Routes:
- **Eager:** `PageRequest.pages(doc, pages, True, eager=RenderConfig(scale=s))`, then `page.render(s)`.
- **Lazy:** the same request without `eager`; `render(s)`, `render(RenderConfig(scale=s))` and
  `crop(<whole page>, s)` give the same pixels.
- **7.28.0:** `DoclingThreadedPdfParser` with `render_config.scale = s` and `ContentConfig()`, then
  `get_image(scale=s)`, as the Docling backend calls it.

| page | lazy vs 7.28.0, scale 1 | lazy vs 7.28.0, scale 2 | eager vs 7.28.0 |
|---|---|---|---|
| 1 | 711 | 2,587 | 0 |
| 4 | 23,878 | 78,864 | 0 |
| 5 | 36,356 | 124,262 | 0 |
| 9 | 97,892 | 341,122 | 0 |

Lazy against eager gives the same counts. Every differing pixel is inside an embedded image.

Other routes on the unfixed build: a crop on a lazy page has the same pixels as the lazy render (same
`render_full`); eager at 2 then render or crop at 1 equals 7.28.0 with `render_scale` 2 and `get_image(scale=1)`;
eager at 1 then render at 2 equals 7.28.0 with `render_scale` 1 and `get_image(scale=2)`; eager at 0.25 then
`render(1)` equals eager at 1; `decoded_image` is equal on eager and lazy pages for all 30 image rows (it always
decodes at full resolution).

## 2. Root cause

A JPEG's decode resolution depends on whether the request has an eager render, and the render does not undo it.

Eager route:
1. `docling_pdf.cpp:1821-1823`: an eager render at a scale sets `bitmap_target_pixels_per_unit` to that scale;
   without one it stays 0.
2. `bitmap.h:602-617`: with a target above 0, `/DCTDecode` and `/JPXDecode` images decode at a reduced power of two
   (libjpeg's reduced decode; images with a soft mask, a stencil or `/Indexed` are skipped).
3. `bitmap.h:652-668`: adds a re-decoder for later, finer renders.
4. `docling_threaded_parser.h:112-137`: renders these samples into the eager image.

Lazy route:
1. No target, so the images decode at full resolution and get no re-decoder.
2. `render`, `render(cfg)` and `crop` reach `render_full` (`docling_pdf.cpp:533-548`; the crop slot at `:591-606`),
   which replays the stored instructions in a fresh renderer.
3. `blend2d_renderer.h:3805-3813` calls `redecoded_for`, which decodes again only for a finer scale
   (`render_instructions.h:949-952`).
4. So the full-resolution samples are downscaled by the renderer's filter instead of by libjpeg.

Ruled out: no bitmap data, soft mask, resource or colour space is lost; the crop slot, the shared colour step and the
worker caches play no part. Confirmed by eager-at-0.25-then-`render(1)` equalling eager at 1, and by the prototype
fix bringing every count to 0.

## 3. When it came in

- **Upstream:** no. docling-parse #333 added the reduced decode and #429 the finer re-decode; 7.28.0 has no lazy
  route (without a render config, `get_image` raises "Rendered image not available", `pdf_parser.py:1677`).
- **`2b2b938` (3b.1):** `dpdf_page_render` first rendered pages decoded without a target: lazy renders differ from
  7.28.0 from here.
- **`6ec96bb` (4c.1):** added the eager render and its target: eager and lazy differ from each other from here.
- **Recorded as intended:** D-N7 ("none means full resolution"), the plan's §14 4c exit as amended by L80 ("a
  full-resolution decode differs by design"), and the `render_after_eager` conformance rows.
- **Not the cause:** `e55584a` (the crop slot only inherits it), `9f3180e`, the 4e page views, the 3b engine move.

## 4. Why the tests missed it

- Render regression `test_rendered_pages_match_groundtruth`: eager at scale 2 only (the route its references were
  written on). `test_render_reference_documents_from_filenames`: eager, parse output only.
- `test_regression_pypdfium_render` and `pdf_builder.render_results` / `RenderedPage` (most unit render tests): eager.
- `parity.py`: always eager at 1.0 (line 741); its scale-2 `img2` / `pcrop*` are finer renders of eager-1 pages.
- Conformance `render` and `crop` rows: lazy, but `slice.pdf` and `content.pdf` hold no oversampled JPEG.
- Conformance `eager` rows (`slice.tsv` 407-410) assert lazy equals eager byte for byte
  (`test_unit_native_conformance.py:266` and the C and C++ runners): the right check on the wrong fixtures.
- `render_after_eager` (`slice.tsv` 417-418) expects "equal unequal", pinning the difference as the contract.

The test that would have caught it: an `eager` row on `images.pdf` page 1 (256 × 256 `/DCTDecode` noise drawn in
32 × 32 pt, decoded at reduced size at scale 1). The equivalent test fails at scales 1 and 2.

## 5. Proposed fix and test (not applied)

A page without a target decodes each reducible JPEG or JPX image again for the render's scale, at the size an eager
decode at that scale would pick. About 20 lines in three files:
- `bitmap.h`: when the target is 0, the image is reducible, the codec honours the shift and there is no
  `decoded_stream_data`, add a re-decoder with `decoded_for = 0`, returning `decode_samples(image, shift)` when the
  shift is above 0.
- `render_instructions.h` (`redecoded_for`): a `scale_form` flag; with `decoded_for` 0, decode again only for a render
  at a scale (the canvas form keeps full resolution, as its eager decode does).
- `blend2d_renderer.h:3809`: pass `config_.scale > 0`.

Prototype results: every count in §1 is 0; the 36 eager-page images compared are byte-identical to the unfixed build;
Python conformance 1,245 of 1,247 rows pass, the two failures being the `render_after_eager` rows, which change to
"equal equal"; the lazy-equals-eager test passes.

Eager output cannot change: a scale-form eager page keeps the existing re-decoder path, a canvas-form eager page is
excluded by `scale_form`, and parse-only pages and `decoded_image` never use the re-decoder. Effects: a lazy render
decodes each oversampled JPEG once more, at the reduced size; coarser renders of eager pages still reuse the eager
samples, as 7.28.0 does; editor pages (never eager) change the same way.

A weaker one-line alternative: give renderable requests without an eager render a target of 1. Renders at scale 1
and above would match; it still differs below scale 1 and for canvas-size renders, and changes the stored samples.

Tests:
1. Conformance in all four runners: `images.pdf eager 1 1.0` (and at 2.0); the `render_after_eager` expectation
   becomes "equal equal".
2. Regression: on pages with reducible JPEGs (at least `2206.01062.pdf` pages 1, 4, 5, 9), lazy `render(s)` and
   `crop(<whole page>, s)` equal the eager image byte for byte at scales 1 and 2 (fails 4/4 unfixed, passes 4/4
   fixed).
3. `parity.py`: one lazy request per document.

## Not checked

The C, C++ and Rust runners and the full suite on the fix; the other regression documents; JPX images (same path, no
fixture); the fix's extra decode cost.
