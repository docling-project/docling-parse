# Step 4b.4 implementation report: the Rust surface of 4b, and the final checks of step 4b

Base `8b9403a` (tree clean). Inputs: L68–L75 (they override the scoping report where they differ), L60 (A6), L62
(b) and (3), L63, L66, L67, L42, L40; `review/step4b-scoping.md` §5 and §6 (4b.4 rows); the 4b.1, 4b.2, 4b.3 and
4a.4 implementation reports; `docs/api/spec.md`, `include/docling_pdf.h`, `include/docling_pdf.hpp`, `rust/`.
Route: macOS arm64, Homebrew rustup with toolchains 1.100.1 and 1.75.0; one short `ubuntu:noble` arm64 container
for bindgen only. No VM, no RHEL replay, no corpus parity run (L62 (3); the parity run was 4b.3's). **MSVC: not
verified. Linux: not verified in 4b.4.**

**Verdict: done.** The Rust crate binds everything 4b.1–4b.3 added: every new table field, geometry, the page
text, both shape queries and the decode options of L74. The bindgen output is regenerated with the pinned
generator, with no drift. The Rust runner runs all 214 TSV rows on both toolchains, with no skip. The final checks of
all of 4b pass at the 4a.4 baseline; every change in the test count is traced. Nothing outside `rust/` and the spec
changed.

## 1. Commits

| Commit | Subject |
|---|---|
| `6da02c7` | chore(4b.4): regenerate the Rust bindings for the 4b C ABI with the pinned bindgen 0.66.1 |
| `f40530f` | feat(4b.4): the Rust crate binds the 4b content tables, geometry, text, shape queries and decode options |
| `1d56314` | test(4b.4): the Rust runner runs every conformance row |
| `1146108` | docs(4b.4): spec Rust column for the content tables, geometry, text, queries and decode options |
| (this report) | docs(4b.4): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. Each was checked at its own
state with `cargo +1.100.1 test --locked`: `6da02c7` with the crate changes stashed, `f40530f` with the runner changes
stashed (the old runner, which still skips the 134 `content.pdf`/`geometry` rows), `1d56314` and `1146108` on the
final code.

`git diff --numstat 8b9403a 1146108`: 7 files, +784/−181:

- `rust/docling-pdf-sys/src/bindings.rs` +145 (generated);
- `rust/docling-pdf/src/page.rs` +259/−52, `run.rs` +102/−8, `lib.rs` +7/−3;
- `rust/docling-pdf/tests/conformance.rs` +218/−68, `threads.rs` +5;
- `docs/api/spec.md` +48/−50.

No C, C++ SDK, engine, `_native`, Python, legacy-path or CI file changed. The untracked
`docs/plans/review/step4b-external-review-prompt.md` that appeared during the work is not this sub-step's and was
left alone.

## 2. What changed

### 2.1 Bindings (`docling-pdf-sys`)

`bindgen.sh` unchanged, run in an `ubuntu:noble` arm64 container (`--memory 4g`) with apt `bindgen` 0.66.1,
`rustfmt` 1.7.0 and libclang, as 4a.4 did. The directory was under `/Users` (Rancher Desktop does not share `/tmp`,
4a.4 §6). The container and its scratch directory were removed afterwards.

**Drift check, both ways:**
- the 4a.4 header (`86b3b8e`) regenerates the committed `bindings.rs` **byte for byte**, so the generator and its
  options are the pinned ones;
- the current header adds 145 lines and removes none: 66 `pub fn dpdf_*`, equal to the header's 66 `DPDF_API`
  entries, plus the 4b.1/4b.2 constants.

`cargo fmt` does not touch the generated file (checked with `cmp` after formatting).

### 2.2 The safe crate (`docling-pdf`)

- **One table macro.** `table!` defines each table type: `len`, `is_empty`, `column::<T>(field)`, plus
  `text_column(field)` and `span_column(field)` (D2), then one typed accessor per field, named as the field and
  returning `Result<Column<T>>`, `Result<TextColumn>` or `Result<SpanColumn>`. A private `Field` trait opens each
  column kind. The 4a.4 `fields!` macro and the hand-written `CellTable`/`ShapeTable` impls are deleted: the macro
  replaces them.
- **Tables** (field lists of spec §8 and the C++ SDK, same order):

  | Type | Fields |
  |---|---|
  | `CellTable` | 27 (16 new: `x0`…`y1`, `space_width`, `font_name`, `font_key`, `widget`, `has_clip_bbox`, `clip_x0`…`clip_y1`, `mcid`, `artifact_type`, `artifact_subtype`) |
  | `ShapeTable` | 20 (`x`, `y`, the contiguous bounds, the graphics state, `dash_array`, six colour channels) |
  | `ImageTable` | 12 |
  | `WidgetTable` | 10 |
  | `LinkTable` | 5 |
  | `TimingTable` | 2 |
  | `BoxTable` | `x0`…`y1`, contiguous, owned by the table |

  All are `Clone + Send + Sync` (read-only, spec §1.4); `tests/threads.rs::markers` checks the new five.
- **Page:** `images()`, `widgets()`, `hyperlinks()`, `timings()`; `geometry() -> Geometry` (`media`, `crop`, `bleed`,
  `trim`, `art: Rect`, `width`, `height`, `rotation: i32`, `user_unit`; D3); `text(TextMode) -> Result<String>` (one
  copy, UTF-8 checked, `Internal` otherwise); `shape_lines(ShapeLineOptions) -> Result<BoxTable>` (`Default`: both
  directions, `1e-3`, as C++); `connected_shape_bounds(f64) -> Result<BoxTable>`. Enum `TextMode { Plain, Layout }`.
- **Decode options:** `DecodeOptions` with the thirteen fields of the C++ struct (`renderable` and the twelve of
  L74; no `max_num_*`, L74 D1), public fields, `Default` = the engine's defaults; `PageBoundary { Crop, Media }`.
  `PageRequest::options(DecodeOptions)` sets them all; `.renderable(bool)` stays and sets that one field (D5).
  `PageRequest` builds its C request with every setter, so a request that sets nothing decodes as before.
- **Borrowing rules as in 4a.4.** The new borrowed views are a `dash_array` row (`SpanColumn::get`) and a box-table
  slice (`Column::as_slice` on a `BoxTable` column). Each has a `compile_fail,E0716` doctest that borrows from a
  temporary. Both snippets were compiled once in a scratch crate: exactly two errors, both E0716, while their
  keep-the-column twins compile (4a.4 D12: rustdoc does not check the code). The page text is a `String`, so it
  borrows nothing.

### 2.3 Conformance runner (`tests/conformance.rs`)

- **The skip of 4b.1 D9 is removed**; Rust runs every row.
- The same mechanisms as the C, C++ and Python runners:
  - `name=value` args are taken out of the positional args into `Row.opts` and turned into a `DecodeOptions` over
    the row's `renderable` default (documents renderable unless a row says otherwise; contract requests
    parse-only, as before);
  - `rows`, `intersects`, `page_text`, `shape_lines`, `connected_bounds` accept an expected status name;
  - `text` takes an optional field, `*` (any row) and `-` (the empty text), on any table;
  - `f64`/`i32`/`u8`/`bad_field` work on every table; `points` reads any SPAN_F64 field (`dash_array`);
  - new verbs `geometry`, `page_text` (read after the run, parser and source are gone: `open_doc` releases them),
    `shape_lines` and `connected_bounds` (the box columns must be contiguous).
- A local `Table` enum over the six page tables keeps one code path per verb.
- Rows the Rust types cannot express (D4): `page_text 1 bad` and `page_boundary=trim`. As for `log_level 9`, the
  runner checks only that the row expects `invalid_argument`.

### 2.4 Spec (`docs/api/spec.md`)

The Rust column of §6.1 (`DecodeOptions`, `PageBoundary`, `.options`), §7 (geometry, the four new tables, text,
both queries, `BoxTable`), §8 (the table row with `text_column`/`span_column`, and the typed accessor of each of
the 28 field rows of 8.1–8.6, which read "4b.4"), §1.10 (the new `Send + Sync` tables), §10 (Rust runs every row; the
two enum rows), §11 and the header (Rust is no longer pending).

## 3. Design choices and deviations

| # | Brief / scoping / spec | Done | Why |
|---|---|---|---|
| D1 | — | `PageRequest` derives `PartialEq` but no longer `Eq` | it now holds `DecodeOptions`, which has an `f64` (`min_visible_clip_extent`); `Eq` would be wrong for NaN. No caller in the crate or tests compared requests |
| D2 | scoping §6: "tables and accessors (`fields!`)" | besides the typed accessors, every table has `text_column(field)` and `span_column(field)` next to `column::<T>(field)` | C++ reads every dtype by name (`column<std::string_view>`, `column<std::span<const double>>`), Python by `column`/methods. Without them the runner's `text` verb (11 string fields over six tables) and `points` (`dash_array`) need a name match per field. `column::<T>` keeps its 4a.4 signature |
| D3 | — | `geometry()` returns `Geometry`, not `Result<Geometry>` | as `number()`: the only C failure is an unknown box constant, which the crate never passes |
| D4 | the TSV rows `page_text 1 bad` and `page_boundary=trim` | checked as "the row expects `invalid_argument`" | a `TextMode` or `PageBoundary` cannot hold the value, so the C error cannot be reached; the rule of `log_level 9` (4a.4), and 4b.3 D4's for Python |
| D5 | 4a.4 D3: "4b may add a `DecodeOptions` when more options come" | `DecodeOptions` holds `renderable` too (as C++), `.options(o)` sets all thirteen, `.renderable(b)` stays | the 4a.4 builder stays source-compatible; one struct mirrors C++ |
| D6 | 4b.3 D2 (Python `BoxTable` has columns only) | Rust has no row views at all (as 4a.4) | the Rust idiom is columns; nothing to add |

Nothing was deleted except what the new code replaces: the `fields!` macro and the two hand-written table impls
(the `table!` macro), and in the runner the `rows_of`/`shapes` helpers (the `Table` enum) and the 4b.1 skip. No
deletion proposals.

## 4. Test results (macOS arm64)

### 4.1 Rust, at the checkpoints and once at the end

| Check | Result | Baseline (4b.3) |
|---|---|---|
| `cargo +1.100.1 test --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES=docling_pdf/pdf_resources`) | **18 passed, 0 failed**: conformance "**214 rows, 0 failures**", threads 3, log_callback 1, layout 2, doctests 11 (9 compile_fail, 2 compile) | 16 passed; 214 rows, 134 skipped |
| same with `cargo +1.75.0` (MSRV) | **18 passed, 0 failed**; 214 rows, 0 failures | 16 passed |
| `cargo fmt --check` (1.100.1) | clean | clean |
| `cargo clippy --locked --all-targets` (1.100.1) | clean, 0 warnings | clean |
| **Bite:** 17 expected values of the new rows changed in the TSV (widget text, a crop box, a fill channel, the timing key, an empty artifact type, the dash array, user unit, a shape bound, the plain page text, a shape-lines box set, connected bounds, a `missing_content` status, `char_normalization`, `page_boundary`, `min_visible_clip_extent`, and both enum rows) | **17 failures**, one per changed row; TSV restored (`git status` clean) | — |
| `6da02c7` alone (bindings, old crate) | 16 passed | — |
| `f40530f` alone (crate, old runner) | 18 passed (214 rows, 134 skipped) | — |

### 4.2 Final checks of all of 4b (once, macOS)

| Check | Result | Baseline (4a.4) |
|---|---|---|
| `uv sync --reinstall-package docling-pdf` | exit 0 (6 min). Freshness (B29): `_native` and `pdf_parsers` 23:36:13, the bundled `libdocling_pdf.dylib` 23:35:56, newer than the newest native source (`src/python/native.cpp`, 23:11) | — |
| `uv run --no-sync pytest tests` (whole suite) | **1524 passed, 2 failed, 16 skipped** of 1542 (24 min 51 s, peak RSS 11.3 GB) | 1387 passed, 2 failed, 15 skipped of 1404 (26 min 56 s, peak RSS 10.1 GB) |
| the failures | the same two: `test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]` (environment-dependent) | the two known `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building` cases |
| ctest `build-native` (Python off, C API on), rebuilt | **12/12** | 12/12 |
| ctest `build-py` (Python on, C API on), rebuilt | **20/20** | 20/20 |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) | green |

**Test count.** 1542 collected = 1404 + 138, all of them in the two test files 4a fix-up and 4b changed
(`git diff --stat 86b3b8e HEAD -- tests`):

- `tests/test_unit_native_conformance.py`, 97 → 234 (+137):
  - +134 TSV rows (4b.1's 90 and 4b.2's 44), which run in Python since 4b.3;
  - +1 `test_parser_call_waits_for_run_next` (4a fix-up, L67 (2));
  - +1 `test_content_views_keep_their_owner_alive` (4b.3);
  - +1 the `text` case of `test_native_work_releases_the_gil` (4b.3);
- `tests/test_regression_native_parity.py`, +1 (4b.3), opt-in by `DOCLING_PDF_TEST_NATIVE_PARITY=1`, so it is one
  of the skips (not set here; L62 (3)).

So passed +137 (1387 → 1524) and skipped +1 (15 → 16, the parity test); the other 15 skips are the 4a.4 ones
(docling-core#964 ×9, platform-only tests, the annotations truth, the Arabic fallback fixture).

`--no-sync` was used so `uv run` could not start a rebuild after the fresh sync. Pre-commit ran while the suite was
running, also with `--no-sync`, so it could not rebuild under the suite.

## 5. Not verified

- **MSVC / Windows, Linux, CI** (L62 (3)): the Rust changes are platform-independent safe Rust over the regenerated
  bindings; the Ubuntu container ran only bindgen, not the crate's tests. The next VM session and 5c's matrix cover
  them. The bindgen drift check still runs only where bindgen 0.66.1 is installed (4a.4 D9).
- The Rust crate was not run under a sanitizer. It adds no unsafe sharing beyond the `Send + Sync` of read-only
  tables, as 4a.4's; the C ABI's lazy columns and page text were TSan/ASan-checked in 4b.2.
- Same-page concurrency stays uncertified until 4c (`Page` is `Send` only, L62 (b)).
- No corpus run in Rust (L62 (3); the corpus ran once through Python in 4b.3).

## 6. Findings and backlog candidates (L42)

No bug was found in 4b.1–4b.3 code while binding it: every row passed in Rust on the first run, and the bite shows
the rows are read. No backlog candidate (B34 unused). Nothing needs a user decision.
