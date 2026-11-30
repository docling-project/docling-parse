# Step 4b fix-up report (L77)

Applies the three fixes of `review/step4b-external-review-validation.md` as recorded in L77; nothing else changed
(L70).

## Commits

| Commit | Subject | Files |
|---|---|---|
| `4c2f7f3` | fix(4b): refuse renderable with all three cell switches off (L77) | `src/capi/docling_pdf.cpp`, `include/docling_pdf.h`, `include/docling_pdf.hpp`, `docs/api/spec.md`, `tests/conformance/slice.tsv` (+13/−9) |
| `ceafc59` | docs(4b): parse-only image samples and page size sentences (L77) | `docs/api/spec.md`, `include/docling_pdf.h`, `rust/docling-pdf/src/page.rs` (+4/−4) |

Both as the configured user with sign-off.

## Changes

1. **Renderable with every cell switch off (finding 1).** `dpdf_run_create` now refuses `renderable` unless
   `keep_shapes`, `keep_bitmaps` and at least one of `keep_char_cells`, `create_word_cells`, `create_line_cells`
   are on (`INVALID_ARGUMENT`, "a renderable request keeps shapes, bitmaps and at least one cell table"). C++,
   Python and Rust go through this one check. Docs: spec §6.1 (`dpdf_request_set_renderable` errors), spec §10
   (`select_error`), the `dpdf_request_set_renderable` comment in `docling_pdf.h`, the `DecodeOptions::renderable`
   comment in `docling_pdf.hpp`. TSV: the `intersects` row with all three switches off now sets `renderable=0`, the
   comment above the 4b.2 rows names the cell switches, and one new row
   `content.pdf select_error keep_char_cells=0 create_word_cells=0 create_line_cells=0 renderable=1 all
   invalid_argument` (215 rows, all four runners).
2. **Parse-only image samples (finding 2).** Spec §6.1: "a parse-only page does not defilter the samples of image
   XObjects (b8); inline images, which come inside the content stream, are still defiltered (B34)". No code change.
3. **Page size (finding 3).** `docling_pdf.h`, spec §7 and `page.rs`: the size is the cell frame's, "the
   `page_boundary` box, the crop box by default, after `/Rotate`".

## Verification (L40)

| Check | Result |
|---|---|
| `cmake --build` `/tmp/step3b1/build-native` and `build-py` | exit 0 |
| ctest `build-native` / `build-py` (at `ceafc59`) | **12/12** / **20/20** |
| `c_consumer` (plain and comma-decimal locale), `sdk_conformance` | **215 rows, 0 failures** each |
| `uv sync --reinstall-package docling-pdf`; freshness (B29) | exit 0; `_native` 00:28:53 and the bundled `libdocling_pdf.dylib` 00:28:35, newer than every tracked file under `src/` and `include/` (newest: `docling_pdf.cpp` 00:22) |
| `uv run --no-sync pytest tests/test_unit_native_conformance.py` | **235 passed** (234 + the new row) |
| `cargo test --locked` in `rust/`, toolchain 1.100.1 (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **18 passed**; conformance "215 rows, 0 failures" |
| Python probe (`slice.pdf` p. 1) | all three off: `InvalidArgumentError`; only words and lines off: renderable, 20,757 dark pixels as before |
| `uv run --no-sync pre-commit run --all-files` | all passed |

**Bite.** With the added `and (keep_char_cells or create_word_cells or create_line_cells)` removed and `c_consumer`
rebuilt: `FAIL line 234 (content.pdf select_error): status ok, expected invalid_argument`, "215 rows, 1 failures".
Restored and rebuilt: 215 rows, 0 failures; the tree matches `4c2f7f3`.

Notes. `cargo +1.100.1` was not on `PATH` (no rustup proxies), so the 1.100.1 toolchain's `bin` was put first on
`PATH`; same toolchain. The Python package was built twice: the first build overlapped the bite edit, so it was
discarded and rebuilt from the committed sources after the bite (the timestamps above are the second build's).
`pre-commit` ran with `--no-sync` so it would not trigger a third rebuild.
