# Upstream port: validation of the external review (Codex)

Review: `upstream-port-external-review-codex.md` (HEAD `0ddd431`, 4 findings, REQUEST CHANGES). Rules: L42 (port,
not bug hunt), L276 / Q130 (an output change that equals upstream main is accepted; any difference from upstream
main goes to the owner). Each claim was checked against the code and reproduced on crafted one-page PDFs
(`tests/pdf_builder.py`), with docling-pdf at HEAD (the in-tree binaries, the commit-3 build) and PyPI
docling-parse 7.29.0 (upstream main's code for these files).

| # | Finding | Class | Origin | Critical (L42) | Action |
|---|---|---|---|---|---|
| 1 | Python rejects a newer visibility value | LEGITIMATE | introduced (docling-pdf's binding) | no | fixed (`365364f`) |
| 2 | A zero-area backtracking path counts as an opaque cover | LEGITIMATE-MINOR | upstream (#501) | no | owner question Q-a; recommend backlog |
| 3 | A zero-alpha paint reveals clip-only text | LEGITIMATE-MINOR | upstream (#501) | no | owner question Q-a; recommend backlog |
| 4 | Text-clip classification is quadratic | LEGITIMATE | upstream (#501) | borderline: no on ordinary documents; a hang-class cost from a small hostile file | owner question Q-b; recommend fix now (output-identical) |

## Finding 1: Python, a newer `TextVisibility` value (introduced, fixed)

**Claims checked.** `TextVisibility` is an output value set (spec §8.1 says it may grow, §1.6). C gives the number;
C++'s `enum class TextVisibility : std::int32_t` holds any number (`include/docling_pdf.hpp`); Rust's
`TextVisibility::from_code` maps an unknown code to `Unrecognized(i32)` and `code()` gives it back
(`rust/docling-pdf/src/page.rs`). Python: `TextVisibility(99)` raised `ValueError: 99 is not a valid
TextVisibility` (reproduced). The enum was not in the `_missing_` list, and the cell row getter returned
`static_cast<TextVisibility>(v)` through nanobind's enum caster, not through `output_enum` as the other output
getters do. The reviewer's point that adding it to the list alone is not enough also holds: the helper made the
member with `object.__new__`, which an `int` subclass (`IntEnum`) refuses.

**Fix** (`src/python/native.cpp`): `unrecognized_member` makes the member with `int.__new__(cls, value)` when the
enum is an `int` subclass (so `TextVisibility(99) == 99`, it reads as the plain int, name `unrecognized_99`, the
same object every time, as the other output sets); `TextVisibility` joins the `_missing_` list; a row getter whose
row type is an enum converts through `output_enum`, with an explicit signature so the stub keeps
`def visibility(self) -> TextVisibility` (stub regenerated: identical to the committed `_native.pyi`). The spec's
§1.6 list of output value sets names the visibility (five sets; Rust's `TextVisibility::code()`). C, C++ and Rust
need no change.

**Tests** (`tests/test_unit_native_conformance.py`): `test_a_newer_output_value_keeps_its_number` covers
`TextVisibility` and the plain-int equality; the new `test_a_newer_visibility_in_a_row_keeps_its_number` patches one
entry of a cell table's `visibility` column in memory to 99 and reads the row (`cells[0].visibility is
TextVisibility(99)`), then restores it. Both fail on the old build (2 failed) and pass on the fix's build. On a
fresh Release build of the fix (outside the checkout; the in-tree `docling_pdf/` binaries were **not** replaced, so
they predate this commit): `test_unit_native_conformance.py` (the Python conformance runner),
`test_unit_text_visibility.py`, `test_unit_invisible_text_cells.py`: 1,328 passed, 26 skipped. Pre-commit on the
changed files passes. C, C++ and Rust conformance were not rerun: their code is unchanged.

## Finding 2: zero-area path as an opaque cover (upstream #501)

**Claims checked.** `pdf_state<SHAPE>::is_axis_aligned_rectangle` (`src/parse/pdf_states/shape.h`) drops repeated
points, needs four corners and checks that each of the four edges is horizontal or vertical, but not that they
alternate. `0 0 m 200 0 l 0 0 l 0 200 l f` gives the corners (0,0), (200,0), (0,0), (0,200): edges H, H, V, V,
all pass, and the bounding box 0..200 × 0..200 becomes an opaque cover (`stream.h`, the `f` case,
`add_opaque_cover`). Reproduced: with `BT /F1 12 Tf 72 100 Td (Visible) Tj ET` before it, all 7 glyphs are
`occluded` in docling-pdf and in 7.29.0; the render shows the text (106 dark pixels in the text's box; nothing is
filled). The function and its two callers came with #501 (`git show 074afd4`, not in `2c1d106`); docling-pdf's
copy equals upstream main's (only an unrelated `clear_segments()` line differs in the file).

**Effect.** Classification only: the rectangle test feeds the occlusion covers and the clip's exactness, both used
only for `visibility`; the renderer does not use it. An occluded glyph is skipped by area text queries and by the
documented visibility filter, and splits words and lines. It needs a path that retraces itself along an axis and is
then filled: unusual, not seen in the corpus.

**Fix, if wanted** (one line in the edge loop): require the next edge to have the other orientation (`if(vertical
== same(b.first, c.first)) return false;` with `c` the corner after `b`); with four corners and alternating
non-zero edges the four corners are distinct and the path is a true rectangle. Measured in a scratch build (fixes 2
and 3 together, not committed): the probe page turns `painted`, a real `re` cover stays `occluded`, and on all
6,908 regression pages no char, word or line visibility (or count) differs from HEAD. So the fix changes no
corpus page against upstream main, only crafted input.

**Not critical** (no crash, hang, memory, security or data corruption; text stays in the output with a wrong
label). **Recommendation:** backlog, and report it upstream; a fix now would be a code difference from upstream
main with no corpus effect.

## Finding 3: a zero-alpha paint reveals clip-only text (upstream #501)

**Claims checked.** In `stream.h` (the path-painting, `sh`, `Do` and `EI` cases) the paint is reported to the
text-clip tracker (`tracker.paint` / `paint_everywhere`) before and regardless of its alpha; only the opaque-cover
branch checks `paints_opaquely`. Reproduced with `/G0 << /ca 0 >>` and `BT /F1 40 Tf 72 600 Td 7 Tr (Dream) Tj ET
/G0 gs 0 0 612 792 re f`: all 5 glyphs `painted` in docling-pdf and in 7.29.0; the render is blank (no pixel below
255 in the text's box). The same with `/CA 0` and a stroke (`20 w … re S`). Without the paint they are `clip_only`;
with an opaque paint `painted` (correct). Tracker and these calls are upstream main's code unchanged
(`text_visibility_tracker.h` is byte-identical).

**Effect.** The opposite direction of finding 2: text that shows nothing is labelled `painted`, so a visibility
filter keeps it. Needs mode-7 text and a fully transparent paint over it: unusual.

**Fix, if wanted:** report a paint to the tracker only if a part it uses can leave ink: fill alpha > 0 for fills,
`sh`, images; stroke alpha > 0 for strokes (about 6 lines). Scratch build: the probes turn `clip_only`; 0 corpus
pages differ (above). A complete fix would also treat other zero-ink cases (a soft mask of all zeros, blend modes),
which is more than the review asked.

**Not critical. Recommendation:** backlog with finding 2, report upstream.

## Finding 4: quadratic text-clip classification (upstream #501)

**Claims checked.** `end_text_object` appends one `text_clip_region` per clipping text object to `text_clips`,
which `restore_to` deactivates but never removes; `apply` scans all of `text_clips` for every `clip_only` glyph
(`region.contains(...)`), so the work is (clip-only glyphs) × (text-clip objects). Also `paint` loops over the
active clips for each paint. The file is identical to upstream main.

**Measured** (one page, one Flate content stream of `q BT /F1 12 Tf 7 Tr 72 100 Td (A) Tj ET Q` repeated n times,
default options, HEAD's in-tree build, macOS arm64):

| n | PDF size | parse | peak RSS |
|---:|---:|---:|---:|
| 16,000 | 2.6 KB | 0.20 s | 81 MB |
| 32,000 | 4.5 KB | 0.61 s | 142 MB |
| 64,000 | 8.4 KB | 2.15 s (7.29.0: 2.13 s) | 215 MB |
| 128,000 | 16.3 KB | 8.05 s | 404 MB |
| 256,000 | 31.9 KB | 31.7 s | 718 MB |

Without `q`/`Q` (all clips stay active) 64,000 objects take 8.5 s. Time grows 4× per doubling: by extrapolation a
128 KB file takes about 8 minutes and a 1 MB file hours, with no option, limit or timeout that stops it (none of the
existing caps applies; the API has no page time limit). Memory grows linearly (about 2.8 KB of RSS per glyph, the
cells themselves); the quadratic part is time only.

**Corpus.** A scratch build logged regions × clip-only glyphs per page over all 6,908 regression pages: 8 pages have
text clips at all, the largest product is 4,746 (14 regions × 339 glyphs, `1170211.pdf`): microseconds. No real
page comes near the crafted cost.

**Critical under L42?** Not on ordinary documents (corpus above). On hostile input it is a small-file CPU
exhaustion (a hang in practice), which L42 counts among security problems; L188 deferred new limits, but this needs
no limit: an algorithmic fix changes no output.

**Fix, if wanted:** the regions are recorded in drawing order and do not overlap (text objects do not nest), so
`apply` can find a glyph's region by binary search on its order (`std::upper_bound` on the region begins) instead
of scanning all, giving n log n; `paint` still loops over the active clips (quadratic without `q`/`Q`), which would
need the paints recorded once per clip state instead of per region. Output equals upstream main on every page by
construction; a scaling test (e.g. 64,000 objects under a second) would guard it.

**Recommendation:** fix now as an output-identical difference from upstream main (the code differs, the output does
not), and report upstream; or, if the owner prefers to stay code-equal with upstream, backlog it with the
measurements above.

## Other remarks in the review

- `tests/rendering_regression.py:358` (after a full instruction inequality, equal size, count and types still pass):
  pre-existing, not from this step; the review's strict comparison found no instruction difference. Backlog
  candidate, no action.
- The review's validation table (1,076 references, 7,493 copies, 3 reordered boxes, renders equal) agrees with the
  gate (L277); not rechecked here.

## Owner questions

- **Q-a (findings 2 and 3, visibility misclassifications inherited from upstream #501).** Facts: both reproduce on
  crafted pages in docling-pdf and 7.29.0 alike; neither is a crash or resource problem; fixing both (about 7
  lines) changes no page of the 6,908-page regression corpus, only crafted input, and would make docling-pdf's code
  differ from upstream main. Options: (a) backlog both and report them upstream (recommended: no corpus benefit,
  keeps code equal to upstream); (b) fix now as owner-accepted differences from upstream main.
- **Q-b (finding 4, quadratic text-clip work inherited from upstream #501).** Facts: a 32 KB crafted file takes
  32 s, growing 4× per doubling (hours for 1 MB); the worst real page costs microseconds; the fix changes no
  output. Options: (a) fix now (an algorithmic difference from upstream main, output identical, with a scaling
  test), and report upstream (recommended); (b) backlog with these measurements, as L41's quadratic outline item.
