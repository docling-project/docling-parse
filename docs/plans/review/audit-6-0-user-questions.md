# Audit 6 — answers to the user's audit-review questions (2026-12-08)

The user read the [master report](audit-0-master-report.md) and asked the questions below. Two agents
investigated the code at `80969cf` and the 7.28.0 base `2c1d106`. They ran probes with both versions side by side:
- [6a: render, geometry, options](audit-6a-render-geometry-options.md), with scripts in `bench/audit-6a/`
- [6b: content model](audit-6b-content-model.md), with scripts in `bench/audit-6b/`

Each answer here is short. The linked section has the evidence (file:line, probe or measurement).

## 1. Settled by the user (ledger L184)

| # | Decision | Effect |
|---|---|---|
| S1 | Python 3.10 is abandoned. docling-pdf needs ≥ 3.11, and Docling drops 3.10 too | Closes D8 → (a) |
| S2 | The second Python editor goes | Closes D1 → (a). This also moves `compat.pypdf` off the v7 editor ([6b §9](audit-6b-content-model.md#9-non-threaded-parser-and-random-page-access-confirmed-gone)) |
| S3 | `release_native_memory_every_n_pages` stays a real, public option in all four languages | Overrides plan §6 ("not public") and L60 A5. B57 now measures what the option gains. Its shape is D14 |
| S4 | The non-threaded `DoclingPdfParser` and every random-access page path in the parser stay gone. The editor's `page(n)` is not affected | Confirmed gone in all four bindings ([6b §9](audit-6b-content-model.md#9-non-threaded-parser-and-random-page-access-confirmed-gone)) |
| S5 | The word "key" leaves the user-facing API ("I don't like 'key' at all, never did") | The new name is D16 |
| S6 | The binding layer gives convenient, decoded images. Embedded bitmaps and rendered pages are handled the same way, so the user does not build images from raw bytes | The shape and timing are D20 |
| S7 | The user-facing API has one coordinate convention | Which convention is D13 |

## 2. Answers

**Crops: `get_image(cropbox=…)` against `RenderConfig(crop=Rect)`.** ([6a §1](audit-6a-render-geometry-options.md#1-crop-rendering))
- **7.28.0:** it kept the last full render at a scale for each page. A crop cut a piece of that image in Python.
- **HEAD:** every `crop=` call renders the page again, and there is no cache. This was a host decision (b8/b17,
  accepted in L80), not yours.
- **Docling's real calls** (recorded on 332 bo767 pages): 1.49 OCR crops per page at scale 3. 28 % of pages also
  get a full page at scale 2. Docling cuts picture crops from its own cache.
- **Image work per page (measured):**

  | Route | Time | Against 7.28.0 |
  |---|---|---|
  | 7.28.0 | 23.6 ms | 1× |
  | HEAD, one render per crop | 51.8 ms | 2.2× slower |
  | HEAD, one render per page and scale, then slice | 25.6 ms | 1.08× |

  The pixels were identical on all 920 requests.
- **The earlier conflict is resolved.** Each audit was right only for its own input. Audit-1 used 4 large synthetic
  crops per page. Through-5b timed a one-off first render in 7.28.0, not the crop route.
- **How to rerun:** `bench/audit-6a/`, as described in §1.4. **Open:** D12.

**Coordinate space; the bounding-box type.** ([6a §2](audit-6a-render-geometry-options.md#2-coordinate-origin))
- Everything is bottom-left with y up, and nothing is top-left. But there are three frames:
  - Parser content uses the lower-left corner of the boundary box, after `/Rotate`.
  - Page boxes (`geometry`) are rotated but not shifted.
  - Editor inputs and outputs use raw PDF user space.
- 7.28.0 used the same parser frames. Its docling-core types carried an origin flag and could flip to top-left.
- The only box type is `Rect{x0, y0, x1, y1}`. There is no four-corner type, no origin flag and no top-left
  helper. To get a top-left box: `t = height − y1`, `b = height − y0`.
- **Open:** D13 (from S7).

**The "threaded renderer" as a deletion target.** ([6a §3](audit-6a-render-geometry-options.md#3-the-threaded-renderer-deletion-target))
- "Threaded renderer" means `docling_threaded_renderer`. It was a second engine, which Docling used in 7.28.0.
- The product does not use it. Normal parse and render run through the parser engine's worker pool, with the
  eager render in the worker. Only `run_scaling` and C++ tests reach the second engine.
- Parsing is always threaded. `threads=1` is the same code with one worker, and there is no special single-thread
  path. Renders and crops after the first run on the calling thread, as in 7.28.0. The editor's `page(n)` is the
  one parse on the calling thread, which is by design.
- No single-thread path should come back. `run_scaling` existed in 7.28.0 too.
- **Open:** D4, extended. Port `run_scaling` onto the SDK once the D14 option exists, then delete both engines'
  duplicate path.

**The "fake" `max_num_*` caps.** ([6b §1](audit-6b-content-model.md#1-the-fake-max_num_-caps))
- `max_num_lines` and `max_num_bitmaps` claim to limit content per page. No decoder has ever read them, since they
  were added in #208.
- Five sibling fields were just as fake and were deleted in 5b.
- L70 (yours) listed them as options. L74 D1 (host) did not expose them, and you never answered.
- **Open:** D17.

**Annotations; why `annotations()` is dead; attachments.**
([6b §2](audit-6b-content-model.md#2-annotations), [§3](audit-6b-content-model.md#3-attachments-embedded-files))
- `docling_editor::annotations()` returns a document-level bundle that holds no annotations: form, XMP, language,
  outline and structure tree. Its contents moved to `DocumentInfo` (L159) or were dropped (L160, L161).
- Your worry is justified:
  - The parser's per-page links are only `/Link` entries with an `/A` action. **71 % of links are missing**
    (7,833 of 11,039), and 72 % of the returned rows have an empty URI. 7.28.0 behaves the same.
  - Parser rows and editor JSON use different frames, and a row cannot be matched to its editor entry.
- **Attachments:** 7.28.0's parser could not return attachment bytes. Its editor could. HEAD is the same: the
  parser gives a metadata table, and the editor's `get_attachment` returns the bytes in all four languages.
- Neither version reaches the file of a `/FileAttachment` annotation that is outside `/EmbeddedFiles`.
- There is no size limit: a 510 KiB file returned 512 MiB.
- **Open:** D18 (the annotation model) and D19 (the attachment limit).

**`do_sanitization`; replaced or mirrored in `orig`?** ([6b §4](audit-6b-content-model.md#4-do_sanitization-and-orig))
- The folds overwrite `text`: ligatures, spaces, quotes and dashes.
- 7.28.0's `orig` was a plain copy of `text`. 0 of 234,663 cells differed, so dropping `orig` lost nothing.
- `do_sanitization` is really a cache switch for line cells. Output is identical with it on or off.
- It wastes about 5 % of decode time when line cells are not requested. That is host cleanup, and you need decide
  nothing unless you want a raw-text field.

**`do_thread_safe`.** ([6a §4](audit-6a-render-geometry-options.md#4-do_thread_safe))
- It is gone (L170, yours). In 7.28.0 it affected only the CLI apps; from Python it did nothing.
- Every path now makes the thread-safe one-page copy. No path that is not thread-safe is kept.
- The copy costs 2.5 % of page time at 1 thread and 10.8 % at 12 threads, because workers wait on its lock. This
  is an optimisation candidate for after v1, not a decision.

**Lazy fields of a parsed page.** ([6b §5](audit-6b-content-model.md#5-lazy-fields))

| When it is built | What |
|---|---|
| In the worker | All decoding; word and line cells |
| On first read, then cached | Text columns, shape bounds, `text()` |
| On every call | `render()`; `encoded_images()`, which re-encodes Flate images as JPEG each time |

- Python text columns are new lists on every call, not views.
- Everything still works after unload and after the parser closes.
- Recommendation (host): put this table in the spec.

**"No decoding of images".** ([6b §6](audit-6b-content-model.md#6-no-decoding-of-images-b35))
- "Client" means any program that calls docling-pdf, including you.
- 7.28.0 decoded embedded images with Pillow into a PNG data URI, capped at 20 MB, and decoded that again on access.
- HEAD gives encoded bytes and an RGBA page render, but no PIL helper. Today you must build the PIL image yourself,
  which S6 rejects.
- **Open:** D20.

**Form data, low against high level.** ([6b §7](audit-6b-content-model.md#7-form-data))
- **7.28.0:** `PdfAnnotations.form` was a raw JSON dump of `/AcroForm`, with streams shown only as references.
- **HEAD, high level:** page widgets and `PdfEditor.get_fields()`.
- **HEAD, low level:** the editor's raw object JSON.
- That object JSON has no limit: a 220 KB form produced 1.03 GB of JSON with a 10.3 GB peak. 7.28.0 behaves the
  same.
- **Open:** D21.

**XMP; was `get_meta()` higher-level?** ([6b §8](audit-6b-content-model.md#8-xmp-and-document-metadata))
- Barely. It was a crude regex over XMP that returned `{}` on 2 of 3 files and never read `/Info`.
- HEAD gives the raw XMP plus a parser `/Info` table, which carry more.
- L87 stands, and there is nothing to decide.

**`dimension.angle` → `geometry.rotation`.** ([6a §6](audit-6a-render-geometry-options.md#6-dimensionangle--geometryrotation))
- The old `angle` was the leftover after applying the rotation, so it was 0 for every applied `/Rotate` (probe:
  `/Rotate 90` gives 0).
- HEAD reports the applied `/Rotate`. Nothing useful is lost.
- This was a host decision (b11, L71). **Open:** D15, a confirmation only.

**Timings: `raw_data` against `timings()`; what a "key" is.** ([6a §7](audit-6a-render-geometry-options.md#7-timings))
- 7.28.0 kept every occurrence: one page had 53 names, and `render_page.text` occurred 4,486 times.
- HEAD keeps one sum per name. The "key" is that name, for example `render_page.text`.
- `key` is a public field name in all four languages, the spec and the conformance files.
- The per-occurrence data still exists internally, so B58 (after v1, L178) can add it later.
- **Open:** D16 (from S5).

## 3. New decisions

> **Note (2026-12-08, L185).** This table is merged into the [master report §3](audit-0-master-report.md#3-decisions-needing-your-input-q54), which is the current list.
> **Note (2026-12-08, L196).** The owner answered all but D13 (L187–L196); the answers are in the [master report §2](audit-0-master-report.md#2-settled--do-not-ask-again).
> **Note (2026-12-08, L197).** D13 is answered: option (e), the page frame for every parser value (page boxes and outline points included) and converters to PDF user space; the editor stays in user space. Evidence: [audit-6f](audit-6f-coordinate-conventions-survey.md).

These continue the master report's D-list. D1 and D8 are settled; the rest stay open.

| # | Question | Options | Recommendation |
|---|---|---|---|
| D12 | Crop route | (a) Docling's adapter renders once per page and scale, then slices; (b) also a native "cut a held image" call; (c) a cache inside the page; (d) a true region render | (a) now. Add (b) if you want it in the binding |
| D13 | The one coordinate convention (S7) | (a) Keep bottom-left. Name one "page frame" and move `geometry` and the editor onto it; (b) keep three bottom-left frames, documented; (c) top-left everywhere, as Docling uses | 6a recommends (b) plus one name. S7 points to (a). Your call |
| D14 | Shape of the memory-release option (S3) | (a) A parser option, default 0; (b) per request | (a) |
| D15 | `rotation` = applied `/Rotate` (host b11) | (a) Confirm; (b) restore the old leftover `angle` | (a) |
| D16 | The name that replaces `key` (S5) | `step`, `name`, `stage` | `step`, before 5c |
| D17 | `max_num_lines` / `max_num_bitmaps` | (a) Delete them, and build real limits under D3; (b) implement them as named | (a) |
| D18 | Annotation model | (a) One page-level table of every `/Annots` entry, keyed by its position, the same in parser and editor; dead chain deleted now ([6b §2.4](audit-6b-content-model.md#24-one-coherent-model-proposal)); (b) keep only links and widgets | (a); the table after v1, the deletion now |
| D19 | Attachment byte limit | `max_bytes` on `get_attachment` before the freeze; `/FileAttachment` annotation files after v1 | Yes; this joins D3 |
| D20 | Decoded images (S6) | (a) `decoded_image(i)` returning the same RGBA `Image` type as `render()`, with the renderer's decoders and a pixel cap, plus `Image.to_pil()` in Python; (b) `to_pil()` only | (a), in v1, because Docling needs it |
| D21 | Form object JSON | A node budget on the object JSON in v1; per-widget records in `get_fields` after v1 | Yes; the budget joins D3 |

Host cleanup without a decision:
- Run the line-cell cache only when asked, then delete `do_sanitization`.
- Spec the text folds and the lazy-field table.
- Fix the stale spec line 560 that lists `do_thread_safe`.

Corrections to earlier reports: [6a §8](audit-6a-render-geometry-options.md#8-corrections-to-earlier-audits),
[6b §10](audit-6b-content-model.md#10-corrections-to-earlier-reports).

New backlog candidates:
- A form field's text cell on a page rotated by 90° gets `y0 > y1`.
- HEAD's full-page render at scale 2 is about 15 % slower than 7.28.0's.
- Attachments of `/FileAttachment` annotations cannot be reached.
- `get_fields` reports no page for 14 of 15 fields in `registration.pdf`.
