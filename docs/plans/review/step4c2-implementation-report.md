# Step 4c.2 implementation report: encoded images in the C ABI and the C++ SDK

Base `7e03ee7` (tree clean). Inputs: L79 A2, L80 (b12, b13, the plan text notes), L81, L62 (3)/(4), L70, L60, L63,
L54, L42, L40, L74 (b8), B34, B35; `review/step4c-scoping.md` §3.6–§3.8, §5 and §6 (4c.2 rows), §7 (b) b12/b13, §8;
`review/step4c1-implementation-report.md` (§6's certification reasons); `review/step4b2-implementation-report.md`
(the sanitizer route); plan §4, §5, §8, §9; the spec. Route: macOS arm64, Apple clang, CMake, CPython 3.15
(`.venv`), Homebrew rustup 1.100.1 and 1.75.0. No VM, no container. **MSVC: not verified. Linux: not verified.**

**Verdict: done.** A request's `keep_image_bytes` (default false) keeps the image bytes; a page gives one
`EncodedImage` per `IMAGES` row, its bytes built on the call by the legacy `get_image_as_bytes()` and owned by the
handle, so they outlive the page. Format and colour model are honest native enums. The bytes are those of the legacy
path byte for byte (cross-checked once, §4.2). 15 new TSV rows (280 in all) pass in C and C++; Python and Rust skip
them and stay green. The sanitizer run with memory-error and undefined-behaviour checks is clean, and a borrowing
handle is caught. The closure-audit text for plan §8 item 2 and the L80 plan notes are in. Nothing needs a user
decision.

## 1. Commits

| Commit | Subject |
|---|---|
| `3a282bd` | feat(4c.2): keep_image_bytes and the encoded image handle in the C ABI |
| `cbc17e7` | feat(4c.2): C++ EncodedImage and the encoded image rows in C and C++ |
| `333b380` | docs(4c.2): spec for the encoded images; closure-audit item 2 and the L80 plan notes |
| `3509adc` | test(4c.2): view_after_release reads the images after the table and columns are gone too |
| `aa26378` | chore(4c.2): ruff format of the fixture writer; the RAW shortcut comment names its limit |
| (this report) | docs(4c.2): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. `3a282bd` was checked on its
own (build, `c_consumer` and `sdk_conformance` on the old 265 rows, 0 failures); `cbc17e7` with both runners on
280 rows, the Python conformance file and `cargo test`.

`git diff --numstat 7e03ee7 3509adc`: 12 files, +589/−35 (`src/capi/docling_pdf.cpp` +145/−1,
`include/docling_pdf.h` +37, `include/docling_pdf.hpp` +81, the C and C++ runners +190/−9, `slice.tsv` +22,
fixture writer +36/−3, the Python and Rust skips +7/−2, `spec.md` +51/−12, the plan +20/−8, `images.pdf`
37 → 39 kB).

## 2. What changed

### 2.1 C ABI (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`)

- **`dpdf_request_set_keep_image_bytes(request, keep, err)`** (b12). The C layer sets
  `extract_bitmap_pixels = renderable or keep_image_bytes` (before: `renderable`); the page records the request's
  value, as it does `renderable`.
- **`dpdf_page_encoded_image_count(page, size_t*, err)`** and **`dpdf_page_encoded_image(page, size_t index,
  dpdf_encoded_image_t**, err)`** (b13): one image per `IMAGES` row, in its order, invisible placements included.
  Both are `MISSING_CONTENT` without `keep_image_bytes` (also on a renderable page) or with `keep_bitmaps` off;
  `index >= count` is `INVALID_ARGUMENT`. Each call builds a new handle: `bytes = item.get_image_as_bytes()` (a
  copy, or a JPEG encode), so the bytes belong to the handle.
- **`dpdf_encoded_image_info`** (format, colour model, width, height, bits per component, the placement box
  `x0 … y1` of the `IMAGES` row), **`dpdf_encoded_image_bytes`**, `retain`/`release`.
- **Enums** `DPDF_IMAGE_FORMAT_JPEG|JPX|JBIG2|CCITT|RAW` (1–5) and `DPDF_COLOR_MODEL_GRAY|RGB|CMYK|BILEVEL|OTHER`
  (1–5), mapped in the C layer (scoping §4: `page_image.h` is not touched). The format names the branch
  `get_image_as_bytes()` takes: `JPX` for its `jp2`; `JPEG` for a `/DCTDecode` image or a Flate-only image with
  defiltered samples (the re-encode); otherwise `RAW` when QPDF defiltered the samples; otherwise the codec bytes,
  `JBIG2` or `CCITT` by filter. The colour model follows `get_pil_mode()`'s spaces, with `BILEVEL` for an image mask
  and `OTHER` where legacy falls back to `"RGB"` with a warning (`/Indexed`, `/Lab`, `/Separation`, …).
- Exports: 88 → **95** `dpdf_*` symbols (`check_exports` passes).
- Not touched: `page_image.h` (`get_image_as_bytes`, `get_image_format`, `get_pil_mode`), the decoders, the
  engines, the renderer, `native_memory.h`, `release_native_memory_every_n_pages`, `do_thread_safe`, `app/`,
  `docling_pdf/`.

### 2.2 C++ SDK (`include/docling_pdf.hpp`)

`enum class ImageFormat`, `enum class ColorModel`; `class EncodedImage` (an `EncodedImageHandle`: copy = retain)
with `format()`, `color_model()`, `width()`, `height()`, `bits_per_component()`, `Rect box()` and
`Column<std::uint8_t> bytes()`, the owning view `Image::pixels()` already uses, so L54's rule holds unchanged
(`image.bytes().as_span()` on a temporary does not compile; a kept column retains the handle).
`Page::encoded_images()` (through the C count, so it is `MissingContentError` also on a page without images) and
`Page::encoded_image(i)`; `DecodeOptions::keep_image_bytes`.

### 2.3 Tests

- **`images.pdf` page 2** (`make_fixtures.py`): a 4 × 2 `/FlateDecode` RGB image, a 2 × 2 `/RunLengthDecode`
  CMYK image, an 8 × 8 `/CCITTFaxDecode` image mask (a valid G4 stream written by hand: eight all-white rows, one
  `V0` bit each, then EOFB, 4 bytes) and a 2 × 2 unfiltered `/Indexed` image. Page 1 is unchanged (its JPEG
  object is byte-identical to 4c.1's; the 4c.1 rows pass). JBIG2 is not in the TSV (no encoder in the dev tooling;
  its mapping is the same filter test as CCITT's); the corpus parity run of 4c.3 covers it.
- **Verb `encoded`** (L63 rule 1): page, `IMAGES` row → format, colour model, width, height, bits per component,
  byte count, the first four bytes in hex; the runners also check that the box is the `IMAGES` row's and the count
  is the `IMAGES` row count (C++: and that `encoded_images()[i]` has the same bytes). The tolerance applies to the
  byte count only; only the Flate re-encode row has one (657 ± 64: its size is the JPEG library's).
- **15 rows**: `missing_content` without the option (default and `=0`) on a renderable page; the passed-through
  JPEG on a renderable and a parse-only page (36744 bytes, the stored stream); Flate → JPEG (`jpeg rgb`); RunLength
  → `raw cmyk` (16 defiltered bytes); `ccitt bilevel` (the codec bytes `ff001001`, also parse-only); `/Indexed` →
  `raw other`; index past the end and a page with no images → `invalid_argument`; `content.pdf`'s visible and its
  clipped-away placement (`raw gray`, 6 bytes); `keep_bitmaps=0` → `missing_content`.
- **`view_after_release`**: its document is now rendered eagerly at scale 1; besides the column and text it takes
  the page's eager image (checked to be the eager buffer), a crop of it and, with `keep_image_bytes=1`, encoded
  image 0, releases page, run, parser and source, reads the column and text, **then also releases the table and its
  columns** (they co-own the page content, D3) and reads the pixels, the crop and the bytes in full. A new row runs
  it on `content.pdf` with `keep_image_bytes=1`; the `slice.pdf` row now covers the eager image and the crop.
- **Python and Rust** skip the verb `encoded` and rows with `keep_image_bytes` until 4c.3/4c.4 (one line each, the
  4c.1 pattern).

### 2.4 Spec and plan

- `docs/api/spec.md`: header; §1.2 (the bytes' owner; an encoded image outlives its page); §1.4 (the call builds
  the bytes every time: a copy or a JPEG encode); §1.8 (`EncodedImage`); §6.1 (`keep_image_bytes` row; the
  not-exposed sample switch); §7 (the two page calls); §8.3; §9 (`EncodedImage` table, the format and colour-model
  tables with what the bytes are, the B35 note); §10 (`images.pdf` page 2, `encoded`, `view_after_release`, the
  Python/Rust skip); §11.
- Plan `standalone-multilanguage-bindings.md` §8: **the closure-audit text for item 2**, certified in place (scoping
  §3.7 with 4c.1 report §6's reasons, re-checked against the unchanged renderer: the CMYK memo, the system-font cache
  and resolver with the B36 caveat, the per-call and per-worker caches, no public `RenderContext`, same-page
  concurrency from 4c.1), plus item (5)'s 4c.2 run and the statement that the parser-path audit is complete (the
  editor path stays 4e's). Inline amendments: §4 `RenderContext` row and `render(cfg, ctx)` withdrawn (L80), §5
  `render_target_ppu` not a public option (L80), §8's diagram, §9.1 `render_with_context`/`render_ctx` withdrawn and
  the encoded-image calls (L80), §14 4c exit wording (L80), §16 O10 to 5b (L80), §4 `EncodedImage` row says what A2
  decided (L79).

## 3. Design choices and deviations

| # | Brief / scoping | Done | Why |
|---|---|---|---|
| D1 | scoping §3.6: the count is the `IMAGES` table's `row_count` | an extra `dpdf_page_encoded_image_count` (it is that row count) | without it, a page with no placements decoded without `keep_image_bytes` would give an empty list instead of `MISSING_CONTENT` in C++, Python and Rust (b12: "else `MISSING_CONTENT`"), and every binding would open a table to count. One C function |
| D2 | brief's field list (format, colour model, size, box, bytes) | also `bits_per_component` | scoping §1.2, §3.6 and §5's `encoded` verb list it; `RAW` bytes cannot be read without it (1-bit gray and 8-bit gray share `GRAY`) |
| D3 | — | `view_after_release` reads the images after the table and its columns are released too | the table co-owns the page storage, so an encoded image that borrowed from the stored stream would read valid memory while it lives: the sanitizer bite (§4.3) passed undetected until this order was added (`3509adc`) |
| D4 | — | the format follows `get_image_as_bytes()`'s branch, not only the filter list | the two agree on every ordinary image; they differ where the bytes are not what the filter says (a Flate + CCITT chain, which legacy calls `jpeg` and hands on as CCITT codec bytes, is `CCITT`; a JBIG2 image QPDF did defilter would be `RAW`). One case has no honest enum: the stored stream of an image QPDF failed to defilter and that has no codec filter is labelled `RAW` (a `shortcut:` comment marks it; legacy calls it `jpeg` or `raw`) |
| D5 | scoping §5: a small Flate image and a RunLength image | also a CCITT image mask and an `/Indexed` image | the honest enums are the one change against legacy: CCITT (legacy `raw`) and `OTHER` (legacy `RGB`) each need a row; both are 4-byte streams; the G4 one is valid |
| D6 | — | the colour model of a `JPEG` is the PDF colour space, not the JPEG's components | the bytes are legacy's; a corrected JPEG may change its own components (said in spec §9) |

Deleted: nothing. No deletion proposals.

## 4. Test results (macOS arm64)

| Check | Result | Baseline (4c.1) |
|---|---|---|
| `c_consumer` (build-native) | **280 rows, 0 failures** | 265 |
| `sdk_conformance` (build-native) | **280 rows + closed, 0 failures** | 265 |
| Bite (values): 14 expected values of new rows changed in a scratch copy of the TSV (a status ×4, a width, a byte count ×2, the first bytes, the format `ccitt` → `raw`, the colour model ×4 (`rgb` → `gray`, `cmyk` → `rgb`, `bilevel` → `gray`, `other` → `rgb`), the view text) | caught: **14 failing rows in C, 14 in C++** | — |
| ctest `build-native` (every target rebuilt) | **12/12** | 12/12 |
| ctest `build-py` (every target rebuilt) | **20/20** | 20/20 |
| exports of `build-native/libdocling_pdf.dylib` | **95** `_dpdf_*`, nothing else | 88 |
| `uv sync --reinstall-package docling-pdf` | exit 0. Freshness (B29): `_native` 10:45:51 and the bundled `libdocling_pdf.dylib` 10:45:34, newer than every changed native source (newest `docling_pdf.cpp`, 10:42:19); the library carries the new code (`strings`: "keep_image_bytes = true") | — |
| `pytest tests/test_unit_native_conformance.py` | **235 passed, 65 skipped** (the 50 4c.1 rows and the 15 4c.2 rows) | 235 passed, 50 skipped |
| `cargo +1.100.1 test --locked` in `rust/` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **18 passed, 0 failed**; conformance "280 rows, 65 skipped, 0 failures" | 18 passed; 265 rows, 50 skipped |
| `cargo +1.75.0 test --locked` (MSRV) | **18 passed, 0 failed**; 280 rows, 65 skipped | — |
| `cargo fmt --check`, `cargo clippy --locked --all-targets` (1.100.1) | clean | clean |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) after one ruff-format fix (a blank line in `make_fixtures.py`, `aa26378`; `images_pdf()` still writes the committed file byte for byte) | green |

### 4.2 The bytes against the legacy path (once, not committed)

`/tmp/step4c2/xcheck/`: `dump.c` (the C ABI, `keep_image_bytes`, parse-only and renderable) and `legacy.py` (the
legacy threaded parser with `include_bitmap_bytes=True`, `get_image_as_bytes()` of every placement). Over
`images.pdf` and `content.pdf`, all 7 placements: **the bytes are identical**, and parse-only equals renderable.
Legacy's labels were `jpeg/L`, `jpeg/RGB`, `raw/CMYK`, **`raw/1`** (the CCITT codec bytes) and **`raw/RGB`** (the
`/Indexed` samples); the new enums say `ccitt bilevel` and `raw other`.

### 4.3 Memory errors and undefined behaviour (macOS ASan/UBSan, once) and the bite

Route of 4a.2/4b.2/4c.1 (`/tmp/step4c1-san/build.sh`, copied to `/tmp/step4c2/san/`): `src/capi/docling_pdf.cpp`
compiled into an instrumented `libdocling_pdf.dylib`, the runners linked against it; `-fsanitize=address,undefined
-fno-omit-frame-pointer -g -O1`, `ASAN_OPTIONS=halt_on_error=1:detect_container_overflow=0`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. Bundled static libraries are not instrumented.

| Run | Result |
|---|---|
| `c_consumer` (encoded bytes, the eager image, the crop and the bytes after every other handle is released) | **280 rows, 0 failures, no report** |
| `sdk_conformance` (the same through `EncodedImage::bytes()`, its `as_span()` read after release) | **280 rows + closed, 0 failures, no report** |
| **bite (borrow)**: the handle returns a pointer into the page's stored samples (`decoded_stream_data`) instead of its own copy, for `RAW` images | **caught in both**: rc 134, `heap-use-after-free`, read in the bytes checksum (`c_consumer.c:997`; `test_sdk_conformance.cpp:966`), freed by the last `dpdf_table_release` (`~dpdf_table`, the storage's last owner) |

Before `3509adc` the same bite passed: the retained table kept the storage alive (D3). The bite tree and its build
are in `/tmp/step4c2/san/bite-borrow*` with the logs.

## 5. Not verified

- MSVC, Linux, RHEL (L62 (3)): the new code is portable C++20 and C99; the exports are wildcards.
- JBIG2 bytes and labels on real files, and the 9 % of corpus placements without a usable image (B35): 4c.3's
  corpus parity run compares every `EncodedImage` with `get_image_as_bytes()` and the mapped legacy strings.
- The Flate re-encode's byte count with a system libjpeg (the system-library build): the row allows ± 64 bytes and
  checks the JPEG marker.
- Rust bindgen output: `bindings.rs` lacks the 7 new functions (and 4c.1's 22); 4c.4 regenerates it.
- Python `_native` binds nothing new; 4c.3 adds `keep_image_bytes=` and `EncodedImage` (bytes as a memoryview).
- `run_lifecycle` was not run under the sanitizers (no thread code changed; its TSan run was 4c.1's).
- No same-page concurrency case for `dpdf_page_encoded_image`: it only reads the page (`get_image_as_bytes()` is
  `const`, the JPEG encoder state is local); the TSan certification of 4c.1 did not include it.

## 6. Findings and backlog candidates (L42)

No bug found in existing code; nothing introduced is open. One observation, not a backlog item: the legacy
`get_image_format()` checks `/DCTDecode`, `/JPXDecode`, `/JBIG2Decode` and `/FlateDecode` but not
`/CCITTFaxDecode`, so a `/FlateDecode /CCITTFaxDecode` chain is labelled `jpeg` while its bytes are CCITT codec
bytes (`page_image.h:375-397`). Legacy behaviour, kept byte for byte (L79 A2); the new enum names it `CCITT`
(D4). It is part of B35's population. No backlog candidate (B38 unused). Nothing critical.
