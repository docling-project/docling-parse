# Step 5a.2 implementation report: equivalence run and conversion

Inputs: `LEDGER.md` L136–L149 (L139 the user's fidelity directive; L143 the host tightenings), L40, L42, L60,
L70, L38; `review/step5a-scoping.md` §1.2, §2.4, §2.5, §2.9, §4, §5, risks 1–3; `review/step5a1-implementation-report.md`
§3, §5, §7, §8.

## 1. Verdict

**No difference.** On all 1,021 selected pages of the 466 regression documents, decoded as the parse regression
decodes them (`keep_glyphs=True`, the crop box):

- today's verdict, the native verdict and the legacy verdict agree on every table and every page;
- the native writer's record equals the converted old writer's output on every page, as JSON text;
- the native textline exports equal docling-core's byte for byte, 3,063 of 3,063.

All 912 perturbation cases agree, among the three verdicts and with the expected outcome. The converter converted
all 1,021 parse reference files and refused none. Every copied file matches its source by hash, and every source file
matches the pinned revision. Nothing needs to go to the user as a difference. Scoping risk 1 (native and legacy
differ under `keep_glyphs=True`) did not happen on the corpus.

Nothing under `src/`, `include/`, `rust/`, `docling_pdf/`, `tests/c`, `tests/cpp`, `tests/conformance`,
`pyproject.toml`, `CHANGELOG.md` or `docs/plans/LEDGER.md` was touched. The old truth files, the old comparator, the
existing tests, the page selection, the render truth and the dataset pin are unchanged. No test was switched over and
nothing was deleted.

## 2. Commits (`5275526..` this report; all as the configured user, with sign-off)

| Commit | What | Run |
|---|---|---|
| `5275526` | `export_textlines` and the record file name (`RECORD_SUFFIX`, `TEXTLINE_SEPARATOR`) in `tests/groundtruth_page.py`; a synthetic exact-string test, and the fixture test now compares the textlines with docling-core's on the legacy page | `test_unit_groundtruth_page.py` 88 passed. Bite: `{font_key:>9}` makes 3 tests fail |
| `751f9ff` | `scripts/tools/build_docling_pdf_dataset.py`: the conversion and copy into the local dataset folder, plus the manifest | the build, once (§5) |
| `0b45f77` | `tests/test_regression_groundtruth_equivalence.py`: the opt-in harness, items 1–4 | trial run on 8 documents |
| `590f9fa` | the same: `partial` instead of default-argument lambdas. `0b45f77` was committed with a mypy error, because the commit ran despite the failed hook | pre-commit on the file |
| `f869b99` | the same: item 5, the perturbations and the qpdf 11 case | the sample, once (§4). Bite (below) |
| this report | `docs/plans/review/step5a2-implementation-report.md` | — |

Diff `d96c2fd..f869b99`: 4 files, +903/−2.

## 3. The equivalence run (items 1–4)

**Command** (run in the background and waited on by its PID, alone except for the first ~4 minutes, when the
perturbation test and its bite ran next to it):

```sh
DOCLING_PDF_TEST_GT_EQUIVALENCE=1 DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources \
  /usr/bin/time -l uv run --no-sync pytest -q -s -p no:cacheprovider \
  tests/test_regression_groundtruth_equivalence.py -k corpus
```

**Runtime 701 s. Peak resident memory 2.29 GB** (one document at a time; a document's legacy pages are built one
by one and dropped). Exit 0. `DOCLING_PDF_TEST_GT_DATASET` picks the folder; the default is
`.references/docling-pdf-dataset`.

How it works, per document:

- One legacy `DoclingThreadedPdfParser` with the regression's config (4 threads, crop box,
  `DecodeConfig(keep_glyphs=True, keep_qpdf_warnings=False, do_sanitization=True)`), loaded with the regression's
  page list.
- The native `Parser` with `PageRequest.pages/all(…, keep_glyphs=True)` (default crop boundary). The native
  sanitisation and qpdf-warning behaviour match those legacy defaults.
- The page list is computed as `test_reference_documents_from_filenames` computes it.

Per page:

1. today's verdict: `test_regression_parse.py`'s own functions (`verify_bitmap_resources`, `verify_cells` ×3,
   `verify_shapes`, `verify_widgets`, `verify_hyperlinks` with `_expected_qpdf11_hyperlinks`), on
   `load_segmented_page(old truth)` against the legacy page, table by table. Also the textline count check of the
   old test;
2. and 3. the new comparator's per-table functions, on `load_page_record(converted file in the dataset folder)`.
   The harness reads the files the build wrote, not an in-memory conversion. They run against
   `record_from_page(native page)` and against `record_from_legacy_page(legacy page)`;
4. page by page: `verify_SegmentedPdfPage(cell_unit=…)` ×3 against `verify_page`'s parts, mapped back to the cell
   kinds (a `"tables"` failure fails all three, as the old test reports it);
5. writer equals converter: `write_page_record`'s content for the native record (rounded, uri normalised) is compared
   as `json.dumps(sort_keys=True)` text with `convert_page` of `save_as_json_rounded`'s content for the legacy
   page (`_round_floats(export_to_dict())`, through JSON). The textlines: `export_textlines(native record)` against
   docling-core's `export_to_textlines(add_fontkey=True, add_fontname=False, add_location=True,
   add_text_direction=False)` of the legacy page, joined.

| Count | Value |
|---|---|
| documents | 466 (none fails to load) |
| pages | 1,021 (none fails to decode on either side; none without old truth; no requested page missing) |
| tables compared, native / legacy | 7,147 / 7,147 (7 per page) |
| textline count verdicts compared | 3,063 |
| tables failing today | 0 |
| disagreements, items 1–3 (table or page) | **0** |
| writer equals converter | **1,021 / 1,021** |
| native textline exports equal docling-core's | **3,063 / 3,063** |
| … and equal the stored `.txt` file too (information, not compared by any test) | 3,063 / 3,063 |
| old `verify_cells` returned `False` (scoping F2) | 0 |

The comparison as JSON text is stricter than value equality. It would also show `-0.0` against `0.0`, `1` against
`1.0`, or NaN against `null`. None occurred.

## 4. Perturbations (item 5)

`test_perturbations_agree` runs on 19 pages of 19 documents (`SAMPLE`, picked from a survey of the converted
records). Together they reach every mutated field:

- widgets with text, flags and widget cells;
- links with and without a uri;
- dashed shapes and images;
- `annots_01.pdf`, for the qpdf 11 case.

For each table present on the page, the middle row is mutated, one mutation at a time, in the old truth dict. The
result is loaded (a) with `SegmentedPdfPage.model_validate_json` for today's comparator against the legacy page, and
(b) through `convert_page` for the new comparator against both the native and the legacy-adapter record.

A case passes only if all three failing-table sets are equal, and equal to the expected set: the mutated table, or
none for the 0.99 eps and whitespace-only cases. The mutations keep the old file's own invariants (`orig` follows
`text`; `index` is renumbered after a drop; both corners of an axis-box edge move together). Otherwise the converter
refuses the file, rightly, and the case would test that refusal rather than the comparator. The unit tests'
`REFUSALS` table covers the refusals.

| Table (pages) | Mutations (each: pages agreeing / pages) |
|---|---|
| none (19) | unchanged 19/19 |
| `char_cells`, `word_cells`, `line_cells` (18 each) | row dropped; `r_x0` +0.99 eps (pass) and +1.01 eps; `r_y2` −1.01 eps; text changed; whitespace only (pass); `font_key`; `font_name`; `widget`: each 18/18 per kind |
| `shapes` (16) | row dropped; last point x +0.99 / +1.01 eps; `line_width`, `miter_limit`, `dash_phase`, `flatness` +0.99 (pass) / +1.01 eps; `line_cap`; `line_join`; `has_graphics_state`; a dash added; `rgb_filling` g; `rgb_stroking` r: each 16/16 |
| `images` (13) | row dropped; x0 +0.99 / +1.01 eps; y1 −1.01 eps: each 13/13 |
| `widgets` (6) | row dropped; x0 +0.99 / +1.01; y1 −1.01; `widget_text`, `widget_description`, `widget_field_name`, `widget_appearance_state`, `widget_field_flags`: each 6/6 |
| `hyperlinks` (5) | row dropped; x0 +0.99 / +1.01; y1 −1.01; uri changed: each 5/5 |
| qpdf 11 (`annots_01.pdf` p1) | `DOCLING_PDF_TEST_SYSTEM_QPDF=11` plus the extra link `https://riverpublishers.com` (pass); `=11` plus a wrong extra uri (fail); `=11` with no extra link (fail, the rule is strict); unset plus the extra link (fail): each 1/1 |

**912 cases, 912 agree**: 67 mutation kinds, 3 verdicts each. Runtime 116 s.

**Bite:** with `field_flags` temporarily taken out of the new `verify_widgets`, the test fails with
`widget_field_flags: today ['widgets'], native [], legacy []` on every widget page. The module was restored, with
no diff.

## 5. Conversion and the local dataset folder (L143 (1), (4))

**Command** (61 s, peak 0.83 GB, exit 0):

```sh
uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py   # --target .references/docling-pdf-dataset
```

**Location:** `.references/docling-pdf-dataset/`, which is git-ignored by `.references/*` (`git check-ignore`
confirms it). It mirrors `tests/data`'s layout:

```text
.references/docling-pdf-dataset/
  manifest.json                                        # 3 MB
  regression/<doc>.pdf                                 # 466, copies
  groundtruth/parser/<doc>.page_no_<n>.page.json.gz    # 1,021, converted
  groundtruth/parser/<doc>.page_no_<n>.py.json.{char,word,line}.txt   # 3,063, copies
  groundtruth/render/{pages,instructions,bitmaps,bitmap_data}/…       # 1,021 + 1,021 + 1,021 + 498, copies
```

| Family | Files | Bytes |
|---|---|---|
| converted parse references | 1,021 (0 refused) | 72,446,062 (the old `.py.json.gz`: 413,425,130; 17.5 %) |
| PDFs | 466 | 446,494,941 |
| textline exports | 3,063 | 296,847,917 |
| render `pages` / `instructions` / `bitmaps` / `bitmap_data` | 1,021 / 1,021 / 1,021 / 498 | 549,757,347 / 90,838,432 / 608,767 / 615,421,824 |
| **total** (8,111 files plus the manifest) | | **2,072,415,290** (1.9 GiB on disk). Free disk afterwards: 79 GB |

Each copy is checked twice:

- its SHA-256 equals the source file's SHA-256;
- every source file (copied or converted) is the pinned revision `7f1cfbf1…`'s, checked through the Hugging Face
  download metadata. That metadata holds the commit, then the LFS SHA-256 or the git blob SHA-1.

0 files are not at the revision.

`manifest.json` holds:

- the source dataset and revision;
- the builder's commit (`751f9ff`, clean);
- per file: the path, SHA-256, size, the source path and the source SHA-256;
- the refusals (none);
- the `""` mappings;
- the parser files not copied (none);
- the references outside the page selection (none).

**`""` mappings (L143 (3), absent → `""`):**

| Field | Values | Files |
|---|---|---|
| `widgets.text` | 229 | 18 |
| `widgets.description` | 75 | 12 |
| `widgets.appearance_state` | 275 | 19 |
| `hyperlinks.uri` | 437 | 56 |

These equal the 5a.1 survey (report §8 F1).

**Not copied** (not briefed, and no test reads them): the dataset's `README.md`, `.gitattributes`, `.gitignore`,
`diff.sh`, `cases/` (26), `errors/` (4), `forms/` (2), `tools/` (4) and `visualizations/` (145). See U1.

## 6. Differences

None. No disagreement in items 1–4, no refusal and no byte difference. Nothing was introduced and nothing is
pre-existing. No exception-table entry was added. No truth was edited.

## 7. Host decisions (the user may override)

| # | Decision | Reason |
|---|---|---|
| H1 | **File names:** the record is `<doc>.page_no_<n>.page.json` (`.gz` on disk). The textline exports keep `<doc>.page_no_<n>.py.json.{char,word,line}.txt` | `update_regression_dataset.py`'s pattern `(.+\.pdf)\.page_no_(\d+)\..+` accepts it. It differs from `.py.json`, so old and new files can share one tree without colliding (and `load_page_record` refuses any other format anyway). The `.json`/`.json.gz` pair works with `groundtruth_io` as it is (`_pair`, `DOCLING_PDF_GT_FORMAT=plain`). The 5a.1 tests already use this name. The textline exports are byte copies, and scoping §3 keeps their names, so in the new dataset they still say `.py.json`. Renaming them would be a name-only change, left alone |
| H2 | **Folder:** `.references/docling-pdf-dataset/`, laid out like `tests/data` | It is git-ignored. It sits outside `tests/data`, which is the snapshot that `ensure_test_data_downloaded` re-syncs (a forced download would mix the two datasets). It sits next to the managed checkout `update_regression_dataset.py` uses. With the same layout, 5a.3's switch is one root path and publication is a copy of the folder. The name is a working name only (L142) |
| H3 | **The converter is a committed, docling-core-free script** (`scripts/tools/`), not part of the harness | 5a.3 deletes the harness (it imports docling-core), but the folder must stay rebuildable from the pinned revision until the pin moves (scoping §2.4, risk 3) |
| H4 | **Source files are checked against the revision**, not only copied by hash | The manifest states a source revision, and the download metadata proves it for every file at little cost |
| H5 | **The harness reads the converted files from the folder** | Items 2–3 then prove the files on disk, not only the converter |
| H6 | **Perturbations keep the old file's invariants** (`orig`, `index`, axis box) | Otherwise the converter refuses, which `REFUSALS` already tests |

## 8. User decisions needed

- **U1 (at publish time, does not block 5a.3):** should the new dataset also carry the docling-parse dataset's other
  files? These are `README.md`, `.gitattributes` (which, among other things, must keep the textline exports out of
  LFS, `groundtruth_io.py`), `.gitignore`, `diff.sh`, `cases/`, `errors/`, `forms/`, `tools/` and
  `visualizations/`. No test reads `cases/`, `errors/` or `forms/` (grep over `tests/`). If 5a.3 points
  `TEST_DATA_DIR` at the new folder, nothing a test reads is missing, but the dataset's own README and
  `.gitattributes` would have to be written for docling-pdf. Options: (a) only what the tests read (as built);
  (b) also copy the rest byte for byte; (c) a new README/`.gitattributes` of docling-pdf's own, plus (a).

No other decision is open. Q41/L142 (name and location at publish) still stands.

## 9. Findings (L42)

| # | Finding | Class |
|---|---|---|
| F1 | Under `keep_glyphs=True`, native and legacy give identical records on all 1,021 pages (writer equals converter, to the JSON text, after rounding). Scoping risk 1 is closed for the corpus | evidence |
| F2 | The stored textline exports equal a fresh export from the native page byte for byte on all 3,063 files, although today's test compares only their line counts | evidence |
| F3 | `0b45f77` went in with a mypy error, because `git add … ; git commit` ran after the hook failed. It was fixed in `590f9fa` | introduced, fixed |
| F4 | The harness's runtime was measured with the perturbation test running next to it for its first ~4 minutes | measurement note |

Nothing pre-existing and nothing upstream. No backlog entry.

## 10. Verification (L40)

| Command | Result |
|---|---|
| `DOCLING_PDF_RESOURCES=… uv run --no-sync pytest tests/test_unit_groundtruth_page.py` | 88 passed (the seam: the only test besides the harness that imports a changed file) |
| the build (§5) | 1,021 converted, 0 refused, 7,090 copied, 0 not at the revision |
| the corpus harness (§3) | 1 passed, 701 s, peak 2.29 GB |
| the perturbations (§4) | 1 passed, 912/912, 116 s. Bite: fails |
| `pytest tests/test_regression_groundtruth_equivalence.py` without the opt-in | 2 skipped |
| `uv run --no-sync pre-commit run --all-files` | all passed |

Not run (the brief, L40): the full suite (5a.3), the old regressions (they import no changed file), Windows VM,
RHEL, sanitizers, load loops.

## 11. What 5a.3 needs

- The root of the new folder as the tests' data root (`tests/data_utils.py` `TEST_DATA_DIR` or a separate
  constant), until the user publishes and the host pins the revision (L142). A fresh machine needs
  `scripts/tools/build_docling_pdf_dataset.py` run first (risk 3).
- The writer test on the public `Parser`. It writes `write_page_record(<doc>.page_no_<n>.page.json, record_from_page(page))`
  and the three `export_textlines` to `<doc>.page_no_<n>.py.json.<unit>.txt`, through `write_groundtruth_text`.
- The two legacy tests through `record_from_legacy_page`. Map `verify_page`'s parts onto the results table
  (`"tables"` → all three units, as `new_page_parts` does here).
- The textline count check can stay: it compares the stored file's count with `export_textlines`.
- The missing-reference rule (L62 (f)) with its test.
- Deletions: the old comparator, `save_as_json_rounded`, `load_segmented_page`, this harness, and (L139) the two
  docling-core-only checks.
- The `tests/README.md` update, the grep gate, and the full suite plus pre-commit once.
- U1 before publication.
