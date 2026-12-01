# Step 4c.4 implementation report: the Rust surface of 4c, and the final checks of step 4c

Base `6d8c6dd` (tree clean). Inputs: L79–L83 (they override the scoping report where they differ), L62 (b) and (3),
L66, L67, L70, L60 (A6), L63, L42, L40, L76; `review/step4c-scoping.md` §5, §6 (4c.4 row), b9; the 4c.1, 4c.2,
4c.3 and 4b.4 implementation reports; `docs/api/spec.md`, `include/docling_pdf.h`, `include/docling_pdf.hpp`,
`rust/`. Route: macOS arm64, Homebrew rustup with toolchains 1.100.1 and 1.75.0; one short `ubuntu:noble` arm64
container for bindgen only; one scratch TSan run on macOS (§4.3). No VM, no RHEL replay, no corpus parity run
(L62 (3); it ran once in 4c.3). **MSVC: not verified. Linux: not verified in 4c.4.**

**Verdict: done.** The Rust crate binds everything 4c.1–4c.3 added: `RenderConfig` with exactly L79 A1's options,
`Page::render_with`, the eager render (`DecodeOptions::eager`, `.eager(...)`), `keep_image_bytes`, `EncodedImage`
(bytes owned by the handle, borrowed as `&[u8]`) and the enums `ImageFormat` and `ColorModel` (`PixelFormat` existed,
RGBA8 only). `Page` is now `Clone + Send + Sync`. The bindgen output is regenerated with the pinned generator, with
no drift. The Rust runner runs all 280 TSV rows on both toolchains, with no skip. Concurrent encoded-image builds on
one page, which no step had certified, are certified under TSan here, so `Sync` covers every page call. The final
checks of all of 4c pass; every change in the test count is traced. Nothing outside `rust/` and the spec changed.

## 1. Commits

| Commit | Subject |
|---|---|
| `218ffe7` | chore(4c.4): regenerate the Rust bindings for the 4c C ABI with the pinned bindgen 0.66.1 |
| `817401b` | feat(4c.4): the Rust crate binds RenderConfig, render_with, eager render, keep_image_bytes and EncodedImage; Page is Clone + Sync |
| `49225c7` | test(4c.4): the Rust runner runs every conformance row |
| `75608d2` | docs(4c.4): spec Rust column for the render config, eager render and encoded images; Page is Clone + Sync |
| (this report) | docs(4c.4): implementation report |

All are committed as the configured user, with `-s` and the `Co-Authored-By` trailer. Each code commit was checked
at its own state with `cargo +1.100.1 test --locked` (`218ffe7`: the old crate over the new bindings, 18 passed,
280 rows with the 65 4c skips; `817401b`: 18 passed, the old runner; `49225c7`: 18 passed, 280 rows, 0 skipped);
`75608d2` is text only.

`git diff --numstat 6d8c6dd 75608d2`: 8 files, +987/−113:

- `rust/docling-pdf-sys/src/bindings.rs` +227 (generated);
- `rust/docling-pdf/src/page.rs` +323/−5, `run.rs` +21/−2, `lib.rs` +9/−19, `handle.rs` +1;
- `rust/docling-pdf/tests/conformance.rs` +303/−54, `threads.rs` +66/−7;
- `docs/api/spec.md` +37/−26.

No C, C++ SDK, engine, renderer, `_native`, Python, legacy-path, fixture or CI file changed. The untracked
`docs/plans/review/step4c-external-review-prompt.md` that appeared during the work is not this sub-step's and was
left alone.

## 2. What changed

### 2.1 Bindings (`docling-pdf-sys`)

`bindgen.sh` unchanged, run in one `ubuntu:noble` arm64 container (`docker run --memory 4g --memory-swap 4g`) with
apt `bindgen` 0.66.1, `rustfmt` 1.7.0 and libclang, as 4b.4 did, in a scratch directory under `/Users` (Rancher
Desktop does not share `/tmp`). The container (`docker rm`) and the scratch directory were removed afterwards
(`docker ps -a` is empty).

**Drift check, both ways:**
- the 4b.4 header (`1fc9245^`) regenerates the committed `bindings.rs` **byte for byte**, so the generator and its
  options are the pinned ones;
- the current header adds 227 lines and removes none: 95 `pub fn dpdf_*`, equal to the header's 95 `DPDF_API`
  entries (22 of 4c.1, 7 of 4c.2), plus the format and colour-model constants and the two new handle types.

`cargo fmt` does not touch the generated file (checked with `cmp` after formatting).

### 2.2 The safe crate (`docling-pdf`)

- **`RenderConfig`** (`page.rs`): a `Copy` struct with public fields of exactly L79 A1's options, as C++:
  `scale: Option<f64>`, `canvas_width`, `canvas_height: i32`, `crop: Option<Rect>`, `format: PixelFormat`, the
  eleven switches, `min_stroke_width`, `font_similarity_cutoff: f64`, `color_widgets: [i32; 3]`; `Default` = the C
  defaults; no `glyph_bbox_cache_capacity`. A private `to_c()` builds the C config with every setter called (one
  array of the eleven bool setters, as `PageRequest` does for its flags) and releases it on drop. The values are
  checked by the C setters when the config is used, as in C++ and Python.
- **`Page::render_with(&self, &RenderConfig) -> Result<Image>`** beside the unchanged `render(scale)` (D2).
- **Eager render and image bytes** (`run.rs`): `DecodeOptions` gains `keep_image_bytes: bool` (default false) and
  `eager: Option<RenderConfig>` (default `None`), as C++'s `DecodeOptions`; `PageRequest::eager(RenderConfig)` is the
  builder the brief names (D3). `PageRequest::to_c` calls `dpdf_request_set_keep_image_bytes` with the other flags
  and `dpdf_request_set_eager_render` when `eager` is set. `DecodeOptions` stays `Copy`.
- **`EncodedImage`**: a retained handle (clone = retain), `Send + Sync` (immutable once built, atomic count);
  `format() -> ImageFormat`, `color_model() -> ColorModel`, `width()`, `height()`, `bits_per_component() -> i32`,
  `bbox() -> Rect` (D1), `bytes(&self) -> &[u8]`, borrowed from the image, which owns them (D7). `Page::encoded_images()
  -> Result<Vec<EncodedImage>>` (through the C count, so `MissingContent` also on a page without images, 4c.2 D1)
  and `Page::encoded_image(usize)`.
- **Enums** `ImageFormat { Jpeg, Jpx, Jbig2, Ccitt, Raw }` and `ColorModel { Gray, Rgb, Cmyk, Bilevel, Other }`,
  `#[repr(i32)]` on the C codes; an unknown code panics as `Image::format` does (ABI 0 cannot tell, D6).
  `PixelFormat` keeps its one variant and gets the C code as its discriminant.
- **`Page: Clone + Send + Sync`** (§3). The `compile_fail` doctests "`Page` is not `Sync`" and "`Page` is not
  `Clone`" are deleted (the new API replaces them); `tests/threads.rs::markers` checks `Page`, `EncodedImage` and
  `RenderConfig` as `Clone + Send + Sync`. The crate docs (§ Threads, § Borrows) say so.
- **Borrowing rules as in 4a.4.** The one new borrowed view is `EncodedImage::bytes`. Its `compile_fail,E0716`
  doctest borrows from a temporary image; compiled once in a scratch crate on 1.100.1: exactly one error, E0716,
  while the keep-the-image twin compiles (rustdoc does not check the code, 4a.4 D12). With `--nocapture` every
  `compile_fail` doctest shows its expected error on both toolchains (six E0716, two E0277).

### 2.3 Conformance runner (`tests/conformance.rs`)

- **The 4c.1/4c.2 skip (`is_render_config_row`) is removed**; Rust runs every row.
- Render options (`RENDER_OPTIONS`, the C++ list) go to a `RenderConfig` (`render_config`), not to the request
  (`options` passes over them); `crop` and `color_widgets` take `a:b:c:d`; the scale stays positional, `-` = unset.
  `options` now reads `keep_image_bytes`. `format=2` cannot be held by `PixelFormat` (D4).
- `render`/`pixel` take render options (`render_with`) and an expected status; the layout check adds the format.
- `eager` and `render_after_eager` (`render_row`) check what the C++ runner checks: the eager image's size;
  `render_with(cfg)` twice gives the same buffer (by pointer); it equals a render of a page without eager render;
  another option renders anew; a crop of it equals the same crop without eager render; `render_page` in `TIMINGS`
  only with eager; the three refusals (at `Parser::run`); the contract (eager coarse then fine equals eager fine, a
  full-resolution render does not).
- `encoded`: format and colour-model names, size, bits per component, byte count within the tolerance, the first
  four bytes in hex, the count equals the `IMAGES` row count, the box is the row's, and `encoded_images()[i]` has the
  same bytes; status rows through both calls.
- `view_after_release`: the document is rendered eagerly at scale 1 (as C++/Python); besides the column and text it
  takes the eager image (checked by pointer), a crop of it and, with `keep_image_bytes=1`, encoded image 0; drops the
  table and the whole document (page, run, parser, source), reads the column and text, drops them too (they co-own
  the page content, 4c.2 D3) and reads the pixels, the crop and the bytes in full.
- **`tests/threads.rs::one_page_from_several_threads`** (new): `images.pdf` with `renderable`, `keep_image_bytes` and
  an eager render at 1; for each page, the eager image, a render at 2 (the JPEG decoded again), a crop at 2 and every
  encoded image's bytes, from four scoped threads on one `&Page` and from a clone moved to a fifth thread: all equal
  the serial results. It exercises `Sync` and `Clone` in safe Rust; the race proof is the TSan runs (§3).

### 2.4 Spec (`docs/api/spec.md`)

Header (4c.4); §1.4 (Rust's `Page` is `Clone + Send + Sync`; a new bullet: one page's encoded images may be built by
several threads at once, with the reason and the TSan case; Python still keeps the GIL there); §1.10 (handles:
`Page` and `EncodedImage` are `Clone`; views: the bytes; threads: `Page` and `EncodedImage` are `Send + Sync` and
why); the Rust cells of §6.1 (`eager`), §7 (the page header, `render_with`, the encoded-image calls, retain/release,
the render-config paragraph), §9 (the `EncodedImage` table, the two enum tables); §10 (Rust runs every row; the
`format=2` case; the new threads test); §11 (Rust removed).

## 3. `Page: Clone + Sync`: the justification

`Clone` is a retain (`dpdf_page_retain`, an atomic count), so a clone is the same immutable C page; nothing in the
Rust `Page` wrapper holds state of its own (it is one `Handle`). `Sync` means every `&self` method may run on
several threads at once on one page. Each of them is one C call on a `const dpdf_page_t*`:

- **Number, renderable, geometry** read plain fields of the published page.
- **Tables** (`dpdf_page_table`) create a new table handle over the page storage (a shared pointer); the lazy
  span-column indices and shape bounds are built once under `std::call_once` (4b.2, TSan-checked there).
- **Text** (`dpdf_page_text`) is built once per mode under `std::call_once` (4b.2).
- **Render** (`dpdf_page_render`, `dpdf_page_render_with_config`) builds its own renderer and caches, reads the
  render instructions without writing them, takes the locked process caches (system font resolver, FreeType
  system-font cache) and shares the eager image read-only; the per-thread CMYK memo is `thread_local`. Certified
  under TSan in 4c.1 (four threads on one page after four eager workers, 200 iterations, two bites caught).
- **Queries** (`intersects`, `shape_lines`, `connected_shape_bounds`) read the page and build new box tables
  (4c.1's TSan case includes `intersects`; the two box queries build their results from the read-only shape table).
- **Encoded images** (`dpdf_page_encoded_image_count`, `dpdf_page_encoded_image`) were **not** certified by 4c.1 or
  4c.2 (4c.2 §5; the reason Python keeps the GIL there, 4c.3 D3). The path, read at `6d8c6dd`: the C layer reads
  `pg.storage->get_page_images()[index]` and calls `page_item<PAGE_IMAGE>::get_image_as_bytes() const`,
  `get_image_format() const` and the two mapping functions, all of which read the item's fields; the stream buffers
  are QPDF `Buffer`s held by `shared_ptr` and only read (`getBuffer`, `getSize`; the copy of the `shared_ptr` is an
  atomic count). A JPEG re-encode or correction (`jpeg_utils.h`) uses a local `jpeg_compress_struct` and local
  buffers; the log lines go through loguru, which locks. The result is a new handle with its own byte vector. **No
  shared mutable state was found on this path.** Because `Sync` exposes it to concurrent Rust callers anyway, it was
  checked rather than assumed (D5): a scratch C program (`/tmp/step4c4-san/encoded_threads.c`, not committed) has
  four threads build every encoded image of one page while two of them also render it at scale 1 and read its plain
  text, and compares the four byte checksums, for every page of `images.pdf` (the JPEG pass-through, the Flate → JPEG
  re-encode, RunLength, CCITT, `/Indexed`), `content.pdf` and `slice.pdf`, against a TSan build of
  `src/capi/docling_pdf.cpp` at this state (the 4c.1 route: one instrumented TU, `-fsanitize=thread -g -O1`,
  `TSAN_OPTIONS=halt_on_error=1`). Result: **200 iterations, 0 failures, no report.** **Bite:** a non-shared-safe
  counter (`static int`, incremented in `dpdf_page_encoded_image`) in a copy of the source: rc 134,
  `ThreadSanitizer: data race` at `docling_pdf.cpp:1618` in `dpdf_page_encoded_image`. So `encoded_images()` **is**
  safe from several threads on one page, with the same caveat as 4c.1: the bundled static libraries (libjpeg, QPDF)
  are not instrumented; libjpeg is used only through per-call state here.

Hence `unsafe impl Sync for Page`, with the reason in a comment beside it. Python could now release the GIL around
`encoded_images()`/`encoded_image()` (4c.3 D3 called it a one-line change once a concurrency case exists); that is a
change outside `rust/` and is left to the host (§7).

## 4. Design choices and deviations

| # | Brief / scoping / spec | Done | Why |
|---|---|---|---|
| D1 | spec §9 / C++ / Python: `box` | `EncodedImage::bbox()` | `box` is a reserved keyword in Rust (`r#box()` would be the only alternative); spec §9 says so |
| D2 | brief: `Page::render_with(&RenderConfig)`, keep `render(scale)` | as asked | the Rust form of C++'s overload and Python's two overloads (4c.3 D1) |
| D3 | brief: `.eager(...)`, `keep_image_bytes` | `eager` and `keep_image_bytes` are `DecodeOptions` fields (as C++); `PageRequest::eager(cfg)` is the one new builder | `.options(o)` already sets every field; a `keep_image_bytes` builder would add a second way for one flag, which nobody asked for (only `renderable` has one, from 4a.4) |
| D4 | the row `render 1 - format=2` → `invalid_argument` | Rust checks only that the row expects `invalid_argument` | `PixelFormat` cannot hold 2; the rule of `log_level 9` (4a.4), `page_boundary=trim` (4b.4 D4) and Python's 4c.3 D4 |
| D5 | brief: "say whether `encoded_images()` is also safe from several threads" | checked under TSan (§3), scratch program, not committed; plus a safe-Rust threads test | `Sync` makes every `&self` call concurrent; the brief forbids claiming it without evidence. A committed C/C++ TSan case would be a change outside `rust/` (L70); proposed to the host, not done |
| D6 | — | `ImageFormat`/`ColorModel` are not `#[non_exhaustive]`; an unknown code panics | as `Image::format` (4a.4). `PixelFormat` keeps `#[non_exhaustive]` because RGB8 is planned (L80 A3); no format or colour model is planned. A user `match` stays exhaustive |
| D7 | brief: "`EncodedImage` (owned bytes)" | the handle owns the bytes; `bytes()` borrows them as `&[u8]` | no copy (U2), the rule of `Image::pixels`; a caller who wants a `Vec` calls `to_vec()` |

**Deleted** (only what the new API replaces): the two `compile_fail` doctests that `Page` is not `Sync`/`Clone`
(the new markers replace them), `send::<Page>()` (the `clone_send_sync` marker covers it) and the runner's
`is_render_config_row` skip with its skip counter. No deletion proposals.

## 5. Test results (macOS arm64)

### 5.1 Rust

| Check | Result | Baseline (4c.3) |
|---|---|---|
| `cargo +1.100.1 test --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES=docling_pdf/pdf_resources`) | **18 passed, 0 failed**: conformance "**280 rows, 0 failures**", threads 4, log_callback 1, sys 2, doctests 10 (8 compile_fail, 2 compile) | 18 passed; 280 rows, 65 skipped; threads 3, doctests 11 |
| same with `cargo +1.75.0` (MSRV) | **18 passed, 0 failed**; 280 rows, 0 failures | 18 passed |
| `cargo fmt --check` (1.100.1) | clean | clean |
| `cargo clippy --locked --all-targets` (1.100.1) | clean, 0 warnings (one `wrong_self_convention` on the `Copy` `RenderConfig::to_c(&self)` fixed before commit: it takes `self`) | clean |
| **Bite:** 15 expected values of 4c rows changed in the TSV (a canvas height, two render refusals, a `color_widgets` pixel, the half-to-even crop width, a crop pixel, the eager size, the eager refusal, both `render_after_eager` rows, an `encoded` status, the RunLength first bytes, `ccitt` → `raw`, `other` → `rgb`, the `view_after_release` text) | **15 failures**, one per changed row; TSV restored (`git checkout`, `git status` clean) | — |
| `compile_fail,E0716` of `EncodedImage::bytes` in a scratch crate | one error, E0716; the twin compiles | — |

### 5.2 TSan of concurrent encoded images (once, scratch)

| Run | Result |
|---|---|
| `encoded_threads` (TSan build of the current `docling_pdf.cpp`), 20 iterations, then 200 | **clean**: "200 iterations, 0 failures", no report |
| **bite**: a `static int` counter incremented in `dpdf_page_encoded_image` | **caught**: rc 134, `ThreadSanitizer: data race` in `dpdf_page_encoded_image` (`docling_pdf.cpp:1618`) |

Logs and builds in `/tmp/step4c4-san/` (`tsan-run200.log`, `bite-run.log`, `encoded_threads.c`, `build.sh`).

### 5.3 Final checks of all of 4c (once, macOS)

| Check | Result | Baseline (4b final, L76) |
|---|---|---|
| `uv sync --reinstall-package docling-pdf` | exit 0 (build 6 min 04 s). Freshness (B29): `_native` and `pdf_parsers` 13:52:14, the bundled `libdocling_pdf.dylib` 13:51:58, newer than every native source (newest `src/python/native.cpp`, 11:01:56; `find src app include -newer _native…so` finds nothing) | — |
| `uv run --no-sync pytest tests` (whole suite) | **1591 passed, 2 failed, 17 skipped** of 1610 (26 min 06 s, peak RSS 11.4 GB) | 1524 passed, 2 failed, 16 skipped of 1542 (24 min 51 s, peak RSS 11.3 GB) |
| the failures | the same two: `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]` (environment-dependent) | the same two |
| the legacy threaded render regression (`test_regression_threaded_render.py`) | ran in the suite, passed (no new skip: the skip count is accounted for below) | passed |
| ctest `/tmp/step3b1/build-native` (rebuilt) | **12/12** | 12/12 |
| ctest `/tmp/step3b1/build-py` (rebuilt) | **20/20** | 20/20 |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) | green |

**Test count.** 1610 collected = 1542 + 68, all of them in the three test inputs changed since 4b.4
(`git diff --stat 695eae0 HEAD -- tests/*.py tests/conformance/slice.tsv`):

- `tests/conformance/slice.tsv`, 214 → 280 rows, each a `test_conformance_row` case in Python:
  - +1 the 4b fix-up's refusal row (`4c2f7f3`, L77: renderable with all three cell switches off);
  - +50 4c.1 rows and +15 4c.2 rows, which run in Python since 4c.3;
- `tests/test_unit_native_conformance.py`: +1 `test_image_views_keep_their_owner_alive` (4c.3);
- `tests/test_regression_native_parity.py`: +1 `test_native_render_and_images_match_legacy_on_the_corpus` (4c.3),
  opt-in by `DOCLING_PDF_TEST_NATIVE_PARITY=1`, so one of the skips (not set here; L62 (3)).

So passed +67 (1524 → 1591) and skipped +1 (16 → 17); the other 16 skips are 4b's. The opt-in corpus parity run was
not repeated (it ran once in 4c.3, L83).

`--no-sync` was used so `uv run` could not start a rebuild after the fresh sync; pre-commit ran while the suite was
running, also with `--no-sync`. ctest ran after the suite. (The sync's wall time, 2 h 20 min, includes the Mac
sleeping; the build itself was 6 min.)

## 6. Not verified

- **MSVC / Windows, Linux, CI** (L62 (3)): the Rust changes are platform-independent safe Rust over the regenerated
  bindings; the Ubuntu container ran only bindgen. The bindgen drift check still runs only where bindgen 0.66.1 is
  installed (4a.4 D9).
- The Rust crate itself was not run under a sanitizer; its new `unsafe` is the `Sync` of `Page` and the
  `Send + Sync` of `EncodedImage` (justified in §3) and one raw-slice borrow (`EncodedImage::bytes`) of the same shape as `Image::pixels`.
- The encoded-image TSan case is a scratch program, not a committed test (D5); TSan does not instrument the bundled
  libjpeg and QPDF.
- No corpus run in Rust (L62 (3); the corpus ran once through Python in 4c.3).

## 7. Findings, backlog candidates and open items (L42)

No bug was found in 4c.1–4c.3 code while binding it: every row passed in Rust on the first full run, and the bite
shows the rows are read. No backlog candidate (B38 unused). Nothing critical.

For the host (no user decision needed): with §3's TSan result, Python's `encoded_images()`/`encoded_image()` could
release the GIL (4c.3 D3), and the scratch case could become a committed `run_lifecycle` case; both are changes
outside `rust/` and were not made (L70).
