# Audit 6d: crops, coordinates and decoded images, explained (D12, D13, D20)

> **Note (2026-12-08, L196).** The owner answered D12 and D20 (L194, L195); D13 waits for audit-6f.
> - §2.4 recommends A (the caller holds the render). The owner chose one cache slot per page behind `page.crop(rect, scale)`, close to option B, with `page.release_render_cache()` (L194).
> - §3: `decoded_image(i)` is in v1. ICC, `/Lab`, colour-key masks, `/Matte` and 16-bit images go to the backlog (B94, B95); no pixel cap (L188, B89).
> - §0 items 1 and 5 are backlog B97 and B95.
>
> **Note (2026-12-08, L197).** The owner chose §1.4 option (e) for D13, after [audit-6f](audit-6f-coordinate-conventions-survey.md): the converters also take points, or expose the 6-number matrix, and every docstring names its frame. This fixes §0 item 1 (B97) before v1.

Read-only, 2026-12-08, HEAD `935ffe2`, fork base `2c1d106` (= 7.28.0, `git show 2c1d106:<path>`). It builds on
audit-6a §1–§2, audit-6b §5–§6 and audit-6c; their measurements are not repeated. **[M]** = probed here,
**[R]** = read in code. Probes in `bench/audit-6d/` (outputs `*.txt` beside them), run in the audit-6c
environments (HEAD wheel built from `80969cf`, equal to HEAD's code; 7.28.0 wheel with docling-core).
docling-core lines are from 2.109.0, the version in Docling's environment. Docling lines are from `docling_release`.

## 0. Corrections found on the way

1. **Outline points are not in the page frame.** 6a §2.2 lists them as "P per spec". They are rotated by `/Rotate`
   but not moved to the boundary box, in 7.28.0 and at HEAD (`src/parse/qpdf/outline.h:211-215,278-310` at
   `2c1d106`; HEAD `:346-347,430-431`; spec line 781 says "turned … as its cells are", without the shift). So the
   top-left flip `page_height − y` that docling-core and the spec give is wrong when the crop box does not start
   at 0 [M, `frames-probe.txt`]: crop box `50 60 550 700`, target user (100, 500): `/Rotate 0` gives point
   (100, 500), top-left y 140 (correct: 200); `/Rotate 90` gives (500, 512), top-left y **−12** (correct: 50).
   Same numbers in 7.28.0. Docling uses this flip (`docling/utils/pdf_outline.py:166`). Candidate backlog item.
2. **Master §4 item 5 is settled** [M]: a URI link at user `100 300 200 320` reads `240 350 260 450` on
   `/Rotate 90` (page frame), the same in 7.28.0. The editor's `/Rect` stays `100 300 200 320`.
3. **6a §1.1 "HEAD: samples decoded at full resolution" is not quite right.** With an eager scale, JPEG and JPX
   images are decoded down to it (`src/capi/docling_pdf.cpp:1737-1739` sets `bitmap_target_pixels_per_unit`;
   `src/parse/pdf_states/bitmap.h:600-615`). A finer render decodes them again into its own copy
   (`bitmap.h:637-667`, `render_instructions.h:936-960`, renderer `:3795`; spec §1.4). So each per-crop render
   at scale 3 also re-decodes such images; a held render decodes once.
4. **6b §6 "ICC (lcms2)" over-states it.** lcms2 converts only `/Indexed` palettes whose base is ICC
   (`page_xobject_image.h:764-773`). An `/ICCBased` image is read as Gray, RGB or CMYK by its component count,
   without its profile (`bitmap.h:976-1000`).
5. **16-bit images draw wrong** [M, `bpc16-probe.txt`]: a 2×1 grey image, 16 bits per sample, black then white,
   renders black and black (8 bits: black, white). The raw path copies the first `w·h·n` bytes as if 8-bit
   (`bitmap.h:1169-1175`). Same code at `2c1d106` (`:1169`): old, not introduced (L42 backlog).

## 1. D13: coordinates in 7.28.0, now, and the options

### 1.1 What the 7.28.0 engine produced

Three frames, all with y up (6a §2.1): **P** page frame (user space turned by `/Rotate`, then moved so the
boundary box, the crop box by default, starts at 0); **S** stored frame (turned, not moved); **U** raw user space.

- **`/Rotate`** [R]: `rotate_contents()` (`src/parse/pdf_decoders/page.h:1974-2008` at `2c1d106`) turns the
  page boxes (`page_dimension.h:115-182`: rotation plus a shift `delta` so the result is positive) and the cells,
  shapes, images, widgets and links by the same angle. Then the boundary origin is subtracted from cells, shapes
  and images (`page_dimension` sanitator `sanitize`, which also drops cells outside the boundary) and from widgets
  and links (`translate`) (`page.h:938-947`). The page boxes are not shifted. Render instructions stay in U; the
  renderer turns its own canvas (`page.h:241-245`). Code unchanged at HEAD (6c §2.1; `page.h:1384`,
  `:355-357`; the dimension file only gained `const` and `/UserUnit`).
- **Per value:** cells, shapes, bitmaps (visible box when clipped), widgets, links, `get_shape_lines`,
  `get_connected_shape_bounding_boxes`: **P**. `dimension.rect` (the boundary box) and the five boxes
  (`media/crop/bleed/trim/art_bbox`): **S** (`pdf_parser.py:567-583`; probe: `crop_bbox 60 62 700 562` on
  `/Rotate 90`). Outline points: **S**, `page_size` = crop box size (§0.1). The editor and its outline `left/top`:
  **U**.

### 1.2 docling-core's `coord_origin` and the flip helpers

- Every object 7.28.0 returned was **BOTTOMLEFT**. Cells, widgets, links, bitmaps and marked content carry a
  `BoundingRectangle`, default BOTTOMLEFT (`types/doc/page.py:119`); the parser sets it explicitly for page boxes
  (`pdf_parser.py:540,550`) and clip boxes (`:616`). `PdfShape` and `PdfLine` default BOTTOMLEFT (`page.py:463,481`),
  `PdfDestination` too (`page.py:1523`; the engine writes `"BOTTOMLEFT"`, `outline.h:193`). The one TOPLEFT
  default is `BoundingBox` (`types/doc/base.py:76`); the parser always overrides it (`pdf_parser.py:550`).
- **`to_top_left_origin(page_height)`** maps each y to `page_height − y`, x unchanged, and sets the flag
  (`BoundingRectangle` `page.py:236-258`, a new object; `BoundingBox` `base.py:259-270`, a copy, so `t` becomes
  `H − t`; `TextCell` and `BitmapResource` replace their `rect` in place, `page.py:333-347,435-449`; `PdfShape`
  changes its points in place, `page.py:521-547`; `PdfDestination` uses its own `page_size`, `page.py:1527-1549`).
  `to_bottom_left_origin` is the inverse. A no-op when the flag already matches. The flip is right only in P with
  `page_height` = boundary height; in S it is off by the boundary origin (§0.1).
- **Who called them.** docling-parse's Python only on inputs: `intersects_with` turns any box into bottom-left
  (`pdf_parser.py:1626`), `_crop_image` turns the crop box into top-left (`:1759`). Docling's backend flips all
  outputs to top-left: text cells in place (`docling_parse_backend.py:163-180`), bitmap boxes (`:203,218-222`),
  shape lines and connected bounds (`:286,300`), thin shapes (`:325-328`); `page_height` is the boundary height
  (`pdf_parser.py:929-935`). Docling's crop boxes are top-left and passed through (`:331-339`).
- **Old editor (PR #467) and pypdf shim**: U. `set_page_box` "left, bottom, right, top" and `draw_text` "in PDF
  coordinates" (`docling_parse/pdf_editor.py:313,361` at `2c1d106`); field and link rects passed as given
  (`:738-921`); the shim took pypdf's user-space boxes and rects (`_pdf_compat.py:274,420-426`). HEAD's shim is
  the same (`docling_pdf/compat/pypdf/_compat.py:442,610-616`, `_page.py:65-70`).

### 1.3 Old against now

| Value | 7.28.0 (Python) | HEAD (all four bindings) |
|---|---|---|
| Cells, shapes, bitmaps, widgets, links, shape-line boxes | P, objects flagged BOTTOMLEFT, flip helpers | P, plain F64 columns, no flag, no helper |
| Inputs: `intersects`, crop box | either origin (flag read and converted) | P bottom-left only |
| Page boxes | S, `BoundingBox` BOTTOMLEFT | S, `Rect` |
| Page size | `dimension.width/height` = crop box size whatever the boundary (`page.py:616-636`) | `geometry.width/height` = boundary box size |
| Outline / destination point | S, `page_size` = crop box | S, `page_width/height` = crop box (§0.1) |
| Editor (rects, boxes, text, outline `left/top`) | U | U |
| Rendered pixels | row 0 at the top | the same |

So the frames did not change. What changed: no origin flag, no flip helper, inputs no longer accept top-left.

### 1.4 The options, and what each changes

| Option | A user of the parser | The editor, the pypdf shim | Cost, risk |
|---|---|---|---|
| **(a) One bottom-left page frame P for everything** | Page boxes and outline points move to P (the crop box reads `0 0 w h`, a larger media box goes negative); parser and editor numbers match | Editor inputs and outputs in P. `set_page_box` defines the frame it is read in, so it must stay U or be defined against the media box. The shim must turn every pypdf value (user space) into P and back, per page | Values change from 7.28.0 for boxes, outline, every editor call; breaks the PDF meaning editing users expect |
| **(b) Three frames, documented once** | No value changes; Docling's adapter flips P as before; outline flip needs the boundary origin | None | Docs only; S7's "one convention" is met in origin only |
| **(c) Top-left everywhere** | Every y flips (`H − y`); `y0` becomes the top; quads change their turning sense; boxes need a defined height in S | Editor inputs become non-PDF; the shim converts every value (pypdf is bottom-left) | Largest change; parity references compared after a flip (a shape change, still needs the owner under L139) |
| **(d) A per-request origin flag** (docling-core's `coord_origin`, set once per request: `origin=bottom_left\|top_left`) | Docling asks top-left and drops its flips; others keep PDF's convention. Flipped once in the worker, so columns stay zero-copy; `crop` and `intersects` read in the same origin; `Page.origin` says which | Editor stays U, documented as "PDF user space"; shim untouched | Every P column and input in four bindings; conformance rows in both origins; page boxes and outline need P first (a flip of S is undefined) |
| **(e) P for every parser value, plus two converters** `page.to_user_space(rect)` / `page.from_user_space(rect)` (the page knows its rotation, shift and boundary) | One parser frame; parser ↔ editor is one call; a top-left flip is one line (`H − y`), or a third helper | Editor stays U; shim untouched | Page boxes and outline points change value (fixes §0.1); two small calls in four bindings |

No recommendation (owner's call). Trade-off in one line: (a)/(c) give one frame but break PDF-native editing and
the shim; (b) changes nothing; (d) gives Docling top-left without touching others, at the most surface; (e) gives
one parser frame and a bridge, keeps the editor PDF-native, and is small.

## 2. D12: a memory-bounded, simple crop route

### 2.1 Exactly what 7.28.0 cached [R, `docling_parse/pdf_parser.py` at `2c1d106`]

- **Eager image**: the render made in the worker, held by the C++ result for the result's life; a PIL copy
  `_default_image` is made on the first default-scale request and kept too (`:1696-1717`). It serves any scale
  within 0.5/page-width of the eager one (`:1690-1694,1785-1793`) and an equal canvas size (`:1802-1803`); a crop
  then cuts it.
- **One extra slot** `_scaled_image = (scale, PIL image)` (`:1475-1480`). Every scaled request first checks it by
  exact float equality, crop or not (`:1720-1721`). It is **filled only by a cropped request**
  (`cache=cropbox is not None`, `:1795`; stored `:1733-1734`); a crop at another scale replaces it. A full page
  at a new scale renders and is not kept. Canvas-size requests are never kept (`:1737-1749`).
- **Key**: the scale only; the render options are fixed per result (copied from the parser's config, `:1677-1682`).
- **Freed**: never explicitly, only with the `PageParseResult`; Docling drops it when it unloads the page backend
  (`base_pipeline.py:170-175`, `standard_pdf_pipeline.py:762-771`).
- **Cut**: crop box to top-left, `round()`, clamp, `PIL.crop` (`:1751-1767`). The render itself walks the page's
  kept instructions with a new renderer (6a §1.1).
- Memory per page with OCR crops: eager buffer + its PIL copy (2 × 1.8 MiB at scale 1, Letter) + the slot.

### 2.2 Facts at HEAD

- One held render costs `w × h × 4` bytes [M, `held-bytes.txt`]: Letter page 1.8 / 7.4 / **16.6 MiB** at scale
  1 / 2 / 3 (A4 16.2 MiB at 3). Rendering briefly needs about twice that (canvas plus RGBA copy; peak growth
  34.7 MiB for one scale-3 render).
- `Page` has no evictable state today: one page may be used by any number of threads (spec §1.4, b9; Rust `Page`
  is `Clone + Send + Sync`). Its only lazy state is build-once (`std::call_once`: text per mode, span indexes).
  `Image` is read-only and shareable (spec §1.4, §9).
- `render(crop)` = full render, then `cut()` (`docling_pdf.cpp:505-555`). `same_options()` (`:492-502`) already
  compares every option but the geometry.
- Docling's pattern per page (6a §1.3): full page at 1 (the eager image), 1.49 OCR crops at 3 (2.06 on pages with
  any, 72 % of pages), a full page at 2 on table pages, at `images_scale` with picture images.

### 2.3 Three simple options

| | **A. Caller holds the render; native cut** | **B. One-slot cache inside `Page`** | **C. Render the region only** |
|---|---|---|---|
| API | `img = page.render(3)`, then `page.crop(img, rect)` per crop. C `dpdf_page_crop_image(page, image, x0, y0, x1, y1, &out, err)`; C++ `Image Page::crop(const Image&, const Rect&) const`; Rust `page.crop(&img, rect)`; Python `page.crop(img, rect)` | none new, or `page.release_render_cache()` in four bindings | none new (`RenderConfig.crop` changes meaning) |
| Memory held | what the caller keeps: 16.6 MiB per page at 3 while it keeps it | one image per live `Page` (and its copies), hidden, until the page is released | the crop only |
| When it renders | when the caller calls `render`; never hidden | on a miss of the key (canvas size, `same_options`); a crop at another scale evicts | every crop |
| Threads | nothing new: `cut()` only reads the page geometry and the image | the first mutable, evictable state on `Page`: a lock, a shared buffer so eviction cannot free pixels in use; two threads at two scales thrash; the same-page certification (spec §1.4) must be redone | as today |
| Pixels | the same `cut()` as `render(crop)`: identical by construction (6a: 920 requests identical) | identical | not identical at the edges (scoping §3.3); new renderer work |
| Docling's pattern | adapter renders at 3 on the first crop of a page, keeps it in the page backend, cuts the rest; drops it on `unload()` or on a request at another scale. Measured as 6a route (b): **25.6 ms/page against 23.6 (1.08×)**, `serve` 1.11× | the same timings with no adapter code; memory as 7.28.0 | not measured; after v1 if ever |
| Size | one C call reusing `cut()` (with a check that the image has this page's aspect, ±1 px), one method per binding, one conformance verb, spec §7 row | lock, key, eviction, release call, re-certification, docs of hidden memory | a renderer feature |

### 2.4 Recommendation

**A.** It is D12 (b): no hidden memory, `Page` stays immutable, every language shares the one pixel mapping and
rounding, and Docling gets 7.28.0's speed with the same or less memory (its one held image per page lives in
Docling's page backend, as `_scaled_image` did, and can be dropped right after OCR). Docs: "a crop renders the
whole page; for several crops, render once and use `page.crop()`" (spec §7, migration note b17).

## 3. D20: `decoded_image(i)`, lazily

### 3.1 What the tree decodes today, and what the render path does with it [R]

All decoding is `pdf_state<BITMAP>::decode_samples(image, shift)` (`bitmap.h:673-1716`). It is static and "depends
on nothing but the image" (`:212-215`). It returns 8-bit samples in Gray, RGB or CMYK. The renderer then turns
each sample into premultiplied RGBA (`blend2d_renderer.h:2574-2760`): Gray copied to RGB, CMYK through the
press model below, stencil = fill colour plus inverted coverage, soft mask as alpha, box-averaged when shrunk.

| Feature | Where | Render path | 7.28.0's Pillow path (`pdf_parser.py:751-831`) |
|---|---|---|---|
| Flate, LZW, RunLength, ASCII | QPDF defilters (`decoded_stream_data`, `bitmap.h:1120-1183`) | samples used as stored | bytes re-encoded as **lossy JPEG**, then decoded by Pillow |
| JPEG (DCT) | in-tree libjpeg (`utils/jpeg`, `bitmap.h:1185-1300`), `/Decode` applied, reduced decode | decoded | stored JPEG decoded by Pillow (re-encoded when `/Decode` etc. need it) |
| JPX | OpenJPEG (`utils/jpx`, `bitmap.h:1309`); higher precision clamped to 8 bits (`jpx_utils.h:237`) | decoded | Pillow `Image.open` (`jp2`) |
| JBIG2 | pdfium's decoder (`third_party/pdfium_jbig2`, `bitmap.h:1442`), with globals | decoded | codec bytes given to `frombytes`: unusable (B35) |
| CCITT | in-tree (`utils/ccitt`, `bitmap.h:1504`) | decoded | not decoded (6b: 41 failures) |
| 1, 2, 4 bits | unpacked to 8 bits, `/Decode` applied (`bitmap.h:812-955`) | yes | Pillow modes; many unusable (B35) |
| **16 bits** | no branch | **wrong pixels** (§0.5) | Pillow raw modes |
| `/Decode` arrays | `apply_decode_to_u8_samples` (`bitmap.h:702-746`); identity for `/Indexed` | yes | in the stored bytes only when re-encoded |
| `/Indexed` | palette expanded (`bitmap.h:748-800,1042-1110`); ICC base via lcms2; tint base via its transform (`page_xobject_image.h:700-773`) | yes | unusable (B35) |
| `/ICCBased` | read as device space by N; **profile ignored** (`bitmap.h:976-1000`) | as device | as device (Pillow) |
| `/CalGray`, `/CalRGB` | read as device (`page_xobject_image.h:21-26`) | yes | as device |
| CMYK | a press model fitted to PDFium and Acrobat, SWOP-like (`device_cmyk.h:12-40`; memo `blend2d_renderer.h:1631-1690`) | yes | Pillow's textbook formula [M]: cyan `0,255,255` (model ≈ `#00AEEF`), CMY 100 % black `0,0,0` |
| `/Separation`, `/DeviceN` | tint transform to RGB (`bitmap.h:1605-1666`) | yes | as device or `"RGB"` |
| `/Lab`, colour-key `/Mask` arrays, `/Matte`, `/Interpolate` | not handled (no code; Lab hits "unsupported", `bitmap.h:1112-1116`) | placeholder (Lab); key colours drawn; no interpolation flag | as Pillow reads the bytes |
| `/SMask`, stream `/Mask` (stencil) | decoded once per XObject (`page_xobject_image.h:1199-1240`); colour upsampled to the mask grid (`bitmap.h:1668-1716`) | alpha | **not applied** |
| Size cap | none in the tree | none | docling-core refuses a **PNG above 20 MiB** on access (`settings.py:22`, `reference.py:253-262`): a cap on the PNG bytes, not on pixels |

### 3.2 What a page keeps, and what "lazy" means here

- When samples are extracted (`renderable` or `keep_image_bytes`, `docling_pdf.cpp:996`), each `IMAGES` row keeps
  everything `decode_samples` needs: the stored stream, the codec bytes, for Flate the defiltered samples, the
  decoded soft mask, palette, `/Decode`, tint space, CCITT parameters, JBIG2 globals, the fill colour
  (`page_image.h:79-125`). `IMAGES` row *i* is `page_images[i]` (`docling_pdf.cpp:472`). Nothing more must be
  kept to decode later; the page does not need its document (6b §5).
- **Lazy by design**: `decoded_image(i)` calls `decode_samples(page_images[i], 0)` on the caller's thread, converts
  to RGBA, returns a new `Image` owned by the caller, and caches nothing (like `encoded_image`, 6b §5). It always
  decodes at full resolution, so it does not depend on the eager scale (§0.3). Reusing the render instruction's
  samples would be faster but may be reduced and needs a row-to-instruction link: not for v1.
- Memory: nothing new held; each call allocates `w × h × 4` for its result plus the transient samples.
- One existing eager cost, unrelated to the new call: whenever samples are extracted, the worker also decodes every
  placement into the render instructions (`bitmap.h:429-432,615`), which the finished page keeps
  (`page.h:1560`). With `keep_image_bytes` alone that is work and memory no render uses. Not chased (L42).

### 3.3 What each layer needs

- **Engine**: one function from a page and an index to an RGBA image. Move the per-sample colour step out of
  `build_bitmap_image` (`blend2d_renderer.h:2674-2719`) into a shared function without the premultiply, so render
  and decode give the same colours. Map failures: no samples → `MISSING_CONTENT`; unsupported space or depth →
  `UNSUPPORTED`; codec error → `DAMAGED`; out of memory → `INTERNAL` (spec §1.3 today names these for load only;
  the table needs the new use).
- **C ABI**: `dpdf_page_decoded_image(const dpdf_page_t*, size_t index, dpdf_image_t** out, err)`, the existing
  `dpdf_image_t` (owned by the caller, independent of the page, spec §9), plus the export lists
  (`docling_pdf.map`, `.exp`). Output: **RGBA8 only** for v1, as `render` (L80 A3). A native layout (Gray, RGB,
  CMYK plus colour space and a separate alpha plane) can come later without an ABI break (the format enum has
  room, spec §9).
- **C++** `Image Page::decoded_image(std::size_t) const`; **Rust** `Page::decoded_image(&self, usize) ->
  Result<Image>` (bindgen output regenerated); **Python** `Page.decoded_image(i) -> Image` (GIL released, as
  `render`) and **`Image.to_pil()`**: `PIL.Image.frombuffer("RGBA", (w, h), pixels, "raw", "RGBA", stride, 1)`,
  no copy, keeps the native image alive. `to_pil()` then serves rendered pages and bitmaps alike (S6).
- **Conformance**: one verb `decoded_image` (size, a pixel digest, error category) on `images.pdf`, which already
  has DCT, Flate RGB, RunLength CMYK, a CCITT stencil and an `/Indexed` image (spec §10); four runners.
- **Spec**: §7 row, §9 (decoded images), §8.3's "a rendered image of the placement is not offered (B35)", §1.3
  error uses, §1.4 thread note (read-only, like `encoded_image`).
- **Parity**: L147 dropped the old bitmap pixels from the references, so there is nothing in-repo to compare. A
  side-by-side run against the 7.28.0 wheel (6b's 60 documents) is needed. Expected differences, each for the
  owner under L139: every Flate image (old went through a lossy JPEG), every CMYK image (press model against
  Pillow's formula), every masked image (alpha now applied), images 7.28.0 could not decode (CCITT, JBIG2,
  `/Indexed`, sub-8-bit). Plain JPEG Gray/RGB should match closely (both libjpeg; not checked).

### 3.4 Hard parts

- **CMYK and ICC fidelity**: colours follow the press model, not the image's profile; true ICC would use lcms2 per
  image (larger change, new colours again). Not checked against a reference viewer (master §4 item 8).
- **16 bits**: fix the raw path (§0.5) or refuse with `UNSUPPORTED`; a fix changes rendered pixels too.
- **Masks**: stencils have no colour of their own. v1: the placement's fill colour with the mask as alpha, as
  the page shows it. `/Matte` and colour-key masks are not handled anywhere.
- **`/Lab`** is unsupported in the renderer too; `/Indexed` is handled.
- **Huge images**: a small JBIG2 or CCITT stream can describe a gigapixel image; RGBA is 4 bytes per pixel. The
  owner deferred all new limits not in docling-parse, so v1 has no cap, as `render`. Note that a renderable page
  already decodes such an image in the worker today; `decoded_image` adds the RGBA copy. Failure is `INTERNAL`.

### 3.5 Smallest sensible v1

`decoded_image(i)` returning RGBA8 at full resolution with the renderer's colours, soft masks and stencils as
alpha, Lab and 16 bits refused as `UNSUPPORTED`, no cap, no cache, available when samples are kept; plus
`Image.to_pil()`. Size: engine about 150–250 lines (the shared colour step, the builder, the error mapping), C
about 40, C++ and Python about 20–30 each, Rust about 30, one conformance verb with five rows in four runners,
spec text, and the side-by-side parity run with its owner review. About **1–1.5 weeks**, inside 6b's 1–2 weeks;
the bindings are the cheap part because `Image` already exists in all four.
