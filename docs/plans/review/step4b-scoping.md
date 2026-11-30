# Step 4b scoping: page content and queries (plan §4, §5, §10, §14 "4b", O1)

Read-only investigation at `e95c5dd` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1, U2, U8, L40, L42, L44 B1/B5,
L45, L47 (3), L57, L60, L62 (1)–(4), L63, L66, L67, L68, backlog B1–B30), plan rev 3 §3 rules 1–5, §4, §5, §8, §9,
§10, §11, §12.3, §14 "4a"–"4d", §15.1, §16 O1, `docs/api/spec.md`, `review/step4a-scoping.md`,
`review/step3c-scoping.md`, `review/step3a3-implementation-report.md` §5, `review/step4a4-implementation-report.md`,
`review/step4a-fixup-report.md`, and the code (`include/docling_pdf.h`, `include/docling_pdf.hpp`,
`src/capi/docling_pdf.cpp`, `src/python/native.cpp`, `docling_pdf/_native.pyi`, `rust/docling-pdf/src/page.rs`,
`src/parse/pdf_decoders/page_storage.h`, `src/parse/pdf_decoders/page.h`, `src/parse/page_items/*.h`,
`src/parse/config.h`, `src/parse/utils/pdf_timings.h`, `src/edit/text_layout.h`, `src/engine/docling_editor.h`,
`app/pybind_parse.cpp`, `docling_pdf/pdf_parser.py`, `tests/conformance/`, the four runners,
`tests/test_regression_parse.py`). Docling: the read-only checkout `<dev>/docling_release`
at `4335cd36` (v2.155.0, 2026-11-30). Line numbers are at `e95c5dd`.

**What was run.** Three small probes in `/tmp/step4b-probe/` (outside the repo), with the in-tree `_native` and
`pdf_parsers` modules built at 15:10 from the 4a fix-up sources (`84fe38e`): (1) shape sizes and the cost of today's
shape and text views over all 4,686 pages of the 466-file regression corpus; (2) empty shape rows on the same
corpus; (3) the legacy geometry angle of the rotated conformance page. Nothing was built, installed or committed. The
only write in the repo is this file.

**Short version.**

- **Split: four serial sub-steps**, one agent each, one Codex review of all of 4b at the end:
  - **4b.1** page content in C and C++: every table and field, geometry, one new fixture, the TSV rows;
  - **4b.2** queries and decode options in C and C++: `text(mode)`, `shape_lines`, `connected_shape_bounds`,
    `keep_shapes` (O1), and the ASan/UBSan and TSan checks;
  - **4b.3** Python over all of it, plus the one corpus parity run;
  - **4b.4** Rust and the step's final checks.
- **The surface is small in C**: about 9 new functions (47 → ≈ 56) and 4 new table kinds. Most of the new fields
  need **no new verb** in the TSV: the generic `f64`/`i32`/`u8`/`text`/`column`/`rows` verbs already read any field of
  any table in all four runners.
- **Docling reads more than the plan's list.** It reads word, line and char cells, widgets, hyperlinks, bitmap rects,
  three shape queries and the raw shapes. 5a's truth conversion needs every field the parse regression compares,
  including the whole shape graphics state (`test_regression_parse.py:380-475`). So 4b's field list is the union of
  three things: what the legacy binding exposes, what the regression compares, and what `text(LAYOUT)` needs (§3.1).
- **Measurement on the corpus:** 127 subpaths per page on average, 21.7 points each, 43 KiB of points per page.
  Today's per-row point views cost 399 ns per subpath in Python, 51 µs per page on average: about 0.07 % of a 76 ms
  page parse. Flat points plus offsets would need a second store of the points, and this measurement does not justify
  one. Per-path **bounds columns** (computed in C) remove Docling's only per-point loop (§3.3).
- **User decisions (4):** A1 O1 `keep_shapes` (**add it**: Docling already turns shapes off); A2 decode tuning in 4b
  (**only `keep_shapes` and `do_char_normalization`**); A3 shape points (**no flat store**: per-row spans plus bounds);
  A4 scope cuts (**`annotations()` and `diagnostics()` out of 4b**, the internal #488/#490 flags not exposed,
  `user_unit` in).
- **Finding that affects scope:** the C ABI's parse-only config decodes every image's samples
  (`extract_bitmap_pixels` defaults to true, `config.h:65`; `docling_pdf.cpp:105-111`). The legacy path and Docling's
  default do not (`pdf_parser.py:500-503`). It was introduced by 3b and changes no output, but it costs time and
  retained memory on the new path. 4b.2 rewrites that config, so the one-line fix goes there (b8).

---

## 1. Gap table (plan §4 against today)

### 1.1 What exists (3b–4a), per language

| Item | C | C++ | Python `_native` | Rust | Since |
|---|---|---|---|---|---|
| `number`, `is_renderable` | ✓ | ✓ | ✓ | ✓ | 3b/4a |
| cells CHAR/WORD/LINE: `r_x0`…`r_y3`, `rendering_mode`, `left_to_right`, `text` | ✓ | ✓ | ✓ (columns, `Cell` row view) | ✓ | 3b |
| `shapes()`: `x`, `y` as one `SPAN_F64` row per subpath | ✓ | ✓ (`SpanColumn`) | ✓ (`list[memoryview]`, no row view) | ✓ | 3b |
| `intersects(Rect, ContentMask)` | ✓ | ✓ | ✓ | ✓ | 3b |
| `render(scale)` | ✓ | ✓ | ✓ | ✓ | 3b (4c reshapes) |
| per-request `renderable` | ✓ | ✓ | ✓ | ✓ | 4a |
| §10 page rows: result `page_number`, `DONE`, selections, 1-based page errors | ✓ | ✓ | ✓ | ✓ | 4a |

Evidence: `include/docling_pdf.h:198-216`; `src/capi/docling_pdf.cpp:229-253` (`cell_field`), `:814-866` (table open
builds the text and point span indices), `:935-971` (`dpdf_table_column`); `include/docling_pdf.hpp:425-450`;
`src/python/native.cpp:380-387,599-626`; `rust/docling-pdf/src/page.rs:355-356`; spec §7, §8.

### 1.2 What 4b adds (every row in all four languages unless marked)

| §4 item | Core data today | 4b adds | Sub-step |
|---|---|---|---|
| **Cells**, the remaining fields | `page_cell.h:61-180` | the 17 fields of §3.1 as strided columns; string fields as span columns; Python `Cell` gains them | 4b.1 |
| **`space_width`** | `page_cell.h:80` | F64 column (the input `text(LAYOUT)` needs) | 4b.1 |
| **`shapes()`** per path | `page_shape.h:84-114` | bounds `x0,y0,x1,y1` (computed), the graphics state (§3.3); Python `Shape` row view | 4b.1 |
| **`images()`** placements and metadata | `page_image.h:58-80` | table kind `IMAGES`, 12 fields (§3.4) | 4b.1 |
| `encoded_images()` | — | **not in 4b**: plan §14 puts `EncodedImage` in 4c | 4c |
| **`widgets()`** | `page_widget.h:20-40` | table kind `WIDGETS` | 4b.1 |
| **`hyperlinks()`** | `page_hyperlink.h:20-31` | table kind `HYPERLINKS` | 4b.1 |
| `annotations()` | **no parser-page data** (`page_storage.h:95-126` holds only widgets and hyperlinks) | **not in 4b** (A4) | 4e / post-v1 |
| **geometry**: five boxes, rotation, cell frame | `page_dimension.h:41-52`; rotation in `page_storage.h:122` | getters (§3.5) | 4b.1 |
| user unit | **not read by the parser** (only `src/edit/page_ops.h:238-241`) | read once in `page_dimension`, one getter (A4) | 4b.1 |
| **timings** | `page_storage::timings`, `pdf_timings::to_sum_map` (`app/pybind_parse.cpp:798-800`) | table kind `TIMINGS` (`key`, `seconds`) | 4b.1 |
| `diagnostics()` | **nothing stored** (QPDF warnings are only logged, `document.h:306-327`) | **not in 4b** (A4) | post-v1 |
| **`text(mode)`** PLAIN/LAYOUT | editor-only: `docling_editor.h:1075-1133` over `src/edit/text_layout.h` | page-level, same algorithm (§3.6) | 4b.2 |
| `intersects` | done in 3b | `MISSING_CONTENT` for `SHAPES` when shapes were not kept (A1) | 4b.2 |
| **`shape_lines`** | `page_storage.h:66-68`, Docling reads it | box table (§3.7) | 4b.2 |
| **`connected_shape_bounds`** | `page_storage.h:69-70`, Docling reads it | box table (§3.7) | 4b.2 |
| **O1 `keep_shapes`** | `config.h:27`, honoured by the decoder (`shape.h:389-478`, `stream.h:1447,1509,1924`) | request setter (A1) | 4b.2 |
| decode tuning | `config.h:17-109` | `do_char_normalization` only (A2) | 4b.2 |
| §10 rows of pages | — | **none left** (§3.9) | — |

### 1.3 Pushed out of 4b (each has a home)

- `encoded_images()`, the colour model and format enums, `keep_image_bytes`, `RenderConfig`, crop, `RenderContext`:
  **4c** (plan §14).
- `DocumentInfo`, outline, structure, document-level annotations from `get_annotations`: **4d**.
- `annotations()` per page, editor-path `page(n)`, editor parity with the parser page: **4e** (A4).
- `diagnostics()`: post-v1, if a caller asks (A4).
- The other decode tuning knobs (`do_sanitization`, `do_remove_duplicate_cells`, `keep_clips`, `apply_actual_text`,
  `keep_glyphs`, `keep_qpdf_warnings`, page boundary, caps): **5b**, as each ported legacy test needs one (A2;
  L63 rule 2).

---

## 2. What Docling and the legacy path consume today

**Docling at `4335cd36`**, `docling/backend/docling_parse_backend.py`:

| Read | Where | 4b row |
|---|---|---|
| `DecodeConfig(enforce_same_font, do_char_normalization)`, `release_native_memory_every_n_pages` | `:82-96` | `do_char_normalization` (A2); `enforce_same_font` is deprecated and ignored (`config.h:41-47`); the trimming option stays legacy (L60 A5) |
| `ContentConfig`: words and lines materialized, chars computed, **shapes skipped when nothing is rendered** (`compute_shapes=self._render_pages`), bitmap bytes only if asked | `:99-128`, `:391-398` | O1 (A1); cells are always kept (plan §5) |
| `result.get_page()` → `SegmentedPdfPage`: `textline_cells`, `char_cells`, `word_cells` (`to_top_left_origin`, NUL → U+FFFD), `bitmap_resources` (rect, PIL image), `dimension` | `:155-172`, `:181-244` | cells, `images()`; the PIL image is 4c |
| `result.intersects_with(bbox, chars, shapes, bitmaps)` | `:237-243`, `:262-272` | done (3b) |
| `result.get_shape_lines(horizontal, vertical, tolerance)` | `:274-290` | `shape_lines` |
| `result.get_connected_shape_bounding_boxes(tolerance)` | `:292-305` | `connected_shape_bounds` |
| `result._require_page_decoder().get_page_shapes()` → per shape `min/max` of `get_x()`, `get_y()` | `:307-331` | `shapes()` with bounds columns (A3) |
| `page_width`, `page_height`, `page_number`, `success`, `error_message` | `:137-148`, `:340-341` | geometry frame size; 4a result |
| `get_image(scale, cropbox)` | `:333-338` | 4c |
| `parser.get_annotations(doc_key).table_of_contents` | `:446-450` | 4d |

Downstream, Docling reads `parsed_page.widgets` (`widget_text`, `widget_field_type`, `widget_field_flags`,
`widget_field_name`: `form_field_model.py:122-126,376-379`, `keying/*.py`), `parsed_page.hyperlinks`
(`page_assemble_model.py:65-77`), `cell.font_name` (`heading_hierarchy_model.py:293`) and `cell.rendering_mode`
(`base_ocr_model.py:143`).

**The legacy binding** (`app/pybind_parse.cpp:535-563,609-620,650-667,783-813`) exposes these fields:
- cells: `x0`…`y1`, `r_*`, `text`, `rendering_mode`, `space_width`, `enc_name`, `font_enc`, `font_key`, `font_name`,
  `widget`, `left_to_right`, `mcid`, `artifact_type`, `artifact_subtype`, `has_clip_bbox`, `clip_*`;
- images: `x0`…`y1`, `is_visible`, `has_visible_bbox`, `visible_*`, `image_width`, `image_height`;
- widgets: box, `text`, `description`, `field_name`, `field_type`, `field_flags`, `appearance_state`;
- hyperlinks: box, `uri`;
- the three queries, and timings.

`docling_pdf/pdf_parser.py:619-693` turns them into docling-core objects. The cells carry `font_key`, `font_name`,
`widget`, the direction, `rendering_mode` and `clip_bbox`, but not `enc_name` or `font_enc`. Each shape carries
every graphics-state field. Marked content comes from `get_marked_content()` (`:887-917`).

**The parse regression** (5a's future truth) compares these fields:
- cells: `rect`, `text`/`orig`, `font_key`, `font_name`, `widget`, `rgba` (a constant default);
- shapes: `index`, `parent_id`, the points, `has_graphics_state`, `line_width`, `miter_limit`, `line_cap`,
  `line_join`, `dash_phase`, `dash_array`, `flatness`, `rgb_stroking`, `rgb_filling`
  (`test_regression_parse.py:380-470`);
- widgets: all six fields; hyperlinks: box and `uri` (`:474-560`);
- bitmap rects (`:172`) and `dimension` (`:597`).

---

## 3. Design points

### 3.1 Cell fields

**Expose** (strided over today's cells, L57 (1); no copy):

| Field | dtype | Why |
|---|---|---|
| `x0`, `y0`, `x1`, `y1` | F64 | the axis box; `text(LAYOUT)` uses it (`docling_editor.h:1110-1111`); legacy |
| `font_name`, `font_key` | SPAN_UTF8 | regression, Docling, legacy |
| `widget` | U8 | regression, legacy |
| `space_width` | F64 | `text(LAYOUT)` (`docling_editor.h:1114`), plan §4 |
| `has_clip_bbox`, `clip_x0`…`clip_y1` | U8, F64 | legacy `clip_bbox` (`pdf_parser.py:605-617`) |
| `mcid` | I32 | legacy marked content, plan §4 |
| `artifact_type`, `artifact_subtype` | SPAN_UTF8 (empty when none) | legacy marked content (`page_cell.h:150-163`) |

Together with the 12 existing fields, a cell row has 29 fields.

**Not exposed** (A4):
- the contraction state: what the code itself labels "transient … not serialized"
  (`page_cell.h:110-145`): `text_is_suppressed_glyph`, `is_pdf_word_space`, the text-placement block including
  `text_char_spacing`, plus the contraction bookkeeping `last_merged_cell_was_ligature` (`page_cell.h:108`);
- `source_glyph_code`, `text_was_normalized` and `omit_from_text_runs`, which decode and contraction use and the
  legacy binding never exposed;
- `active`, `stack_size`, `block_count`, `instr_count`, `ocr`, `confidence`, `bold`, `italic`, `font_size`,
  `enc_name`, `font_enc` and the cell graphics state, which no consumer reads (the legacy Python cells carry a
  constant `rgba`).

Each can be added later without breaking anything.

`get_marked_content()` needs no function: it is the char-cell rows with `mcid >= 0` or a non-empty `artifact_type`
(`page_storage.h:47-59`).

### 3.2 Text columns (L57): borrowed spans are enough

Words `text()` costs **50 ns per word** through `_native` over the whole corpus, in line with L57's 59–82 ns.
Spans need no arena.

The new string fields cross the same way. One question remains: when their span index is built.
- Today the text index is built when the table opens (`docling_pdf.cpp:841-849`).
- Building five string indices eagerly would add 80 B per row while a cell table is open.
- **b3:** build each string field's index on its first `dpdf_table_column` call, under `std::call_once`, so a reader
  pays only for the fields it reads. Tables are shared read-only across threads (spec §1.4), which is why the
  `call_once` and one TSan check are needed (§5).
- Python's `Cell` row view takes all columns on its first row access (`native.cpp:380-387`). In 4b.3 it must fetch
  the string columns on first use, or every row access builds every index.

### 3.3 Shapes: layout, fields, and no second store (A3)

**The measurement** (probe 1; all 4,686 corpus pages):
- 596,314 subpaths: 127 per page on average, 60,703 at most;
- 12.9 M points: 21.7 per subpath, 43 KiB of `x`+`y` per page;
- `x()` and `y()` as `list[memoryview]` cost **399 ns per subpath, 51 µs per page**: about 0.07 % of the 76 ms page
  parse of L57;
- no empty rows (probe 2), so the table and `page_item<PAGE_SHAPES>::get()` agree in practice.

**The options:**

| | Layout | Cost |
|---|---|---|
| (a) | keep the per-row `x`/`y` spans (zero copy) and add **per-path bounds** columns `x0,y0,x1,y1`, computed in C once per table (32 B per row, ≈ 3 µs per page) | no new store; Docling's `get_thin_shape_boxes` becomes a column filter |
| (b) | flat `x`/`y` plus offsets, as a second table kind `SHAPE_POINTS` (one row per point), built when it opens | a copy of all points, 43 KiB per page on average, while it is open; a second shape store, which L57's rule forbids unless a measurement justifies it |
| (c) | flat points as **the** storage | rewrites `page_shape` (`page_shape.h:84-114`), which the sanitizers, the instructions, the JSON getter and the legacy `get_page_shapes()` binding use until 5b; rejected |

**Recommendation (a).** The only consumer that walks the points (Docling) wants the bounds, and the average cost of
today's views is negligible. (b) stays an additive option if a measured caller needs flat points. Plan §4's "points
(flat + offsets)" is amended to "points (per-row spans), bounds".

**Fields** (per path):
- `x`, `y` (exist);
- `x0`, `y0`, `x1`, `y1`, computed: the min/max of the points, as Docling computes them;
- `has_graphics_state` (U8), `line_width`, `miter_limit`, `dash_phase`, `flatness` (F64), `line_cap`, `line_join`
  (I32), `dash_array` (SPAN_F64);
- `rgb_stroking_r/_g/_b`, `rgb_filling_r/_g/_b` (I32, strided into the `std::array<int,3>`).

All strided except the bounds. This is the regression's list, so 5a can write its truth from the public API. Without
it, plan §4's "line width, colours" would leave 5a short.

Core change: the scalar getters return by value (`page_shape.h:74-82`), so a column cannot take their address. Make
the seven scalar getters return `const T&` (b4). That is a one-token change each: callers that copy stay unchanged,
and behaviour does not change.

### 3.4 Images, widgets, hyperlinks, timings (new table kinds 5–8)

- **`IMAGES`**: `x0`…`y1`, `is_visible`, `has_visible_bbox`, `visible_x0`…`visible_y1`, `image_width`,
  `image_height`: the legacy binding's fields.
  - The table has a row for every placement, with `is_visible` as a column. The legacy Python path drops invisible
    ones (`pdf_parser.py:756-757`); the 5a writer filters them out.
  - Bits per component, colour space, filters and bytes come with `EncodedImage` in 4c (plan §4 forbids PIL-mode
    strings in native types).
- **`WIDGETS`**: `x0`…`y1`, `text`, `description`, `field_name`, `field_type`, `appearance_state` (SPAN_UTF8),
  `field_flags`.
  - `field_flags` is a `uint32_t` (`page_widget.h:38`), exposed as an I32 column over the same 4 bytes (b5).
  - ISO 32000 assigns `/Ff` bits 1–28 only, so the value is equal. A `U32` dtype in four languages would be
    surface for no value.
- **`HYPERLINKS`**: `x0`…`y1`, `uri`.
- **`TIMINGS`**: `key` (SPAN_UTF8), `seconds` (F64), copied from `to_sum_map()` when the table opens (a few dozen
  rows). Render timings come with 4c.

Python row views for the new tables follow `Cell` (b6). Generic `column(field)` plus typed accessors in C++ and
Rust, as for cells. Each language keeps one field list: an X-macro or plain list in C++, the existing `fields!` macro
in Rust, one loop in nanobind.

### 3.5 Geometry

- **C:**
  - `dpdf_page_box(page, int32_t box, double* x0, y0, x1, y1)` with `DPDF_BOX_MEDIA 1`, `CROP 2`, `BLEED 3`,
    `TRIM 4`, `ART 5`;
  - `dpdf_page_size(page, double* width, double* height)`: the cell frame, what Docling's `get_size` reads;
  - `dpdf_page_rotation(page, int32_t*)`;
  - `dpdf_page_user_unit(page, double*)` (A4).
- **C++/Rust:** a `Geometry` value with `Rect`s. **Python:** the same as properties.
- **Rotation** is the `/Rotate` the decoder applied (`page_storage.h:122`, set at `page.h:1408`), normalised to
  0/90/180/270.
  - The legacy `dimension.angle` is the residual after normalisation and reads **0 for a `/Rotate 90` page**
    (probe 3, `slice.pdf` page 2; `page_dimension.h:118`).
  - This is a deliberate difference. 5a's conversion must know it.
- The boxes are reported in the frame they are stored in: rotated, as legacy gives them (probe 3: page 2's crop box
  is `0 0 792 612`). The spec says so.
- `page_dimension` needs const getters for its box and boundary (today only the JSON `get()` shows them,
  `page_dimension.h:86-110`).
- The frame is always the crop box in 4b. The page-boundary option goes to 5b (A2).

### 3.6 `text(mode)`

- **Algorithm.** PLAIN joins the line cells with `\n`; LAYOUT feeds the word cells (axis box, character count,
  `space_width`) into `pdf_text_layout::render` (`docling_editor.h:1098-1132`; `text_layout.h:25-28`).
  - **b7:** move those ≈ 35 lines into one free function next to `pdf_text_layout` (`src/edit/text_layout.h`, which
    is header-only and has no QPDF dependency), and have `docling_editor::extract_text` call it. That gives one
    implementation, and the editor's existing `extract_text` tests prove it unchanged.
  - The editor's decode config (`keep_shapes=false`, `keep_bitmaps=false`, `docling_editor.h:1088-1092`) is not
    expected to change the cells (not verified here: clips stay on, but shapes off could matter). The 4b.3 parity run checks parser text against editor text on the corpus pages.
- **C:** `dpdf_page_text(page, int32_t mode, dpdf_span_t* out, err)` with `DPDF_TEXT_PLAIN 1`, `DPDF_TEXT_LAYOUT 2`.
  - The text is computed once per mode under `std::call_once` and owned by the page handle, so the span is valid
    while the page is retained (a new row in spec §1.2's view table; b2).
  - The alternatives are a new string-handle family, or a size query that computes the text twice. Both are worse.
- **C++:** `std::string text(TextMode)`. **Python:** `str`, GIL released. **Rust:** `String`.
  - One copy each, named in the spec as a cost of `text()` (L62 (c)).
- Line or word cells that were not created give `MISSING_CONTENT`. They always are on the parser path today.
- **Closure audit item 3** (`step3a3-implementation-report.md:116`, "`Page::text` deferred → 4b"): `text()` reads
  only the page's cells. The proof is that the `page_text` row reads text after the run, parser and source are
  released (as `view_after_release` does), under 4b.2's ASan/UBSan run.

### 3.7 `shape_lines` and `connected_shape_bounds`

The core functions exist and Docling calls them (`page_storage.h:66-70`; legacy `app/pybind_parse.cpp:783-796`).

**C:**
- `dpdf_page_shape_lines(page, bool horizontal, bool vertical, double tolerance, dpdf_table_t** out, err)`;
- `dpdf_page_connected_shape_bounds(page, double tolerance, dpdf_table_t** out, err)`.

Both return a **box table**: rows are boxes, with contiguous `x0,y0,x1,y1` owned by the table (b9). The table,
column and lifetime machinery is reused in all four languages, so no array-out convention is needed.
- C++: `BoxTable shape_lines(const ShapeLineOptions& = {})` (`horizontal = true`, `vertical = true`,
  `tolerance = 1e-3`, as legacy) and `BoxTable connected_shape_bounds(double tolerance = 0)`.
- Python: keyword arguments. Rust: a `ShapeLineOptions` with `Default`.
- Validation: tolerance not finite or `< 0` → `INVALID_ARGUMENT`; neither direction → `INVALID_ARGUMENT`.

### 3.8 O1 and the decode options (A1, A2)

**Numbers.**
- Bo767 at 12 threads in parse mode: shapes add **5.6 % time and 0.90 GiB** (L45). The 0.90 GiB is about 13 % of
  the 6.66 GiB Python peak.
- Shape-heavy synthetic (post-#459): **−91 % RSS, −31 % time** with shapes off (plan §16 O1).
- Retained per finished page, shapes are only 0.6 % (L47 (3)). The saving is in decode work and peak memory during
  decoding, not in what a page keeps.

**Consumer.** Docling already turns shapes off whenever it does not render (`docling_parse_backend.py:396`). Without
an opt-out, Docling's default no-render configuration would pay the 5.6 % and 0.90 GiB on the new path.

**Code cost** (≈ 60–80 lines of C plus ≈ 10 per binding, 2–3 TSV rows). The decoder already honours
`decode_config::keep_shapes`. 4b adds:
- `dpdf_request_set_keep_shapes(req, bool)`, default true;
- the C layer builds each request's `decode_config` instead of choosing between the two shared ones
  (`docling_pdf.cpp:105-116,694`);
- `dpdf_page` records `shapes_kept`;
- `shapes()`, `shape_lines`, `connected_shape_bounds` and `intersects` with `SHAPES` in the mask return
  `MISSING_CONTENT` for such a page (plan §5: "never an empty result");
- `renderable` together with `keep_shapes=false` is `INVALID_ARGUMENT` at `dpdf_run_create`, because a render needs
  the shapes (plan §5).

**Recommendation:** add it.

**A2, decode tuning.** Spec §11 promises "the other decode options (4b)". Only one tuning knob has a consumer today:
Docling's `do_char_normalization` (`docling_parse_backend.py:88-91`; a Docling backend option,
`backend_options.py:336`).
- The legacy tests use seven more (`do_sanitization` in 7 test files, `keep_glyphs` 11, `keep_qpdf_warnings` 8,
  `boundary_type` 5, `do_remove_duplicate_cells` 2, `apply_actual_text` 1, `keep_clips` 1).
- 5b ports or deletes each of those tests (L63 rule 2).
- **Recommendation:** 4b adds `dpdf_request_set_char_normalization(req, bool)` next to `keep_shapes`. The C++
  `DecodeOptions` struct (SDK-side only; rule 4 is about the ABI), Python keyword arguments and a Rust struct carry
  both. Each further knob lands when a 5b port needs it (additive; the ABI stays unfrozen until 5c).

**b8, introduced by 3b.**
- The parse-only config leaves `extract_bitmap_pixels = true`, so every image's samples are defiltered and kept on a
  page that nobody can render (`docling_pdf.cpp:105-111`; `page.h:603-606`).
- Legacy parse-only and Docling's default skip that (`pdf_parser.py:500-503`); so does `run_scaling`'s parse mode
  (`run_scaling.cpp:337`).
- 4b.2 rewrites this config, so it sets `extract_bitmap_pixels = renderable` (4c's `keep_image_bytes` will also turn
  it on).
- The `images()` metadata comes from the XObject dictionary either way (`config.h:58-64`).
- No output changes. The `render_unrenderable` row and `images()` rows show it.

### 3.9 §10 rows that belong to pages

None left.
- The page's own identity (result `page_number`, `DONE`, selections, page errors) landed in 4a (spec §1.1, §6).
- Page content carries no page numbers: hyperlinks hold only a `/URI` (`page.h:930-954`), widgets have no page
  list on the parser path, and marked content has no page field.
- The remaining rows are the editor's (4e), `DocumentInfo` (4d), the raw decoder (5b) and the compat layer (4f).
- Plan §14 "4b … page-number rows of §10 that belong to pages" is therefore already met. The 4b report says so;
  nothing to build.

---

## 4. What 4b must not touch

- `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe` (L60 A5): they stay legacy until 5b.
- The parser/renderer split (L60, decided at 4c). The parser gets **no random-access page reader** (L62 directive).
- The legacy path until 5b:
  - `DoclingThreadedPdfParser`, `PageParseResult`;
  - the pybind11 `PdfPageDecoder` getters, including `get_page_shapes()`;
  - `segmented_page_from_decoder`, `ContentConfig`/`ContentLevel`, the deprecated `decode_config` fields.
  4b adds beside them and deletes nothing they use.
- No deletions except what the new API replaces (L60).
- The core changes are limited to:
  - the shape getters' return type (b4);
  - `page_dimension` const getters plus the `/UserUnit` read (A4);
  - the move of the text function (b7, the editor calls the moved code).
- The regression truth is not touched (5a). `page_dimension::get()` JSON does not gain `user_unit`, so the truth
  files stay byte-comparable.

---

## 5. Verification (L40, L62 (3), L63)

**Conformance.** One TSV and one new fixture, `content.pdf`, written by `make_fixtures.py` with the existing
`pdf_builder`. Its page 1 holds:
- a small image XObject (one visible placement and one clipped away);
- a link annotation with a `/URI`;
- a text widget with a value;
- text under a clip;
- an en dash, for normalization;
- a marked-content span with an `/MCID` and one artifact.

`slice.pdf` stays as it is, so existing rows keep their values (it already has a stroked line, a filled rectangle
and a `/Rotate 90` page). New table names in the runners: `images`, `widgets`, `hyperlinks`, `timings`.

Existing verbs (`rows`, `f64`/`i32`/`u8`, `text`, `column`, `bad_field`, `view_after_release`) cover every new field
with **rows, not verbs**. New verbs (L63 rule 1: each checks API behaviour):

| Verb | Checks |
|---|---|
| `geometry` | page, `media`\|`crop`\|…\|`size`\|`rotation`\|`user_unit` → values: the boxes in the stored frame, rotation of the `/Rotate 90` page |
| `page_text` | page, `plain`\|`layout` → text, read after run, parser and source are released (closure item 3) |
| `shape_lines` | page, h, v, tolerance → boxes; also the `INVALID_ARGUMENT` cases |
| `connected_bounds` | page, tolerance → boxes |
| `keep_shapes` | page → `missing_content` from `shapes()`, `shape_lines`, `intersects(shapes)`; cells still there; with `renderable` → `invalid_argument` |
| `char_normalization` | off → the en dash survives in the cell text |

`timings` needs only `rows`-style checks (`rows ≥ 1`; values are machine-dependent). The runner checks that the key
`decode_page` exists through a `text`-by-key lookup, or the row uses `column` on `key` with an order-free compare.
The runner author picks one; no timing values are compared.

**Per sub-step:**

| Sub-step | Checkpoint commits | End of sub-step, once |
|---|---|---|
| 4b.1 | build + `c_consumer`, `sdk_conformance` | ctest both builds (`/tmp/step3b1/build-py` 20/20, `build-native` 12/12 at the 4a fix-up), plus the new rows; `pytest tests/test_unit_page_geometry_boxes.py` and the shape and widget unit tests the core edits touch (`/UserUnit` read, shape getters) |
| 4b.2 | build + the two conformance runners | ctest both builds; the editor's `extract_text` tests (`pytest tests/test_unit_pdf_editor.py -k extract_text`, plus the compat `extract_text` tests); **macOS ASan/UBSan once** over `c_consumer` and `sdk_conformance` (new lifetime code: lazy span indices, page-owned text, table-owned bounds, box and timing tables; the 4a.2 route, `ASAN_OPTIONS=halt_on_error=1:detect_container_overflow=0`); **macOS TSan once**: a small `run_lifecycle`-style case where 4 threads open the same fresh table's string columns and the same page's text (the `call_once` claim of b2/b3), with a bite (remove the `call_once`) |
| 4b.3 | `uv sync --reinstall-package docling-pdf` + `test_unit_native_conformance.py` (check that `_native` is newer than `native.cpp`, B29) | the new rows in Python; view-lifetime tests for the new views (the existing pattern); stub regenerated and drift-clean; **the corpus parity run once** (below) |
| 4b.4 | `cargo +1.100.1 test` | `cargo +1.75.0 test`, `cargo fmt --check`, `cargo clippy --all-targets`; then once on macOS: the **whole** `uv run --no-sync pytest tests` (4a.4 baseline 1387 passed / 2 known failures / 15 skipped of 1404, plus the L67 tests and 4b's new ones; it includes `test_regression_parse.py` and `test_regression_threaded_parse.py`, the legacy engine path on the corpus), ctest both builds, `uv run pre-commit run --all-files` |

**The corpus, once, through the common engine (L62 (3)).**
- No existing harness reads the new API. `test_regression_parse.py` and `test_regression_threaded_parse.py` check
  the legacy objects against docling-core truth.
- 4b.3 adds one opt-in Python test, `tests/test_regression_native_parity.py` (≈ 150 lines). Over
  `REGRESSION_PAGE_SELECTION` (`tests/regression_page_selection.py`) it decodes each document twice: through
  `_native` (C ABI → engine), and through the legacy `DoclingThreadedPdfParser` (same engine, same default config).
- For every page it compares every 4b field **exactly** against `_require_page_decoder()`: cells of the three kinds,
  shapes and bounds, images, widgets, hyperlinks, geometry, `shape_lines` and `connected_shape_bounds` against the
  legacy queries, and `text(PLAIN/LAYOUT)` against `PdfEditor.extract_text`.
- It proves the field mapping (wrong member, frame, filtering) on real documents. It is also the reading side 5a
  needs.
- Python only: the other languages share the C ABI and are covered by the TSV (L63 rule 1).

**Not run in 4b** (L62 (3)):
- no Windows VM ("MSVC: not verified"); the next VM session builds the 4b ABI first;
- no RHEL replay, no Linux container: the new code is portable C++ and the no-Python build runs on macOS as
  `build-native`. "Linux: not verified in 4b" goes in the report.
- no four-language corpus runs;
- no Python sanitizer run: the new Python views use 3c's owner mechanism, proven under ASan in 3c.3/3c.4.

---

## 6. Proposed split

Serial, on `main`, one agent and commit series per sub-step, one Codex review of all of 4b at the end (as 4a).

| Sub-step | Goal | Scope | Exit | Size |
|---|---|---|---|---|
| **4b.1 page content, C and C++** | every table and field of §3.1–§3.5 | core: shape getters `const T&` (b4), `page_dimension` const getters + `/UserUnit` (A4); C: `cell_field` extended, lazy string indices (b3), shape fields + bounds, table kinds `IMAGES`/`WIDGETS`/`HYPERLINKS`/`TIMINGS`, `dpdf_page_box`/`size`/`rotation`/`user_unit`; SDK: typed accessors, `ImageTable`, `WidgetTable`, `LinkTable`, `TimingTable`, `Geometry`; `content.pdf` + fixture writer; TSV rows; C and C++ runners; spec C/C++ columns §7–§8 | C and C++ conformance, existing rows unchanged; ctest both builds | ≈ 900–1,200 lines, 3–4 h |
| **4b.2 queries and options, C and C++** | `text`, the two shape queries, O1, normalization | b7 move + editor call; `dpdf_page_text` (b2); `dpdf_page_shape_lines`, `dpdf_page_connected_shape_bounds`, `BoxTable` (b9); per-request `decode_config`, `keep_shapes`, `char_normalization`, `MISSING_CONTENT` paths, b8; SDK `DecodeOptions`, `TextMode`, `ShapeLineOptions`; TSV verbs; runners; spec §1.2 (text owner), §1.4 (which calls block: `text`, queries), §6.1, §7 | C/C++ conformance; editor text tests unchanged; ASan/UBSan and TSan clean, bite caught | ≈ 700–900 lines, 3 h |
| **4b.3 Python** | the uniform Python surface | `_native`: new tables with row views (`Shape`, `Image`… named per spec), lazy string columns in row views, geometry properties, `text`, queries, `PageRequest` keywords `keep_shapes`, `char_normalization`, GIL release for `text`/queries; stub; Python runner verbs; parity test; spec Python column | Python conformance; parity run on the corpus clean | ≈ 600–800 lines, 3 h plus ≈ 20–30 min run |
| **4b.4 Rust + final** | U9 on 4b; the step's checks | `page.rs` tables and accessors (`fields!`), `Geometry`, `text`, queries, `DecodeOptions`; Rust runner verbs; spec Rust column; final checks of §5 | Rust conformance on 1.100.1 and 1.75.0; final checks at baseline plus new tests | ≈ 500–700 lines, 2–3 h plus the 27 min suite |

**Alternatives.**
- 4b.1 + 4b.2 as one agent: that is 4a.2's size, which needed a cut, so no.
- 4b.3 + 4b.4 as one agent, if 4b.3's context stays small.
- The parity test could move to 4b.4. It belongs with the Python binding it reads.

---

## 7. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | **O1**: a decode-time `keep_shapes` opt-out per request | (i) add it, default true; with it off, every shape read gives `MISSING_CONTENT`; refused together with `renderable`; (ii) no opt-out: shapes always kept (plan §5's default) | **(i)**. Numbers: +5.6 % time and +0.90 GiB peak RSS on bo767 parse (L45), −91 % RSS / −31 % time on shape-heavy pages. Docling already turns shapes off in its default no-render mode (`docling_parse_backend.py:396`), so (ii) makes the new path slower for Docling. Code cost ≈ 60–80 lines of C plus ≈ 10 per binding; the decoder already supports it. |
| A2 | Which **decode tuning** options 4b exposes (spec §11 says "the other decode options (4b)") | (i) only `do_char_normalization` (Docling sets it); the rest land when a 5b test port needs them; (ii) every non-deprecated legacy `DecodeConfig` field now (≈ 11 setters in four languages); (iii) none in 4b | **(i)**. One consumer-backed knob. The others have only legacy tests as callers, and 5b decides port-or-delete per test (L63 rule 2). Additive; the ABI is unfrozen until 5c. |
| A3 | **Shape points**: plan §4 says "flat + offsets" | (a) per-row point spans (as today) plus per-path bounds columns; (b) flat points via a second, point-per-row table built at open (a copy); (c) flat storage in the core | **(a)**. Corpus: today's views cost 51 µs per page on average (0.07 % of the parse). The one consumer that walks points wants bounds. (b) is a second shape store with no measured caller; (c) rewrites `page_shape` under the legacy path. Plan §4 is amended. |
| A4 | **Scope cuts** in plan §4's list | (i) `annotations()` and `diagnostics()` not in 4b (no parser-page data exists for either); cell fields as §3.1, i.e. the transient contraction flags and the #488/#490 internals not exposed; `user_unit` added (one `/UserUnit` read in `page_dimension`, as the editor already reads it); (ii) as the plan lists, building annotation and diagnostics capture into the decoder | **(i)**. Each item would be new decode capability, not a port (L42), with no consumer. `user_unit` is ≈ 10 lines and lets 4e's "editor page equals parser page" hold for geometry. All are additive later. |

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Four sub-steps, reviewed together (§6) | sized by context; C/C++ first, then Python, then Rust, as 4a |
| b2 | `dpdf_page_text` returns a span owned by the page, computed once per mode (`std::call_once`) | no new handle family, no double computation; C++/Python/Rust copy once, named in the spec |
| b3 | String span indices are built per field on first use (`std::call_once`) | pays only for fields read; tables stay safe for concurrent readers; one TSan check |
| b4 | Shape scalar getters return `const T&` so columns stride over the stored shapes | zero copy (L57); no behaviour change; callers unchanged |
| b5 | `field_flags` is an I32 column over the `uint32_t` | `/Ff` uses bits 1–28; a U32 dtype in four languages has no value |
| b6 | Row views for the new tables in Python as for `Cell`; generic `column(field)` everywhere; typed accessors from one field list per language | U1 uniformity at the lowest per-field cost |
| b7 | `text(mode)`'s algorithm moves once into `src/edit/text_layout.h` and the editor calls it | one implementation for parser and editor; not an unrelated change (the new API shares it) |
| b8 | Parse-only requests set `extract_bitmap_pixels = false` (3b's config decoded samples nobody can use) | introduced by 3b on the code 4b.2 rewrites; no output change; 4c's `keep_image_bytes` turns it back on |
| b9 | `shape_lines` and `connected_shape_bounds` return a box table (`x0,y0,x1,y1`) | reuses the table, column and lifetime machinery; no array-out convention |
| b10 | `TIMINGS` is a table kind (`key`, `seconds`) copied from `to_sum_map()` | no new handle family; the legacy accessor kept, cheaply |
| b11 | `rotation` reports the applied `/Rotate` (0/90/180/270), not legacy's residual `angle` (0) | the plan's meaning; legacy's value is uninformative (probe 3); 5a's conversion notes it |
| b12 | The corpus runs once, as the Python parity test against the legacy decoder of the same engine (§5) | L62 (3); the only check that the field mapping is right on real documents; also what 5a needs |
| b13 | No VM, no RHEL replay, no Linux container in 4b; ASan/UBSan and TSan on macOS once in 4b.2 | L62 (3), L40; portable code; the 4a.2 routes |
| b14 | Spec: §1.2 (page-owned text span), §1.4 (`text`, queries and the first string-column read are "once" costs), §7 (geometry, text, queries), §8 (all fields), §6.1 (request options), §11 updated (4c/4d/4e/5b homes) | the one spec (plan §3) |
| b15 | Docling migration notes (plan §11) gain: `get_thin_shape_boxes` → bounds columns; `keep_shapes=false` makes shape queries `MISSING_CONTENT`, where today they return empty (§9 U1); NUL glyphs arrive as `\0` in spans as today | Docling owns the adapter (L3); recorded for its PR |

---

## 8. Plan text that is overclaimed, over-cautious or misplaced

| Plan text | Finding | Action |
|---|---|---|
| §4 `AnnotationTable annotations()` | the parser page has no annotation data; legacy has none per page | A4: out of 4b (4e or post-v1) |
| §4 `Diagnostics diagnostics()`, "recovery diagnostics" | nothing is stored; QPDF warnings go to the log (`document.h:306-327`) | A4: post-v1 |
| §4 "user unit" | the parser never reads `/UserUnit` | A4: one read in 4b.1 |
| §4 cell fields "ligature and space flags", #488/#490 fields | the code marks them transient or internal (`page_cell.h:104-145`); legacy never exposed them | A4 |
| §4 "points (flat + offsets)"; L57 "4b considers flat arrays" | measured: no case (§3.3) | A3 |
| §4 shapes "line width, colours" | understated: 5a needs the whole compared graphics state | §3.3 |
| §4 "text is `{uint32 offsets, utf8 blob}`", "fonts are an interned table plus an index column" | superseded by L57 (spans, no arena); font names are span columns, no interning (no measured need) | plan note |
| §4 `encoded_images()`, `render(cfg, RenderContext&)` in the `Page` sketch | 4c per §14 | none in 4b |
| §14 4b "page-number rows of §10 that belong to pages" | already done in 4a; page content carries no page numbers (§3.9) | report states it |
| §14 4b exit "regression corpus in all four languages" | amended by L62 (3) | §5 parity run |
| spec §11 "the other decode options (4b)" | plan §14 4b is silent; only one has a consumer | A2 |
| §5 "Char, word and line cells are always kept" | holds: the C ABI never turns cells off (`docling_pdf.cpp:105-111`) | none |

---

## 9. Findings while scoping (classification, L42)

| Item | Class | Action |
|---|---|---|
| C ABI parse-only pages defilter and keep every image's samples (`extract_bitmap_pixels` default, `config.h:65`; `docling_pdf.cpp:105-111`) | **introduced by 3b**, latent (no output change; time and retained memory) | fix in 4b.2 (b8) |
| Legacy `PdfPageGeometry.angle` is 0 for a rotated page (residual after normalisation, `page_dimension.h:118`; probe 3) | pre-existing upstream behaviour, legacy-only | no fix; b11; 5a note |
| U1: Docling's no-render mode drops shapes (`docling_parse_backend.py:396`) but still asks for shape lines and bounds (`page_preprocessing_model.py:100-101`), which then come back empty | **upstream (Docling)** | Docling migration note (b15), not docling-pdf's backlog |
| `page_item<PAGE_SHAPES>::get()` skips empty shapes, while the objects and the C table keep them | checked: **no empty shape on the whole corpus** (probe 2) | none |

No new backlog entry is needed. **B31** is free for the first non-critical item 4b's implementation finds.

---

## 10. Top risks

1. **Field mapping errors that the small fixture cannot see.** Examples: a box in the wrong frame, the image
   visibility filter, widget cells, normalization. The TSV checks a handful of values. Mitigation: the exact-equality
   corpus parity run in 4b.3 (b12).
2. **4b.1's size.** It touches every table in C and C++ at once. Mitigation: the generic verbs mean most new fields
   are TSV rows, not runner code. The host may cut 4b.1 after the cell and shape fields if the context grows.
3. **Lazy indices and the page-owned text are the step's only new concurrency.** A missing `call_once` would race
   readers that spec §1.4 allows. Mitigation: b2/b3 with the TSan check and its bite.
4. **Docling-visible semantics change for `keep_shapes=false`** (`MISSING_CONTENT` instead of empty lists).
   Correct by plan §5, but Docling's adapter must not ask for shapes it switched off. Mitigation: b15 note.
5. Smaller: B29 (a stale `_native` after a failed build) in 4b.3; MSVC first-compile issues of the new C code surface
   only at the next VM session.
