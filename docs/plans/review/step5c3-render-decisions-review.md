# Page-render pixel decisions: inventory for the owner's re-review

Read-only review at `b7d9487` (branch `docling-pdf`). It lists every decision about page-render pixel differences
against docling-parse 7.28.0, how each led to the next, and whether one cause explains them. Out of scope: the
`decoded_image` questions (Q74–Q76, part 2). The side-by-side picture page is
`review/step5c3-lazy-render-evidence/render-review/index.html` (local, not committed). Sources: `LEDGER.md`,
`review/step5c-part3-lazy-render.md` §1–§8, spec §7 and §10, the part 3 implementation report's fix-up sections,
the three part 3 validations (the last one, `…-fixup2-external-review-validation.md`, is not yet committed), the
rev 2 plan's D-N7, audit 1 §2.2.

Words used here:
- **route**: how a page got to a render at scale s. *Ahead* (eager): the render config given at load, the page
  fetched with its image. *Later* (lazy): loaded without a render, rendered afterwards. *Ahead at r, later at s*:
  an eager render at one scale, then a render at another.
- **anchor**: an eager render at scale r, fetched at that same scale r. This is Docling's path and the route the render
  references were written on.
- **decode size**: JPEG and JPEG 2000 images can be decoded at 1/2, 1/4 or 1/8 of their size when they are drawn
  smaller than their samples (upstream #333). Which size an image is decoded at is what every decision below is about.

## 1. What 7.28.0 does (tag `v7.28.0`)

1. **The decode size is fixed at load from the eager config.** `src/pybind/docling_threaded_renderer.h:68-81`: only
   an eager *scale* sets `bitmap_target_pixels_per_unit`; an eager *canvas size* leaves it 0 (full resolution).
   `src/parse/pdf_states/bitmap.h:601-616` decodes reduced for that target; `:648-668` (`set_redecoder` at `:653`) adds a re-decoder only when
   it reduced.
2. **A later render re-decodes only when finer.** `src/render/blend2d_renderer.h:3791-3799` asks
   `redecoded_for(pixels_per_unit)`; `src/parse/page_items/render_instructions.h:949-952` returns nothing when the
   render is not finer than the load-time target. So a coarser later render draws the finer load-time samples, and
   after an eager canvas render every later render draws full-resolution samples.
3. **A later render replays the stored instructions** in a fresh renderer (`app/pybind_parse.cpp:708-728`,
   `render_image`), called by `docling_parse/pdf_parser.py:1719-1735` (scale) and `:1737-1748` (canvas size);
   `get_image` returns the eager image only for the eager scale or canvas size (`:1769-1807`).
4. **No lazy route.** Without a render config `get_image` raises "Rendered image not available"
   (`docling_parse/pdf_parser.py:1677-1682`).
5. **Tiling patterns.** A tile is rendered in the canvas form at its own scale (`blend2d_renderer.h:4177-4235`), so
   it re-decodes only when the tile draws finer than the load-time target. A cell wider than its step is drawn again
   shifted by a step (`:4218-4232`); the shifted copy is made by `bitmap_instruction::translated`
   (`render_instructions.h:894-906`), which does not copy the re-decoder, so the copy always draws the load-time
   samples, even where the unshifted cell was re-decoded.

So in 7.28.0 the pixels of a render at scale s depend on the scale (or canvas) the page was loaded with. That is
true for every page with an oversampled JPEG or JPEG 2000 image (no soft mask, no stencil, not `/Indexed`). On all
other pages, and on the anchor, the route does not matter.

## 2. The decisions

"Owner" means the owner answered; "owner (rec.)" means as the host recommended; "host" means the host decided alone
(L143 lets the host fix bugs that restore 7.28.0, but no difference from 7.28.0 may be host-accepted).

| # | Id, date | Who | What was decided or accepted | Numbers given at the time | Commit | Changed / changed by |
|---|---|---|---|---|---|---|
| 0 | D-N7 (rev 2 plan, 2026-11-20); L47 (3), L80, L81; 4c.2 note `041c093` | plan text, host | The decode size is a decode option from the eager config, "none means full resolution"; a finer later render decodes again, a coarser one reuses the stored samples (7.28.0's behaviour copied, plus a lazy route at full resolution) | eager 1 then render 2 equals eager 2 byte for byte (L81) | `2b2b938` (lazy route without target), `6ec96bb` (eager target) | superseded by #4 (L236 calls it "planning text, not an owner decision") |
| 1 | L139, 2026-12-04 | owner | Fidelity: "must match docling-parse to the letter and the pixel, or explain very well why it differs"; references are never adjusted | — | — | the rule every later row is checked against |
| 2 | L143, 2026-12-04 | host | No difference is host-accepted; every new one goes to the owner | — | — | — |
| 3 | audit 1 §2.2 and the 5a/5b/5c parity runs | (measurement) | No render decision: eager scale 1, crop and the scale-2 re-render of eager-1 pages are byte-identical on 4,685 of 4,686 regression pages and 1,778 bo767 pages. "Class 4" there is a docling-core image-size guard, not a pixel difference | 4,685 / 4,686 identical | — | baseline; parity always renders on the anchor or finer-after-coarser, both route-free in 7.28.0 |
| 4 | L213 (2), 2026-12-08 | owner (rec.) | The raw widget box that drives drawing stays as stored, so rendering is unchanged against 7.28.0 (ordering it: backlog B102) | — | — | kept 7.28.0's pixels |
| 5 | L194 (D12), 2026-12-08 | owner | `page.crop(rect, scale)` cheap at any scale: cut from the eager image at the eager scale, else one render slot per page; pixels identical to `render(crop=…)`; never interpolated | crops 0 of 33 pages differ (L223) | `e55584a` | the slot becomes one of #6's routes |
| 6 | L236 (Q92), 2026-12-09 | owner (rejected the question's premise) | Same page, scale and options give the same pixels on every route (lazy, eager at s, eager at another scale, crop slot). An eager render at the eager scale must not change; any other difference against 7.28.0 goes to the owner | lazy vs 7.28.0 on `2206.01062.pdf` pp. 1, 4, 5, 9: 711 to 341,122 pixels, all inside images; eager vs 7.28.0: 0 | `46f05a1`, `fb20722` | overrides #0; creates classes A–C |
| 7 | L240, 2026-12-09 | host | First fix: one `decode_shift` for every route; the canvas form kept full resolution (so the eager canvas image stays equal to 7.28.0). Lists A (coarser after finer), B (canvas after eager scale), C (scale after eager canvas); opens Q93 | route matrix 78 → 0 mismatched; A up to 91,885 (p. 9, 2 → 1); B up to 205,606; C up to 341,122 | `46f05a1` | changed by #9 |
| 8 | L241, 2026-12-09 | host | Found: `is_eager` reuses the eager image when only the output size matches, so a lazy `render(RenderConfig())` and `render(1.0)` differ. Added to Q93 as case D | — | `b507e5c` (spec) | joins #9 |
| 9 | L242 (Q93), 2026-12-09 | owner (rec., option 2) | One decode rule per effective scale: every render, either form, every route, decodes for the scale it draws at (canvas size over page size). Accepted against 7.28.0: A, B (now only coarser canvases), C, and **D: the eager canvas image itself changes** (7.28.0: full resolution). Rejected: option 1 (two images per size), option 3 (full resolution everywhere, losing #333) | D estimated ~98k pixels at 1, ~206k at 1.5 (p. 9); shown with the first picture page, "none visible at 1x" | `d96d3bd` | changes #7; side effect in tiles → #11 |
| 10 | L243, 2026-12-09 | host | #9 implemented; measured | 1,043 route pairs 480 → 0; anchor vs 7.28.0 0 at four scales; A up to 112,227 (2 → 1.5); C and D 26,651 / 97,892 / 205,606 / 341,122 at 0.5 / 1 / 1.5 / 2 (p. 9) | `d96d3bd` | — |
| 11 | L255 F1, 2026-12-09 | host | Bug in #6's implementation: a canvas and a scale of the same rounded size draw at other scales, so the size-only reuse gave route-dependent pixels. `is_eager` now also compares the decode scale | `fractional.pdf`: 3,935 pixels → 0 | `5e9577d` | no trade with #1 |
| 12 | L255 F2, 2026-12-09 | host | Bug from #7/#9: tiles render in the canvas form at their own scale, so an image in a pattern under a shrinking `/Matrix` decoded coarser than 7.28.0 **on the anchor**. Fix: a tile decodes no coarser than the page's scale | `pattern_image.pdf` anchor vs 7.28.0 10,754 / 47,283 → 0 | `5e9577d` | restores #1 on the anchor; creates class E |
| 13 | L255 Q105, 2026-12-09 | owner (rec.) | **Class E accepted:** inside a pattern, a finer render after a coarser eager render decodes for the finer scale; 7.28.0 drew the coarse eager samples (7.28.0 is route-dependent there) | up to 44,216 pixels, mean 1, at most 4 of 255; pdfium agrees with docling-pdf; 45 corpus pages in 8 documents draw an image in a pattern, 0 differences on every route; picture page `q105/` | — | — |
| 14 | L257 P1, 2026-12-09 | host | Bug from #12: a tile inside a tile took its parent tile's floor. Every tile now takes the page's floor | nested fixture 11,801 / 9 of 255 → 0 on the anchor | `9aa2de1` | restores #1 on the anchor |
| 15 | Q106 (second fix-up validation, finding 2), 2026-12-09 | **owner said "fix B"; not recorded**, under re-review | Overlapping pattern cells: the shifted copy loses the re-decoder (inherited from 7.28.0, `render_instructions.h:894-906`), so routes differ today (spec §7's claim is false there). Options: **A** (+7 / −1) the shifted copy decodes for the page's scale: all routes equal, anchor equal to 7.28.0 byte for byte, including 7.28.0's coarse spilled strip; **B** (the reviewer's) the copy keeps the re-decoder: all routes equal, matches pdfium, but on a magnified tile the **anchor differs from 7.28.0**; **backlog**: keep the route difference | today `tip` lazy vs eager up to 72,259 / 170; A: class E grows to 72,241 pixels, at most 182 of 255; B vs 7.28.0 on the anchor (`ov_magnify`): 17,940 / 109 at 1, 72,241 / 182 at 2; 213 patterns in the 10 regression documents with patterns: none overlaps | none yet (prototypes in `/tmp/step5c3/fixup2val/`) | B would be the first choice that breaks #1 on the anchor besides #9's D |

## 3. Causal chain

1. The plan (#0) copied 7.28.0's load-time decode size and added a lazy route at full resolution. Lazy renders
   differed from eager ones from `2b2b938` / `6ec96bb`; no test rendered lazily on a page with an oversampled JPEG.
2. Docling's integration tests found it. The owner answered Q92 with a rule (#6) instead of a choice. Because 7.28.0
   is itself route-dependent (§1, points 1–2), no build can satisfy #1 on every route and #6 at once. The host kept
   the anchor equal and listed the other routes (A–C).
3. The first fix (#7) kept the canvas form at full resolution to keep the eager canvas image equal to 7.28.0. That
   made B large and left the size-only reuse inconsistent (#8). Q93 (#9) chose one rule per effective scale; the
   price was D, the only accepted change on an eager route at its own config.
4. Applying #9's rule inside tiles (which render in the canvas form) changed the anchor in patterns (#12). That was
   a side effect, not a rule conflict. Its fix (a floor at the page's scale) restored the anchor, and then 7.28.0's
   route dependence inside patterns showed up as class E (#13).
5. The floor's first form missed nested tiles (#14). Checking that fix found the shifted copies (#15): 7.28.0 is
   route-dependent there too, and also mixes two resolutions inside one image. Q106 again asks which route to match.
6. F1 (#11) is outside this chain: a rounding gap in the reuse test, found by review.

## 4. The hypothesis

*L139 (match 7.28.0 to the pixel) and L236 (same request, same pixels on every route) conflict wherever 7.28.0 is
itself route-dependent, so every fix trades one rule for the other, which is the drift.*

**Supported for the owner questions, not for the fix-ups.**

- Every owner question (Q92, Q93, Q105, Q106) sits exactly where 7.28.0's pixels at scale s depend on the load-time
  scale (§1): coarser after finer, canvas forms, tiles, shifted tile copies. Where 7.28.0 is route-free (the anchor,
  finer after coarser outside patterns, pages without an oversampled JPEG or JPEG 2000), nothing was ever asked,
  and the parity runs show 0 differences.
- The three host fix-ups F1, F2 and P1 are not trades. They are gaps in implementing #6 and #9 (rounding, tiles,
  nested tiles). Two of them (F2, P1) had broken #1 on the anchor and only restored it.
- The trades were settled by an unwritten third rule: *the anchor stays byte-equal to 7.28.0; every other route takes
  the anchor's value at the requested scale.* All decisions follow it except #9's D (the eager canvas image changed,
  chosen by the owner with the picture page) and, if confirmed, Q106's B.

**The cause in short:** 7.28.0 decides each image's decode size once, at load, from the eager config, and later
renders only ever decode finer (and its shifted tile copies never re-decode). Its pixels are therefore a function of
the load config *and* the request, while L236 demands a function of the request alone. Every place where that hidden
load-time state reaches the pixels (coarser renders, canvas forms, tiles, nested tiles, shifted copies) has surfaced,
one at a time, as either a question or a bug. The rules did not drift; the set of places where they collide was
found piece by piece.

## 5. What each open option costs (Q106, under re-review)

| Option | Same pixels on every route (L236) | Anchor equal to 7.28.0 (L139) | Against pdfium | Corpus pages affected |
|---|---|---|---|---|
| A (shifted copy decodes for the page's scale) | yes | yes, byte for byte, including 7.28.0's coarser spilled strip on a magnified tile | the strip stays coarser (72,241 / 182 at scale 2 on `ov_magnify`) | 0 of the regression corpus (no overlapping cell in 213 patterns); bo767 not scanned |
| B (shifted copy keeps the re-decoder) | yes | no on a magnified tile (`ov_magnify`: 17,940 / 109 at 1, 72,241 / 182 at 2); equal on the other fixtures | equal | the same 0 |
| backlog | no (lazy vs eager up to 72,259 / 170 on fixtures; spec §7's sentence stays false) | yes | — | the same 0 |

Under A and under B, class E grows from "at most 4 of 255" (as shown at Q105) to at most 182 of 255 on synthetic noise.

**Recommendation (this review's, separate from the facts):** write the third rule of §4 down as the owner's rule, so
future cases are settled without a question: "L139 binds on the anchor; elsewhere L236 binds, and a route takes the
anchor's value at its scale". Under that rule Q106 is A; B would need its own explicit exception to L139 ("match
pdfium where 7.28.0 mixes two resolutions in one image"), like D.

## 6. Measured for this review (HEAD `b7d9487`, built fresh; scratch in `/tmp/step5c3/review/`)

- **Every case on the picture page:** HEAD gives the same pixels on every route, except Q106's fixtures (as the
  validation found: `ov_single` 4,437 / 2 at scale 1, `ov_magnify` 17,924 / 109 at 1 and 72,241 / 182 at 2 between
  routes). HEAD equals 7.28.0 on the anchor in every case. Prototypes A and B are route-free on all Q106 fixtures;
  B differs from 7.28.0 on the anchor of `ov_magnify`.
- **7.28.0 is route-dependent in every case where HEAD differs from it**, by the same count: on the fixtures and
  pages of classes A–E, F1's `fractional.pdf` (a 401 × 401 eager canvas, then scale 2.0001: 4,037 pixels, at most
  52 of 255), the nested pattern and Q106's cells. HEAD's difference from 7.28.0 on a route is 7.28.0's own
  difference between that route and the anchor.
- **Corpus reach (classes A–D).** A parse-only scan of the 466 regression documents (4,686 pages) with HEAD's size
  rule finds 661 pages in 161 documents with a JPEG or JPEG 2000 image decoded reduced at scale 1, and 623 pages in
  148 documents whose decode size differs between scales 1 and 2 (an upper bound: soft masks and stencils, which
  never reduce, are not visible to the scan). In a random sample of 20 of these pages (outside `2206.01062.pdf`):
  15 differ in 7.28.0 between eager 1 and eager 2 then 1 (class A) and between eager 1 and an eager canvas then 1
  (class C), from 7,840 to 182,054 pixels, with **largest channel differences up to 219 of 255** (inside images).
  The records for A–D gave pixel counts only; the first picture page said "none visible at 1x". On all 20, HEAD
  equals 7.28.0 on the anchor and is route-free.
- **Class E and Q106 on the corpus:** one of the 45 pattern-image pages shown, 0 on every route in both libraries;
  no regression page has an overlapping cell (the validation's scan).

## 7. Not checked

- How many bo767 pages have an overlapping pattern cell, or a reducible JPEG.
- Whether the largest channel differences on real pages are visible at 1x (the page shows 4x zooms of three sample
  pages; no viewing test).
- Canvases whose aspect differs from the page's; rotated or sheared images.
