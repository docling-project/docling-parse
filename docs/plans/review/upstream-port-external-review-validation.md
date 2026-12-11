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

## Fix-up after the owner's answers (L278)

Q131: findings 2 and 3 go to the backlog (B122, B123), no code change. Q132: finding 4 is fixed now, with no
output change.

**`5458838` perf(parse): text-clip visibility in about linear time** (`src/parse/pdf_decoders/text_visibility_tracker.h`).
Three changes, each keeping upstream main's classification rules exactly:

- `apply` finds a clip-only glyph's region by binary search on the regions' ends instead of scanning all of
  them. Regions are recorded at `ET`, text objects do not nest and the show count only grows, so the regions do
  not overlap and their ends increase; at most one region can hold a glyph, the one the search finds. If a stream
  ever broke that order (checked at each `ET`), `apply` falls back to the old scan.
- A paint made while text clips are in force is logged once (box, or "everywhere"), not added to every region in
  force; each region keeps the range of the log made while it was in force (from its `ET` to its restore). A
  prefix count of "everywhere" paints and the range's length give the same 64-paint cap as before (more than 64
  box paints count as painted everywhere), and at most 64 boxes are compared per glyph.
- `restore_to`, which runs before every observed operator, pops the deeper regions off the end of the list of
  regions in force instead of scanning the whole list. A region is made after `restore_to` has removed the
  deeper ones, so depths never decrease along the list and the deeper ones are its tail: the same removals as the
  old `remove_if`.

Memory: one log entry (40 bytes) per paint made while a text clip is in force, instead of up to 64 boxes per
region.

**Cost** (one page, default options, the fix's build against HEAD before it):

| page | before | after |
|---|---:|---:|
| `q BT … 7 Tr (A) Tj ET Q` × 128,000 (16.3 KB) | 8.05 s | 0.60 s |
| the same × 256,000 (31.9 KB) | 31.7 s | 1.20 s |
| `BT … 7 Tr (A) Tj ET` × 64,000, clips left in force (7.7 KB) | 8.5 s | 0.28 s |
| 32,000 such objects, then 32,000 paints (5.0 KB) | 3.40 s | 0.23 s |

The time now grows linearly (2× per doubling); peak memory is unchanged (it is the cells).

**Scaling test** `tests/test_unit_text_visibility_cost.py`: 40,000 clip-only text objects left in force and
40,000 paints (a few KB) must parse in under 3× the same page with `Tr 0` plus 1 s. Before the fix 5.3 s against
0.56 s (fails); after it 0.85 s for the whole test (passes). The bound compares two pages of the same build, so a
slower machine or a sanitizer build scales both.

**No output change, proven:**

- visibility (char, word and line rows, with `rendering_mode`) on all 6,908 regression pages, among them the 8
  pages that use text clips (`2212867.pdf` p1, `1687911.pdf` p23, `1170211.pdf` pp. 2, 4, 6, 10, 11, 15):
  equal to HEAD before the fix on every page;
- 15 crafted pages, equal before and after: this review's probes (findings 2 and 3, their controls, a 64,000-object
  page) and eight tracker cases (70 and 64 far paints at the cap, nested depths, a clip restored before the paint,
  `sh`, a partial hit, two shows in one clipping object, a `BT` inside a `BT`);
- `test_regression_parse.py` and `test_regression_threaded_render.py` on the new references (13), the visibility
  unit files (`test_unit_text_visibility.py`, `_cost`, `test_unit_invisible_text_cells.py`,
  `test_unit_pdf_editor_invisible_text.py`) and the Python conformance runner with its `visibility.pdf` rows:
  **1,347 passed, 26 skipped, 0 failed**; ctest (C, comma-locale C and C++ conformance, threaded) **14/14**.
  Rust was not rerun (no binding change).

**In-tree binaries:** the fix's Release build (built outside the checkout, with `365364f` and `5458838`) is now in
`docling_pdf/` (`_native` and `libdocling_pdf.dylib`, rpath `@loader_path`), so the in-tree binaries match
HEAD's code.

## Fix-up check (Codex, `upstream-port-fixup-external-review-codex.md`)

Verdict APPROVE WITH CHANGES; one finding: the cost test guards a return of only the per-glyph region scan weakly.
It found no classification change in 1,252 crafted and randomized pages.

**Classification: LEGITIMATE, introduced (by the fix-up's test), not critical.** Checked: the `Tr 0` page's 40,000
painted glyphs are compared with up to 16,384 opaque covers (the `0 0 1 1 re f` paints), so the baseline took
0.56 s and the bound (3× + 1 s) allowed 2.7 s. A scratch build of HEAD with only the binary search turned off
(`apply` takes the old scan; never committed) **passes** the committed test (1.18 s): the claim holds.

**`d175b42` test(parse): the text-clip cost test isolates the per-glyph region lookup.** Both pages parse with
`detect_occluded_text=False`, so the bound no longer includes occlusion work; each page counts its best of three
parses; the bound is `clipping < 2 × ordinary + 0.25 s`. A second test times the lookup alone: `q BT /F1 12 Tf 7 Tr
72 100 Td (A) Tj ET Q` × 64,000, never painted (in the old scan every glyph scans all regions), against the same
page with `Tr 0`.

| build | many clips in force + paints | lookup alone (64,000) |
|---|---|---|
| HEAD | 0.28 s vs 0.29 s: pass | 0.28 s vs 0.27 s: pass |
| HEAD with the old scan only (scratch) | pass | **1.78 s vs 0.28 s (bound 0.80 s): fail**, twice |
| before the fix (the gate's build) | **5.2 s vs 0.28 s: fail** | **1.95 s vs 0.27 s: fail** |

On HEAD the file takes 3.4 s, passing on three serial runs and once beside eight busy CPU loops (3.6 s). The
first test still guards the paint log and the restores; the second the lookup.
