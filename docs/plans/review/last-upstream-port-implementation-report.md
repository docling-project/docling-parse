# Last upstream port: implementation report (L301–L303)

The port of the three docling-parse commits after `a7fab1c` (#516), per `review/last-upstream-port-scoping.md`.
One writing agent, serial commits on `docling-pdf`, macOS arm64, Apple clang, the in-tree `.venv` (CPython 3.15).
Builds, scratch and logs in `/tmp/lastport/`. `upstream/main` is still `d22e071` (7.29.1 bump, nothing to port).

## Commits

| Commit | What | Files |
|---|---|---|
| `8f3ceef` | test(references): pin the docling-parse dataset at `f6556eca` | `tests/constants.py` |
| `3e57a22` | fix(text): join right-to-left runs of mixed Persian and Latin digits (#518) | `src/parse/page_item_sanitators/cells.h`, `tests/test_unit_rtl_line_runs.py` |
| `493f7c2` | fix(geometry): drop shapes entirely outside the page bounds (#519) | `src/parse/page_item_sanitators/page_dimension.h`, `src/parse/page_items/page_shape.h`, `src/parse/page_items/page_shapes.h`, new `tests/test_unit_off_page_shapes.py` |
| `e36b2e8` | test(load): non-ASCII passwords on RC4 and AES-128 (#521) | `tests/test_unit_load_failure_reason.py` |
| the commit with this report | docs | this file |

No Rust, header, binding, `.pyi`, spec or CLI change.

## What each commit changes

### `8f3ceef`: the pin and the reference rebuild

`HF_DATASET_REVISION` goes straight from `1873f15f` to upstream main's `f6556eca7f357ef6057b33732c75287867bb500b`
(L301, no intermediate pin). It lives only in `tests/constants.py`; the build script and `tests/data_utils.py` read
it from there.

The rebuild, as in the previous port:

- Moved aside, not deleted (git-ignored by `.references/*`): `tests/data` at `1873f15f` to
  `.references/tests-data.1873f15f/`, the local dataset to `.references/docling-pdf-dataset.1873f15f/`.
- `tests/data` downloaded fresh at `f6556eca` with `tests/data_utils.ensure_test_data_downloaded()` (8,753 files,
  `.hf_revision` written; upstream's deleted `diff.sh` is gone).
- `DOCLING_PDF_GT_FORMAT=gz uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py`, unchanged:
  **1,076 converted, 0 refused, 0 not at the revision, 7,493 copied, 3 ordered annotation boxes** (the same three,
  Q126), 2.35 GB. The manifest records the build as `dirty` (the pin was not committed yet; committed unchanged).
- Manifest check against the `1873f15f` build: 8,569 files each, none added or removed, **59 differ: exactly the 35
  parse records and the 24 `.line.txt`/`.word.txt` files of the 12 #518 pages** that the scoping lists (§1.1,
  §1.3, §2). No PDF, render, instruction or bitmap file changed. No reference file was edited by hand (L139).

### `3e57a22`: #518

Upstream's four `cells.h` hunks in `collect_line_runs()`, with one change: upstream's new
`const bool near = min_gap <= gap and gap <= max_gap;` and its use keep docling-pdf's name `close_enough` (L294;
`<windows.h>` defines `near`). Applied by rewriting `near` to `close_enough` in upstream's patch; a comparison of
the added and removed lines with upstream's diff differs only in those two lines. `grep -wE 'near|far'` in
`cells.h` finds no name. Upstream's test changes (9 `GLYPHS` codes, the date case, two new tests) apply unchanged:
docling-pdf's `_parse` already returns the native page.

### `493f7c2`: #519

Upstream's hunks in `page_dimension.h`, `page_shapes.h` and `page_shape.h`, byte for byte (the added and removed
lines equal upstream's diff). `page_shapes::erase(first, last)` has one caller, the sanitizer; the other containers'
`erase(itr)` are untouched. The test is upstream's, on `parse_results(…, page_boundary=dp.PageBoundary.crop|media)`
and `page.shapes().x()/.y()` in place of docling-core's `PdfPageBoundaryType` and `shape.points`; expected values
unchanged.

### `e36b2e8`: #521, tests only

docling-pdf already has the fix (L110, scoping §1.2): `dpdf_source_from_file`/`_from_bytes` prepare the password
and its alternatives (`src/capi/pdf_password.h` `input_passwords()`, a rule-for-rule port of upstream's
`_pdf_password.input_passwords`), and every opener tries them in order (the parser's load in
`src/engine/docling_threaded_base.h`, `dpdf_page_count`, the editor's open in `src/engine/docling_editor.h`, an
edit's `source_arg()`). Ported into `tests/test_unit_load_failure_reason.py`: `_encrypted_pdf(…, algorithm)`, the
`"wröng"` wrong password, `test_non_ascii_password_loads` over RC4-128, AES-128 and AES-256, and the damaged
document with `"pässwörd"` (+5 tests). docling-pdf's wording assertion (`"invalid password"`, L173 D4) and its
category check stay; upstream's `"incorrect"` is not taken (B128 stays out, L303). **These tests pass on the old
binary too**: they are regression guards, not proofs of a fix.

## Checkpoint tests (per commit, L301: no regression per commit)

| Commit | Check | Old binary (in-tree build of the CLI step) | New build |
|---|---|---|---|
| `8f3ceef` | manifest counts and the 59 changed files | — | as above |
| `3e57a22` | `test_unit_rtl_line_runs.py` | 2 failed (the date case, the overlaid space), 6 passed; the calendar case passes before too, as the scoping found | 8 passed |
| `3e57a22` | the text-cell neighbours of the CLI gate's list without the corpus module (`_actual_text`, `_invisible_text_cells`, `_rotated_cell_contraction`, `_rtl_digits`, `_rtl_line_runs`, `_rtl_logical_order`, `_zero_width_glyphs`, `_zero_width_non_joiner`) | — | 47 passed; `test_regression_cell_contraction` ran in the suite |
| `493f7c2` | `test_unit_off_page_shapes.py` | 2 failed (5 shapes kept on the crop box, the line above the media box kept) | 2 passed |
| `493f7c2` | with `_off_page_content`, `_shape_boundary_origin`, `_shape_queries_page_frame`, `_rtl_line_runs` | — | 19 passed |
| `e36b2e8` | `test_unit_load_failure_reason.py` | 11 passed | 11 passed |
| each | `pre-commit run --files` on its files | — | clean, no file changed |

Builds: `/tmp/lastport/dev` (Python ON, C API, threaded tests; fresh, then incremental for #519), no warning from
`src/` (only the linker's `-single_module is obsolete` from a dependency's configure step). Python tests ran on a
package copy (`PYTHONPATH=/tmp/lastport/pkg --import-mode=append`, the previous port's `pkg.sh`).

## Gate

Once, over all three code commits (`e36b2e8`; L301), on fresh Release builds of that code:
`/tmp/lastport/native` (C API, threaded tests, no Python) and `/tmp/lastport/gate` (the same with Python ON), both
configured and built from empty folders. For the suite the gate build's `_native`, `libdocling_pdf.dylib` and
`docling-pdf` were copied into the in-tree `docling_pdf/` (run path set to `@loader_path`, ad-hoc signed), so the
suite ran in the same layout as the baseline; the originals were restored afterwards and checked by SHA-256.

| Check | Result | Baseline (CLI step's gate and fix-ups) |
|---|---|---|
| `UV_NO_SYNC=1 DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources DOCLING_PDF_CLI=<repo>/docling_pdf/docling-pdf uv run --no-sync pytest tests -p no:cacheprovider -q -rfEs` | **3,087 passed / 2 failed / 30 skipped**, 9 min 55 s | 3,077 / 2 / 30 (3,075 at the gate plus the 2 CLI tests of the review fix-ups); +10 = #518 +3, #519 +2, #521 +5 |
| the 2 failures | the known launcher-cache tests in `test_unit_performance_report.py` (`[compatible-…]`, `[after-sync-…]`), pre-existing (environment) | the same |
| the 30 skips | the baseline's: 26 C/C++-only conformance rows, the opt-in editor parity run, the Arabic fallback face, `setfacl`, `/proc` VmRSS | the same |
| **regression on the new references** (`test_regression_parse.py` 9, `test_regression_threaded_render.py` 4, in the suite) | **13 passed, 0 differences** | 13 passed, 0 differences |
| CLI modules (in the suite) | `test_unit_cli.py` 176 passed, `test_unit_cli_entry_point.py` 1 passed | 177 |
| ctest `-j1 -V`, `/tmp/lastport/native` | **19/19** (with `page_finalization` on the new `tests/data`, `cli_install`, `cli_installed_text`) | 19/19 |
| ctest `-j1 -V`, `/tmp/lastport/gate` (Python ON) | **17/17** | 17/17 |
| C runner / comma-locale C runner / C++ runner (in ctest, both builds) | **1,289 rows, 0 failures** each (C++ "+ closed") | 1,289, 0 |
| `UV_NO_SYNC=1 uv run pre-commit run --all-files` | all hooks pass, no file changed (run with this report in the tree) | pass |
| `include/`, `rust/` | unchanged since the CLI step (`git diff 39ea970 HEAD -- include rust` empty), so the `DPDF_API` count is the baseline's | 207 + 1 private |
| `cargo test`, bindgen drift, route matrix | **not run**: no Rust, header, binding or render change | — |
| Windows, RHEL | not run (L293, L62) | — |

**Output against upstream main:** both output changes (#518: words and lines on 12 pages; #519: the shapes table
on 23 pages) equal upstream main's new references exactly (the regression passes on every page of the 35 changed
records, all inside the page selection: the manifest's `references_outside_page_selection` is empty). Under Q130
(L276) they are accepted. **No page differs from upstream main**, so nothing goes to the owner.

## Left open

- **The in-tree `docling_pdf/` still holds the pre-port build** of the CLI step (restored after the suite, per the
  brief). Rebuild it when wanted: `BUILD_THREADS=10 UV_NO_SYNC=1 uv run python local_build.py`.
- **Old local data kept, git-ignored, can be deleted when the review is done:** `.references/tests-data.1873f15f/`,
  `.references/docling-pdf-dataset.1873f15f/`, and from the previous port `.references/tests-data.7f1cfbf1/`,
  `.references/docling-pdf-dataset.7f1cfbf1/`, `.references/docling-pdf-dataset.1873f15f-unordered/`.
- **Windows:** the ported code was not built with MSVC (L293). `cells.h` keeps `close_enough`; #519 adds no name
  that `<windows.h>` defines.
- **B128** (the wrong-password message) stays for the packaging step (L303); the ported #521 tests assert only
  `"invalid password"` and `password_supplied`, so they hold when it is fixed.
- The external review (Codex, read-only) per the scoping's §5 list.

## Backlog candidates (L42)

None found. The port introduced no failure, and the gate needed no fix.

## How to rebuild

1. `tests/constants.py` at `f6556eca`; move any older `tests/data` and `.references/docling-pdf-dataset/` aside.
2. `uv run --no-sync python -c "from tests.data_utils import ensure_test_data_downloaded as e; e()"`.
3. `DOCLING_PDF_GT_FORMAT=gz uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py`; expect 1,076
   converted, 0 refused, 0 not at the revision, 7,493 copied, 3 ordered boxes.
4. Builds: `cmake <repo> -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_C_API=ON -DDOCLING_PDF_BUILD_THREADED_TESTS=ON
   -DDOCLING_PDF_BUILD_PYTHON=OFF` (native) or `…=ON -DPython_EXECUTABLE=<repo>/.venv/bin/python
   -Dnanobind_DIR=<repo>/.venv/lib/python3.15/site-packages/nanobind/cmake` (Python), then `make -j8`; `ctest -j1`.
