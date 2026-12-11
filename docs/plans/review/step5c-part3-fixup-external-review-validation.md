# Step 5c part 3 fix-up: validation of the external review

Validates `review/step5c-part3-fixup-external-review-codex.md` (REQUEST CHANGES, two findings) against the code at
`333af2e` (the fix-up `b2cf657..4693447` plus a docs commit), trusting neither side. Both findings were reproduced;
no number was taken from the review.

Builds and scratch (all under `/tmp/step5c3/`, L215):

| Name | What |
|---|---|
| `pre` | the gate's package copy `pkg-11` (`ec749bf`, render code as at `b2cf657`: before the fix-up) |
| `fixup` | the fix-up's package copy `pkg-fixup` (`build-fixup`, `07e2d24`'s tree) |
| `proto` | `fixupval/pkg-proto`: a fresh Release build (`fixupval/build`) of `git archive HEAD` with the two fixes below (`fixupval/proto.diff`, `fixupval/proto-p2.diff`) |
| 7.28.0 | docling-parse 7.28.0 in the gate's parity venv (`fix/venv-both`), the same calls as the earlier validation (`validate/scripts/f2_728.py`, `fixup/f2/ref728.py`) |

Scripts: `fixupval/scripts/make_nested.py` (five nested-pattern variants), `fixupval/scripts/cmp.py` (differing
pixels against 7.28.0's same call, and lazy against eager), `validate/scripts/f2_new.py` (docling-pdf, every route),
`fixupval/probe/` (P2's callback probe). Nothing in `docling_pdf/` was swapped; the tracked tree is unchanged.

## Finding P1: nested tiles decode for the outer tile's scale

**Verdict: LEGITIMATE. Introduced by the fix-up (`5e9577d`); the defect was already in the earlier validation's
prototype (`validate/proto.diff`: `tile.decode_floor_ = std::max(decode_floor_, own scale)`), which the fix-up
implemented as proposed. An output difference against 7.28.0 at the eager scale, against L236 (3) and spec §7's
"An eager render at a scale, rendered at that scale, is unchanged" (`docs/api/spec.md:879`). Fix now (L42 (a)). No
owner decision: the fix restores 7.28.0's pixels, so nothing different from 7.28.0 is kept.**

### Code

- `src/render/blend2d_renderer.h:116-119`: `decode_scale()` is `max(decode_floor_, own scale)`.
- `:4222`: `tile.decode_floor_ = decode_scale();`, so a tile's floor is its parent's *decode* scale, which in a
  magnified parent tile is the parent tile's own scale, not the page's.
- 7.28.0 (`src/render/blend2d_renderer.h` and `render_instructions.h` at the `7.28.0` version commit): each
  `bitmap_instruction` remembers the scale it was decoded for at parse time (the eager scale) and re-decodes only for
  a finer target (`pixels_per_unit <= decoded_for_pixels_per_unit_` returns nothing). Every tile renderer, at any
  depth, compares its own scale with that stored eager scale. So the rule that matches 7.28.0 at the eager scale is
  "decode for max(page scale, own scale)" at every depth, never the maximum over the ancestors.
- The tile renderer is the only sub-renderer (`rasterize_tile`, `:4216`); Type 3 glyphs and soft masks draw in the
  renderer they are met in. The tile cache is per render (`docling_pdf.cpp:575` builds a renderer per render), so the
  floor cannot go stale across renders.

### Reproduction (differing pixels / largest channel difference against 7.28.0's same call)

`tests/conformance/pattern_nested.pdf` (prototype fixture, below: `pattern_image.pdf`'s pattern inside an outer
80-unit cell with `/Matrix [2 0 0 2 0 0]`, the repo's noise JPEG), 200 × 200 page:

| call | `pre` | `fixup` | `proto` |
|---|---|---|---|
| eager 1 → 1 | 0 | **11,801 / 9** | 0 |
| eager 2 → 2 | 0 | 0 | 0 |
| eager 2 → 1 (class A) | 11,801 / 9 | 0 | 11,801 / 9 |
| eager 1 → 2 | 0 | 0 | 0 |
| lazy against eager 1 and 2, at s = 1 and 2 | 0 | 0 | 0 |

The review's 11,801 and 9/255 are reproduced exactly. `fixup`'s eager 1 → 1 is byte-equal to 7.28.0's eager 2 → 1:
the inner tile draws the outer tile's finer samples. In `proto`, eager 2 → 1 differs from 7.28.0 by the same 11,801
pixels; that is class A (a coarser render after a finer eager render, accepted in kind, L242), and `fixup`'s 0 there
was only a side effect of the defect. Every build is route-independent here.

The five variants from `make_nested.py` (outer m, inner m; the earlier validation's noise):

| outer / inner | eager 1 → 1: `pre` / `fixup` / `proto` | eager 2 → 2 | eager 2 → 1 (class A) |
|---|---|---|---|
| 2 / 0.5 | 0 / **11,098** / 0 | 0 / 0 / 0 | 11,098 / 0 / 11,098 |
| 0.5 / 2 | 16,275 (F2) / 0 / 0 | 0 / 0 / 0 | 16,275 / 0 / 0 |
| 4 / 0.25, 2 / 1, 1 / 1 | 0 / 0 / 0 | 0 / 0 / 0 | unchanged by the fix |

`pattern_image.pdf` (not nested) is the same in `fixup` and `proto` on every call (eager 1 → 1 and 2 → 2: 0; class E
eager 1 → 2: 47,283 / 9, as reported).

### Corpus (cheap bound)

Of the 466 regression documents, 10 hold a tiling pattern at all (the earlier validation's `any_pattern.txt`); in
none does a tiling pattern's resources name another tiling pattern (a qpdf JSON check of those 10; patterns reached
only through a form inside a cell were not followed). The 45 pages in 8 documents with an image in a pattern
(`pattern_count.txt`): `fixup` and `proto` byte-equal on all 135 renders (eager 1 → 1, 1 → 2, 2 → 2), and both equal
7.28.0's (the earlier validation's references) on all 135. So no regression page is affected. The bo767 sample was
not checked.

### Fix (prototyped; `proto.diff`, +2 / −1 in `src/render/blend2d_renderer.h`)

```cpp
-    tile.decode_floor_ = decode_scale();
+    // the page's scale, not this tile's: 7.28.0 compares every cell with the page's decode
+    tile.decode_floor_ = decode_floor_ > 0.0 ? decode_floor_ : decode_scale();
```

The page renderer's floor is 0, so the first tile takes the page's scale and every nested tile keeps it. The member's
existing comment ("a tile's page scale") becomes true. Text to correct with it: the implementation report's fix-up
section (`step5c-part3-implementation-report.md:1434`, "a tile renderer's floor is its parent's `decode_scale()`");
spec §7 needs no change (its last sentence becomes true again). Class E is unchanged.

### Test (fails on `fixup`, passes on `proto`)

- Fixture: `pattern_nested_pdf()` in `tests/conformance/make_fixtures.py` writing `pattern_nested.pdf`
  (`fixupval/proto-fixture.diff`, +25 lines; the generator reproduces the committed `pattern_image.pdf` byte for
  byte, so the noise and builder are the committed ones).
- `tests/test_unit_pattern_image_render.py` parametrized over (fixture, scale) (`fixupval/proto-test.diff`), with
  7.28.0's SHA-256 of the RGBA pixels (eager s, `get_image(scale=s)`):
  `pattern_nested.pdf` 1.0 `063d23e6d2a77e92e8b75c02d9c49a099d298d7f04857142d1077fe3c166db64`,
  2.0 `3e3122ecaf5fa368dd2cdbc03e9cd4eb070b3fac594c0b07b04cfbfb01fbabff`.
  `[pattern_nested.pdf-1.0]` **fails on `fixup`, passes on `proto`**; the other three pass on both.
- Optional, as for `pattern_image.pdf`: route rows for `pattern_nested.pdf` in `slice.tsv` for the four runners (a
  guard only; every build is route-independent here).

## Finding P2: Python drops log records that carry a newer level

**Verdict: LEGITIMATE (minor in practice). Pre-existing code (the deferred Python log delivery, step 4a); the
contract it breaks was written in part 3 (spec §1.6, Q98 "log levels follow Q97", L252), so like F3 the spec sentence
is false for Python today: exit-blocking under the same reasoning that fixed F3 now. Fix now; no owner decision (no
output against 7.28.0 involved).** In practice the wheel ships its own `libdocling_pdf`, so a newer library under an
older module needs a swapped library; F3 had the same reach and was fixed.

### Code

- `src/python/native.cpp:167`: `fn(r.level, text)` casts `dp::LogLevel` through nanobind's closed enum caster.
- `:812-813`: the `_missing_` list (Q94, F3) has `PixelFormat`, `ImageFormat`, `ColorModel`, `EncryptionMethod`,
  `ErrorCategory`, not `LogLevel`.
- `docs/api/spec.md:287-288`: "a callback must expect a level it does not know".
- The synthetic "N log records dropped" record carries the highest dropped level, so it is lost the same way.
- C++ (`static_cast<LogLevel>`) passes the number through; Rust's mapping to `Fatal` is backlog (L252).
- No other Python output enum is still closed against Q94/Q98: the remaining closed ones are inputs (the editor
  sets, `PageBox`, `CellKind`, `TextMode`, `PageBoundary`, `EncryptionAlgorithm`) or closed by Q98
  (`DestinationKind`).

### Reproduction (`fixupval/probe/`)

A small library loaded before the module (`interpose.c`) records the callback the Python module passes to
`dpdf_set_log_callback` and exposes `probe_emit(level, message)`; `p2.py` emits level 1 and level 99 and drains.

- `fixup`: `(LogLevel.warning, 'known warning')`, then an unraisable `ValueError('99 is not a valid LogLevel.')`;
  the level-99 record is lost. Reproduces the review.
- `proto`: `(LogLevel.warning, 'known warning')`, `(LogLevel.unrecognized_99, 'newer level')`.

### Fix (prototyped; `proto-p2.diff`, +2 / −1 in `src/python/native.cpp`)

`fn(output_enum(r.level), text)` and `nb::type<dp::LogLevel>()` added to the `_missing_` list. The stub needs no
change (as for F3). Side effect: `LogLevel(99)` now returns `LogLevel.unrecognized_99` instead of raising
`ValueError`; passing it to `set_log_level` raises nanobind's `TypeError`, as an unknown `PixelFormat` member already
does as an input. Not a regression (before, the value could not be made at all); a candidate for the backlog note
only if the owner wants Python's input enums to report `invalid_argument`.

### Test (fails on `fixup`, passes on `proto`)

`dp.LogLevel` added to the tuple in `test_a_newer_output_value_keeps_its_number`
(`tests/test_unit_native_conformance.py`, `fixupval/proto-p2-test.diff`, one line): fails on `fixup`
(`ValueError`), passes on `proto`. The drain conversion itself needs a library that emits level 99 (test-only API,
as F3's status-99 probe); it was checked with the probe above and is not proposed for the tests.

## Checked on `proto` (proportional, L40)

From a scratch copy of the tests (`fixupval/t`, so the repo's in-tree binaries are not picked up):
`test_unit_native_conformance.py`, `test_unit_pattern_image_render.py` (with the nested rows) and
`test_unit_rerender_reduced_bitmaps.py`: **1,263 passed, 26 skipped**. Not run on `proto`: the C, C++ and Rust
runners, ctest, the route matrix, the corpus render regression and Windows (the fixing agent's job). The `proto`
build links the externals' shared libraries (a scratch configure); the shipped build links them statically.

## Missed by the review (in its scope)

1. P1's root is the earlier validation's prototype, not only the fix-up: the validation's "propagated through
   nested tiles" was tested only on single-level patterns. The fix-up's report repeats it (line 1434).
2. With P1 fixed, class A gains the nested case (eager 2 → 1 in a magnified outer pattern, 11,801 pixels on the new
   fixture); it is class A in kind, so no new owner question, but the counts in the fix-up report's class list do not
   cover it.
3. Nothing else found in scope: the F1 reuse check, F3 and Q104 were not re-examined beyond what P1 and P2 touch.

## Summary

| Finding | Classification | Origin | Now or backlog | Owner | Fix | Test |
|---|---|---|---|---|---|---|
| P1 nested tiles decode for the outer tile's scale | LEGITIMATE | introduced by `5e9577d` (from the validation's prototype) | **fix now** | no (restores 7.28.0) | +2 / −1, `blend2d_renderer.h` | `pattern_nested.pdf` against 7.28.0's hash at eager 1 and 2 (fails at 1.0 before) |
| P2 Python loses a newer log level | LEGITIMATE (minor reach) | pre-existing code, contract from part 3 (L252) | **fix now** (as F3) | no | +2 / −1, `native.cpp` | `LogLevel` in `test_a_newer_output_value_keeps_its_number` (fails before) |

No picture page was made: P1 needs no owner decision.
