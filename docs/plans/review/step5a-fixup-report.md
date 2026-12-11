# Step 5a review fix-up (L153): implementation report

Applies the fix-now list of `review/step5a-external-review-validation.md`, as L153 accepted it. Base
`73bb774`. 3 fix commits plus this report, all as the configured user with sign-off. 5 files, +47/−7.
Nothing under `.references/docling-pdf-dataset/` was written; `docs/plans/LEDGER.md` is untouched.

## Commits

| commit | change | tests run first |
|---|---|---|
| `6b01b79` | `tests/test_regression_parse.py`: `len_pred_lines = len(record[kind]["text"])`, one per cell, as the old `len(export_to_textlines(...))` (review F1). No separator test (L153). | `test_reference_documents_from_filenames`: 1 passed (79 s); pre-commit on the file green |
| `ad3a348` | `scripts/tools/build_docling_pdf_dataset.py` returns 1 when `refused` or `not_at_revision` is non-empty, and still writes the manifest with the diagnostics. `tests/data_utils.py` `ensure_docling_pdf_dataset()` refuses a manifest recording either, with a `UsageError` naming the counts and the rebuild. New `test_dataset_built_with_errors_is_refused` in `tests/test_unit_missing_reference.py` (review F2). | `test_unit_missing_reference.py`: 2 passed (one new); the real folder accepted; manual run below; pre-commit on the files green |
| `5cd0e2a` | `tests/README.md`: Q14 "not restored (Q14, closed by L62; B25)"; `--update-groundtruth` "does not update the folder's `manifest.json`, which describes the build"; the session also stops when the manifest records build errors (the script then exits 1). | pre-commit on the file green |

The new unit test uses a temporary folder (`monkeypatch` of `DOCLING_PDF_DATASET_DIR`). It covers a
missing manifest, a manifest with refused files, one with files not at the revision, and a clean one,
which is accepted.

## Manual script run

The source is `/tmp/step5a-validation/src`: `.hf_revision` copied from `tests/data`, one PDF
(`regression/rotated_text_01.pdf`) and an empty `groundtruth/parser/`. Each target is a new, empty
folder under `/tmp/step5a-validation/`.

```bash
uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py \
    --source /tmp/step5a-validation/src --target /tmp/step5a-validation/out
```

- Without the PDF's download metadata: prints `refused 0, not at the revision 1, ...`, **exit 1**. The
  manifest lists `not_at_revision: {"regression/rotated_text_01.pdf": "no download metadata"}`.
- After copying that file's `.cache/huggingface/download/...metadata` from `tests/data`, into a fresh
  target: **exit 0**.

## Full suite and pre-commit

`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest tests`, once, at
`5cd0e2a`: **2,467 passed / 3 failed / 18 skipped of 2,488** in 33 min (the 5a.3 baseline: 2,467 / 2 / 18
of 2,487; the extra test is the new unit test, which passed).

- 2 known failures: `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`
  (two parameters), as in the baseline.
- 1 extra failure, **not from this fix-up**:
  `test_unit_pdf_editor_safety.py::test_editor_construction_and_import_preserve_parser_logging` raised
  `subprocess.TimeoutExpired` (8 s). The test starts a fresh Python that imports `docling_pdf` and the
  legacy parser (docling-core, pydantic, PIL) under the suite's xdist load. Alone it passed 3 of 3 runs,
  in 2.7–4.0 s. No file it touches changed here: its last change is `5ecaf28`, and the fix-up touches
  only the reference path. It is a pre-existing timing margin, not critical (L42). **Proposed backlog
  entry (host):** "B55: `test_editor_construction_and_import_preserve_parser_logging` has an 8 s
  subprocess timeout that a cold import can exceed under the full suite's parallel load (once in the 5a
  fix-up run; 3/3 alone at 2.7–4.0 s). Pre-existing; not critical (L42)."

`uv run --no-sync pre-commit run --all-files`: all hooks passed (ruff format, ruff lint, mypy, uv-lock,
locale-safe numbers).

Not run: the corpus rebuild (the real folder is unchanged), CI, Windows, Linux.
