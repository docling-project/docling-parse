# Standalone product: native core, page API, editor and multi-language bindings

**Status:** draft, revision 2. The decision record was accepted on 2026-11-20; the items in §13 are still open.
**Revision 2 baseline:** `main` at `fab61f4` (v7.27.0+, 2026-11-20) **plus** PR [#467](https://github.com/docling-project/docling-parse/pull/467) "feat: add native pdf-editor" at `a102b25` ("completed step 6"), treated as landed. Revision 1 (2026-09-01) is kept as [standalone-multilanguage-bindings.rev1-2026-09-01.md](standalone-multilanguage-bindings.rev1-2026-09-01.md).
**Scope:** turn `docling-parse` from a Python-oriented C++ asset into a standalone native library with a stable C ABI, a C++ SDK, and Python and Rust bindings. A Java binding follows when there is a concrete consumer. The library has two front doors over one core: the threaded bulk **`Parser`** and the interactive **`Document`** editor that PR #467 introduces.
**Focus:** the threaded, bounded-memory parser stays the throughput path and stays iterator-based. The editor is the interactive path. Both produce the same immutable `Page`.

---

## 0. What changed since revision 1

Revision 1 was written against `main` of early September. Since then, 87 commits have landed on `main`, and PR #467 has added a second product surface. Each row below was checked against the code at the baseline; §15 lists the sources.

| # | Change since rev 1 | Where | Effect on this plan |
|---|---|---|---|
| C1 | The threaded parser exposes document-level data: `get_annotations(doc_key)` returns form, language, XMP, page-aware outline and the tagged-PDF structure tree. It is built lazily, once per document. | #341, #337, #472, #476; `pdf_decoder<DOCUMENT>::get_annotations` | Rev 1's "hard migration gate" (§8) is **closed in Python**. `DocumentInfo` still needs a typed native form (§2, §9). |
| C2 | Load failures are typed: `password`, `damaged`, `unsupported`, `io`, `unknown`, collected with `take_load_error`. Python has `PdfLoadError` / `PdfPasswordError`. | #414, #432; `src/parse/qpdf/load_error.h` | Rev 1's load-time error contract (§4) **exists**. The C ABI adopts these categories as they are. |
| C3 | A page selection can be given at load time (`page_numbers` or `page_range`). `scheduled_page_count` and a static page count (no full load) exist. | #350, #346 | `PageRequest` selection semantics are **already defined**. The selection is still expanded to one task per page (§4). |
| C4 | Per-document cancellation exists. Shutdown wakes blocked producers, and derived destructors join before their members are destroyed. | #474; `docling_threaded_base::cancel_document`, `shutdown_workers` | Rev 1's Phase 1 cancellation fix is **done**. Still open: **worker exception containment**. The worker lambda has no `try`, so an exception outside the per-page `try` calls `std::terminate`. |
| C5 | Measured stage costs (corpus bo767, 8 threads): decoder preparation (page isolation) **2.0%**, decode 57.3%, word cells **1.5%**, line cells **≈0%**, render 38.8%. Image work is about 66% of page processing. | `.plans/active/render-scaling-iteration-plan.md` §Step 2a | Rev 1 asked to "measure `make_page_decoder_s`": answered. Isolation **stays** for v1. Word/line cells are cheap enough to always keep. Image bytes are the real cost knob. |
| C6 | The Python layer is now the throughput ceiling. On bo767 with 12 threads, native parse+render+text takes 139 s (8.15×) while the Python replay takes 281 s (3.98×, 33% efficiency). Replay peak RSS is 3.0–5.6 GiB, against 1.2 GiB for PDFium. | `docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/index.md` | This is the quantitative case for the whole plan (§1). |
| C7 | Memory: content streams are interpreted as QPDF delivers them, token lists are no longer retained, and clip history is shared and immutable. The listed follow-ups include "reducing the separate page-shape and render-instruction representations". | #459; `.plans/active/reduce-memory-footprint.md` | `PageState` must not hold two full copies of the same geometry (§6). |
| C8 | Rendering grew a process-wide system-font resolver singleton, a content-keyed shared embedded-face cache plus a renderer-local face cache, per-worker FreeType, glyph-bbox and canvas caches, FreeType rendering of tricky TrueType fonts, CJK fallback, and lcms2. On Windows, render buffers may not live in `thread_local`. | #478, #462, #433, render-scaling §3d | Resolves rev 1's open **font-cache ownership** question with a `RenderContext` (§2, §6). |
| C9 | Image samples are decoded only for images the page draws. Decode can **reduce resolution for the eager render scale** (`bitmap_target_pixels_per_unit`). A later, finer render decodes again from the encoded bytes the page holds (`bitmap_instruction::redecoded_for`). | #425, #429 | The decode is now coupled to the eager render's resolution. The contract still holds that no re-render needs the PDF (§3). The redecoder is a new item for the closure audit (§6). |
| C10 | New page content: marked-content and artifact linkage per char cell, clip boxes on cells, complete AcroForm widget state, trim/bleed/art boxes, widget and hyperlink rectangles in the page-boundary frame, and shape queries in the frame of the text cells. | #337, #443, #334, #446, #376, #344 | `page.fbs` scope grows (§8). |
| C11 | Resource lookup still imports the Python package (`docling_resources` calls `PyImport_ImportModule("docling_parse")`). The bundled assets are 23 MB. Windows non-ASCII paths are fixed. | #468; `src/pybind/docling_resources.h` | The asset policy needs a native default (§10). |
| C12 | Locale: `docling_parse/__init__.py` **sets `LC_NUMERIC` to `"C"` at import**. On `main`, 12 raw `QPDFObjectHandle::getNumericValue()` call sites bypass the locale-safe wrapper in `utils/numeric.h`; PR #467 adds 4 more (`object_json.h`, `page_ops.h`, `form_ops.h`). | `__init__.py`, `src/parse/utils/numeric.h` | The rev 1 decision "never changes the process locale" is **not true today** and needs a migration order (§14 D-N11). |
| C13 | Python 3.10–3.15 wheels on 5 platforms, 30 non-stable-ABI wheels per release. Windows amd64 is built with **MinGW-w64** and ships `libstdc++-6.dll`, `libgcc_s_seh-1.dll` and `libwinpthread-1.dll` next to the extension; Windows arm64 is built with MSVC. | `.github/workflows/wheels.yml`, `local_build.py`, `pyproject.toml` | This is evidence for the wheel-ABI decision. The C ABI artifact must not load loose MinGW runtime DLLs into foreign hosts (§10). |
| C14 | **PR #467** adds `PdfEditor` ("the preferred docling-parse API for reading, extracting text from, editing and writing PDFs"), plus the pypdf-compatible `PdfReader` and `PdfWriter` (pypdf 6.21.1) and `docling_parse.pdf_errors`. Natively: about 7k lines in `src/edit/*`, and `docling_editor` (2.2k lines) holding a source decoder plus a destination QPDF behind one recursive mutex, generation-checked page handles, immutable `pdf_source` byte transfer between documents, and categorized `pdf_edit_error`. | PR #467 | A **second front door** over the same core. Rev 1 did not anticipate it. §2, §5, §7, §11 and Phase 7 are new or rewritten. |
| C15 | In PR #467 the editor decodes pages **in place from its live QPDF** under the document lock: `extract_text` (plain/layout), `render_page`, `page_images`, `page_info`. That is a synchronous random-access decode on a mutable document. | `docling_editor::decode_page`, `render_page` | There are now two decode entry paths. Finalization has to cover both. On the editor path the hazard is use-after-*mutation*, not only use-after-free (§6). |
| C16 | In PR #467, real semantics live only in Python: SASLprep and legacy password encoding (`_pdf_password.py`), PDF-syntax string construction for annotations (`_pdf_syntax` in `_pdf_document.py`), safe file replacement with mode/ACL/fsync handling (`_pdf_output.py`), image import through Pillow (`_pdf_images.py`), and the pypdf adapters (`_pdf_compat.py`). | PR #467 Python package | These must move native, or be declared binding-only, before an editor C ABI (§7, Phase 7). |
| C17 | JSON is the editor's document-level wire format (outline, form, annotations, settings specs as `nlohmann::json`). The native exported-image type carries a **PIL mode string** (`"1"`, `"L"`, `"RGB"`, `"CMYK"`). | `src/edit/*`, `src/edit/exported_image.h` | It needs an explicit schema policy (§8). Python-isms are removed from native types (§2). |
| C18 | Docling's current backend (`docling/backend/docling_parse_backend.py`) uses only the threaded API plus `get_annotations` for the TOC. Its content selection computes char cells without materializing them, computes shapes only "so the render keeps vector content", and turns bitmap bytes **off**. Older v2/v4 backends still use `PdfDocument`. | Docling checkout `48b9b8ce` (2026-11-17) | This fixes the migration target and the defaults (§3, §9). |

---

## Decision record

**Kept** decisions from rev 1 still hold, sometimes with a sharpened wording. **Revised** decisions changed because of the evidence in §0. **New** decisions were introduced in this revision and accepted on 2026-11-20. Each has a home section with the reasoning.

### Kept

- **D-K1.** Backward compatibility is not required. The new API is not shaped around the current pydantic models.
- **D-K2.** The primary result is a live native `Page` that owns immutable decoded state and exposes queries and rendering. It is not a serialized record.
- **D-K3.** FlatBuffers defines `PageData`, the portable **persistence form** of a `Page`. It does not define `Page`, parser or editor behavior, configuration, errors or lifetimes.
- **D-K4.** A `RenderConfig` is supplied to each render call. A renderable page retains a complete render program, so changing render settings never decodes the PDF again. *Sharpened:* a finer render may decode a reduced image again **from encoded bytes the page holds** (C9). That is render-time work, not a PDF re-decode.
- **D-K5.** The only reason to re-decode the PDF is to gain a capability that was never computed: render closure, image bytes, or a different decode tuning. A re-decode returns a new `Page` and never mutates an existing one.
- **D-K6.** A `PageData` is self-contained. `Page::from_data()` restores a **query-capable** page after the parser, the document and the source PDF are gone. Render-restore is not in v1.
- **D-K7.** A returned page **co-owns its full decoded and render closure** and stays valid after the parser, the editor and the document sources are destroyed. This is shared ownership, not a defensive copy, and it is proven by the closure audit (§6).
- **D-K8.** The stable binary boundary is C. The single C header is the source of truth for every generated sys layer. C++ gets a small RAII wrapper.
- **D-K9.** Numeric parsing must give identical results under period-decimal and comma-decimal `LC_NUMERIC`. *Sharpened:* §14 D-N11 gives the migration order that makes "never changes the process locale" true.
- **D-K10.** The threaded `Parser` exposes no synchronous random-access `page(n)` decoder. It is batch- and iterator-based. *Scope sharpened by D-N2:* the rule applies to the `Parser`.

### Revised

- **D-R1 (was "decode always keeps all semantic content").** Char, word and line cells are always kept: word creation costs 1.5% and line creation ≈0% of corpus worker time (C5). **Shapes are re-opened** (§3, O1). On a synthetic one-million-line page, disabling shapes cut full-parse time from 3.14 s to 2.28 s (−27%) and peak RSS from 2,200 MiB to 1,742 MiB (−21%). Those figures were measured before the #459 streaming refactor and must be re-measured. Shapes are also a render prerequisite. A corpus-level measurement decides whether a shapes opt-out survives.
- **D-R2 (was "a parser product").** The product is one native core with **two front doors**: `Parser` for bulk throughput and `Document` for interactive editing (§2, §5).
- **D-R3 (was "`DocumentInfo` closes the hard migration gate").** The Python gate is closed (C1). `DocumentInfo` becomes the single typed model for document-level data, shared by both front doors. It is the **union** of the parser's annotations (form, language, XMP, outline, structure) and the editor's reads (info dictionary, encryption, permissions, page labels, named destinations, viewer settings, attachment metadata, scripts). It has one native implementation (§2, §8).
- **D-R4 (was the open retained-capability "log verbosity").** Logging is **process-global** because loguru is: the C ABI exposes a library-level `set_log_level` and an optional log callback. Per-parser and per-editor `loglevel` arguments go away. (PR #467 already stopped the editor from changing global verbosity.)
- **D-R5 (was open "`keep_image_bytes` default").** The default is **false**. It is Docling's production setting (C18), and image work dominates page cost (C5). Renderable pages still hold what rendering needs (§3).
- **D-R6 (was "measure the isolation share").** Measured at 2.0% (C5). V1 **keeps** the serialized one-page isolation path, and the item is closed. Revisit only if a scaling run shows lock wait above about 5% of worker time.
- **D-R7 (was the Phase 1 cancellation fix).** Done (C4). What remains is **containing exceptions in workers**: wrap the whole worker entry point, record a fatal worker error, and surface it through the run as a terminal error. This is a prerequisite of the C ABI's "no exception crosses `extern "C"`" (§6, §7).
- **D-R8 (was open "shared-font-cache ownership").** **Resolved** by `RenderContext` (D-N6). Pages own the font *bytes* (`shared_ptr<const embedded_font_blob>`, immutable). Derived faces, FreeType faces, glyph bounds and canvases are caches owned by whoever renders. The system-font resolver is a process-static object, immutable once warmed, and is allowed.
- **D-R9 (was open "lazy-cache resolution").** **Mostly resolved.** Type3 glyphs are resolved during decode (`pdf_states/text.h`) and never from render. `embedded_font_blob` is immutable after construction (rev 1 called its init lazy; it no longer is). The remaining render-time lazy path is the bitmap **redecoder**: `const`, non-caching, and capturing a `page_item<PAGE_IMAGE>` by value. The closure audit certifies its captures (§6).

### New (accepted 2026-11-20)

- **D-N1. One `Page`, one pipeline, two page sources.** `decode → derive cells → finalize → Page` is a single native function. It is fed either by an isolated one-page document (`Parser` workers) or by the live document under its lock (`Document`). Both front doors return the same `Page` type and the same `PageData` schema (§2, §6).
- **D-N2. `Document` may decode synchronously; `Parser` may not.** Editing is interactive and single-document: `doc.page(n, opts) -> Page` is allowed on `Document` and decodes in place under the document lock with no per-page cache. Bulk work goes through `Parser` (§5).
- **D-N3. pypdf compatibility is a Python-binding feature.** `PdfReader` and `PdfWriter` stay in Python, with zero-based indices and pypdf signatures. They are not part of the C ABI, the C++ SDK or Rust. Other languages get the native `Document` API (§7).
- **D-N4. The editor C ABI comes after the parse/render C ABI (Phase 7).** It requires moving the Python-held semantics in C16 native first, or declaring each one binding-only, one by one (§5, §7).
- **D-N5. Schema policy for the editor.** Reads of document-level data go through `document.fbs` (`DocumentInfo`). Mutation *specs* (form field specs, outline entries, annotation dictionaries) cross the editor ABI v1 as **versioned JSON with a published JSON Schema**, because they are large and still evolving. Typed C structs replace them only for specs that freeze. PDF-syntax strings built by the caller are not an ABI input (§8).
- **D-N6. `RenderContext`.** A native object owning the render caches (shared embedded-face cache, FreeType cache, glyph-bbox cache with its capacity, canvas pool). Parser workers own one each. `Page::render(cfg)` uses a process-default context, and `Page::render(cfg, ctx)` uses a caller-supplied one. No render cache lives in `thread_local` (C8, Windows) (§2, §6).
- **D-N7. A render-resolution hint is a decode option.** A renderable decode takes an optional target resolution. It is derived automatically from the eager `RenderConfig`, and none means full resolution. A finer later render decodes again from the held encoded bytes; a coarser one reuses the stored samples (§3).
- **D-N8. Encoded-image export is its own type.** `EncodedImage {format: jpeg|jp2|jbig2|raw, color model enum, width, height, bbox, bytes}` is distinct from the rendered `Image`. Native types carry enums, never PIL mode strings. `to_pil()` is a Python convenience (§2).
- **D-N9. `Page::text(TextMode)`.** The editor's `extract_text` (plain reading-order lines, and the layout grid in `pdf_text_layout`) becomes a `Page` query that works on live and restored pages (§2).
- **D-N10. The native core lives outside `src/pybind/`.** The threaded orchestration (`docling_threaded_*`) and the editor (`docling_editor`) are Python-free engine classes, apart from `docling_resources`. They move to a core directory, and `docling_resources`' Python import leaves the core path. `src/pybind/` keeps only bindings (Phase 2).
- **D-N11. Locale migration order.** (1) Route every raw `getNumericValue()` call (12 on `main`, 4 in PR #467) through the locale-safe wrapper, and lint against new ones. (2) Run the comma-locale conformance test from a **non-Python** host (C ABI test). (3) Only then remove the `setlocale(LC_NUMERIC, "C")` from `docling_parse/__init__.py`. Output-side number formatting in the editor is audited in step 1 too.
- **D-N12. The Windows C ABI artifact is self-contained.** It must not depend on loose MinGW runtime DLLs: either link libstdc++, libgcc and winpthread statically, or build with MSVC. The core already compiles with MSVC: win_arm64 wheels use "Visual Studio 17 2022", and only win_amd64 uses MinGW (`local_build.py`). The recommendation is therefore **MSVC on amd64 too**; that choice is O4. It also decides whether the Rust crate builds vendored source on the MSVC target.
- **D-N13. Per-document cancel is a retained capability.** `Run::cancel(DocumentId)` preserves today's semantics (pending tasks and unread results dropped, claimed pages finish and are discarded, the document stays loaded). Cooperative in-flight cancellation and timeouts stay deferred.
- **D-N14. Asset policy.** Install the 23 MB of assets beside the native library, locate them relative to the *loaded library* by default, and accept an explicit override path through the API or an environment variable. No Python import. Embedding stays the fallback if a consumer cannot ship files (§10).
- **D-N15. Python floor 3.11 confirmed.** 3.10 is end-of-life (October 2026), and 3.15 is already supported. The 30 wheels per release (C13) are part of the case for stable-ABI wheels (O3).
- **D-N16. A `Document` snapshot feeds the `Parser`.** `Document::source()` yields an immutable `Source` (today's `pdf_source`: bytes plus password) that `Parser::load_source()` accepts. Edit-then-bulk-parse needs no file round-trip and no shared QPDF (§5).

---

## 1. Current state (baseline)

| Layer | Where | Current role |
|---|---|---|
| C++ engine | `src/parse/**`, `src/render/**` | QPDF decoding, page items, sanitization, geometry queries, render instructions, Blend2D and FreeType rendering, document-level readers (outline, structure, AcroForm). |
| Edit engine (PR #467) | `src/edit/**` | Page assembly and geometry, forms, outline and navigation, annotations, attachments, catalog settings, encryption and output options, text layout. Its document-level read and write shapes are JSON. |
| Orchestration | `src/pybind/docling_threaded_*.h`, `src/pybind/docling_editor.h` | Threaded document map, worker pool, task queue, bounded result queue, cancellation. The editor's source/destination lifecycle, page generations and lock. Both are almost Python-free; the exceptions are `docling_resources`, the `pybind11::object` byte input of the threaded loader, and the GIL handling in `join_workers`. |
| pybind11 module | `app/pybind_parse.cpp`, `src/pybind/edit_bindings.h` | Configuration, page decoders and their item getters, threaded results, raw image bytes, editor/reader/writer bindings. |
| Python API | `docling_parse/pdf_parser.py`, `pdf_editor.py`, `pdf_reader.py`, `pdf_writer.py`, `_pdf_*.py` | The parser walks the live decoder getter by getter into `docling-core` pydantic models (`SegmentedPdfPage`). The editor exposes detached dictionaries. The reader and writer adapt to pypdf. |

**What a threaded result is today.** `page_task_result` still holds `shared_ptr<pdf_decoder<PAGE>>`: the whole page decoder, including the standalone one-page PDF buffer, its QPDF document, the QPDF handles for every resource dictionary, the resource objects (fonts and patterns keep `QPDFObjectHandle`s), the page items, *and* the render instructions (`src/parse/pdf_decoders/page.h`). Re-rendering (`PageParseResult.get_image(scale=…)`) builds a fresh `renderer<BLEND2D>` per call, with a fresh embedded-face cache, and crops in PIL.

**Why it matters, in numbers (C6).** The native engine scales; the Python layer does not. On bo767 at 12 threads, native parse+render+text takes 139 s while the Python replay of Docling's backend takes 281 s. Python efficiency drops to 48% at 8 threads and 33% at 12, and the replay process peaks at 3.0–5.6 GiB. The expensive boundary is still thousands of small getter calls and pydantic validations per page. Rust and Java bindings in the same style would duplicate both the model and the cost.

**What is Python-dependent inside what must become the core:**

- byte input enters the threaded base as `pybind11::object` (`load_document_from_bytesio`);
- resource discovery imports the Python package (`docling_resources`);
- worker joins release the GIL (`join_workers`);
- process locale safety relies on Python's `setlocale` at import (C12);
- in PR #467: password preparation, PDF-syntax construction, file-replacement policy and image decoding happen in Python (C16).

Removing pybind syntax from public methods is not enough. The core must own byte spans, resources, locale-safe numerics and every piece of document semantics that more than one language needs.

---

## 2. Target object model

There are eight public concepts. Two are front doors (`Parser`, `Document`), three are results (`Page`, `PageData`, `DocumentInfo`), two are buffers (`Image`, `EncodedImage`), and one is an execution resource (`RenderContext`).

```text
                         Source (immutable bytes + password)
                        /                                  \
          Parser (bulk, threaded, iterator)        Document (interactive, one lock, mutable)
            load_source / load_file / load_bytes     open(Source) / create_empty()
            run(requests) -> results                 page(n, opts) / edits / source() / write()
                        \                                  /
                         +--> decode -> finalize -> Page <-+
                                                   |
             RenderContext --> render(cfg) -> Image |  text(mode) / intersects / shape_lines / …
                                                   |  images() -> EncodedImage
                                                   +-> data(opts) -> PageData -> from_data() -> Page (query-only)

          DocumentInfo  <- parser.document_info(doc)  |  document.info()
```

### `Parser`

Owns loaded document sources, worker threads (each with its own `RenderContext`), task scheduling, and a bounded queue of pending results. It runs batches and yields results in completion order. It never decodes synchronously for a caller (D-K10).

### `Document` (new, from PR #467)

One PDF being read and edited. It has the states the PR defines: *closed*; *reading* (source decoder only); *editing* (it owns a destination QPDF cloned from the source on the first change, or created empty). Every call holds one document lock, so calls are serialized and not parallel. Page arguments carry a page-list **generation**, and a stale generation fails with `STALE_HANDLE` instead of acting on whichever page now has that index. A `Document` gives synchronous single-page reads (D-N2), document-level edits, serialization, and an immutable `Source` of its current state (D-N16). §5 defines it.

### `DocumentInfo`

Document-scoped data that belongs to no single page (D-R3): the info dictionary, XMP, PDF version, encryption parameters and reported permissions, outline with resolved destinations, named destinations and the open destination, page labels, page layout/mode and viewer preferences, form structure (fields, widgets, values, XFA presence), the tagged-PDF structure tree and role map, language, attachment metadata (not bytes) and script names. It comes from `parser.document_info(doc)` or `document.info()`, is self-contained, and may outlive both. On a `Document` it reflects the current edited state.

Today two partial implementations exist: the parser's `get_annotations` JSON and the editor's `src/edit` readers. PR #467's `docling_editor::annotations()` already reuses the parser's `extract_document_annotations_in_json`, `pdf_outline` and `pdf_structure`. The editor's outline reader (`pdf_outline_ops::read`, with ids and styles) and the parser's TOC reader (`src/parse/qpdf/outline.h`) must merge into one before `document.fbs` freezes.

### `Page`

Owns the immutable result of one page decode attempt, and only the state needed after decoding:

- page identity (document, absolute one-based number) and geometry: all five boxes, rotation, user unit, and the frame convention of the cells;
- char, word and line cells with font, clip box and marked-content/artifact linkage; shapes (O1); bitmap placements; widgets with full state; hyperlinks; annotations;
- if decoded renderable: render instructions and their owned image, font and soft-mask programs;
- if `keep_image_bytes`: the exportable encoded image bytes;
- timings, damage/recovery diagnostics (for example "one operator was skipped"), and `is_renderable()`.

It does **not** retain a page decoder, a QPDF document, a QPDF handle, the one-page source buffer, or any resource object. Those are transient and destroyed before the page leaves the worker or the document lock (§6).

```cpp
class Page {
public:
    // identity & geometry
    int number() const;                              // absolute, one-based
    DocumentId document() const;                     // Parser pages; Document pages carry a document tag + generation
    Geometry geometry() const;                       // boxes, rotation, user unit, cell frame
    bool is_renderable() const;

    // persistence form
    PageData data(const DataOptions& = {}) const;
    static Page from_data(PageData);                 // query-capable, not renderable in v1

    // queries (computed on demand, parameterized)
    Image render(const RenderConfig&) const;         // process-default RenderContext
    Image render(const RenderConfig&, RenderContext&) const;
    std::string text(TextMode) const;                // PLAIN | LAYOUT (pdf_text_layout)
    std::vector<EncodedImage> images() const;        // needs keep_image_bytes, else MissingContent
    bool intersects(Rect, ContentMask) const;
    Lines shape_lines(const ShapeLineOptions& = {}) const;
    Rects connected_shape_bounds(double tolerance = 0) const;
};
```

**Content** is decoded, held, and read through `data()`. **Queries** are parameterized and computed on demand. Every query except `render` works on a restored page. Coordinates follow the current convention (C10): bottom-left origin, relative to the page boundary, rotated by `/Rotate`, the same frame for cells, shapes and queries. The implementations of the queries, of `text(mode)` and of rendering move from `pdf_decoder<PAGE>` and `docling_editor` to the immutable state. Debug exports (`export_render_instructions_json`, `export_bitmap_artifacts`) stay internal.

### `PageData`

The immutable, self-contained persistence form of a `Page`: a FlatBuffer holding the selected content with no reference back into any parser, document or PDF. It serves two purposes: cross-language bulk transfer without per-getter crossings, and store-then-restore. It carries no render closure in v1.

### `Image` and `EncodedImage`

`Image` is an owned rendered pixel buffer with width, height, stride and a pixel-format enum. `EncodedImage` is an image as the PDF stores it, with format, color-model enum, sample size, placement box and bytes (D-N8). PIL, Rust image crates and Java image types are conveniences in their bindings.

### `RenderContext`

Owns render-time caches (D-N6): a shared content-keyed embedded-face cache with a per-renderer local front (C8), a FreeType face cache, a glyph-bbox cache and its capacity (`render_config::glyph_bbox_cache_capacity` moves here), and a canvas pool. A context is not shared between threads that render at the same time; each `Parser` worker owns one. The process-default context used by `Page::render(cfg)` is internally synchronized, or one per calling thread, owned by an object and never by `thread_local`. Process-static, immutable resources are allowed and shared: the font database (glyph lists, encodings, CMaps, standard-font metrics) and the warmed system-font resolver.

---

## 3. Decode keeps content; output selects it

`SKIP / COMPUTE / COMPUTE_AND_MATERIALIZE` (`ContentLevel`) existed to avoid *materializing* content into the pydantic tree. That stage goes away: content crosses as a lazy view over `PageData`. Its decode-side half remains only for content that is genuinely optional and expensive.

**Measured:** word cells cost 1.5% and line cells ≈0% of corpus worker time. Char cells are a prerequisite of both. They are always kept. **Not yet measured at corpus level:** shapes (O1). **Measured:** image work is about 66% of page processing, which makes image bytes the dominant knob.

```cpp
struct DecodeOptions {
    bool renderable = false;               // build and keep the render closure
    std::optional<double> render_target_ppu; // D-N7: reduced-resolution hint; derived from eager render
    bool keep_image_bytes = false;         // D-R5: exportable encoded image bytes
    // bool keep_shapes = true;            // O1: exists only if the corpus measurement justifies it
    DecodeTuning tuning;                   // sanitization, duplicate removal, ActualText,
                                           // char normalization, clips, caps, page boundary
};

struct DataOptions {
    ContentMask include;                   // default: all content held by this Page
    bool include_image_bytes = true;       // only if held
};
```

- `renderable` implies the page holds everything rendering needs: shapes (the render loses vector content without them, C18), embedded font programs (`extract_font_programs`), decoded samples and the encoded bytes the redecoder needs. It does not imply exportable image bytes. Where the buffers are the same, the page shares them through `shared_ptr` instead of copying.
- `keep_image_bytes = false` still finds and measures every bitmap from its XObject dictionary (box, visibility, size, color space, filters). Only the sample payload is skipped (`extract_bitmap_pixels`, #425).
- `render_target_ppu` (D-N7): with a hint, JPEG and JPX are decoded at a reduced power of two that still keeps at least one sample per device pixel. A later finer render decodes again from the held encoded bytes; a coarser one reuses the samples. The rendered output then differs from a full-resolution decode at sub-pixel level, which today's behavior already accepts. Without a hint, decoding is full resolution.
- Asking for content that was not decoded (image bytes, render closure, shapes if O1 adds the toggle) returns a typed `MissingContent` error, never a silently empty result.

| Requested change | Decode PDF again? |
|---|---:|
| Serialize different held content into another `data()` buffer | No |
| Include or omit held image bytes in a buffer | No |
| Change render scale, canvas, crop or paint options | No, if renderable (a finer scale may re-decode a reduced image from held bytes) |
| Plain versus layout text | No |
| Change decode tuning or page boundary | Yes |
| Render a page decoded non-renderable | Yes |
| Export image bytes from a page decoded without them | Yes |

Every **Yes** is a new decode producing a new immutable `Page`. The default is non-renderable and without image bytes. Docling opts into rendering per batch.

### Rendering contract

`RenderConfig` is execution-time input to `Page::render()`. A renderable decode retains a render program independent of the first `RenderConfig`, apart from the resolution hint above. A page request may include an eager `RenderConfig`: the worker renders before enqueueing, which keeps the parallel parse-and-render throughput. Crop is part of the native render request (today it is a PIL crop in Python) so every language gets identical geometry. The first implementation may render the full canvas and crop; instruction clipping comes only if profiling demands it.

---

## 4. Parser API

Loading, running a batch and consuming results are separate steps:

```cpp
Parser parser({.threads = 8, .max_pending_results = 32});

DocumentId doc = parser.load_file("input.pdf", {.password = "…"});
DocumentInfo info = parser.document_info(doc);       // lazy, no page decode

for (PageResult result : parser.run({PageRequest::all(doc, opts)})) {
    if (!result) { handle(result.error()); continue; }
    Page page = std::move(result).page();
    consume(page.data());
}
parser.unload(doc);
```

### Loading

`load_file`, `load_bytes` and `load_source` are synchronous. They resolve enough to assign a `DocumentId`, report `page_count`, and surface structural failures with today's categories (C2): `password` (missing or wrong; `password_supplied` tells which), `damaged`, `unsupported`, `io`, `unknown`. A per-page content failure (for example a page referencing an object the truncated file no longer contains, #415) is a page error during `run`. A page decoded after skipping one damaged operator (#418) succeeds and carries a recovery diagnostic.

- **Input ownership:** v1 copies input into the library. The file path is already read whole into memory today (`utils::filesystem::read_binary_file`). Borrowed zero-copy input stays deferred.
- **Static page count** without a full load stays a cheap library function (#346).

### Running

`PageRequest` = document ID + page selection (all, inclusive range, or explicit one-based numbers, sorted and de-duplicated as today) + `DecodeOptions` + optional eager `RenderConfig`. Selections stay compact. *Today* each document's selection is expanded into a `vector<int>` at load and into one `deque<pair<string,int>>` task per page at start. That copies the document key string into every task, which is linear memory in the page count and cheap, but it is not "compact". The native scheduler should keep `(doc, range)` cursors and copy no key strings per task.

*Today* decode options are fixed per parser: the C++ page-decoder settings are frozen for the batch, and `ContentConfig` only changes Python materialization. Moving `DecodeOptions` per request is a real change to the worker loop: each task carries a reference to its request's options. Rendering per request replaces today's split into `_threaded_pdf_parser` and `_threaded_pdf_renderer`.

`run()` is the only decode entry point on `Parser`. It accepts requests across loaded documents and returns a single-consumer, completion-ordered range. A parser has at most one active run. The blocking step is:

```text
next() -> PAGE | PAGE_ERROR | DONE | CANCELLED | FATAL
```

`FATAL` is new (D-R7): a worker failed outside a page, and the run cannot complete. `Run::total()` equals the fixed selection size (today's `scheduled_page_count`). `Run::cancel(doc)` is today's per-document cancel (D-N13). Closing the run cancels everything left. Destroying the parser cancels, wakes producers blocked on a full queue, joins the workers, and releases queued results; today's `shutdown_workers` already does this.

Language wrappers add conveniences: `parser.run(document)` covers every page with default options.

### Re-decoding to gain a capability

Unchanged from rev 1. Submit a second batch for the pages that need pixels or image bytes. The retry request is a small value (document ID, one page number, options) and keeps no previous `Page` alive. The source must stay loaded until every retry is submitted. Returned `Page`, `PageData`, `Image` and `EncodedImage` values survive `unload()`.

### Concurrency and memory contract

- One consumer per active run.
- Different pages may be queried and rendered concurrently, each render with its own `RenderContext` or the default one.
- Same-page concurrent operations become allowed once `PageState` is verified `const` and the redecoder is shown to be free of shared mutable state. Until then, bindings document the restriction.
- `max_pending_results` bounds what waits inside the library. Pages the caller retains are caller memory.
- Every binding gives deterministic close/RAII for `Page`, `PageData`, `Image`, `EncodedImage`, runs, parsers and documents. GC finalizers are a fallback only.

### Public performance controls

| Control | Cost controlled |
|---|---|
| thread count | parallelism, worker memory (one `RenderContext` per worker) |
| `max_pending_results` | queue memory versus producer blocking |
| page selection | work submitted |
| `renderable` | render closure memory (fonts, samples, encoded bytes) and later render availability |
| `render_target_ppu` (implicit through eager render) | image decode work versus a re-decode for finer renders |
| `keep_image_bytes` | live page memory versus a re-decode to export bytes |
| optional eager render | worker work and result memory versus consumer latency |
| `data()` inclusion | serialization work and `PageData` size |
| deterministic close/drop | how long caller-owned native memory stays live |

`release_native_memory_every_n_pages` (allocator trimming) and `do_thread_safe` (forced true) are not public options (§9).

---

## 5. Document API (the editor front door)

PR #467 defines the behavior. This section fixes how it fits the standalone core.

```cpp
Document doc = Document::open(Source::from_file("in.pdf", {.password = "…"}));
DocumentInfo info = doc.info();                       // current state
Page p = doc.page(1, {.renderable = true});           // D-N2: synchronous, in place, under the lock
Image preview = p.render({.scale = 2.0});             // the Page outlives later edits
std::string txt = p.text(TextMode::LAYOUT);

PageHandle h = doc.page_handle(1);                    // {index, generation}
doc.rotate_page(h, 90);
doc.append(Source::from_bytes(other), {.pages = {1, 3}});
Source snapshot = doc.source();                       // D-N16: immutable bytes of the current state
parser.load_source(snapshot);                         // bulk-parse the edited document
doc.write_to(sink, output_options);                   // or write_to_buffer()
```

- **Lifecycle and isolation.** Two documents never share a QPDF. What crosses between them is a `Source`, which the receiver parses for itself, so no operation takes two documents' locks (PR #467's design). The same `Source` type feeds `Parser::load_source`.
- **Synchronous page reads (D-N2).** `doc.page(n, opts)` runs the shared pipeline (D-N1) on the live QPDF while holding the lock, then finalizes. The returned `Page` is independent of later edits. There is no per-page cache: a second call decodes again. That is the honest cost model for a mutable document.
- **Page handles.** `{index, generation}` as in the PR. Every page-taking call validates both owner and generation inside the locked native call, and calls that create pages return the new index and generation from that same locked call. Both fixes come from the PR's review.
- **Page numbering.** The native `Document` API and the C ABI are one-based, like `Parser` and the PR's `PdfEditor`. pypdf's zero-based numbering exists only in the Python `PdfReader`/`PdfWriter` (D-N3).
- **Errors.** One categorized error family across both front doors. Load: `password | damaged | unsupported | io | unknown` (`load_error.h`). Edit: `invalid_edit | stale_handle | write` (`edit_error.h`), plus `unsupported`, which today exists only as Python's `PdfUnsupportedError` and becomes a native category so other bindings can report it. A failed edit changes nothing: validate the whole request before the first mutation (a PR review requirement, carried into the ABI contract).
- **Output.** The core writes to a memory buffer or a caller-supplied write callback (sink) that handles short writes. File output with safe replacement (keep the target's mode, ownership and ACLs, resolve symlinks, `fsync` before rename) is implemented **once natively** for the editor ABI. Today it lives in `_pdf_output.py`, and every non-Python binding would otherwise reimplement the ACL logic (C16).
- **Passwords.** Input password candidates and output password encoding by security-handler revision move native (C16): SASLprep and UTF-8 for R5/R6, PDFDocEncoding (with today's fallbacks) for legacy revisions. SASLprep needs Unicode normalization tables, so this is a **dependency decision** in Phase 7: a small vendored NFKC and stringprep implementation, not ICU. Until then the Python binding keeps `_pdf_password.py`, and non-Python bindings accept only bytes.
- **Image import.** The native contract accepts JPEG and JPX passed through unchanged (as `/DCTDecode`, `/JPXDecode`) and raw pixel buffers (width, height, format, stride, optional alpha). Decoding PNG, TIFF and GIF, EXIF orientation and multi-frame splitting stay binding conveniences (Pillow in Python). The core gains no image codecs for import.
- **PDF values.** Callers do not build PDF-syntax strings. Annotation dictionaries and other values cross as typed values or as JSON specs (D-N5). This also removes a bug class the PR review found, where a string beginning with `/` became a name.
- **Concurrency.** One lock per document: calls are serialized, and separate documents give parallel throughput. A multi-reader model is deferred.

---

## 6. Page finalization: the key native refactor

Today each threaded result keeps the whole `pdf_decoder<PAGE>`. In PR #467 the editor's page reads keep a decoder over the *live, mutable* QPDF until the call returns. Both become one boundary:

```text
page source  (isolated one-page document  |  live document under its lock)
    -> decode (callback-driven content interpretation, #459)
    -> derive word/line cells
    -> optional eager render (worker's RenderContext)
    -> move post-decode state into PageState            <- finalization
    -> destroy decoder, resources, QPDF handles (and the one-page QPDF + buffer)
    -> publish Page (enqueue  |  return to caller, then release the lock)
```

For the worker path, finalization is about lifetime (use-after-free). For the document path it is also about **mutation**: the next edit changes the QPDF that produced the page, so a retained view would silently read edited state. Finalization must complete before the lock is released.

`PageState` reuses the existing page-item and render-instruction containers. It does not introduce a second domain model. Design rule from C7: `PageState` must not hold page shapes and render-instruction geometry as two independent full copies. Either one derives from the other, or they share immutable storage (the shared clip history from #459 is the pattern). Exactly which is a Phase 1 design choice, measured with peak RSS on the synthetic line-dense fixtures and on the corpus.

### Closure audit (hard gate on Phase 1)

1. **Copy versus view, per retained field.** Every buffer that survives into `PageState` is heap-owned and detached from QPDF and the source. Verified at the baseline: render instructions hold no `QPDFObjectHandle` and no `pdf_resource` objects. Bitmap buffers are `shared_ptr<Buffer>` / `shared_ptr<vector<uint8_t>>`. Still to certify:
   - `page_image`: `raw_stream_data`, `codec_stream_data`, `decoded_stream_data`, `jbig2_globals_data` (QPDF `Buffer`s; confirm owning, not views), `soft_mask_data`, `indexed_palette`, and `tint_colorspace` (`shared_ptr<pdf_resource<PAGE_COLORSPACE>>`; confirm it keeps no QPDF handle after parse);
   - the **bitmap redecoder** closure (`std::function` capturing `page_item<PAGE_IMAGE>` by value, C9): everything it captures, transitively;
   - `text_instruction`'s `shared_ptr<const embedded_font_blob>`: immutable owned bytes, verified;
   - Type3 glyph programs, soft-mask instructions, patterns, shadings and any xobject-derived data reachable from the instruction stream;
   - cell-attached `shared_ptr<const marked_content_artifact>` (#337).
2. **Caches.** Ownership follows D-N6 and D-R8. Nothing a finished `Page` reads may be parser-scoped, document-scoped or `thread_local`. Process-static immutable data (the font database, the warmed system-font resolver) is allowed.
3. **Lazy paths.** After finalization a `Page` is logically `const`. Type3 resolution is decode-time only (verified). `embedded_font_blob` is immutable (verified). The redecoder is `const` and non-caching (verified); certify it is safe to call concurrently. Scan every path reachable from `render`, `text`, `images`, the queries and `data()` for QPDF access or first-touch extraction.
4. **Worker containment (D-R7).** The whole worker entry point, including per-worker cache construction, catches and records failures. No exception escapes a thread.
5. **Prove it.** Decode → finalize → destroy QPDF, source, parser *and* document, then run `render()` and every query, under ASan and UBSan. For the document path: decode → finalize → apply edits that rewrite the same page's content and resources → run `render()` and every query, and assert results equal those taken before the edit.

FlatBuffer serialization stays in **one boundary adapter** (`PageState + DataOptions -> PageData`, and its inverse for `from_data`). There is no `serialize(builder)` on page-item classes. Whether `PageData` is built eagerly in the worker or lazily in `Page::data()` is decided by benchmark (O2).

---

## 7. Binding boundary

### Stable C ABI

Opaque handles: library (logging, version), parser, run, document (Phase 7), page, `PageData` buffer, image, encoded image, render context, source.

```text
lib       abi_version / set_log_level / set_log_callback          (D-R4)
source    from_file / from_bytes / destroy
parser    create / load_file / load_bytes / load_source / page_count / document_info / unload / destroy
run       create / total / next / cancel_document / cancel / destroy
page      number / document / geometry / is_renderable / data / text / images /
          render / render_with_context / intersects / shape_lines / connected_bounds / destroy
page      from_data
render_ctx create / destroy
buffer    ptr / len / destroy
image     metadata / ptr / len / destroy
document  open / create_empty / info / page / page_handle / <edits…> / source / write_to_buffer /
          write_to_sink / write_to_path / destroy                 (Phase 7, D-N4)
```

- Every function catches every C++ exception and returns a status with structured error data (category plus message). Nothing throws across `extern "C"`, and nothing escapes a worker thread (D-R7).
- Build with hidden visibility and export only the ABI. A runtime `abi_version()` sits next to a compile-time macro, and wrappers reject an incompatible library at load time. The C ABI, `page.fbs`, `document.fbs` and the editor JSON specs are versioned independently.
- On Windows, the artifact neither depends on nor ships loose MinGW runtime DLLs (D-N12, O4).

### Owned output handles, not mandatory copies

`PageData`, `Image` and `EncodedImage` cross as owning handles with borrowed `ptr + len` views, valid until the handle is destroyed. No consumer frees memory with a foreign allocator. Bindings enforce that no view outlives its handle.

### C++

A small header-only RAII wrapper over the C ABI, plus schema-generated accessors. No STL containers or C++ exception types cross the shared-library boundary. Installed: C header, C++ wrapper headers, generated FlatBuffer headers, the library, and a CMake package config.

### Python

nanobind, from the start, gives handle ownership, iterators and context managers, GIL release around blocking `next()` and native work, buffer-protocol views, and an optional `to_pil()`. The floor is Python 3.11 (D-N15). The wheel ABI mode (linked stable ABI on 3.12+, or split mode for 3.11) is decided before Phase 4 (O3). Free-threaded builds are a separate decision.

The Python package has two layers:

- **Core views:** `Parser`, `Document`, `Page`, `PageData` views, `DocumentInfo` views, errors. These are thin over the native handles, with no pydantic and no `docling-core`.
- **Compatibility and conveniences:** `PdfReader` and `PdfWriter` (pypdf 6.21.1 surface, zero-based, D-N3), `PdfEditor` as the documented Python editing API, Pillow conversions, image import through Pillow, and, until Phase 7 lands natively, `_pdf_password` and `_pdf_output`.

`PdfEditor` and the compat classes are rebased onto the native `Document`. `PdfEditor.get_page()` returns the native `Page` view, and `extract_text` becomes `Page.text`. PR #467's three-layer forwarding (compat → `PdfEditor` → `_PdfEditing` → native) collapses to compat → native and `PdfEditor` → native.

### Rust

`docling-parse-sys`, generated from the C header with bindgen, and a safe `docling-parse` crate: RAII handles, `Iterator<Item = Result<Page, Error>>`, schema-generated `PageData` accessors, and a `Document` wrapper once Phase 7 exists. `Page: Send` once state is immutable; no `Sync` claim until same-page concurrency is verified. Miri covers wrapper code; ASan, UBSan and TSan integration tests cover the native boundary. Building vendored source on `x86_64-pc-windows-msvc` depends on O4.

### Java

Only for a committed consumer: FFM, generated with jextract from the same header once the selected JDK toolchain supports it, `AutoCloseable` wrappers, and platform-classified native artifacts.

---

## 8. Schemas

### `page.fbs` (persistence model of a `Page`)

It carries everything a restored page needs for every query except `render`:

- geometry: media, crop, trim, bleed and art boxes, rotation, user unit, the declared cell frame (C10);
- char, word and line cells: text, bbox and quad, font identity and metrics, direction, ligature/space flags, text origin, advance and writing axis, clip box (#443), marked-content id and artifact type/subtype (#337);
- shapes and geometry (or what the queries need, if O1 drops shapes at decode);
- bitmap placements and metadata; optionally `EncodedImage` bytes;
- widgets with full AcroForm state (#334) and hyperlinks in the page-boundary frame (#376);
- recovery diagnostics; stable page-level timings;
- explicit presence fields, so that "not held", "held but not included" and "included but empty" are distinguishable.

The render closure is out of scope for v1 persistence. When it lands it extends the schema rather than reshaping it.

### `document.fbs` (`DocumentInfo`, D-R3)

The union listed in §2, shared by `Parser` and `Document`. It replaces today's `get_annotations` JSON and the editor's JSON reads. `PdfMetaData`, `PdfTableOfContents`, `PdfAnnotations` and `PdfStructure` (pydantic) become views over it.

### Editor mutation specs (D-N5)

Versioned JSON documents with a published JSON Schema: field specs, outline entries, annotation specs, and output and encryption options. This is the explicit "unstable data" exception from rev 1, scoped to editor *inputs*. No caller-built PDF syntax.

### Not schema-defined

`Parser`, `Document` and `Page` behavior; decode and render configuration semantics; ownership, cancellation and error contracts; internal render instructions; debug exports. Schema evolution follows FlatBuffers rules: add fields, keep IDs stable, test old and new readers.

---

## 9. What goes away, and retained capabilities

After Docling and the visualization tools migrate:

- `DoclingPdfParser`, `PdfDocument` and the non-threaded parser surface. The last Docling users are the v2/v4 backends (C18). The editor needs no legacy parser: since step 6 of PR #467 it composes a document decoder and decodes pages itself;
- the raw `PdfPageDecoder` binding and page-item getter bindings; `_to_*_from_decoder()`, `segmented_page_from_decoder()`, `SegmentedPdfPage` and every `docling-core` import from docling-parse;
- `ContentLevel` and `ContentConfig` materialization tiers;
- `_threaded_pdf_parser` and `_threaded_pdf_renderer` as separate classes;
- `has_tasks()` plus `get_task()` and the "page number 0" sentinel;
- `DecodeConfig.do_thread_safe` (forced true) and `release_native_memory_every_n_pages`. Allocator trimming is an implementation detail, kept internal if measurements still justify it;
- per-page decoder caches of the legacy random-access API;
- nlohmann JSON on hot page-data paths (`populate_json_objects`, `to_json` of page items) once no internal caller needs it. JSON remains for editor specs (D-N5) and debug;
- the `setlocale` call in `docling_parse/__init__.py`, after D-N11;
- the Python import in `docling_resources`, after D-N14;
- the deprecated `decode_config` compatibility fields (`enforce_same_font`, the `*_factor_for_merge` set, `horizontal_cell_tolerance`): the cell contractor no longer reads them (`src/parse/config.h`).

Standalone CLI and debug executables (`app/*.cpp`) are independent and are not part of this project.

### Retained capabilities (successors)

| Current capability | Successor |
|---|---|
| `PdfDocument.unload_pages(range)` | Drop the `Page` handles. The test must show the memory is reclaimed (§12). |
| `scheduled_page_count(doc_key)` | `Run::total()` (fixed selection). Progress is the count of emitted results. |
| `page_count(doc_key)`, static page count | `Parser::page_count(doc)`; library-level `page_count(Source)` without a full load |
| `cancel(doc_key)` | `Run::cancel(DocumentId)` (D-N13) |
| `unload_all()` | Keep as a convenience over `unload` |
| `list_loaded_keys()` / `is_loaded()` | Callers track their own `DocumentId`s; `Parser::is_loaded(doc)` stays for diagnostics |
| `set_loglevel()` / `loglevel` arguments | Library-level `set_log_level` and log callback (D-R4) |
| `get_annotations(doc_key)`, `get_meta()`, `get_table_of_contents()`, `get_structure()` | `DocumentInfo` |
| `PageParseResult.get_marked_content()`, `PdfDocument.get_page_marked_content()` | Per-cell marked-content and artifact fields in `PageData`, joined with `DocumentInfo.structure` |
| `PageParseResult.has_image()` | `Page::is_renderable()` |
| `get_image(scale / canvas_size / cropbox)` | `Page::render(RenderConfig{scale \| canvas, crop})` |
| `get_timings()`, `get_decoder_timings()` | Stable page timings in `PageData`; detailed native timings as an expert accessor |
| `take_load_error()` | Structured load error at `load_*` |
| `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes` | `intersects`, `shape_lines`, `connected_shape_bounds` (renamed) |
| `PdfEditor.extract_text(mode)` | `Page::text(TextMode)` (D-N9) |
| `PdfEditor.render_page(page_no, scale)` | `doc.page(n, {renderable}).render(cfg)` |
| `PdfEditor.get_page()` / page images | `doc.page(n)` / `Page::images()` → `EncodedImage` |
| `get_source()` / `pdf_source` transfer | `Document::source()` → `Source` (D-N16) |
| `_export_render_instructions_json`, `_export_bitmap_artifacts` | Internal debug tooling only |

---

## 10. Packaging and distribution

| Consumer | Distribution |
|---|---|
| C/C++ | Headers, library and CMake package per platform; optional release archives. |
| Python | nanobind wheels for 3.11+ (O3 decides the stable-ABI form; today's 30 wheels per release is the cost to beat). The wheel bundles the native library, the assets and the schema views. Bundled QPDF, Blend2D, FreeType, lcms2, libjpeg, OpenJPEG, JBIG2 and zlib symbols are hidden or namespaced by the repair step. |
| Rust | Crate that builds vendored source by default or links a compatible system install; never downloads binaries in `build.rs`. |
| Java | Maven artifacts with platform classifiers, added only with a consumer. |

- **No Python in the core build.** The static `parse` library and the CLI apps use no pybind11, but configure still requires it unconditionally (`find_package(pybind11 CONFIG REQUIRED)` in `CMakeLists.txt`). Make the Python module an optional target, and add the C ABI library as a sibling target.
- **Assets (D-N14).** 23 MB (`cmap-resources`, `encodings`, `fonts`, `glyphs`), today located through the Python package path. Native default: relative to the loaded library (`dladdr` / `GetModuleHandleExW`), with UTF-8 and wide path handling as fixed in #468, plus an explicit override through the API or an environment variable. Embedding is the fallback. Resource initialization stays process-global and once-only.
- **System fonts.** The renderer scans platform font directories for fallback and CJK fonts (#478, the CJK plan). Document per platform which faces produce which output; CI already installs `fonts-freefont-ttf`. Rendering must not silently depend on host fonts in the conformance suite: pin the fallback set or record it.
- **Windows (D-N12, O4).** Today amd64 uses MinGW-w64 ("MSYS Makefiles") and ships `libstdc++-6.dll`, `libgcc_s_seh-1.dll` and `libwinpthread-1.dll`. arm64 already builds with MSVC ("Visual Studio 17 2022", release CRT). A C ABI DLL loaded into a Rust (MSVC), Java or .NET process must not drag in loose MinGW runtime DLLs that can conflict with the host's. MinGW's emulated TLS is already why render caches may not be `thread_local` (#462).
- **Platform matrix.** Defined and tested explicitly. Building an artifact for an architecture does not by itself prove runtime support on it.

---

## 11. Transformation sequence

Each phase leaves a usable, tested system. Phases 0–6 are the parse/render core. Phase 7 is the editor ABI. PR #467 is assumed merged before Phase 1; nothing here asks it to change.

### Phase 0 — Baseline (largely available)

Already available: native versus replay scaling on bo20 and bo767 with published numbers, corpus stage attribution (C5), replay peak RSS, the memory probes, the editing benchmark (`scripts/benchmarking/run_editing_benchmark.py`), and pinned Docling replay settings. Still to do:

- write the behavior contract from code: numbering, frames, content dependencies, query semantics, render behavior, errors, cancellation, document info, editor page-handle semantics;
- **native** peak RSS (the bo767 publication reports it as unavailable) and retained-page memory per page with and without the render closure; the `unload_pages` acceptance reference;
- corpus-level shape cost, decode time and memory with shapes off versus on, for O1;
- the Python materialization ladder from render-scaling Step 4 (standalone C++ → raw bindings → result wrappers → materialized content → full replay), which is the baseline Phase 4 must beat;
- one vertical-slice corpus page with text, shapes, images (one reduced JPEG), clipping, embedded and Type3 fonts, marked content and a widget.

### Phase 1 — Immutable `PageState` and finalization

- Introduce the shared pipeline (D-N1) with both page sources. Stop returning the page decoder from workers and from editor page reads.
- Move render, `text(mode)`, images and the geometry queries to `PageState`, without changing the current Python API: `PageParseResult` and `PdfEditor` wrap the new state.
- Introduce `RenderContext` (D-N6). Re-render uses it instead of a fresh renderer per call.
- Contain worker exceptions and add the `FATAL` terminal state (D-R7).
- Apply the `PageState` memory rule (no double geometry, §6).
- Pass the closure audit, including the mutation test on the document path.
- Measure memory and throughput against Phase 0.

### Phase 2 — Python-free core and the first C ABI slice

- Move orchestration and the editor engine out of `src/pybind/` (D-N10). Remove `pybind11::object` byte input, the GIL handling in `join_workers` (moves to the binding), and the Python resource import (D-N14).
- Locale step 1 (D-N11): route the raw `getNumericValue()` sites through the wrapper and add a lint.
- Minimal C ABI for library, parser, run and page lifetime; `Page::data`, `render`, `intersects` for the vertical slice; only the schema fields that slice needs. C++ RAII wrapper. One C ABI integration test, including the comma-locale test from a non-Python host (locale step 2).

Do not freeze the schema or generate bindings before this slice proves ownership, cancellation and cost.

### Phase 3 — Complete the page and document contract

- All page content in `page.fbs`. `document.fbs` as the union, with the two outline readers merged (D-R3).
- `shape_lines`, `connected_shape_bounds`, `text(mode)`, `images()`. Decide O1. Make `DecodeOptions` per request.
- `Page::from_data()`, with every non-render query verified on a restored page.
- Eager versus lazy `PageData` (O2), and eager render only where the benchmark justifies it.
- Freeze v1 coordinate, presence, content, error and lifecycle semantics.

### Phase 4 — Python on nanobind, and the Docling migration

- Native-backed `Parser`, `Page`, `PageData` and `DocumentInfo` views; deterministic cleanup and GIL release.
- Rebase `PdfEditor`, `PdfReader` and `PdfWriter` onto the native `Document` and `Page` (D-N3). The pypdf surface stays Python.
- Migrate Docling's current threaded backend (C18), the visualization tools and the tests. Validate output equivalence where semantics stay the same.
- Locale step 3: remove the `setlocale` call.

### Phase 5 — C++ SDK and Rust (parse/render)

- Finalize install and export packaging. Settle O4 before the Windows artifact ships.
- Safe Rust crate. One conformance corpus through C++, Python and Rust.
- Publish only when artifacts and source builds are reproducible on the declared matrix.

### Phase 6 — Remove legacy surfaces

- Delete the non-threaded parser, the raw decoder and getter bindings, the pydantic conversion path, `ContentLevel`, dead JSON serializers and deprecated config fields.
- Remove `docling-core` and `pydantic` from docling-parse's dependencies.

### Phase 7 — Native editor API and editor C ABI (D-N4)

- Move the Python-held semantics native (§5): password preparation (with the SASLprep dependency decision), typed or JSON-spec values instead of PDF syntax, the output sink plus safe file replacement, and the image-import contract.
- Publish the editor JSON Schemas (D-N5). Add the `document` handle family to the C ABI, the C++ wrapper and a Rust `Document`.
- Editor conformance through C++, Python and Rust: the failed-edit-changes-nothing byte comparison, page-handle staleness across threads, the mutation-safety finalization test, encrypted round-trips per revision.

### Phase 8 — Java on demand

Validate the JDK and FFM approach against a real consumer, then add platform Maven packaging and the same conformance and lifecycle tests.

---

## 12. Verification and acceptance gates

### API conformance (C++, Python, Rust; same corpus, same assertions)

- absolute one-based page identity; completion-order delivery; `Run::total()` equals the selection size;
- geometry: all five boxes, rotation, user unit, the cell frame, crop behavior;
- absent versus present-empty semantics; `MissingContent` errors;
- `PageData` equivalence across languages; render and query equivalence; `text(PLAIN|LAYOUT)` equivalence with the current editor output;
- a second-pass re-decode to gain the render closure or image bytes;
- the reduced-resolution contract: a finer render after an eager coarse render matches a render decoded at the finer target, pixel for pixel;
- identical numeric results under the C locale and a comma-decimal `LC_NUMERIC`, run from a non-Python host, asserting that no call changes the process locale;
- persistence round-trip: `data()` → drop the parser, document and PDF → `from_data()` → every non-render query bit-identical; `render()` fails with a typed error;
- document front door: `doc.page(n)` equals the `Parser` result for the same page and options on an unedited document.

### Performance and memory

Measured separately: source-page isolation, decode and cell derivation, finalization, `PageData` construction and restore, the boundary crossing, lazy field traversal, eager and later render (with and without a warm `RenderContext`), peak RSS with a slow consumer, memory after retaining many `Page`/`PageData`/`Image` values, and the editor's open, operation and write times (existing editing benchmark).

The bar: the Python path reaches at least native-like scaling, defined against the Phase 0 ladder rather than as an absolute number. Today the replay reaches 33% efficiency at 12 threads against a native 68%. Peak RSS must also drop measurably against today's replay at the same queue bound and retention behavior. Nothing is called zero-copy without naming the exact allocation and ownership path.

### Native safety

- ASan and UBSan core, C ABI and editor tests; TSan for cancellation, queues, `RenderContext` sharing, cross-page concurrency, and document-lock serialization;
- repeated cancel and destroy with empty and full queues; a worker that throws outside a page reaches `FATAL` and never terminates the process;
- lifetime tests across unload and destruction, including a restored page outliving everything and a document page outliving later edits (the mutation test, §6);
- schema verification before any untrusted buffer reaches generated accessors; JSON Schema validation of editor specs at the ABI;
- symbol-export checks for every bundled dependency; on Windows, a check that no loose MinGW runtime DLL is required by the C ABI artifact.

### Retained-capability coverage

Every row of the §9 table has a test. Range memory release has to prove RSS falls by the per-range retained-page cost measured in Phase 0, and a green ASan run alone does not count. Rename equivalence runs against the current method names on the same inputs. Logging is checked by asserting that each level changes engine output through the C ABI.

---

## 13. Open and deferred decisions

### Open — resolve before the v1 freeze

| # | Decision | Evidence so far | Decided in |
|---|---|---|---|
| O1 | Shapes always kept, or a decode-time `keep_shapes` opt-out for parse-only consumers | Synthetic line-dense page, measured before #459: −27% time, −21% peak RSS with shapes off. Corpus share unknown. Shapes are required for render and for Docling's separator queries. | Phase 0 measurement → Phase 3 |
| O2 | Eager (worker) versus lazy `PageData` | None yet | Phase 3 benchmark |
| O3 | Python wheel ABI mode (3.12+ linked stable ABI versus a 3.11 split frontend) | 30 non-stable-ABI wheels per release today | Before Phase 4 |
| O4 | Windows toolchain for the C ABI artifact: MinGW with a static runtime, or MSVC (recommended) | MinGW amd64 today, with loose runtime DLLs. The core already builds with MSVC for arm64. Rust MSVC builds need an MSVC-compatible core. | Before Phase 5 |
| O5 | How shapes and render instructions share storage in `PageState` | Separate representations listed as a follow-up in the memory plan | Phase 1 |
| O6 | SASLprep implementation (vendored NFKC and stringprep tables) versus bytes-only passwords in non-Python bindings | Python uses `stringprep` and `unicodedata` today | Phase 7 |
| O7 | Which editor specs graduate from JSON to typed ABI structs | Specs are still changing in PR #467 steps 1–6 | Phase 7 |

### Deferred — not in v1

- Render-restore from `PageData`: serialize the render closure. This is the first thing to iterate on, and it extends `page.fbs`.
- Cooperative in-flight cancellation (decode checkpoints), per-document timeouts, bounded shutdown (`.plans/active/issue-406-threaded-document-cancellation.md`).
- Per-page memory budgets with degraded-page results; scheduling heavy pages to bound concurrent working memory (`.plans/active/reduce-memory-footprint.md`).
- Dynamic retry submission into a running batch; multiple consumers on one run; same-page concurrent rendering before verification.
- Borrowed (zero-copy) input buffers.
- A multi-reader `Document` and parallel decoding of a `Document`'s pages. Use `Document::source()` → `Parser` instead (D-N16).
- Editor features PR #467 lists as missing: incremental writing, signing, text/image removal, deduplication, image recompression, article threads.
- Java, until a consumer and a JDK decision exist.
- A stable public debug render-instruction format.
- A FlatBuffers alternative bake-off, only if the vertical slice exposes a blocker.
- WebAssembly: the owned-handle C ABI suits it, but the threaded model degrades to single-threaded without cross-origin isolation, and the 23 MB of assets plus host-font fallback need a WASM-specific answer.

---

## 14. Decision cross-reference

| Rev 1 item | Rev 2 status |
|---|---|
| Decisions §"semantic content always kept" | D-R1 (shapes re-opened as O1) |
| §2 `DocumentInfo` / §8 hard gate | D-R3 (gate closed in Python; union model) |
| §3 `keep_image_bytes` default | D-R5 (false) |
| §5 isolation measurement | D-R6 (2.0%, kept, closed) |
| §10 Phase 1 cancellation fix | D-R7 (done; worker containment remains) |
| §12 font-cache ownership | D-R8 (resolved: `RenderContext`) |
| §12 lazy-cache resolution | D-R9 (resolved except the redecoder audit) |
| §8 log verbosity | D-R4 (process-global) |
| §12 resource-asset policy | D-N14 (decided) |
| §12 wheel ABI mode | O3 (unchanged, more evidence) |
| §12 eager/lazy `PageData` | O2 (unchanged) |
| Locale decision | D-K9 plus D-N11 (migration order) |
| — (not in rev 1) | D-N1 to D-N16, O1, O4–O7 |

---

## 15. Sources

- `main` `fab61f4`: `src/pybind/docling_threaded_{base,parser,renderer,results}.h`, `src/pybind/docling_resources.h`, `src/parse/config.h`, `src/parse/pdf_decoders/{page,document}.h`, `src/parse/page_items/{render_instructions,page_image,embedded_font_blob,page_cell}.h`, `src/parse/pdf_states/{bitmap,text}.h`, `src/parse/pdf_resources/page_font.h`, `src/render/{blend2d_renderer,blend2d_font_resolver,config}.h`, `src/resources.h`, `src/parse/utils/numeric.h`, `docling_parse/{__init__,pdf_parser}.py`, `app/pybind_parse.cpp`, `CMakeLists.txt`, `cmake/`, `.github/workflows/wheels.yml`, `pyproject.toml`.
- Plans on `main`: `.plans/active/{reduce-memory-footprint,render-scaling-iteration-plan,issue-406-threaded-document-cancellation}.md`, `.plans/planned/add-cancellation-feature.md`.
- Benchmarks: `docs/performance_benchmarks.md`, `docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/index.md`.
- PR #467 at `a102b25`: `docs/editing.md`, `src/pybind/docling_editor.h`, `src/edit/*`, `docling_parse/{pdf_editor,_pdf_document,_pdf_compat,_pdf_password,_pdf_output,_pdf_images}.py`, and the review comment of 2026-11-17 together with commits "completed step 1…6".
- Docling `docling/backend/docling_parse_backend.py` at `48b9b8ce` (2026-11-17).
