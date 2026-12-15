# Step 5c part 3: validation of the external review

Validates `review/step5c-part3-external-review-codex.md` (range `11c323d..9c46f5b`, 3 findings) against the code at
`9c46f5b`, trusting neither side. Every finding was reproduced; none was taken from the review's numbers.

Builds and scratch (all under `/tmp/step5c3/validate/`, L215):

| Name | What |
|---|---|
| `tip` | the gate's package copy `/tmp/step5c3/pkg-11` (`ec749bf`; no source change to `9c46f5b`) |
| `q93` | `/tmp/step5c3/pkg-q93` (`b7f9acd`, the canvas-form rule) |
| `fix` | `/tmp/step5c3/pkg-fix` (`46f05a1`, the first render fix) |
| `unfixed` | `pkg-unfixed`: the `fix` package with agent 2a's binaries at `ae22c5c` (`/tmp/step5c3/base-unfixed`), the build-folder rpath removed |
| `tipcopy` | a fresh Release build of `git archive HEAD` (`src/`, `build/`); every result below equals `tip`'s |
| `proto` | `tipcopy` with the fixes proposed below (`proto.diff`, 21 changed lines in three files); `pkg-proto` |
| `s99` | the tip's Python module with a probe library that reports `DPDF_ERR_IO` as status 99 (`pkg-s99`); `s99fix` the same library with `proto`'s module (`pkg-s99fix`) |
| 7.28.0 | docling-parse 7.28.0 in the gate's parity venv (`/tmp/step5c3/fix/venv-both`, CPython 3.15) |

Fixtures from the review's constructions (`scripts/make_pdfs.py`; 256 × 256 grey JPEG noise, `RandomState(0)`,
quality 90): `pdf/f1.pdf` (drawn 31.99 × 31.99 pt on a 200 × 200 pt page) and `pdf/pat_<m>.pdf` (the noise drawn
128 × 128 pattern units in a 160 × 160 tiling cell with `/Matrix [m 0 0 m 0 0]`, filling the 200 × 200 page;
m = 0.25, 0.5, 1, 2). The noise differs from the reviewer's, so the counts differ; the pattern of zero and non-zero
cells is the same. Scripts: `scripts/f1.py`, `scripts/f2_new.py`, `scripts/f2_728.py`, `scripts/f2_cmp.py`,
`scripts/f3.py`.

## Finding 1: eager reuse makes the output route-dependent at fractional scales

**Verdict: LEGITIMATE. A route-dependence (an L236 bug), not a new output difference. Fix now.**

### Code

`is_eager` (`src/capi/docling_pdf.cpp:548`) reuses the eager image when the rounded canvas size and the options
match. The renderer decodes each reducible image for `config_.scale` in the scale form and for
`max(scale_x_, scale_y_)` (canvas over page) in the canvas form (`src/render/blend2d_renderer.h:3809`), and
`decode_shift` (`src/parse/pdf_states/bitmap.h:637`) switches the power of two where `drawn units × scale` crosses
the halved source size. Two configs with the same rounded canvas can therefore decode at different sizes: 31.99 pt ×
2.0001 = 63.98 px decodes the 256-px image at 64 (shift 2), × 2.001 = 64.01 px and × 401/200 = 64.14 px at 128
(shift 1), and all three give a 401 × 401 canvas (`pixels_for_extent` rounds up). `crop_page_image` goes through the
same `is_eager`. `lazy-render.md` §7 named this as "the one theoretical exception" and did not search for it.

### Reproduction (`scripts/f1.py pdf/f1.pdf`; differing pixels against the lazy `render(2.0001)`, 401 × 401)

| page | `render(2.0001)` | `crop(<whole page>, 2.0001)` | `render(canvas 401 × 401)` against the eager-canvas page |
|---|---|---|---|
| lazy | 0 | 0 | 0 |
| eager 2.0001 | 0 | 0 | **3,935** |
| eager 2.001 | **3,935** | **3,935** | 0 |
| eager canvas 401 × 401 | **3,935** | **3,935** | 0 |

The same request gives different pixels by route, in both directions (the review found the first two rows of the
scale column, 4,122 pixels with its noise). `tipcopy` gives the same table; `proto` gives 0 in every cell.

### Introduced or not

Pre-existing in the reuse: `is_eager`'s size-only test came in with `e55584a` (the crop slot). Before part 3 the lazy
route was route-dependent everywhere (L236); `46f05a1` and `b7f9acd` fixed it for every integral or half-integral
case and left this one. It is part of the L236 fix that part 3 owns (L236 (2): "the fix lands in part 3 at the root
cause"), so it is in scope, and L236 makes a route-dependence a bug, never a design choice.

### Output against 7.28.0 and the corpus

The fix stays inside L242's accepted classes: eager at s rendered at s is unchanged (the reuse still applies), eager
2.001 then 2.0001 decodes for 2.0001 (class A, a coarser render after a finer one), eager canvas then a scale is
class C. No new owner question. Corpus: the gate's parity run renders at scales 1 and 2 only, and at integral
scales on an integral page the two forms' scales are equal, so it cannot hit this case. The case can also come from an
eager canvas render and a scale render of the same size on a page with a fractional extent (A4: 596 × 842 at scale
1 is 1.0012 pixels per unit), where an image sits within 0.12 % of a power-of-two size. Not counted (no cheap
sample); Docling asks for one scale per call, so it reaches neither case on its usual path.

### Fix (prototyped; `proto.diff`, +7 / −1 in `src/capi/docling_pdf.cpp`)

`is_eager` also requires the scale the render decodes for to be equal: `c.scale` in the scale form, else
`max(width / w, height / h)` of the resolved canvas, the value `render_bitmap` uses. A ulp of difference can only
cost a reuse (a fresh render), never a wrong pixel. Spec §7 needs one clause to match (below, "Missed by the
review").

### Test (fails on the tip, passes on `proto`)

A fixture `fractional.pdf` (`make_fixtures.py`: `images.pdf` page 1's noise drawn 31.99 × 31.99 pt on a 200 × 200
page; `images.pdf` cannot serve, as 32 pt puts the boundary at exactly scale 2, a 400-px canvas) and three
`render_after_eager` rows in all four runners: `1 2.001 2.0001`, `1 401x401 2.0001`, `1 2.0001 401x401`, each
`equal equal`. On the tip each row's first check differs by 3,935 pixels; on `proto` all are 0. Not checked: that the
runners parse a fractional `then` scale (the existing rows use integers).

## Finding 2: images in tiling patterns changed against 7.28.0 at the eager scale

**Verdict: LEGITIMATE. Introduced by part 3 (`46f05a1`, then changed by `b7f9acd`). An output difference outside
classes A–D that contradicts L236 (3) ("eager output at the eager scale must not change"). It is not a
route-dependence: every build from `46f05a1` on is route-independent here. Fix now; one smaller owner question
remains (below).**

### Code

A tile is rendered by its own canvas-form renderer (`rasterize_tile`, `blend2d_renderer.h:4199`: `scale = -1`, the
canvas the tile's pixel size), so `render_bitmap` asks the re-decoder for the tile's pixels per pattern unit. The
parse-time decode, as in 7.28.0, uses the eager scale against the image's extent in pattern units (it ignores the
pattern matrix). 7.28.0 re-decoded only for a finer target (#429), so inside a coarser tile it drew the eager
samples. `46f05a1` passed 0 for the canvas form (full resolution in every tile); `b7f9acd` passes the tile's scale, so
a pattern scaled below 1 now decodes coarser than at the eager scale.

### Reproduction (`scripts/f2_*.py`; differing pixels against 7.28.0's same call, 200 × 200 or 400 × 400)

eager at r, then `render(s)`; "lazy" is the lazy page's `render(s)`:

| `/Matrix` m | call | 7.28.0 vs `unfixed` eager / lazy | `fix` (`46f05a1`) | `q93` (`b7f9acd`) and `tip` | `proto` |
|---|---|---|---|---|---|
| 0.25 | eager 1 → 1 | 0 / 2,225 | 2,225 | **3,275** | 0 |
| 0.25 | eager 2 → 2 | 0 / 0 | 0 | **47,125** | 0 |
| 0.5 | eager 1 → 1 | 0 / 4,434 | 4,434 | **10,434** | 0 |
| 0.5 | eager 2 → 2 | 0 / 0 | 0 | **44,216** | 0 |
| 1 | eager 1 → 1 | 0 / 11,098 | **11,098** | 0 | 0 |
| 2 | every call | 0 / 0 | 0 | 0 | 0 |
| 0.25 / 0.5 / 1 | eager 2 → 1 (class A) | 0 / 0 | 0 / 0 / 0 | 3,700 / 12,971 / 11,098 | 2,225 / 4,434 / 11,098 |
| 0.25 / 0.5 | eager 1 → 2 (finer after coarser) | 0 / 16,125 and 44,216 | 16,125 / 44,216 | 37,875 / 0 | 16,125 / 44,216 |

Route check (lazy against eager 1 and eager 2 at s = 1 and 2): `unfixed` differs (the L236 bug); `fix`, `q93`, `tip`
and `proto` are 0 in every cell. The review's tip counts (10,075 / 10,754 at eager 1 → 1) differ by the noise; its
"before the render fix: 0" matches `unfixed`'s eager column. New here: `46f05a1` alone already changed the
eager-scale output (m ≤ 1), which `lazy-render.md` §6's "eager at its own config byte-identical" did not cover
(its fixtures hold no pattern).

### Fix (prototyped; `proto.diff`, +6 / −2 in `src/render/blend2d_renderer.h`)

The tile renderer gets a decode floor, the scale its parent draws at (`decode_floor_`, propagated through nested
tiles), and `render_bitmap` decodes for `max(floor, own scale)`. At the eager scale this is exactly 7.28.0's choice:
the stored shift when the tile is coarser, the finer decode when it is finer (#429). It depends only on the request,
so every route gives the same pixels. The `proto` column shows the result: 0 at the eager scale for every m, routes
equal. Comment in the code: "a tile's page scale: a cell image decodes no coarser (7.28.0)".

### What remains for the owner (L139, L143)

With the fix, the only differences left against 7.28.0 in patterns are in calls at a scale other than the eager
scale:
- **eager 2 → 1** (2,225 / 4,434 / 11,098 at m = 0.25 / 0.5 / 1): class A, accepted in kind (L242);
- **eager 1 → 2, a finer render after a coarser eager render, inside a pattern** (16,125 / 44,216 at m = 0.25 /
  0.5): new. 7.28.0 drew the coarse eager samples there because the tile's target was not finer than the stored
  one, so 7.28.0 is itself route-dependent here: its eager-1 → 2 and eager-2 → 2 differ by exactly these counts. No
  route-independent rule can match 7.28.0 on both, so some difference has to stay. The tip has the same class
  (37,875 at m = 0.25) on top of its eager-scale differences. L243's "a finer render after a coarser eager render: 0"
  holds outside patterns only.

**Owner question (proposed Q105):** accept class E, "inside a tiling pattern, a finer render after a coarser eager
render decodes for the finer scale (7.28.0 drew the coarser eager samples)"? **Recommendation: accept.** It follows
from L236, it is the mirror of class A, it appears only when a later render is finer than the eager one, and it
reached none of the gate's sampled renders. The alternative, keeping the tip's tile-accurate decode and accepting
its eager-scale differences, breaks L236 (3) on Docling's own path and is not recommended.

### Corpus

The gate's parity run (eager at 1 on every page: 4,686 regression pages, 1,779 bo767 sample pages; `render(2)` on
every 7th page, a finer render after eager 1) found every page but the class-4 one identical to 7.28.0. So the
eager-scale difference and class E touched none of the 6,465 pages at scale 1 and none of the scale-2 sample. Eager
at 2 rendered at 2 (Docling's `images_scale`) is not in the parity run; not counted.

### Test (fails on the tip, passes on `proto`)

- **Against 7.28.0:** a fixture `pattern_image.pdf` (`make_fixtures.py`: `pat_0.5`'s construction). Its 7.28.0
  renders at eager 1 → 1 and eager 2 → 2 are added as references to the render groundtruth set the regression
  already compares byte for byte (L139: a new reference written by 7.28.0, nothing adjusted), or the fixture is added
  to the gate's `parity.py` render run. On the tip: 10,434 and 44,216 pixels; on `proto`: 0.
- **Route matrix:** `pattern_image.pdf` `eager 1 1.0`, `eager 1 2.0` and `render_after_eager 1 1 2`, `1 2 1` in all
  four runners. These pass on the tip and on `proto` (the guard that the fix keeps route independence), and they fail
  on `unfixed`.

## Finding 3: Python turns an unknown status into a non-`Error` exception

**Verdict: LEGITIMATE, and worse than the review says. Pre-existing code, but it makes spec §1.6's new Q98 sentence
(part 3, L252) false for Python: exit-blocking. Fix now.**

### Code

`make_error` (`src/python/native.cpp:91`) picks the base `Error` for a code without a subclass, then sets
`_category` through `nb::cast(e.category())`. nanobind's enum caster refuses a value it does not know (only flag
enums pass), and `ErrorCategory` is not among the four enums that get `_missing_` (`native.cpp:810-816`). The
`category` getter (`native.cpp:895`) casts back through the same closed caster. The C++ wrapper keeps the number
(`take_error` → `throw_error`'s `default: throw e;`), and Rust maps it to `ErrorKind::Internal` (`error.rs:54`), as
the spec says.

### Reproduction (`scripts/f3.py`, `Parser().load(<missing file>)`)

| build | result |
|---|---|
| `tip` | `IoError('could not open file: …')`, `category` `ErrorCategory.io` |
| `s99` (the library reports 99) | **not a `docling_pdf.Error`**: a plain `RuntimeError` whose text is `"ValueError: 99 is not a valid ErrorCategory."`. The library's message is lost and `except dp.Error` does not catch it |
| `s99fix` | `Error('could not open file: …')`, `category` `ErrorCategory.unrecognized_99` |

The review traced the cause from the source only. Found here in the source and not run: the same `make_error`
builds `PageResult.error` (`native.cpp:1385`), which would raise from the getter instead of returning the error.

### Fix (prototyped; `proto.diff`, 3 changed lines in `src/python/native.cpp`)

1. Add `nb::type<dp::ErrorCategory>()` to the `_missing_` list (the Q94 mechanism already used for the output
   enums).
2. In `make_error`, use `output_enum(e.category())` instead of `nb::cast(e.category())`.
3. Have the `category` getter return `self.attr("_category")` (already the enum member) instead of casting through C++.
   Not checked: whether the stub generator then writes `-> object`. If it does, add
   `nb::sig("def category(self) -> ErrorCategory")`.

### Test (fails on the tip, passes on `s99fix`)

A Python test next to the existing unknown-value test (`tests/test_unit_native_conformance.py:2127`):
`ErrorCategory(99)` is a member named `unrecognized_99` that is not in `list(ErrorCategory)`. An `Error("m")` whose
`_category` is set to it reads it back through `category`. On the tip the first line raises `ValueError`. The
library-substitution probe above checks the translator path end to end. A test hook in the module that raises a
status 99 would cover it in CI, but that is test-only API and not recommended (L42).

## Checked on `proto` (proportional, L40)

Python `test_unit_native_conformance.py`, `test_regression_lazy_render.py` and `test_unit_rerender_reduced_bitmaps.py`
from the `proto` tree: **1,267 passed, 26 skipped** (the gate: 1,250 conformance + 10 + the rerender file; the 26
C-and-C++-only rows). The render files (`test_regression_threaded_render` incl. `test_rendered_pages_match_groundtruth`,
`test_unit_pdf_editor_render`, `test_regression_pypdfium_render`, `test_unit_subpixel_stroke_render`,
`test_unit_text_render_modes`, `test_regression_composite_font_rendering`): **24 passed**. Not run on `proto`: the C,
C++ and Rust runners, ctest, the Q93 route matrix and the parity run (the fixing agent's job). The `proto` build
links the externals' shared qpdf and libjpeg (a scratch configure); the shipped build links the same versions
statically.

## Missed by the review (in its scope; L42)

1. **Spec §7 says two false things at the tip.** It says "one output size gives one image, whatever the form", but
   the lazy page's `render(canvas 401 × 401)` and `render(2.0001)` differ by 3,935 pixels. That is correct under Q93's
   rule (they draw at 2.005 and 2.0001), so the sentence is wrong, not the code. It also says "an eager render at a
   scale, rendered at that scale, is unchanged", which finding 2 shows is false at the tip. Both get one-clause fixes
   with fixes 1 and 2: the reuse needs the same size, the same scale drawn at and the same options; the sentence on
   patterns becomes true with fix 2, and class E is listed if accepted.
2. **Class E** (finding 2, "What remains"): a finer render after a coarser eager render differs from 7.28.0 inside
   patterns, on the tip as well. L243 and the gate report it as 0.
3. **Finding 3's effect:** the exception is not a `docling_pdf.Error` at all, and its message is replaced (above).

Nothing else found in the code the three findings touch.

## Summary

| Item | Class | Where | Fix | Size | Test (fails before) |
|---|---|---|---|---|---|
| F1 eager reuse at fractional scales | route-dependence (L236 bug); inside classes A–D once fixed | **fix now** (part 3's L236 fix, incomplete) | `is_eager` also compares the scale the render decodes for | +7 / −1, `src/capi/docling_pdf.cpp`; spec §7 one clause | `fractional.pdf`, 3 `render_after_eager` rows × 4 runners (tip: 3,935 px each) |
| F2 pattern images at the eager scale | introduced output difference outside A–D, against L236 (3); route-independent | **fix now** | tile decode floor = parent's scale, `max(floor, own)` | +6 / −2, `src/render/blend2d_renderer.h` | `pattern_image.pdf` against a 7.28.0 reference at eager 1 and 2 (tip: 10,434 / 44,216 px); route rows as a guard |
| F2 class E (finer after coarser, in patterns) | output difference forced by L236; 7.28.0 is route-dependent there | **owner** (Q105; recommend accept) | none: documented class | spec §7 one clause | counts above; 0 corpus pages in the gate's sample |
| F3 unknown status in Python | exit-blocking against part 3's Q98 sentence (pre-existing code) | **fix now** | `ErrorCategory` open (`_missing_`), `output_enum` in `make_error`, getter returns the member | 3 lines, `src/python/native.cpp` | `ErrorCategory(99)` / getter test (tip: `ValueError`); `s99` probe end to end |
| Test hook for a status-99 error in CI | nice to have | backlog | — | — | — |

No finding is WRONG, OVERENGINEERED or NOISE. All three fixes together are 21 changed lines in three files
(`/tmp/step5c3/validate/proto.diff`), plus two fixtures and their rows.
