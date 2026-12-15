# Step 5a.3 implementation report: the switch to format 1 and the clean-up

Inputs: `LEDGER.md` L136–L151 (L139 the user's fidelity directive), L137, L140–L143, L147, L150, L62 (f),
L63 (2), L40, L42, L60, L70; `review/step5a-scoping.md` §2.3, §2.7, §3, §4, §5, §6 (b), risk 3;
`review/step5a2-implementation-report.md` §2–§5, §11; `review/step5a1-implementation-report.md` §5.

## 1. Verdict

**Done, no difference.** The four reference tests read the format-1 references and the PDFs from the local dataset
folder `.references/docling-pdf-dataset/` and pass on it unchanged: the parse writer test on the public
`docling_pdf.Parser`, the two legacy reference tests through `record_from_legacy_page`, and the render reference
test. A missing reference now fails unless `--update-groundtruth` is given, with a test and its bite. The old
comparator path and the two docling-core-only checks are deleted. No reference test names a docling-core type.
Nothing in the reference data was skipped, adjusted or rewritten (the folder and `tests/data` are unchanged by hash
count and modification time, §4). The full suite and pre-commit ran once (§6, §7).

What remains is publication: the user publishes the dataset, then the host moves the pin (§10). Until then CI
cannot run the reference tests (U1).

## 2. Commits (`3ee186c..` this report; all as the configured user, with sign-off)

| Commit | What | Run before commit |
|---|---|---|
| `3ee186c` | `groundtruth_io.must_write_reference` (the rule) and `tests/test_unit_missing_reference.py` | the new test: 1 passed; bite (§3.3): fails; pre-commit on the files |
| `f746e56` | the switch: data root, writer test on the public `Parser`, the two legacy tests through the adapter, the rule at both writers, the deletions (§5) | the four reference tests: 4 passed, 567 s, peak 11.6 GB; `test_unit_groundtruth_page.py` + the rule test: 89 passed; `--collect-only tests`: 2487 collected; bite (§3.2): fails; pre-commit on the files |
| `ddfefa3` | `tests/README.md` | pre-commit on the file |
| this report | `docs/plans/review/step5a3-implementation-report.md` | — |

Diff `107cf91..ddfefa3`: 11 files, +263/−1433. Every hook passed before each commit.

Files: `tests/conftest.py`, `tests/data_utils.py`, `tests/groundtruth_io.py`, `tests/groundtruth_page.py`
(two stale comments only), `tests/rendering_regression.py` (one docstring line only),
`tests/test_regression_parse.py`, `tests/test_regression_threaded_parse.py`,
`tests/test_regression_threaded_render.py`, `tests/README.md`, new `tests/test_unit_missing_reference.py`, deleted
`tests/test_regression_groundtruth_equivalence.py`. Nothing under `src/`, `include/`, `rust/`, `docling_pdf/`,
`tests/c`, `tests/cpp`, `tests/conformance`, `pyproject.toml`, `CHANGELOG.md` or `docs/plans/` (besides this
report) was touched; the page selection, the render reference format, its comparisons and image tolerances, the
L60 items and the dataset pin are unchanged.

## 3. Exit claims and their evidence

### 3.1 No `docling_core` import in the reference path (L137)

```text
$ git grep -n docling_core -- tests/groundtruth_io.py tests/groundtruth_page.py tests/rendering_regression.py \
    tests/data_utils.py tests/constants.py tests/update_groundtruth.py tests/conftest.py \
    scripts/tools/build_docling_pdf_dataset.py tests/test_unit_missing_reference.py \
    tests/test_regression_parse.py tests/test_regression_threaded_parse.py tests/test_regression_threaded_render.py
tests/groundtruth_io.py:20:docling_core.
tests/rendering_regression.py:1051:    from docling_core.types.doc.base import BoundingBox, CoordOrigin
tests/test_regression_parse.py:8:from docling_core.types.doc.base import CoordOrigin
tests/test_regression_parse.py:9:from docling_core.types.doc.page import (
tests/test_regression_parse.py:734:    from docling_core.types.doc.base import ImageRefMode
tests/test_regression_parse.py:750:    from docling_core.types.doc.base import ImageRefMode
tests/test_regression_parse.py:767:    from docling_core.types.doc.base import ImageRefMode
tests/test_regression_threaded_parse.py:10:from docling_core.types.doc.base import CoordOrigin
tests/test_regression_threaded_parse.py:11:from docling_core.types.doc.page import PdfPageBoundaryType, SegmentedPdfPage
tests/test_regression_threaded_parse.py:424:    from docling_core.types.doc.base import ImageRefMode
tests/test_regression_threaded_render.py:13:from docling_core.types.doc.base import BoundingBox, CoordOrigin
```

- `groundtruth_io.py:20` is the docstring ("without pulling in docling_core"). `groundtruth_io.py`,
  `groundtruth_page.py`, `data_utils.py`, `constants.py`, `conftest.py`, `update_groundtruth.py`, the build script
  and the rule test import no docling-core.
- `rendering_regression.py:1051` is the lazy import in `region_image()`, the crop box for the legacy
  `get_image(cropbox=)`, used by 17 legacy unit-test files and by no reference function (scoping §1.1: "no (legacy
  API)"). Untouched; it goes with the legacy parser in 5b.
- The three reference-test files keep their module-level imports for their **legacy-API tests**, which L137 leaves
  until 5b (L63 (2)). The reference functions themselves use none of those names. Checked with Python's `ast` on
  every name and attribute inside each function:

| Function | Lines | docling-core names used |
|---|---|---|
| `test_regression_parse.py::test_reference_documents_from_filenames` (and its helper `page_failures`) | 60–201 | none |
| `test_regression_threaded_parse.py::test_threaded_reference_documents_from_filenames` (and `_make_decode_config`) | 109–253 | none |
| `test_regression_threaded_render.py::test_render_reference_documents_from_filenames` | 582–695 | none |
| `test_regression_threaded_render.py::test_rendered_pages_match_groundtruth` (and `_make_parser`, `_make_decode_config`, `_make_render_config`, `_make_groundtruth_render_config`, `_image_tolerance_for`) | 699–780 | none |

  The names in those files are used at `test_regression_parse.py` lines 230–779 (TOC, destinations, boundary types,
  bitmap materialisation, BytesIO loads, annotations), `test_regression_threaded_parse.py` lines 87 (shape-geometry
  helper), 265–568, and `test_regression_threaded_render.py` lines 455–460 (`test_get_image_crops_using_page_coordinates`).
  The two legacy reference tests still receive docling-core pages from the legacy parser at run time, which the
  scoping allows until 5b (§2.3).

**Every remaining `docling_core` import in `tests/`** (`git grep -n docling_core -- tests/`, besides the README and
the docstring above), all old-parser tests or helpers outside the reference path, all 5b's:

| File | Import | Used by |
|---|---|---|
| `pdf_builder.py:186` | `PdfPageBoundaryType` (lazy) | `parse_results()`, the legacy-parser helper of ~100 files |
| `rendering_regression.py:1051` | `BoundingBox`, `CoordOrigin` (lazy) | `region_image()`, legacy `get_image(cropbox=)` |
| `test_regression_native_parity.py:64` | `BoundingBox`, `CoordOrigin` | opt-in parity, the legacy side's crop |
| `test_regression_parse.py:8-9`, `:734`, `:750`, `:767` | `CoordOrigin`, `PdfDestinationKind`, `PdfPageBoundaryType`, `PdfTableOfContents`, `SegmentedPdfPage`, `ImageRefMode` | the 19 legacy-API tests of the file |
| `test_regression_threaded_parse.py:10-11`, `:424` | `CoordOrigin`, `PdfPageBoundaryType`, `SegmentedPdfPage`, `ImageRefMode` | its legacy-API tests |
| `test_regression_threaded_render.py:13` | `BoundingBox`, `CoordOrigin` | `test_get_image_crops_using_page_coordinates` |
| `test_unit_acroform_widgets.py:7` | `PdfPageBoundaryType`, `PdfWidget` | legacy boundary option, type |
| `test_unit_clipped_cell_text.py:19` | `PdfTextCell` | skip condition |
| `test_unit_invalid_font_metrics.py:18`, `test_unit_shape_boundary_origin.py:17`, `test_unit_type3_fonts.py:22`, `test_unit_type3_streaming.py:8` | `TextCellUnit` | legacy `iterate_cells`/`export_to_textlines` |
| `test_unit_shape_queries_page_frame.py:28-29` | `BoundingBox`, `CoordOrigin`, `TextCellUnit` | legacy crop and queries |
| `test_unit_overprinted_text.py:16`, `test_unit_page_geometry_boxes.py:11` | `SegmentedPdfPage` | type hints of legacy pages |

`test_unit_pdf_editor.py:2611` is a string (the editor-does-not-load-docling-core check). 15 files import
docling-core, down from 17 before this step (`groundtruth_io.py` and the harness).

### 3.2 Regression green on the converted references

The four reference tests, one run in the background (`/usr/bin/time -l`), alone on the machine:

| Test | Oracle | Result | Time |
|---|---|---|---|
| `test_regression_parse.py::test_reference_documents_from_filenames` | public `docling_pdf.Parser(threads=4)`, `PageRequest.pages/all(…, keep_glyphs=True)`, default crop box, the selection | passed | 52 s |
| `test_regression_threaded_parse.py::test_threaded_reference_documents_from_filenames` | legacy `DoclingThreadedPdfParser`, `record_from_legacy_page` | passed | 169 s |
| `test_regression_threaded_render.py::test_render_reference_documents_from_filenames` | legacy parser in render mode, `record_from_legacy_page` | passed | 215 s |
| `test_regression_threaded_render.py::test_rendered_pages_match_groundtruth` | render references (format unchanged; only the rule) | passed | 130 s |

Total 567 s, peak resident 11.6 GB. They also passed in the full suite (§6).

**Bite (the switched tests compare, they do not pass vacuously):** `load_page_record` temporarily dropped the last
cell of each cell kind of every loaded reference. Both the writer test and the threaded legacy test then failed on
every page that has cells, and passed only the 90 pages without any:

| | `char` / `char_cells` | `word` / `word_cells` | `line` / `line_cells` | pages passing |
|---|---|---|---|---|
| writer test (public `Parser`) | 931 FAIL | 929 FAIL | 929 FAIL | 90 |
| threaded legacy test | 931 FAIL | 929 FAIL | 929 FAIL | 90 |

(writer: "2789 page(s) failed"; 221 s for both). The render-mode legacy test runs the same code block as the
threaded test and was not bitten separately. The module was restored with no diff (`grep -c BITE` 0, pre-commit
green before the commit).

### 3.3 The missing-reference rule (L62 (f), scoping §2.7)

`groundtruth_io.must_write_reference(exists, update_groundtruth, what)`: under `--update-groundtruth` the writer
writes; otherwise it compares when the reference exists and fails ("missing reference …; write it with
--update-groundtruth") when it does not. Used at both writers: the parse writer (`test_regression_parse.py:122`,
formerly `:707`) and the render writer (`test_regression_threaded_render.py:736`, formerly `:733`). The two
read-only legacy tests already failed on a missing reference and still do.

`tests/test_unit_missing_reference.py` runs the rule on a temporary parse reference folder and a temporary render
reference folder (the four render directories monkeypatched): missing → raises without the flag and writes with it;
present → compares without the flag and writes with it. **Bite:** with the old rule (`return update_groundtruth or
not exists`) the test fails with `DID NOT RAISE AssertionError`; restored, it passes.

### 3.4 The data root (risk 3)

`tests/data_utils.py`: `DOCLING_PDF_DATASET_DIR = <repo>/.references/docling-pdf-dataset`,
`DATASET_REGRESSION_DIR = …/regression`, and `TEST_DATA_GROUNDTRUTH_DIR = …/groundtruth` (so
`PARSER_GROUNDTRUTH_DIR` and every `RENDER_GROUNDTRUTH_*` follow). `test_regression_parse.REGRESSION_FOLDER` is now
`DATASET_REGRESSION_DIR / "*.pdf"`; the three reference-test files, `test_regression_pypdfium_render.py` and the
opt-in `test_regression_native_parity.py` import it. Diagnostics (`groundtruth_delta/`, `visualizations/`) stay in
`tests/data`.

`ensure_docling_pdf_dataset()` runs at session start after the download, under the same condition (a selection
that can reach the corpus). Without `manifest.json` (the build writes it last) the session stops with:

```text
ERROR: <repo>/.references/docling-pdf-dataset is missing or incomplete (no manifest.json). Build it from the
downloaded tests/data with: uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py
```

(checked by calling it with the folder pointed elsewhere; pytest prints a `UsageError` raised in
`pytest_sessionstart` as that one `ERROR:` line). No download path for the unpublished dataset was added.

**The old pin and download stay**, because these still read `tests/data`:

- the build script (its source; it checks every file against `HF_DATASET_REVISION`);
- every test that reads PDFs from `tests/data/regression` directly or through `tests/constants.py`
  (`SAMPLE_PDF`, `LARGE_SAMPLE_PDF`, `REGRESSION_DIR`): the legacy-API tests in `test_regression_parse.py`,
  `test_regression_threaded_parse.py` and `test_regression_threaded_render.py`, and
  `test_regression_cell_contraction.py`, `test_regression_composite_font_rendering.py`,
  `test_regression_embedded_fonts.py`, `test_regression_locale_safety.py`, `test_regression_pypdfium_cited_pages.py`,
  `test_regression_structure_classmap.py`;
- `tests/cpp/test_page_finalization.cpp` (takes `tests/data` as its argument) and the CI cache and download steps.

## 4. Reference data untouched (L139)

- `find .references/docling-pdf-dataset -newer .references/docling-pdf-dataset/manifest.json -type f`: nothing;
  `groundtruth/parser` still holds 4,084 files (1,021 records + 3,063 textline exports). No test ran with
  `--update-groundtruth`; the folder was not rebuilt.
- `tests/data`: no file under `regression/` or `groundtruth/` newer than `.hf_revision` (only diagnostics and
  histograms under `groundtruth_delta/`, `visualizations/` and the data root, which the suite always writes).
- No exception-table entry added; `QPDF11_EXTRA_HYPERLINK` unchanged (it lives in `groundtruth_page.py` since 5a.1;
  the copy in `test_regression_parse.py` is deleted).

## 5. Deletions (only what the new path replaces, L60)

Each was checked for other callers with `git grep` over the repository (excluding `docs/plans/`) before deletion.

| Item | Where | Callers before | Why |
|---|---|---|---|
| The old comparator: `verify_SegmentedPdfPage`, `verify_bitmap_resources`, `_verify_bitmap_resources`, `verify_cells`, `_describe_cell_count_mismatch`, `normalize_text`, `verify_shapes`, `verify_widgets`, `verify_hyperlinks`, `_expected_qpdf11_hyperlinks`, `QPDF11_EXTRA_HYPERLINK` | `test_regression_parse.py` | the writer test, the two legacy reference tests, the harness | replaced by `groundtruth_page.verify_page` and its parts (ported line for line in 5a.1, proven equivalent in 5a.2) |
| `_sanitize_bitmap_resources`, `_truncate_data_uri`, `_set_attr` | same | only commented-out lines in `verify_bitmap_resources` | dead with the comparator |
| `_delta_path`, `write_textline_delta` | same | the writer test | `groundtruth_page._delta_path` is the same function; the delta write is two inline lines |
| `save_as_json_rounded` | same | the writer test | replaced by `groundtruth_page.write_page_record` |
| `render_page_smoke`, `_rounds_to_zero_pixels` | same | the writer test | **L139/Q38**: the docling-core page drawing check |
| the docling-core outline and XMP read (`get_annotations`, `PdfMetaData(xml=…).initialise()`) | same | the writer test | **L139/Q38**: replaced by one `Parser.document_info(doc)` smoke per document (`outline()`, `info()`, `xmp_text`), as scoping §2.3 says |
| `load_segmented_page` and its lazy `docling_core` import | `groundtruth_io.py` | the three reference tests, the harness, `tests/README.md` | replaced by `groundtruth_page.load_page_record` |
| `tests/test_regression_groundtruth_equivalence.py` (655 lines) | — | none (opt-in harness) | imports docling-core and the deleted comparator; deleted in the switch commit as planned (scoping b6); its evidence stays in the 5a.2 report and in history (`0b45f77`..`f869b99`) |
| the imports only those used (`copy`, `json`, `re`, `Counter`, `BitmapResource`, `PdfHyperlink`, `PdfMetaData`, `PdfShape`, `PdfTextCell`, `PdfWidget`, `TextCell`, `TextCellUnit`, `get_number_of_pages`, four `groundtruth_io` helpers; `SegmentedPdfPage` in `test_regression_threaded_render.py`) | the three files | — | unused after the above |

Not deleted: `_round_floats` (used by `groundtruth_page.py` and `rendering_regression.py`), the old `.py.json.gz`
files and the old pin (§3.4), `region_image()`'s lazy import (§3.1), every legacy-API test, `update_groundtruth.py`
(unchanged, as scoping §2.7 says).

## 6. Full suite (once, L40)

`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources /usr/bin/time -l uv run --no-sync pytest tests -q -rfEs`, in
the background, alone on the machine, after `ddfefa3`:

**2,467 passed, 2 failed, 18 skipped of 2,487 collected**, 2,296 s (38 min), peak resident 9.6 GB.

| Failure | Explanation |
|---|---|
| `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-CMake cache paths are compatible]` | the known environment-dependent pair (4f.7, HOST-PROMPT): the local CMake cache's `PYTHON_EXECUTABLE` differs, so the launcher reports "Incompatible CMake cache" instead of the expected message |
| `…[after-sync-cached Python version]` | the same |

No other failure. The 18 skips are the 4f.7 ones: 4 opt-in native parity, the annotations-truth skip
(`test_regression_parse.py:679`), 8 docling-core#964 `clip_bbox`, the Arabic fallback fixture, `setfacl`, the
MinGW worker-exit reproducer, `/proc` VmRSS. Against 4f.7 (2,356 passed / 2 / 18 of 2,376): +111 collected
since, not itemised; among them 5a.1/5a.2's 88 `test_unit_groundtruth_page.py` tests, the tests of the 4f review
fix-up and this step's rule test; the harness's 2 (skipped without their opt-in) are gone. The run took 38 min against 25.5 min at 4f.7; the four
reference tests alone took 9.5 min (§3.2). Not investigated further: nothing failed, and the brief asks for one
run.

## 7. Pre-commit

`uv run --no-sync pre-commit run --all-files` after the last code commit: Ruff formatter, Ruff linter, MyPy, uv-lock
and the locale check all passed (exit 0). Every commit passed its hooks before it was made (in `3ee186c` and
`f746e56` the formatter first rewrapped lines, and the files were re-checked before committing).

## 8. Host decisions (the user may override)

| # | Decision | Reason |
|---|---|---|
| H1 | The data root moves with three constants in `data_utils.py` (`TEST_DATA_GROUNDTRUTH_DIR`, the new `DATASET_REGRESSION_DIR` behind `REGRESSION_FOLDER`); the PDFs the other tests read and the diagnostics stay in `tests/data` | the smallest change that makes every reference consumer read the new folder; the PDFs are byte copies, so moving the other tests would change nothing but paths (5b's) |
| H2 | The missing folder stops the session at start (`pytest.UsageError`), under the same condition as the download, checking `manifest.json` | one clear message naming the build script instead of 1,021 "missing reference" rows that would suggest `--update-groundtruth`, which would write a partial folder; the build writes the manifest last, so a crashed build counts as missing |
| H3 | The rule is one helper, `must_write_reference`, used by both writers; under `--update-groundtruth` the writer writes and does not compare, as before | one rule, testable without the corpus; the bite proves the test sees the old rule |
| H4 | Results tables: in the writer test a cell-kind failure is a row under its unit (`char`/`word`/`line`, the old mode names), a `tables` failure a row under each unit (the old comparator reported it once per unit, 5a.2 §11); in the legacy tests each failing part is a row with the part as mode (`char_cells`, …, `tables`, or `all` for an exception), where the old test had one `all` row; the first failure is still raised | 5a.1 H8 / 5a.2 §11; the page verdict is unchanged |
| H5 | One `docling_pdf.Parser(threads=4)` for all documents, loaded and unloaded per document (the old test built one legacy parser per document) | the native parser has no per-document configuration; the harness (5a.2) decoded the same way, and its writer-equals-converter result holds for it |
| H6 | The threaded legacy reference test drops `boundary_type=PdfPageBoundaryType.CROP_BOX` (the legacy default) and both legacy reference tests type their pages `Any` | so no reference function names a docling-core type; the decoding is unchanged |
| H7 | The `document_info()` smoke has no reference and no result row: an exception fails the test, as the old outline/XMP smoke did | scoping §2.3 asks for a smoke check only |

## 9. User decisions

- **U1 (new): CI until publication.** The RHEL job in `.github/workflows/checks.yml` (`test_regression_threaded_parse.py`,
  `test_regression_parse.py`) and `regression.yml` (`tests/test_regression_*.py`) download `tests/data` only. With
  this step they stop at session start (no dataset folder) until the dataset is published and the pin moves
  (scoping risk 3, accepted under L142). Options: (a) wait for publication (nothing changes in CI now); (b) add a
  CI step that runs `scripts/tools/build_docling_pdf_dataset.py` after the download until the pin moves (about a
  minute and ~2 GB; a CI change, not briefed, so not made). Nothing was pushed, so nothing runs yet.
- **Q44** (open since 5a.2, at publish time): whether the new dataset also carries the old dataset's other files.
- No other decision. The brief's open items had none: nothing in the reference data needed skipping or adjusting,
  and no test failed on the new path.

## 10. What remains for publication (L142)

1. Q44, then the user creates and publishes the dataset from `.references/docling-pdf-dataset/` (with Q44's extra
   files, a README and a `.gitattributes` that keeps the textline exports out of LFS, `tests/README.md` "Reviewing a
   refresh").
2. The host moves the pin in `tests/constants.py` (`HF_DATASET_REPO_ID`, `HF_DATASET_REVISION`) and points
   `data_utils` back at one downloaded root: `TEST_DATA_GROUNDTRUTH_DIR` and `DATASET_REGRESSION_DIR` under
   `TEST_DATA_DIR`, `ensure_docling_pdf_dataset()` removed, the README's "Reference data" section shortened. 5a counts
   as done only then (L142).
3. Whether the build script then goes (scoping §2.4: it stays until the pin moves).
4. Note: an `--update-groundtruth` run writes into the folder and leaves `manifest.json` stale (its hashes describe
   the build). Publication should start from a fresh build or a regenerated manifest; not changed here.

## 11. Findings (L42)

| # | Finding | Class |
|---|---|---|
| F1 | The four reference tests pass on the converted references with the public parser as the writer's oracle, and the bite shows they compare | evidence |
| F2 | U1: CI cannot run the reference tests until publication | introduced by design (L142, scoping risk 3); a decision, not a bug |
| F3 | `tests/README.md` "Page Selection" still says Q14 is open; L62 (6) closed it (B25). Not changed (not briefed) | pre-existing, docs only |
| F4 | `manifest.json` goes stale after `--update-groundtruth` (§10 item 4) | introduced by the folder layout (5a.2), harmless until publication |

Nothing upstream. No backlog entry (next free stays B53).

## 12. Not run (L40)

Windows VM, RHEL, sanitizers, load loops; the render-mode legacy test's bite (same code block as the bitten
threaded test); `--update-groundtruth` (it would rewrite the references).
