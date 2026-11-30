# Step 4b.2 implementation report: page text, shape queries and decode options in C and C++

Base `0332b6a` (tree clean). Inputs: L68–L73 (they override the scoping report where they differ), L60, L62, L63,
L42, L40; `review/step4b-scoping.md` §3.6–§3.8, §5 (4b.2 row), §6 (4b.2 row), §7 (b) b2, b7, b8, b9, b14;
`review/step4b1-implementation-report.md`; plan §3–§5; spec. Route: macOS arm64, Apple clang, CMake, CPython 3.15
(`.venv`). No VM, no container. **MSVC: not verified. Linux: not verified in 4b.2.**

**Verdict: done, with one user decision (D1).** The page text (PLAIN/LAYOUT), the two shape queries as box tables
and twelve per-request decode options are in the C ABI and the header-only C++ SDK. 44 new rows (214 in all) pass
in C and C++, under ASan/UBSan and TSan too; the TSan first-read case catches both `call_once` bites. The editor's
`extract_text` tests pass unchanged. Python and Rust skip the new rows (all on `content.pdf`) until 4b.3/4b.4 and
stay green. `max_num_lines` and `max_num_bitmaps` are **not** exposed: no decoder reads them (D1).

## 1. Commits

| Commit | Subject |
|---|---|
| `b188990` | refactor(4b.2): the page text algorithm moves into text_layout.h; the editor calls it (b7) |
| `7bb36b8` | feat(4b.2): page text, shape queries and per-request decode options in the C ABI and C++ SDK |
| `004a7dd` | test(4b.2): content.pdf page 3 and the 4b.2 conformance rows in C and C++ |
| `37b5cbc` | test(4b.2): run_lifecycle races the first reads of a page's text and a table's columns |
| `6a00bf8` | docs(4b.2): spec for the page text, the shape queries and the decode options |
| `05bc1af` | test(4b.2): parse-only image rows (b8); every thread reads both text modes |
| (this report) | docs(4b.2): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. `7bb36b8` was checked on its
own with the test changes stashed: build, then `c_consumer` and `sdk_conformance` on the old 170 rows, 0 failures.

`git diff --stat 0332b6a..05bc1af`: 12 files, +817/−86 (`src/capi/docling_pdf.cpp` +211, `include/docling_pdf.hpp`
+90, `include/docling_pdf.h` +53, `spec.md` +75, `text_layout.h` +48 / `docling_editor.h` −38, the C and C++ runners
+264, `run_lifecycle` +46, `slice.tsv` +56, fixture writer +20, `content.pdf` 2.1 → 2.7 kB).

## 2. What changed

### 2.1 Core (b7, the only core change)

- `src/edit/text_layout.h`: `pdf_text_layout::plain(line_cells)` and `::layout(word_cells)`, templates over the cell
  container. Their bodies are the code `docling_editor::extract_text` had inline, moved without change (same loop,
  same box normalisation, same `render` call). `extract_text` now calls them; its decode config and locking are
  unchanged. No other core file changed: no engine, worker, `native_memory`, `do_thread_safe`, `app/` or
  `docling_pdf/` change.

### 2.2 C ABI (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`)

- **`dpdf_page_text(page, mode, dpdf_span_t* out, err)`**, `DPDF_TEXT_PLAIN 1`, `DPDF_TEXT_LAYOUT 2` (b2). The text of
  each mode is built on the first call under a per-mode `std::once_flag` and kept in the page handle; the span is
  valid while the page is retained. Line cells (PLAIN) or word cells (LAYOUT) not created → `MISSING_CONTENT`; an
  unknown mode → `INVALID_ARGUMENT`.
- **`dpdf_page_shape_lines(page, horizontal, vertical, tolerance, out, err)`** and
  **`dpdf_page_connected_shape_bounds(page, tolerance, out, err)`** return a **box table** (b9): an ordinary
  `dpdf_table_t` with an internal kind, no stored items, and four contiguous F64 columns `x0`, `y0`, `x1`, `y1` that
  the table owns (the layout of the shape bounds). Tolerance not finite or `< 0` and neither direction →
  `INVALID_ARGUMENT`; `keep_shapes` off → `MISSING_CONTENT`.
- **Per-request decode options.** `dpdf_request` holds a `pdflib::decode_config` (its defaults are the engine's, so a
  request that sets nothing decodes as before). `dpdf_run_create` copies it per request, sets
  `extract_font_programs = extract_bitmap_pixels = renderable` (b8), and hands it to the engine's existing per-request
  `run_request::config`. The parser's two shared configs (`parse_only`, `renderable`) are deleted: the per-request
  config replaces them. Each page handle keeps its request's config to answer `MISSING_CONTENT`.
- **Setter design (stated choice):** one setter per option, `dpdf_request_set_<option>(request, value, err)`, as
  `dpdf_request_set_renderable` already is: twelve new setters, ten booleans written by one local macro, plus
  `page_boundary` (`DPDF_BOX_CROP` | `DPDF_BOX_MEDIA`, reusing the box constants; any other box →
  `INVALID_ARGUMENT`) and `min_visible_clip_extent` (finite, `>= 0`). Names follow `decode_config` without the
  `do_` prefix: `keep_shapes`, `keep_bitmaps`, `keep_clips`, `keep_char_cells`, `create_word_cells`,
  `create_line_cells`, `keep_glyphs`, `char_normalization`, `apply_actual_text`, `remove_duplicate_cells`,
  `page_boundary`, `min_visible_clip_extent`.
- **What a switched-off option does:**
  - `keep_shapes` off: `SHAPES`, both shape queries and `intersects` with `SHAPES` → `MISSING_CONTENT` (L69);
  - `keep_bitmaps` off: `IMAGES` and `intersects` with `BITMAPS` → `MISSING_CONTENT` (D2);
  - `keep_char_cells` off: `CHAR_CELLS` → `MISSING_CONTENT`; words and lines are still built from the internal chars
    (L71; the decoder already does this);
  - `create_word_cells` / `create_line_cells` off: `WORD_CELLS` / `LINE_CELLS` and the LAYOUT / PLAIN text →
    `MISSING_CONTENT` (the existing table check);
  - all three cell switches off: `intersects` with `CHARS` → `MISSING_CONTENT` (no chars are built; D3);
  - `renderable` with `keep_shapes` or `keep_bitmaps` off → `INVALID_ARGUMENT` at `dpdf_run_create` (L69; D2 for
    bitmaps).
- Exports: 51 → **66** `dpdf_*` symbols, nothing else (`nm -gU`; `check_exports` passes).

### 2.3 C++ SDK (`include/docling_pdf.hpp`)

- `enum class TextMode { plain, layout }`; `std::string Page::text(TextMode = TextMode::plain)` (one copy).
- `struct ShapeLineOptions { bool horizontal = true; bool vertical = true; double tolerance = 1e-3; }`;
  `BoxTable Page::shape_lines(const ShapeLineOptions& = {})`, `BoxTable Page::connected_shape_bounds(double = 0)`;
  `class BoxTable : public Table` with `x0()`…`y1()`.
- `DecodeOptions` gains the twelve options (same names, the C defaults), `renderable` stays first so
  `{.renderable = true}` still compiles; `enum class PageBoundary { crop, media }`. `Parser::run` calls every setter
  for every request.

### 2.4 Tests

- `content.pdf` gains **page 3** (`make_fixtures.py` `CONTENT_3`): `Twice` drawn twice over itself, `Actual` under
  `/ActualText (Replaced)`, and `A` in a Helvetica with `/Differences [65 /g123]` (a glyph-index name, so it is
  unmapped). Pages 1 and 2 are unchanged and every 4b.1 row keeps its value. The file was written by
  `content_pdf()` alone, as in 4b.1 (rerunning the whole script would re-encrypt `encrypted.pdf`).
- **One generic options mechanism** in both runners: an arg `name=value` is taken out of the positional args and set
  on the row's request, for every verb (`renderable` too). `rows` and `intersects` accept an expected status name
  (the status of opening the table, or of the query). `select_error` covers run-creation refusals by options.
- **New verbs** (L63 rule 1, each checks API behaviour): `page_text` (page, `plain`|`layout`; read after the run,
  parser and source are released, so it is scoping §3.6's closure-item-3 proof; `\n` in the expected text),
  `shape_lines` and `connected_bounds` (the boxes in order, contiguous F64 columns, or a status). The scoping's
  `keep_shapes` and `char_normalization` verbs are not needed (D4).
- **44 new rows**, all on `content.pdf`: page text in both modes and a bad mode; shape lines (both directions, one
  direction, a page without shapes, three `INVALID_ARGUMENT` cases); connected bounds (one group, none, a bad
  tolerance); and at least one row per option showing it takes effect against a default row: `keep_shapes` (4 ×
  `missing_content`, cells kept, refused with `renderable`), `keep_bitmaps` (2 × `missing_content`, refused with
  `renderable`), `keep_clips` (with shapes off: clip box kept, then gone), `keep_char_cells` (chars missing, words
  still 6), `create_word_cells` and `create_line_cells` (table and text missing), all three off (`intersects chars`
  missing), `char_normalization` (`1–2` survives), `remove_duplicate_cells` (3 → 4 words), `apply_actual_text`
  (`Replaced` → `Actual`), `keep_glyphs` (U+FFFD → `GLYPH<name:g123>`), `page_boundary` (page 2 word `x0` 62 → 72,
  size 590 × 760 → 612 × 792; `trim` refused), `min_visible_clip_extent` (the clipped-away image becomes visible at
  20; `-1` refused); two parse-only image rows for b8.
- **TSan case** in `tests/cpp/test_run_lifecycle.cpp` (`first_reads_race`, every iteration): a fresh page of
  `content.pdf`; four threads start together and each reads the page's text in both modes, a fresh word table's
  `font_name` and `text` span columns and the shape bounds; the results must agree.
- Python (`test_unit_native_conformance.py`) and Rust (`tests/conformance.rs`): **no change**. Their existing
  `content.pdf` skip (4b.1 D9) covers every new row.

### 2.5 Spec (`docs/api/spec.md`)

§1.2 (the page owns its text; a box table owns its rows), §1.4 (`dpdf_page_text` may be called concurrently on one
page; its first call per mode is a once cost; the shape queries walk the shape instructions on every call, the
connected bounds quadratically), §1.8 (`BoxTable`), §6.1 (the option table with defaults and effects, the
`MISSING_CONTENT`/`INVALID_ARGUMENT` cases, what is not exposed and why), §7 (three new rows; the table and
`intersects` errors), §10 (page 3, the options mechanism, the three verbs, the status forms of `rows`/`intersects`,
`select_error`, the TSan case), §11. Python and Rust columns read "4b.3"/"4b.4".

## 3. Design choices and deviations

| # | Brief / scoping | Done | Why |
|---|---|---|---|
| D1 | L70: expose `max_num_lines`, `max_num_bitmaps` | **not exposed; needs a user decision** | No decoder reads either field: they appear only in `config.h` (default, JSON, `to_string`), the pybind11 setters, `pdf_parser.py` and `run_scaling.cpp`. They were added unused upstream in #278 (`1d8f70c`, `git log -S`) and never wired. Exposing them would promise a cap that does nothing, and no row could show an effect (L63). Implementing the caps is new decoder capability (L42, L70's principle). Options: (a) drop them from the 4b option set (recommended; additive later if wanted), (b) implement the caps in the decoder (a separate, scoped change). Backlog B32 |
| D2 | L69 names `keep_shapes` only | `keep_bitmaps` off makes `IMAGES` and `intersects` with `BITMAPS` `MISSING_CONTENT`, and is refused with `renderable` | plan §5 ("never an empty result") applied as L69 applied it to shapes; with bitmaps off the decoder drops every image (`page.h:602`, `bitmap.h:369`), so a render would silently lack them. Host may override |
| D3 | — | `intersects` with `CHARS` is `MISSING_CONTENT` only when all three cell switches are off | the query reads the internal char stream (`page_storage.h:41`), which exists whenever any cell table is on (`text.h:620`); with `keep_char_cells` off alone it still answers correctly |
| D4 | scoping §5: verbs `keep_shapes`, `char_normalization` | the generic `name=value` options on existing verbs, plus status expectations on `rows`/`intersects` | the brief's preference (one mechanism, a row per option); the two verbs would each have been a special case of it in four runners |
| D5 | scoping §3.7 | the shape queries' checks run in the order: arguments, then `keep_shapes` | a bad argument is reported even on a page without shapes |
| D6 | b2 "computed once per mode" | the text is built on the first `dpdf_page_text` of that mode, not at page creation | the same rule as 4b.1 D2/D7: a reader that never asks pays nothing |
| D7 | — | `page_boundary` takes a `DPDF_BOX_*` value (C) / `PageBoundary` (C++) | reuses the existing box constants instead of strings or new constants |
| D8 | §5 TSan case: "4 threads … the same page's text" | all four threads read **both** modes in turn | with two threads per mode the text bite was not caught in 200 iterations (§4.2) |
| D9 | — | `content.pdf` page 3 | `/ActualText`, an overprint and an unmapped glyph were needed to show three options take effect; the objects of pages 1 and 2 are unchanged, only `/Pages` gains the third kid, and every 4b.1 row keeps its value |
| D10 | brief: `pytest tests/test_unit_pdf_editor.py -k extract_text` plus the compat `extract_text` tests | the two files whole, plus the eight other files that call `extract_text` | `-k extract_text` selects no test (the names say `text`, e.g. `test_layout_text_keeps_columns_and_spacing`); the whole files are the cheaper honest proof of the move |

Nothing else was deleted. The only deletion is the parser's two shared configs, which the per-request config
replaces.

## 4. Test results (macOS arm64)

| Check | Result | Baseline (4b.1) |
|---|---|---|
| `c_consumer` (build-native) | **214 rows, 0 failures** | 170 |
| `sdk_conformance` (build-native) | **214 rows + closed, 0 failures** | 170 |
| Bite: 13 of the new expected values changed in a scratch copy of the TSV (text, a box, a bound, a status, the clip flag, the char table, the en dash, the word count, the actual text, the glyph, the boundary, the clip extent, a refusal) | caught: **13 failures in C, 13 in C++** | — |
| ctest `build-native` (every target rebuilt, at `05bc1af`) | **12/12** | 12/12 |
| ctest `build-py` (every target rebuilt) | **20/20** | 20/20 |
| exports of `build-native/libdocling_pdf.dylib` | **66** `_dpdf_*`, nothing else | 51 |
| `uv sync --reinstall-package docling-pdf` (6 min) | exit 0. Freshness (B29): `_native`, `pdf_parsers` 22:36:41 and the bundled `libdocling_pdf.dylib` 22:36:24, newer than `text_layout.h`/`docling_editor.h` (22:08) and `docling_pdf.cpp` (22:12); the library carries the new code (`strings`: "shapes were not kept") | — |
| editor and compat text tests: `pytest tests/test_unit_pdf_editor.py tests/test_unit_pdf_compat.py` (whole files: `-k extract_text` selects no test, the test names say `text`; `-k text` alone: 7 passed) | **130 passed** | — |
| the other files that call `extract_text` (`test_unit_actual_text`, `_cjk_fonts`, `_gid_glyph_names`, `_tounicode_fallback`, `_pdf_editor_safety`, `_pdf_form_appearances`, `_pdf_output`, `_pdf_editor_navigation`) | **132 passed, 2 skipped** | — |
| `pytest tests/test_unit_native_conformance.py` | **98 passed, 134 skipped** (the 134 `content.pdf` and `geometry` rows) | 98 passed, 90 skipped |
| `cargo +1.100.1 test --locked` in `rust/` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **all passed** (conformance "214 rows, 134 skipped, 0 failures"; 16 tests) | 170 rows, 90 skipped |
| `uv run --no-sync pre-commit run --all-files` | **all passed** | green |

### 4.1 ASan/UBSan (macOS, once)

Route of 4a.2 (`/tmp/step4a2/san/build.sh`, copied to `/tmp/step4b2-san/`): `src/capi/docling_pdf.cpp` compiled into
an instrumented `libdocling_pdf.dylib`, the three tests linked against it; `-fsanitize=address,undefined
-fno-omit-frame-pointer -g -O1`, `ASAN_OPTIONS=halt_on_error=1:detect_container_overflow=0`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.

| Run | Result |
|---|---|
| `c_consumer` (page text after release, box tables, per-request configs, lazy spans, page-owned text) | 214 rows, 0 failures, no report |
| `sdk_conformance` (incl. `view_after_release`, `page_text` after every wrapper but the page is gone) | 214 rows + closed, 0 failures, no report |
| `run_lifecycle … 20` (incl. `first_reads_race`) | 0 failures, no report |

### 4.2 TSan (macOS, once) and bites

The same route with `-fsanitize=thread -g -O1`, `TSAN_OPTIONS=halt_on_error=1`.

| Run | Result |
|---|---|
| `run_lifecycle … 200` (tree source; 4a.2's five cases plus `first_reads_race`) | **clean**: "200 iterations, 0 failures", no report |
| `c_consumer`, `sdk_conformance` | clean: 214 rows, 0 failures each |
| **bite (span)**: the `call_once` of the lazy span columns (4b.1 D2, b3) replaced by an unguarded `if(rows.empty())` build, `run_lifecycle … 200` | **caught**: rc 134, `ThreadSanitizer: data race` in `dpdf_table_column` (`docling_pdf.cpp:1293`) |
| **bite (text)**: the `call_once` of `dpdf_page_text` (b2) removed, `run_lifecycle … 200` | **caught**: rc 134, `ThreadSanitizer: data race`: two threads write one heap block inside `Page::text`'s copy (`docling_pdf.hpp:705`, `test_run_lifecycle.cpp:173`), the block a concurrent, unguarded build of the page's `std::string` freed twice |

The text bite is caught **indirectly**. TSan does not report the two writes to the page's `std::string` itself; it
reports their effect, the reuse of a doubly freed buffer. An extra build with `-D_LIBCPP_DISABLE_EXTERN_TEMPLATE`
(libc++'s string code inline in the instrumented library) did not change that. With two threads per mode (the first
version of the case) the text bite was not caught in 200 iterations; with four per mode it is caught at once (D8).
The span bite is caught directly. The logs and the build script stay in `/tmp/step4b2-san/`; the instrumented builds and bite trees are deleted.

## 5. Not verified

- MSVC, Linux, RHEL (L62 (3)): the new code is portable C++20 and C99. Worth a look at the next VM session: the
  setter macro under MSVC's preprocessor and `-Wpedantic`-style warnings in the C runner.
- Rust bindgen output (4b.1 D11): `rust/docling-pdf-sys/src/bindings.rs` still lacks 4b.1's and 4b.2's functions;
  4b.4 regenerates it.
- The editor's own decode config (shapes and bitmaps off) against the parser's default for the same text: the 4b.3
  corpus parity run compares `text(PLAIN/LAYOUT)` with `PdfEditor.extract_text` (scoping §3.6).
- The whole Python suite and the corpus regressions (4b.4).
- `page_boundary = media` together with `renderable`: allowed; the render frame is the renderer's own (unchanged
  code), the cell frame follows the option. Not compared.

## 6. Backlog candidates (next ID B32)

| ID | Item | Class | Evidence |
|---|---|---|---|
| B32 (candidate) | `decode_config::max_num_lines` and `max_num_bitmaps` are read by no decoder: documented as caps ("-1 means no cap") in the pybind11 docstring and `pdf_parser.py`, but setting them changes nothing | pre-existing (upstream docling-parse #278) | `src/parse/config.h:33-34`; `grep -rn max_num_ src/parse` finds only `config.h`; `app/pybind_parse.cpp:492-493,508-509`; `git log -S max_num_lines` |

No other finding. Nothing critical.

## 7. Proposed deletions for user decision

None. (The two shared configs of `dpdf_parser` are replaced by the per-request config and were removed with it.)
