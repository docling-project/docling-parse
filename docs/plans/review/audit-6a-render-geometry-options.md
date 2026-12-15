# Audit 6a: crop rendering, coordinates, threading, options, rotation, timings

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - §2.4 recommends keeping three documented frames. The owner's S7 (L184 (7)) asks for one convention. The conflict is D13.
> - §9: merged into the master list (6a-1 → D12, 6a-2 → D13, 6a-3 → D4, 6a-4 → D14, 6a-5 → D15, 6a-6 → D16).
>
> **Note (2026-12-08, L196).** Audit-6c, 6d and 6e add; the owner answered D12–D16 (L194, L195; D13 still open):
> - §1.1 "samples decoded at full resolution": with an eager scale, JPEG and JPX images are decoded down to it; a finer render decodes them again ([6d §0](audit-6d-crops-coords-images-explained.md#0-corrections-found-on-the-way) item 3).
> - §2.2: outline points are in the stored frame S (turned, not shifted), not the page frame ([6d §0](audit-6d-crops-coords-images-explained.md#0-corrections-found-on-the-way) item 1).
> - §2.3 "`Rect` is the only box type" holds for the native API; the v7-shaped editor's `PdfBox` goes with D1 ([6c §5](audit-6c-rotated-text-cells.md#5-options)).
> - §2.4 and B74: every char cell on every `/Rotate 90` or `270` page has an inverted axis box. The box is the engine's old value, made public in 4b.1; not a new derivation ([6c §2.4](audit-6c-rotated-text-cells.md#24-the-axis-box-defect-correction-to-audit-6a-24-and-b74)).
> - §3.1 "no downscale hint": the parser path has one, `docling_pdf.cpp:1737-1739` ([6e §3](audit-6e-d4-dead-paths-explained.md#3-nothing-in-the-product-reaches-it-what-7280-consumers-had-and-what-head-gives-them)).
> - §1 recommends render once and slice in the client; the owner chose one cache slot per page behind `page.crop(rect, scale)` (D12, L194).
>
> **Note (2026-12-08, L197).** D13 is answered with option (e), not this report's §2.4 recommendation: every parser value moves to the page frame P, the `geometry` boxes (§2.1's frame S) and the outline points included; the editor stays in U; `page.to_user_space()` / `page.from_user_space()` bridge them ([audit-6f](audit-6f-coordinate-conventions-survey.md)).

Re-investigation of seven owner questions after the post-5b audit (L184). Read first: audit-1 §2.3, §3.7;
`through-5b-performance-audit.md` "Repeated OCR crops"; audit-2 §2; audit-3 §3.4. Old = docling-parse 7.28.0 at
`2c1d106` (`git show 2c1d106:<path>`); HEAD = `80969cf`. **[M]** = measured here, **[R]** = read in code only.

Scratch and raw data: `bench/audit-6a/` (scripts, recorded calls, `replay.tsv`). Corrections to earlier audits
are collected in §8.

## 1. Crop rendering

### 1.1 Mechanism, old against new [R]

| | 7.28.0 `PageParseResult.get_image(scale, cropbox)` | HEAD `page.render(RenderConfig(scale, crop=Rect))` |
|---|---|---|
| Engine that parsed the page | Docling sets a render config, so `_threaded_pdf_renderer` (`pdf_parser.py:1894-1907`) | `docling_threaded_parser` with an eager render (`src/capi/docling_pdf.cpp:186`, `docling_threaded_parser.h:111-133`) |
| Bitmap samples kept on the page | decoded **down** to the eager scale (`docling_threaded_renderer.h:79` at `2c1d106`); a finer render decodes them again from the encoded bytes (`config.h:72-75`, `redecoded_for`); on the probed page this cost nothing visible (§1.5) | decoded at full resolution; a finer render reuses them (L47 (3), L80 "finished pages keep decoded samples") |
| What is rendered for a crop | the whole page at `scale`: the page's kept render instructions are walked again by a new renderer with fresh font and glyph caches; the content stream is not parsed again (`pdf_parser.py:1719-1735` → `render_image`, `app/pybind_parse.cpp:708-727`) | the same: whole page, kept instructions, new renderer, fresh caches (`docling_pdf.cpp:505-527` `render_full`) |
| Thread | caller's, GIL released (`pybind_parse.cpp:712-714`) | caller's, GIL released (spec §7) |
| Cache | **yes**: the last scaled image per page result, kept when a crop was asked (`_scaled_image`, `pdf_parser.py:1480,1720-1721,1733-1734`) | **none** (spec §7 row `dpdf_page_render_with_config`; scoping b8/b17) |
| Who cuts | Python/PIL: `image.crop()` after a top-left flip and `round()` (`pdf_parser.py:1751-1767`) | C: row copy after the same mapping and half-to-even rounding (`docling_pdf.cpp:529-555`) |
| Eager scale with a crop | cut of the eager image, no render | same (`render_full`'s eager branch) |

So in 7.28.0, *N* crops of one page at one new scale cost one render plus *N* cuts. At HEAD they cost *N*
renders plus *N* cuts. Pixels are the same: on all 920 requests of the `default` replay below the old and three new
routes gave byte-identical RGB images [M] (`replay_bench.py --digests`, sorted and compared).

### 1.2 What changed, and who decided

- **No per-page cache, full-page render, native cut**: host items b8 and b17 of `review/step4c-scoping.md` §7 (b)
  (lines 479, 488; §3.3 lines 207-219), accepted by the host in **L80** ("host b1–b17 accepted"). Reason given: a
  `Page` stays immutable and safe across threads; "the caller holds the `Image` it wants to cut again"; b17 puts a
  Docling migration note in plan §11: *render once per (page, scale) and slice*. That note is not in any shipped
  document today (`git grep -i "render once\|_scaled_image" HEAD -- docs README.md docling_pdf`: no hit) [M].
- **No public `RenderContext`**: **L62 (4)** (user): "a public `RenderContext` only for a measured need".
- **The crop option itself**: **L79 A1** (user): `RenderConfig` exposes `crop`.
- **Full-resolution samples on finished pages**: L47 (3) (host) → 4c, L80 (host, measured).

No user decision covers "no cache". It is a host decision.

### 1.3 Docling's real call pattern per page [R, then M]

From `docling_release` (branch `feat/form-field-classifier`; the OCR rect logic is the same on `origin/main`
`cefbff1b`, `docling/models/base_ocr_model.py:253-287,394-464`):

| Who | Call | Scale | Reaches the parser library? |
|---|---|---|---|
| Page preprocessing | `page.get_image(1.0)`, then `page.get_image(images_scale)` (`page_preprocessing_model.py:82-93`) | 1, `images_scale` (default 1) | yes, full page; kept in `Page._image_cache` (`base_models.py:614-653`) |
| Layout | `page.get_image(1.0)` (`layout_object_detection_model.py:100`) | 1 | no (cache) |
| Table structure | `page.get_image(scale=2.0)` on pages with a table cluster (`table_structure_model.py:145,276`) | 2 | yes once per page, full page, then cache |
| OCR (default mode = PDF-aware layout regions) | `page._backend.get_page_image(scale=3, cropbox=rect)` per rect; rects = layout clusters over bitmaps, clusters without visible text, clusters with unexplained shapes (`easyocr_model.py:328`, same in the other engines; `pipeline_options.py:260-272` default 3) | 3 | **yes, every crop; it bypasses the Page cache** |
| Picture / enrichment crops | `page.get_image(images_scale, cropbox)` (`base_model.py:211`) | `images_scale` | no: Docling cuts its cached image itself (`base_models.py:647-653`) |
| Docling's backend | `self._result.get_image(scale, cropbox).convert("RGB")` (`docling_parse_backend.py:331-339`) | | |

So only the OCR crops depend on the parser's crop route; everything else is a full page per scale.

**Recorded** [M]: `record_calls.py` runs Docling's standard pipeline (default options, its auto OCR engine,
7.28.0 backend) and logs every backend `get_page_image` call. Sample: the 25 bo767 documents of the through-5b
manifest (every 31st of the sorted list), first 20 pages each: 332 pages, all `SUCCESS`.

| Call set | full @1 | full @2 | crops @3 | pages with a crop | crops per page (all / with crops) | histogram crops/page |
|---|---:|---:|---:|---:|---:|---|
| `default` | 332 | 93 | 495 | 240 (72 %) | 1.49 / 2.06 | 0:92, 1:106, 2:77, 3:29, 4:14, 5:5, 6:4, 7:2, 8:2, 13:1 |
| `serve` (`generate_picture_images`, `images_scale=2`) | 332 | 332 | 495 | 240 | 1.49 / 2.06 | same |

### 1.4 Measurement [M]

`replay_bench.py` replays each page's recorded calls, in order, on the consumer thread, and times only those
calls. Both sides: one parser per document, 4 threads (Docling's default `num_threads`), eager render at scale 1,
`fatal` log level, no memory trim; each request returns a PIL RGB image as Docling's backend does. Routes:
**old** = Docling's exact call; **(a) new-crop** = `render(RenderConfig(scale, crop))` per request; **(b)
new-slice** = one `render(scale)` per (page, scale), kept, then a PIL crop; **(c) new-np** = as (b) but a numpy
slice of the RGBA buffer, converted to RGB only for the crop. HEAD module: the through-5b build of `80969cf`
(`/tmp/docling-pdf-through-5b-perf/package`, dylib SHA-256 `adb8c298…`); old: the 7.28.0 wheel in
`docling_release/.venv` (CPython 3.12.15). 3 fresh processes per cell, order rotated (Apple M3 Max). A parallel audit agent ran short probes during part
of the window; the spread within each cell is ≤ 3 % and every repetition gives the same order.

ms per page for the image requests on the consumer thread (median of 3 processes, min–max), and the cost of one
OCR crop request (median):

| Call set | old 7.28.0 | (a) new-crop | (b) new-slice | (c) new-np | one crop: old / (a) / (b) |
|---|---:|---:|---:|---:|---:|
| `default` (332 pages, 495 crops) | **23.6** (23.5–24.3) | **51.8** (51.5–52.2), 2.20× | **25.6** (25.4–25.6), 1.08× | 30.8 (30.3–30.9), 1.31× | 13.6 / 32.6 / 15.0 ms |
| `serve` (+ full page at 2 on every page) | **35.8** (35.6–36.5) | **67.3** (65.8–67.5), 1.88× | **39.9** (39.6–40.3), 1.11× | 44.9 (44.8–45.0), 1.25× | 13.4 / 32.9 / 14.7 ms |

Of the `default` totals, crops are 20.3 (old), 48.6 (a), 22.3 (b) ms/page; the full page at 2 on table pages is
11.1 ms per request on both sides. In `serve`, a full page at 2 costs 15.6 ms (old) against 17.9 ms (HEAD) per
request, a 15 % gap this audit did not chase. Raw: `bench/audit-6a/replay.tsv`, summary `replay-summary.txt`,
pixel check `digests-check.txt` (all 920 `default` requests identical across the four routes).

Rerun: `bench/audit-6a/run_record.sh` (records; needs Docling's models, ~3 min per set), then
`bench/audit-6a/run_replay.sh` (restartable; appends to `replay.tsv`), then
`python summarize_replay.py replay.tsv`.

### 1.5 Why per-crop rendering is slow now, and why the two earlier audits disagreed

Per crop, HEAD renders the whole page at scale 3 again: one crop request costs 32.6 ms against 13.6 ms
amortised in 7.28.0, which renders once per page and cuts. Holding the render (route b) brings the crop back to
15.0 ms, within 10 % of 7.28.0. Each earlier number is right for its input, wrong as a general answer:

- **audit-1 §3.7** (3.8× for per-crop, 1.4× for slicing): 4 large synthetic crops (80 % × 15 % of the page) on
  every page, so per-crop rendering paid 4 renders per page against old's 1. Its slice route used the numpy
  3-channel copy, which is the slowest held-image route here too (route c, 1.31×; PIL crop + convert is 1.08×).
- **through-5b** (render-once 3.5× faster than old): one page, 12 crops, one process per run. In 7.28.0 the
  first caller-side render of a process is ~50 ms slower than the rest [M] (`render3_probe.py`, `1000367.pdf`
  p.1, five renders at 3×: old 65.6, 16.0, 14.7, 14.0, 14.0 ms; old with eager at 3, rendering at 2.99, the same: 67.9 then ~14 ms;
  HEAD 14.2, 12.5, 12.7, 13.1, 13.7 ms; `render3-probe.txt`). The likely reason [R]: 7.28.0's renderer engine
  warmed a font resolver of its own (`src/pybind/docling_threaded_renderer.h:57,60` at `2c1d106`), so the first
  caller-side render built the process-wide one; HEAD's eager render already uses the process-wide one
  (`docling_threaded_parser.h:123-124`, "the process-wide resolver"). Re-run today: old 67.7, per-crop 166.9, render-once 19.9 ms. So that
  probe measured a once-per-process start-up, not the crop route. Over 332 pages it is 0.15 ms/page.

On Docling's real mix (1.49 crops per page, 2.06 on pages that have any), per-crop rendering is **1.9–2.2×
slower than 7.28.0** for the image work; render-once-and-slice is **1.08–1.11×**, i.e. on par.

### 1.6 Recommendation

Options:

1. **Keep the API; the Docling adapter caches.** The adapter keeps the last rendered `Image` per (page, scale)
   for cropped requests, as 7.28.0's `_scaled_image` did, and cuts it. Measured: route (b). Memory as 7.28.0
   (one scaled image per page while the page is alive: ~18 MB RGBA for an A4 page at scale 3). No library change; write the b17 migration note now.
2. **Add a native cut of a held image**, e.g. `dpdf_image_crop(const dpdf_page_t*, const dpdf_image_t*, x0, y0,
   x1, y1, out, err)` / `Image Page::crop(const Image&, Rect)` / `page.crop(image, rect)` / `page.crop(&image,
   rect)`. It reuses `cut()` (`docling_pdf.cpp:529-555`), keeps `Page` immutable (no hidden cache, b9), and gives
   every language the same bottom-left → pixel mapping, rounding and media-box handling (B37). ABI-additive, small.
3. **A cache inside `Page`** (old behaviour): hidden memory per page, a mutable `Page` shared across threads;
   against b9. Not recommended.
4. **Region rendering** (render only the crop's area): new capability, not pixel-equal at the edges (scoping
   §3.3). Post-v1 if ever.

**Recommendation: 1 now, 2 if the owner wants the mapping in the library** (it removes the one piece of
coordinate arithmetic every client must otherwise copy). Either way, document in spec §7 and the migration notes
that `RenderConfig(crop=…)` renders the whole page each call.

## 2. Coordinate origin

### 2.1 Three frames, all bottom-left (y up)

Every coordinate in all four languages is in PDF points with **y pointing up**; there is no top-left value
anywhere in the parser or the editor. But there are three different frames, and the docs mix their names.

| Frame | Origin and axes | Used by |
|---|---|---|
| **P, page frame** (spec §8 says "page frame", §6.1/§7 and the `Rect` docs say "cell frame": same thing) | the lower-left corner of the `page_boundary` box (crop box by default), **after `/Rotate`** | every parser table and query |
| **S, stored frame** | PDF user space turned by `/Rotate`, **not** shifted to the boundary box | `Page.geometry` boxes |
| **U, user space** | raw PDF user space: no rotation, no shift | everything in the editor |

Probe [M] (`bench/audit-6a/origin_probe.py`; page 612×792, crop box `50 60 550 700`, text drawn at user (100,150),
a text field over user `100 400 200 420`), HEAD against 7.28.0:

| Value | `/Rotate 0` | `/Rotate 90` | 7.28.0 (`/Rotate 90`) |
|---|---|---|---|
| editor `get_page().cropbox` (U) | 50 60 550 700 | 50 60 550 700 | — |
| editor view `annotations` `/Rect`, `get_fields()` `rects` (U) | 100 400 200 420 | same | — |
| parser `geometry.crop` (S) | 50 60 550 700 | **60 62 700 562** | `crop_bbox` 60 62 700 562 |
| parser word "HELLO" `x0 y0 x1 y1` (P) | 50.0 85.9 115.6 104.4 | 85.9 384.4 104.4 450.0 | same box |
| parser widget (P) | 50 340 150 360 | 340 350 360 450 | same box |

So the parser's frames are unchanged from 7.28.0, and an editor input never equals the parser's number for the
same spot unless the boundary box starts at (0,0) and `/Rotate` is 0.

### 2.2 Inventory

| Value | Frame | C | C++ | Python | Rust |
|---|---|---|---|---|---|
| Cells: quad `r_x0…r_y3`, axis box `x0…y1`, clip box `clip_*` (§8.1) | P | F64 columns | `Column<double>` | memoryview / row `float` | `Column<f64>` |
| Shapes: points `x`,`y`, bounds `x0…y1` (§8.2) | P | span / F64 columns | `SpanColumn`, `Column` | `list[memoryview]`, memoryview | `SpanColumn`, `Column` |
| Image placements `x0…y1`, `visible_*` (§8.3); C++ `EncodedImage::box()` | P | columns | columns, `Rect` | columns | columns |
| Widgets, hyperlinks `x0…y1` (§8.4, §8.5) | P | columns | columns | columns | columns |
| `shape_lines`, `connected_shape_bounds` (BoxTable) | P | table | `BoxTable` | `BoxTable` | `BoxTable` |
| `intersects(box, mask)` | P | 4 doubles | `Rect` | `Rect` | `Rect` |
| `RenderConfig.crop` | P | 4 doubles (`dpdf_render_config_set_crop`) | `std::optional<Rect>` | `Rect \| None` | `Option<Rect>` |
| `geometry.media/crop/bleed/trim/art` | **S** | 4 out-doubles (`dpdf_page_box`) | `Rect` | `Rect` | `Rect` |
| `geometry.width/height` | size of P | doubles | doubles | floats | `f64` |
| Outline / named / open destination point `x`,`y` (§8.7, spec line 781) | P per spec ("turned … as its cells are"; not probed) | columns | columns | columns / `OutlineItem.x` | columns |
| Destination `arguments` (§8.7) | **U** (as stored) | span | `SpanColumn` | memoryview | `SpanColumn` |
| Rendered `Image` pixels | pixel rows, **row 0 = top** | buffer | buffer | memoryview (h, w, 4) | buffer |
| Editor `set_page_box`, view `mediabox…artbox` | U | `left,bottom,right,top` / `double[4]` | `Rect` | input `Sequence[float]`, output `Rect` | `Rect` |
| Editor `draw_text` `x`,`y` (baseline) | U | doubles | doubles | floats | `f64` |
| Editor `add_link`, `add_text_field`, `add_checkbox`, `add_choice_field`, `add_radio_group`, `add_signature_field`, `update_form_field` rect | U | `double rect[4]` | `Rect` | **`Sequence[float]`** | `Rect` |
| Editor `add_annotation` JSON `/Rect`, view `annotations`, `get_fields` `rects` | U | JSON text | JSON text | dict in / JSON text out | JSON text |
| Editor `add_outline_item` / `update_outline_item` `left`, `top` | U | `const double*` | `std::optional<double>` | `float \| None` | `Option<f64>` |
| Editor `overlay_page` `ctm`, `transform_page` | U | 6 doubles | array | sequence | array |
| v7-shaped Python editor (`docling_pdf.PdfEditor`, to be removed, L184 D1) `PdfBox` | U | — | — | `NamedTuple(left, bottom, right, top)` (`_pdf_document.py:272-287`) | — |
| pypdf compat (`docling_pdf.compat.pypdf`) | U, pypdf's own types | — | — | pypdf-shaped | — |

### 2.3 The box types now

- **`Rect{x0, y0, x1, y1}`** is the only box type: C++ `include/docling_pdf.hpp:730-734`, Rust
  `rust/docling-pdf/src/page.rs:20-27`, Python `_native.Rect` (`_native.pyi:207-236`: four read-write floats, no
  width/height, no methods, no origin field). C has no struct: four doubles or `double[4]`. Its doc says "a box
  in the cell frame (spec §7)" (C++ `:730`, Rust `:20`), which is wrong for `geometry` (S) and for the editor (U).
- **No quad type.** A cell's four corners are eight F64 columns (`r_x0…r_y3`). docling-core's `BoundingRectangle`
  (4 points + origin) and `BoundingBox` (l, t, r, b + origin) are gone with docling-core (5b).
- **No origin flag and no flip helper.** A Docling user gets a top-left box by hand: for a P box, `l = x0`,
  `t = geometry.height − y1`, `r = x1`, `b = geometry.height − y0` (the audit-1 adapter did exactly this and matched
  7.28.0 on every page, audit-1 §2.3). Spec line 781 states the formula for destinations only.
- Naming is inconsistent for the same order: `x0,y0,x1,y1` (parser, C++/Rust editor) and `left, bottom, right,
  top` (C editor parameters, Python docstrings); Python editor inputs take a plain sequence, outputs a `Rect`.

### 2.4 Is it consistent? Recommendation

The *origin* is consistent (always bottom-left, y up). The *frame* is not: P for parser content, S for
`geometry` boxes, U for the editor; and one type `Rect` is documented as P for all three.

Options: (a) keep the three frames, document them once (spec §1 "Coordinates"), fix the `Rect` docs, rename
"cell frame"/"page frame" to one term; (b) also report `geometry` boxes in P (a change from 7.28.0; nobody asked);
(c) move the editor to P (breaks the PDF-native meaning every editing library uses, and pypdf compat).
**Recommend (a)**, plus: one term "page frame" everywhere, Python editor rect inputs accept `Rect` as well as a
sequence, and no top-left API (bottom-left is PDF's own convention; a flip helper would be the only top-left value
in the library and is one line in a client). Small finding while probing: on `/Rotate 90` the text cell of the
field's value has an axis box with `y0 > y1` (`'v'`: `y0 449.0`, `y1 443.0`), while 7.28.0's `to_bounding_box()`
reported `b 443, t 449` [M]; spec §8.1 says `x0…y1` is the axis box. Candidate backlog item (pre-existing
quad, new column derivation), not chased here (L42).

## 3. The "threaded renderer" deletion target

### 3.1 Which code [R]

| | `docling_threaded_renderer` (the deletion target) | `docling_threaded_parser` (the product path) |
|---|---|---|
| File | `src/engine/docling_threaded_renderer.h` (204 lines) | `src/engine/docling_threaded_parser.h` (158 lines) |
| At 7.28.0 | **Docling's engine**: `DoclingThreadedPdfParser` picks it whenever a render config is set (`pdf_parser.py:1894-1907`), i.e. Docling's default `render_pages=True` | the parse-only engine |
| Renders | every page, at one fixed config, from the live page decoder, before finalization (`:148-167`) | only pages whose request has an eager config, after finalization from the stored page (`:111-133`) |
| Decode side effects | forces font programs and image samples on and decodes images down to the render scale (`:62-80`) | the C ABI sets these per request (`docling_pdf.cpp:993-996`); no downscale hint |
| Reached by at HEAD | `app/run_scaling.cpp:1156`, `tests/cpp/probe_retained_memory.cpp:69`, and the C++ tests `test_page_finalization`, `test_threaded_cancellation`, `test_worker_containment`; **no binding, no C ABI** | `dpdf_parser` (`docling_pdf.cpp:186`), hence C, C++, Python, Rust |

So the deletion target is the engine Docling ran in 7.28.0, replaced in 4c.1 by the parser engine's eager render
(L80 b1–b6). Plan §12.3 (user-approved, L13) said the split "goes in 4a"; the host kept it for `run_scaling`
(L60 host part, L80, 5b scoping). audit-2 §2 / audit-3 §3.4 are right that no product path reaches it.

### 3.2 Is the normal path always threaded? [R]

- **Parsing**: yes. `dpdf_parser_create` refuses `threads < 1` (`docling_pdf.cpp:1341`); every run starts
  `min(threads, pages)` `std::thread` workers (`docling_threaded_base.h:812-835`). `threads=1` is the same code
  with one worker thread; the caller's thread only waits in `next()`.
- **Eager render**: in the worker, as part of the page task (`docling_threaded_parser.h:111-133`).
- **Every later `render()`/crop**: on the **calling thread**, not in the pool (`docling_pdf.cpp:557-563`; Python
  releases the GIL, spec §7), as in 7.28.0. This is why Docling's OCR crops land on its consumer thread.
- **The one single-page, caller-thread parse**: the editor's `page(n)` (`docling_editor.h:125-128`
  `decode_finalized_page`), kept on purpose (L184 (4)).
- No other special single-thread path: no `threads == 1` branch in `src/`, `app/`, the bindings or the scripts
  (`git grep -i "threads *== *1\|single.thread" HEAD -- src app docling_pdf rust/docling-pdf/src include
  scripts/benchmarking/*.py`: only third-party pypdfium2/pymupdf comparison backends) [M].
- 7.28.0 had two: the non-threaded `DoclingPdfParser` (gone, L62/L184 (4)) and the CLI apps' `decode_page`
  (deleted, L10 Q8).

**Should a single-thread path remain?** No. `threads=1` already gives one worker with the same code and costs one
thread hand-off per page; through-5b measured serial text 16.8 s (Python) and 16.7 s (C++) against 17.2 s old
for 2,387 pages, so there is nothing to win.

### 3.3 `run_scaling` and cxxopts

`app/run_scaling.cpp` (1,227 lines) is a C++ thread-scaling benchmark that links the engine directly (`:7-8`),
bypassing the C ABI. It existed at 7.28.0 too (`git show 2c1d106:app/run_scaling.cpp`; audit-1 §1 (e) says it did
not — wrong). It drives the parser engine for parse modes and the renderer engine for `--mode render`
(`:1150-1158`), with `do_sanitization` and a 128-page memory trim the product cannot set (`:286-299`). cxxopts
is only its command-line parser (`:12`, `:946-954`; `cmake/extlib_cxxopts.cmake`). Users: the benchmark refresh
scripts and the published native numbers (`scripts/benchmarking/refresh_performance_benchmarks.sh:290,426`,
`recover_performance_benchmarks.py:63,272`, `README.md:103,381-387`; L10 Q8 user: keep `run_scaling`).

**Recommendation**: once §5 gives the C ABI the trim option, port `run_scaling` onto the C++ SDK (`Parser`,
eager render for render mode), then delete the renderer engine and the engine's load-time page selection
(audit-2 §2.1). Keep or replace cxxopts by plain `argv` parsing (owner's call; it is ~50 lines of CMake).
Order matters: the trim route first, then the port, then the deletions (audit-0 row 5).

## 4. `do_thread_safe`

- **7.28.0** [R]: a `DecodeConfig` field, default `True` (`pdf_parser.py:444,478`; `config.h:92`). It chose, in
  `pdf_decoder<DOCUMENT>::decode_page(int, config)` only, between a standalone one-page copy
  (`make_thread_safe_page_decoder` → `get_thread_safe_page_buffer`: under a mutex, QPDF copies the page into a new
  one-page PDF and writes it to a buffer, which a new page decoder then opens; `document.h:418-560`) and decoding
  straight from the shared QPDF under the document lock (`document.h:645-664`). That function was called only by
  the CLI apps (`app/analyse.cpp:118`, `app/render.cpp:247,270,334`). The threaded engines forced it to `true`
  (`docling_threaded_base.h:196`) and the non-threaded Python parser always used the copy
  (`docling_parser.h:592`). So from Python the switch did nothing. `KEY_QPDF_BUILD_THREAD_SAFE_BUFFER` was declared
  but never recorded (audit-2 §2.2).
- **HEAD** [R]: the field is gone (L170, user: "only drop the actually dead `do_thread_safe` (since it must do it
  thread safe)"; done in 5b.6, L181). Every route uses the copy: both engines (`docling_threaded_parser.h:79`,
  `docling_threaded_renderer.h:123`); the copy code is unchanged (`git diff 2c1d106 HEAD --
  src/parse/pdf_decoders/document.h` only deletes the other branch). No non-thread-safe path is kept. Stale: spec
  line 560 still lists `do_thread_safe` as "not exposed (L60)".
- **Cost** [M] (`thread_safe_cost.py`, 7.28.0's per-page stage times; the copy code is the same at HEAD; the 25
  sample documents, 2,387 pages, `thread-safe-cost.txt`): the copy-and-reopen step (`make_page_decoder_s`) is
  **2.5 %** of the per-page time at 1 thread (0.29 ms/page) and **10.8 %** of summed worker time at 12 threads
  (1.7 ms/page): workers queue on the copy mutex. The only alternative 7.28.0 had held the document lock for the
  whole decode (`document.h:657-663`), which would serialise all of it. So thread safety costs a few percent;
  the 12-thread mutex wait is a possible post-v1 tuning item (copy outside the lock), not a reason for a
  non-thread-safe path.

## 5. `release_native_memory_every_n_pages`

**Status at HEAD** [R]:

- Field: `decode_config::release_native_memory_every_n_pages`, default 0 (`src/parse/config.h:78`; JSON and print
  `:127,161,220`).
- Read: only by `docling_threaded_base::maybe_release_native_memory()` (`docling_threaded_base.h:887-900`), after
  each page in both engines (`docling_threaded_parser.h:152`, `docling_threaded_renderer.h:198`). It reads the
  **engine's** config (the one given at construction), not the request's, and counts pages across the engine.
- Trim: `src/engine/native_memory.h:26-35`: glibc `malloc_trim(0)`, macOS `malloc_zone_pressure_relief`, Windows
  `HeapCompact`. It acts on the whole process heap, not only this library's.
- Set by: `app/run_scaling.cpp:296` (128) and `tests/cpp/probe_retained_memory.cpp:66`. The C ABI builds its engine
  with `decode_config{}` (`docling_pdf.cpp:182-183`), so for every library user it is 0: no route in C, C++,
  Python or Rust (B57). 7.28.0's Docling set 128 (audit-1 §3.1).
- Decisions: plan §12.3 "goes in 4a"; L60 A5; L170 (user keeps it); B57; **L184 (3) (user): it remains a true public
  option**, which supersedes the plan line and makes B57's "only for a measured need" moot.

**What a real option needs** (no implementation here):

1. Where: a **parser** option (it is engine-wide and counts pages across runs), next to `threads` and
   `max_pending_results`, not a per-request decode option. Default 0 (off). Validate `>= 0`.
2. Engine: let `dpdf_parser` pass the value into the `decode_config` it hands to `docling_threaded_parser`
   (`docling_pdf.cpp:182-183`).
3. C: `dpdf_parser_create(threads, max_pending_results, …)` cannot grow; add e.g.
   `dpdf_parser_create_with_options(const dpdf_parser_options_t*, …)` or a setter allowed before the first run.
   ABI-additive (`DPDF_ABI_VERSION` is still 0 until 5c). Export lists `docling_pdf.exp`/`.map`.
4. C++: `ParserOptions{… int release_native_memory_every_n_pages = 0;}` (`docling_pdf.hpp:1499-1509`).
5. Python: `Parser(threads=4, max_pending_results=32, release_native_memory_every_n_pages=0)`
   (`src/python/native.cpp`, `_native.pyi:1724`).
6. Rust: `ParserOptions { …, release_native_memory_every_n_pages: i32 }` with `Default` 0 (`rust/docling-pdf`, sys
   bindings regenerated).
7. Spec §5 row, §1.4 (memory, process-wide effect, platform behaviour), remove it from §6.1's "not exposed" list.
8. Tests: conformance rows in C, C++, Python, Rust (accepts 0 and n, refuses −1); one probe that a trim happens
   (the existing `probe_retained_memory` pattern, through the public API).
9. Benchmarks: the Docling-settings replay sets 128 (closes L182 (4)'s "not like-for-like"); `run_scaling`
   can then move onto the SDK (§3.3). Close B57.

## 6. `dimension.angle` → `geometry.rotation`

- **7.28.0** [R]: `PdfPageGeometry.angle = page_dim.get_angle()` (`pdf_parser.py:576`). `angle` starts as `/Rotate`
  and `page_dimension::rotate()` subtracts the rotation it applies (`page_dimension.h:119-120` at `2c1d106`;
  `rotate_contents()`, `page.h:1384-1415` at HEAD, same logic). So it is the **residual after normalisation**: 0
  for every `/Rotate` that is applied (90, 180, 270, also −90). Only a non-zero multiple of 360 skips the rotation
  and stays (`page.h:1393`) [R]. Measured: `/Rotate 90` → `angle 0.0` [M].
- **HEAD**: `geometry.rotation` = the applied `/Rotate`, normalised to 0/90/180/270
  (`docling_pdf.cpp:1912-1915`, `page_frame_angle`). Measured: 90 on the same page [M]. The editor view's
  `rotation` reads `/Rotate` itself (`docling_pdf.cpp:3518-3523`).
- **Who decided**: host item b11 of `review/step4b-scoping.md` (line 488: "the plan's meaning; legacy's value is
  uninformative", probe 3), accepted by the host in **L71** ("host for b1–b15"). The plan (user-approved rev 3,
  L13) lists "rotation" among the geometry but does not define it. No user decision: audit-1 was right.
- **Lost?** Practically nothing: the old value was 0 on every applied rotation. The only page where it was not 0 is
  a `/Rotate` of ±360k (k ≠ 0), which means no rotation in effect; HEAD reports 0 there. What the old API did *not* give and HEAD does: the actual
  rotation (old users had to read `/Rotate` themselves).
- **Recommendation**: keep `rotation`. Record b11 as a user-visible meaning change in the v7→v8 notes (it is in
  spec §7 already), and ask the owner to confirm it (one line; it is a host decision on a public field).

## 7. Timings

- **7.28.0** [R]: `Timings` (`pdf_parser.py:290-359`): `data` = seconds summed per name, `raw_data` = the list of
  every occurrence per name (`get_all`, `get_count`), filled from `get_timings_raw()` (`:922-926`,
  `app/pybind_parse.cpp:675`). Measured on `1000367.pdf` p.1 [M] (`timing_names.py`, `timing-names.txt`): 53 names, the same
  53 on HEAD; in `raw_data` 26 of them occur more than once, e.g. `font: init-copy` 10× (once per font),
  `do_image_total.jpeg` 3×, `render_page.text` 4,486×. HEAD keeps only the 53 sums. Separately `PageDecodeTimings`
  (`:362-377`): `make_page_decoder_s`, `decode_page_s`, `create_word_cells_s`, `create_line_cells_s`, `total_s`.
- **HEAD** [R]: `page.timings()` is a table with two fields, `key` and `seconds`, one row per name, summed
  (`docling_pdf.cpp:1962-1964` `to_sum_map()`, rows `:698`; spec §8.6). The per-occurrence lists still exist inside
  (`pdf_timings.h:311,334` `get_raw_data`), so B58 is additive. The five stage times are not passed on (B58 A-D5).
- **What a "key" is**: the name of a timed step. Fixed names (`pdf_timings.h`, ~80): `decode_page`,
  `decode_dimensions`, `decode_resources`, `decode_fonts_total`, `decode_xobjects_total`, `decode_grphs_total`,
  `decode_contents`, `decode_annots`, `sanitise_contents`, `create_word_cells`, `create_line_cells` (each with
  `.copy_cells`, `.sanitize_bbox`, …), `rotate_contents`, `sanitize_cells.*`, `do_image_total.jpeg|jpx|jbig2|ccitt|…`,
  `font: init-copy|init-metrics|font-cmap|…`, `cmap-parse-*`, and on an eager render `render_page` with
  `render_page.text|bitmap|shape|shading|soft_mask|widget|get_canvas|…`. Dynamic names: a prefix plus an
  object name (`decode_font: `, `decode_xobject: `, `decode_grph: `, `decode_page `; `:545-549`).
- **Is "key" user-facing?** Yes, as a field name in all four languages: C field `"key"` (`docling_pdf.cpp:698`),
  C++ `TimingTable::key()` (`docling_pdf.hpp:548`), Python `TimingTable.key()` / `Timing.key`
  (`_native.pyi:811,823`), Rust `TimingTable { key, seconds }` (`page.rs:625`, doc "sorted by key"), spec §8.6
  ("summed per key, sorted by key", field `key`), the conformance files (`tests/conformance/slice.tsv:174-175`,
  `editor.tsv:83`), scripts (`run_performance_analysis.py:130,443`, `run_performance_benchmarking.py:518-522`).
  Not in README or `docs/*.md` [M: `grep`]. 7.28.0 used the word even more (`TIMING_KEY_*` constants,
  `static_keys()`, `decode_page_keys()`). The `INFO` table's `key` is a different thing: the `/Info` dictionary's
  own key (PDF term), keep it.
- **Proposal**: rename the timing field to **`step`** ("the timed step"); the table reads `step`, `seconds`. Spec
  wording: "one row per step, its time summed over every time the step ran". Renaming touches: the C field name
  string and row struct (`docling_pdf.cpp:~690-700`), C++ `DOCLING_PDF_FIELD(TextColumn, step)`, the nanobind
  property and row view, `_native.pyi`, the Rust macro row (`page.rs:625`) and its docs, spec §8.6, the conformance
  TSVs and their four runners, `tests/test_unit_native_conformance.py:251-252`, `test_regression_editor_parity.py:125`,
  `rust/…/conformance.rs:2279`, `tests/cpp/test_sdk_conformance.cpp:1011`, the two benchmark scripts. Free before
  the ABI freeze (5c). B58's later per-occurrence values then become a `count` column or a second table keyed the
  same way, after v1 (L178, user).

## 8. Corrections to earlier audits

| Where | Said | Correct |
|---|---|---|
| audit-1 §1 (e) | `run_scaling` does not exist at `2c1d106` | it does (`git ls-tree 2c1d106 app/run_scaling.cpp`; with `cmake/extlib_cxxopts.cmake`) |
| audit-1 §3.1, §3.7 | Docling crops at scale 2 (enrichment, table images) and 3 (OCR) through `get_page_image(scale, cropbox)` | only OCR crops reach the backend; tables take a full page at 2 and enrichment/picture crops are cut by Docling from its own cache (§1.3) |
| audit-1 §3.7 | remaining 1.4× gap = "a fresh renderer and caches per call versus the old decoder's warm ones" | 7.28.0's `render_image` also built a fresh renderer per call (`app/pybind_parse.cpp:708-713`); on Docling's real pattern the slice route is within 8–11 % of old (§1.4) |
| audit-1 §2.3 row `get_image(cropbox=…)` | "client converts (R: identical results)" | also: the per-page scaled-image cache moved to the client (host b8/b17, L80) |
| through-5b "Repeated OCR crops" | new render-once 3.5× faster than old | it measured 7.28.0's ~50 ms first caller-side render of a process, not the crop route (§1.5) |
| spec §6.1 line 560 | `do_thread_safe` "not exposed (L60)" | removed in 5b.6 (L170, L181) |
| C++ / Rust `Rect` docs | "a box in the cell frame" | also used for stored-frame `geometry` boxes and editor user-space boxes (§2.3) |

## 9. Decisions that remain

| # | Question | Options | Recommendation |
|---|---|---|---|
| 6a-1 | Crop route | adapter caches / native cut of a held image / hidden page cache / region render | adapter caches now; add the native cut if wanted (§1.6) |
| 6a-2 | Coordinates | document three frames / move `geometry` to P / move editor to P | document, one term "page frame", fix `Rect` docs, Python editor accepts `Rect` (§2.4) |
| 6a-3 | Renderer engine, `run_scaling`, cxxopts | keep / port `run_scaling` to the SDK and delete | port after 6a-4, then delete (§3.3) |
| 6a-4 | Trim option shape | parser option (C `…_with_options` or setter) / per-request | parser option, default 0 (§5) |
| 6a-5 | `rotation` meaning (host b11) | confirm / restore residual `angle` | confirm (§6) |
| 6a-6 | Timing field name | `key` / `step` / `name` | `step`, before 5c (§7) |
