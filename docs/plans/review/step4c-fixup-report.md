# Step 4c fix-up: implementation report

**Verdict: done.** The three items of L85 are applied, and nothing else changed (L70). Base `8e6e206` (L85).
macOS only. No containers, no VM.

## 1. Commits

| Commit | Subject |
|---|---|
| `0ef7abf` | fix(4c): the render setters check the stored float (L85 (1)) |
| `d82ac44` | docs(4c): spec 1.7 states the default rounding-mode assumption (L85 (2), B38) |
| `a8ac8eb` | test(4c): run_lifecycle builds one page's encoded images from four threads (L85 (3)) |
| this file | docs(4c): fix-up report |

All are authored and signed off by the configured git user.

## 2. Changes

- **(1) `src/capi/docling_pdf.cpp`.** Three sites now convert first and check the float:
  - `dpdf_render_config_set_scale` and `dpdf_page_render` refuse the value unless `isfinite(s) and s > 0.0f`;
  - `dpdf_render_config_set_min_stroke_width` refuses it unless `isfinite(w) and w >= 0.0f`.

  Each comment line says why ("the renderer keeps a float"). The messages now end in "as a 32-bit float".
  `font_similarity_cutoff` is unchanged, since it is range-checked in `[0, 1]`.
  - Spec §7: the `scale` and `min_stroke_width` cells say "as a 32-bit float".
  - `tests/conformance/slice.tsv:263`: `slice.pdf render 1 - min_stroke_width=1e300 invalid_argument`.
  - The C header comments (`include/docling_pdf.h:260,282`, "finite and > 0", "finite, >= 0") were left as they
    are, because they are outside L85's list.
- **(2) Spec §1.7.** One sentence, placed after the locale sentence: calls assume the default rounding mode
  (round to nearest) on the calling thread, and under another mode render sizes and pixels can differ (B38).
  There is no code change.
- **(3) `tests/cpp/test_run_lifecycle.cpp`, `same_page_concurrency`.**
  - The decode now sets `keep_image_bytes = true`.
  - The shared pages are `images.pdf` pages 1 and 2 plus `content.pdf` page 1 (`expect(shared.size() == 3)`).
    Page 1 is the JPEG pass-through. Page 2 has the Flate image encoded to JPEG, plus RAW CMYK, CCITT and
    `/Indexed`.
  - Each of the four threads also hashes the bytes of every `page.encoded_images()` entry into its sum.
  - The file and case comments name the encoded images (L85).

## 3. Results (L40)

| Check | Result |
|---|---|
| `cmake --build` `/tmp/step3b1/build-native` and `/tmp/step3b1/build-py` | exit 0 |
| ctest `build-native` / `build-py` | **12/12** / **20/20** |
| `c_consumer` / `sdk_conformance` | **281 rows, 0 failures** / **281 rows + closed, 0 failures** (280 before, +1 row) |
| `uv sync --reinstall-package docling-pdf` | exit 0 (6 min 02 s). Freshness (B29): `_native` 15:04:12, bundled `libdocling_pdf.dylib` 15:03:53; newest source `src/capi/docling_pdf.cpp` 14:52:17; `find src app include -newer _native…so` finds nothing |
| `uv run --no-sync pytest tests/test_unit_native_conformance.py` | **302 passed** (301 at 4c.3, +1 row) |
| `cargo test --locked` in `rust/`, toolchain 1.100.1 (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **18 passed**: conformance "**281 rows, 0 failures**", threads 4, log_callback 1, sys 2, doctests 10 |
| `run_lifecycle` with macOS TSan, 200 iterations (instrumented library from the current source, `/tmp/step4c4-san/build.sh`) | **clean**: "200 iterations, 0 failures", no report (108 s) |
| `uv run --no-sync pre-commit run --all-files` | exit 0, tree clean |
| setter probe (`/tmp/step4c-validate/probe.c`) | scale 1e-50 and 1e300 and `min_stroke_width` 1e300 are now refused **at the setter** with `INVALID_ARGUMENT`; 1e-40, 1e30 and the defaults are still taken |

## 4. Bites

| Bite | Result |
|---|---|
| The `min_stroke_width` check reverted to the old double check, library rebuilt | `c_consumer` and `sdk_conformance` both fail: "FAIL line 263 (slice.pdf render): status ok, expected invalid_argument", 1 failure each. With the fix restored and rebuilt: 0 failures |
| `static int bite_counter` shared by concurrent encoded-image builds (the 4c.4 bite, re-applied to the current source in `/tmp/step4c-fixup-san/bite-src`), TSan, 2 iterations | **caught**: "data race docling_pdf.cpp:1620 in dpdf_page_encoded_image", abort |
| The same bite against the test *before* this fix-up (from the validation) | not caught ("2 iterations, 0 failures"), so the new code is what catches it |

The TSV bite ran in C and C++ only. Python and Rust pass the double unchanged to the same C setter
(`native.cpp:830` through the C++ SDK, `page.rs:783`), and the row passes in both with the fix.

## 5. Not done or not verified

- Not run: the whole `pytest tests` suite, Rust 1.75.0, fmt and clippy. No Rust, Python-binding or stub source
  changed; pre-commit covers the formatters.
- Not verified: MSVC, Linux, CI.
- Logs: `/tmp/step4c-validate/` (builds, probe, cargo, pre-commit) and `/tmp/step4c-fixup-san/` (TSan builds
  and runs).
