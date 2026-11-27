# Step 3a fix-up report (L49)

The fix-up applies the two fix-now items from `step3a-external-review-validation.md`. It changes the test only,
not `src/`.

## Commits

| Commit | Change |
|---|---|
| `11357fa` | `tests/cpp/test_page_finalization.cpp` (+24/−3), two changes: **(1)** `take_reference()` dumps every table the decoder holds before `finalize()`: page dimension, char, word and line cells, shapes, images, widgets, hyperlinks, and the text, shape, bitmap and shading instruction counts. After `finalize()` it requires the same dump from the storage. Both routes share `finalize()`, so this one check covers both. **(2)** `engine_route()` keeps the eager `image_data` and `image_shape` and hashes them only after the engine is destroyed. |

## Verification (L40)

| Check | Result |
|---|---|
| `page_finalization`, normal build (`/tmp/step3a3/build-py`, Python on) | passed, 3.9 s |
| `page_finalization`, `build-native` (Python off) | passed, 3.9 s |
| Bite B1: `word_cells` and `line_cells` moves removed from `finalize()` (scratch copy of `src/`) | **fails**, exit 1: "finalize() did not move every table" (before the fix this passed) |
| Bite B2: `page_dimension` move removed | **fails**, exit 1, same message |
| Unchanged `src/` | passes. The experiments were run only on a scratch copy, and the tree's `src/` was never modified |
| ASan/UBSan, arm64 `ubuntu:noble` container, GCC 13.3, the 3a.3 settings (`-fno-sanitize-address-use-after-scope`, `detect_leaks=0:detect_stack_use_after_return=0`, `halt_on_error=1`, the `arm_neon.h` suppression; `docker run --memory 12g --memory-swap 12g`; source from `git archive` plus the changed test) | **all four pages pass on both routes, 19 s, rc=0, no ASan or UBSan report**. `ldd` shows `libasan.so.8` and `libubsan.so.1` |
| `uv run pre-commit run --all-files` | green |

The full pytest suite was not run: the change touches only a C++ test (L49).

Afterwards the container `asan3afix` and the image `docling-pdf-asan:3afix` were removed, and `/tmp/xval3a/` was
deleted.

## Report row 111

`step3a3-implementation-report.md:111` says that the engine route compares the eager image after the engine is
destroyed. The image is now hashed after the engine is destroyed, so the row is accurate and needs no correction.

## Left as decided in L49

Two items are deferred. Finding 3, the native consumption in `run_scaling`, goes to the 5c re-freeze of the spec. The
`checks.yml` runners skipping the test for lack of the corpus goes to Q16. The closure test still covers hyperlinks
only through the table dump, because no slice page has a link annotation; their transfer is guarded by the Python
regression tests.
