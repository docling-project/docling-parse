# Audit 6c: rotated text cells and `BoundingRectangle`

> **Note (2026-12-08, L196).** The owner chose A and B of §5 for v1 (L195 (6)): re-sort the axis box after `/Rotate` 90/270, a check row in all four runners, and spec §8.1 on corners and the box. No quad type. B74 is widened.

Owner's question: "How are rotated text cells represented now? Old docling-parse was able to do that. And where did
`BoundingRectangle` use go?" Read-only audit, 2026-12-08, repo HEAD `935ffe2`, fork base `2c1d106` (= 7.28.0).
Probes: `bench/audit-6c/` (see its `README.txt`). They reuse the audit-1 environments: the HEAD wheel (built from
`80969cf`; no code change since `c002716`, so it equals HEAD's code) and the PyPI 7.28.0 wheel with docling-core,
side by side. The 7.28.0 wheel's `pdf_parser.py` is byte-identical to `2c1d106:docling_parse/pdf_parser.py`.

## Verdict in brief

- **Nothing about rotation is lost.** The engine is unchanged. It still computes four corners per cell from the
  text matrix and the CTM. All four bindings hand out all eight corner values, plus the text direction and the
  rendering mode. On rotated cells the corners are bit-for-bit the same as 7.28.0's `BoundingRectangle` (§2.3).
- **What went away is the helper type**, not the data: docling-core's `BoundingRectangle` with `angle`,
  `angle_360`, `width`, `height`, `centre`, `to_polygon()`, `to_bounding_box()`, `to_top_left_origin()`. HEAD has
  eight plain columns and no quad type. The corner order (which edge is the baseline) is not documented in the spec.
- **One real defect, wider than recorded.** The new public axis box `x0 y0 x1 y1` is wrong on pages with
  `/Rotate 90` or `270`: **every** char cell there has `y0 > y1` or `x0 > x1` (106,774 of 106,774 in the corpus),
  plus some word and line cells. 7.28.0 never showed this value to Python users. Backlog B74 records it as one
  form-field cell; that under-states it (§2.4).
- Parity runs and the reference conversion compared **all eight corners**. They never compared the axis box
  columns, so nobody saw the defect (§4).

## 1. 7.28.0 (`2c1d106`)

**Engine.** Each glyph gets a rectangle in glyph space, which is then mapped through the text matrix and the CTM
(`src/parse/pdf_states/text.h:1360-1420`, `compute_rect`). Corner order: `r0` = baseline start, `r1` = baseline end
(along the advance), `r2` = top end, `r3` = top start. They are stored at `text.h:803-812`. The axis box `x0…y1` is
the min/max of those corners (`text.h:919-925`, `compute_bbox` at `:1499-1520`). Direction: `left_to_right` from
the text's script (`text.h:629`, `:660`).

**Word and line building kept rotated quads.** `append_cell` (`src/parse/page_item_sanitators/cells.h:1349`)
projects all eight corners of both cells onto the first cell's writing axis and its normal. It writes back the
smallest rectangle aligned with the text, so the quad stays rotated (`:1406-1462`). Then it re-derives `x0…y1` from
the corners (`:1463-1470`).

**`/Rotate`.** `page_item<PAGE_CELL>::rotate` (`src/parse/page_items/page_cell.h:245-283`) turns the four corners
correctly. But it turns `x0,y0` and `x1,y1` as two separate points and never re-sorts them. The clip box right
below it *is* re-sorted (`:273-282`, "the box stays min/max ordered").

**Into Python.** pybind `PdfCell` exposed `x0…y1`, `r_x0…r_y3`, `left_to_right` and `rendering_mode`
(`app/pybind_parse.cpp:407-437`). `_to_cells_from_decoder` (`docling_parse/pdf_parser.py:621-657`) built each
`PdfTextCell` from the **eight corners only**: `rect=BoundingRectangle(r_x0=cell.r_x0, …)`. It also set
`text_direction` from `left_to_right` and `rendering_mode`. It never read `x0…y1`. So every axis box a 7.28.0 user
saw came from `rect.to_bounding_box()`, which takes min/max over the corners (docling-core v2.108.0
`types/doc/page.py:168-188`). It was always correctly ordered. `rect.angle` (`page.py:136-160`) is the direction
from the midpoint of edge 0–3 to the midpoint of edge 1–2. Widgets, links and bitmaps got a quad made from their
axis box (`pdf_parser.py:528-541`, `:705`, `:814`), so they carried no rotation, even though the engine has an
image quad (`src/parse/pdf_states/bitmap.h:562-565`).

## 2. HEAD

### 2.1 Engine

The geometry code is unchanged. `git diff 2c1d106 HEAD` on `text.h` and `page_cell.h` is empty. In `cells.h` only
the dead `sanitize_bbox` wrapper was removed. The same lines sit at HEAD's `text.h:1360`, `:804`, `:919`,
`cells.h:1322-1442` and `page_cell.h:245-283`.

### 2.2 What each layer carries

| Layer | Per cell | Evidence |
|---|---|---|
| C ABI | `r_x0…r_y3` (8 × F64), `x0…y1`, `rendering_mode` (I32), `left_to_right` (U8), clip box, text, fonts, `mcid`. Columns are read by name: `dpdf_table_column(t, "r_x0", …)` | `src/capi/docling_pdf.cpp:630-650`; `include/docling_pdf.h:444` |
| C++ | `CellTable::r_x0()…r_y3()`, `x0()…y1()`, `rendering_mode()`, `left_to_right()` (`Column<…>`) | `include/docling_pdf.hpp:450-478` |
| Rust | `CellTable` `r_x0…r_y3: Column<f64>`, `x0…y1`, `rendering_mode: Column<i32>`, `left_to_right: Column<u8>` | `rust/docling-pdf/src/page.rs:568-578` |
| Python | `CellTable.r_x0…r_y3` memoryviews; row `Cell.r_x0…r_y3: float`, `x0…y1`, `left_to_right: bool`, `rendering_mode: int` | `docling_pdf/_native.pyi:258-300`, `:353-380` |
| Spec | §8.1: "the four corners of the cell's quadrilateral … page frame"; `x0…y1` "the axis-aligned box" | `docs/api/spec.md:689-693` |

Images, widgets and links carry only an axis box (`docling_pdf.cpp:672-681`). That matches what 7.28.0's Python
gave out, so it is not a loss. The engine's image quad was not exposed then and is not exposed now.

**Is rotation information lost anywhere?** No. Four corners, direction and rendering mode reach the user in all
four languages. Lost are: (1) the helper methods (angle, width/height along the text, polygon, top-left flip);
(2) a documented corner order, so a user cannot tell from the spec that `r0→r1` is the baseline;
(3) `rendering_mode` as an enum (now a plain int, −1 = never set, 7.28.0's `UNKNOWN`). The page-level
`dimension.angle` became `geometry.rotation`; audit-6a §6 covers that.

### 2.3 Side by side (`bench/audit-6c/side-by-side.txt`)

Corpus: 76 of the 466 regression documents have word cells whose baseline is not horizontal (6,558 words; angles
13°, 19°, 21°, 33°, 45°, 90°, 180°, 270° and others; `scan-regression.txt`).

| Cell | 7.28.0 `PdfTextCell.rect` (bottom-left) | HEAD `Cell` |
|---|---|---|
| `rotated_text_04.pdf` p1 word 161 `Sample` | corners `117.373 29.534, 364.666 276.827, 297.19 344.304, 49.896 97.011`; `angle_360` 45; `to_bounding_box` `49.896 29.534 364.666 344.304`; LEFT_TO_RIGHT; FILL_TEXT | same 8 corners; angle from the corners 45; `x0…y1` `49.896 29.534 364.666 344.304`; `left_to_right` True; `rendering_mode` 0 |
| `rotated_text_01.pdf` p1 word 161 `31-12-0817:01:28` | corners `28.306 129.826, 364.182 245.478, 350.63 284.835, 14.754 169.184`; 19° | same corners; 19°; same box |
| `rotated_text_07.pdf` p1 word 0 `2024` | `152.641 257.873, 152.641 269.907, 147.641 269.907, 147.641 257.873`; 90°; height 5.0 | same corners; 90°; same box |
| `rotated_page_01.pdf` p1 char 0 `C` (`/Rotate 90`) | corners `178.62 249.662 … 178.62 270.912`; `to_bounding_box` **b 249.662, t 270.912** | same corners; **`y0 270.912 > y1 249.662`** |

### 2.4 The axis box defect (correction to audit-6a §2.4 and B74)

`bench/audit-6c/rotate-pages.txt`, all 466 regression documents, HEAD:

| `/Rotate` | pages | char cells with `x0 > x1` or `y0 > y1` | word | line |
|---|---|---|---|---|
| 0 | 4,648 | 0 / 8,882,992 | 0 | 0 |
| 90 | 29 | **103,473 / 103,473** | 4,031 / 21,338 | 782 / 9,879 |
| 270 | 8 | **3,301 / 3,301** | 17 / 460 | 3 / 93 |
| 180 | 1 | (no text) | | |

The cause is `page_cell.h:248-252`: it turns the two box corners without re-sorting them. Words and lines built
from several glyphs get their box back from the corners (`cells.h:1436-1442`). The affected ones are probably words
of a single glyph (not checked). The engine value predates the fork. **The port made it public**: 4b.1 added `x0…y1`
to the cell table (L73; `review/step4b-scoping.md:158`). 7.28.0's Python only ever showed the box derived from the
corners. So audit-6a's "pre-existing quad, new column derivation" is half right. The quad is fine. The column is the
engine's old raw member, not a new derivation. B74's "a form value's text cell" is in fact every char cell on every
page with `/Rotate 90` or `270`. Inside the library nothing is hurt: `intersects` recomputes from the corners
(`src/parse/pdf_decoders/page_storage.h:345-350`) and `text(LAYOUT)` re-sorts (`src/edit/text_layout.h:218-219`).
The tests' own helper also derives from the corners (`tests/pdf_builder.py:262-267`). But a client that reads
`x0…y1` as the spec describes gets inverted boxes. Docling, which works at the line level, would hit this when a
rotated page has one-glyph lines. Not checked here: whether images and widgets have the same pattern
(`page_image.h:199-208` and `page_widget.h:77-78` turn their boxes the same way). Their boxes matched 7.28.0 in
audit-1, so any such issue was already there in 7.28.0.

## 3. Where `BoundingRectangle` went

| Old consumer | Used it for | At HEAD / replacement | Decision |
|---|---|---|---|
| docling-parse `pdf_parser.py` | building every `PdfTextCell.rect`, plus bitmap, widget, link, page-boundary and marked-content rects (`:528-541`, `:621-657`, `:705`, `:734`, `:814`, `:904`) | module deleted in 5b.6; native `CellTable` columns `r_x0…r_y3` (+ `x0…y1`) | U2 (user: drop docling-core); L3 (user, Q2: own native types; the docling-core adapter lives on Docling's side; accessors "stable, documented, cheap"); L181 (5b.6 deletion, host-checked) |
| docling-parse tests (`test_regression_parse.py:207`, `:330`; `test_regression_locale_safety.py:148-220`) | `rect.to_polygon()`: comparing 8 corners | `tests/groundtruth_page.py:57` `RECT` columns; `tests/test_regression_editor_parity.py:38` | L137, L139, L140 (user, 5a) |
| docling-parse `visualize.py`, docling-core `render_as_image` (`page.py:1164-1195`, `:1254-1300`) | drawing cell polygons and rotated text with `angle_360` | `visualize.py` deleted in 1b.2 (`c532ff6`, L17); the docling-core drawing check was dropped (L139, user, Q38) | user |
| Docling `docling_parse_backend.py` (`4c0a96de`, `:150`, `:170`, `:199`, `:218`, `:234`) | `cell.rect.to_top_left_origin(h)` (keeps all 4 corners), `rect.to_bounding_box()` for overlap and crops | no Docling backend for docling-pdf yet. Per L3 a Docling-side adapter fills `BoundingRectangle` from the 8 columns; audit-1's `bench/audit-runtime/adapter.py:38-56` does that and matched 7.28.0 | L3 (user) |
| Docling models (`layout_postprocessor.py:664-710`, `table_structure_model.py:49-439`, `base_ocr_model.py:327-802`, `heading_hierarchy_model.py:285-288`, `native_pdf_pipeline.py:379`, form fields) | almost only `rect.to_bounding_box()` (axis box). `rect.height` (along the text, so rotation-aware) in heading hierarchy. No Docling code reads `rect.angle`, `text_direction` or `to_polygon` (grep at `4c0a96de`) | unchanged in Docling: they consume docling-core cells, which the adapter keeps building | — |
| docling-core itself (`SegmentedPdfPage.get_cells_in_bbox`, `export_to_textlines`, rendering) | axis box, `r_x0/r_y0`, polygons/angle | docling-core keeps all of this; docling-pdf no longer depends on it | U2, L181 |

No ledger entry decides on a quad *type*. The plan asks for "bbox and quad" in the cell fields
(`standalone-multilanguage-bindings.md:135`). 3b chose eight named columns (`review/step3b-scoping.md:97`, `:103`;
L52, host). 4b.1 added the axis box (L73, host).

## 4. What parity and the reference conversion compared

- **Audit-1 parity** (7.28.0 against HEAD, 4,686 + 1,779 pages): per cell, the **8 quad corners** exact, plus text,
  font key and name, rendering mode, left-to-right, widget (`audit-1-runtime-evidence.md` §2.1;
  `bench/audit-runtime/parity.py:68-82`). All identical. So rotated quads, direction and rendering mode match.
- **Reference conversion** (audit-2 §3.4): the **8 rect corners** of 227,191 cells, 0 differences. The format-1
  records store `r_x0…r_y3` (`tests/groundtruth_page.py:10`). The direction and the rendering mode are *not*
  stored or compared there. Audit-2 already flags that as a gap that predates the port.
- **Gap:** the axis box columns `x0…y1` were compared **nowhere**. 7.28.0 had no matching public field, and
  parity, the references and the audit-1 adapter all work from the corners. No test asserts `x0 <= x1` and
  `y0 <= y1`. That is how §2.4 went unseen. The corners themselves are covered well.

## 5. Options

| # | Option | Cost | Note |
|---|---|---|---|
| A | Fix the axis box: re-sort `x0…y1` after `/Rotate` in `page_cell.h` the way the clip box already is (or re-derive it from the corners); add one row to the conformance TSV on a `/Rotate 90` page, checked in all four runners | a few engine lines + 1 row | changes a published value (only to what the spec promises). `text(LAYOUT)` and `intersects` are unaffected (they already re-sort). Fits L42 (a): introduced by publishing it in 4b.1 |
| B | Spec §8.1: document the corner order (`r0→r1` baseline in the writing direction, `r0→r3` up), angle = `atan2(r_y1−r_y0, r_x1−r_x0)`, height along the text = ‖r3−r0‖, and "`x0…y1` is min/max of the corners" | docs only | serves L3's "documented accessors" for the Docling adapter |
| C | A `Quad` value type, or per-row `angle`/`polygon()` helpers, in C, C++, Rust and Python | new API in 4 languages, tests, docs | adds no data (all eight values are already there). docling-core keeps its own type on Docling's side |
| D | Drop `x0…y1` from the cell table | breaking; `text(LAYOUT)` uses it internally | not worth it |

**Recommendation: A + B, not C.** Rotation is carried in full. What is broken is the derived box, and what is
missing is one paragraph of spec. A quad type would duplicate eight columns in four languages for convenience only.
It can wait for a user request after v1. Whether A belongs in v1 (L42) is the user's call. It is a candidate Q,
with B74 widened to this scope.

Small correction to audit-6a §2.3: "`Rect` is the only box type" holds for the native API. Its own §2.2 table also
lists the v7-shaped editor's `PdfBox` NamedTuple (`docling_pdf/_pdf_document.py:174-175`), which goes with L184 D1.
"No quad type" is correct.
