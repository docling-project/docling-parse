# Step 4b.3 implementation report: the Python surface of 4b, and the corpus parity run

Base `57320cb` (tree clean). Inputs: L68–L74 (they override the scoping report where they differ), L60, L62, L63,
L65, L67, L56/L57, L42, L40; `review/step4b-scoping.md` §3, §5 (4b.3 row, "The corpus, once, through the common
engine"), §6 (4b.3 row); `review/step4b1-implementation-report.md`, `review/step4b2-implementation-report.md`,
`review/step4a3-implementation-report.md`; `docs/api/spec.md`. Route: macOS arm64, Apple clang, CPython 3.15
(`.venv`), nanobind 3.1. No VM, no container, no sanitizer run (brief). **MSVC: not verified. Linux: not verified
in 4b.3.**

**Verdict: done.** `docling_pdf._native` binds everything 4b.1 and 4b.2 added to the C ABI and the C++ SDK. All 214
TSV rows run in Python, with none skipped. The new views keep their page alive. The stub is regenerated and has no
drift. The corpus parity run compared **99,718,260 values on 1,021 pages of 466 documents with 0 mismatches** (83 s).
No C, C++ SDK, engine, legacy-path or Rust change.

## 1. Commits (`57320cb..`, this report last)

| Commit | Subject |
|---|---|
| `b5b3369` | feat(4b.3): _native binds the 4b content tables, geometry, text, shape queries and decode options |
| `b68de23` | docs(4b.3): spec Python column for the content tables, geometry, text, queries and decode options |
| `85f83c4` | test(4b.3): corpus parity of _native against the legacy decoder (opt-in) |
| `06cc981` | test(4b.3): Page.text releases the GIL (a heartbeat runs during ten layout reads) |
| (this report) | docs(4b.3): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. Each was checked at its own
commit: the build, then `tests/test_unit_native_conformance.py`. `git diff --numstat 57320cb..06cc981` touches 6
files, +1,572/−226:

- `src/python/native.cpp` +297/−88;
- the stub +584/−28;
- `spec.md` +65/−51;
- the runner +264/−59;
- the parity test +336;
- `docling_pdf/__init__.py` +26.

Nothing changed under `app/`, `docling_pdf/pdf_parser.py`, `src/engine`, `src/parse`, `include/` or `rust/`.

## 2. What changed

### 2.1 `_native` (`src/python/native.cpp`)

- **One generic table and row-view mechanism** replaces the 3c `Cell`-only code (`cell_columns`, `cell`,
  `cell_iterator`, the hand-written `CellTable` binding). That code is deleted because the new mechanism replaces it.
  - `row_table<Base, Tag>` wraps an SDK table class.
  - `row_view<Tag>` is a row: a shared `row_columns` and an index.
  - `row_columns` holds a retained `dp::Table` and one slot per field. **Each column is taken on its first read
    through a row view** (scoping §3.2), so a row view builds the span index only of the string fields it reads.
  - `field_binder` binds each field once, on the table and on its row view, from one field list per table kind. The
    order and names are those of spec §8 and the C++ accessors.
- **How each kind of field appears in Python** (spec §1.9 "Fields"):

  | Field kind | On the table | On the row view |
  |---|---|---|
  | Scalar | a `memoryview` property (strided, zero copy, owner-retaining, as before) | `float`, `int`, or `bool` for U8 |
  | SPAN_UTF8 | a method returning `list[str]` | `str` |
  | SPAN_F64 | a method returning `list[memoryview]` (`x()`, `y()`, `dash_array()`) | a `memoryview` that retains the column |

  `Table.column(field)` reads any scalar field. Its dtype comes from a name→dtype map that is filled when the fields
  are bound; at bind time, a name with two dtypes raises.
- **Tables and their row views:**

  | Table | Row view |
  |---|---|
  | `CellTable` | `Cell` (27 fields) |
  | `ShapeTable` | `Shape` (20 fields: `x`, `y`, the bounds, the graphics state) |
  | `ImageTable` | `ImagePlacement` (D1) |
  | `WidgetTable` | `Widget` |
  | `LinkTable` | `Link` |
  | `TimingTable` | `Timing` |
  | `BoxTable` | none: columns only (D2) |

  Every table has `len`, `t[i]` (negative from the end), iteration, `close`/`with`, and copies that keep the table's
  kind. `close()` also drops the cached row columns, as before.
- **Page:**
  - `geometry` is a property returning a `Geometry` value: `media`, `crop`, `bleed`, `trim`, `art` as `Rect`, plus
    `width`, `height`, `rotation` and `user_unit` (D5).
  - `images()`, `widgets()`, `hyperlinks()`, `timings()`.
  - `text(mode=TextMode.plain) -> str`.
  - `shape_lines(horizontal=True, vertical=True, tolerance=0.001) -> BoxTable`.
  - `connected_shape_bounds(tolerance=0.0) -> BoxTable`.
  - `text` and the two queries **release the GIL**. They copy the page wrapper first, as `render` does.
- **Decode options:** the three `PageRequest` factories take all thirteen `DecodeOptions` fields.
  - `renderable` stays positional-or-keyword, as it was. The twelve options that 4b.2 added are keyword-only (D3).
  - Each default comes from `dp::DecodeOptions{}`, so it is never written twice.
  - These are exactly the options the C ABI has after L74; `max_num_lines` and `max_num_bitmaps` are not among them.
- **Enums:** `TextMode` (`plain`, `layout`) and `PageBoundary` (`crop`, `media`).

### 2.2 `docling_pdf/__init__.py`

The 13 new public names are added to the lazy re-export: `TextMode`, `PageBoundary`, `Shape`, `ImagePlacement`,
`ImageTable`, `Widget`, `WidgetTable`, `Link`, `LinkTable`, `Timing`, `TimingTable`, `BoxTable`, `Geometry`. Checked:
the set of public `_native` names equals `_NATIVE_EXPORTS`, and every `docling_pdf.<name>` is the `_native` object.
None of these names collides with a legacy name or a submodule. This file holds only the re-export of the native API;
the legacy modules are untouched.

### 2.3 Python conformance runner (`tests/test_unit_native_conformance.py`)

- **The 4b.1 skip (D9) is removed.** Python runs every row. Rust keeps its skip until 4b.4.
- **The same generic options mechanism as C and C++ (4b.2 D4):**
  - `name=value` args are taken out of the positional args into `Row.opts`.
  - `_options()` turns them into `PageRequest` keyword arguments over `renderable`.
  - They reach both the content verbs (`_doc`) and the contract verbs (`_request`/`_requests`, for `select_error`).
- **Verb changes:**
  - `rows` and `intersects` also accept an expected status name.
  - `text` takes an optional field, `*` (any row) and `-` (the empty text), on any table.
  - `points` reads any SPAN_F64 field through both the table and the row view.
  - New: `geometry`, `page_text` (read after the run, parser and source wrappers are closed), `shape_lines` and
    `connected_bounds`. The last two also check that the box columns are contiguous.
  - The new table names: `images`, `widgets`, `hyperlinks`, `timings`.
  - `f64`/`i32`/`u8` now read every field three ways: through `column()`, the typed property and the row view, on
    every table.
  - `column` reads the named field through the row views. Before, it read `r_x0`, which only matched by chance on
    the `x0` row.
- **Rows Python cannot express** (D4): `page_boundary=trim` and `page_text … bad` hold values outside a Python enum.
  As for `log_level 9`, the runner checks that the binding refuses them with `TypeError`.
- **Restructure:** the content verbs moved into `_content_row()`, because ruff's complexity limit (C901) was exceeded.
  No behaviour change.
- **New and extended tests:**
  - `test_content_views_keep_their_owner_alive` follows the existing pattern. Every new kind of view is read with
    `tobytes()` only after every other holder is gone and its table is closed: a cell column, string fields first
    read through a row view after their table was closed, shape bounds (contiguous), a `dash_array` span through the
    table and the row, image, widget, link and timing columns and rows, and a box table column.
  - `test_close_raises_closed` also checks `geometry`, `text`, both queries and the four new tables on a closed page,
    and the shape columns and rows on a closed table.
  - `test_copy_rules` also covers the new tables and row views.
  - `test_native_work_releases_the_gil` gains the mode `text`: ten `text(layout)` reads on a 30,000-word page while a
    heartbeat thread must tick.

### 2.4 Spec (`docs/api/spec.md`)

- Header: 4b.3 is done.
- §1.9:
  - names: the factories' keyword-only options, `Geometry`, the enums;
  - the new "Fields" rule;
  - "Row views" for all tables;
  - the GIL list gains `text`, `shape_lines` and `connected_shape_bounds`.
- The Python cells of:
  - §6.1 (the option setter row);
  - §7 (geometry, tables, text, both queries);
  - §8: the table header, every field row of 8.1–8.6, and the row-view names in the column headers.
- §10: Python runs every row; the two enum cases; the new view test; the opt-in parity test.
- §11: Python is removed from the list of what is not yet specified.

### 2.5 The parity test (`tests/test_regression_native_parity.py`, opt-in)

**How it is run:**

- It is opt-in through `DOCLING_PDF_TEST_NATIVE_PARITY=1` (D6).
- Over `tests/data/regression/*.pdf` it takes the selected pages (`PARSER_PAGE_RESTRICTIONS` =
  `REGRESSION_PAGE_SELECTION`). The one document the selection does not list, `boe-a-2022-7191-p1.pdf`, is decoded
  whole, as `test_regression_parse.py` does.
- Each document is decoded twice, both with the default decode config:
  - through `_native`: `Parser(threads=4)`, `PageRequest.pages(...)`, parse-only;
  - through `DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="fatal", threads=4))`, with the default
    `DecodeConfig` and `ContentConfig`.
- If a legacy load fails, the native load must fail too. The page sets must be equal, and so must the sets of failed
  pages.

**What is compared, exactly** (NaN equals NaN), against `_require_page_decoder()`:

- **Cells**, all three kinds, all 27 fields.
- **Shapes:**
  - `x`, `y` and `dash_array` per row, against `get_x`/`get_y`/`get_dash_array`;
  - the bounds, against the min/max of the legacy points;
  - the seven graphics-state scalars and the six colour channels.
- **Images**, all 12 fields, over every placement, visible or not (the legacy decoder container, not the filtered
  Python path).
- **Widgets** (10 fields) and **hyperlinks** (5).
- **Timings:** the key set only. The values are machine timings of two different decodes.
- **Geometry:**
  - the five boxes, against `get_*_bbox()`;
  - `width`/`height`, against `PageParseResult.page_width`/`page_height`;
  - `rotation` and `user_unit`, against the editor's page (D7).
- **Queries:** `shape_lines()` and `connected_shape_bounds()` with defaults, against `get_shape_lines()` and
  `get_connected_shape_bounding_boxes()`.
- **Text:** `text(plain)` and `text(layout)`, against `PdfEditor(source=path).extract_text(PLAIN/LAYOUT)`.

**What is counted, not compared:**

- the pages where the legacy `get_angle()` differs from `rotation` (the known difference);
- the shapes whose `get_i()` is not `[0, len(x)]`: one row would then hold several subpaths, which the legacy Python
  path splits into separate shapes.

## 3. Design choices and deviations

| # | Brief / scoping / spec | Done | Why |
|---|---|---|---|
| D1 | scoping §6: row views "`Shape`, `Image`… named per spec" | the image row view is **`ImagePlacement`**; the others are the table name without `Table` (`Shape`, `Widget`, `Link`, `Timing`) | `Image` is already the rendered image (§9). Spec §8.3 calls a row an "image placement". Host may rename |
| D2 | brief lists row views for cells, shapes, images, widgets, hyperlinks, timings | `BoxTable` has columns only | it is not in the list, C++ has none, and a row view can be added later without breaking anything (one line in the binder) |
| D3 | spec §1.9: "`DecodeOptions` keyword arguments of the `PageRequest` factories" | `renderable` keeps its position; the twelve 4b.2 options are keyword-only | twelve positional booleans invite mistakes; nothing existing changes |
| D4 | the rows `page_boundary=trim` (`select_error`) and `page_text 1 bad` | Python checks the binding refuses them (`TypeError`), as for `log_level 9` | an enum cannot hold the value, so it cannot reach the library; written in spec §10 |
| D5 | brief: "geometry properties (boxes, size, rotation, user_unit)" | one property `page.geometry` returning a `Geometry` value with those attributes | 1:1 with C++ `Geometry geometry()` (spec §1.9 names rule: an O(1) accessor without side effects is a property) |
| D6 | brief: the parity test is "opt-in like the other regression tests" | opt-in through `DOCLING_PDF_TEST_NATIVE_PARITY=1` | the other regression tests are **not** opt-in. They run whenever the selection is not only `test_unit_*` files, and `tests/conftest.py` downloads the corpus. An env var keeps L62 (3)'s "corpus once per slice" from repeating in every whole-suite run (4b.4's included) |
| D7 | scoping b11: legacy `angle` vs `rotation` | `rotation` and `user_unit` are compared with `PdfEditorPage.rotation`/`.user_unit`, which read the page dictionary through the editor. The legacy angle is only counted | they mean the same thing; the legacy decoder exposes no `/Rotate` and no `/UserUnit` (`page_dimension::get()` JSON is unchanged by design, 4b.1) |
| D8 | — | the `IndexError` message is "row index out of range" (was "cell index out of range") | one message for every table; no test or caller reads the text |
| D9 | — | `Table.column(field)` takes the dtype from the name→dtype map filled by the binder (was an if-chain over two names) | 27 cell fields across three dtypes; one list per table kind (scoping b6) |

Nothing else was deleted. The only deletion is the 3c `Cell`-only binding code, which the generic mechanism
replaces.

## 4. Test results (macOS arm64)

| Check | Result | Baseline (4b.2) |
|---|---|---|
| `uv sync --reinstall-package docling-pdf` (5.5 min), freshness (B29) | exit 0; `_native` 22:54:25, newer than `native.cpp` 22:47:45 (the content of `b5b3369`) | — |
| `pytest tests/test_unit_native_conformance.py` | **234 passed, 0 skipped**: 214 rows and 20 tests | 98 passed, 134 skipped |
| Stub: `python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi; git diff --exit-code` | **no drift** | no drift |
| `test_native_work_releases_the_gil[text]`, 5 runs | 5/5 pass, 2.3 s each | — |
| **Fails when the release is removed**: the `release_gil` in `Page.text` deleted in a scratch build (`/tmp/step3b1/build-py`, copied in, then restored) | fails 3/3 with "no heartbeat in 0.010 s"; the `next` and `close` modes still pass | — |
| The parity comparison catches a wrong mapping: word cells compared with legacy line cells, `line_cap` with `get_line_join`, on the `0*.pdf` documents | 144 mismatches reported | — |
| ctest `/tmp/step3b1/build-py` (Python on; every target rebuilt) | **20/20** | 20/20 |
| ctest `/tmp/step3b1/build-native` (Python off; rebuilt, no change) | **12/12** | 12/12 |
| `uv run --no-sync mypy` (package and the two test files) | clean | — |
| `uv run --no-sync pre-commit run --all-files` | **all passed** | green |

After the scratch build that removed the GIL release, `native.cpp` was restored with `git checkout` (`cmp` against
the saved copy: equal). The uv-built module was restored from its saved copy with `cp -p`, and the conformance file
was rerun: 234 passed. Then a last `uv sync` rebuilt the module, so that it is again newer than `native.cpp` (B29).
The conformance file and the stub check were rerun after it (§4.1).

### 4.1 After the final rebuild

The final `uv sync --reinstall-package docling-pdf` exited 0. The installed module is fresh (B29): `_native` 23:17:20
and the bundled `libdocling_pdf.dylib` 23:17:03 are both newer than `native.cpp` 23:11:10, whose mtime is that of the
restoring `git checkout`; its content is unchanged since `b5b3369`. On that module:

- `test_unit_native_conformance.py`: **234 passed**;
- the stub, regenerated: **no drift**.

### 4.2 The parity run (once, on the corpus)

`DOCLING_PDF_TEST_NATIVE_PARITY=1 uv run --no-sync pytest tests/test_regression_native_parity.py -s -q`: **1 passed
in 83 s** (wall 1 min 24 s). Log: `/tmp/step4b3_parity.log`.

| Measure | Value |
|---|---|
| Documents | 466 (465 selected, plus 1 whole); 0 fail to load; 0 failed pages on either side |
| Pages compared | 1,021 |
| Field checks | 143 per page (27 × 3 cell kinds, 20 shape, 12 image, 10 widget, 5 hyperlink, 1 timing-key, 8 geometry, 2 query, 2 text, plus the page and failed-page sets) |
| Values compared | **99,718,260** (each point and dash entry counted; one text per page and mode) |
| Mismatches | **0** |
| Known difference: pages where the legacy angle differs from `rotation` | 30. All 1,021 `rotation` and `user_unit` values equal the editor's |
| Stored shapes with more than one subpath | 0: one table row is one legacy `PdfShape` subpath on this corpus |

Values compared, by table:

| Table | Values |
|---|---|
| char cells | 61,978,338 |
| shapes | 22,683,098 |
| word cells | 10,867,851 |
| line cells | 3,229,470 |
| `shape_lines` | 691,960 |
| images | 121,872 |
| `connected_shape_bounds` | 76,628 |
| timing keys | 34,071 |
| geometry | 24,504 |
| hyperlinks | 4,485 |
| widgets | 2,920 |
| text, as strings | 2,042 |

**Classification.** There is no mismatch to classify. The scoping's open question (§3.6: does the editor's
shapes-off, bitmaps-off config change the text?) is answered for this corpus: `text(PLAIN/LAYOUT)` equals
`extract_text` on all 1,021 pages. The parse-only native config skips image samples (b8), the legacy default does
not. That changes none of the 121,872 image values.

## 5. Not verified

- Linux/libstdc++, MSVC, CPython other than 3.15. The stub drift is checked with 3.15 only, as before.
- The split (limited-API) build of `_native`. The new code adds no CPython API call: it uses nanobind objects, and
  `nb::kw_only` and `nb::make_iterator` as before.
- Python under a sanitizer (scoping §5: the new views use 3c's owner mechanism). The lifetime claims rest on
  `test_content_views_keep_their_owner_alive`, which reads with `tobytes()`, the pattern 3c.3 proved under ASan.
- That a row view builds only the string indices it reads. This holds by construction (one slot per field, filled on
  first read). No test observes the C-side index builds from Python.
- The whole pytest suite and the Rust suite. Rust is unchanged and keeps its skip. Both run in 4b.4.
- `test_regression_native_parity.py` with a password-protected or failing document: the corpus has neither, so the
  load-failure and failed-page branches did not run.

## 6. Backlog candidates (L42; next ID B33)

| ID | Item | Class | Evidence |
|---|---|---|---|
| B33 (candidate) | A page whose text lies far outside its media box decodes extremely slowly. The probe was 30,000 `Tj` words on a 60 × 2 pt grid up to (6,000, 610) on a `/MediaBox [0 0 200 200]` page: it was still running after 100 s. The same words inside a `[0 0 6100 700]` page decode in 1.9 s. Not probed further; it is not an ordinary document. | pre-existing (engine; no 4b code involved: it happens inside `Run.next()`) | a probe in this step, during the GIL test's design; the test now uses a page that fits |

A note, not a new entry: the in-tree `build/` cannot be rebuilt incrementally (`cmake --build build`). Its
`CMakeCache.txt` points at a `cmake` inside a uv build environment that was deleted (`~/.cache/uv/builds-v0/.tmp…`).
So every rebuild of `_native` in the tree is a full `uv sync` (B17). Scratch builds used `/tmp/step3b1/build-py`.

## 7. Proposed deletions for user decision

None. The 3c `Cell`-only binding code is replaced by the generic mechanism and was removed with it. Untouched:

- `DoclingThreadedPdfParser`, the pybind11 module and `pdf_parser.py`;
- `release_native_memory_every_n_pages`, `native_memory.h` and `do_thread_safe`;
- the parser/renderer split.

The parser has no random-access page reader.
