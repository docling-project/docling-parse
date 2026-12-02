# Step 4e fix-up report (L107)

Fixes (1), (2), (3a), (3b) and the spec sentences for (3b) and (4) of `review/step4e-external-review-validation.md`,
as L107 decided ((3b) in the C runner only; (4) no row, B46). Five commits on `main`, as the configured user with
sign-off, not pushed. Scratch files in `/tmp/step4e-fix/`.

## Commits

| Commit | L107 | Files | Change |
|---|---|---|---|
| `2278c76` | (2) | `tests/test_regression_native_parity.py` | restores `dp.PageRequest.all(doc, **options)` (eager) in the 4c.3 render parity test; no hunk left against `e2a6a28` inside that test |
| `d74a9f5` | (3a) | `tests/cpp/test_run_lifecycle.cpp` | `editor_page_after_release`: after the decode, `rotate_page(1, 90)`, `set_page_box(1, "crop", …)`, `draw_text(1, …)`, `remove_page(1)` (when there are 2+ pages), then the release |
| `e3bc319` | (1) | `include/docling_pdf.hpp`, `tests/test_unit_native_editor.py` | `PdfEditor::append` reports its failure through `source.throw_load_error` (as `open`); new `test_append_password_error_says_whether_a_password_was_given` (none → False, `"wrong"` → True) |
| `ec48330` | (3b) | `tests/c/c_consumer.c` | `edit` verb: for an `unchanged` row with pages, a view of page 1 is taken before the edit; `expect_unchanged` fails if `dpdf_page_view_page_no` on it is not `DPDF_OK` |
| `b1347cd` | (3b), (4) | `docs/api/spec.md` §11 | refused edits keep the generation (views stay valid; the C runner checks it); `add_metadata` leaves the keys written before a refused key (B46) |

## What ran

| Check | Result |
|---|---|
| `cmake --build` + `ctest`, `/tmp/step3b1/build-native` (final sources) | build exit 0, **12/12**; C runner 750 rows, 0 failures (also comma-decimal locale); C++ 750 rows + closed, 0 failures |
| `cmake --build` + `ctest`, `/tmp/step3b1/build-py` (final sources) | build exit 0, **20/20** |
| `uv sync --reinstall-package docling-pdf` (6 min; `_native` 14:34 and `libdocling_pdf.dylib` 14:33 newer than the `.hpp` edit 14:27) then `pytest tests/test_unit_native_conformance.py tests/test_unit_native_editor.py` | **786 passed** (784 + the 2 new cases; Python's 750 rows included) |
| `cargo test --locked`, 1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native` | all suites ok (23 tests), conformance **750 rows, 0 failures** |
| `run_lifecycle … 1 editor_page_after_release` under macOS ASan/UBSan (`/tmp/step4e1/san/build.sh`, `-fsanitize=address,undefined -fno-omit-frame-pointer`, `/tmp/step4e-fix/asan`) | **clean**, 0 failures |
| `uv run pre-commit run --files` (the 6 changed files) | all passed |

Not run (L40): the full suite, the corpus, the TSan run, other platforms.

## Bites

| Fix | Bite | Result |
|---|---|---|
| (1) | the new test against the package built before the fix | `[wrong]` fails (`password_supplied` False), `[None]` passes; passes after the fix and reinstall |
| (3a) | the four edits moved before the `page()` loop, `run_lifecycle` rebuilt | **8 failures** "an editor page read after its editor's release"; restored: 0 failures |
| (3b) | `current_generation += 1;` first in `docling_editor::insert_blank_page`'s `stage_edit` lambda, library rebuilt | C runner: **1 failure, row 205** (`pages.pdf edit insert_blank_page 2 0 10`) "a refused edit made a view stale"; the C++ runner (bytes and page count only) passes with the bite, so only the new check sees it. The first-edit reset does not undo it (no `move_page` fallback needed). Restored, rebuilt, 750/0 |
| (2) | none (a revert to the line 4c.3 proved) | mypy clean |
