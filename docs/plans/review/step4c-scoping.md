# Step 4c scoping: render, RenderContext, images (plan §4, §5, §8, §14 "4c", O10, L47 (3))

Read-only investigation at `0a6dfa6` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1, U2, U8, L40, L42, L47 (3),
L48, L56, L57, L60, L62 (3)/(4)/(b), L63, L68–L78, backlog B2, B23, B34), plan rev 3 §3, §4, §5, §8, §9, §12.3, §14
"4b"–"4d", §15.1, §16 O10, rev 2 D-N6/D-N7/D-N8, `docs/api/spec.md`, `review/step4b-scoping.md`,
`review/step3a2-implementation-report.md` §7, `review/step3a3-implementation-report.md` §5,
`review/step4a1-implementation-report.md` §6, `review/step4b4-implementation-report.md`, and the code
(`include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/python/native.cpp`,
`rust/docling-pdf/src/page.rs`, `src/engine/docling_threaded_{base,parser,renderer,results}.h`,
`src/render/*.h`, `src/parse/page_items/{page_image,render_instructions}.h`, `src/parse/pdf_states/bitmap.h`,
`src/parse/pdf_resources/page_xobject_image.h`, `src/parse/pdf_decoders/page_storage.h`, `src/parse/config.h`,
`app/pybind_parse.cpp`, `docling_pdf/pdf_parser.py`, `tests/conformance/slice.tsv`,
`tests/test_regression_threaded_render.py`, `tests/test_unit_rerender_reduced_bitmaps.py`). Docling: the read-only
checkout `<dev>/docling_release` at `4335cd36` (the one 4b used). Line numbers are at
`0a6dfa6`.

**What was run.** Four probes in `/tmp/step4c-probe/` (outside the repo) with the in-tree `_native` and
`pdf_parsers` modules (built 00:28 from the 4b fix-up sources; the only later commit, `755bddd`, changes comments):
(1) `probe_render.py`: same-page concurrent renders through `_native`, per-call render cost, native versus legacy
pixels on the three slice documents of the 3a proof; (2) `probe_contract.py`: the reduced-resolution contract on the
legacy pipeline; (3) `probe_cost.py`, `probe_cost2.py`: re-render cost with fresh caches against the eager worker
render; (4) `probe_bitmaps.py`: what the legacy bitmap path hands Docling, per image format, over all 4,686 pages of
the 466-file regression corpus. Nothing was built, installed or committed. The only write in the repo is this file.

**Short version.**

- **Split: four serial sub-steps**, one agent each, one Codex review of all of 4c at the end:
  - **4c.1** render in C and C++: `RenderConfig`, `render(cfg)`, native crop, eager render in the worker, the
    reduced-resolution contract, same-page concurrency certified under TSan;
  - **4c.2** images in C and C++: `keep_image_bytes`, `EncodedImage`, the closure-audit text, ASan/UBSan once;
  - **4c.3** Python over all of it, plus the one corpus parity run;
  - **4c.4** Rust (bindgen regenerated in the Ubuntu container, `Page: Clone + Sync`) and the step's final checks.
- **Most of the machinery exists.** `Image` (width, height, stride, RGBA8, owned buffer) is done since 3b. The
  reduced-resolution decode and its redecoder exist and hold the contract **exactly** on the legacy pipeline
  (eager 1 → render 2 equals eager 2, max pixel difference 0, probe 2). What is missing is wiring: the C ABI never
  renders in the worker, never sets the decode target, takes only a scale, and has no `EncodedImage`.
- **No public `RenderContext`** (L62 (4)): a caller-side render with fresh caches costs what the eager worker render
  costs (63–64 ms against 64 ms on the heaviest probe page, probe 3), exactly as the legacy `get_image(scale)`
  re-render does today. The CMYK memo and the system-font cache are certified in place (§3.7).
- **No change to the parser/renderer split** (L60, L70): eager render is a per-request option of the parser engine
  the C ABI already uses; the renderer engine stays untouched for the legacy path. B23 stays unreachable.
- **L47 (3): keep decoded samples** (no change). They are 3.37 MB of the 7.09 MB a page retains; dropping them
  would make every later render decode again and change the render pipeline.
- **No Windows VM**: 4c changes no MSVC-specific code or packaging (exports are wildcards).
- **User decisions (3):** A1 the `RenderConfig` option set (**all render options but the cache size**, as 4b's A2);
  A2 what `EncodedImage` bytes are (**the legacy bytes with honest enums**); A3 pixel formats (**RGBA8 only**).
- **Findings that affect scope:** (1) Python's `render` releases the GIL, so safe Python already renders one page
  from several threads, which the spec allows only after 4c certifies it (§9 F1; probe 1: 480 concurrent renders,
  0 mismatches). (2) The legacy bitmap bytes give no usable image for **9.0 %** of the corpus's image placements
  (1,771 of 19,643; every JBIG2 one), which a byte-for-byte `EncodedImage` port inherits (§9 F2, B35).

---

## 1. Gap table (plan §4, §5, §14 "4c" against today)

### 1.1 What exists, per language

| Item | C | C++ | Python `_native` | Rust | Since |
|---|---|---|---|---|---|
| `render(scale)`, caller-side, RGBA8 | ✓ `dpdf_page_render` | ✓ `Image render(double)` | ✓ `render(scale)` (GIL released) | ✓ `render(f64)` | 3b |
| `Image`: width, height, stride, format enum (`RGBA8` only), owned buffer, independent of its page | ✓ | ✓ | ✓ `pixels` memoryview `(h, w, 4)` (L56) | ✓ `&[u8]` | 3b/3c/4a |
| per-request `renderable` (`MISSING_CONTENT` otherwise) | ✓ | ✓ | ✓ | ✓ | 4a/4b |
| `IMAGES` table (placement box, visibility, sample size) | ✓ | ✓ | ✓ | ✓ | 4b.1 |
| `TIMINGS` (decode keys only) | ✓ | ✓ | ✓ | ✓ | 4b.1 |

Evidence: `include/docling_pdf.h:97,263-264,289-296`; `src/capi/docling_pdf.cpp:254-259` (`dpdf_image`),
`:1141-1172` (`dpdf_page_render`: a fresh `render_config` with only `scale` set, a fresh renderer per call);
`include/docling_pdf.hpp:549-564,682-688`; `src/python/native.cpp:786-801,831-838`;
`rust/docling-pdf/src/page.rs:217-221,616-617`; spec §7, §9.

### 1.2 What 4c adds (every row in all four languages unless marked)

| Plan item | Core today | 4c adds | Sub-step |
|---|---|---|---|
| **`RenderConfig`** per call | `pdflib::render_config` (`src/render/config.h:24-117`), validated by `validate_render_config` (`:149-190`), canvas by `resolve_canvas_size` (`:213-252`) | a value type in every language; `render(cfg)` beside `render(scale)` (A1, b7) | 4c.1 |
| scale **or** canvas size | both in `render_config`; legacy `get_image(scale=…, canvas_size=…)` (`docling_pdf/pdf_parser.py:1312-1350`) | both forms, mutually exclusive as today | 4c.1 |
| **native crop** | PIL crop of the full render (`pdf_parser.py:1294-1310`) | `crop: Rect` in the cell frame, cut natively (b8) | 4c.1 |
| pixel format | RGBA8 only (`DPDF_PIXEL_RGBA8`, spec §9) | as A3 | 4c.1 |
| **eager render** in the worker | only the legacy renderer engine (`src/engine/docling_threaded_renderer.h:147-176`); the C ABI uses the parser engine (`docling_pdf.cpp:105-111`), which never renders | an optional eager `RenderConfig` per request, rendered in the parser engine's worker after finalization (b2–b6) | 4c.1 |
| **reduced-resolution contract** | `bitmap_target_pixels_per_unit` (`src/parse/config.h:75-89`), `codec_reduction_shift` (`src/parse/pdf_states/bitmap.h:110-158`), redecoder (`bitmap.h:584-671`, `render_instructions.h:934-969`), used by the renderer (`blend2d_renderer.h:3790-3799`) | the C layer sets the target from the eager scale (b3); one TSV contract row | 4c.1 |
| render timings | the renderer engine merges `render_page.*` keys into the page timings (`docling_threaded_renderer.h:170-176`) | the same for the eager render (b6) | 4c.1 |
| same-page concurrency | spec §1.4: "one page is used by one thread at a time until the closure audit (4c) certifies it"; Rust `Page` not `Sync`/`Clone` (L62 (b)) | TSan certification, then the rule is lifted (b9) | 4c.1 (C/C++), 4c.4 (Rust) |
| **`keep_image_bytes`** | legacy `include_bitmap_bytes` → `extract_bitmap_pixels` (`pdf_parser.py:494-503`); the C ABI sets it from `renderable` only (`docling_pdf.cpp:913-914`) | per-request decode option, default false (D-R5) (b12) | 4c.2 |
| **`EncodedImage`** | `page_item<PAGE_IMAGE>::get_image_format`, `get_pil_mode`, `get_image_as_bytes` (`page_image.h:375-607`) | handle family: format enum, colour model enum, size, bits per component, placement box, bytes (A2, b13) | 4c.2 |
| `encoded_images()` without `keep_image_bytes` | — | `MISSING_CONTENT` | 4c.2 |
| closure audit §8 item 2 (render caches) | deferred by 3a.3 (`review/step3a3-implementation-report.md` §5) | certified in place, written reasons (§3.7) | 4c.2 (report text) |
| `RenderContext` | — | **none** (L62 (4); measured, §3.7) | — |

### 1.3 Pushed out of 4c (each has a home)

- A public `RenderContext`: only for a measured need, ABI-additive later (L62 (4)); none measured (§3.7).
- Pillow as an optional extra (O10): **5b**, when the legacy parser goes (§3.10).
- Merging or deleting the renderer engine: **5b**, with its last legacy caller (§3.9).
- Usable images for the 9 % of placements the legacy bytes fail on (JBIG2, CCITT, non-8-bit and `/Indexed` Flate,
  …): post-v1, B35 (§9 F2), unless A2 (iii) is chosen.
- Blend modes on win_arm64 (B2): post-v1 (L42); it touches the Blend2D fork and needs the VM.
- Inline images defiltered on parse-only pages (B34): post-v1, unchanged.
- Editor-path render (`docling_editor.h:1118-1175`): **4e**.

---

## 2. What Docling and the legacy path consume today

**Docling at `4335cd36`**, `docling/backend/docling_parse_backend.py` unless named:

| Read | Where | 4c row |
|---|---|---|
| eager render: `RenderConfig(); scale = render_scale` (default 1.0) when `render_pages` (default true) | `:379-403`; options `docling/datamodel/backend_options.py:386-399` | eager `RenderConfig` on the request (b2) |
| `get_image(scale=scale, cropbox=cropbox).convert("RGB")` | `:331-339` | `render(cfg)` with scale and crop; RGBA8 → RGB in the adapter (A3) |
| a page-image cache per scale; cropped requests go to the backend each time | `docling/datamodel/base_models.py:625-651` | — (Docling's side) |
| OCR: `get_page_image(scale=self.scale, cropbox=ocr_rect)` once **per OCR rectangle** | `docling/models/stages/ocr/easyocr_model.py:328`, and the same in 7 more OCR models | native crop; see the cache note below |
| "rendered=False" pages raise on `get_page_image` | `:331-338` | `MISSING_CONTENT` (non-renderable page) |
| `include_bitmap_bytes=include_bitmap_images` (default false) | `:105,124-127,397`; `backend_options.py:343-351` | `keep_image_bytes` (b12) |
| `bitmap_resources[i].image.pil_image` in `get_embedded_image` (the native PDF pipeline) | `:210-258` | `encoded_images()` plus the adapter's PIL decode (A2) |
| `get_bitmap_rects` (`bitmap_resources[i].rect`) | `:195-208` | `IMAGES` table (4b, done) |
| `compute_shapes=self._render_pages` | `:396` | `keep_shapes` (4b, done) |

**The legacy path** (`docling_pdf/pdf_parser.py`):

- `get_image()` with no argument returns the eager image; with a `scale` within half a pixel of the eager scale
  (`_scale_abs_tolerance`, `:1233-1236`) or the same canvas size (`:1345`) it returns the eager image too; otherwise
  it re-renders through `render_image(render_config)` (`:1262-1292`; `app/pybind_parse.cpp:830-851`: a fresh
  `renderer<BLEND2D>(config)` per call, GIL released), then crops with PIL.
- **It keeps the last non-default render for cropped requests** (`_scaled_image`, `:1019-1023,1262-1278`), so
  Docling's OCR loop renders a page once at scale 3 and crops it many times. A native crop without a page-held cache
  renders the page once per crop. Docling's adapter should render once per (page, scale) and slice the `Image`
  (a zero-copy `np.asarray(image.pixels)[t:b, l:r]`); that is Docling's side (L3) and goes into the migration notes
  (b17). Rendering only the crop region would make each crop cheap, but changes how the canvas is set up; see §3.3.
- The crop maps the box with `page_width`/`page_height`, the parse frame (`:1294-1310`, `:1033`), while the canvas
  is always the crop box. With `page_boundary` = media box that mis-maps (B37, pre-existing).
- `RenderConfig` exposes every `render_config` field (`pdf_parser.py:1359-1395`); callers in the repo set scale,
  canvas size and content switches (`scripts/benchmarking/run_quality_benchmarking.py:315-331`,
  `scripts/inspect_rendering.py:80-82`, several tests).
- Bitmap resources (`:749-830`): invisible placements dropped; the visible box when clipped; bytes from
  `get_image_as_bytes()`; `jpeg`/`jp2` through `PIL.Image.open`, `raw`/`jbig2` through `PIL.Image.frombytes(mode,
  (w, h), bytes)` with `get_pil_mode()`; converted to RGBA; `dpi = round(w * 72 / box width)`; any failure gives a
  placeholder.

**What the legacy bitmap bytes give Docling** (probe 4, all 4,686 corpus pages, 49 s, every placement including
invisible ones):

| `get_image_format` / `get_pil_mode` | usable | no usable image | why not |
|---|---|---|---|
| `jpeg` / RGB | 6,093 | 646 | empty bytes: the Flate → JPEG re-encode failed |
| `jpeg` / L, CMYK, 1 | 232 | 87 | 77 unreadable JPEG bytes, 10 empty |
| `jp2` / any | 22 | 0 | |
| `jbig2` / 1, L | 0 | **23** | the codec bytes (QPDF cannot invert JBIG2), handed to `frombytes` |
| `raw` / 1 | 11,426 | 191 | size mismatch (CCITT codec bytes, other bit depths) |
| `raw` / L, RGB | 99 | 824 | size mismatch (CCITT, bits per component ≠ 8, `/Indexed`) |
| **total** | **17,872** | **1,771 (9.0 %)** | |

---

## 3. Design points

### 3.1 Eager render: where and how (b2–b6)

- **Where.** The plan's eager render happens in the worker before the page is queued (plan §5, §8). The C ABI's
  parser owns one `docling_threaded_parser` (`docling_pdf.cpp:105-111`), which never renders. The renderer engine
  renders every page of every request with one engine-wide `render_config` (`docling_threaded_renderer.h:15-81`), so
  it cannot serve a run where page 1 is parse-only and page 5 renders. Rendering in `dpdf_run_next` would run on the
  caller's thread and lose the parallelism.
- **Minimal change:** `docling::run_request` (`docling_threaded_base.h:67-72`) gains an optional
  `std::shared_ptr<const pdflib::render_config> eager` (null = none). After `finalize()`
  (`docling_threaded_parser.h:94`), when `eager` is set, the parser worker renders the finished storage's
  instructions, stores the canvas in the result, and merges the renderer's timings into the storage's timings.
  Rendering from the finished storage is the path every later `render(cfg)` takes, and 3a.3 proved the two equal
  (§5 of its report). The result type gains `image_data`/`image_shape` (today only on `page_render_result`,
  `docling_threaded_results.h:44-56`).
- **Caches** (as the renderer engine, `docling_threaded_renderer.h:39-46,86-95`): the process-wide
  `blend2d_font_resolver::default_resolver()` (the one caller-side renders already use), one engine-level
  `blend2d_embedded_font_cache` shared by the workers, and per-worker FreeType, glyph-box and canvas caches created
  at worker start (cheap when unused: an empty map, an `FT_Init_FreeType`, an empty `BLImage`).
- **The renderer engine is not touched** (b2): it serves `_threaded_pdf_renderer`, `run_scaling` and the probes
  until 5b. The new block is about 20 lines of calls into the same renderer API. A shared helper would edit a legacy
  file to save those 20 lines (L70).
- **Request rules** (b3): an eager config needs `renderable` (otherwise `INVALID_ARGUMENT` at `dpdf_run_create`, as
  `keep_shapes` off), because a page with an image but no render closure needs new code that drops samples after
  rendering (§3.8); an eager config with a crop is `INVALID_ARGUMENT` (the eager image is the page image). The C
  layer sets `bitmap_target_pixels_per_unit = eager.scale` for the scale form and leaves it at 0 for the
  canvas-size form, exactly as the renderer engine does (`docling_threaded_renderer.h:68-80`); the target stays
  derived, not an option (D-N7, L70's "render-internal").
- **Reuse** (b4): the page keeps the eager image and its config. `render(cfg)` returns that image (no render, the
  same shared buffer) when `cfg` resolves to the same canvas size (`resolve_canvas_size`) and every other option and
  the format are equal; with a crop it cuts from it. Equal canvas size is legacy's half-pixel scale tolerance stated
  on pixels, with no float comparison.
- **Timings** (b6): the eager render's `render_page.*` keys appear in `TIMINGS` (spec §8.6: "Render timings come
  with 4c"); caller-side renders change nothing on the page.

### 3.2 `RenderConfig` and `render(cfg)` (A1, A3, b7)

- **Shape.** C has no public structs (plan §3 rule 4), so `dpdf_render_config_t` is a handle like `dpdf_request_t`:
  `dpdf_render_config_create`, one `dpdf_render_config_set_<option>` per option, `dpdf_render_config_release`;
  `dpdf_page_render_with_config(page, cfg, out, err)`; `dpdf_request_set_eager_render(request, cfg, err)` copies it.
  `dpdf_page_render(page, scale, …)` stays as the shorthand (no deletion, L60). C++: a `RenderConfig` struct with
  public fields and `Image render(const RenderConfig&)`. Python: a `RenderConfig` class (keyword constructor,
  attributes) and `render(scale_or_config)`; the factories take `eager=RenderConfig(…)` keyword-only. Rust: a
  `RenderConfig` struct with public fields and `Default`, `render_with(&RenderConfig)`, a `.eager(RenderConfig)`
  request builder.
- **Fields** (A1): `scale`, or `canvas_width`/`canvas_height` (one may be omitted, the other derived, as
  `resolve_canvas_size`), `crop`, `format`, and per A1 the content and fidelity switches of `render_config`.
  Validation is `validate_render_config` (`render/config.h:149-190`) mapped to `INVALID_ARGUMENT`; a crop that is
  not finite, inverted or empty after clamping is `INVALID_ARGUMENT`.
- **Cost of A1 (i):** about 19 setters in C (17 fields, crop, format), struct fields in C++ and Rust, keywords in Python; the TSV reuses 4b.2's
  generic `name=value` mechanism (L74 D4), so the runners gain no per-option verb.

### 3.3 Native crop (b8)

- A crop is a `Rect` in the cell frame (bottom-left origin, after `/Rotate`, the frame of `intersects` and the
  tables). The C layer maps it to canvas pixels through the page's crop box (the canvas is always the crop box,
  `blend2d_renderer.h:2184-2220`), flips y, rounds each edge to the nearest pixel and clamps, as legacy does, and
  copies those rows into the new `Image` (one copy of the region, named in spec §1.4). This also fixes the
  media-box case (B37) for the new API, because it maps through the crop box instead of the page size.
- The full page is rendered, then cut, which is legacy's semantics and pixels exactly. **Region rendering**
  (a canvas sized to the crop, with a moved origin) would make each OCR crop cheap, but changes the canvas setup and
  is not guaranteed pixel-equal at the cut edges (soft-mask planes and pattern tiles are sized to the canvas). That is
  new capability, not a port (L70); post-v1 if a caller measures a need.
- No page-held cache of the last render: a `Page` stays immutable and safe across threads (b9). The caller holds the
  `Image` it wants to cut again (b17).

### 3.4 The reduced-resolution contract (plan §14 4c exit)

- **The contract holds today, exactly, on the legacy pipeline** (probe 2): eager scale 1, then `get_image(scale=2)`,
  equals eager scale 2 with max pixel difference 0 on all three pages tried (a reduced JPEG in 71fcd26c p1 and
  14445963425523837694 p1). "A render decoded at the finer target" means eager at the finer scale. A full-resolution
  decode differs: 14445963425523837694 p1 eager 2 against the C ABI's full-resolution `render(2)` has max difference
  163, mean 0.16. The reduction changes pixels by design (`config.h:79-83`).
- **Why it holds:** the redecoder captures the `page_image` by value with its shared encoded buffers
  (`bitmap.h:653-666`, certified by 3a.3), decodes again whenever a finer render needs it
  (`render_instructions.h:949-969`), and a coarser render reuses the stored samples.
- **4c's work:** set the target from the eager scale (§3.1), plus one TSV row. The row needs a fixture page with an
  oversampled `/DCTDecode` image: `make_fixtures.py` writes a noise JPEG with Pillow (a dev dependency), as
  `tests/test_unit_rerender_reduced_bitmaps.py:23-44` does. New verb `render_after_eager page coarse fine` → `equal`:
  run A eager at `coarse`, then `render(fine)`; run B eager at `fine`; compare the two byte for byte within one
  process. It checks API behaviour (L63 rule 1), and comparing within one process avoids the cross-platform image
  hash the spec rules out.
- **Today on the C ABI** a renderable page decodes every image at full resolution (no target is set), so
  `render(1.0)` of 71fcd26c p1 costs 145–190 ms, against 64 ms for the legacy eager render at the reduced
  resolution (probe 3). Eager render brings the reduction to the new path; nothing else changes.

### 3.5 `Image` and pixel formats (A3)

- `Image` is done (§1.1). Docling converts every page image to RGB (`docling_parse_backend.py:339`). An RGB8 format
  would save that copy, at one conversion loop in the C layer and a format argument in four languages. It is new
  capability: legacy renders RGBA only (`docling_threaded_results.h:51-53`). A3 recommends RGBA8 only; the enum is
  already there for adding formats later without an ABI break.

### 3.6 `keep_image_bytes` and `EncodedImage` (A2, b12, b13)

- **`keep_image_bytes`** (default false, D-R5): a per-request decode option. The C layer sets
  `extract_bitmap_pixels = renderable or keep_image_bytes` (`docling_pdf.cpp:914`). `encoded_images()` without it is
  `MISSING_CONTENT`, also on a renderable page, which holds the bytes anyway. One rule, as for every other switch.
  As in legacy, `keep_image_bytes` on a parse-only page also decodes and keeps the render samples, because the
  decoder decodes whatever stream data it loaded (`bitmap.h:428-431,584-617`). Changing that would change decode
  code (L70).
- **Shape.** C: `dpdf_page_encoded_image(page, size_t index, dpdf_encoded_image_t** out, err)` by `IMAGES` row (every
  placement, visible or not; the count is that table's `row_count`), `dpdf_encoded_image_info` (format, colour model,
  width, height, bits per component, placement box `x0…y1`), `dpdf_encoded_image_bytes(img, const uint8_t**,
  size_t*)`, `retain`/`release` (plan §9.1's `encoded_image info / bytes`). C++/Python/Rust:
  `encoded_images()` returns the list, plus an indexed accessor; Python `bytes` is a read-only memoryview that
  retains the handle (L56). The bytes are built on the call (a copy; the Flate → JPEG re-encode and the JPEG /Decode
  correction cost an encode per image), and they belong to the handle, so they outlive the page.
- **Bytes and enums (A2 (i)).** The bytes are what `get_image_as_bytes` returns today (`page_image.h:437-607`), and
  the native enums say truthfully what those bytes are:
  - `JPEG`: `/DCTDecode` passed through or corrected, **and** Flate-only images re-encoded to JPEG (legacy's
    `"jpeg"` for Flate, `:388-394`);
  - `JPX`: passed through;
  - `JBIG2`: the codec bytes, without `/JBIG2Globals` (legacy's `"jbig2"`);
  - `CCITT`: the codec bytes. Legacy calls them `"raw"`, because QPDF cannot invert CCITT and `decoded_stream_data`
    is empty (`page_xobject_image.h:1137-1160`), so the fallback is the codec bytes (`:589-600`);
  - `RAW`: the QPDF-defiltered samples (RunLength, LZW or no filter, without Flate).

  The colour model enum is `GRAY | RGB | CMYK | BILEVEL | OTHER`; legacy's unknown spaces (`/Indexed`, `/Lab`,
  Separation) say `"RGB"` with a warning (`:400-435`), the enum says `OTHER`. No PIL strings in native types
  (plan §4).
- **What the honest enums fix and what they leave.** They stop handing a consumer CCITT codec bytes labelled raw.
  They do not make the 9 % of failing placements usable (§2). Making those usable needs the render decoder's samples
  (`decode_samples`, which draws every format correctly), which is A2 (iii), new capability. Recommended: B35,
  post-v1.

### 3.7 Closure audit §8 item 2 and `RenderContext` (L62 (4))

3a.3 left exactly these to 4c (`review/step3a3-implementation-report.md` §5, rows "process-wide font cache" and
"thread_local CMYK memo"). Both are certified **in place**, with no code change:

- **CMYK memo** (`blend2d_renderer.h:1656-1715`). It memoises a pure function of the four sample bytes and the
  convention. It stores only results that survive the 3-byte round trip (`storable`, `:1695-1707`), so a hit returns
  exactly what recomputing returns, and it cannot change a pixel. It holds no page data and no pointer: a key is the
  sample bytes, and nothing a finished page owns is read through it. The arrays are plain zero-initialised
  `thread_local` arrays with no destructor, so it has no lifetime and no teardown order (the MinGW TLS reason for
  moving it went with MinGW in 2e). Each thread that renders pays a fixed 48 KB, caller threads included. A page
  rendered on any thread, at any time, after every other object is gone, reads correct values: it is a pure
  per-thread cache.
- **System-font cache and resolver** (`freetype_font_cache::default_cache()`, `freetype_font_cache.h:67-72,209-214`;
  `blend2d_font_resolver::default_resolver()`, `blend2d_font_resolver.h:45-46,307-316`;
  `blend2d_renderer.h:291-297`). They are function-local statics (thread-safe initialisation) that live until
  process exit. The FreeType cache does every mutation under `mutex_` (`:256-421`). The resolver builds its index
  once under `call_once` and guards its caches with `shared_mutex`es (`:280-296`). Both hold **system font files
  only**, never page data, so they outlive any page and no page dangles into them. A finished page's render reads them
  exactly as the eager render and the legacy re-render do. **Caveat (B36, pre-existing):** the FreeType cache opens at
  most 24 system files and then refuses new ones without evicting (`:197-206,546-571`). A page whose system font only
  FreeType can draw can therefore render differently in a process that already opened 24 such files. Legacy has the
  same behaviour.
- **Not owned by the page, per call** (unchanged since 3a.3): embedded-font, FreeType and glyph-box caches and the
  canvas pool are created per renderer (`blend2d_renderer.h:1953-1961`) or per worker.
- **No public `RenderContext`** (L62 (4)). The only reason for one is to reuse caches across caller-side renders.
  Measured (probe 3, 71fcd26c p1, the heaviest probe page): the eager worker render 64.0 ms; a legacy re-render at
  the same resolution with fresh per-call caches 100.5 ms the first time in the process (consistent with the first
  warm of the process-wide resolver; not traced), then 63.1 and 64.3 ms. Per-call caches cost nothing measurable after the first render of the process, and the legacy
  re-render path is built the same way (`app/pybind_parse.cpp:833`). Plan §4's `render(cfg, RenderContext&)`,
  §9.1's `render_with_context` and `render_ctx` are dropped (§8).
- **Same-page concurrency** (spec §1.4, §1.10; L62 (b)). A render builds its own renderer, reads the instructions
  without writing them (no render function assigns to an instruction; `redecoded_for` is `const` and returns a copy;
  soft-mask planes live in the renderer, `blend2d_renderer.h:244`), and takes only the locked process caches. Text
  and column indices are `call_once` (4b.2). Probe 1: 96 renders on 8 threads per page, scales 1 and 2 (the
  redecoder path), on 5 pages: every one equals the serial render, with no crash. 4c.1 certifies it under TSan
  (render at two scales, text, table opens and queries on one page from 4 threads; and a 4-worker run with eager
  render). Then spec §1.4 drops "one page is used by one thread at a time", and Rust's `Page` becomes
  `Clone + Send + Sync` (4c.4).
- **Remaining closure items:** §8 item 1 (editor-path buffers) and item 5 (editor path) stay 4e. With the above, the
  parser-path audit is complete.

### 3.8 L47 (3): decoded samples or only encoded bytes on finished pages

Numbers (`review/step3a2-implementation-report.md` §7: bo767, every 25th page, 2,190 pages, eager scale 1, the
renderer engine):

| Per page | Bytes |
|---|---|
| retained in total | 7,087,919 |
| decoded bitmap samples (`bitmap_instruction` data and alpha) | **3,365,062 (47.5 %)** |
| `page_images` stream bytes (raw, codec, decoded `Buffer`s, shared with the redecoders) | 752,709 |
| eager image (held separately) | 1,984,901 |

- **(a) Keep the samples (today).** Every render after the eager one at or below the eager resolution reuses them
  (Docling's `scale=1` reads). A finer render decodes the reduced images again. The contract holds (§3.4).
- **(b) Keep only the encoded bytes and decode on each render.** About 3.4 MB less per page. The contract would hold
  trivially, since every render decodes at its own target. But every later render decodes all of the page's images
  again. Docling's OCR crops at scale 3 already do that today; its many `scale=1` reads would newly do it too. It also
  needs new code: a bitmap instruction without samples, and decoding during render without writing to the shared
  page (b9).
- **(c) Drop the samples after the eager render on non-renderable pages.** It saves the same on eager-only pages, but
  Docling's pages are all renderable (OCR re-renders), and it needs the same new code.
- **Recommendation: (a), no change** (host, b11). The memory is bounded by what the caller holds and by
  `max_pending_results`, exactly as on the legacy path. (b) and (c) are new render-pipeline code with no consumer that
  asks for them (L70). A smaller lever exists, and it is not taken either: `keep_image_bytes` on a parse-only page
  decodes samples no one draws (§3.6), as legacy does.

### 3.9 Parser/renderer split (L60) and B23

- 4c **does not need** to merge the engines: eager render is a per-request option of the engine the C ABI already
  uses (§3.1). The renderer engine keeps its callers (`_threaded_pdf_renderer`, `app/run_scaling.cpp:351`,
  `tests/cpp/probe_retained_memory.cpp:61-69`, the legacy tests) and is not touched. Merging or deleting it belongs
  to **5b**, when its pybind11 caller goes (plan §12.3's 4a row; §8).
- **B23** (the renderer applies `extract_*`/`bitmap_target_pixels_per_unit` only to its engine config,
  `docling_threaded_renderer.h:62-80`) stays **unreachable**. The new API never hands the renderer engine a
  per-request config, and the C layer applies the same three overrides per request itself (`docling_pdf.cpp:912-914`
  plus the target, §3.1). B23 stays in the backlog. It becomes 4c's to fix only if the host chose to route eager
  render through the renderer engine (not recommended).

### 3.10 O10: Pillow as an optional extra

Not decidable in 4c. Pillow is imported unconditionally by the legacy parser (`docling_pdf/pdf_parser.py`) and by
the editor's image import (`docling_pdf/pdf_editor.py`, `_pdf_images.py`, `_pdf_document.py`), and both live until
5b and 4e/4f. `_native` needs no Pillow, because `Image.pixels` is a memoryview (L56). **Recommendation (host,
b14):** revisit O10 in 5b. Add no `to_pil()` in 4c: it is one `PIL.Image.frombuffer` line in the caller, no caller
in the repo needs it, and adding it now would give `_native` a Pillow path before O10 is decided.

### 3.11 Windows (L62 (3))

4c changes no MSVC-specific code or packaging. The exports are wildcards (`src/capi/docling_pdf.exp`,
`docling_pdf.map`; `DPDF_API` marks the functions on Windows, `CMakeLists.txt:320-334`). The new code is portable
C++ in the C layer and the parser worker. The CMYK memo's `thread_local` is unchanged. **No VM session**; reports
say "MSVC: not verified" and Windows is verified at 5c. B2 (win_arm64 blend modes) is not 4c's (L42).

---

## 4. What 4c must not touch

- `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe` (L60 A5).
- The renderer engine (`docling_threaded_renderer.h`) and the split (§3.9); the renderer (`blend2d_renderer.h`), its
  caches and the CMYK memo (certified in place); the redecoder and `codec_reduction_shift`;
  `page_item<PAGE_IMAGE>::get_image_as_bytes`/`get_image_format` (ported as they are; the enums are mapped in the C
  layer).
- The legacy path until 5b: `PageParseResult.get_image`, `_crop_image`, `_scaled_image`, `RenderConfig` and
  `ContentConfig` in `pdf_parser.py`; the pybind11 `render_image`, `PdfImage` bindings.
- The editor's render path (4e); the regression truth (5a); the Blend2D fork (B2); inline-image decoding (B34).
- No deletions except what the new API replaces (L60); `dpdf_page_render(scale)` stays.
- **Core changes are limited to:** `run_request` gains the eager config; the parser worker's eager block and its
  caches; the result type carries the eager image.

---

## 5. Verification (L40, L62 (3), L63)

**Conformance.** One new fixture, `images.pdf`, written by `make_fixtures.py` with `tests/pdf_builder.py` and Pillow.
It holds an oversampled noise `/DCTDecode` image (the contract), a small Flate image and a RunLength image (the
`EncodedImage` formats), each placed once. `slice.pdf` and `content.pdf` stay as they are (existing rows keep
their values). CCITT and JBIG2 are not in the TSV (no encoder in the dev tooling). The corpus parity run covers them.

New verbs (L63 rule 1: each checks API behaviour); render options reuse the generic `name=value` args:

| Verb | Checks |
|---|---|
| `render` (extended) | page, a `RenderConfig` as `name=value` (`scale`, `canvas_width`/`canvas_height`, `crop=x0,y0,x1,y1`, A1 switches) → width, height, stride; `INVALID_ARGUMENT` cases (both forms, bad crop) |
| `pixel` (extended) | the same config → one pixel (crop offsets checked on the rotated page) |
| `eager` | eager config on the request → the eager image's size; `render(same cfg)` equals it byte for byte; `TIMINGS` has a `render_page` key; eager without `renderable` and eager with a crop → `invalid_argument` |
| `render_after_eager` | page, coarse, fine → `equal` (§3.4) |
| `encoded` | page, row → format, colour model, width, height, bits per component, byte count; `keep_image_bytes=0` → `missing_content` |
| `view_after_release` (extended) | the eager image and an `EncodedImage`'s bytes, read after page, run, parser and source are released |

**Per sub-step:**

| Sub-step | Checkpoint commits | End of sub-step, once |
|---|---|---|
| 4c.1 | build + `c_consumer`, `sdk_conformance` | ctest both builds (`/tmp/step3b1/build-native` 12/12, `build-py` 20/20 at 4b), new rows in C and C++; **macOS TSan once** (§3.7: one page from 4 threads, and an eager-render run with 4 workers), with a bite (the case must fail when the page or the eager cache is made to write, for example a non-atomic counter on the instructions) |
| 4c.2 | build + the two runners | ctest both builds; **macOS ASan/UBSan once** over `c_consumer` and `sdk_conformance` (new lifetime code: the eager image shared by page and `Image`, crop copies, `EncodedImage` bytes after release; the 4a.2/4b.2 route) |
| 4c.3 | `uv sync --reinstall-package docling-pdf` + `test_unit_native_conformance.py` (check `_native` is newer than `native.cpp`, B29) | the new rows in Python; view-lifetime tests for `EncodedImage.bytes` and the eager `Image`; stub regenerated and drift-clean; **the corpus parity run once** (below) |
| 4c.4 | `cargo +1.100.1 test` (bindgen output regenerated once in the `ubuntu:noble` container, as 4b.4) | `cargo +1.75.0 test`, `fmt --check`, `clippy --all-targets`, a `compile_fail`/static check that `Page: Clone + Sync`; then once on macOS: the **whole** `uv run --no-sync pytest tests` (4b baseline 1524 passed / 2 known failures / 16 skipped of 1542; it includes `test_regression_threaded_render.py`, the legacy render regression on the corpus), ctest both builds, `uv run pre-commit run --all-files` |

**The render regression once through the common engine (L62 (3)).**
- The existing harness, `test_regression_threaded_render.py::test_rendered_pages_match_groundtruth`
  (`:695-770`), drives the legacy renderer engine and stays as it is. It runs in 4c.4's whole suite, and it is
  unaffected because that engine is untouched.
- The new path gets the same one-language corpus run as 4b: 4c.3 extends the opt-in
  `tests/test_regression_native_parity.py` (`DOCLING_PDF_TEST_NATIVE_PARITY=1`, over `REGRESSION_PAGE_SELECTION`). Per
  page, it compares **exactly**, against the legacy pipeline of the same engine:
  - `_native` eager scale 1 against the legacy eager scale 1;
  - `_native` `render(2)` after eager 1 against the legacy eager scale 2 (the contract on the corpus);
  - `render` with a crop against the legacy PIL crop;
  - for `keep_image_bytes` pages, every `EncodedImage`'s bytes against `get_image_as_bytes()`, and its enums
    against the mapped legacy strings.

  The legacy side is itself gated by the render groundtruth, so exact parity is "render regression green" for the new
  path, and a wrong mapping fails it (bite: a deliberately wrong crop rounding or a dropped target).
- Python only; the other languages share the C ABI and the TSV covers them.

**Not run in 4c** (L62 (3)): no Windows VM; no RHEL replay; no four-language corpus runs; no Python sanitizer run
(the new views use 3c's owner mechanism, proven under ASan in 3c.3/3c.4). "Linux: not verified" except the bindgen
container.

---

## 6. Proposed split

| Sub-step | Scope | Exit |
|---|---|---|
| **4c.1** render, C/C++ | `dpdf_render_config_t` + setters (A1), `dpdf_page_render_with_config`, crop (b8), formats (A3), `dpdf_request_set_eager_render`; parser-engine eager block, its caches and result field (b2–b6); target from eager scale; C++ `RenderConfig`; spec §1.4 (blocking: first render builds the system font index; crop renders the whole page; same-page concurrency), §6.1, §7, §8.6, §9; TSV rows `render`/`pixel`/`eager`/`render_after_eager`; TSan | rows pass in C and C++; TSan clean with the bite failing; ctest both builds |
| **4c.2** images, C/C++ | `keep_image_bytes`, `dpdf_encoded_image_t` family (A2, b13), `images.pdf`, `encoded` and `view_after_release` rows, spec §8.3/§9/§11, the closure-audit text (§3.7) in the report; ASan/UBSan | rows pass in C and C++; sanitizers clean; ctest both builds |
| **4c.3** Python | `RenderConfig`, `render(scale_or_config)`, `eager=`, `keep_image_bytes=`, `EncodedImage` (bytes memoryview), `PixelFormat`/`ImageFormat`/`ColorModel` enums; stub; the parity run | all rows in Python; parity 0 mismatches with its bite; stub drift-clean |
| **4c.4** Rust + final | bindgen regeneration, `RenderConfig`, `render_with`, `.eager`, `EncodedImage`, enums, `Page: Clone + Sync`; final checks of §5 | all rows in Rust on both toolchains; whole suite at baseline + new tests; pre-commit green |

Sized by context, as 4b: C/C++ split in two (render touches the engine and the C layer, images touch the C layer and
a fixture), then Python, then Rust. One Codex review after 4c.4 (HOST-PROMPT rule 4).

---

## 7. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | Which **render options** `RenderConfig` exposes | (i) geometry (`scale` or canvas size), `crop`, `format`, **and** every other `render_config` field except the worker cache size: content switches (`render_text`, `render_shapes`, `render_shadings`), fidelity switches (`render_non_rect_clip_masks`, `render_soft_masks`, `min_stroke_width`, `resolve_fonts`, `use_embedded_fonts`, `font_similarity_cutoff`, `fit_glyph_bbox_to_target`) and debug overlays (`draw_text_bbox`, `draw_text_basepoint`, `display_widgets`, `color_widgets`); (ii) only geometry, `crop`, `format` (what Docling and legacy `get_image` use) | **(i)**, the same reasoning as 4b's A2 (L70: docling-pdf is a standalone product; legacy `RenderConfig` exposes all of them, and the quality benchmark and inspection scripts set them). Not exposed: `glyph_bbox_cache_capacity` (cache sizing). Cost about 19 C setters (17 fields, crop, format); no engine change; the TSV uses the generic `name=value` args. |
| A2 | What **`EncodedImage` bytes** are, including filter-only encodings (A §5) | (i) today's `get_image_as_bytes` bytes (JPEG passthrough or corrected, JPX passthrough, Flate-only re-encoded to JPEG, RunLength/LZW/none as defiltered samples, JBIG2/CCITT codec bytes), with honest native enums `JPEG\|JPX\|JBIG2\|CCITT\|RAW` and `GRAY\|RGB\|CMYK\|BILEVEL\|OTHER`; (ii) stored bytes only: codec bytes with transport filters undone, or the defiltered samples, with no re-encode and no JPEG correction; (iii) also decoded pixels per placement from the render decoder | **(i)**. It is the port: Docling's figure images keep their exact bytes, and the parity run can prove that. (ii) changes what Docling gets for every Flate image and every corrected JPEG. (iii) would make the 9 % of failing placements usable (§2), but it is new capability: B35, post-v1. |
| A3 | **Pixel formats** of `Image` | (i) RGBA8 only (today); (ii) also RGB8 (Docling converts every page) | **(i)**. Legacy renders only RGBA (L70); the format enum lets RGB8 come later without an ABI break. |

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Four sub-steps, reviewed together (§6) | sized by context, as 4b |
| b2 | Eager render is a per-request option of the parser engine, rendered from the finished storage in the worker; the renderer engine is not touched and not merged (L60) | the engine the C ABI uses; no legacy file edited; the split question moves to 5b |
| b3 | Eager needs `renderable`; eager with a crop is refused; the decode target is derived from the eager scale (canvas form: full resolution), not exposed (D-N7) | no sample-dropping code; the renderer engine's own rule |
| b4 | `render(cfg)` returns the eager image when the canvas size and every option match; a crop cuts from it | legacy reuse, stated exactly on pixels |
| b5 | Eager caches: process resolver, one engine-level embedded font cache, per-worker FreeType/glyph/canvas | as the renderer engine; the caller-side resolver is the same object |
| b6 | Eager render timings merge into `TIMINGS`; caller renders do not touch the page | spec §8.6; the page stays immutable |
| b7 | `dpdf_render_config_t` handle with setters; `dpdf_page_render_with_config`; `dpdf_request_set_eager_render` copies; `dpdf_page_render(scale)` stays | plan §3 rule 4 (no public structs); the `dpdf_request_t` pattern; no deletion (L60) |
| b8 | Native crop: `Rect` in the cell frame, mapped through the crop box, legacy rounding, empty → `INVALID_ARGUMENT`, one copy of the region; no page-held cache; no region rendering | legacy pixels exactly; fixes B37 for the new API; region rendering is new capability |
| b9 | Same-page concurrency certified under TSan in 4c.1; then spec §1.4 is lifted and Rust `Page: Clone + Sync` (4c.4) | spec §1.4 and L62 (b) defer it to 4c; Python already reaches it (F1) |
| b10 | CMYK memo and system-font cache certified in place (§3.7); no public `RenderContext`; plan §4/§9.1 lose `render(cfg, ctx)`, `render_with_context`, `render_ctx` | L62 (4); measured: per-call caches cost what the eager worker pays |
| b11 | L47 (3): keep decoded samples on finished pages (§3.8) | the contract holds as is; the alternatives are new render-pipeline code for no consumer (L70) |
| b12 | `keep_image_bytes` per-request option, default false; sets `extract_bitmap_pixels`; `encoded_images()` needs it, else `MISSING_CONTENT`, also on renderable pages | D-R5; one rule per switch (plan §5) |
| b13 | `EncodedImage` per `IMAGES` row (all placements), built on the call, bytes owned by the handle; C indexed getter, other languages a list plus an indexed accessor | aligned with the table; lazy (a re-encode costs per image); outlives the page |
| b14 | O10 revisited in 5b; no `to_pil()` in 4c | Pillow stays required by the legacy parser and the editor; `pixels` already needs no Pillow |
| b15 | No Windows VM, no RHEL replay; the Ubuntu container only for bindgen in 4c.4 | §3.11; L62 (3); the 4b.4 route |
| b16 | Corpus parity run once in Python, exact against the legacy pipeline (§5); the legacy render regression runs in the final whole suite | L62 (3); exact parity is stronger than the image tolerance |
| b17 | Docling migration notes (plan §11) gain: render once per (page, scale) and slice the `Image` for OCR crops (legacy's `_scaled_image` cache does not exist natively); `encoded_images()` includes invisible placements (filter on `is_visible`, use the visible box); `dpi` is the adapter's; convert RGBA → RGB in the adapter; JBIG2/CCITT give no PIL image (as today) | Docling owns the adapter (L3) |

---

## 8. Plan text that is overclaimed, over-cautious or misplaced

1. **Plan §4 `render(const RenderConfig&, RenderContext&)`, §9.1 `render_with_context` and `render_ctx create /
   release`, §4's `RenderContext` row, §8's "(worker RenderContext)":** superseded by L62 (4). Measured, no need
   (§3.7). The plan should mark them withdrawn, as it did for §15.2.
2. **§14 4c "RenderContext with the cache ownership fixes of §8 item 2"**: "fixes" overclaims. Nothing is broken;
   the caches are certified in place (L62 (4) already amends it).
3. **§14 4c exit "a finer render after an eager coarse render equals a render decoded at the finer target"**: it
   should say "a render whose eager decode was at the finer target". A full-resolution decode differs by design
   (§3.4, max 163).
4. **§5 `DecodeOptions::render_target_ppu` as a field**: D-N7 says it is derived from the eager config, and L70 left
   it render-internal. It should not be a public option (b3).
5. **§16 O10 "decided in 4c"**: misplaced. It cannot be decided while the legacy parser and the editor import
   Pillow. Move it to 5b (b14).
6. **§12.3's 4a row listing the `_threaded_pdf_parser`/`_threaded_pdf_renderer` split**: already moved by L60 to
   4c. Under L70 it is not 4c's either; it goes with the pybind11 module in 5b (§3.9).
7. **§15.1 "TSan for … `RenderContext` sharing"**: read it as "same-page concurrent render and eager-render workers"
   (b9).
8. **§9.3 "`Image` exposes the buffer protocol; `to_pil()` is a convenience"**: the buffer protocol is done
   (memoryview, L56). `to_pil()` is optional, and 4c adds none (b14).
9. **rev 2 D-N6 "No render cache lives in `thread_local`"**: superseded by L62 (4) (the CMYK memo stays). Plan §8
   already says so; the traceability appendix still carries D-N6 unchanged.
10. **§4 `EncodedImage` "an image as the PDF stores it"**: under A2 (i) the bytes are what the legacy path produces
    (a Flate image comes back as a JPEG re-encode). The plan should say "as the legacy bytes, honestly labelled",
    or the user picks A2 (ii).

---

## 9. Findings while scoping (classification, L42)

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | Python's `Page.render` releases the GIL (`src/python/native.cpp:831-838`), so two Python threads holding one `Page` (a `copy` shares the handle) render it concurrently. The spec allows that only after 4c certifies it (§1.4). Probe 1: 480 concurrent renders on 5 pages, all byte-equal to the serial render, no crash. | introduced by 3c (binding), not critical (no failure seen) | covered by 4c.1's TSan certification (b9); a code fix only if TSan finds a race |
| F2 | The legacy bitmap bytes give no usable image for 1,771 of 19,643 corpus placements (9.0 %): every JBIG2 one (codec bytes without globals handed to `frombytes`), CCITT (codec bytes labelled `raw`), non-8-bit and `/Indexed` Flate images (empty re-encode or size mismatch), and 77 unreadable JPEGs (§2). Docling gets a placeholder for each. | pre-existing, upstream | **B35** (post-v1; A2 (iii) is the fix); 4c's enums stop the `raw` mislabel |
| F3 | The process-wide FreeType system-font cache refuses new files past 24, without eviction (`freetype_font_cache.h:197-206,546-571`), so a render can depend on what the process rendered before | pre-existing, upstream | **B36** (post-v1) |
| F4 | The legacy crop maps the box with the parse-frame size, but the canvas is the crop box: with `page_boundary` = media box (and media ≠ crop) the crop is off (`pdf_parser.py:1294-1310,1033`) | pre-existing (legacy) | **B37** (legacy, goes in 5b); the native crop maps through the crop box (b8) |
| F5 | A renderable page on the C ABI decodes every image at full resolution (no target set; `docling_pdf.cpp:912-914`), so `render(1.0)` costs 2–3× the legacy eager render on oversampled pages (145–190 ms against 64 ms) | by design until eager render exists | closed by b3 |
| F6 | Spec §1.4 "Which calls block" omits that the first render of the process warms the process-wide system font resolver (`default_resolver()` warms on first use, `blend2d_font_resolver.h:307-316`; the first legacy re-render of the probe process took +36 ms, not traced further) | introduced by 3b (docs) | 4c.1's spec edit |

---

## 10. Top risks

1. **Eager parity is not exact** (the parser worker's caches differ from the renderer engine's own warmed resolver
   instance). Caught by the parity run. Both resolvers index the same system fonts through the same code, so a
   mismatch would mean a real mapping bug.
2. **TSan finds a write in a render.** The fix is in scope: Python reaches it today (F1). Only reading was found in
   scoping (§3.7).
3. **A1 (i) widens the C surface** to about 30 new functions (`RenderConfig` setters, `EncodedImage`, eager,
   `keep_image_bytes`). The generic `name=value` runner args keep the four runners small. With A1 (ii) it is about 14.
4. **`EncodedImage` re-encode cost:** a Flate image costs a JPEG encode per call. It is opt-in (`keep_image_bytes`
   default false) and named in spec §1.4.
5. **Crop mapping** on rotated pages and with `page_boundary` = media box: TSV rows on `slice.pdf` page 2 (`/Rotate
   90`) and `content.pdf` page 2 (five distinct boxes) cover both.
6. **The bindgen container step in 4c.4**: the same route as 4b.4; the regenerated file only adds.
