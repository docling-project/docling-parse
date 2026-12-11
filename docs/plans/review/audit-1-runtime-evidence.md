# Audit 1 — runtime evidence from real client code

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - §1 (e): `run_scaling` does exist at `2c1d106` ([6a §8](audit-6a-render-geometry-options.md#8-corrections-to-earlier-audits)).
> - §3.1, §3.7, §5 (2), §7 (2): only Docling's OCR crops (scale 3) reach the crop route; tables take a full page at scale 2, and picture crops come from Docling's own cache. With Docling's real calls, per-crop rendering is 2.2× slower than 7.28.0 and render once and slice 1.08× ([6a §1.5](audit-6a-render-geometry-options.md#15-why-per-crop-rendering-is-slow-now-and-why-the-two-earlier-audits-disagreed)). The "fresh renderer and caches" reason in §3.7 is wrong: 7.28.0 also built a fresh renderer per call.
> - §2.3: the per-page scaled-image cache moved to the client (host b8/b17, L80). 7.28.0's bitmaps were Pillow-decoded and stored as PNG data URIs. The raw form stays reachable through the editor's object JSON, which can explode ([6b §10](audit-6b-content-model.md#10-corrections-to-earlier-reports)).
> - §2.3 and §5 (7) on B57: the owner made `release_native_memory_every_n_pages` a public option (L184 (3)).
>
> **Note (2026-12-08, L196).** Audit-6c adds:
> - §2 parity compared the eight corners of each cell, never the new axis-box columns `x0…y1`. Those are inverted on every char cell of `/Rotate 90` and `270` pages ([6c §2.4, §4](audit-6c-rotated-text-cells.md#4-what-parity-and-the-reference-conversion-compared)). The corners match.

Status: COMPLETE (2026-12-08, 07:10). Summary in §7.

Auditor: independent sub-agent, 2026-12-08. Repo HEAD `80969cf`. Scripts: `docs/plans/review/bench/audit-runtime/`
(written fresh for this audit; no docling import; not the project's benchmark scripts). Scratch: `/tmp/audit-runtime/`.

## 0. Prior work found

- `docs/plans/review/through-5b-performance-audit.md` and `bench/through-5b/` (untracked, dated 2026-12-08 01:03–01:07,
  before this audit started) describe a like-for-like client comparison on CPython 3.12 but contain
  `RESULTS_PENDING` and no `measurements.txt`: no numbers were produced. Not reused. I read only the two report
  headers (`through-5b-performance-audit.md`, the top of `through-5b-output-audit.md`) for task 6, before the host's
  heads-up that a process outside this audit wrote those clients and may have run CPU-heavy work 01:03–01:13; I did
  not open, run or copy anything under `bench/through-5b/`. None of my timed runs falls in that window (my first timed
  run started after 01:30); every timed run checks the load average and `ps` for other busy interpreters, clients,
  compilers or builds first (`run_perf.py`), and is repeated once if either was busy.

## 1. Environments

Machine: Apple M3 Max (12 performance + 4 efficiency cores), 64 GB, macOS 27.0.1, Apple clang 21.0.0
(clang-2100.4.1.1). All Python is Homebrew CPython 3.15.0 (the same interpreter for every venv). Pillow 13.0.0 and
numpy 2.5.5 in every venv.

**(a) Old: `docling-parse==7.28.0` from PyPI** (`/tmp/audit-runtime/venv-old`), wheel
`docling_parse-7.28.0-cp315-cp315-macosx_14_0_arm64.whl` (uploaded 2026-11-24). Pulled docling-core 2.110.0 and
pydantic 2.14.4. Correspondence to `2c1d106`: tag `v7.28.0` points at `2c1d106` ("chore: bump version to 7.28.0");
all 12 Python files in the wheel are byte-identical to `git show 2c1d106:docling_parse/<file>`. The compiled
`pdf_parsers.cpython-315-darwin.so` cannot be byte-compared (built by CI); see the toolchain control in (d).
Note: docling-core 2.110.0's `PdfTextCell` has no `clip_bbox` field, so the old model exposes no clip box
(`_PDF_TEXT_CELL_HAS_CLIP_BBOX` is false).

**(b) New: docling-pdf at HEAD `80969cf`**, built out of tree: `git archive 80969cf | tar -x -C
/tmp/audit-runtime/src-new`, then, as `.github/workflows/wheels.yml`'s macOS arm64 job sets it,
`env CMAKE_BUILD_TYPE=Release ARCHFLAGS="-arch arm64" MACOSX_DEPLOYMENT_TARGET=14.0 CMAKE_OSX_ARCHITECTURES=arm64
BUILD_THREADS=8 uv build --wheel --python python3.15` (PEP 517 isolated build: `setup.py` → `local_build.py` →
CMake Release, externals built from source; the log shows `cxx-flags: -Wall -Wno-sign-compare -O3 -arch arm64`).
Result `docling_pdf-8.0.0-cp315-cp315-macosx_27_0_arm64.whl` (sha256 `d38a5d8c…612df11`; `_native` 0.57 MB,
`libdocling_pdf.dylib` 9.97 MB). Installed with `--no-deps` into `venv-new` (numpy, Pillow only) and `venv-both`
(the old wheel plus the new one, for the in-process differential check). `import docling_pdf` loads neither
docling_core nor pydantic. ABI version 0. One build hiccup: GitHub stalled the nlohmann/json clone twice; the third
automatic retry of CMake's ExternalProject succeeded (same tag v3.12.0, header-only; nothing patched).

**(c) C++ client** (`bench/audit-runtime/perf_client.cpp`) against `include/docling_pdf.hpp` (the `src-new` copy is
identical to the repo's `include/`) and the very `libdocling_pdf.dylib` the Python binding of `venv-new` loads:
`clang++ -O3 -std=c++20 -arch arm64 -I src-new/include perf_client.cpp -L <venv-new>/docling_pdf -ldocling_pdf
-Wl,-rpath,…`. So new-Python and new-C++ share one engine binary; only the client layer differs.

**(d) Toolchain control (extra):** `2c1d106` built locally the same way (`/tmp/audit-runtime/src-old`,
`docling_parse-7.28.0-cp315-cp315-macosx_27_0_arm64.whl`, flags `-O3 -arch arm64`) into `venv-oldlocal`, so the
old/new comparison can be repeated with one compiler (§3.4).

**(e) Old native driver:** not used. The only old native build on disk
(`scratch-performance-refresh-20261127-103104-3a1`) records `source_revision 7835189` (step 3a.1), not `2c1d106`,
and `run_scaling` does not exist at `2c1d106`.

## 2. Output parity (differential: old wheel against new, no reference files)

### 2.1 Method

`bench/audit-runtime/parity.py` imports both libraries into one interpreter (`venv-both`; module names differ,
each loads its own native code) and uses each as a client would:

- **old**: `DoclingThreadedPdfParser` + `PageParseResult.get_page()` (`SegmentedPdfPage`), `get_shape_lines()`,
  `get_connected_shape_bounding_boxes()`, `intersects_with()`, `get_marked_content()`, `get_image()` (default,
  cropped, scale 2), `get_annotations()`;
- **new**: `Parser` / `PageRequest.range` / `Run`, `Page.cells/shapes/images/widgets/hyperlinks`, `geometry`,
  `shape_lines()`, `connected_shape_bounds()`, `intersects()`, `render()` (eager, cropped, scale 2),
  `encoded_image()`, `document_info()`.

Each document is processed in chunks of 16 pages (old `load(page_range=…)`, new `PageRequest.range`), 8 workers each.
Per page it compares, with exact float equality (NaN = NaN):

| Table | Row compared |
|---|---|
| char / word / line cells | 8 quad corners, text, font_key, font_name, rendering_mode, left-to-right, widget |
| shapes (one row per subpath) | point list, has_graphics_state, line width, miter limit, cap, join, dash phase, dash array, flatness, stroke RGB, fill RGB |
| images | old: visible placements with the visible box; new: rows with `is_visible`, `visible_*` box when `has_visible_bbox` (the old rule) |
| image pixels | old `BitmapResource.image.pil_image` (RGBA) against new `encoded_image(i)` bytes decoded the way the old Python did (PIL for JPEG/JPX, `frombytes` for 8-bit raw), SHA-256 of RGBA |
| widgets, hyperlinks | box + every string field (`None` for empty, the old model's rule) |
| shape lines, connected shape bounds | every box |
| marked content | old `get_marked_content()` against char rows with `mcid >= 0` or an artifact type |
| intersects | 10 probe boxes × {chars, shapes, bitmaps} |
| geometry | crop/media/bleed/trim/art boxes, page width/height |
| render | RGBA bytes of the scale-1 page image, a crop of it, and a scale-2 re-render of every 7th page; differing pixels counted and boxed |
| document | page count, language, XMP text, outline (title, level, target page), structure present, load errors |

Old model fields that carry no decoder data (`orig`, `index`, `rgba`, `confidence`, `from_ocr`) were checked to
hold their placeholder values on every row (L140). A self-check (`parity_selfcheck.py`) compares a real page with
itself (equal) and catches 8 single-value perturbations (one text character, one coordinate +1e-12, one shape row,
one pixel bit).

Runs: (A) **matched settings, render**: old threaded renderer at scale 1 with every content level materialized and
bitmap bytes on; new renderable request with eager `RenderConfig(scale=1)` and `keep_image_bytes`. (B) **each side's
defaults, parse only**: `ThreadedPdfParserConfig()`/`DecodeConfig()` against `PageRequest.range(doc, a, b)`. Defaults
that differ: old materializes bitmap bytes by default (`include_bitmap_bytes=True`), new does not
(`keep_image_bytes=False`); old `DecodeConfig` still had the dead `enforce_same_font` etc. (no effect). Every other
content default is the same (char normalization, actual text, duplicate removal, clips, glyph placeholders, crop box).

### 2.2 Results

**(A) Matched settings, with render** — regression corpus, all 466 documents, **all 4,686 pages** (6.2 min), and
a bo767 sample (every 20th document from index 3, 39 documents, 1,779 pages; `bo767-parity.txt`):

| | Regression (4,686 p.) | bo767 sample (1,779 p.) |
|---|---|---|
| load failures, page errors, page counts | none, none, all equal | none, none, all equal |
| char / word / line cells (every field above) | 8,988,360 / 1,604,971 / 305,404 rows: **identical** | 2,252,957 / 370,612 / 99,228: **identical** |
| shapes | 596,313 subpaths: **identical** | 59,774: **identical** |
| image placements (visible, box) | 18,740: **identical** (+896 invisible rows only the new API lists) | 3,440: **identical** (+196) |
| image bytes | identical bytes (see class 3) | identical |
| widgets / hyperlinks | 316 / 3,197: widgets identical; links see class 2 | 1 / 561: idem |
| shape lines, connected bounds, marked content, 30 `intersects` probes per page, geometry boxes | **identical** | **identical** |
| page image, scale 1 (eager), RGBA bytes | **4,685 pages byte-identical**; the 4,686th see class 4 | **1,778 byte-identical** (+1, class 4) |
| crop of the eager image (box at odd fractions) | identical on every page | identical |
| scale-2 re-render (every 7th page, 792 pages in all) | identical | identical |
| outline (title, level, target page) | 2,602 entries in 466 documents: identical | 118: identical |
| language | identical | identical |
| structure tree present | same 69 documents | same 17 |

Old placeholder fields: on every row `orig == text`, `index ==` position, `rgba` the default, `confidence` 1,
`from_ocr` false (0 violations), so dropping them (L140) loses no data. Every old shape is a single subpath
(`index` never repeats, `parent_id` always 0), so the new one-row-per-subpath table loses no grouping.

**Difference classes** (every difference found; nothing else differs):

1. **XMP text** (156 of 156 regression documents with XMP; 32 of 39 bo767): old `meta_xml` deletes every CR/LF and
   collapses whitespace runs, inside values too; new `xmp`/`xmp_text` are the raw packet. Checked on two documents:
   old equals new with newlines removed (one), and old is shorter by whitespace runs (other). **Explained** (B41) and
   **user-approved** (L87, Q20: raw bytes).
2. **Hyperlink URIs** (38 of 3,197 regression links in 11 documents; 70 of 561 bo767 links): the old *model* passes
   the URI through docling-core's `AnyUrl | str`, which percent-encodes spaces (`%20`), adds a trailing `/` to bare
   hosts and drops a trailing NUL; the new API gives the raw string. `link_check.py` passed every new URI through the
   old model's type: **1,650 of 1,650 and 165 of 165 then equal**. So the engine output is unchanged; only the
   docling-core normalisation is gone. **Explained, user-approved** (L141: the regression comparator normalises the
   same way). Note for clients: the raw URI can end in `\x00` (`11831013430589524848.pdf` p. 1).
3. **Bitmap pixels**: for every visible placement, old `get_image_as_bytes()` and new `encoded_image(i).bytes` were
   compared on the pages flagged by the pixel check: **identical bytes**. Where the old model had a decoded
   `pil_image`, decoding the new bytes with PIL as the old code did gave the same RGBA hash on every placement. The
   only flags (4 pages, 99 placements) are placements the old model left as `PLACEHOLDER` (1-bit raw images labelled
   `"RGB"`, CCITT labelled `"raw"`) that my client decoded thanks to the new `bits_per_component`/format fields.
   Labels differ by design (`ccitt` vs `raw`, colour model `other` vs `"RGB"`; spec §9). **No data difference.**
   But note the **capability change**: the old `SegmentedPdfPage` handed out decoded RGBA images (`include_bitmap_bytes`,
   default on); the new API hands out encoded bytes and every client must decode them itself (B35 post-v1 plans
   decoded pixels). Docling's native-picture path (`get_embedded_image`) needs that decode step.
4. **One page per corpus refused by the old model, not by the engine**: `ga-drivers-manual-2023-2024.pdf` p. 4 and
   bo767 `1165395.pdf` p. 178 raise `ValueError: Decoded image exceeds size limit of 20971520 bytes` in docling-core
   (`ImageRef.pil_image` re-reads its own PNG data URI). Re-run with `DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`:
   both pages then identical in every table and pixel. Old-model artefact; with Docling's default
   (`include_bitmap_images=False`) it does not occur.
5. **Page rotation field** (43 regression pages, 28 bo767): old `dimension.angle` is the residual after normalisation
   (0 for a `/Rotate 90` page, 360 for five pages), new `geometry.rotation` is the applied `/Rotate` (90, 180, 270, 0).
   All boxes are identical. **Explained** (spec §7 "not the legacy angle", step4b scoping b11, pre-existing); a host
   decision, **no user decision found**. The old residual is no longer available (I found no consumer of it in
   Docling's backend).

**(B) Each side's defaults, parse only** (regression, all 4,686 pages, 5.3 min): the same row counts and the same
result as (A) in every table: identical except classes 1, 2, 4 and 5 above (with the same counts). So a
renderable request does not change parsed content, and the only default that differs (decoded bitmap images in
the old model, none in the new) changes what is handed out, not what is parsed.

**Verdict.** On 6,465 pages (all of the regression corpus plus 1,779 bo767 pages) the new public API returns, to
the bit, the same text cells, shapes, image placements and bytes, widgets, shape queries, intersections, geometry
boxes, outline and rendered pixels (scale 1, crop, scale 2) as docling-parse 7.28.0. Every difference is either the
old docling-core model's own normalisation (URLs, XMP whitespace, the 20 MB image guard) or a field that changed
meaning (rotation); all are explained in the ledger or spec, and all but the rotation field have a user decision.

**New data the old API did not expose** (seen in the run): the clip box of 1,111,199 char, 195,945 word and 73,424
line cells (regression; docling-core 2.110.0's `PdfTextCell` has no `clip_bbox`, so the old model dropped it), the
896 invisible image placements with `is_visible`, image format/colour model/bits per component, per-cell `mcid`
and artifact type (old: only through `get_marked_content()`), `space_width`, the axis box columns, and the shape
bounds.

### 2.3 Capabilities: what the old API exposed that the new one does not, and the reverse

Checked against the 7.28.0 wheel's `pdf_parser.py` and the HEAD stubs; runtime-confirmed where marked (R).

| Old (7.28.0) | New (HEAD) | Status |
|---|---|---|
| `SegmentedPdfPage.bitmap_resources[i].image` decoded RGBA (`include_bitmap_bytes`, default on) | encoded bytes + format/colour model/bits (R: same bytes); the client decodes | **capability moved to the client**; decoded pixels per placement are B35 (post-v1). No user decision recorded on giving clients undecoded bytes only (L79 A2 chose the encoded-image API) |
| `PdfAnnotations.form` (raw AcroForm dump) | page `widgets()`, `PdfEditor.get_fields()` | dropped, user L161 |
| `PdfStructure` model with `resolve_role()` | `DocumentInfo.structure_tree` JSON text | shape changed, role resolution left to the client; user L159, L177 A-D1 |
| `meta_xml` normalised text; `PdfDocument.get_meta()` (docling-core `PdfMetaData`) | raw `xmp` / `xmp_text` (R) | user L87 |
| `dimension.angle` (residual) | `geometry.rotation` (applied `/Rotate`) (R) | changed meaning; spec/b11, host |
| `Timings.raw_data` per occurrence | `timings()` summed per key | user-accepted gap, B58 |
| `DecodeConfig.release_native_memory_every_n_pages` (Docling sets 128) | no route in any binding | B57, L182 (user: accept, documented) |
| non-threaded `DoclingPdfParser`/`PdfDocument.get_page(n)` (random access) | none on `Parser`; `PdfEditor.page(n)` | user directive L62 |
| `get_page(content_config)` per-page escalation (COMPUTE → MATERIALIZE) | decode-time switches; kept tables are always readable lazily | equivalent |
| `get_image(cropbox=…)` with a top-left `BoundingBox`; `intersects_with(bbox)` either origin | `RenderConfig(crop=Rect)`, `intersects(Rect, mask)` bottom-left only | client converts (R: identical results) |
| `visualize.py`; `pdf_reader`/`pdf_writer` | gone; `docling_pdf.compat.pypdf` | L17/L62 (j) |
| `PageParseResult.get_marked_content()` | char-cell `mcid`/`artifact_*` columns (R: identical) | equivalent |
| Docling's private `_require_page_decoder().get_page_shapes()` (thin shape boxes) | `Page.shapes()` (R: one row per subpath, identical to the old public `PdfShape`; every old path had one subpath) | equivalent |

New: C ABI, C++ SDK, Rust; zero-copy columns; `text(plain|layout)`; clip boxes on cells (R: 1.1 M char cells
carry one); invisible image placements; encoded images with metadata; `DocumentInfo` (info dictionary, named and
open destinations, attachments, scripts, page labels, encryption, viewer preferences, page layout/mode, tagged
flag); multi-document runs; per-document cancel; render config options (canvas size, crop, debug overlays)
per call; process-wide log callback.

## 3. Performance

### 3.1 What Docling reads per page (the workload)

From `docling_release/docling/backend/docling_parse_backend.py` (`ThreadedDoclingParseDocumentBackend`) and its
callers (`page_preprocessing_model.py`, the OCR, layout, table and form models), with Docling's defaults
(`render_pages=True`, `render_scale=1.0`, `images_scale=1.0`, `include_bitmap_images=False`,
`release_native_memory_every_n_pages=128`, one parser per document, `parser_threads` from the accelerator options):

- decode config: `enforce_same_font=True`, `do_char_normalization=True`, release every 128 pages;
- content: char cells **computed, not materialized**; word and line cells **materialized**; shapes computed (for the
  render); bitmaps materialized **without bytes**; widgets and hyperlinks always (the old `get_page()` builds them);
- per page: `get_segmented_page()` → `get_page()` (the docling-core `SegmentedPdfPage`), then Docling's own
  top-left flip of every cell; `get_page_image(scale=1)` → the eager image, `.convert("RGB")` (cached by Docling);
  `get_shape_lines()`; `get_connected_shape_bounding_boxes()`; `get_bitmap_rects()`; `get_text_cells()` (line
  cells); `has_content_in()` (OCR); `get_text_in_rect()` (tables); crops through `get_page_image(scale, cropbox)`;
  `get_thin_shape_boxes()` reads the private `_require_page_decoder().get_page_shapes()` (form model);
  `get_document_outline()` reads `get_annotations().table_of_contents`.

Workloads of the clients (`bench/audit-runtime/perf_client.py`, `perf_client.cpp`):

- **parse**: decode as above (char cells not kept), then per page read word and line cells (8 quad coordinates,
  rendering mode, text, font name and key), the visible image placements (box), widgets (box, text, field name),
  hyperlinks (box, URI), shape lines and connected shape bounds.
- **render**: parse + the eager page image at scale 1, handed to PIL and converted to RGB (C++: RGBA → RGB into a
  new buffer). Docling's own cell flip, OCR, crops and model inference are not in either workload.

Clients: **py-old** (7.28.0 wheel, configured exactly as Docling's backend, consumed through `get_page()` and the
result's queries); **py-new-col** (whole columns: numpy over the memoryviews, `text()` lists); **py-new-row** (the
row views, `for c in table: c.r_x0 …`); **cpp** (C++ SDK, columns). Checksums (sum of coordinates, text lengths,
row counts) agree between all clients on every run (C++ counts UTF-8 bytes, Python code points, so the text-length
term differs on non-ASCII text by design). Each run: a fresh process, documents read into the page cache before
the timer, one parser per document (Docling's pattern), queue bound 32. The timer runs from the first parser's
construction to the last one's close. CPU = user + system of the process; "main" = the consumer thread's CPU; "wait"
= time the consumer was blocked in `next()`; peak RSS = `ru_maxrss`.

Sample: bo767 revision `221c19e7`, every 20th document of the sorted list from index 7 (38 documents, 3,683 pages,
1 to 566 pages per document; `bench/audit-runtime/bo767-sample.txt`). The full corpus has 767 documents and 54,730
pages.

### 3.2 Results (96 runs, 3 per configuration, 01:31–02:15)

Every run started with no other busy interpreter, client, compiler or build (`busy_before` empty in all 96) and a
1-minute load of 2.9–6.0 (the upper values are the decaying tail of the previous run; the background apps alone
were about 2.7–3.5). The spread within each configuration is ≤ 2 % (min–max below), so the ordering is not noise.
Checksums are identical across all 48 parse runs and all 48 render runs (all four clients read the same values).
Raw: `/tmp/audit-runtime/perf-main.jsonl`; summary `bench/audit-runtime/perf-main.summary.txt`.

Corrected table (py-old re-run with its imports outside the timer, §3.3, 06:15–06:35; the new clients from the first
matrix, confirmed in the same later session at 12 threads: new-col parse 794.8, render 387.7 pages/s, within 1 %).

**parse** — median pages/s (min–max), CPU s, peak RSS MiB; n = runs

| threads | py-old | py-new-col | py-new-row | cpp | new-col / old | new-col / C++ | new-row / C++ |
|---|---|---|---|---|---|---|---|
| 1 | 132 (131–132), 35 s, 921 MiB, n=3 | 138 (138–139), 28 s, 539 MiB, n=3 | 139 (137–140), 28 s, 536 MiB, n=3 | 139 (138–139), 27 s, 483 MiB, n=3 | 1.05x | 99.7% | 100.0% |
| 4 | 339 (335–340), 38 s, 1371 MiB, n=3 | 440 (436–443), 30 s, 629 MiB, n=3 | 438 (434–440), 30 s, 630 MiB, n=3 | 440 (438–442), 30 s, 608 MiB, n=3 | 1.30x | 100.1% | 99.6% |
| 8 | 370 (370–371), 39 s, 1547 MiB, n=3 | 668 (668–669), 33 s, 729 MiB, n=3 | 669 (667–671), 33 s, 697 MiB, n=3 | 670 (670–670), 33 s, 651 MiB, n=3 | 1.80x | 99.7% | 99.9% |
| 12 | 387 (385–388), 41 s, 1610 MiB, n=3 | 800 (794–805), 37 s, 801 MiB, n=3 | 795 (795–803), 37 s, 811 MiB, n=3 | 800 (788–804), 36 s, 781 MiB, n=3 | 2.07x | 100.0% | 99.4% |

**render** — median pages/s (min–max), CPU s, peak RSS MiB; n = runs

| threads | py-old | py-new-col | py-new-row | cpp | new-col / old | new-col / C++ | new-row / C++ |
|---|---|---|---|---|---|---|---|
| 1 | 47 (46–47), 88 s, 1436 MiB, n=3 | 46 (46–47), 81 s, 990 MiB, n=3 | 47 (46–47), 81 s, 991 MiB, n=3 | 46 (46–47), 80 s, 879 MiB, n=3 | 0.99x | 100.0% | 100.2% |
| 4 | 151 (151–152), 93 s, 1733 MiB, n=3 | 166 (166–167), 86 s, 1293 MiB, n=3 | 166 (166–166), 86 s, 1288 MiB, n=3 | 166 (166–167), 85 s, 1219 MiB, n=3 | 1.10x | 99.9% | 99.8% |
| 8 | 216 (214–216), 96 s, 1988 MiB, n=3 | 292 (292–292), 89 s, 1194 MiB, n=3 | 292 (291–292), 89 s, 1186 MiB, n=3 | 292 (291–293), 89 s, 1125 MiB, n=3 | 1.35x | 100.2% | 100.0% |
| 12 | 242 (240–243), 99 s, 2259 MiB, n=3 | 389 (387–390), 94 s, 1308 MiB, n=3 | 387 (386–388), 94 s, 1321 MiB, n=3 | 390 (389–390), 93 s, 1267 MiB, n=3 | 1.61x | 99.7% | 99.3% |

(The first matrix with the import inside the old timer gave py-old 130 / 328 / 360 / 377 parse and 46 / 149 / 211 /
236 render pages/s; `perf-main.summary.txt`.)


Consumer-thread CPU (main thread) per page (py-old: the corrected runs) (median, ms/page; 3,683 pages):

| | py-old | py-new-col | py-new-row | cpp |
|---|---|---|---|---|
| parse, 1 thread | 2.23 | 0.40 | 0.43 | 0.31 |
| parse, 12 threads | 2.41 | 0.53 | 0.59 | 0.40 |
| render, 1 thread | 2.99 | 0.48 | 0.52 | 0.36 |
| render, 12 threads | 3.17 | 0.74 | 0.80 | 0.53 |

and the time the consumer spent blocked waiting for the next page at 12 threads: parse old 1.8 s of 9.5 s wall,
new-col 3.1 s of 4.6 s, C++ 3.2 s of 4.6 s; render old 5.0 s of 15.2 s, new-col 7.3 s of 9.5 s, C++ 7.5 s of 9.5 s.

**Reading.**

- **New Python = C++ SDK at every thread count, both workloads** (99.3–100.2 %; the C++ client is not faster within
  the run-to-run spread). Total CPU is the same too (e.g. render 12 threads: 94.0 s Python, 93.3 s C++). The
  consumer thread is idle most of the time (blocked in `next()`), so the Python layer is not on the critical path:
  at 12 threads it spends 0.5–0.8 ms per page while the workers deliver a page every 1.25 ms (parse, 800 pages/s)
  or 2.6 ms (render, 390 pages/s), so the workers stay the limit.
- **Row-wise Python is as fast as columnar** in this workload (≤ 0.7 % slower; +0.06 ms/page of consumer CPU), because
  Docling's per-page read is a few hundred word/line rows; the 3c micro-benchmark's 30× per-cell gap does not show
  at this granularity. It would on char-cell-heavy consumption.
- **Against 7.28.0 as Docling uses it:** equal at 1 thread for render, +5 % for parse; then the gap opens with
  threads: **parse 2.07×, render 1.61× at 12 threads**. The old Python consumer costs 2.2–3.2 ms per page
  (pydantic `SegmentedPdfPage`, `BoundingBox` per shape box, two image copies), so from 4 threads on it is busy
  70–90 % of the wall time and caps the pipeline (old parse: 339 → 370 → 387 pages/s from 4 to 12 threads; old
  render 216 → 242 from 8 to 12).
- **Memory:** peak RSS is 42–54 % lower for parse (12 threads: 801 vs 1,610 MiB) and 31–42 % lower for render
  (12 threads: 1,308 vs 2,259 MiB) — new without any periodic native-memory release, old with Docling's release every
  128 pages. New Python is within 3–12 % of the C++ client's RSS (the interpreter, numpy and Pillow).
- **CPU:** new uses less total CPU than old for the same pages (parse 12 threads: 36.7 vs 41.1 s; render 1 thread:
  80.8 vs 87.7 s): the removed model building, not the engine.
- **Scaling of the engine itself** (C++ client): parse 139 → 800 pages/s (5.8× on 12 threads), render 46.5 → 390
  (8.4×). Part of the parse ceiling is the per-document schedule (one parser per document, 12 of the 38 documents
  have under 12 pages); §3.4 runs all documents in one run.

### 3.3 A correction to my own first matrix

In the 96-run matrix above the old client imported `docling_parse.pdf_parser` (docling-core, pydantic) inside the
timer, the new clients imported `docling_pdf` outside it. That import costs 0.35–0.42 s per process (measured three
times; `docling_pdf`: 0.007 s). It biases old parse at 12 threads by about 4 % and render by about 2 % against the old
side; at 1 thread it is under 1.5 %. I moved every library import before the timer (`perf_client.py`) and re-ran all
24 old runs and the adapter runs (§4); the table in §3.2 is the corrected one. Consumer CPU of the corrected old
client: 2.23 (parse) and 2.99 (render) ms/page at 1 thread, 2.41 and 3.17 at 12 threads. The background apps were
busier in that later session (macOS `mediaanalysisd` at ~1.1 cores, not caught by my process filter, which looks for
interpreters, clients and builds); the same-session re-check of py-new-col at 12 threads moved by under 1 %.

### 3.4 Controls (12 threads, 3 runs each, same session, `perf-controls.jsonl`, first client version)

| Client | parse pages/s | render pages/s | peak RSS parse / render |
|---|---|---|---|
| py-old (Docling's release every 128 pages) | 378.5 | 233.6 | 1,585 / 2,209 MiB |
| py-old, release 0 (B57: what the new API always does) | 378.2 | 235.3 | 1,659 / 2,235 MiB |
| py-oldlocal (2c1d106 built here with the same compiler as the new wheel) | 376.3 (one run 262, two 378) | 230.7 | 1,702 / 2,318 MiB |
| py-new-col | 800.4 | 387.6 | 802 / 1,297 MiB |

- The periodic native-memory release changes neither throughput nor peak RSS measurably on this sample (≤ 5 % RSS
  either way, inside the run spread). So the missing route (B57) does not explain the RSS gap, and the old/new
  comparison is not tilted by it.
- Rebuilding 7.28.0 with this machine's compiler does not make it faster (render 1 % slower, parse equal apart from
  one slow first run of that venv). The old/new gap is therefore not a compiler or build-flag artefact.

### 3.5 Quiet re-run of the headline configurations (12 threads, 06:44–06:58)

The host reported memory-heavy probes and leak loops of another audit between about 06:15 and 06:43, which overlaps
§3.3's old re-run, §4's adapter runs and the first all-documents runs. After 06:44 nothing else of the audit ran. I
re-ran every 12-thread headline configuration (5 clients × 2 workloads × 3, per document; 3 clients × 2 × 3 with all
documents in one run) with a stricter gate (load ≤ 4.5, no busy interpreter/client/build; all 48 runs passed it on
the first attempt, load 3.5–4.5; `perf-quiet.jsonl`, `perf-quiet-alldocs.jsonl`, `perf-quiet.summary.txt`).
**The quiet runs agree with the earlier ones within 0.5–1.5 %** (e.g. py-old parse 389.2 vs 386.9, render 239.3 vs
241.8; py-new-col 804.5 vs 800.3 and 388.9 vs 388.6; adapter 513.4 vs 514.1 and 329.0 vs 327.4), so the earlier
numbers stand; where they differ I prefer the quiet ones below.

| 12 threads (quiet), pages/s, median of 3 | py-old | py-new-col | py-new-row | cpp | py-new-adapter | new-col / old | new-col / C++ |
|---|---|---|---|---|---|---|---|
| parse, one parser per document (Docling) | 389.2 | 804.5 | 795.8 | 803.6 | 513.4 | **2.07×** | **100.1 %** |
| render, one parser per document (Docling) | 239.3 | 388.9 | 388.9 | 388.7 | 329.0 | **1.63×** | **100.1 %** |
| parse, all 38 documents in one run | 410.6 | 899.8 | – | 904.1 | – | 2.19× | 99.5 % |
| render, all 38 documents in one run | 287.5 | 420.8 | – | 420.5 | – | 1.46× | 100.1 % |
| peak RSS parse / render, per document (MiB) | 1,614 / 2,310 | 804 / 1,321 | 799 / 1,312 | 778 / 1,272 | 1,168 / 1,745 | | |

One run with all documents removes the per-document start-up and tail: +12 % parse and +8 % render for the new
clients, +5 % / +20 % for old (old render pays about 43 ms per document for constructing its renderer on the consumer
thread: 0.34 s for 8 constructions in the profile, §3.6). New Python stays equal to C++ there too.

### 3.6 Where the Python time goes, and does native work run without the GIL?

cProfile of the consumer thread (`prof-*.txt`, 8 documents / 743 pages, 12 threads; profiler overhead inflates the
absolute numbers):

- **old**: `_to_cells_from_decoder` is 1.79 s of the 2.75 s render run (2.4 ms per page): per cell a pybind11 getter
  round trip for every field, `PdfTextCell` validation (480 k `validate_python` calls, 0.35 s) and the per-cell
  `rgba.model_copy()` (234 k calls, 0.50 s, the "per-instance mutable default" of plan §11); then
  `BoundingBox` models for every shape-line and connected-bounds box; the page image crosses as `bytes` (copy 1), is
  `PIL.frombuffer(...).copy()`'d (copy 2) and converted to RGB (copy 3).
- **new, columns**: 0.19 ms per page in the profile for everything the client reads (numpy reductions over
  zero-copy views, `text()`/`font_*()` string lists, box tables); the page image is a zero-copy view handed to
  `PIL.frombuffer`, so the only copy is Docling's RGB conversion. The rest of the 0.5–0.7 ms consumer CPU per page
  is `next()` itself (waking up, handing over the page), which the C++ client pays as well (0.39–0.51 ms/page).
- **new, rows**: +0.06–0.07 ms per page over columns (about 0.3 ms per page in `acc_new_cells_row` for ~370 word and
  line rows read field by field).

GIL: the workers are native threads that never call into Python; `next()`, `render`, `shape_lines` and
`connected_shape_bounds` release the GIL (spec §1.9). Evidence at runtime: at 12 threads the Python process burns
the same CPU as the C++ client (render 93.8 vs 93.4 s for 9.47 s wall, i.e. 9.9 cores busy) and delivers the same
pages/s, while its main thread is busy only 27–46 % of the wall time. If the workers needed the GIL, CPU would cap
near one core. The scaling limit is the engine (C++ itself: 5.8× parse, 8.4× render on 12 threads, more with all
documents in one run), not Python.

### 3.7 Docling's crop pattern at a scale other than the eager one (`crop_bench.py`)

Docling asks the backend for crops at scale 2 (enrichment, table images) and 3 (OCR of bitmap areas) through
`get_page_image(scale, cropbox)`; 7.28.0 keeps the last scaled render per page result for cropped requests, so
several crops cost one render. The new `Page.render(RenderConfig(scale, crop))` renders the whole page for every
crop (spec §1.4) and creates its caches per call. 150 pages × 4 crops, single consumer:

| | scale 2 | scale 3 |
|---|---|---|
| old `get_image(scale, cropbox)` × 4 | 6.7 ms/page | 13.1 ms/page |
| new `render(RenderConfig(scale, crop))` × 4 | 25.6 ms/page (3.8×) | 51.2 ms/page (3.9×) |
| new, client renders once and slices (half-to-even rounding as spec §7) | 9.3 ms/page (1.4×) | 18.9 ms/page (1.4×) |

So a naive port of Docling's crop path is up to 4× slower on that step; rendering once per scale and slicing in the
client gets within 1.4× (the remaining gap: a fresh renderer and caches per call versus the old decoder's warm ones).

## 4. Does the bottleneck move into Docling? (the transitional adapter, plan §11)

`bench/audit-runtime/adapter.py` builds docling-core's `SegmentedPdfPage` from the new columns exactly as 7.28.0's
`get_page()` did for Docling's content config: validated `PdfTextCell(...)` per word and line cell with its own
`rgba` copy (the per-instance default the plan names), `BitmapResource` placeholders for visible placements,
`PdfWidget`, `PdfHyperlink`, `PdfPageGeometry`. A second variant uses `model_construct()` (no validation, still a
per-cell `rgba` copy). `adapter_bench.py` checks on every page that the adapter's model equals 7.28.0's
`get_page()` model field for field, and times only the model construction on the consumer thread (decode excluded).
The end-to-end effect is measured with `perf_client.py --impl new-adapter[-construct]` (§3).

**End to end** (12 threads, 3 runs each, imports outside the timer, `perf-adapter-fixed.jsonl`; same session):

| Client | parse pages/s | render pages/s | consumer CPU ms/page (parse / render) | peak RSS parse / render |
|---|---|---|---|---|
| py-new-col (no docling-core) | 794.8 | 387.7 | 0.53 / 0.72 | 804 / 1,279 MiB |
| **py-new-adapter** (faithful, validated) | **514.1** (−35 %) | **327.4** (−16 %) | 1.71 / 1.90 | 1,149 / 1,727 MiB |
| py-new-adapter-construct (`model_construct`) | 405.5 | 285.7 | 2.25 / 2.41 | 1,154 / 1,823 MiB |
| py-old, 7.28.0 (release 0) | 387.2 | 237.5 | 2.41 / 3.29 | 1,591 / 2,244 MiB |

- **Yes, the bottleneck moves into Docling.** With the adapter the consumer thread is busy 88 % (parse) and 62 %
  (render) of the wall time at 12 threads (6.3 s of 7.2 s; 7.0 s of 11.3 s), against 42 % and 28 % without it. The
  adapter costs about 1.2 ms per page on the consumer thread, i.e. it caps a single Docling consumer at roughly
  580 pages/s for this content before any Docling model runs.
- It is still faster than today's path (parse +33 %, render +38 % over 7.28.0), because the column read is cheaper
  than the old per-cell pybind getters and the page image no longer passes through two Python copies.
- `model_construct()` is **slower** than validated construction here (pydantic-core builds validated models in
  Rust; `model_construct` is Python), so "skip validation" is not the fix; avoiding per-cell model objects is.
- Memory: the adapter adds about 345–450 MiB of peak RSS over the column client (the pydantic pages alive in the
  queue and in the consumer), still 28 % below 7.28.0.

**Construction only** (`adapter_bench.py`, 1,915 bo767 pages, 446,391 word + line cells, consumer thread, decode
excluded): the adapter's `SegmentedPdfPage` equals 7.28.0's `get_page()` model **field for field on all 1,915 pages**
(0 mismatches, `rgba`/`orig`/`index`/`confidence` included).

| | µs per page | µs per cell | single-consumer ceiling |
|---|---|---|---|
| 7.28.0 `get_page()` | 1,924 | 8.26 | 520 pages/s |
| adapter, faithful (validated) | 1,157 | 4.97 | 864 pages/s |
| adapter, `model_construct` | 1,865 | 8.00 | 536 pages/s |
| reading the same fields as columns (no model) | 54 | 0.23 | 18,500 pages/s |

The faithful adapter is 40 % cheaper than today's `get_page()` but 21× the cost of reading the columns; it is the
largest single item on Docling's consumer thread once docling-pdf is in. Plan §11's 1.2 µs/cell estimate (a
simplified benchmark with a shared `rgba`) is 4× too optimistic for a faithful adapter: measured 5.0 µs/cell.

## 5. Optimisation opportunities seen in the measurements

1. **Docling side, the big one: do not rebuild `SegmentedPdfPage`.** The faithful adapter costs ~1.2 ms per page on
   the single consumer thread and takes 35 % of parse and 16 % of render throughput at 12 threads (§4). Reading the
   columns lazily (plan §11's U2 route) removes it. Until then, build models only for the cells a stage touches.
2. **Crops at a non-eager scale** (§3.7): either Docling's adapter renders once per (page, scale) and slices, or the
   library keeps the last caller-side render per page (as 7.28.0 did). Today a naive port pays 3.8–3.9× on that
   step.
3. **Per-call render caches**: a caller-side render builds a fresh renderer and caches (the 1.4× that remains in
   §3.7). A reusable render context (plan D-N6, deferred to "a measured need", L62 (4)) is that need if Docling
   re-renders pages.
4. **Per-document overhead**: one run over all documents is 8–12 % faster than Docling's one-parser-per-document
   pattern (§3.5). Docling could keep one `Parser` and feed it several documents (the new API supports multi-document
   runs; the old renderer cost ~43 ms per construction).
5. **Engine scaling, not the binding, is the ceiling**: 12 workers give 5.8× (parse) and 8.4× (render) over one in
   the C++ client. The consumer side is idle 54–80 % of the time, so further binding work buys nothing for this
   workload; profiling the workers (decode and Blend2D) would.
6. **Copies still on the path**: the renderer converts its canvas to RGBA8 (one copy, spec §1.4); Docling then
   converts RGBA → RGB (one more, Docling's choice). The old path had two extra Python copies (`bytes`,
   `PIL…copy()`), now gone. `text()` and the row views create Python strings, unavoidable for `str`. Shape queries
   recompute on every call (Docling calls both per page; cheap here, quadratic in shapes on chart-heavy pages).
7. **No measurable value in the missing memory-release route** (B57): release-every-128 vs none changed neither
   throughput nor peak RSS on this sample (§3.4).


## 6. Did an earlier step already produce a like-for-like, neutral comparison?

No, not of the finished new path.

- **3a.1** (`docs/performance_benchmarks/python-binding-gate.md`, L45): a frozen like-for-like spec, but its Python side
  was the pybind11 `DoclingThreadedPdfParser` building docling-core pages (the legacy path, deleted in 5b), its C++
  side the internal `run_scaling` engine driver, not the public SDK. Result: Python 207 vs C++ 307 pages/s on all of
  bo767 at 12 threads (67.6 %). L46 (user) declared these numbers context only.
- **3c** (`bench/3c-boundary/bench.py`, step3c3 report §6): per-cell micro-costs of columns vs row views on three
  pages; L46 calls it "a design measurement only"; no threads, no end-to-end throughput.
- **Plan §1** ("native 139 s vs Python replay 281 s"): rev 2's C6 number on the legacy path.
- **Published result pages** (`docs/performance_benchmarks.md`): historical; since 5b the native driver releases
  memory every 128 pages and the ported replay does not, so new native and replay rows are not comparable (L182,
  B57; the page says so itself).
- **`through-5b-performance-audit.md`** (untracked, today): designed such a comparison but holds `RESULTS_PENDING`.

L46 scheduled the investigation for 5c "with the like-for-like drivers"; it had not been run. §3 below is, as far
as I can find, the first measurement of new-Python against the public C++ SDK on the same engine binary, and of
both against the released 7.28.0 wheel used as Docling uses it.

## 7. Summary and verdict

**Parity.** On all 4,686 regression pages and 1,779 bo767 pages, the new public API returns bit-identical cells
(char/word/line, every field), shapes, image placements and image bytes, widgets, shape queries, intersections,
geometry boxes, outline, language and rendered pixels (scale 1, crop, scale 2) to docling-parse 7.28.0, with each
side's defaults and with matched settings. Difference classes, all explained: (1) XMP whitespace (old collapsed it;
user L87); (2) hyperlink URIs (old docling-core `AnyUrl` normalisation; 1,815 of 1,815 equal after it; user L141);
(3) bitmap labels and decoded pixels: same bytes, but the new API no longer hands out decoded images (B35, client
must decode); (4) two pages the old docling-core model refused (20 MB image guard), identical with the guard raised;
(5) `rotation` vs the legacy residual `angle` (spec, host-level, no user decision found).

**Performance** (bo767 sample, 3,683 pages, Docling's workload and per-document pattern, medians of 3; 12 threads
from the quiet re-run):

| threads | parse: old / new-Py / C++ | render: old / new-Py / C++ | new-Py ÷ old (parse, render) | new-Py ÷ C++ |
|---|---|---|---|---|
| 1 | 132 / 138 / 139 | 46.8 / 46.5 / 46.5 | 1.05×, 0.99× | 99.7–100 % |
| 4 | 339 / 440 / 440 | 151 / 166 / 166 | 1.30×, 1.10× | 99.9–100.1 % |
| 8 | 370 / 668 / 670 | 216 / 292 / 292 | 1.80×, 1.35× | 99.7–100.2 % |
| 12 | 389 / 805 / 804 | 239 / 389 / 389 | 2.07×, 1.63× | 100.1 % |

Peak RSS at 12 threads: new 804 / 1,321 MiB against old 1,614 / 2,310 MiB (parse / render). Row-wise Python is
within 1 % of columnar here.

**The user's demand** ("actual proof that python with multiple parser threads is in fact faster and not far away
from a C++ client"): **met**, with this audit's neutral clients. With 4–12 threads the new Python client is
1.3–2.1× (parse) and 1.1–1.6× (render) faster than 7.28.0 used as Docling uses it, and indistinguishable from a C++
SDK client on the same engine binary (99.3–100.2 % at every thread count). No earlier step had produced this
comparison (§6).

**What the user must know.**
1. The win holds only while Docling does **not** rebuild docling-core models: a faithful `SegmentedPdfPage` adapter
   (verified field-for-field equal) costs 1.2 ms/page on the consumer and cuts 12-thread throughput to 514 / 329
   pages/s (still +33 % / +38 % over today). The bottleneck moves into Docling.
2. Docling's crops at scale 2–3 become 3.8–3.9× slower if ported naively (no per-page scaled-render cache); render
   once and slice gets 1.4×.
3. Decoded bitmap pixels are no longer provided (bytes only); Docling's native-picture path must decode.
4. The engine, not Python, now limits scaling (5.8× parse, 8.4× render on 12 threads in C++).
5. My first matrix timed the old client's 0.36 s import inside its timer; corrected (2–4 % at 12 threads). Runs from
   06:15–06:43 overlapped another audit's probes; the quiet re-run agrees within 1.5 %.

Not done or not verified: other machines/OSes; the full bo767 corpus for timing (a 3,683-page sample); Docling end to
end (no Docling import by design); thread counts other than 1/4/8/12; memory over long runs (peak RSS only).
