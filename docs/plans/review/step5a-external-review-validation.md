# Step 5a external review: validation

Validates `review/step5a-external-review-codex.md` (REQUEST CHANGES, 2 P2) against the code at
`bd42f48` and the ledger (L136–L152, L40, L42). Read-only; scratch under `/tmp/step5a-validation/`.
No corpus or full-suite rerun (L40).

**Result:** both findings hold, both are introduced, both are small. Neither affects the current
dataset folder or the reported 0-difference result. No WRONG finding, and no new exit-blocking
issue in the 5a.3 sample. No user decision.

## Finding 1: the textline count now counts separators, not cells

**Classification: LEGITIMATE-MINOR, introduced (5a.3, `f746e56`).**

Evidence, line for line:

| | old (`f746e56~1:tests/test_regression_parse.py:722-737`) | new (`tests/test_regression_parse.py:136-142`) |
|---|---|---|
| stored count | `len(content.split(SPECIAL_SEPERATOR) if content else [])` | the same |
| predicted count | `len(_lines)`, where `_lines = pred_page.export_to_textlines(...)` is a **list with one entry per cell** (docling-core `export_to_textlines` loops over `iterate_cells(unit)`, with no filtering) | `len(pred_content.split(sep) if pred_content else [])`, where `pred_content` is the **joined string** |

The two agree unless a cell's text contains the literal separator `"\t<|special_separator|>\n"`.
Reproduced on synthetic records with `gp.export_textlines` (`/tmp/step5a-validation/f1.py`):

- one cell `left<sep>right`, identical stored export: old (true, pred) = (2, 1), fails; new = (2, 2), passes;
- the same prediction against a stored `left <|special_separator|> right` (equal under `normalize_text`):
  old (1, 1), passes; new (1, 2), fails;
- 0, 1 and 3 ordinary cells, and one empty-text cell: old, new and the proposed fix agree.

Not reachable in the corpus: no stored textline export has text after a separator on the same line
(`grep -l '<|special_separator|>.'` over the 3,063 exports: none), and 274 exports are empty (0 cells),
where all three forms give 0. So the 5a.2/5a.3 results stand. It still breaks L139's line-for-line port,
and the fix is the exact old meaning.

**Fix (as the review proposes, correct):** `tests/test_regression_parse.py:140-142`

```python
len_pred_lines = len(record[kind]["text"])
```

`record[kind]["text"]` is `cells.text()` of that cell kind (`groundtruth_page.py` `record_from_page`), one
entry per cell, the same count as the old `len(_lines)`. Keep the stored side unchanged.

**Test:** none new. The review's "add one separator-containing case" is over-cautious: the count is
inline in the corpus test, so a unit case would first need a helper extracted for one expression that now
reads exactly as the old one. The fix-up's one full-suite run (L40) covers it.

## Finding 2: a failed build exits 0 and its manifest is accepted

**Classification: LEGITIMATE-MINOR, introduced (script 5a.2 `751f9ff`; acceptance 5a.3 `f746e56`).**

Verified by reading (no rerun needed):

- `scripts/tools/build_docling_pdf_dataset.py:109-113`: a copy whose `source_check` fails is recorded in
  `not_at_revision` and then copied anyway; `:134-140`: the same for a converted file; `:138-140`: a
  refused file is recorded and skipped.
- `:196`, `:202`: `manifest.json` is written and `main()` returns 0 unconditionally. The only signal is the
  printed line `refused N, not at the revision N, ...`.
- `tests/data_utils.py:62-70`: `ensure_docling_pdf_dataset()` checks only `manifest.json`'s existence.

Impact: a refused page is still caught downstream, since its record is missing and the writer test fails
with "missing reference" (`must_write_reference`), and the threaded tests report "missing groundtruth
file". A `not_at_revision` file is not caught anywhere: it lands in the folder and the tests compare
against it, which defeats the H4 source check (5a.2 report §5). The current folder is clean (its manifest:
1,021 converted, 0 refused, 0 not at the revision, built from a clean `751f9ff`). Not exit-blocking. It
is introduced and the fix is a few lines, so it is fixed now (L42 (a)).

**Fix:**

1. `build_docling_pdf_dataset.py:202`: `return 1 if refused or not_at_revision else 0`. Keep writing the
   manifest: it holds the diagnostics.
2. `tests/data_utils.py` `ensure_docling_pdf_dataset()`: after the existence check, refuse a manifest that
   records errors:

   ```python
   manifest = json.loads((DOCLING_PDF_DATASET_DIR / "manifest.json").read_text())
   errors = {k: len(manifest[k]) for k in ("refused", "not_at_revision") if manifest[k]}
   if errors:
       raise pytest.UsageError(
           f"{DOCLING_PDF_DATASET_DIR} was built with errors {errors}; see its manifest.json"
       )
   ```

   The manifest is 3 MB, so this costs one JSON parse per corpus session.

**Tests:**

- a unit test (e.g. in `tests/test_unit_missing_reference.py`, with `monkeypatch.setattr(data_utils,
  "DOCLING_PDF_DATASET_DIR", tmp_path)`): no manifest raises `UsageError`; a manifest with a non-empty
  `not_at_revision` raises; a manifest with both empty returns the folder;
- the script, by hand once (not a permanent test: the script needs 20 GB free, which CI runners may not
  have): a source dir with `.hf_revision` at the pin, one PDF in `regression/` without download metadata
  and an empty `groundtruth/parser/`, so `--source <it> --target <empty dir>` exits 1 with that PDF under
  `not_at_revision`. Record the command and exit code in the fix-up report.

## The review's "passed" claims

A sample of the 5a.3 diff `3ee186c..0d20d13` (all files except the deleted harness), checked against
the old code:

- The legacy threaded parse and render tests: the old `verify_SegmentedPdfPage(true, pred, filename=fname)`
  had `cell_unit=None`, so it checked all three units (`f746e56~1:...:593-601`). `verify_page` checks
  all three too, so neither is stricter or weaker. The removed `boundary_type=CROP_BOX` is
  `ThreadedPdfParserConfig`'s default.
- The writer test: `must_write_reference` replaces `update_groundtruth or not exists`, as L62 (f)
  requires. The textline write and read paths keep their old names (`<doc>.page_no_<n>.py.json.<unit>.txt`).
  Stored-text equality was commented out in the old test, so its absence is not a change.
- `pytest_sessionstart` calls `ensure_docling_pdf_dataset()` only when `_selection_needs_corpus`, so
  unit-only runs are unaffected. CI is Q45, already open.
- Remaining `docling_core` imports in the three test files serve their old-parser tests (L137), as the
  review and L152 say.

Nothing exit-blocking. One diagnostic-only nit, not worth an entry: the threaded tests build
`AssertionError(msg)` without raising it, so `first_failure`'s traceback is `None`. Only the re-raise
location changes.

## Host items (L152)

**(a) `tests/README.md:172-174` calls Q14 open.** True, and **pre-existing**: the sentence dates from
the 1a fix-up (`6b333a4`), and L62 (6) closed Q14 (not restored, B25). 5a.3 rewrote the README around it
but did not introduce it. It is a stale doc sentence, not a bug, so fix it now in the fix-up's README
commit:

> The tool that generated this sample is missing: it was removed upstream in `38bf252`, and its
> `PINNED_PAGES` and `ALWAYS_KEEP_PAGES` lists lived only there. It is not restored (Q14, closed by L62;
> B25 keeps it for after v1).

No test.

**(b) `--update-groundtruth` leaves `manifest.json` stale.** True: the writers rewrite records,
textline exports and render references in the folder, and nothing updates the manifest's `sha256`,
`size` or `kind: converted`/`from`. **Not a problem now.** Nothing reads the hashes (`ensure_*` checks
only existence, and after fix 2 the two error lists). L139 forbids adjusting reference data in 5a, so no
update run belongs before publication. It matters only at publication, when the published manifest must
describe the published files. A rebuild cannot refresh it either, because the script refuses a non-empty
target and a rebuild would undo the updates. Smallest action: one README sentence in the same commit as
(a), at the end of "This flag updates the references under `.references/docling-pdf-dataset/` ...":
"It does not update that folder's `manifest.json`, which describes the build." The real fix goes to the
backlog (B53) as a publish-time check.

## Fix now

1. F1: `tests/test_regression_parse.py:140-142` → `len_pred_lines = len(record[kind]["text"])`. Test: the
   fix-up's full suite.
2. F2: the build script returns 1 on `refused`/`not_at_revision`; `ensure_docling_pdf_dataset()` refuses a
   manifest with either. Test: the unit test above, plus one manual script run (exit 1).
3. README: the Q14 sentence (a) and the manifest sentence (b). No test.

Then the full suite and pre-commit once (L40).

## Backlog

- **B53** (5a review, L152 (b)): `--update-groundtruth` rewrites files under
  `.references/docling-pdf-dataset/` without updating `manifest.json` (hashes, sizes, `converted`
  provenance). Nothing reads them today. At publication (L142, Q44), verify every manifest entry
  against the folder, or regenerate the manifest, before upload. Introduced 5a.3; not critical (L42).
- **B54** (5a review, F1): the textline count splits the *stored* export on
  `"\t<|special_separator|>\n"`, so a cell whose text contains that string would count as two. This is
  pre-existing (the old test did the same); the corpus has none (grep: 0 of 3,063). Not critical (L42).

## User decisions

None.
