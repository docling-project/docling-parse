# Step 5b.2 implementation report: native-backed test helpers and the parse-side test ports (L171)

Base `ebca1ab` (branch `main`). Inputs: `LEDGER.md` (L40, L42, L60, L139, L143, L168, L169, L170, L171),
`review/step5b-scoping.md` (§1 G3, G4), `review/step5b1-implementation-report.md` §9, §10. Route: macOS arm64,
Apple clang, the in-tree `.venv` (Python 3.15). Build and scratch under `/tmp/step5b2/`. No full suite (5b.6), no
new corpus probe; the corpus tests that already existed ran as they are (the locale test reads the whole regression
folder), and the editor parity ran on a 20-document sample.

**Verdict: done, with differences for the user.** The parse helpers in `tests/pdf_builder.py` now run the native
parser under their old names. 41 G4 files and the G3 parse items are ported. **36 test items (20 test functions)
stay on the legacy path** because the native path gives a different value or has nothing that matches (§4). Each is
marked `# legacy path (5b.2)` in the code. Nothing was weakened, skipped or loosened, and no reference changed.
Open: **D1–D7** (§7).

## 1. Commits (`ebca1ab..`, this report last)

| Commit | Subject | Files |
|---|---|---|
| `8164af7` | test(5b.2): native-backed parse helpers in tests/pdf_builder.py; text, encoding, font and contraction tests ported | 39, +569/−353 |
| `45faa43` | test(5b.2): page geometry, shape query, image, widget, damaged-page and locale tests ported to the native parser | 8, +301/−425 |
| `3d6eecc` | test(5b.2): load failure, page count, resource lookup and outline tests ported; the editor parity test moves native-only into its own file | 6, +395/−285 |
| (last) | docs(5b.2): implementation report | 1 |

`git diff --shortstat ebca1ab 3d6eecc`: 48 files, +1243/−1041, all under `tests/` (47 changed, 1 new:
`tests/test_regression_editor_parity.py`). All commits are as the configured user, with `-s` and the
`Co-Authored-By` trailer. Files were staged by explicit path (`git diff --cached --name-only` checked against the
batch list each time). Nothing was pushed and no branch was made. Each commit passed its tests (§3) and
`pre-commit run --all-files` before it was made.

Five files of commits 2 and 3 called the helpers by their old names: `test_unit_patterns.py`,
`test_unit_acroform_widgets.py`, `test_regression_locale_safety.py`, `test_unit_page_count.py` and
`test_regression_parse.py`. In commit 1 each got an import alias to the `legacy_*` helpers, so every commit runs
each file on a known path. Commits 2 and 3 replace those aliases with the ports.

Not touched: library code, `pdf_parser.py`, pybind11, CMake, CI, `pyproject.toml`, scripts,
`release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`, the renderer engine, the C ABI, SDK,
Rust, `render_page`, `tests/rendering_regression.py`, reference data, other docs. Nothing deleted outside the moved
test.

## 2. What was ported

### 2.1 Build (step 1)

The in-tree binaries were rebuilt from `ebca1ab` with `local_build.py`'s CMake arguments (the venv Python,
`nanobind_DIR`, `pybind11_DIR`). Configured in `/tmp/step5b2/build`, then built with
`cmake --build /tmp/step5b2/build --target=install -j 12` (logs `/tmp/step5b2/configure.log` and `build.log`,
exit 0).

- Installed into `docling_pdf/`: `_native.cpython-315-darwin.so`, `libdocling_pdf.dylib`,
  `pdf_parsers.cpython-315-darwin.so`, with rpath `@loader_path`. The old `_native` had
  `/tmp/step4f-fixup/build-py`.
- Import check: `DocumentInfo.structure_tree` and `_native._page_render_export` are both present.
- The binaries are git-ignored and not committed. Tests ran with
  `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, as before.
- The resource lookup test without that variable passes, so the library finds its resources next to the module.

### 2.2 Helpers (`tests/pdf_builder.py`)

- `parse_results(source, *, password=None, page_numbers=None, **options) -> {page_number: PageResult}`:
  - creates `dp.Parser(threads=1)`, loads `dp.Source...`, builds `PageRequest.all` or `pages` with the native
    request options, and makes one `run`;
  - `source` can be bytes, a `BytesIO` (its bytes are used) or a path.
- `loaded_page_count(source, *, password=None)`: `parser.page_count(parser.load(...))`.
- `parse_page(pdf_bytes, *, page_no=1, do_char_normalization=True)`: sets `keep_glyphs=True` and
  `char_normalization`, as the legacy helper's decode config did, and returns the native `Page`.
- Small new readers that stand in for the docling-core calls the ports need:
  - `as_source`;
  - `Box` (l, b, r, t, `width`, `height`, as docling-core's `BoundingBox`);
  - `cell_box(cell)`, the `to_bounding_box()` of a cell's four corners;
  - `table_boxes(table)`;
  - `visible_image_boxes(page)`: the legacy `bitmap_resources` boxes, meaning the visible images, each with its
    visible box where it has one.
- The legacy helpers stay, renamed `legacy_parse_results`, `legacy_parse_page` and `legacy_loaded_page_count`. They
  serve the tests that stay on the legacy path (§4) and the G2/G6 files (5b.4).
- `render_page` and `parse_annotations` are unchanged (5b.3, 5b.4).

### 2.3 G4 files (41 edited, 2 through the helpers with no edit)

Ported in full (34):

- Text, encodings and contraction (17): `test_unit_control_char_word_space`, `_nul_mapping`, `_gid_glyph_names`,
  `_tounicode_fallback`, `_symbol_font_private_use`, `_cmap_encoding`, `_actual_text`, `_rtl_logical_order`,
  `_truetype_macroman`, `_standard_font_widths`, `_zero_width_glyphs`, `_invalid_font_metrics`,
  `_word_gap_spaced_runs`, `_word_gap_unspaced_runs`, `_split_content_streams`, `_damaged_content_streams`,
  `_rotated_cell_contraction`.
- `test_regression_cell_contraction`. Its parameters are now native option dicts (`{}`, `remove_duplicate_cells`
  False/True) and the ids are unchanged.
- The parse parts of mixed files (9). Their render parts stay on `render_page` for 5b.3:
  - `_builtin_encoding`, `_type3_fonts`, `_type3_streaming`, `_form_streaming`, `_appearance_streaming`,
    `_cjk_fonts`, `_font_name_resolution`, `_patterns`;
  - `_vertical_writing`, whose render-export test also stays legacy for 5b.3.
- Geometry, shapes, images, widgets, damaged pages (7):
  - `_page_geometry_boxes`, `_shape_boundary_origin`, `_shape_queries_page_frame` (these use `dp.Rect`,
    `ContentMask`, `connected_shape_bounds`, `shape_lines` and `intersects`);
  - `_shared_resource_images`;
  - `_acroform_widgets`; its non-UTF-8 test is G6 and stays on `parse_annotations`;
  - `_damaged_pages`;
  - `test_regression_locale_safety`; `test_import_keeps_numeric_locale` is unchanged.

Ported apart from the tests listed in §4 (7): `_dash_sanitization`, `_quote_sanitization`, `_overprinted_text`,
`_clipped_cell_text`, `_load_failure_reason`, `_page_count`, `_resource_lookup`.

Ported through the helpers with no edit (2):

- `test_unit_unicode_paths.py`, its in-process tests. Its two subprocess tests build `DoclingThreadedPdfParser`
  inside a string and stay for 5b.3.
- `test_unit_pdf_editor_safety.py::test_parser_opens_a_unicode_path`.

### 2.4 G3 parse items

- `test_regression_parse.py`:
  - `test_fillable_form_widget_field_identity` now reads `page.widgets()` (`field_name`, `field_flags`).
  - Four outline tests now read `document_info().outline()` through `_native_outline`, `_native_by_title` and
    `_kind`: `test_outline_destination_kinds`, `test_outline_destination_references`,
    `test_outline_survives_malformed_entries` and `test_table_of_contents_none_for_pdf_without_toc`.
  - The G2 tests in the file are untouched. They import `legacy_parse_results as parse_results`.
  - Three outline tests stay legacy (§4, D7).
  - A probe showed the legacy and native outlines of the test files are the same apart from the case of the enum
    names.
- `test_editor_page_matches_parser_page_on_the_corpus` moved, native only, from `test_regression_native_parity.py`
  into the new `tests/test_regression_editor_parity.py`. The opt-in (`DOCLING_PDF_TEST_NATIVE_PARITY=1`),
  `DOCLING_PDF_TEST_NATIVE_PARITY_LIMIT`, the comparisons and the known route differences are all unchanged. The old
  file keeps its three legacy-against-native tests for 5b.4, with a pointer line.

### 2.5 G6 files (no port)

`test_unit_structure_tree.py`, `test_unit_signed_form_json.py` and `test_unit_structure_classmap.py` now import
`legacy_parse_results as parse_results`, so they keep running on the legacy path. 5b.4 ports them.

### 2.6 Reclassified to 5b.3 (render)

These read render instructions or bitmap artifacts through `DoclingThreadedPdfParser`, so the brief's G5 rule
applies. They were not touched:

- `test_unit_colorspace.py`, `test_unit_shading.py`, `test_unit_transparency.py`, `test_unit_soft_masks.py`;
- `test_unit_overprinted_text.py::test_threaded_workflows_honor_duplicate_setting` (4 items). It runs the legacy
  parser and renderer workflows with `get_image`. It is lifecycle and render work, not a difference.

Every other legacy user that is not listed calls only `render_page` or `rendering_regression` (5b.3), or belongs to
G1/G2/G7 (5b.4).

### 2.7 Mapping choices (for the review)

Each one keeps the assertion on the same data. They are listed because the way the value is read changed:

- **M1 shapes.** docling-core split one shape into one `PdfShape` per subpath; a native shape row is the whole
  shape. The locale test compares the baseline and hostile-locale shapes row by row (both native), and
  `test_unit_patterns`'s `_parse_shapes` counts native rows. Both pass.
- **M2 widget strings.** The legacy converter turned empty strings into `None` (`or None`). `_widget_data` does the
  same on the native row, so the expected values are unchanged.
- **M3 no outline.** `test_table_of_contents_none_for_pdf_without_toc` now asserts an empty native outline where
  the legacy tree was `None`. The native API has no `None` outline.
- **M4 clip tests.** The `requires_clip_bbox` skip marker is gone. It skipped because the installed docling-core has
  no `PdfTextCell.clip_bbox` (docling-core#964). The native cell has `has_clip_bbox` and `clip_*`, so **9 tests that
  were skipped now run and pass**.
- **M5 one parser instead of two.** `test_unit_load_failure_reason.py` ran three tests once for each legacy parser
  kind. The native port has one parser, so each is now one test (12 → 9 passed, same assertions).
- **M6 `keep_image_bytes=True`** in `test_unit_shared_resource_images.py`, because the legacy default kept the
  bytes. Its one test reads `/proc` and skips on macOS before and after, so **this port has not been run**. It runs
  on Linux in 5b.6's full suite.

## 3. Before and after (per batch)

"Before" is HEAD's tests (`git archive ebca1ab` into `/tmp/step5b2/base`, the legacy path) on the rebuilt
binaries. "After" is the commit's tree. Both ran with `pytest -p no:cacheprovider -q -n 8 -rA`, and the outcomes
were compared file by file from the `-rA` lines (`/tmp/step5b2/scripts/cmp.py`; logs `baseline.log`,
`parse_base.log`, `c1.log`, `c2.log`, `c3.log`).

`test_regression_parse.py` ran in every batch with `test_reference_documents_from_filenames` and
`test_annotations_match_groundtruth` deselected. Those are G2 corpus tests, and their code and route are unchanged.

| Commit | Files run | Before | After | Per-file differences |
|---|---|---|---|---|
| `8164af7` | 41 (the batch, the 5 aliased files, `test_unit_unicode_paths`, `test_unit_pdf_editor_safety`, `test_regression_structure_classmap`) | 481 passed, 9 skipped | **490 passed** | `test_unit_clipped_cell_text.py` 10 passed + 9 skipped → 19 passed (M4) |
| `45faa43` | 8 | 86 passed, 1 skipped | **86 passed, 1 skipped** | none |
| `3d6eecc` | 6 | 52 passed, 4 skipped | **49 passed, 4 skipped** | `_load_failure_reason` 12 → 9 (M5); the opt-in parity test moved files (4 skipped in the old file → 3 + 1) |
| `3d6eecc`, parity sample (`LIMIT=20`, opt-in) | 1 test | 1 passed (old file, 14.8 s) | **1 passed** (new file, 13.4 s) | none |
| `3d6eecc`, collection (opt-in) | parity files | 4 tests | **4 tests** (3 + 1) | moved |

The first native run, before commit 1, failed 8 tests that I had broken myself; they were fixed before any commit
(§8). After the fixes no test fails on any route.

## 4. Tests left on the legacy path (differences, in full)

None of these changed what it asserts. Each still runs on a `legacy_*` helper or the legacy module, as before.
The native values below come from a probe on the rebuilt binaries (`/tmp/step5b2/scripts/diffprobe.py`).

| # | File::test (items) | Legacy (expected) | Native (actual) |
|---|---|---|---|
| 1 | `test_unit_dash_sanitization.py::test_orig_matches_text_without_normalization` (1) | `cell.orig == cell.text` (`"3–5"`) | the native `Cell` has no `orig` field (`hasattr(dp.Cell, "orig")` is False) |
| 2 | `test_unit_quote_sanitization.py::test_orig_matches_folded_text` (1) | `cell.orig == cell.text` (`'36"'`) | same: no `orig` |
| 3 | `test_unit_overprinted_text.py::test_shifted_line_is_deduplicated_after_contraction` (4), `::test_default_removes_copies` (4), `::test_explicit_setting_controls_both_scans` (8) | parametrised over `do_sanitization` False/True; the last also round-trips a `DecodeConfig` through JSON | `PageRequest` has no `do_sanitization` option (passing it raises `TypeError`), because the engine always sanitizes; there is no native decode config to round-trip. Only the `True` half would have a native counterpart |
| 4 | `test_unit_clipped_cell_text.py::test_clips_split_words_without_shapes` (1) | with shapes skipped, `page.shapes == []` | `page.shapes()` raises `MissingContentError("shapes were not kept")` with `keep_shapes=False`. The test's other two assertions (the clip splits the words) need the same page, so the whole test stays |
| 5 | `test_unit_load_failure_reason.py::test_encrypted_document_without_password` (2) | `PdfPasswordError`, category PASSWORD, `password_supplied` False, `"requires a password" in str(exc)`, `exc.detail` not empty | `PasswordError`, category `password`, `password_supplied` False, message `"parsing of 1 from bytesio: invalid password"`, no `detail` |
| 6 | `…::test_encrypted_document_with_wrong_password` (2) | `password_supplied` True, `"incorrect" in str(exc)` | `password_supplied` True, message `"parsing of 2 from bytesio: invalid password"` |
| 7 | `…::test_damaged_document_is_not_mistaken_for_a_password_problem` (2) | `PdfLoadError`, not a password error, category DAMAGED, `exc.detail` not empty, a `RuntimeError`, message starts `"Failed to load document with key "` | `DamagedError` (a `RuntimeError`), category `damaged`, message `"parsing of 3 from bytesio: unable to find trailer dictionary while recovering damaged file"`, no `detail`, no prefix |
| 8 | `test_unit_page_count.py::test_garbage_file_returns_the_sentinel`, `::test_garbage_bytesio_returns_the_sentinel`, `::test_missing_file_returns_the_sentinel`, `::test_empty_bytesio_returns_the_sentinel`, `::test_encrypted_document_without_password` (5) | `get_number_of_pages*` returns `-1` | `dp.page_count` raises: `DamagedError("page count: unable to find trailer dictionary …")`; `InvalidArgumentError("size is 0")` for empty bytes; `IoError("could not open file: …")`; `PasswordError("page count: invalid password")` |
| 9 | `…::test_bytesio_is_rewound_before_reading` (1) | a `BytesIO` already read to the end still counts 3 | a native `Source` takes bytes or a path; `Source.from_bytes(BytesIO)` raises `TypeError`. There is no read position, so there is nothing to rewind |
| 10 | `…::test_non_stream_argument_raises` (1) | `get_number_of_pages_from_bytesio(bytes)` raises `"Expected a BytesIO object"` | the legacy argument check has no native counterpart (bytes are the native input) |
| 11 | `test_unit_resource_lookup.py::test_environment_variable_overrides_the_lookup` (1) | process fails, stderr has `"no existing pdf_resources_dir: <missing>"` | process fails with `IoError: asset folder not found: <missing> (dpdf_set_resources_dir or DOCLING_PDF_RESOURCES)` |
| 12 | `test_regression_parse.py::test_table_of_contents` (1) | root node text `"<root>"` with children; `get_annotations(key).table_of_contents is toc` (cached) | a flat `OutlineItem` list with `level`: no root node and no cached tree object. The titles, nesting and levels agree |
| 13 | `…::test_table_of_contents_resolves_named_goto_destinations` (1) | `destination.coord_origin == CoordOrigin.BOTTOMLEFT` (and page, point) | `OutlineItem` has no `coord_origin` (fields: `arguments, has_page, has_point, kind, level, object, open, page, page_height, page_width, title, url, x, y`). The page and point agree |
| 14 | `…::test_outline_destinations_follow_page_rotation` (1) | `bbox.coord_origin == dest.coord_origin` for each rotated page | same: no `coord_origin` |

Total: 36 items in 20 test functions. Plus 4 items reclassified to 5b.3 (§2.6), which are not differences.

## 5. Commands

```sh
# build (step 1)
cmake -S . -B /tmp/step5b2/build <local_build.py's arguments: venv Python, nanobind_DIR, pybind11_DIR>
cmake --build /tmp/step5b2/build --target=install -j 12
# tests, per batch: before in /tmp/step5b2/base, after in the tree
DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources .venv/bin/python -m pytest -p no:cacheprovider -q -n 8 -rA \
  --deselect tests/test_regression_parse.py::test_reference_documents_from_filenames \
  --deselect tests/test_regression_parse.py::test_annotations_match_groundtruth <files>
# editor parity sample
DOCLING_PDF_TEST_NATIVE_PARITY=1 DOCLING_PDF_TEST_NATIVE_PARITY_LIMIT=20 \
  .venv/bin/python -m pytest -p no:cacheprovider -q -rA tests/test_regression_editor_parity.py
# hooks
UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files
```

`UV_NO_SYNC=1` stops the hooks' own `uv run` from re-syncing the venv, which could rebuild over the in-tree
binaries. No pre-commit hook is installed in `.git/hooks`, so the hooks were run by hand before each commit.

## 6. Final run

- **All ported files plus every user of `tests/pdf_builder.py`, in one run**: 90 test files (every `tests/test_*`
  file that imports `tests.pdf_builder`, plus the changed ones), with the two G2 corpus tests deselected.
  Result: **2049 passed, 7 skipped, 0 failed** (232 s, `/tmp/step5b2/final.log`).
  - The 7 skips are the 4 opt-in parity tests, `test_unit_shared_resource_images` (`/proc`), and two skips that
    were already there and are not mine (`test_unit_font_fallback.py:117`, `test_unit_render_worker_exit.py:70`).
  - `tests/conformance/make_fixtures.py` also imports `tests.pdf_builder`, but only the PDF builders, which are
    unchanged.
- **`UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files`**: all passed (ruff format, ruff check, mypy,
  uv-lock, locale-safe numbers). This was run on each commit's tree and on the final tree.

## 7. User decisions

Each item is a native difference that the brief leaves to the user (L139, L143). For each, the options are:

- **(a)** accept the native value, and 5b.4 ports the test with the native assertion; or
- **(b)** keep the legacy behaviour as a native gap, for a later API step. That would add API, which 5b.2 must not
  do.

The tests stay on the legacy path until the user decides, and 5b.6 must not delete the legacy module before then.

- **D1 `orig`** (§4 #1, #2). The native cell has no `orig`. (a) drops the `orig == text` assertion, because nothing
  native has it. (b) adds `orig` to the native cell.
- **D2 `do_sanitization`** (§4 #3, 16 items). (a) ports only the `do_sanitization=True` half and drops the JSON
  round-trip. That removes coverage of the False route, which no longer exists natively. (b) adds an option.
- **D3 shapes when not kept** (§4 #4). (a) asserts `MissingContentError` where the test asserted `[]`.
- **D4 load errors** (§4 #5–#7). (a) keeps the category and `password_supplied` assertions, and checks the native
  wording (`"invalid password"`, the qpdf reason) instead of `"requires a password"`, `"incorrect"`, `detail` and
  the `"Failed to load document with key "` prefix.
- **D5 page count failures** (§4 #8–#10). (a) asserts the raised category (`damaged`, `invalid_argument`, `io`,
  `password`) instead of `-1`, and drops the BytesIO rewind and non-stream checks, because a native source is bytes
  or a path.
- **D6 resource-folder message** (§4 #11). (a) checks for the native `"asset folder not found: <path>"`.
- **D7 outline shape** (§4 #12–#14). (a) asserts the flat list, levels and titles, with no `"<root>"`, no
  cached-object identity and no `coord_origin`. Native outline points are in PDF page space, bottom-left.

For the review, not decisions: M1–M6 (§2.7). M3 (empty outline ↔ `None`) and M5 (12 → 9 pass count) are the ones a
reader may question.

## 8. Candidate backlog items (L42)

- **Introduced** (all fixed before any commit, so none remain):
  - a double rewrite in the locale test (`dp.CellKind.cells(dp.CellKind.char_cells)`), 6 failures;
  - a leftover `.success` in `test_unit_damaged_pages.py`;
  - `test_clips_split_words_without_shapes`, ported before §4 #4 was known; it was reverted to legacy.
- **Pre-existing:** none new. One note: the old in-tree `_native` had a `/tmp/step4f-fixup/build-py` rpath (fixed
  by the rebuild, §2.1).
- **Upstream:** docling-core#964 (no `PdfTextCell.clip_bbox`). Because of it, 9 clip tests never ran on the legacy
  route in this venv. They run natively now (M4).

## 9. Notes for 5b.3–5b.6

- **5b.3:**
  - the reclassified render files and the 4 overprinted workflow items (§2.6);
  - the render parts of the mixed files (§2.3), and `_vertical_writing`'s render-export test;
  - `test_unit_unicode_paths.py`'s two subprocess tests;
  - `render_page` and `tests/rendering_regression.py`.
- **5b.4:**
  - G2/G6 still import `legacy_parse_results` under the alias;
  - the tests of §4 follow D1–D7;
  - after that, `legacy_parse_results`, `legacy_parse_page`, `legacy_loaded_page_count` and `parse_annotations`
    can go from `tests/pdf_builder.py`, together with `_legacy_page`, the `decode_config` fixture and `LEGACY_PROBE`
    in the ported files.
- **5b.5:** no script was touched.
- **5b.6:**
  - `test_unit_shared_resource_images` (M6) runs for the first time on Linux in the full suite;
  - `pdf_parsers` is still imported by `test_unit_page_count.py` and `test_unit_resource_lookup.py` (`LEGACY_PROBE`)
    for the §4 tests, and `DoclingThreadedPdfParser` by `test_unit_load_failure_reason.py`; these go as D4–D6
    decide.
- **In-tree binaries:** they are now from `ebca1ab`, which includes 5b.1, and were left in place. They find their
  resources next to the module.

## 10. D1–D7 ports (L173)

The user accepted the native value for all seven differences (L173), so the 20 tests (36 items) of §4 were ported
with option (a) of §7 in `35f6e11` (9 files, +157/−312). Everything else they assert is
unchanged (L139).

- **D1:** the two `orig` tests keep asserting `text` on the native line cell. Only the `orig == text` line is
  gone. `_winansi_page` lost its `parse=` parameter.
- **D2:** `test_shifted_line_is_deduplicated_after_contraction`, `test_default_removes_copies` and
  `test_explicit_setting_controls_both_scans` keep the `do_sanitization=True` half, on the native
  `remove_duplicates` fixture. `test_default_removes_copies` passes no duplicate option, so it still tests the
  default. The False half and the `DecodeConfig` JSON round-trip are gone (16 → 8 items).
- **D3:** `test_clips_split_words_without_shapes` asserts `MissingContentError` from `shapes()`. Its word
  assertions are unchanged.
- **D4:** the three load-failure tests check the category, `password_supplied` and the native wording
  (`"invalid password"`, `"unable to find trailer dictionary"`). One native parser replaces the two legacy
  kinds (6 → 3 items). There is no `detail` and no legacy prefix.
- **D5:** the four sentinel tests and the encrypted-without-password test assert the raised category (`damaged`,
  `io`, `invalid_argument`, `password`). The tests that named the sentinel were renamed to `…_raises` /
  `…_raise`. The BytesIO rewind and non-stream argument tests are deleted.
- **D6:** the resource test checks `"asset folder not found: <path>"` through the native probe.
- **D7:** the three outline tests assert titles, levels, children (through `_children`), pages, points and page
  sizes on the flat `document_info().outline()` list. The rotation test reads the native word cells. The
  `<root>`, cache identity and `coord_origin` checks are gone.

Scaffolding removed with them:

- the `pdf_parsers` and `DoclingThreadedPdfParser` imports and the legacy parser fixtures in
  `test_unit_page_count.py` and `test_unit_load_failure_reason.py`;
- `LEGACY_PROBE` in `test_unit_resource_lookup.py`;
- `_outline`, `_by_title` and their docling-core imports in `test_regression_parse.py`;
- `legacy_parse_page` and `legacy_loaded_page_count` in `tests/pdf_builder.py`, which nothing uses any more.

`legacy_parse_results` and `parse_annotations` stay: G2/G6 use them, and so does the 5b.3 item
`test_threaded_workflows_honor_duplicate_setting`, through `_legacy_page` and the `decode_config` fixture.

Before and after, on the 8 touched test files with the two G2 corpus tests deselected, as in §3 (logs
`/tmp/step5b2/d/before.log` and `after.log`): **151 passed → 138 passed, 0 failed**. All 13 fewer items are
expected:

- `_load_failure_reason` 9 → 6 (D4);
- `_overprinted_text` 71 → 63 (D2);
- `_page_count` 20 → 18 (D5, two tests deleted).

`pre-commit run --all-files` passed. No test in the tree stays on the legacy path because of a native
difference any more.
