# Step 5c part 3 second fix-up: validation of the external review

Validates `review/step5c-part3-fixup2-external-review-codex.md` (REQUEST CHANGES, two findings) against the code at
`b7d9487` (the second fix-up `841a3cf..b7d9487`). I checked every claim against the code and reproduced both findings
without trusting either the review or the fix-up report. No number below comes from the review.

Builds and scratch (all under `/tmp/step5c3/`):

| Name | What |
|---|---|
| `unfixed` | `fixup2val/pkg-unfixed`: agent 2a's binaries at `ae22c5c` (`base-unfixed`; render code as at `46f05a1^`, before part 3's render changes), packaged as in the first validation |
| `pre` | `pkg-11`: render code as at `b2cf657`, before the first fix-up |
| `tip` | `pkg-fixup`: the second fix-up's package copy (`4faf6c8`'s build). For a pattern that is not nested, `07e2d24`'s render code behaves the same way: `9aa2de1` changes only the floor of a tile inside a tile, and a first-level tile gets `decode_scale()` either way |
| `A` | `fixup2val/pkg-a`: a fresh Release build (`fixup2val/build`) of `git archive HEAD` with both fixes below (`fixup2val/proto-log.diff`, `fixup2val/proto-wrap.diff`) |
| `B` | `fixup2val/pkg-b`: the same build with the review's suggested fix for finding 2 (the shifted copy keeps the re-decoder and nothing else) |
| 7.28.0 | docling-parse 7.28.0 in `fix/venv-both`: eager `RenderConfig.scale = r`, then `get_image(scale=s)` (`validate/scripts/f2_728.py`) |

Scripts are in `fixup2val/scripts/`: `make_overlap.py` (the fixtures), `routes.py` (docling-pdf on each route),
`cmp.py`, `pdfium.py`, `overlap_scan.py`, `corpus.py`, `corpus_cmp.py` and `make_page.py`. The log probe is in
`fixup2val/probe/`. Nothing was swapped into `docling_pdf/`, and the tracked tree is unchanged.

## Finding 1: an overflow summary replaces a negative level with `info`

**Verdict: LEGITIMATE-MINOR. The code was already there before part 3 (step 4a's deferred log queue); the contract
it breaks dates from part 3 (Q98, L252: a callback must expect a level it does not know; spec §1.9: "at the highest
dropped level"). It is a gap `4faf6c8` left. Recommendation: fix now with the next fix-up, as P2 and F3 were (a
one-line change). Under a strict reading of L42 it could go to the backlog. That is the host's call; the owner does
not need to decide (no output against 7.28.0 is involved).**

### Code

- `src/python/native.cpp:117`: `dropped_level` starts at `dp::LogLevel::info` (0).
- `:137-138`: `++q.dropped; q.dropped_level = std::max(q.dropped_level, level);`, so the maximum includes the
  starting value.
- `:149` and `:155`: the drain's local copy and the reset both start at `info` again. No negative level can win.
- `docs/api/spec.md:288-289` (open log levels, no sign restriction) and `:483-484` (the summary is "at the highest
  dropped level"). Both line references in the review are right.
- Only Python is affected: C, C++ and Rust deliver directly and have no summary record.

### Reach (missed by the review)

In ABI 1, a higher level number means more severe (`DPDF_LOG_INFO 0` … `FATAL 3`). The library passes on records
"at or above" the set level (`src/capi/docling_pdf.cpp:1160-1188`), and `dpdf_set_log_level` refuses anything below 0
(`:1213`). Python's `set_log_level` takes only a named `LogLevel`. So a negative record reaches the Python callback
only in one of two ways: a newer library sends one whatever the threshold, or another caller in the same process sets
a negative level through the C ABI. On top of that, the queue must already hold 1,024 records. That is narrower than
P2 was.

### Reproduction (`fixup2val/probe/p3.py`, logs `p3-tip.log` and `p3-a.log`)

The first validation's interposer captures the module's callback. The probe queues 1,024 level-1 records, then the
overflow records, then drains:

| overflow levels | `tip` summary | `A` summary |
|---|---|---|
| −1 × 6 | `LogLevel.info` | `LogLevel.unrecognized_-1` |
| −3, −1, −2 | `LogLevel.info` | `LogLevel.unrecognized_-1` |
| −1, 2, −5 | `LogLevel.error` | `LogLevel.error` |
| 0, 1 | `LogLevel.warning` | `LogLevel.warning` |
| −2³¹ | `LogLevel.info` | `LogLevel.unrecognized_-2147483648` |
| −1, 2³¹ − 1 | `LogLevel.unrecognized_2147483647` | the same |

The 1,024 kept records arrive unchanged in every case. The review's case (six records at −1 give `info`) is
reproduced.

### Fix (`proto-log.diff`, +1 / −1 in `src/python/native.cpp`)

```cpp
-        ++q.dropped;
-        q.dropped_level = std::max(q.dropped_level, level);
+        q.dropped_level = q.dropped == 0 ? level : std::max(q.dropped_level, level); // no floor: a newer level may be below info
+        ++q.dropped;
```

The resets at `:149` and `:155` can stay as they are: `dropped_level` is read only when `dropped > 0`.

### Test

No in-repo test can fail before the fix. ABI 1 cannot emit a level below 0, so a test would need a test-only
library call (the same limit as P2's drain conversion). The probe above is the before/after evidence: it fails on
`tip` and passes on `A`, for negative-only and mixed overflow. I do not propose a repo test.

## Finding 2: overlapping pattern cells give route-dependent pixels

**Verdict: LEGITIMATE. The defect comes from upstream: 7.28.0's `bitmap_instruction::translated` drops the re-decoder
too. It became a route difference through the port's lazy route (L236: since `2b2b938`). `46f05a1` made the routes
equal elsewhere but missed the shifted copies, and neither fix-up touched them (`pre` and `tip` show the same counts).
Not introduced by `5e9577d` or `9aa2de1`. Spec §7's "same pixels on every route" is false for these pages today.**

**Recommendation: fix now with fix A below (+7 / −1, two headers).** Fix A makes every route equal and keeps an eager
render at its own scale equal to 7.28.0 byte for byte. Its other effects on these fixtures are class A and class E
differences in kind. Leaving the gap in place would mean keeping a route difference, and L236 makes that the owner's
call. **The review's suggested fix (B) is not enough: it differs from 7.28.0 at the eager scale (see below).** I
recommend one owner question with the picture page (below): A (recommended), B, or backlog. The reason is that both A
and B make class E larger than the owner saw at Q105.

### Code

- `src/parse/page_items/render_instructions.h:894-906`: `translated()` rebuilds the instruction and copies
  `blend_mode_` and `filters_`, but not `redecode_`. 7.28.0 has the same code at the same lines (`v7.28.0`), without
  `redecode_` or `decoded_for_pixels_per_unit_`.
- `:1514-1558`: `iterate_over_content(renderer, dx, dy)` draws translated copies when shifted. The only shifted call
  is the wrap loop in `rasterize_tile`, `src/render/blend2d_renderer.h:4243-4258` (7.28.0: `:4218-4232`, the same
  loop). A cell wider or taller than its step is drawn at offsets of −1, 0 and +1 step.
- `blend2d_renderer.h:3817`: the cell itself is decoded again for `decode_scale()`, which is the larger of the page's
  scale and the tile's own. 7.28.0 (`:3793-3796`) re-decodes only for a finer scale than the eager one.
- So the shifted copy draws the stored samples: on an eager page, those decoded for the eager scale; on a page without
  an eager render, those at full resolution (`bitmap.h:596`; `docling_pdf.cpp:1856` sets the target only for an eager render). That gives other pixels per route at the same
  requested scale.
- The same omission does not affect the other translated kinds: text, shapes and shadings carry no decoded samples, and
  a shifted tiling paint is drawn again by a tile of its own.

### Reproduction (differing pixels / largest channel difference)

Fixtures (`make_overlap.py`, using the committed `noise_jpeg()`; 200 × 200 pt pages):

- `ov_single`: `pattern_image.pdf` with `/BBox [0 0 240 160]`, step 160, the noise at x = 100.
- `ov_nested`: the review's variant of `pattern_nested.pdf`.
- `ov_magnify`: one pattern under `/Matrix [2 0 0 2 0 0]`, `/BBox [0 0 120 80]`, step 80, the noise 64 units wide at
  x = 50. The tile draws at twice the page's scale.

Routes at the same requested scale, per build (lazy means a page without an eager render; e1/e2 means an eager render
at 1 or 2):

| fixture, scale | 7.28.0 e1 vs e2 | `unfixed` lazy vs e_s | `pre` lazy vs e_s / e_other vs e_s | `tip` lazy vs e_s / e_other vs e_s | `A` all routes | `B` all routes |
|---|---|---|---|---|---|---|
| ov_single, 1 | 7,091 / 2 | 7,091 / 2 | 4,437 / 2, 4,437 / 2 | **4,437 / 2**, 4,437 / 2 | equal | equal |
| ov_single, 2 | 45,614 / 9 | 0 | 0, 28,764 / 7 | 0, **28,764 / 7** | equal | equal |
| ov_nested, 1 | 11,844 / 9 | 11,844 / 9 | 7,613 / 7, 7,613 / 7 | **7,613 / 7** (the review's), 7,613 / 7 | equal | equal |
| ov_nested, 2 | 72,241 / 182 | 0 | 0, 72,241 / 182 | 0, **72,241 / 182** | equal | equal |
| ov_magnify, 1 | 17,940 / 109 | 22,155 / 109 | 17,924 / 109, 17,940 / 109 | **17,924 / 109**, 17,940 / 109 | equal | equal |
| ov_magnify, 2 | 71,007 / 73 | 72,259 / 170 | 72,259 / 170, 71,007 / 73 | **72,259 / 170**, 71,007 / 73 | equal | equal |
| `pattern_image`, `pattern_nested` (controls) | 7,393 / 2; 11,801 / 9 at 1 | 7,393; 11,801 | 0 | 0 | equal | equal |

Against 7.28.0's same call (eager r, render s):

| fixture | call | `unfixed`, `tip` | `A` | `B` |
|---|---|---|---|---|
| all three | eager 1 → 1, 2 → 2 | 0 | **0** | ov_magnify: **17,940 / 109; 72,241 / 182**; the others 0 |
| ov_single | 2 → 1 (class A) / 1 → 2 (class E) | `unfixed` 0 / 0; `tip` 2,654 / 2, 16,850 / 9 | 7,091 / 2, 45,614 / 9 | as A |
| ov_nested | 2 → 1 / 1 → 2 | 0 / 0; `tip` 4,231 / 9, 0 | 11,844 / 9, **72,241 / 182** (mean 58 where different) | as A |
| ov_magnify | 2 → 1 / 1 → 2 | 0 / 0 | 17,940 / 109, 71,007 / 73 | 0, 72,259 / 170 |
| controls | every call | as the second fix-up reported | unchanged | unchanged |

Findings from these numbers:

- **Is 7.28.0 route-dependent here?** In its own sense, yes. Its eager 1 and eager 2 differ at every requested scale
  on all three fixtures, as for class A and class E. On top of that it is inconsistent within one image: on
  `ov_magnify` it re-decodes the cell's image for the tile's finer scale but draws the copy that spills over with the
  eager samples. At scale 2 the spilled strip is visibly coarser than the main image (picture page, case 2). pdfium
  draws both parts sharp: against pdfium, 7.28.0 and `A` differ by 72,241 / 182 (mean 26), `B` and `tip`'s lazy route
  by 0.
- **Fix B** (the review's "preserve the re-decoder in translated copies") makes every route equal. But when the tile
  draws finer than the page, it changes the eager render at its own scale (`ov_magnify`), which goes against L139 and
  L236 (3). `B` fails the proposed `pattern_overlap_magnified.pdf` hash test at 1.0 and at 2.0.
- **Fix A** decodes the shifted copy for the page's scale. That is exactly what 7.28.0's stored eager samples are, so
  the eager render at its own scale is unchanged everywhere. The cross-scale calls become each fixture's eager-s
  output. Those are class A (coarser after finer) and class E (finer after coarser inside a pattern) in kind. Class E
  gets much larger than the owner saw at Q105 ("mean 1, at most 4 of 255"): up to 72,241 pixels, at most 182 of 255,
  because 7.28.0 drew the spilled copy at the eager resolution while re-decoding the cell. In this direction `A`
  equals pdfium and 7.28.0's own eager render at that scale.

### Corpus bound

I scanned every tiling pattern reachable from the pages (page resources, forms and annotation appearances, through
nested patterns) in the 10 regression documents that have tiling patterns at all (the first validation's
`any_pattern.txt`). That is 213 patterns, and **none has a cell wider or taller than its step**
(`overlap_scan.py`, which does flag all three fixtures). So no regression page is affected. The bo767 sample was not
checked.

### Fix A (`proto-wrap.diff`, +7 / −1)

```cpp
// render_instructions.h, translated():
       copy.filters_ = filters_;
+      copy.redecode_ = redecode_;
+      copy.wrap_copy_ = true;
// beside set_redecoder:
+    // A copy shifted by a step where a pattern cell overlaps its neighbours: 7.28.0 draws it
+    // with the samples decoded for the page's scale, not the tile's.
+    bool is_wrap_copy() const { return wrap_copy_; }
// members:
+    bool wrap_copy_ = false;
// blend2d_renderer.h:3817, render_bitmap:
-    if (auto redecoded = instr.redecoded_for(decode_scale()))
+    if (auto redecoded = instr.redecoded_for(instr.is_wrap_copy() ? decode_floor_ : decode_scale()))
```

Shifted copies exist only inside a tile, and a tile's `decode_floor_` is always set to the page's scale
(`blend2d_renderer.h:4223`, after `9aa2de1` at every depth), so `decode_floor_` there is never 0. The spec §7 pattern
sentence gains "a copy of the cell shifted by a step (an overlapping cell) decodes for the page's scale". If the owner
chooses B, delete the two `wrap_copy_` parts and keep `copy.redecode_ = redecode_`.

### Test (`proto-fixture.diff`, `proto-wrap-test.diff`)

- Fixtures: `pattern_overlap_pdf()` and `pattern_overlap_magnified_pdf()` in `tests/conformance/make_fixtures.py`.
  They produce exactly the bytes of `ov_single` and `ov_magnify`.
- `slice.tsv`: for each of the two files, `eager 1 1.0`, `eager 1 2.0`, `render_after_eager 1 1 2` and `1 2 1`. These
  8 rows are read by all four runners. **On `tip`, 7 of them fail** in the Python runner (`eager` rows 460, 464 and
  465; all four `render_after_eager` rows). On `A` and `B`, all 8 pass.
- `test_unit_pattern_image_render.py`: 7.28.0's SHA-256 at eager 1 and 2 (ov_single
  `cf4c601e…cc98`, `c15502d6…0977`; ov_magnify `edae5e1a…f428`, `72982130…add2a`; full values in the diff). These
  pass on `tip` and `A` and fail on `B` at both scales: they guard the fix choice.
- From a scratch copy of the tests (`fixup2val/t`) on `A`: `test_unit_native_conformance.py`,
  `test_unit_pattern_image_render.py` and `test_unit_rerender_reduced_bitmaps.py` give **1,279 passed, 26 skipped**.

### No other output changes (`A` against `tip`)

- The 4 committed pattern fixture rows and both hash tests are unchanged. The generators reproduce the committed
  `pattern_image.pdf` and `pattern_nested.pdf` byte for byte.
- The 45 corpus pattern-image pages: 270 renders (lazy, eager 1 and eager 2, each at scales 1 and 2). `A` equals
  `tip` on all 270, every route is equal on both builds, and the 135 eager renders equal the first validation's
  `proto` renders (equal to 7.28.0).
- The Q93 route matrix (`q93/scripts/mnew.py`): **1,043 pairs, 0 mismatched**, and the 364 values against 7.28.0
  equal the second fix-up's (`fixup2/route.json`) one for one.

Not run on `A`: the C, C++ and Rust runners, ctest, Windows and Rust 1.75. The fix is in the shared C++ engine, so the
runners read the same pixels.

## Missed by the review (in its scope)

1. Finding 2's suggested fix is not enough: on its own it breaks 7.28.0 at the eager scale when the tile draws finer
   than the page. The shifted copy must decode for the page's scale (fix A).
2. Origin: the root is upstream, but the route difference comes from the port. It existed before part 3 (`unfixed`),
   `46f05a1` made it smaller without closing it, and spec §7's claim is false for overlapping cells. "Backlog under
   L42" would keep a route difference, which is the owner's call under L236, not a backlog default.
3. Any fix makes class E larger than the owner saw at Q105 (at most 182 of 255 instead of 4 to 9, on synthetic noise),
   and 7.28.0 has a mixed-resolution artifact of its own here. Both are facts for the owner question.
4. Finding 1 can only happen in narrow cases: Python cannot set a level below `info`, and ABI 1 refuses one.
5. Nothing else found in scope. In passing I checked the review's other claims: the line references are right, and
   the 7,613 / 7 and `info` reproductions match.
6. Side effect in scratch only: the fresh configure of `fixup2val/build` reinstalled the externals into
   `/tmp/step5c3/validate/src/externals` (a shared scratch folder, same sources). Repo externals untouched.

## Picture page (local, not committed)

`review/step5c3-lazy-render-evidence/fixup2/index.html`:

- Case 1, `pattern_overlap` at scale 1: 7.28.0, `tip` on each route, `A` and pdfium, with masks against 7.28.0 and
  4x zooms.
- Case 2, `pattern_overlap_magnified` at scale 2: 7.28.0, `tip`, `A`, `B` and pdfium. 7.28.0's coarse spilled strip
  is visible in the zoom.
- The counts for all three fixtures. It also cites 7.28.0's code at `file:line`.

## Summary

| Finding | Classification | Origin | Now or backlog | Owner | Fix | Test |
|---|---|---|---|---|---|---|
| 1 overflow summary loses a negative level | LEGITIMATE-MINOR | pre-existing code (4a); contract from Q98 (L252); a gap `4faf6c8` left | fix now (one line; host's L42 call) | no | +1 / −1, `native.cpp` | out-of-tree probe only (fails on `tip`, passes on `A`) |
| 2 overlapping cells, route-dependent | LEGITIMATE | upstream root (`translated` drops the re-decoder); a route difference since the lazy route, not closed by `46f05a1`; not from either fix-up | fix now with A (recommended); keeping it is a kept route difference | **one question with the picture**: A (7.28.0 at the eager scale, recommended) / B (pdfium-like, differs from 7.28.0 at the eager scale) / backlog; class E grows under A or B | +7 / −1, two headers | 2 fixtures, 8 `slice.tsv` rows (7 fail on `tip`), 4 hashes against 7.28.0 (fail on `B`) |
