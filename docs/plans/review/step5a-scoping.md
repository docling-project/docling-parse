# Step 5a scoping: docling-pdf-owned groundtruth (plan §14 "5a", §12.3, T15, T20; L62 (2), (f))

Read-only investigation at `a2eb3a0` (branch `main`, tree clean). Inputs: `LEDGER.md` (L3, L4, L17, L18, L40, L42,
L60, L62, L63, L70, L135, step log, backlog B1–B52, open questions), plan rev 3 §11, §12.2, §12.3 (`:354`), §14
migration rule (`:435`) and "5a" (`:469`), Appendix A T15/T20, `review/step4f-scoping.md` (shape only), the 4f.7 and
4f fix-up reports (commands), and the code: `tests/test_regression_{parse,threaded_parse,threaded_render,native_parity}.py`,
`tests/{groundtruth_io,rendering_regression,pdf_builder,conftest,data_utils,constants,update_groundtruth}.py`,
`tests/README.md`, `scripts/tools/update_regression_dataset.py`, `docling_pdf/pdf_parser.py` (the legacy
`SegmentedPdfPage` builder), `docling_pdf/_native.pyi`, `docs/api/spec.md` §8, the installed docling-core 2.103.1
(`docling_core/types/doc/page.py`). Line numbers are at `a2eb3a0`.

Three small probes ran from `/tmp/step5a-scoping/` (nothing in the repo tree), on samples, not the corpus:
`probe_links.py` (4 documents, 20 pages: truth constants and uri/None mapping against the native parser),
`probe_uri.py` (5 pages with 26 web links: truth uri against the native raw uri), `probe_size.py` (40 random truth
files: size of a minimal record of the compared fields). The venv's `_native` looks for its assets in
`/tmp/step4f-fixup/build-py/pdf_resources`, which does not exist; the probes ran with
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, as 4f.7's full suite did (F6).

**What the ledger already settles (not re-asked).** L62 (2): 5a as planned, a docling-pdf JSON format and a
conversion of the existing truth (keeping the old files with a new comparator was rejected). L62 (f): a missing
reference fails unless `--update-groundtruth` (`test_regression_parse.py:707`, `test_regression_threaded_render.py:733`;
**both line references still hold**). L62 (6): Q14 is closed, the page-selection tool is not restored (B25). L62 (3):
corpus once per slice through the common engine; no Windows VM 4b–5b; RHEL replays only at 4a.4 and 5c. L60 b11 and
the plan's migration rule: `DoclingThreadedPdfParser`, `PageParseResult` and the pybind11 threaded classes live until
5b. Plan §11/T20/E5: docling-core and pydantic stay runtime dependencies until 5b; 5b owns the repository-wide gate.
L63 (2): in 5b each legacy Python test is ported or deleted, never both kept. L18 H2: the annotations truth test
skips (no truth). L18 H3: gzip's header byte differs from CPython 3.13 on. Q18 stays open (not 5a's).

Terms used below: **truth** = the stored reference files; **writer** = the code that writes truth under
`--update-groundtruth`; **comparator** = the code that compares a page with its truth; **oracle** = the page source
under test (today the legacy `DoclingThreadedPdfParser.get_page()` → docling-core `SegmentedPdfPage`).

## 1. Inventory and gap table

### 1.1 Every `docling_core` use in `tests/`

17 files import docling-core. Three of them are the truth path; the rest call the legacy parser API, which takes or
returns docling-core types. About 100 test files drive the legacy parser (through `tests/pdf_builder.py`), so they
receive docling-core objects whether or not they import the package.

| File (import line) | What it imports | Used for | Truth path? |
|---|---|---|---|
| `tests/groundtruth_io.py:205` | `SegmentedPdfPage` (lazy) | `load_segmented_page()`: reads parser truth into the docling-core model | **yes** |
| `tests/test_regression_parse.py:12-26` | `CoordOrigin`, `BitmapResource`, `PdfDestinationKind`, `PdfHyperlink`, `PdfMetaData`, `PdfPageBoundaryType`, `PdfShape`, `PdfTableOfContents`, `PdfTextCell`, `PdfWidget`, `SegmentedPdfPage`, `TextCell`, `TextCellUnit`; lazy `ImageRefMode` `:1381,1397,1414` | the writer (`:82`, `:707-724`), the comparator (`:172-624`), the docling-core draw smoke (`:144`, `:787`), XMP parse smoke (`:809`); and 19 legacy-API tests (TOC, destinations, bitmap materialisation, boundary types, BytesIO loads) | **yes** (writer, comparator, main test `:627`) + legacy API |
| `tests/test_regression_threaded_parse.py:9-10`, `:421` | `CoordOrigin`, `PdfPageBoundaryType`, `SegmentedPdfPage`, `ImageRefMode` | main test `:111` compares legacy pages with truth (`:200-209`); 14 legacy-API tests | **yes** (`:111`) + legacy API |
| `tests/test_regression_threaded_render.py:12-13` | `BoundingBox`, `CoordOrigin`, `SegmentedPdfPage` | `:585` compares parse output in render mode with parser truth (`:663-672`); `:458` crop box for legacy `get_image(cropbox=)`; 20 more legacy render tests | **yes** (`:585`) + legacy API |
| `tests/rendering_regression.py:1050` | `BoundingBox`, `CoordOrigin` (lazy) | `region_image()`: crop box for legacy `get_image(cropbox=)`; used by **17** test files | no (legacy API) |
| `tests/pdf_builder.py:186` | `PdfPageBoundaryType` (lazy) | default boundary of `parse_results()`, the legacy-parser helper behind ~100 files | no (legacy API) |
| `tests/test_regression_native_parity.py:64` | `BoundingBox`, `CoordOrigin` | opt-in corpus parity, legacy side's crop (4c.3) | no (legacy side; goes in 5b) |
| `test_unit_acroform_widgets.py:7` | `PdfPageBoundaryType`, `PdfWidget` | legacy boundary option; type | no |
| `test_unit_clipped_cell_text.py:19` | `PdfTextCell` | skip condition on `model_fields` (docling-core#964) | no |
| `test_unit_invalid_font_metrics.py:18`, `test_unit_shape_boundary_origin.py:17`, `test_unit_type3_fonts.py:22`, `test_unit_type3_streaming.py:8` | `TextCellUnit` | legacy `iterate_cells`/`export_to_textlines` argument | no |
| `test_unit_shape_queries_page_frame.py:28-29` | `BoundingBox`, `CoordOrigin`, `TextCellUnit` | legacy crop/queries | no |
| `test_unit_overprinted_text.py:16`, `test_unit_page_geometry_boxes.py:11` | `SegmentedPdfPage` | type hints of legacy pages | no |

Not an import: `test_unit_pdf_editor.py:2604-2611` asserts the editor does not load `docling_core` (a string check;
stays). Outside `tests/`: `docling_pdf/pdf_parser.py:21-41` (runtime, 5b) and
`scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:82-89,1183` (5b's repository gate).

### 1.2 Truth files (HF dataset `docling-project/regression-dataset-for-docling-parse`, revision `7f1cfbf1…`, `tests/constants.py:3-4`)

`tests/data/` is a gitignored snapshot downloaded by `tests/data_utils.py:27-51` from `tests/conftest.py:63-75`. It is
shared with upstream docling-parse (same dataset id). Nothing in this fork has ever published a revision.

| Family | Path | Count | Size | Format | docling-core? | Read by |
|---|---|---|---|---|---|---|
| Parser page | `groundtruth/parser/<doc>.page_no_<n>.py.json.gz` | 1,021 | 413 MB | compact gzipped `SegmentedPdfPage.export_to_dict()`, floats rounded to 3 digits (`test_regression_parse.py:71-85`); some pages carry base64 image data URIs no comparator reads | **yes** | `test_regression_parse.py:771`, `test_regression_threaded_parse.py:208`, `test_regression_threaded_render.py:671` |
| Textline exports | `…py.json.{char,word,line}.txt` | 3 × 1,021 | ~270 MB (plain by design) | docling-core `export_to_textlines(add_fontkey, add_location)`, joined by `"\t<\|special_separator\|>\n"` | format only (one line per cell) | `test_regression_parse.py:736-765`: **line counts only** (the line-by-line check is commented out, `:754-760`) |
| Render instructions | `groundtruth/render/instructions/*.instructions.json.gz` | 1,021 | 89 MB | private pybind11 `_export_render_instructions_json()` (`rendering_regression.py:144`) | no | `test_rendered_pages_match_groundtruth` (`threaded_render.py:696`) |
| Render bitmaps | `render/bitmaps/*.bitmaps.json.gz`, `render/bitmap_data/*` | 1,021 + 498 | 4 MB + 588 MB | private `_export_bitmap_artifacts()` (`:86`) | no | same |
| Render pages | `render/pages/*.full_page.png` | 1,021 | 526 MB | PNG | no | same, `test_regression_pypdfium_render.py` |
| Annotations | `groundtruth/parser/<doc>.json` | 0 | — | — | — | `test_regression_parse.py:1286` skips (L18 H2) |

The render truth does **not** touch docling-core: 5a changes only its missing-reference rule (`:733`).

### 1.3 Writers and comparators today

- **Parser writer:** `test_reference_documents_from_filenames` (`test_regression_parse.py:627`) writes when
  `update_groundtruth or not groundtruth_exists(fname)` (`:707`): `save_as_json_rounded` (`:82`) plus the three
  textline exports (`:710-723`). Oracle: one legacy parser per document, `DecodeConfig(keep_glyphs=True,
  keep_qpdf_warnings=False, do_sanitization=True)` (`:631`), crop box, 4 threads, the page selection.
- **Parser comparator:** `verify_SegmentedPdfPage` (`:590-624`) → `verify_bitmap_resources` (`:172`),
  `verify_cells` (`:296`, ×3 kinds), `verify_shapes` (`:380`), `verify_widgets` (`:474`), `verify_hyperlinks`
  (`:524`); the qpdf 11 exception `QPDF11_EXTRA_HYPERLINK`/`_expected_qpdf11_hyperlinks` (`:567-587`, L38). The main
  test calls it once per cell kind (`:772-783`), so the non-cell tables are compared three times per page. Plus the
  textline count check (`:736-765`), `render_page_smoke` (`:787`, docling-core's `render_as_image`) and an outline
  and XMP smoke (`:796-815`, docling-core `PdfMetaData`).
- **Two more consumers of the same truth and comparator:** `test_threaded_reference_documents_from_filenames`
  (`threaded_parse.py:111`, one legacy parser for all documents; missing truth already fails, `:200`) and
  `test_render_reference_documents_from_filenames` (`threaded_render.py:585`, the legacy parse in render mode;
  missing truth fails, `:663`).
- **Render writer:** `write_renderer_groundtruth` (`rendering_regression.py:281`), called when
  `update_groundtruth or not renderer_groundtruth_exists(...)` (`threaded_render.py:733`).

### 1.4 What the old comparator compares, and what the public API gives

eps = `max(crop width, crop height) / 100` of the **truth** page (`:597`; `PdfPageGeometry.width` is
`crop_bbox.r - crop_bbox.l`, height `abs(t - b)`); every "< eps" is strict. The public API is `docling_pdf.Parser`
/ `Page` (spec §8; `_native.pyi`).

| Table | Compared (old) | How the legacy builder fills it (`pdf_parser.py`) | Public API | Gap |
|---|---|---|---|---|
| page | eps basis: truth crop box | `dimension.crop_bbox` | `Page.geometry.crop` (`Rect`) | frame for rotated pages to confirm (eps is symmetric in w/h) |
| bitmaps | count; `index`; 4 polygon points < eps | visible rows only; the visible box when `has_visible_bbox`; `index` = position among visible (`:768-808`) | `images()`: `is_visible`, `has_visible_bbox`, `x0…y1`, `visible_x0…y1` | none (derived) |
| char/word/line cells | count (+ delta file); `index`; `normalize_text(text)`, `normalize_text(orig)`; 8 rect coordinates < eps; `font_key`, `font_name`, `widget` exact; `rgba` r,g,b,a exact | `orig = text`; `rgba` = docling-core's default (0,0,0,255) for every cell; `index` = position (`:618-649`) | `cells(kind)`: `r_x0…r_y3`, `text`, `font_key`, `font_name`, `widget` | `rgba`, `orig`, `index` are not in the public API: constants or positions |
| shapes | count; `index`; `parent_id`; point count and each point < eps; `has_graphics_state`, `line_cap`, `line_join` exact; `line_width`, `miter_limit`, `dash_phase`, `flatness`, each dash < eps; dash count; `rgb_stroking`/`rgb_filling` r,g,b exact | one `PdfShape` per `get_i()` pair: `index` = stored shape, `parent_id` = pair offset (`:654-686`) | `shapes()`: one row per subpath (spec §8.2), `x()`, `y()`, the scalars, `rgb_*` | `parent_id` not public; 0 stored shapes with more than one subpath on the corpus (`step4b3-implementation-report.md:243`), so it is always 0 |
| widgets | count; `index`; polygon < eps; `text`, `description`, `field_name`, `field_type`, `field_flags`, `appearance_state` exact | box as an axis rectangle; `""` → `None` (`:689-715`) | `widgets()`: same fields, `""` | `None` ↔ `""` mapping |
| hyperlinks | count; `index`; polygon < eps; `str(uri)` (pydantic `AnyUrl`-normalised on both sides) | `""` → `None` (`:718-741`) | `hyperlinks()`: `x0…y1`, `uri` (raw) | `None` ↔ `""`; raw vs normalised uri (sample: 26 web links equal, F8) |
| textline exports | line count per kind | one line per cell | cells; the line format is reproducible from `r_*`, `font_key`, `text` | none |

Not compared today (and so not in the new format): cell `rendering_mode`, `text_direction`, clip boxes, `mcid`,
`has_*`, the other boxes, image contents, timings, shape `coord_origin`.

The oracle's options all exist publicly: `PageRequest.pages(doc, pages, keep_glyphs=True)` with the default crop
boundary; `do_sanitization` is not exposed but its internal default is the regression's `True` (`config.h:19`);
every other legacy default equals the native default (`pdf_parser.py:396-447`, 4b parity). Page counts:
`docling_pdf.page_count(Source)` replaces `pdf_parsers.get_number_of_pages` (`:27`, `:657`).

Probe (`probe_links.py`, 20 pages): every truth cell has `rgba` (0,0,0,255), `orig == text`, `index` = position,
every shape `parent_id` 0; every link without a uri is `null` in truth and `""` natively; all three cell kinds load
as `PdfTextCell` (so `verify_cells`' silent `return False` branch, `:374-375`, is not taken; F2).

## 2. Design points

### 2.1 Format

One gzipped JSON file per page, written with the existing `groundtruth_io.dump_groundtruth_json` (compact under
`DOCLING_PDF_GT_FORMAT=gz`, floats rounded to 3 digits as `save_as_json_rounded` does today). Content: a version key
and, per table, columns named as the public API names them (so the writer is `table.column(name).tolist()` and
the text accessors):

```text
{"format": 1,
 "crop": [x0, y0, x1, y1],
 "char_cells" | "word_cells" | "line_cells": {"r_x0".."r_y3": [...], "text", "font_key", "font_name", "widget": [...]},
 "shapes": {"x": [[...]], "y": [[...]], "has_graphics_state", "line_width", "miter_limit", "line_cap", "line_join",
            "dash_phase", "dash_array": [[...]], "flatness", "rgb_stroking_r/g/b", "rgb_filling_r/g/b": [...]},
 "images": {"x0", "y0", "x1", "y1": [...]},          # visible rows only, the visible box when it has one
 "widgets": {"x0".."y1", "text", "description", "field_name", "field_type", "field_flags", "appearance_state"},
 "hyperlinks": {"x0".."y1", "uri"}}
```

Exactly the compared fields, nothing else. Dropped with a check in the converter: cell `rgba` (always docling-core's
default), `orig` (always `text`), every `index` (always the position), shape `parent_id` (always 0). Strings as the
public API gives them (`""`, not `null`). Sample size (`probe_size.py`, 40 files): 36 % of today's `.py.json.gz`,
about **150 MB** for all 1,021 pages instead of 413 MB. The textline `.txt` exports stay as they are (same names,
same format, plain), so a refresh still diffs as text in the dataset repository; the writer reproduces
`export_to_textlines`' line (`({r_x0:06.02f}, {r_y0:06.02f}) … {font_key:>10} {text}`) from public fields.

### 2.2 Comparator

A docling-core-free module (e.g. `tests/groundtruth_page.py`) holding the writer, reader, comparator, converter,
the legacy adapter (§2.3) and the reviewed-exception table (§2.6). The comparator is a line-for-line port of
`:172-624` on the record: same counts, same strict `< eps` with eps from the truth's crop box, `normalize_text` for
`text`, exact equality elsewhere, the cell-count delta file (`_describe_cell_count_mismatch`, `:236`) kept, results
reported per cell kind as today. Bitmap/widget/link boxes compare `x0, y0, x1, y1` (each coordinate appears twice in
today's four-point polygon, so the verdict is the same). The non-cell tables are compared once per page instead of
three times (host b4). `_round_floats` moves into `groundtruth_io.py` (`rendering_regression.py:20` imports it from
`test_regression_parse.py`, which pulls docling-core in).

### 2.3 Oracles

- `test_reference_documents_from_filenames` (the writer, `:627`): **the public `docling_pdf.Parser`**, the plan's
  "written from the public API". The outline/XMP smoke becomes `Parser.document_info(doc)`; the two docling-core-only
  checks are Q38.
- `test_threaded_reference_documents_from_filenames` (`:111`) and `test_render_reference_documents_from_filenames`
  (`:585`) keep the **legacy** parser until 5b (L60 b11, L63 (2), L70) and compare through a small adapter that
  reads the legacy page's attributes into the same record (no `docling_core` import; the legacy parser still returns
  docling-core objects at run time, which T20 allows until 5b). So both paths stay under regression until 5b.

### 2.4 Conversion

A pure JSON transform of the old `.py.json.gz` dict (no docling-core: the stored values are what the old
comparator's model held; re-validating a stored `AnyUrl` string is idempotent). It refuses, and lists, any page where
a dropped constant is not the constant (`rgba`, `orig`, `index`, `parent_id`) or a bitmap/widget/link polygon is not
the axis rectangle the legacy builder writes; each such page becomes a finding. It converts exactly the pages the
regression reads (the selection), reports truth files outside it, and writes beside the old files (Q37). It stays
committed until the dataset pin moves, so the converted tree can be rebuilt from the pinned revision if
`tests/data` is re-downloaded (R3).

### 2.5 Proof of equivalence with the old comparator

One opt-in harness (environment-gated, like `test_regression_native_parity.py`), committed, run **once** on the
corpus, deleted in the switch commit because it imports docling-core (the evidence stays in the report and in the
history). Per selected page, both pipelines decoded once:

1. **Today's verdict:** old comparator, old truth, legacy page (what the suite checks today; green at 4f.7).
2. **Native verdict:** new comparator, converted truth, record of the native page. Must agree with 1 page by page,
   table by table.
3. **Legacy verdict:** new comparator, converted truth, adapter record of the legacy page. Must agree with 1.
4. **Writer equals converter:** `record(native page)` == `convert(old writer's dict of the legacy page)` exactly
   (after rounding), and the native textline exports equal docling-core's byte for byte. This shows that converting
   old truth and writing new truth produce the same file wherever today's output matches today's truth.
5. **Perturbations, on a sample (~20 pages, not the corpus):** one mutation at a time in the old truth JSON, then
   (a) loaded as `SegmentedPdfPage` for the old comparator, (b) converted for the new one; both verdicts must agree.
   Per table: a row dropped (count), a coordinate moved by 0.99 eps (both pass) and 1.01 eps (both fail), a text
   change and a whitespace-only change (`normalize_text`: both pass), `font_key`, `font_name`, `widget`, a widget
   field and its flags, a uri, `line_cap`, a dash added, an rgb channel. One synthetic case runs the qpdf 11 rule
   (`DOCLING_PDF_TEST_SYSTEM_QPDF=11`, an extra link on `annots_01.pdf`) through both.

Any disagreement in 1–4 is either a converter/comparator bug (fixed in-step, introduced) or a real difference between
native and legacy pages (a finding; the 4b parity was run with the default `keep_glyphs=False`, not the regression's
`True`, R1).

### 2.6 Reviewed exceptions

One table in the new module: document, page, table/field, the expected difference, the reason, the ledger entry.
`QPDF11_EXTRA_HYPERLINK` (L38) moves into it unchanged in behaviour (still strict: any other outcome fails). New
entries only from the equivalence run, each accepted by the host (pre-existing, explained) or asked of the user (a
behaviour change). None is expected from the samples.

### 2.7 Missing reference

Both writers fail a page whose truth is missing unless `--update-groundtruth` is given: `:707` (parser) and `:733`
(render). The two read-only consumers already fail (`threaded_parse.py:200`, `threaded_render.py:663`).
`tests/update_groundtruth.py` and the conftest option are unchanged.

### 2.8 Where the public API cannot reproduce a compared field

| Field | Why not | Options | Recommended (host) |
|---|---|---|---|
| cell `rgba` | the legacy builder writes docling-core's default colour for every cell; no cell colour exists natively | (i) drop, converter checks the constant; (ii) store the constant | (i) |
| cell `orig` | always equal to `text` in the legacy builder | (i) drop, checked; (ii) store `text` twice | (i) |
| every `index` | the list position | drop, checked | drop |
| shape `parent_id` | the legacy builder splits a stored shape by `get_i()` pairs; the public row is one subpath; 0 multi-subpath shapes on the corpus | (i) drop, checked (a future file with several subpaths per stored shape would show as a count difference on the legacy path only); (ii) expose `get_i()` publicly (an API change, L70: no) | (i) |
| link `uri` normalisation | the old comparator compares pydantic-normalised strings; the native uri is raw; truth holds the normalised form | (i) compare raw; the equivalence run lists every page where they differ, each a reviewed exception; (ii) a Python URL normaliser (cannot match pydantic's exactly) | (i) |

### 2.9 Publication of the converted truth

The converted files must reach the dataset for the regression to pass anywhere but this Mac, and publishing is a push
(HOST-PROMPT rule: never push unless the user asks). Agents prepare the files in the local `tests/data` tree and in
the managed checkout `scripts/tools/update_regression_dataset.py` already uses (`.references/…`; it copies, asks per
replaced file, never deletes or pushes; its filename pattern `(.+\.pdf)\.page_no_(\d+)\..+` already accepts a new
suffix). The user publishes; the host then bumps `HF_DATASET_REVISION`. Where the files go is Q37.

## 3. What 5a must not touch

- **L60/L70 items:** `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`, the renderer
  engine, the parser/renderer split. **5b's:** the legacy parser (`DoclingThreadedPdfParser`, `PageParseResult`,
  `pdf_parser.py`, the pybind11 module and its private exports), the docling-core/pydantic runtime dependencies in
  `pyproject.toml`, the repository-wide gate (`scripts/benchmarking`), `test_regression_native_parity.py`.
- **Nothing under `src/`, `include/`, `rust/`, `docling_pdf/`, `tests/c`, `tests/cpp`, `tests/conformance`:** 5a is
  test-only; no C/C++/ABI, binding or packaging change.
- **Render truth** format and its three comparisons (no docling-core), the image tolerances; only `:733`'s rule.
- **The page selection** (`regression_page_selection.py`; Q14 closed) and the corpus.
- **The textline exports** (names, format, plain encoding) and `groundtruth_io.py`'s encoding rules.
- **The legacy-API tests** in the three regression files and the other files of §1.1 (under Q36 (i)); L63 (2)
  ports or deletes them in 5b.
- **The old dataset files** (under Q37 (i)): nothing deleted from the dataset.
- `CHANGELOG.md`: no user-facing change (test-only).

## 4. Verification (L40, L62 (3))

| Claim | Evidence | Size |
|---|---|---|
| Conversion is faithful and the new comparator equals the old one | §2.5 items 1–4 | corpus once (1,021 pages, both pipelines; 4b.3's parity took 83 s natively, the docling-core loads add minutes) |
| The new comparator catches what the old one catches, and passes what it passes | §2.5 item 5 | ~20 pages × ~25 mutations |
| Regression green on converted truth | the three truth tests and the render-truth test | once, inside the final full suite |
| Missing reference fails unless `--update-groundtruth` | one small test of the rule on a temporary truth folder (parser and render), with its bite (old rule restored → the test fails) | seconds |
| No `docling_core` import in the truth path (or in all tests, Q36) | `git grep -n docling_core -- tests/…` | grep |
| The qpdf 11 exception still works | the synthetic case in §2.5 item 5 | one case; **no RHEL replay** (no MSVC or packaging change, L62 (3)) |
| Nothing else regressed | full `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest tests` (4f.7: 2356 passed / 2 known `test_unit_performance_report` failures / 18 skipped of 2376, 25.5 min) and `uv run --no-sync pre-commit run --all-files` | once at the end of 5a (and once after its fix-up) |

No Windows VM, no sanitizers, no load loops (no concurrency claim). Checkpoint commits run only the tests they touch.
Memory: the legacy threaded regression peaks near 15 GB (`checks.yml:165`); the harness decodes and compares one
document at a time and keeps no pages (R2).

## 5. Proposed split (serial; small checkpoint commits that build and pass)

- **5a.1 New format and comparator, alongside (no behaviour change).** `tests/groundtruth_page.py`: record writer from
  the public `Page`, reader, comparator, legacy adapter, converter, exception table (QPDF11 copied, the old one still
  live); `_round_floats` into `groundtruth_io.py`; unit tests on synthetic records. Seam: nothing reads the new module
  yet.
- **5a.2 Equivalence and conversion.** The opt-in harness (§2.5), run once on the corpus plus the perturbation sample;
  converter run into the local tree and the managed dataset checkout; report with counts, any differences and the
  orphan list. Seam: the old tests still pass on the old files. **Then the user publishes (Q37)**; 5a.3 can start on
  the local tree meanwhile.
- **5a.3 Switch and clean-up.** The writer test on the public `Parser`, the two legacy tests through the adapter,
  missing-reference rule at `:707`/`:733` with its test, old comparator, `save_as_json_rounded`,
  `load_segmented_page`, the harness and (Q38) the two docling-core checks deleted; `tests/README.md` (`:44-53`,
  `:251`) updated; grep gate; `HF_DATASET_REVISION` bumped once published; full suite and pre-commit once. Then the
  Codex review of 5a.

5a.1 and 5a.2 may merge if the first agent's context allows (b1).

## 6. Decisions

### (a) Genuine user decisions (asked one by one)

- **Q36 How far does "no docling-core in the tests" reach in 5a?** The plan says 5a removes docling-core from the
  tests and 5b removes the old parser. But about 100 test files test the old parser itself, and that parser hands
  out docling-core objects; about a dozen of them also name docling-core types to call it (for example to say "crop box" or
  "word cells", or to cut out part of a rendered page).
  - (i) 5a removes docling-core from the reference files and everything that writes, reads and compares them. The
    tests of the old parser keep their docling-core names until 5b, which ports or deletes each of them anyway (L63).
    The plan's 5a exit is narrowed to match. **Recommended:** it changes nothing that 5b will not rewrite, and those
    tests use docling-core at run time either way until the old parser goes.
  - (ii) 5a also removes the names from those tests by passing plain text values where the old parser accepts them.
    It meets the exit's wording, but the tests still use docling-core, and about 20 files that cut out part of a
    rendered page need a docling-core object the old parser insists on, so they need a workaround.
  - (iii) 5a moves those tests onto the new API now. That is 5b's per-test review brought forward into 5a.
- **Q37 Where do the converted reference files go?** They live in the shared online test-data store (the dataset
  that upstream docling-parse uses too). Publishing a new version needs your account; agents only prepare the files
  locally.
  - (i) The same dataset, new files next to the old ones (about 150 MB more); the old ones stay for upstream
    docling-parse; a later step removes them. **Recommended:** nothing breaks for upstream, and nothing is deleted.
  - (ii) The same dataset, the old files replaced (smaller; upstream docling-parse breaks if it ever moves to this
    version).
  - (iii) A new dataset of docling-pdf's own (a copy of the PDFs and the render references, about 1.8 GB; cleanest
    ownership, more to publish).
- **Q38 Two checks that only test docling-core.** The parse regression also draws every page with docling-core's
  drawing code and reads each document's XMP metadata with docling-core's reader. The new reference format has no
  docling-core page to draw and docling-pdf hands out XMP as raw bytes (L87), so nothing replaces them.
  - (i) Drop both; the outline and metadata read moves to `document_info()`, as a smoke check. **Recommended:** they
    test docling-core, which is Docling's side (L3).
  - (ii) Keep the drawing check on the old-parser regression until 5b (it can run without naming docling-core) and
    drop the XMP one.
  - (iii) Keep both until 5b (then 5a cannot meet its exit).

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision |
|---|---|
| b1 | Three serial sub-steps (§5); 5a.1 and 5a.2 may merge; one Codex review after 5a.3. |
| b2 | Format as §2.1: columnar, public API names, compared fields only, floats rounded to 3 digits, `format: 1`, written by `groundtruth_io`; file suffix `.page.json.gz` beside `.py.json.gz` (under Q37 (i)); textline exports unchanged. |
| b3 | Constants dropped with converter checks (§2.8); `""` for absent strings; raw uri compared; differences found become reviewed exceptions. |
| b4 | Comparator ported line for line (§2.2), tolerances unchanged; non-cell tables compared once per page, reported as today. |
| b5 | Oracles as §2.3: the writer test on the public `Parser` (`keep_glyphs=True`, crop box, the selection, one document at a time); the two other truth tests stay on the legacy parser through the adapter until 5b. |
| b6 | Equivalence harness as §2.5: opt-in, committed, run once, deleted in 5a.3; perturbations on a sample. |
| b7 | Reviewed-exception table (§2.6); QPDF11 moved unchanged; each new entry accepted by the host or asked. |
| b8 | Missing-reference rule (§2.7) for both writers, with one small test and its bite. |
| b9 | Verification as §4: no Windows VM, no RHEL replay, no sanitizers; full suite and pre-commit once at the end. |
| b10 | The converter converts only the selected pages, reports orphans, stays committed until the pin moves. |
| b11 | No change to render truth beyond `:733`; no change to `scripts/tools/update_regression_dataset.py` (its pattern accepts the new suffix). |
| b12 | `tests/README.md` and `CONTRIBUTING.md` (if needed) describe the new format in 5a.3; no `CHANGELOG.md` entry. |

## 7. Plan and ledger text that is overclaimed or stale

- **L135** (`LEDGER.md:40`) and **HOST-PROMPT `:181`, `:195`** say Q14 (page-selection tool) is open and "due before
  5a". L62 (6) closed it (`LEDGER.md:113`, `:344`, B25). Correct both; nothing to ask.
- **Plan §14 "5a" exit `:469`, §12.3 `:354` ("5a (test imports)"), T15 `:534`** say every test import goes in 5a.
  About 100 files test the legacy parser, which 5b removes and L63 (2) ports or deletes; under Q36 (i) these become
  "the groundtruth path in 5a, the rest in 5b".
- **Plan §12.2 `:340`** cites the writer at `test_regression_parse.py:594-677`; it is now `:627-724` (historical,
  1b; no action beyond a note).
- **L60 b11** ("the parse regressions compare `get_page()` against docling-core truth until 5a") stays true for the
  oracle (legacy until 5b) and stops being true for the truth: wording only.
- **§12.3 5b row** lists no successor for render truth: its writer and two of its three comparisons use private
  pybind11 exports that 5b deletes (F5).

## 8. Findings while scoping (classification, L42) and risks

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | Both truth writers write a missing reference silently (`:707`, `:733`) | pre-existing (L62 (f)) | fixed in 5a (exit) |
| F2 | `verify_cells` returns `False` without comparing the rest when a cell is not a `PdfTextCell` (`:374-375`) and the caller ignores it; every sampled truth cell loads as `PdfTextCell` | pre-existing, harmless | the port has no such branch; the equivalence run shows whether any page relied on it |
| F3 | The textline exports are compared by line count only (`:750`; the content check is commented out, `:754-760`), which equals the cell count already compared | pre-existing, by design | kept as is (L70) |
| F4 | The main parse test compares bitmaps, shapes, widgets and links three times per page (`:772-783`) | pre-existing, waste only | compared once (b4) |
| F5 | Render truth comes from private pybind11 exports (`rendering_regression.py:86`, `:144`) and the legacy `get_image(cropbox=)`; none has a public counterpart | pre-existing; a 5b input | not 5a's (no docling-core); host adds it to 5b's scoping inputs (no backlog number: it is v1 work) |
| F6 | The venv's `_native` looks for assets in a deleted build folder (`/tmp/step4f-fixup/build-py/pdf_resources`) | environment | agents set `DOCLING_PDF_RESOURCES` or run `uv sync` |
| F7 | Some parser truth pages embed base64 images that no comparator reads (most of the 413 MB) | pre-existing | dropped by the conversion |
| F8 | The old comparator compares pydantic-normalised uris; the native uri is raw (26 sampled links equal) | design input | §2.8; reviewed exceptions if any |

No backlog entry proposed (next free stays **B53**).

**Risks.**

1. **Native and legacy differ under `keep_glyphs=True`.** The 4b parity (0 mismatches) used the default decode
   options; the regression uses `keep_glyphs=True`. A difference would block the writer's switch to the public API
   until the host (pre-existing, explained) or the user (behaviour change) accepts it.
2. **Memory.** Both pipelines on the corpus at once; the legacy threaded regression already peaks near 15 GB. The
   harness must work one document at a time.
3. **Publication gap.** From 5a.3 on, a missing reference fails; until the user publishes and the pin moves, any
   fresh download (`DOCLING_PDF_TEST_DATA_FORCE_DOWNLOAD=1`, a new machine) lacks the converted files and the whole
   parse regression fails. Mitigation: the committed converter rebuilds them from the pinned revision; 5a counts as
   done only after the pin bump.
4. **Shared dataset.** Upstream docling-parse uses the same dataset; Q37 (ii) would break it on its next pin bump.
5. **Context of 5a.1/5a.2.** `test_regression_parse.py` is 1,463 lines and the old comparator 450 of them; keep the
   new module small (no extras) and the harness separate.
6. **5b's render truth** (F5): 5b deletes the only writer of two render truth families.
