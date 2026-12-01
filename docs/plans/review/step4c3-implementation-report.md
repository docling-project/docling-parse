# Step 4c.3 implementation report: the Python surface of 4c, and the corpus parity run

Base `d5ffdb4` (tree clean). Inputs: L79–L82 (they override the scoping report where they differ), L62 (3), L70,
L60, L63, L42, L40, L56, L65/L67, L75; `review/step4c-scoping.md` §2, §3, §5 (4c.3 row, the parity run), §6 (4c.3
row), b16, b17; the 4c.1, 4c.2 and 4b.3 implementation reports; `docs/api/spec.md`. Route: macOS arm64, Apple clang,
CPython 3.15 (`.venv`), nanobind 3.1. No VM, no container, no sanitizer run (brief). **MSVC: not verified. Linux: not
verified.**

**Verdict: done.** `docling_pdf._native` binds everything 4c.1 and 4c.2 added: `RenderConfig`, `Page.render` with a
scale or a config, `eager=` and `keep_image_bytes=` on the request factories, `EncodedImage` with its bytes as an
owner-retaining memoryview, and the enums `ImageFormat` and `ColorModel` (`PixelFormat` existed, RGBA8 only, L80).
All 280 TSV rows run in Python, none skipped. The stub is regenerated and has no drift. The corpus parity run
compared **11,576,201,678 values on 1,021 pages of 466 documents with 0 mismatches** (72 s), and three deliberate
bites were each caught. No C, C++ SDK, engine, renderer, legacy-path or Rust change. Nothing needs a user decision.

## 1. Commits (`d5ffdb4..`, this report last)

| Commit | Subject |
|---|---|
| `19b6834` | feat(4c.3): _native binds RenderConfig, render(config), eager render, keep_image_bytes and EncodedImage |
| `3187500` | docs(4c.3): spec Python column for the render config, eager render and encoded images |
| `7159217` | test(4c.3): corpus parity of the eager render, render(2), a crop and the encoded images against the legacy pipeline (opt-in) |
| (this report) | docs(4c.3): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. `19b6834` was checked at its own
commit (the installed module built from it; the conformance file). `git diff --numstat d5ffdb4 7159217`: 6 files,
+753/−84: `src/python/native.cpp` +83/−4, the stub +201/−3, `docling_pdf/__init__.py` +8, `spec.md` +45/−29, the
conformance runner +230/−46, the parity test +186/−2. Nothing changed under `app/`, `docling_pdf/pdf_parser.py`,
`src/engine`, `src/render`, `src/parse`, `src/capi`, `include/` or `rust/`.

## 2. What changed

### 2.1 `_native` (`src/python/native.cpp`)

- **`RenderConfig`**: a value class over `dp::RenderConfig` with exactly L79 A1's options (no
  `glyph_bbox_cache_capacity`). A keyword-only constructor whose defaults come from `dp::RenderConfig{}` (written
  once), and read-write attributes of the same names. One X-macro list of the 19 fields drives the parameters, the
  aggregate initialisation, the keyword arguments and the attributes, so the list is written once. `crop` is a
  property by value (D2). As in C++, the values are checked when the config is used.
- **`Page.render`**: two overloads, `render(scale: float)` (unchanged) and `render(config: RenderConfig)` (D1). The
  config overload copies the page wrapper and the config while it holds the GIL, then releases it around the render.
- **`PageRequest.all/pages/range`** gain keyword-only `keep_image_bytes=False` and `eager: RenderConfig | None =
  None` (the `DecodeOptions` fields of 4c.1/4c.2, appended to the existing macro lists; defaults from
  `dp::DecodeOptions{}`). The config is copied into the request when the factory is called.
- **`EncodedImage`**: properties `format`, `color_model`, `width`, `height`, `bits_per_component`, `box` (`Rect`)
  and `bytes`, a 1-D, contiguous, read-only `memoryview` (`B`) whose owner capsule holds the SDK
  `Column<std::uint8_t>`, which retains the handle (L56's mechanism, the one `column_view` already uses). `close()`,
  `is_closed`, `with`, copies over the same handle, no pickling (`handle_idioms`).
- **`Page.encoded_images() -> list[EncodedImage]`, `Page.encoded_image(index)`**: straight to the SDK; the GIL is kept
  (D3).
- **Enums** `ImageFormat` (`jpeg`, `jpx`, `jbig2`, `ccitt`, `raw`) and `ColorModel` (`gray`, `rgb`, `cmyk`,
  `bilevel`, `other`), the C++ names.

### 2.2 Stub and re-export

`docling_pdf/_native.pyi` regenerated with `python -m nanobind.stubgen -q -m docling_pdf._native -o
docling_pdf/_native.pyi`; regenerating again gives the same file byte for byte. `docling_pdf/__init__.py` adds
`RenderConfig`, `EncodedImage`, `ImageFormat` and `ColorModel` to the lazy re-export; checked: the public `_native`
names equal `_NATIVE_EXPORTS`, and `docling_pdf.RenderConfig is _native.RenderConfig`.

### 2.3 Python conformance runner (`tests/test_unit_native_conformance.py`)

- **The 4c.1 and 4c.2 skips are removed.** Python runs every row; Rust keeps its skip until 4c.4.
- Render options (`RENDER_OPTIONS`, moved up) go to a `RenderConfig` (`_render_config`), not to the request
  (`_options` skips them), as in C and C++; the scale stays positional, `-` = unset.
- `render`/`pixel` take render options and an expected status. `format=2` cannot be expressed in `PixelFormat`: as
  for `log_level 9`, the runner checks the binding refuses it (`TypeError`, D4).
- `eager` and `render_after_eager` (`_render_row`) check what the C++ runner checks: the eager image's size;
  `render(cfg)` twice gives the same buffer (by address); it equals a render of a page without eager render; another
  option renders anew; a crop of the eager image equals the same crop without eager render; `render_page` in
  `TIMINGS` only with eager; the three refusals; and the contract (eager coarse then fine equals eager fine, a
  full-resolution render does not).
- `encoded`: format and colour model names, size, bits per component, byte count within the tolerance, the first four
  bytes in hex, a read-only contiguous `B` view, the count equals the `IMAGES` row count, the box is the row's, and
  `encoded_images()[i]` has the same bytes; status rows through both calls.
- `view_after_release`: the document is rendered eagerly at scale 1 (as in C++); besides the column and text it takes
  the eager image (checked by address), a crop of it and, with `keep_image_bytes=1`, encoded image 0's bytes; then
  closes the table, drops page, run, parser and source, reads the column and text, drops them (they co-own the page
  content, 4c.2 D3) and reads the pixels, the crop and the bytes in full with `tobytes()`.
- The render/pixel/encoded branches moved into `_image_row()` (ruff's C901 limit), as 4b.3 did with
  `_content_row()`; no behaviour change for the old rows.
- **New test `test_image_views_keep_their_owner_alive`** (the existing pattern): `images.pdf` page 2 with
  `keep_image_bytes` and an eager render; the four encoded images' bytes, one `EncodedImage` handle, the eager pixels
  and a crop are kept; every `EncodedImage` taken through the list is closed (its `bytes` then raises `ClosedError`),
  the page is closed and every other holder dropped; the bytes are read with `tobytes()` (first bytes per format:
  JPEG, RunLength CMYK, CCITT, `/Indexed`), then the last handle is dropped and its bytes read again; the eager image
  and the crop are read in full.
- `test_copy_rules` covers `EncodedImage` (copies, no pickling).

### 2.4 Spec (`docs/api/spec.md`)

Header (4c.3); §1.4 (Python follows the same-page rule); §1.9 (names: `keep_image_bytes=`, `eager=`, the enums,
`RenderConfig`, the two `render` overloads; views: `EncodedImage.bytes`; wrappers: `EncodedImage`; GIL: kept for
`encoded_images`/`encoded_image`; the sentence "one page is still used by one thread at a time" replaced by the
lifted rule and its reason); the Python cells of §6.1 (`eager`), §7 (`render(config)`, the encoded-image calls, the
render-config paragraph), §9 (the `EncodedImage` table and the two enum tables); §10 (Python runs every row, the
`format=2` case, the new lifetime test, the 4c parity test); §11 (Python removed).

### 2.5 The parity test (`tests/test_regression_native_parity.py`, still opt-in)

A second test function, `test_native_render_and_images_match_legacy_on_the_corpus`, beside 4b.3's (unchanged). Over
the corpus and `REGRESSION_PAGE_SELECTION`, as 4b.3:

- **Native:** `Parser(threads=4)`, `PageRequest.pages(doc, selection, renderable=True, keep_image_bytes=True,
  eager=RenderConfig(scale=1.0))`.
- **Legacy:** `DoclingThreadedPdfParser` with `render_config` scale 1 (the renderer engine; every other render
  option at its default, which equals the native defaults), default `DecodeConfig` and `ContentConfig`
  (`include_bitmap_bytes` is true by default).
- Per page, exactly, byte for byte and with equal size:
  - the eager image: `render(RenderConfig(scale=1))` against `get_image()`;
  - `render(2.0)` after eager 1 against `get_image(scale=2.0)` (the legacy reduced-resolution re-render; the
    contract on the corpus);
  - a crop (the box `0.13, 0.21, 0.77, 0.64` of the page size, cell frame, default page boundary, so B37 does not
    enter) against `get_image(cropbox=BoundingBox(…, BOTTOMLEFT))`;
  - every `EncodedImage` against the legacy `PdfImage` of its `IMAGES` row: the count, the bytes against
    `get_image_as_bytes()`, width, height and box against `image_width`/`image_height`/`x0…y1`, the format against
    the mapped `get_image_format()` (`jpeg`→JPEG, `jp2`→JPX, `jbig2`→JBIG2, `raw`→RAW) and the colour model against
    the mapped `get_pil_mode()` (`L`, `RGB`, `CMYK`, `1`).
- **Counted, not compared** (L82 D4/D5): a native `CCITT` (legacy `raw`, or `jpeg` behind Flate) and a native `OTHER`
  colour model (legacy falls back to `RGB`). A label pair outside the mapping and these two is a mismatch.
- A call that raises on one side must raise on the other.

## 3. Design choices and deviations

| # | Brief / scoping / spec | Done | Why |
|---|---|---|---|
| D1 | `Page.render(scale_or_config)` | two overloads, `render(scale: float)` and `render(config: RenderConfig)` | one parameter named `scale_or_config` would break existing `render(scale=…)` keyword calls; the stub shows both with `@overload`. Host may prefer one parameter |
| D2 | — | `RenderConfig.crop` is a property **by value** (getter returns a new `Rect`); every other attribute is `def_rw` | nanobind's default for a bound type inside an `std::optional` is a reference into the config: `r = cfg.crop; cfg.crop = None` would leave `r` pointing at a `Rect` whose lifetime ended (introduced by this step's first version, found in review before commit, fixed). `color_widgets` and `scale` are copies anyway. The spec says the attributes are values |
| D3 | "GIL released around rendering as today" | released for `render(config)`; **kept** for `encoded_images()`/`encoded_image()` | 4c.1's TSan certification covers concurrent renders, text, tables and queries on one page, not concurrent encoded-image builds (4c.2 report §5 says it has no case for them). Keeping the GIL claims nothing new. Cost: a Flate image's JPEG re-encode holds the GIL (opt-in, `keep_image_bytes`). Releasing it is a one-line change once a concurrency case exists |
| D4 | the row `render 1 - format=2` → `invalid_argument` | Python checks the binding refuses it (`TypeError`) | `PixelFormat` cannot hold 2 (as 4b.3 D4 for `page_boundary=trim`); written in spec §10 |
| D5 | scoping §5: "`render(2)` after eager 1 against the legacy eager scale 2" | against legacy `get_image(scale=2)` of the eager-1 run | the brief names legacy `get_image`; one legacy run instead of two. The legacy re-render equals legacy eager 2 by the scoping's probe 2, and the C/C++ `render_after_eager` rows prove eager 1 → 2 equals eager 2 on the new path |
| D6 | brief: "extend the parity test" | a second test function in the same file; only it was run (`-k render_and_images`) | the 4b function is unchanged, and none of its code paths changed in 4c.3 (no C, engine or binding change to tables); its 4b.3 numbers stand |
| D7 | — | "same buffer" checks (eager reuse) read the address through NumPy (`pytest.importorskip`) | a read-only memoryview exposes no address; NumPy is installed in the dev environment, and `test_view_after_release` already uses it the same way |

**Same-page concurrency in Python (brief: check and say).** Lifted in spec §1.9. Checked in `native.cpp`: the
binding keeps no state of its own on a `Page` (the `Page` class has no cache; the mutable row-column cache belongs to a
table wrapper and is used only with the GIL held); every call that releases the GIL (`render`, `text`, the two
queries) first copies the page wrapper (a C retain) and, for `render(config)`, the config, under the GIL. So two Python
threads reach exactly the C calls that 4c.1 certified under TSan, and a later change to a `RenderConfig` cannot reach a
render in progress. Not tested from Python separately (§5).

Deleted: nothing. No deletion proposals.

## 4. Test results (macOS arm64)

| Check | Result | Baseline (4c.2) |
|---|---|---|
| `uv sync --reinstall-package docling-pdf` (5 min 47 s), freshness (B29) | exit 0; `_native` 11:10:16 and the bundled `libdocling_pdf.dylib` 11:09:58, newer than `native.cpp` 11:01:56 (no native source changed after); the module has the by-value `crop` (checked by behaviour) | — |
| `pytest tests/test_unit_native_conformance.py` | **301 passed, 0 skipped**: 280 rows and 21 tests | 235 passed, 65 skipped |
| Bite (values): 12 expected values of 4c rows changed in a scratch copy of the TSV (an eager size, an eager refusal, both `render_after_eager` rows, three `encoded` rows (a status, `ccitt`→`raw`, `other`→`rgb`), a crop pixel, a half-to-even crop width, `color_widgets`, a canvas height, the `view_after_release` text); restored after | caught: **12 failing rows in Python** | — |
| Stub regenerated twice | **no drift** (identical) | no drift |
| `ruff format`, `ruff check`, `mypy` (package, the two test files) | clean | — |
| ctest `/tmp/step3b1/build-native` (rebuilt) | **12/12** | 12/12 |
| ctest `/tmp/step3b1/build-py` (rebuilt) | **20/20** | 20/20 |
| `uv run --no-sync pre-commit run --all-files` | **all passed** | green |

### 4.1 The parity run (once, on the corpus)

`DOCLING_PDF_TEST_NATIVE_PARITY=1 uv run --no-sync pytest tests/test_regression_native_parity.py -k
render_and_images -s -q`: **1 passed in 72.86 s** (wall 1 min 14 s). Log: `/tmp/step4c3_parity.log`.

| Measure | Value |
|---|---|
| Documents | 466; 0 fail to load; 0 failed pages on either side |
| Pages compared | 1,021 |
| Image placements compared | 10,156 (every `IMAGES` row, visible or not) |
| Values compared | **11,576,201,678** |
| Mismatches | **0** |

| Comparison | Values |
|---|---|
| `render(2)` after eager 1, bytes | 8,711,027,932 |
| eager image, bytes | 2,178,483,916 |
| crop, bytes | 599,664,908 |
| encoded-image bytes | 86,944,716 |
| encoded width, height, box | 60,936 |
| encoded colour model labels | 9,615 |
| encoded format labels | 7,613 |
| encoded count, page sets | 2,042 |

Format and colour-model pairs (native, legacy):

| Format | Count | | Colour model | Count |
|---|---:|---|---|---:|
| `jpeg` (`jpeg`) | 5,167 | | `rgb` (`RGB`) | 4,712 |
| `ccitt` (`raw`) **counted** | 2,477 | | `bilevel` (`1`) | 4,429 |
| `raw` (`raw`) | 2,412 | | `other` (`RGB`) **counted** | 541 |
| `ccitt` (`jpeg`) **counted** | 66 | | `gray` (`L`) | 330 |
| `jbig2` (`jbig2`) | 23 | | `cmyk` (`CMYK`) | 144 |
| `jpx` (`jp2`) | 11 | | | |

426 placements have no bytes, on both sides (an empty Flate re-encode or no stream data; part of B35). No `RAW`
from an undefiltered stream (4c.2 D4's shortcut) occurs on this corpus. JBIG2 (23 placements) is covered: bytes and
label equal.

**Classification.** No mismatch to classify. The two by-design label differences are counted above: 2,543 CCITT
placements (legacy `raw` 2,477, legacy `jpeg` behind Flate 66) and 541 `OTHER` colour spaces.

**Bites** (`/tmp/step4c3/bite.py`, not committed; monkeypatches of the test on the first 40 documents, with the final
installed module; log `/tmp/step4c3/bites.log`):

| Bite | Result |
|---|---|
| dropped target: the native request loses `eager`, so the page decodes at full resolution | **48 mismatches** (20 eager, 15 crop, 13 `render(2)`) |
| crop rounding: the native crop's left edge moved half a point (half a pixel at scale 1) | **116 mismatches** (crop sizes off by one pixel) |
| label map: legacy `jpeg` mapped to RAW | **184 mismatches** |

## 5. Not verified

- Linux/libstdc++, MSVC, CPython other than 3.15; the stub drift with 3.15 only, as before.
- The split (limited-API) build of `_native`: the new code adds no CPython API call (nanobind objects only).
- Python under a sanitizer (scoping §5): the new views use 3c's owner mechanism; the lifetime claims rest on
  `test_image_views_keep_their_owner_alive` and the `view_after_release` rows, which read with `tobytes()`.
- Same-page concurrency from Python threads: no Python test; the claim rests on 4c.1's TSan certification of the C
  calls and the binding review in §3 (plus the scoping's probe 1, 480 concurrent Python renders, byte-equal).
- Concurrent `encoded_image` calls on one page: not certified anywhere (4c.2 §5); the Python binding keeps the GIL
  (D3).
- The 4b parity function was not rerun (D6); the whole pytest suite and Rust are 4c.4's.

## 6. Backlog candidates (L42; next ID B38)

None. No bug found in existing code; the one introduced issue (D2, a `Rect` view into an `std::optional` that could
outlive its value) was fixed before commit. B38 stays unused. Nothing critical.

## 7. Proposed deletions for user decision

None. Untouched: `DoclingThreadedPdfParser`, the pybind11 module and `pdf_parser.py`;
`release_native_memory_every_n_pages`, `native_memory.h` and `do_thread_safe`; the renderer engine and the
parser/renderer split. No `to_pil()` (O10 is 5b's).
