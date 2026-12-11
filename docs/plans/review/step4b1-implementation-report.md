# Step 4b.1 implementation report: page content tables and geometry in C and C++

Base `ed0efbf` (tree clean). The host's `26e8284` (LEDGER only) landed on `main` before the first 4b.1 commit; it is
not part of 4b.1. Inputs: L68–L72 (they override the scoping report where they differ), L60, L62, L63, L57, L42,
L40; `review/step4b-scoping.md` §3.1–§3.5, §4, §5, §6 (4b.1 row), §7 (b) b3, b4, b5, b6, b10, b11; plan §3, §4 (with
L70's shape-points amendment); spec §7, §8, §10. Route: macOS arm64, Apple clang, CMake, CPython 3.15 (`.venv`).
No Linux, Windows, container or sanitizer run (brief; 4b.2 runs ASan/UBSan and TSan). **MSVC: not verified. Linux:
not verified in 4b.1.**

**Verdict: done.** Every table and field of scoping §3.1–§3.5 as decided is in the C ABI and the header-only C++
SDK: 16 more cell fields, the shape bounds and full graphics state, four new table kinds, and geometry. One new
fixture (`content.pdf`) and 90 new rows pass in C and C++ (170 rows in all). Python and Rust skip the new rows until
4b.3 and 4b.4, and their suites stay green.

## 1. Commits

| Commit | Subject |
|---|---|
| `641c10f` | feat(4b.1): page content tables and geometry in the C ABI and C++ SDK |
| `3d03160` | test(4b.1): content.pdf and the 4b.1 conformance rows in C and C++ |
| `6d723e4` | docs(4b.1): spec C and C++ columns for the content tables and geometry |
| `5d7b262` | chore(4b.1): the Rust runner counts the rows it skips; a comment |
| (this report) | docs(4b.1): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. `641c10f` was checked on its
own with the test changes stashed: build, then `c_consumer` and `sdk_conformance` on the old 80 rows, 0 failures.

`git diff --stat 26e8284..5d7b262`: 14 files, +812/−136 (`src/capi/docling_pdf.cpp` +258/−77,
`include/docling_pdf.hpp` +132/−13, `spec.md` +84/−18, `slice.tsv` +99, the four runners +135/−11, core headers
+35/−14, fixture writer +50/−2, `content.pdf` 2.1 kB).

## 2. What changed

### 2.1 Core (only what the new API needs, scoping §4)

- `page_shape.h`: the seven scalar getters (`get_has_graphics_state`, `get_line_width`, `get_miter_limit`,
  `get_line_cap`, `get_line_join`, `get_dash_phase`, `get_flatness`) return `const T&` (b4). Callers copy as before.
  The pybind11 bindings return a Python number as before (the 24 shape, widget and geometry tests pass, §4).
- `page_dimension.h`: the six existing getters are `const`. New `get_bbox() const` (the cell frame) and
  `get_user_unit() const`, with one `/UserUnit` read in `execute()` (default 1, locale-safe read; A4). `get()` JSON
  and `init_from` are unchanged, so the truth files stay byte-comparable.
- `page_storage.h`: `get_page_frame_angle() const`, the `/Rotate` the decoder applied (D3).

### 2.2 C ABI (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`)

- **One field list per table kind** (`field_def`: name, dtype, element address or span row). A table is `first`,
  `rows`, `stride` and the list. `dpdf_page_table` binds the stored rows and copies nothing, except `TIMINGS`.
  `dpdf_table_column` looks the field up in the list. The old `cell_field` and the per-kind branches are gone.
- **Cells** gain `x0`…`y1`, `space_width`, `font_name`, `font_key`, `widget`, `has_clip_bbox`, `clip_x0`…`clip_y1`,
  `mcid`, `artifact_type`, `artifact_subtype` (§3.1; D5). The A4 exclusions stay unexposed.
- **Shapes** (L70): `x`, `y` stay per-row spans. New: four contiguous bounds columns `x0,y0,x1,y1`, owned by the
  table and computed on first read under `std::call_once` (D6, D7). Also the regression's graphics state:
  `has_graphics_state`, `line_width`, `miter_limit`, `line_cap`, `line_join`, `dash_phase`, `dash_array`
  (SPAN_F64), `flatness`, and `rgb_stroking_r/_g/_b`, `rgb_filling_r/_g/_b` (strided into the `std::array<int,3>`).
  There is no flat point store.
- **New kinds** (b10): `DPDF_TABLE_IMAGES 5` (12 fields, §3.4), `_WIDGETS 6` (`field_flags` is I32 over the
  `uint32_t`, b5), `_HYPERLINKS 7`, `_TIMINGS 8` (`key`, `seconds`: copied from `to_sum_map()` when the table
  opens, sorted by key).
- **Span columns are built on first read** under `std::call_once`, one `once_flag` per field (b3). This includes the
  existing `text` and shape `x`/`y`, which were built at table open before (D2).
- **Geometry** (b11): `dpdf_page_box(page, DPDF_BOX_MEDIA..ART, x0, y0, x1, y1, err)`, `dpdf_page_size`,
  `dpdf_page_rotation` (applied `/Rotate`, normalised to 0/90/180/270) and `dpdf_page_user_unit` (D10).
- Exports: 47 → **51** `dpdf_*` symbols, nothing else (`nm -gU`; `check_exports` passes).

### 2.3 C++ SDK (`include/docling_pdf.hpp`)

- Each table class has one accessor per field, from one local macro (`DOCLING_PDF_FIELD`, `#undef`ed). The
  accessor's name is the field string, so a name cannot drift; a wrong type throws `invalid_argument` at the call.
- `CellTable` and `ShapeTable` are extended. New: `ImageTable`, `WidgetTable`, `LinkTable`, `TimingTable`, and
  `Page::images()`, `widgets()`, `hyperlinks()`, `timings()`.
- `struct Geometry { Rect media, crop, bleed, trim, art; double width, height; int rotation; double user_unit; }`
  and `Page::geometry()` (D12).

### 2.4 Tests

- `tests/conformance/make_fixtures.py` gains `content_pdf()`; `content.pdf` was written alone, without rerunning
  the whole script (which would re-encrypt `encrypted.pdf`), and `slice_pdf()` was checked to reproduce
  `slice.pdf` byte for byte. Page 1 has:
  - an en dash (WinAnsi `\226`; read as `1-2` under the default normalization);
  - `Clipped` under a clip;
  - `Tagged` in `/P <</MCID 0>>`, and `Footer` in `/Artifact <</Type /Pagination /Subtype /Footer>>`;
  - a 3×2 image drawn partly clipped and again clipped away;
  - one rectangle `1 0.2 0 RG 0 0.6 1 rg 3 w 1 J 2 j 5 M [4 2] 1 d 2 i … B`, with a distinct value per channel and
    per field;
  - a `/URI` link;
  - a `/Tx` widget with `/TU`, `/Ff 4096` and an appearance stream, whose cells carry `widget = 1`.

  Page 2 has five distinct page boxes and `/UserUnit 2`. `slice.pdf` is unchanged, so the existing rows keep their
  values.
- **90 new rows** in `slice.tsv`, using the existing verbs `rows`, `text`, `f64`/`i32`/`u8`, `column`, `points` and
  `bad_field`, plus one new verb, **`geometry`** (L63 rule 1: it checks the boxes' frame, rotation of the
  `/Rotate 90` page, size and user unit). `text` takes an optional field, `*` for "any row", and `-` for the empty
  text (D1).
- C (`c_consumer.c`): the new table names, the `text` extension, `geometry`; `MAX_ROWS` 128 → 256.
- C++ (`test_sdk_conformance.cpp`): the same. `points` reads any SPAN_F64 field. A C++-only `accessor_case` (no
  row) calls every typed accessor once on `content.pdf`, which checks each accessor's dtype, and checks that the
  shape bounds are contiguous (`as_span()`).
- Python (`test_unit_native_conformance.py`) and Rust (`tests/conformance.rs`) skip rows whose file is
  `content.pdf` or whose verb is `geometry`, until 4b.3 and 4b.4 (D9). Rust prints the skipped count.

### 2.5 Spec (`docs/api/spec.md`)

- §7: a geometry row (constants, frame, rotation vs legacy `angle`, defaults) and the new table kinds.
- §8: 8.1 cells (+7 rows), 8.2 shapes (bounds and graphics state; no flat store, L70), and new 8.3 images,
  8.4 widgets, 8.5 hyperlinks and 8.6 timings. The Python and Rust columns read "4b.3" and "4b.4".
- §1.2: bounds and timing rows are owned by the table. §1.4: the first read of a span column or of the bounds
  builds it once (`call_once`), and `TIMINGS` copies at open. §1.8: the wrapper list. §1.9: the cost note follows
  §1.4.
- §10: `content.pdf`, the `geometry` verb, the `text` and `points` extensions, the new table names, and the Python
  and Rust skips. §11 is updated.

## 3. Design choices and deviations from the scoping

| # | Scoping / brief | Done | Why |
|---|---|---|---|
| D1 | §5: timings checked "through a `text`-by-key lookup, or `column` on `key` with an order-free compare" | `text` gains an optional field argument, row `*` (any row) and `-` (empty) | One verb reads every string field of every table; the `decode_page` key is checked without depending on how many keys a page has. Not a new verb (L63). Python and Rust must implement the same three points in 4b.3/4b.4 |
| D2 | b3: "each string field's index on its first `dpdf_table_column` call" | all span columns, including the existing `text` and shape `x`/`y`, are lazy | One mechanism is less code than eager plus lazy. `view_after_release` and `view_after_unload` still pass. Spec §1.4 says which call pays |
| D3 | §4: core changes limited to b4, `page_dimension` getters, `/UserUnit` | plus `page_storage::get_page_frame_angle() const` (one line) | b11 needs the applied `/Rotate`; `page_dimension`'s `angle` is the residual after rotation (0) |
| D4 | §3.5 "const getters for its box and boundary" | the existing getters made `const`, plus `get_bbox()` | the cell frame (`dpdf_page_size`) had no getter |
| D5 | §3.1 / §1.2 count "17 fields", "29 fields" | the fields the §3.1 table names: **16** new, **27** per cell row | the scoping's count is off by one; nothing in its list was left out |
| D6 | §3.3 bounds | NaN for a row without points | the scoping is silent; 0 would read as a real box. No such row exists on the corpus (scoping probe 2) |
| D7 | §3.3 "computed in C once per table" | once per table, on the first bounds read (`call_once`), not at open | the same rule as D2: a reader that never reads bounds pays nothing |
| D8 | §5 verbs for 4b.1 | `geometry` only, plus one C++-only check without a row | `page_text`, `shape_lines`, `connected_bounds`, `keep_shapes`, `char_normalization` are 4b.2's |
| D9 | brief: "follow how 4a.2 marked rows pending" (a verb set) | skip by `file == content.pdf or verb == geometry` | the new rows use existing verbs on new tables, so a verb set cannot select them. 4b.3 and 4b.4 delete the two lines |
| D10 | §3.5 signatures | `dpdf_page_box` takes `err` (unknown box is `INVALID_ARGUMENT`); `size`, `rotation`, `user_unit` do not | as `dpdf_page_number`: they cannot fail except on NULL |
| D11 | — | `rust/docling-pdf-sys/src/bindings.rs` is **not** regenerated; it lacks the 4 functions and 9 constants | the pinned bindgen runs in the Ubuntu container (no containers in 4b.1; no local bindgen). Rust uses none of them yet; 4b.4 regenerates and runs the drift check |
| D12 | §3.5 "a `Geometry` value with `Rect`s" | field names `media`, `crop`, `bleed`, `trim`, `art`, `width`, `height`, `rotation`, `user_unit` | the `geometry` verb uses the same names; Python and Rust follow the spec |

Nothing was deleted except what the new code replaces: the old `cell_field` function, the per-kind table members,
and the cell-only stride `static_assert`, which `bind_rows` now asserts for every item type.

## 4. Test results (macOS arm64)

| Check | Result | Baseline (4a fix-up / 4a.4) |
|---|---|---|
| `c_consumer` (build-native) | **170 rows, 0 failures** | 80 rows |
| `sdk_conformance` (build-native) | **170 rows + closed, 0 failures** (closed, message, accessors) | 80 rows |
| Bite: 9 new expected values changed in a scratch copy of the TSV (widget text, crop box, a fill channel, the timing key, an empty artifact type, the dash array, rotation 90, user unit, a bound) | caught: **9 failures in C, 9 in C++** | — |
| ctest `build-native` (Python off, C API on), every target rebuilt | **12/12** | 12/12 |
| ctest `build-py` (Python on), every target rebuilt | **20/20** | 20/20 |
| exports of `build-native/libdocling_pdf.dylib` | **51** `_dpdf_*`, nothing else | 47 |
| `uv sync --reinstall-package docling-pdf` (6 min) | exit 0. Freshness (B29): `_native` and `pdf_parsers` 21:57, bundled `libdocling_pdf.dylib` 21:56, newer than `native.cpp` (15:03) and `docling_pdf.cpp` (21:52); the library carries the new code (`strings`: "unknown box") | — |
| `pytest tests/test_unit_page_geometry_boxes.py test_unit_shape_boundary_origin.py test_unit_shape_queries_page_frame.py test_unit_acroform_widgets.py test_unit_widget_appearances.py` | **24 passed** | — |
| `pytest tests/test_unit_native_conformance.py` | **98 passed, 90 skipped** (the 90 new rows) | 97 passed at 4a.4; +1 is a non-row test added after 4a.4 |
| `cargo +1.100.1 test --locked` in `rust/` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **16 passed, 0 failed**; conformance "170 rows, 90 skipped, 0 failures"; the `error[E…]` lines are the 7 `compile_fail` doctests | 16 passed |
| `cargo fmt --check`, `cargo clippy --all-targets` (1.100.1) | clean | clean |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) | green |

## 5. Not verified

- No sanitizer run: the lazy indices and the table-owned bounds and timing rows are new lifetime and concurrency
  code. 4b.2's ASan/UBSan and TSan runs cover them, including the 4-thread first-read case with its bite (scoping
  §5).
- Not verified on MSVC, Linux or RHEL (L62 (3)). The new code is portable C++20, but two things are worth a look
  at the next VM session: the captureless-lambda-to-function-pointer aggregate initialisers in `field_def`, and
  `timing_row`'s stride under MSVC's 32-byte `std::string` (40 bytes, still a multiple of 8).
- Rust bindgen drift (D11).
- The whole Python suite and the corpus regressions were not run (the brief lists the files above). The core edits
  change no value: a `const T&` return, `const` getters, a new member that nothing else reads.
- Field mapping on real documents: the 4b.3 corpus parity run (scoping b12).

## 6. Backlog candidates (next ID B31)

| ID | Item | Class | Evidence |
|---|---|---|---|
| B31 (candidate) | A `/Rotate` that is negative or ≥ 360 (`-90`, `450`) reaches `page_dimension::rotate` unnormalised. Its switch knows only 0/90/180/270, so it warns and uses delta (0, 0). `rotate_contents` only skips angles with `angle % 360 == 0`. Content may then land outside the frame, while `dpdf_page_rotation` reports the normalised value. **Not probed.** | pre-existing (upstream docling-parse) | `src/parse/pdf_decoders/page.h:1388-1415`, `src/parse/page_items/page_dimension.h` `rotate()` |

No other finding. The stale `libdocling_pdf.8.0.0.dylib` (28 Nov) in `/tmp/step3b1/build-native` is an old build
artefact outside the repo; nothing links it.
