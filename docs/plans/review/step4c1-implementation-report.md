# Step 4c.1 implementation report: render config, native crop and eager render in C and C++

Base `6c34b22` (tree clean). Inputs: L79, L80 (they override the scoping report where they differ), L62 (3)/(4),
L70, L60, L63, L54, L42, L40, L68–L78; `review/step4c-scoping.md` §3.1–§3.4, §3.7, §4, §5 (4c.1 row), §6 (4c.1 row),
§7 (b) b2–b10; the 4b.2 and 4b.4 implementation reports; plan §3–§5, §8; the spec. Route: macOS arm64, Apple clang,
CMake, CPython 3.15 (`.venv`), Homebrew rustup 1.100.1. No VM, no container. **MSVC: not verified. Linux: not
verified in 4c.1.**

**Verdict: done.** The C ABI and the C++ SDK render with a `RenderConfig` of exactly L79 A1's options, cut a native
crop, and render a request's pages eagerly in the parser engine's workers, with the decode target derived from the
eager scale. The reduced-resolution contract holds exactly on the new path. Same-page concurrency is certified
under macOS TSan (200 iterations clean; both bites caught), and spec §1.4's one-thread-per-page rule is lifted for
C and C++. 50 new TSV rows (265 in all) pass in C and C++; Python and Rust skip them and stay green. The renderer
engine, the renderer and its caches are not touched. Nothing needs a user decision.

## 1. Commits

| Commit | Subject |
|---|---|
| `1fc9245` | feat(4c.1): render config, native crop and eager render in the C ABI |
| `341a547` | feat(4c.1): C++ RenderConfig and the 4c.1 conformance rows in C and C++ |
| `42af427` | docs(4c.1): spec for the render config, native crop and eager render |
| `b6dd975` | test(4c.1): run_lifecycle uses one page from four threads after four eager-render workers |
| (this report) | docs(4c.1): implementation report; spec: the decode target of an eager render without a scale |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. `1fc9245` was checked on its
own: build, then `c_consumer`, `sdk_conformance`, `check_exports` and `run_lifecycle` on the old 215 rows, 0
failures.

`git diff --numstat 6c34b22 b6dd975`: 15 files, +1221/−55 (`src/capi/docling_pdf.cpp` +276/−18,
`include/docling_pdf.h` +67, `include/docling_pdf.hpp` +69, the three engine headers +51/−1, `spec.md` +70/−17,
the C and C++ runners +466/−15, `run_lifecycle` +64/−2, `slice.tsv` +63, fixture writer +31/−1, the Python and
Rust skips +64/−1, `images.pdf` 37 kB).

## 2. What changed

### 2.1 Engine (scoping §4's three allowed core changes, nothing else)

- `docling_threaded_base.h`: `run_request` gains `std::shared_ptr<const pdflib::render_config> eager` (null = none);
  every existing brace initialisation (`scheduled_run`, the C layer) still compiles and leaves it null.
- `docling_threaded_results.h`: `page_decode_result` gains `eager_image` / `eager_shape`. Not named `image_data`
  (as `page_render_result`): `app/run_scaling.cpp:843` tells render results apart by `requires { task.image_data; }`,
  and the legacy file is not edited (D1).
- `docling_threaded_parser.h`: after `finalize()`, when the request has an eager config, the worker renders the
  **finished storage's** instructions (the path every later `render(cfg)` takes), stores the canvas in the result,
  merges the renderer's timings into the storage's and adds `render_page`, exactly as the renderer engine does
  (b6). Caches as the renderer engine (b5): the process resolver (`nullptr` → `default_resolver()`), one
  engine-level `blend2d_embedded_font_cache`, and per-worker FreeType, glyph-box and canvas caches, created on the
  worker's first eager render (D2). The block is 27 lines; a page without an eager config takes no new path.
- Not touched: `docling_threaded_renderer.h`, `blend2d_renderer.h` and its caches, the redecoder,
  `native_memory.h`, `release_native_memory_every_n_pages`, `do_thread_safe`, `app/`, `docling_pdf/`.

### 2.2 C ABI (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`)

- **`dpdf_render_config_t`**, a caller-owned builder like `dpdf_request_t` (b7): `create`, `release`, and one
  setter per L79 A1 option: `scale`, `canvas_size(width, height)` (0 derives a side, both 0 unset), `crop(x0, y0,
  x1, y1)`, `format` (RGBA8 only, L80 A3), eleven switches by one local macro (`render_text`, `render_shapes`,
  `render_shadings`, `render_non_rect_clip_masks`, `render_soft_masks`, `resolve_fonts`, `use_embedded_fonts`,
  `fit_glyph_bbox_to_target`, `draw_text_bbox`, `draw_text_basepoint`, `display_widgets`), `min_stroke_width`
  (finite, `>= 0`), `font_similarity_cutoff` (`[0, 1]`), `color_widgets(r, g, b)` (`[0, 255]`). Not exposed:
  `glyph_bbox_cache_capacity`. Each setter refuses its own bad values; `validate_render_config` runs at use and is
  mapped to `INVALID_ARGUMENT` (only the scale-with-canvas combination can still fail there).
- **`dpdf_page_render_with_config(page, config, out, err)`.** `dpdf_page_render(scale)` stays (L60) and is now the
  same path with only the scale set. A shared helper renders the full image: the page's eager image when
  `resolve_canvas_size` gives the same canvas for both configs (on the page's crop box) and every other option is
  equal (b4: the same shared buffer, no render), else a render of the finished page with fresh caches, as before.
- **Native crop (b8).** The box is in the cell frame; its origin is the `page_boundary` box, the canvas is the crop
  box (both after `/Rotate`), so `x_px = (x + B.x0 − C.x0) · W / C.width`, `y_px = (C.y1 − (y + B.y0)) · H /
  C.height`. Edges round with `std::nearbyint` (half to even, legacy's Python `round`) and are clamped to the image;
  an empty region is `INVALID_ARGUMENT`; the region is copied once into the new image. With the default
  `page_boundary` this is legacy's formula exactly (`pdf_parser.py:1294-1310`); with `media` it maps through the
  crop box, which legacy gets wrong (B37). No page-held cache.
- **`dpdf_request_set_eager_render(request, config_or_null, err)`** copies the config (NULL clears it); a crop or
  both geometry forms are refused there; `dpdf_run_create` refuses an eager render without `renderable` (b3) and
  sets `bitmap_target_pixels_per_unit = eager.scale` when the config has a scale (D-N7, as
  `docling_threaded_renderer.h:68-80`; not an option). Each page handle keeps its request's eager config and the
  eager image.
- Exports: 66 → **88** `dpdf_*` symbols (`nm -gU`; `check_exports` passes).

### 2.3 C++ SDK (`include/docling_pdf.hpp`)

- `struct RenderConfig` with public fields and the C defaults: `std::optional<double> scale`, `int canvas_width`,
  `canvas_height` (0 = derived), `std::optional<Rect> crop`, `PixelFormat format`, the switches,
  `double min_stroke_width`, `font_similarity_cutoff`, `std::array<int, 3> color_widgets`.
- `Image Page::render(const RenderConfig&)` beside `render(double)`; `DecodeOptions::eager`
  (`std::optional<RenderConfig>`, last, so `{.renderable = true}` still compiles). A private helper builds the C
  config (every setter called), released by `unique_ptr`.

### 2.4 Tests

- **`images.pdf`** (`make_fixtures.py` `images_pdf()`): 256 × 256 grey noise (seeded) as `/DCTDecode`, quality 75,
  in 32 × 32 pt of a 200 × 200 pt page, so scale 1 decodes it at 1/8 and scale 2 at 1/4 (the construction of
  `tests/test_unit_rerender_reduced_bitmaps.py`). Written by `images_pdf()` alone (rerunning the whole script would
  re-encrypt `encrypted.pdf`). The other fixtures are unchanged; 4c.2 can add its images as further pages.
- **Render options in the TSV** (L74 D4's generic mechanism, no per-option verb): a `name=value` arg whose name is
  a render option goes to the row's render config instead of the request; `crop` and `color_widgets` take
  `a:b:c:d` (a comma would split the field); the scale stays positional, `-` = unset. The C runner parses every
  number before any `setlocale` (the comma-locale run passes).
- **Verbs** (L63 rule 1): `render` and `pixel` take render options and an expected status; `eager` (the eager
  image's size; `render(cfg)` returns the same buffer twice; byte-equal to a render of a page without eager render;
  a crop of it equals that render's crop; another option renders anew; `render_page` in `TIMINGS` only with eager;
  the three refusals); `render_after_eager page coarse fine` → `equal unequal`: eager at `coarse` then a render at
  `fine` equals eager at `fine`, and a render at `fine` of a page decoded at full resolution does not (so the row
  also proves the target is set).
- **50 new rows** (265 in all): the canvas forms (both sides, one side, the rotated page), every refusal
  (`scale` with a canvas, scale 0, a negative side, format 2, a negative stroke width, a cutoff of 1.5, a colour
  channel of 256); one row setting the seven options without a visible effect on the fixtures (D3); one pixel row
  per option with an effect (`render_text`, `render_shapes`, `min_stroke_width`, `draw_text_basepoint`,
  `draw_text_bbox`, `display_widgets`, `color_widgets`) against its default; the crop: size at two scales, half-to-even
  at 100.5 and 101.5, clamping, the whole page, a pixel inside and outside the rectangle, empty, inverted, empty
  after rounding, outside the page; the rotated page (a pixel of the word); `content.pdf` page 2 with the crop-box
  and the media-box frame giving the same pixel, and the media box clamped to the crop-box canvas; four `eager`
  rows (scale 1, the rotated page at 2, the canvas form, an option) and three refusals; `render_after_eager` at
  1 → 2 and 1 → 3.
- **TSan case** in `tests/cpp/test_run_lifecycle.cpp` (`same_page_concurrency`, every iteration): four workers render
  eagerly (two loads each of `images.pdf` and `content.pdf`, all pages, scale 1); then, for `images.pdf` page 1 and
  `content.pdf` page 1, four threads start together and each renders at 1.0 (the eager image), at 2.0 (on
  `images.pdf` the redecoder decodes the JPEG again), at 2.0 with a crop, and reads the plain text, the word table,
  the image table and an `intersects`; the four results must agree.
- **Python and Rust** skip the 4c.1 rows (the verbs `eager`/`render_after_eager` and any row with a render option)
  until 4c.3/4c.4: `pytest.skip` in `test_conformance_row`, `is_render_config_row` in the Rust runner, which now
  prints the skip count.

### 2.5 Spec (`docs/api/spec.md`)

Header (4c.1 covered); §1.4 (one page may be used by any number of threads, with the reasons and the TSan proof; the
bindings follow in 4c.3/4c.4; which render calls block: an eager match does not render, a crop renders the whole
page and copies the region, the first render of the process builds the system font index, an eager render runs in
the worker; the eager image's memory); §6.1 (`dpdf_request_set_eager_render`: worker render, the derived decode
target, timings, refusals; the not-exposed list says the eager scale sets the resolution switch); §7
(`dpdf_page_render_with_config`, the reuse rule, the crop mapping and rounding; a render-config table with every
option, type, default and effect; no `glyph_bbox_cache_capacity`, no `RenderContext`); §8.6 (eager render timings);
§9 (the shared eager image, the cropped copy, RGBA8 only); §10 (`images.pdf`, the render options, the four verbs,
the TSan case, Python and Rust skip 4c.1's rows); §11. Python and Rust columns read "4c.3"/"4c.4".

## 3. Design choices and deviations

| # | Brief / scoping | Done | Why |
|---|---|---|---|
| D1 | scoping §3.1: the result type gains `image_data`/`image_shape` | `eager_image`/`eager_shape` on `page_decode_result` | `app/run_scaling.cpp` detects render results by `requires { task.image_data; }`; that name broke its build (`render_page_s` missing). Renaming avoids editing a legacy file (L70) |
| D2 | b5: per-worker caches "created at worker start" | created on the worker's first eager render | a legacy parse-only worker (pybind `_threaded_pdf_parser`) then pays nothing, not even an `FT_Init_FreeType` |
| D3 | 4b.2's rule "a row per option showing it takes effect" | seven options are shown taken (one render row), not taking effect: `render_shadings`, `render_non_rect_clip_masks`, `render_soft_masks`, `resolve_fonts`, `use_embedded_fonts`, `font_similarity_cutoff`, `fit_glyph_bbox_to_target` | the fixtures have no shading, non-rectangular clip, soft mask or embedded font, and Helvetica resolves to the same face either way; a fixture for each would grow test content for a one-line setter each (L63). Their mapping is the same macro as the switches that do show an effect |
| D4 | b4 "the canvas size and every option match" | canvas sizes compared through `resolve_canvas_size` of both configs on the page's crop box | the same function the renderer uses, so equal configs and equal canvases agree without a float comparison |
| D5 | — | `dpdf_page_render(scale)` is `render_with_config` with only the scale set, so it also returns a matching eager image | one rule for both entry points; no page had an eager image before 4c.1, so nothing changes for existing callers |
| D6 | b3 "canvas form: full resolution" | an eager config with no scale (a canvas size, or neither) sets no decode target | the renderer engine's rule (`scale > 0` only); neither form names a resolution that holds per PDF unit before the page is known |
| D7 | scoping §5: `images.pdf` in 4c.2 | `images.pdf` page 1 (the noise JPEG) in 4c.1 | the contract row is 4c.1's and needs it; 4c.2's Flate and RunLength images can be added as pages 2+ without changing page 1 |
| D8 | — | crop values `a:b:c:d` in the TSV | the field splits on spaces and commas |
| D9 | b10: closure-audit text | the certification reasons are in §6 of this report only | the scoping (§6) gives the closure-audit text to 4c.2 |

Deleted: only the body of the old `dpdf_page_render`, which the shared render helper replaces. No deletion
proposals.

## 4. Test results (macOS arm64)

| Check | Result | Baseline (4b) |
|---|---|---|
| `c_consumer` (build-native) | **265 rows, 0 failures** | 215 |
| `sdk_conformance` (build-native) | **265 rows + closed, 0 failures** | 215 |
| Bite (values): 14 expected values of new rows changed in a scratch copy of the TSV (a canvas width, the half-to-even crop width, `render_text`, `min_stroke_width`, the media-frame crop pixel, the eager size, the eager refusal, both `render_after_eager` tokens, the empty-after-rounding refusal, the rotated-crop pixel, the base point, `color_widgets`, the format refusal) | caught: **14 failing rows in C, 14 in C++** | — |
| Bite (code), one build: no decode target; no eager reuse; the crop mapped in the crop-box frame only | caught: `render_after_eager` ×2 (second token), `eager` ×4 ("not the eager image"), the media-frame pixel; 7 rows in C and in C++ | — |
| ctest `build-native` (every target rebuilt) | **12/12** | 12/12 |
| ctest `build-py` (every target rebuilt) | **20/20** | 20/20 |
| exports of `build-native/libdocling_pdf.dylib` | **88** `_dpdf_*`, nothing else | 66 |
| `uv sync --reinstall-package docling-pdf` | exit 0. Freshness (B29): `_native`, `pdf_parsers` 10:18:11 and the bundled `libdocling_pdf.dylib` 10:17:53, newer than every changed native source (newest `docling_pdf.cpp`, 10:10:40); the library carries the new code (`strings`: "an eager render needs renderable") | — |
| `pytest tests/test_unit_native_conformance.py` | **235 passed, 50 skipped** (the 50 4c.1 rows) | 235 passed |
| legacy parser smoke (the parser worker changed): `pytest tests/test_unit_threaded_cancellation.py tests/test_unit_threaded_page_range.py` | **22 passed** | — |
| `cargo +1.100.1 test --locked` in `rust/` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **18 passed, 0 failed**; conformance "265 rows, 50 skipped, 0 failures" | 18 passed; 215 rows |
| `cargo fmt --check`, `cargo clippy --locked --all-targets` (1.100.1) | clean | clean |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) | green |

**The reduced-resolution contract** (the `render_after_eager` rows, within one process, byte for byte): eager at
scale 1 then `render(2)` equals eager at scale 2, and eager 1 then `render(3)` equals eager 3; a render at 2 or 3 of
the page parsed without eager render (full-resolution decode) differs from both. With the target dropped (code
bite) the second comparison turns equal and the row fails.

**The threaded render regression** (`test_regression_threaded_render.py`) was **not** run: it drives the renderer
engine (`docling_threaded_renderer.h`) and the renderer, neither of which changed. The only engine code 4c.1 adds
runs in the parser engine's worker, and only for a request with an eager config, which no legacy caller sets
(pybind and `run_scaling` build their requests through `scheduled_run`, whose `eager` is null). The legacy
parser smoke above covers the changed worker on the legacy path. The whole suite runs in 4c.4.

### 4.1 TSan (macOS, once) and bites

Route of 4a.2/4b.2 (`/tmp/step4b2-san/build.sh`, copied to `/tmp/step4c1-san/`): `src/capi/docling_pdf.cpp`
compiled into an instrumented `libdocling_pdf.dylib`, the three tests linked against it; `-fsanitize=thread -g
-O1`, `TSAN_OPTIONS=halt_on_error=1`. Bundled static libraries (Blend2D, FreeType, QPDF, libjpeg) are not
instrumented.

| Run | Result |
|---|---|
| `run_lifecycle … 200` (4a.2's five cases, 4b.2's `first_reads_race`, 4c.1's `same_page_concurrency`) | **clean**: "200 iterations, 0 failures", no report |
| `c_consumer`, `sdk_conformance` | clean: 265 rows, 0 failures each |
| **bite (page)**: a non-atomic counter on the page handle, incremented by every render | **caught**: rc 134, `ThreadSanitizer: data race` in `render_page_image` (`docling_pdf.cpp:360`) called from `dpdf_page_render` |
| **bite (eager workers)**: a non-atomic engine-level counter incremented by every eager render | **caught**: rc 134, `ThreadSanitizer: data race` in `docling_threaded_parser::worker_loop()` (`docling_threaded_parser.h:123`), two worker threads |

The bite trees and their instrumented builds are in `/tmp/step4c1-san/` (`bite-page`, `bite-eager`) with the logs.

## 5. Not verified

- MSVC, Linux, RHEL (L62 (3)): the new code is portable C++20 and C99; the exports are wildcards. Worth a look at
  the next VM session: the two setter macros under MSVC's preprocessor.
- Rust bindgen output: `rust/docling-pdf-sys/src/bindings.rs` lacks the 22 new functions; 4c.4 regenerates it.
- Python `_native` binds nothing new; 4c.3 adds `RenderConfig`, `render(scale_or_config)` and `eager=`.
- No sanitizer run of the instrumented libraries themselves (Blend2D, FreeType): a race inside them would be missed
  by this TSan route. The scoping's probe (480 concurrent Python renders, byte-equal) and the locks named in §6 are
  the evidence there.
- ASan/UBSan of the new lifetime code (the shared eager image, the crop copy): 4c.2 runs them once over both runners
  (scoping §5).
- The eager image against the legacy eager render on the corpus: 4c.3's parity run.

## 6. Cache certification (b10, scoping §3.7)

Both caches are certified **in place**, with no code change (L62 (4)). The closure-audit text for the spec/plan is
4c.2's (scoping §6); these are the reasons, re-checked against the code at `b6dd975` (the renderer is unchanged
since the scoping).

- **CMYK memo** (`blend2d_renderer.h:1656-1715`, `cmyk_bytes_to_rgb`). Two plain `thread_local` arrays
  (`memo_key`, `memo_rgb`), direct-mapped, zero-initialised, with no destructor. It memoises a pure function of the
  four sample bytes and the convention, and stores only results that survive the 3-byte round trip (`storable`), so
  a hit returns exactly what recomputing returns: it cannot change a pixel. It holds no page data and no pointer; a
  key is the sample bytes. It has no lifetime and no teardown order (the MinGW TLS reason for moving it went with
  MinGW in 2e). A page rendered on any thread, at any time, after every other object is gone, reads correct values.
  Cost: a fixed 48 KB per rendering thread, caller threads and eager workers included.
- **System-font cache and resolver** (`freetype_font_cache::default_cache()`, `freetype_font_cache.h:209`, every
  mutation under `mutex_`; `blend2d_font_resolver::default_resolver()`, `blend2d_font_resolver.h:307-316`, index
  built once under `std::call_once`, its three caches under `std::shared_mutex`). Function-local statics with
  thread-safe initialisation that live until process exit. They hold **system font files only**, never page data,
  so no page dangles into them and they outlive every page. A finished page's caller-side render and the eager
  worker render read the same resolver object. Caveat, pre-existing and recorded as **B36**: the FreeType cache opens
  at most 24 system files (`max_file_faces`) and then refuses new ones without evicting, so a page whose system font
  only FreeType can draw can render differently in a process that already opened 24.
- **Per render, not owned by the page:** embedded-font (`shared_mutex`), FreeType, glyph-box caches and the canvas
  pool are created per renderer (caller-side) or per worker (eager); the engine-level embedded-font cache of the
  eager workers is keyed by a content hash of the font bytes and locked, as the renderer engine's.
- **No public `RenderContext`** (L62 (4)): per-call caches cost what the eager worker's warm ones save after the
  first render of the process (scoping probe 3: 63–64 ms against 64 ms).

The TSan run of §4.1 exercises all of them from four caller threads and four eager workers.

## 7. Findings and backlog candidates (L42)

No bug found in existing code. Two observations, neither a backlog item:

- The scoping's F1 (Python's `render` releases the GIL, so Python already renders one page from several threads) is
  covered by the TSan certification: the C ABI's render path has no write to the page (bite-page shows TSan would
  see one).
- `run_scaling.cpp` tells render results from decode results by a member name (D1); a later merge of the engines
  (5b) should mind it.

No backlog candidate (B38 unused). Nothing critical.
