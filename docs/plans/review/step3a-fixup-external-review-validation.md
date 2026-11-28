# Step 3a fix-up: validation of the Codex check

Validates `step3a-fixup-external-review-codex.md` (APPROVE WITH CHANGES, two P2 findings) against `main` at
`663abb7`. The test under review is `tests/cpp/test_page_finalization.cpp` after `11357fa` (L49). Its purpose is
plan §8 item 5 on the native build: `finalize()` transfers every table and field a finished page exposes, and
nothing reads destroyed state afterwards. Values themselves are compared against the groundtruth by the Python
regression suites. Classification follows L42 (introduced / pre-existing / upstream).

`finalize()` (`src/parse/pdf_decoders/page.h:1539-1569`) does nothing but `std::move` whole containers
(`page_item<PAGE_CELLS>`, `PAGE_SHAPES`, `PAGE_IMAGES`, `PAGE_WIDGETS`, `PAGE_HYPERLINKS`, `pdf_render_instructions`,
`pdf_timings`) and copy scalars (page number, flags, the three `page_frame_*` fields). The plausible defects are
therefore: a missing or misdirected move or assignment, and a move that turns into a copy (guarded by the
`static_assert` in `page_storage.h:15-19`). A sub-element change (one member of every cell, or a rounding) cannot
come from moving a container whose elements are never touched.

## Summary

| Part | Classification | Origin | Action |
|---|---|---|---|
| 1. Page frame unchecked | **LEGITIMATE** | introduced (3a) | **fixed** (frame check on two fixtures) |
| 2a. Three-decimal rounding | OVER-CAUTIOUS | introduced (test choice) | none |
| 2b. Clip and visibility fields omitted | OVER-CAUTIOUS | introduced (test choice) | none |
| 2c. Instructions compared by count | OVER-CAUTIOUS | introduced (test choice) | none |
| 2d. `get_page_shapes().get()` mutates the decoder | NOISE for the test; the in-place rounding itself is pre-existing | pre-existing (upstream docling-parse, `3dd83fc`) | backlog candidate, no fix |

## Finding 1: page frame (LEGITIMATE, introduced)

**Claim.** The only frame value in the snapshot, `to_page_frame_point(10, 20)` (`:210`), is computed after
`finalize()`, so a dropped `page_frame_*` assignment gives the reference and both routes the same wrong frame.

**Evidence.**

- The decoder keeps the frame private (`page.h:206-208`) and exposes no accessor, so the 3a fix-up's `tables()`
  dump could not include it. L49 itself lists "page frame" among the unchecked fields.
- Stronger than Codex states: all four slice pages have `/Rotate 0` and their crop box at the origin (read with
  `qpdf --json=2`, inherited keys followed), so their frame is the identity. No oracle on these pages can see a
  dropped frame.
- Reproduced: a scratch copy of `src/` with the three `page_frame_*` lines removed from `finalize()`, the test as of
  `663abb7` compiled against it: **all four pages pass, rc=0**.

**Fix (test only).** `check_page_frame()` decodes two extra corpus pages, finalizes, and maps the crop box as the
file holds it (hard-coded from `qpdf`) through `to_page_frame_point`. The result must be `[0, 0, width, height]` of
the finalized page dimension, within 1e-6 (it passes at 1e-9). The corpus has no page that is both rotated and
offset (scan of the first page of all 490 PDFs in `tests/data`), so two pages are used:

- `regression/3b2181f5-2213-44d1-8ae8-a7c4cdedbe2d-51.pdf` (3.6 KB): `/Rotate 270`, nonzero delta;
- `regression/rotated_text_01.pdf`: crop box `[122.727, 328.366, …]`, nonzero origin.

Two opposite corners separate rotation from translation for the single-field drops `finalize()` could have. Bites
(scratch copies, one assignment dropped each): angle → FAILED on 3b2181f5, rc=1; delta → FAILED on 3b2181f5, rc=1;
origin → FAILED on rotated_text_01, rc=1; unchanged `src/` → passes. The routes need no frame check of their own:
both go through the same `finalize()`, and their snapshots already compare `to_page_frame_point` with the reference.

## Finding 2: the dump does not see every value

### 2a. Three-decimal rounding (OVER-CAUTIOUS)

True that `page_item<PAGE_CELL>::get()` rounds coordinates (`page_cell.h:292-304`). But a move of
`page_item<PAGE_CELLS>` steals the vector buffer; no element is read or written, so `finalize()` cannot produce a
change below 1e-3. Even if the move became a copy, the implicit copy constructor of `page_item<PAGE_CELL>` copies
doubles exactly. Only a defect `finalize()` cannot have slips through. Exact values are the Python regression
suites' job (purpose above).

### 2b. Clip and visibility fields omitted (OVER-CAUTIOUS)

True that `get()` leaves out `has_clip_bbox`/`clip_x0..clip_y1` (`page_cell.h:176-180`). Dropping one member of
every cell needs a hand-written copy or move constructor that forgets it; `page_item<PAGE_CELL>` has none (only a
user-declared empty destructor, `:188`, so copies are member-wise), and the containers themselves are moved
(`static_assert`). Element members are moved with their element. A wholesale loss of the cell table is already
caught by the cell dump, and clip use on the routes is covered by `coverage::clipping` and the renders. No
plausible `finalize()` defect is missed.

### 2c. Instructions compared by count (OVER-CAUTIOUS)

`instructions` is moved as one `pdf_render_instructions` object. A missing move empties all four vectors (count
catches it); a partial loss would need a custom move in that class. Leaving instructions in the decoder was the
3a.3 bite (heap-use-after-free under ASan), and contents after `finalize()` are compared on both routes through two
renders, `intersects_with`, shape lines and connected boxes. Comparing contents before and after adds nothing a move
can break.

### 2d. `get_page_shapes().get()` mutates the decoder (NOISE for the test; pre-existing in production)

True: `page_item<PAGE_SHAPE>::get()` rounds `x`/`y` in place (`page_shape.h:152-155`), so `tables(*decoder)` rounds
the decoder's shapes before `finalize()`. It changes no outcome:

- the rounding is idempotent, and `snapshot()` calls `page.get(config)` first on every route (`keep_shapes`
  defaults to true, `page_storage.h:606`), so the reference and both routes read the same rounded shapes;
- no query reads `page_shapes`: `intersects_with`, shape lines and connected boxes walk the instructions
  (`page_storage.h:338-526`), and pybind exposes no raw shape accessor;
- a dropped shape move still leaves the "before" dump non-empty and the "after" dump empty.

The in-place rounding is production behaviour, present since upstream docling-parse `3dd83fc` (#214), not a test
artifact. Since nothing reads raw shape coordinates after a `get()`, it is invisible today. A non-mutating dump
would be a one-line copy in the test, but it would only work around production code without changing what the test
proves, so it is not applied.

## Backlog candidates (pre-existing, not fixed, L42)

- `page_item<PAGE_SHAPE>::get()` (`src/parse/page_items/page_shape.h:152-155`) rounds the stored shape coordinates
  in place: a debug read changes state. Not observable today (no reader of raw shape coordinates after `get()`).
  Upstream docling-parse `3dd83fc`. Fix with a local copy when the shape API is next touched.

## Not checked

The fix-up's new check runs only on the direct decode path (the routes share `finalize()`). No sanitizer rerun: the
check reads two scalars and the page dimension of a storage whose decoder is still alive, the same kind of access
the clean 3a.3 run covered. Hyperlinks remain without nonempty data, as already disclosed.
