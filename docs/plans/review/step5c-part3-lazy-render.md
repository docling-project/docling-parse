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

## 6. Fix

Built in `/tmp/step5c3/build-fix` (Release, C API, threaded tests, Python module); Python on a package copy
`/tmp/step5c3/pkg-fix`; the unfixed baseline is agent 2a's build at `ae22c5c` copied to `/tmp/step5c3/base-unfixed`.
Scripts in `/tmp/step5c3/fix/scripts/` (`matrix_new.py`, `matrix_728.py`, `canvas_728.py`, `matrix_cmp.py`,
`timing.py`); 7.28.0 from `/tmp/step5c3/lazy-render/venv-728`, and for the parity run a Python 3.15 venv with
docling-parse 7.28.0 (`/tmp/step5c3/fix/venv-both`).

### Commits

| Commit | Content |
|---|---|
| `46f05a1` `fix(render)` | the fix; `jpx.pdf`; the conformance rows; the runners' messages; `tests/test_regression_lazy_render.py` |
| (this commit) `test(parity)` | `parity.py`'s lazy request, `parity_summary.py`'s line for it; this section |

### The change

One rule picks the decode size for every route: `pdf_state<BITMAP>::decode_shift(image, pixels_per_unit)`
(`bitmap.h`), the reduction shift for a render at that scale (0: full resolution; 0 for every image that is not a
JPEG or JPEG 2000 decoded by its codec, or that has a soft mask, a stencil or `/Indexed`). The parse-time decode
asks it for the eager scale (none: 0); the re-decoder asks it for the render's scale and decodes again whenever the
shift differs from the stored one, finer or coarser. The renderer calls the re-decoder for every bitmap with the
render's scale (0 for the canvas form), so the eager render, `render_full` (lazy and eager pages) and the crop slot
all go through the same call. `redecoded_for` lost its "finer only" test and the stored target it compared against.

Decode-size code paths: **before 2** (the parse-time reduction, only with an eager scale, with its own conditions;
the finer-only re-decode, with a second condition pair in `redecoded_for`), and none on the lazy route (full
resolution, shrunk by the renderer). **After 1** (`decode_shift`, called by the parse-time decode and the
re-decoder; one comparison). No second decode or render path: the later render replays the same instructions in the
same renderer as before.

Outside the brief's file list, comment-only: `src/parse/config.h` (the target's comment), `src/capi/docling_pdf.cpp`
(`dpdf_run_create`'s comment, D-N7 → L236), `rust/docling-pdf/src/run.rs` (`eager`'s doc comment: "a render at
another scale decodes them again"); and `parity_summary.py` (two lines). Stale, not mine to edit: `docs/api/spec.md`
§6 (`dpdf_request_set_eager_render`: "a finer render later decodes it again", D-N7) and §10's `render_after_eager`
row ("the reduced-resolution contract … full-resolution decode").

### Route matrix

`2206.01062.pdf` pp. 1, 4, 5, 9 and `images.pdf` pp. 1, 2 (and `jpx.pdf`), scales 0.5, 1, 2: `render(s)` and
`crop(<whole page>, s)` on a lazy page and on eager pages at 0.5, 1, 2 and in the canvas form (1.5 × the page), each
against eager at s; and the canvas render (1.5 ×) on every route against the eager canvas page.

| | non-zero pairs |
|---|---|
| unfixed | 78 (lazy at every s; coarser after finer on pp. 4, 5, 9; after an eager canvas render; canvas after an eager scale) |
| fixed | **0** (also on `jpx.pdf`) |

Eager at its own config (24 images: each scale and the canvas form) is byte-identical to the unfixed build and to
7.28.0.

### Differences against 7.28.0 (L139, L143; for the owner)

Eager at s, then `get_image(scale=s)`: 0 on every page. Finer after coarser: 0. Lazy: 7.28.0 has no lazy route; the
lazy render now equals eager at s, so 0. Three cases differ, pixels per page:

1. **Coarser after a finer eager render** (7.28.0 drew the finer samples; now the samples of eager at the coarser
   scale):

   | 7.28.0 call | p. 1 | p. 4 | p. 5 | p. 9 | `images.pdf`, `jpx.pdf` |
   |---|---|---|---|---|---|
   | `render_scale` 1, `get_image(scale=0.5)` | 0 | 4,745 | 9,657 | 25,334 | 0 |
   | `render_scale` 2, `get_image(scale=0.5)` | 0 | 6,127 | 9,945 | 26,032 | 0 |
   | `render_scale` 2, `get_image(scale=1)` | 0 | 22,790 | 33,993 | 91,885 | 0 |

   The Docling case (eager at `images_scale` 2, then scale 1) is the third row.
2. **A scale after an eager canvas render** (7.28.0 drew full-resolution samples; now those of eager at s): the old
   lazy counts, `get_image(scale=0.5 / 1 / 2)` after a 1.5 × canvas render: p. 1 221 / 711 / 2,587; p. 4 7,754 /
   23,878 / 78,864; p. 5 10,348 / 36,356 / 124,262; p. 9 26,651 / 97,892 / 341,122; `images.pdf` p. 1 32 / 484 /
   2,052; `jpx.pdf` 219 / 986 / 4,042.
3. **A canvas render after an eager scale render** (7.28.0 re-decoded for the canvas's pixels per unit when finer
   than the eager scale, else drew the eager samples; now full resolution, as an eager canvas render, which is
   unchanged): `get_image(canvas_size=1.5 ×)` after `render_scale` 0.5 / 1 / 2: p. 1 1,521 / 1,521 / 1,521; p. 4
   40,082 / 40,082 / 31,288; p. 5 76,197 / 76,197 / 74,267; p. 9 205,606 / 205,606 / 183,237; `images.pdf` p. 1
   2,208 each; `jpx.pdf` 2,238 each. The other route-free choice (the canvas form decodes for its own pixels per
   unit) would change the eager canvas image, which matches 7.28.0 today.

All differing pixels are inside images. None is accepted here.

### Tests (each fails on the unfixed build)

| Test | fixed | unfixed |
|---|---|---|
| conformance `images.pdf` / `jpx.pdf` `eager 1 1.0` and `1 2.0` (4 rows); `render_after_eager` `1 1 2`, `1 1 3` now `equal equal`, new `1 3 1` on both files (4 rows) | C, comma-locale C, C++, Rust: 1,226 rows, 0 failures; Python 1,252 rows pass | C and C++ 14 failures, Rust 8, Python 8 (the 8 rows) |
| `tests/test_regression_lazy_render.py`: pp. 1, 4, 5, 9, `render(s)` and `crop(<whole page>, s)` on lazy, eager-1 and eager-2 pages equal eager at s, s = 1, 2 (6 cases) | 6 pass | 3 fail (lazy at 1 and 2, eager 2 then 1) |
| `parity.py` (render mode): one request without eager render per document, the first chunk's pages, `render(1)`, `crop(<whole page>, 1)` and on the scale-2 pages `render(2)` against the eager page, byte for byte ("lazy", "lazy_compared") | `2206.01062.pdf`: 9 pages compared, no difference, every other table unchanged | 4 pages differ (p. 9: 97,892 at 1, 341,122 at 2) |

`jpx.pdf` (`make_fixtures.py jpx_pdf`): `images.pdf` page 1's noise as lossless `/JPXDecode`, 72 KB, written only
by its own call (the module's main also rewrites the encrypted fixtures). Also ran on the fixed build: ctest (serial)
14/14, `cargo test` all pass, and in Python the render tests (`test_regression_threaded_render` incl.
`test_rendered_pages_match_groundtruth`, `test_unit_rerender_reduced_bitmaps`, `test_unit_pdf_editor_render`,
`test_regression_composite_font_rendering`, `test_unit_subpixel_stroke_render`, `test_unit_text_render_modes`,
`test_regression_pypdfium_render`) with conformance and the new test: 1,283 passed. Rebuilt after agent 2b's
commits landed and ran again: ctest, the runners, `cargo test`, and conformance, the new test and three render files
(incl. the groundtruth test): 1,269 passed.

### Cost

Lazy render of pp. 1, 4, 5, 9 (sum of the four, one thread, median of 7, two alternating sessions): scale 1
95 → 69 ms, scale 2 102 → 95 ms. Faster: decoding at the reduced size costs less than shrinking the
full-resolution samples in the renderer. The page's parse still decodes at full resolution once; each later render
decodes again (no cache, as the finer re-decode before).

### Not checked

The other regression documents (one parity document run, not the corpus); a JPEG 2000 with the irreversible
wavelet; images drawn rotated or sheared (same rule, conservative extent); the crop slot under two threads (the
existing tests ran); memory held by the re-decoders of lazy pages (a copy of the image item, whose stream buffers
the page shares).

## 7. One decode rule per effective scale (Q93, L242)

Built in `/tmp/step5c3/build-q93` (Release, C API, threaded tests, Python module); Python on a package copy
`/tmp/step5c3/pkg-q93`. "Before" is the build of §6 (`/tmp/step5c3/build-fix`, `/tmp/step5c3/pkg-fix`; no source
file changed since `46f05a1`). Scripts in `/tmp/step5c3/q93/scripts/` (`m728.py` on 7.28.0, `mnew.py`, `tab.py`);
7.28.0 from `/tmp/step5c3/lazy-render/venv-728`.

### The change

The renderer asks the re-decoder for the scale it draws at: the scale for the scale form, and for the canvas form
the canvas size over the page size (the larger of the two axes, the `scale_x_` / `scale_y_` the canvas already
uses). That removes the canvas special case of §6 (`0`, full resolution, for a config without a scale). Nothing
else changes: `decode_shift(image, scale)` (`bitmap.h`) still picks the decode size for the parse-time decode and
every re-decode, and the eager canvas render, which has no parse-time target (its scale depends on each page's
size), is decoded again by its render like any other render at another scale. One code line in
`src/render/blend2d_renderer.h` plus comments (`src/capi/docling_pdf.cpp`).

Decode-size code paths: 1 before (`decode_shift`) with a second input rule for the canvas form (full resolution),
1 after (`decode_shift`, fed the effective scale on every form and route).

**`is_eager`** (`src/capi/docling_pdf.cpp`, reuse of the eager image when the canvas size and options match) is
kept: with the rule, a scale and a canvas of the same size decode for the same scale, so the eager image is the
image either form renders at that size. No case in the matrix below differs. The one theoretical exception: the
canvas form's scale is the rounded size over the page size, which can differ from the scale by up to half a pixel
over the page; an image whose reduced size sits inside that half pixel would decode at another power of two in the
two forms. None of the pages below meets it; not searched for further.

### Route matrix

Scales 0.5, 1, 1.5, 2 and the canvas of each scale's size; on `2206.01062.pdf` pp. 1, 4, 5, 9, `images.pdf`
pp. 1, 2 and `jpx.pdf`. Routes: a lazy page, eager pages at each scale, eager canvas pages at each size (9). Forms
at each size: `render(s)`, `crop(<whole page>, s)`, `render(canvas)`, `render(canvas, crop=<whole page>)`, and at
size 1 `render(RenderConfig())`. Each against the eager-at-s `render(s)`: 1,043 pairs.

| | mismatched pairs |
|---|---|
| before (§6's fix) | 480 (every canvas-form render not cut from an eager image of its size; the scale form on eager canvas pages; `RenderConfig()` against `render(1)`) |
| after | **0** |

§6's matrix script (`/tmp/step5c3/fix/scripts/matrix_new.py`, `matrix_cmp.py`) on the new build: 0 non-zero
pairs.

### Differences against 7.28.0 (L139, L143; classes accepted in L242)

Eager at a scale, rendered at that scale, against 7.28.0's same call: **0 on every page** (all four scales). A finer
render after a coarser eager render: 0. Pixels against 7.28.0 per case (all inside images; `images.pdf` p. 2 holds
no reducible image and is 0 everywhere):

**A. Coarser after a finer eager render** (unchanged from §6; 7.28.0 drew the finer samples):

| eager, then render | p. 1 | p. 4 | p. 5 | p. 9 | `images.pdf` p. 1, `jpx.pdf` |
|---|---|---|---|---|---|
| 1 → 0.5 | 0 | 4,745 | 9,657 | 25,334 | 0 |
| 1.5 → 0.5 | 0 | 4,745 | 9,897 | 25,823 | 0 |
| 1.5 → 1 | 0 | 0 | 19,076 | 41,945 | 0 |
| 2 → 0.5 | 0 | 6,127 | 9,945 | 26,032 | 0 |
| 2 → 1 | 0 | 22,790 | 33,993 | 91,885 | 0 |
| 2 → 1.5 | 0 | 32,214 | 31,609 | 112,227 | 0 |

**B. Canvas after an eager scale render** (`get_image(canvas_size=)` of the size of scale f). 7.28.0 decoded for the
canvas when finer than the eager scale, else drew the eager samples. Now: 0 for a canvas finer than the eager scale
or of its size; a coarser canvas gives A's counts (1 → 0.5 canvas: 0 / 4,745 / 9,657 / 25,334; 2 → 1 canvas:
0 / 22,790 / 33,993 / 91,885; 2 → 1.5 canvas: 0 / 32,214 / 31,609 / 112,227). Before (§6's full-resolution canvas)
up to 341,122 (p. 9, eager 0.5 or 1, canvas of 2's size). B shrank, as L242 expected.

**C. A scale after an eager canvas render** (7.28.0: full-resolution samples; any canvas size f, the count depends
on the scale s only):

| then `render(s)` | p. 1 | p. 4 | p. 5 | p. 9 | `images.pdf` p. 1 | `jpx.pdf` |
|---|---|---|---|---|---|---|
| 0.5 | 221 | 7,754 | 10,348 | 26,651 | 32 | 219 |
| 1 | 711 | 23,878 | 36,356 | 97,892 | 484 | 986 |
| 1.5 | 1,521 | 40,082 | 76,197 | 205,606 | 2,208 | 2,238 |
| 2 | 2,587 | 78,864 | 124,262 | 341,122 | 2,052 | 4,042 |

Before: the same where s differs from f, 0 where s is f (the reuse returned the full-resolution eager image).

**D. The eager canvas image itself** (7.28.0: full resolution; before: 0): the counts of C's row for the scale of
its size (p. 9: 26,651 / 97,892 / 205,606 / 341,122 at the sizes of 0.5 / 1 / 1.5 / 2; L242's estimate was about
98k at 1 and 206k at 1.5).

Worst page: p. 9 in every case (341,122 for C and D at the size of scale 2).

### Tests (each fails without this change)

| Test | after | before (§6's build) |
|---|---|---|
| conformance `render_after_eager` with a canvas `WxH` (the canvas form of that size), new in all four runners: `images.pdf` `1 1 200x200`, `1 200x200 1`, `1 2 400x400`, `1 400x400 2`, `jpx.pdf` `1 1 200x200`, `1 200x200 1` (6 rows; with the existing route rows each row checks eager in one form then a render in the other, and a lazy render, against an eager render in the second form) | C, comma-locale C, C++, Rust: 1,235 rows, 0 failures; Python 1,261 tests pass | 6 failures in each runner |
| `tests/test_regression_lazy_render.py::test_canvas_form_equals_the_scale_form`: pp. 1, 4, 5, 9, the canvas of `render(s)`'s size and `render(s)` on lazy, eager 1, eager 2 and eager canvas pages at the sizes of 1 and 2, against eager at s (10 cases) | pass | 8 fail (the 2 passing: an eager scale page at its own size, cut from the eager image) |

The runners' C and C++ "before" runs use the new binaries with the §6 library (`DYLD_LIBRARY_PATH`), Rust a target
dir linked to it, Python the §6 package copy. Also on the new build: ctest (serial) 14/14; `cargo test` all pass;
Python `test_regression_lazy_render.py` and `test_unit_native_conformance.py` 1,277 passed; the render tests
(`test_regression_threaded_render` incl. `test_rendered_pages_match_groundtruth`, `test_unit_rerender_reduced_bitmaps`,
`test_unit_pdf_editor_render`, `test_regression_composite_font_rendering`, `test_unit_subpixel_stroke_render`,
`test_unit_text_render_modes`, `test_regression_pypdfium_render`): 25 passed.

Spec: §7's canvas sentence states the rule (and the 7.28.0 classes of L242); §6.1's eager row and §10's
`render_after_eager` row (the `WxH` form) follow it.

### Not checked

The rest of the corpus (the gate's parity run renders at a scale); the half-pixel boundary above; canvases whose
aspect differs from the page's (the larger axis decides, as before §6); images in tiling patterns, whose tile
renders use the canvas form and now decode for the tile's scale, as before §6; timing (an eager canvas page now
decodes each reducible image twice, at parse and at render).

## 8. Fix-up after the external review (F1, F2, Q105, L255)

The review (`step5c-part3-external-review-codex.md`) and its validation (`…-validation.md`) found two gaps in §7.

**F1, the reuse.** `is_eager` (`src/capi/docling_pdf.cpp`) reused the eager image for the same canvas size and
options; two configs of one size can draw at other scales (§7's "theoretical exception"), so a request gave other
pixels by route. It now also compares the scale the render decodes for (the scale, or the canvas size over the page
size). `fractional.pdf` (31.99 pt noise on a 200 pt page: 2.0001, 2.001 and a 401 × 401 canvas all give 401 × 401,
2.0001 decodes at 1/4, the others at 1/2): three `render_after_eager` rows, each failing before (3,935 pixels in the
validation's probe), 0 after.

**F2, images in tiling patterns.** A tile renders in the canvas form at its own scale, so from `46f05a1` / `b7f9acd`
an image in a pattern scaled below 1 decoded coarser than at the eager scale, a difference from 7.28.0 on an eager
render rendered at its own scale (L236 (3)). The tile renderer now gets a decode floor, the scale the page draws at
(`decode_floor_`, the page's at every depth: a tile in a tile does not take its parent's, L257), and decodes for the
larger of the floor and its own scale: at the eager scale 7.28.0's choice (the stored samples in a coarser tile, a
finer decode in a finer one, #429).
`pattern_image.pdf` (the noise in a 160-unit cell under `/Matrix [0.5 0 0 0.5 0 0]`), 200 × 200 / 400 × 400:

| route, then render | before (the tip) against 7.28.0's same call | after |
|---|---|---|
| eager 1 → 1 | 10,754 | **0** |
| eager 2 → 2 | 47,283 | **0** |
| eager 2 → 1 (class A) | 14,173 | 7,393 |
| eager 1 → 2 (class E) | 0 | 47,283 |
| lazy, eager 1, eager 2 at 1 and at 2, against each other | 0 | 0 |

**Class E (Q105, accepted by the owner, L255):** inside a tiling pattern, a finer render after a coarser eager
render decodes for the finer scale; 7.28.0 drew the coarser eager samples there, so 7.28.0 is itself
route-dependent (its eager 1 → 2 and eager 2 → 2 differ by the same count). Counts: the validation's fixtures
16,125 and 44,216 pixels at `/Matrix` 0.25 and 0.5 (mean 1, at most 4 of 255; pdfium agrees with docling-pdf);
`pattern_image.pdf` 47,283 of 160,000 (mean 1.24, at most 9 of 255; its noise differs). Corpus: 45 pages in 8
documents draw an image in a pattern, 0 differences on every route (L255).

Tests: `tests/test_unit_pattern_image_render.py` (eager 1 → 1 and 2 → 2 against the SHA-256 of 7.28.0's pixels;
both fail before), `pattern_image.pdf` `eager 1 1.0`, `eager 1 2.0`, `render_after_eager 1 1 2` and `1 2 1` in all
four runners (the route guard; they pass before and after). Spec §7 states the reuse rule, the pattern rule and
class E.
The second fix-up (L257) adds `pattern_nested.pdf` (that pattern in an outer cell under `/Matrix [2 0 0 2 0 0]`)
to the test and the same four rows: eager 1 → 1 failed on the first fix-up (11,801 pixels, at most 9 of 255) and is
0 after; its eager 2 → 1 is class A (11,801).

The third fix-up (Q106, L258) closes the last route difference in a pattern. A cell wider or taller than its step
overlaps its neighbours, and the tile draws the cell's content again shifted by a step (`translated()`,
`src/parse/page_items/render_instructions.h`). The shifted copy of an image dropped the re-decoder, as in 7.28.0,
so it drew the stored samples (those of the eager scale, or full resolution without an eager render) and the routes
differed at one requested scale. The copy now keeps the re-decoder and decodes as the cell itself (fix B, the
owner's choice under the render rule of L258: rendering ahead or later, and at a canvas size or at a scale of the
same size, makes no difference; in doubt, closer to pdfium). `pattern_overlap.pdf` (`pattern_image.pdf`'s pattern,
`/BBox [0 0 240 160]`, step 160) and `pattern_overlap_magnified.pdf` (the cell under `/Matrix [2 0 0 2 0 0]`,
`/BBox [0 0 120 80]`, step 80), differing pixels / largest channel difference:

| fixture, scale | before: lazy vs eager at s; eager at the other scale vs eager at s | after | eager s → s against 7.28.0, after |
|---|---|---|---|
| `pattern_overlap.pdf`, 1 | 4,437 / 2; 4,437 / 2 | 0; 0 | 0 |
| `pattern_overlap.pdf`, 2 | 0; 28,764 / 7 | 0; 0 | 0 |
| `pattern_overlap_magnified.pdf`, 1 | 17,924 / 109; 17,940 / 109 | 0; 0 | 17,940 / 109 |
| `pattern_overlap_magnified.pdf`, 2 | 72,241 / 182; 71,007 / 73 | 0; 0 | 72,241 / 182 |

On the magnified cell the eager render at its own scale differs from 7.28.0 by the owner's choice: 7.28.0 decodes
the cell's image for the tile's scale but draws the spilled copy with the eager samples, so the strip that spills
over is coarser than the cell. Against pdfium (pypdfium2 5.14.0, summed absolute channel differences) 7.28.0 is at
1,480,059 at 1 and 12,521,973 at 2, docling-pdf at 53,808 and 0. The cross-scale calls against 7.28.0's same call
are class A and class E in kind (`pattern_overlap.pdf` eager 2 → 1: 7,091 / 2, eager 1 → 2: 45,614 / 9;
`pattern_overlap_magnified.pdf` 2 → 1: 0, 1 → 2: 72,259 / 170). None of the 213 tiling patterns of the regression
corpus overlaps (the second fix-up check's validation), so no corpus page changes. Tests: the 8 route rows of the
two files in all four runners (7 fail before), `tests/test_unit_pattern_image_render.py` (`pattern_overlap.pdf`
against 7.28.0's hashes; `pattern_overlap_magnified.pdf` against docling-pdf's own, and closer to pdfium than
7.28.0), and rule (b)'s rows `render_after_eager 1 1 200x200` and `1 400x400 2` for the four pattern fixtures (3 of
the 8 fail before, all on the overlapping cells).
