# Standalone product: native page API + multi-language bindings

**Status:** draft / proposal
**Scope:** turn `docling-parse` from a Python-oriented C++ asset into a standalone C++ library with Python and Rust bindings, and a Java binding when there is a concrete consumer.
**Focus:** the threaded, bounded-memory parser. The public API remains iterator-based; it does not grow a synchronous random-access `page(n)` decoder.

## Decisions

- Backward compatibility is not required. The new API is not shaped around the current pydantic models.
- The primary result is a live native `Page`, not a serialized record. It owns immutable decoded state and exposes queries and rendering.
- FlatBuffers defines `PageData`, the portable **persistence form** of a `Page`. It does not define `Page`, parser behavior, configuration, errors, or lifetimes.
- Decode always keeps the semantic page content (cells, shapes, geometry). Once the Python model is gone this content is a cheap byproduct of the decode — chars are computed to build words and lines regardless, and holding the native vectors costs nothing like a parallel pydantic tree — so tiering it at decode time buys nothing and is dropped. The only decode-time content choices are the genuinely expensive extras: whether to build the render closure, and whether to hold image bytes. What a `data()` buffer *includes* is a separate per-call output choice.
- A `RenderConfig` is supplied to each render call. A renderable page retains a complete render program, so changing render settings does not normally decode the PDF again.
- The only reason to re-decode is to gain a capability that was never computed — in practice, rendering a page decoded as non-renderable (or reading image bytes decoded without them). There is no re-decode to add semantic content, because that content was already kept. A re-decode returns a new `Page` and never mutates an existing one.
- A `PageData` is self-contained: `Page::from_data()` restores a **query-capable** page from it after the parser and the source PDF are gone — `intersects`, `shape_lines`, and `connected_shape_bounds` all work on the restored page. Render is **not** restorable from `PageData` in v1 (the render closure is not serialized); re-decode the PDF when pixels are needed. Render-restore is a later iteration.
- A returned page **co-owns its full decoded and render closure** — cells, render program, embedded font blobs, image buffers, colorspaces — and stays valid after the parser and its document sources are destroyed. This is a shared-ownership guarantee, not a defensive copy, and it holds only under the finalization conditions §5 audits (every buffer genuinely owned, lazy caches resolved). The parser retains document sources only to schedule later decode attempts.
- The stable binary boundary is C. C++ gets a small RAII wrapper over it; Python, Rust, and Java use the same handles and schema.
- The native core is independent of the host process's `LC_NUMERIC` setting and never changes the process locale. PDF numeric parsing must produce identical results under period- and comma-decimal locales.

---

## 1. Current state

The product currently has four layers:

| Layer | Where | Current role |
|---|---|---|
| C++ engine | `src/parse/**` | QPDF decoding, page items, sanitization, geometry queries, render instructions, Blend2D rendering. |
| Threaded orchestration | `src/pybind/docling_threaded_*.h` | Document map, worker pool, task queue, bounded result queue. |
| pybind11 module | `app/pybind_parse.cpp` | Python bindings for configuration, page decoders, page-item getters, threaded results, and raw image bytes. |
| Python API | `docling_parse/pdf_parser.py` | Walks the live C++ decoder getter-by-getter and constructs `docling-core` pydantic objects. |

The threaded result already owns a live `shared_ptr<pdf_decoder<PAGE>>`. This is why it can do more than return data: it can render again, inspect lines and shapes, test rectangle intersections, and export debugging information.

The expensive language boundary is not a large JSON parse. It is thousands of small getter calls followed by thousands of Python allocations and pydantic validations. Rust and Java bindings built in the same style would duplicate both the model and the cost.

There are also two Python dependencies inside what must become the native core:

- byte input enters the threaded base as `pybind11::object`;
- resource discovery imports the Python package to find installed assets.

Removing pybind syntax from public methods is therefore not enough. The native core must own byte spans and resource lookup without importing Python.

---

## 2. Target object model

There are five public concepts.

### `Parser`

Owns loaded document sources, worker threads, task scheduling, and a bounded queue of pending results. It performs batches and yields results in completion order.

### `DocumentInfo`

Document-scoped data that belongs to no single page: table of contents, XMP metadata, form/AcroForm structure, and document-level annotations. It is obtained from the parser for a loaded `DocumentId` and — like a `Page` — is self-contained: it may be read lazily and may outlive the parser.

```cpp
DocumentInfo info = parser.document_info(doc);
```

Today these exist only on the legacy non-threaded parser (`get_annotations` / `get_table_of_contents` / `get_meta_xml`); the threaded parser does not expose them, which is the hard migration gate in §8 — `DocumentInfo` is what closes it. Its portable form is a small sibling schema (`document.fbs`), separate from `page.fbs`.

### `Page`

Owns the immutable result of one page decode attempt. It contains only state needed after decoding:

- page identity and dimensions;
- retained cells, shapes, images, widgets, hyperlinks, and annotations;
- render instructions and their required image/font programs when rendering was requested;
- timings and whether a render closure was built (`is_renderable`).

It does **not** retain a QPDF page decoder, a per-page QPDF document, or the serialized one-page PDF used to make decoding thread-safe. Those are transient worker objects and are destroyed before the result enters the queue.

`Page` exposes behavior over its retained state:

```cpp
class Page {
public:
    // identity & dimensions
    int number() const;                             // absolute, one-based
    DocumentId document() const;
    Size size() const;
    bool is_renderable() const;                     // was a render closure built?

    // persistence form
    PageData data(const DataOptions& = {}) const;   // -> portable, self-contained buffer
    static Page from_data(PageData);                // rehydrate a query-capable page

    // queries (computed on demand, parameterized)
    Image render(const RenderConfig&) const;        // live pages only in v1 (§7)
    bool intersects(Rect, ContentMask) const;
    Lines shape_lines(const ShapeLineOptions& = {}) const;
    Rects connected_shape_bounds(double tolerance = 0) const;
};
```

The split resolves what would otherwise look like an inconsistent API: **content** is decoded, held, and read through `data()`; the parameterized operations (`render`, `intersects`, `shape_lines`, `connected_shape_bounds`) are **queries** computed on demand — a static buffer cannot hold `connected_shape_bounds` for every `tolerance`. The same query API is available on a live page and on one restored via `from_data()`, except `render`, which needs the render closure a v1 `PageData` does not carry. The existing implementations of intersection and shape queries move from `pdf_decoder<PAGE>` to this immutable state. Rendering consumes the retained render instructions. Debug-only exports remain internal until a real external consumer needs them.

### `PageData`

The immutable, self-contained **persistence form** of a `Page`: a FlatBuffer holding the selected content (cells at char/word/line granularity, shapes, image metadata, widgets, hyperlinks) with no reference back into the parser, decoder, or source PDF. It does two jobs from one representation — cross-language bulk transfer without per-getter boundary crossings, and store-then-restore: `Page::from_data()` rebuilds a query-capable page from it after the parser and PDF are gone. It carries no render closure in v1, so a restored page answers geometry queries but cannot render. It has no methods that call back into the decoder.

### `Image`

An owned pixel buffer with width, height, stride, and pixel format. PIL, Rust image crates, and Java image types are conveniences in their respective bindings, not core types.

This split is the central architecture:

```text
document source -> worker decode -> immutable Page
                                      |  |  |
                                      |  |  +-> render(RenderConfig) -> Image   (live page only)
                                      |  +----> intersects / shape_lines / …
                                      +-------> data(options) -> PageData --store--> from_data() -> Page (query-only)
```

---

## 3. Decode keeps content; output selects it

The current `SKIP / COMPUTE / COMPUTE_AND_MATERIALIZE` setting existed for one reason: to avoid *materializing* decoded content into the Python (pydantic) object tree, which was the expensive stage. That stage is gone — content now crosses as a lazy view over `PageData`, not a validated object graph — so the three-way tiering collapses.

Semantic content (char/word/line cells, shapes, geometry) is a **byproduct** of a normal decode: chars are computed to build words and lines whether or not you ask for them, and holding the resulting native vectors is cheap without a parallel Python copy. So the page always keeps it — re-decoding just to *add* semantic content would pay a full page re-parse to recover data the first decode already produced. Decode-time selection is therefore reserved for content that is genuinely optional *and* expensive to produce or hold:

```cpp
struct DecodeOptions {
    bool renderable = false;       // also build the render closure (shapes, fonts, bitmaps)
    bool keep_image_bytes = true;  // hold decoded/embedded image bytes (large)
    DecodeTuning tuning;
};

struct DataOptions {
    ContentMask include;           // default: all content held by this Page
    bool include_image_bytes = true;
};
```

- `DecodeOptions` chooses only the expensive extras (the render closure, image bytes); everything semantic is kept unconditionally.
- `DataOptions.include` selects which held content is serialized into a particular `PageData` buffer — an output/size choice made per call that never re-decodes.
- The engine still derives internal prerequisites (e.g. lower-level cells needed to build line cells); that is invisible to the caller.
- Semantic content is always present, so there is no "was it decoded?" accessor for it; the only optional content is the render closure (`is_renderable()`) and image bytes. Asking for either when it was not decoded returns a typed `MissingContent` error rather than a silently empty result.

The practical upgrade rules become explicit — note that no semantic-content change re-decodes, because that content is always present:

| Requested change | Decode PDF again? |
|---|---:|
| Serialize different held content into another `data()` buffer | No |
| Include or omit embedded bitmap bytes in a buffer (if held) | No |
| Change render scale, canvas, crop, or paint options | No, if the page is renderable |
| Change decode tuning or sanitization | Yes |
| Render a page that was decoded as non-renderable | Yes |
| Access image bytes on a page decoded without them | Yes |

Every **Yes** is a new decode attempt producing a new immutable `Page` via the explicit re-decode flow in §4; it never mutates an existing page.

The default decodes non-renderable: semantic content is always present, while rendering and its heavy closure are opt-in. The `keep_image_bytes` default and other cost knobs must be chosen from representative memory and throughput measurements, not from the current API by inertia.

### Rendering contract

`RenderConfig` is execution-time input to `Page::render()`, not the definition of the page's held content.

If `DecodeOptions.renderable` is true, decoding retains a complete render program independent of the first `RenderConfig`: text, shapes, images, clipping, widgets, and embedded font programs. This deliberately removes the current coupling where `keep_shapes`, `keep_bitmaps`, and `extract_font_programs` can make a later render configuration impossible.

A page request may also include an optional eager `RenderConfig`. The worker renders that image before enqueueing the result, preserving parallel parse-and-render throughput. The same page may later render again with different settings.

Crop belongs in the native render request so every language gets identical geometry. The first implementation may render the full canvas and crop afterward; optimize instruction clipping only if profiling shows it matters.

---

## 4. Parser API and explicit re-decode

Loading documents, running a batch, and consuming results are separate lifecycle steps:

```cpp
Parser parser({.threads = 8, .max_pending_results = 16});

DocumentId doc = parser.load_file("input.pdf");

std::vector<PageRequest> requests = {
    PageRequest::all(doc, options),
};
for (PageResult result : parser.run(requests)) {
    if (!result) {
        handle(result.error());
        continue;
    }

    Page page = std::move(result).page();
    consume(page.data());
}

parser.unload(doc);
```

### Loading documents and document info

`load_*` is synchronous: it resolves enough of the document to assign a `DocumentId`, report `page_count`, and surface load-time failures — file not found, not a PDF, damaged xref, password required or incorrect — as typed errors *before* any `run()`. Per-page decode failures are separate and surface later, per result.

```cpp
LoadOptions opts{ .password = "…" };             // all fields optional
DocumentId doc = parser.load_file("input.pdf", opts);
DocumentId mem = parser.load_bytes(bytes, opts);  // v1 copies the input; see below
int pages         = parser.page_count(doc);
DocumentInfo info = parser.document_info(doc);    // TOC, metadata, annotations
```

- **Password / encryption:** supplied via `LoadOptions` at load time. A missing or incorrect password is a typed *load* error — never a silently empty document, never deferred to a per-page failure.
- **Input ownership:** v1 copies input bytes into the library, so the caller's buffer need not outlive the parser. Borrowed zero-copy input is deferred until the copy cost is shown to matter and the lifetime can be made structural (§12).
- **Failure timing:** structural failures (open, decrypt, xref, page count) surface at `load`; content failures surface per page during `run`. Both use the C ABI's structured error contract (§6).

`PageRequest` contains a document ID, a page selection (all, range, or explicit numbers), decode options, and an optional eager render. It represents the selection compactly; `PageRequest::all()` must not allocate one request object per page.

`run()` is the only decode entry point. It accepts page requests from one or more loaded documents and returns a single-consumer result range. One parser has at most one active run. Results are completion-ordered. Page numbers are absolute and one-based at the public boundary.

The native scheduler must also keep page selections compact. Bounded results are not enough if an all-pages request is first expanded into an unbounded task queue.

Language wrappers add conveniences around this explicit form. The common path is `parser.run(document)` for every page with default decode options; callers construct `PageRequest` only when they need page selection, renderable/image-byte options, tuning, or eager-render control. The C ABI is a portability boundary, not the shape that every language must expose directly.

There is no `has_tasks() + get_task()` pair. The one blocking operation is conceptually:

```text
next() -> PAGE | PAGE_ERROR | DONE | CANCELLED
```

`DONE` is unambiguous because a batch has a fixed request set. Destroying or closing the result range cancels its remaining work and unblocks workers and producers. Destroying the parser cancels any active run, joins its workers, and releases queued results.

### Re-decoding to gain the render closure

Semantic content is always kept, so a first pass never needs a second one to add cells or geometry. The only upgrade that requires a new decode is gaining a capability that was never computed — in practice, rendering pages first decoded as non-renderable (or reading image bytes decoded without them). When the first pass identifies which pages actually need pixels, submit a second batch that decodes those renderable:

```cpp
std::vector<PageRequest> to_render;

for (PageResult result : parser.run(first_pass)) {
    if (result && needs_render(result.page())) {
        to_render.push_back(
            result.request().with_renderable()
        );
    }
}

for (PageResult result : parser.run(to_render)) {
    Page page = std::move(result).page();
    consume(page.render(cfg));
}
```

The retry request is a small value containing document ID, one physical page number, and options. It does not keep the previous `Page` alive. The new decode produces a new immutable `Page`.

This preserves the performance properties that motivated the threaded parser: both passes use the worker pool and bounded result queue, no synchronous random-access decoder is exposed, no worker blocks waiting on a page method, no per-page source PDF is retained in every result, and no dynamic enqueue protocol is needed while a batch is being drained.

The source document must remain loaded until all desired retry batches have been submitted. Returned `Page`, `PageData`, and `Image` objects remain valid after `unload()` because they own only their finished state.

### Concurrency and memory contract

- One result consumer per active run. Add multiple-consumer support only if a real workload needs it.
- Different returned pages may be queried or rendered concurrently.
- Same-page concurrent operations are supported only after the retained structures and shared font caches are made const/thread-safe; until then, bindings reject or document that use.
- `max_pending_results` bounds results waiting in the library. Pages retained by the caller are caller-owned memory and are not covered by that bound.
- Every binding provides deterministic `close`/RAII for `Page`, `PageData`, `Image`, active runs, and the parser, with GC/Cleaner only as fallback.

### Public performance controls

Keep the v1 controls short and describe each by its cost:

| Control | Cost controlled |
|---|---|
| parser thread count | decode/render parallelism and worker memory |
| `max_pending_results` | native queue memory versus producer blocking |
| page selection | work submitted |
| renderable page flag | render-program/font/image memory and later render availability |
| keep-image-bytes flag | live `Page` memory versus a re-decode to get pixels/bytes later |
| optional eager render | worker work and result memory versus consumer latency |
| `data()` inclusion and bitmap-byte policy | serialization work and `PageData` size |
| deterministic close/drop | how long caller-owned native memory remains live |

Decode-tuning fields remain available for expert use, with documented defaults, but implementation details such as cache layout, allocator trimming, or internal queue structure do not become public options without a measured use case.

---

## 5. Page finalization: the key native refactor

Today each threaded result retains the whole `pdf_decoder<PAGE>`. In thread-safe mode that decoder can own a standalone one-page PDF buffer and a QPDF document in addition to decoded content and render instructions. Creating that standalone page is serialized per source document because the mutex remains held through `QPDFWriter::write()`. V1 keeps this isolation path; Phase 0 measures its existing `make_page_decoder_s` share, and a deeper QPDF isolation redesign happens only if that serial floor is material.

Add one finalization boundary inside the worker:

```text
make temporary page decoder
    -> decode
    -> create derived cells
    -> optional eager render
    -> move post-decode state into PageState
    -> destroy QPDF and temporary one-page source
    -> enqueue Page
```

`PageState` should reuse the existing page-item and render-instruction containers initially. Do not introduce a second native domain model merely to make it look cleaner. Move or adapt only the members required after decode, then make the query/render code operate on them.

### Closure audit (finalization correctness gate)

The self-containment guarantee in the Decisions section is only true if finalization is verified against every retained field. This audit is a hard gate on Phase 1, not a cleanup afterthought — a single view into freed QPDF or source memory turns "a page outlives the parser" into a use-after-free.

**1. Copy-vs-view, per retained field.** Every buffer that survives into `PageState` must be heap-owned and detached from QPDF and from the one-page source, not a view into either. The concrete fields to certify (from the current model):

- `page_image`: `raw_stream_data`, `decoded_stream_data`, and `jbig2_globals_data` (`shared_ptr<Buffer>`), `soft_mask_data`, `indexed_palette`, and the referenced `tint_colorspace` (`shared_ptr<pdf_resource<PAGE_COLORSPACE>>`);
- `text_instruction::embedded_font_` (`shared_ptr<const embedded_font_blob>`) and any glyph/mask data it transitively holds;
- colorspaces, patterns, shadings, and xobject-derived data referenced by the render program.

For each: confirm the underlying bytes are a *copy* taken during decode, not a `QPDFObjectHandle`/stream view kept live by the QPDF document. Anything that is still a view must be materialized before `destroy QPDF`.

**2. Shared-font-cache ownership.** Resolve the contradiction the Decisions section flags: a font cache shared across pages/threads cannot be parser-owned or static if a `Page` that references it may outlive the parser. Decide one model — either fonts are co-owned per page via `shared_ptr`, or the cache is a refcounted object co-owned by every `Page` that uses it — and forbid parser-scoped or static ownership of anything a finished `Page` reads. Write the chosen ownership down; it is part of the frozen v1 lifetime contract.

**3. Resolve lazy caches at finalization.** After finalization a `Page` must be logically `const`, so no query or render may trigger first-touch extraction. Known offender: `page_font::get_type3_glyph()` lazily extracts and caches Type3 glyphs, and `embedded_font_blob` init is lazy. Either pre-populate these during finalization (while QPDF is still alive) or make them self-contained and internally synchronized. Scan for any other lazy/QPDF-touching path reachable from `render()`, `intersects()`, `shape_lines()`, and `data()`.

**4. Prove it.** Add the finalization test to §11: decode → finalize → destroy QPDF, source, and parser → then `render()` and run every query on the retained `Page`, under ASan/UBSan. A clean run is the acceptance signal that the closure is truly owned.

FlatBuffer serialization belongs in one boundary adapter:

```text
PageState + DataOptions -> PageData buffer
```

Do not add `serialize(builder)` to every page-item class. That would couple the engine model to a wire-format dependency and distribute schema evolution across the entire parser. The same adapter runs in reverse for `Page::from_data()` — it must produce a `PageState` that satisfies every query, so the buffer has to carry whatever those queries read (cells, shapes, geometry); the render closure is out of scope for v1 persistence.

`PageData` creation can be eager in the worker when requested by the `PageRequest`, or lazy through `Page::data()`. The default should be chosen by benchmark:

- eager serialization uses worker parallelism and gives predictable consumer latency;
- lazy serialization avoids work for pages whose data is never requested.

Support both through the same adapter only if both have demonstrated consumers; otherwise ship the measured winner first.

---

## 6. Binding boundary

### Stable C ABI

Export opaque handles for:

- parser (loaded documents are parser-owned and addressed by value IDs);
- active batch/run;
- page;
- serialized `PageData` buffer;
- image buffer.

The C ABI mirrors the object model rather than exposing engine structs:

```text
parser create/load/unload/destroy
run create/total/next/cancel/destroy
page number/document/size/is_renderable/data/render/query/destroy
page from_data (rebuild a query-capable page from a PageData buffer)
buffer ptr/len/destroy
image metadata/ptr/len/destroy
```

Every boundary function catches C++ exceptions and returns a status plus structured error information. No exception crosses `extern "C"`. Build with hidden symbol visibility and export only this ABI.

Export a runtime `docling_parse_abi_version()` alongside a compile-time version macro. A wrapper built against one ABI version must detect and reject an incompatible loaded library loudly at load time, not fault later. The C ABI and `PageData` schema version independently (§7).

### Owned output handles, not mandatory copies

`PageData` and `Image` cross the ABI as owning handles with borrowed `ptr + len` views valid until the handle is destroyed. This gives one safe, high-performance primitive:

- C++ RAII wrappers destroy handles;
- Python objects keep the handle alive while exposing the buffer protocol;
- Rust wrappers own the handle and implement `Drop`;
- Java wrappers are `AutoCloseable` and keep their `MemorySegment` tied to that owner.

Bindings may expose `to_bytes()`/`copy()` conveniences when a detached copy is useful. The ABI does not force every consumer to pay for that copy, and it does not require the consumer to free memory with a foreign allocator.

No view may outlive its owning handle; bindings enforce this structurally rather than through documentation.

### C++

Ship a small header-only RAII wrapper over the C ABI plus the schema-generated accessors. Do not export STL containers or C++ exception types across the shared-library boundary. Also install:

- the C header;
- C++ wrapper headers;
- generated FlatBuffer headers;
- shared/static library as supported;
- CMake package config, with pkg-config only if a consumer asks for it.

### Python

Use nanobind (not pybind11) as the thinnest route to:

- native handle ownership;
- Python iterators/context managers;
- releasing the GIL around blocking `next()` and native work;
- buffer-protocol exposure;
- optional `to_pil()` convenience.

Python support starts at 3.11. Nanobind is chosen over pybind11 from the start, not migrated to later. Its linked stable-ABI mode starts at Python 3.12; split mode can give the frontend a Python 3.11 stable-ABI floor but requires a version-specific backend module. Choose the wheel mode from measured binding overhead and distribution complexity before Phase 4 rather than dropping Python 3.11 accidentally. Free-threaded Python uses separate artifacts and is a separate support decision.

The page-item getter bindings, raw page-decoder binding, pydantic reconstruction, and `docling-core` data-model dependency disappear. Python view objects are lazy wrappers over `PageData`; they do not materialize a parallel object tree.

Encoded PDF bitmap resources and rendered RGBA images are distinct types. `to_pil()` uses `Image.open()` for JPEG/JP2-style encoded resources and `Image.frombuffer()`/`frombytes()` according to the owned raw-pixel format for rendered images.

### Rust

Provide:

- a private or explicitly low-level `docling-parse-sys` layer, generated from the C header with bindgen rather than hand-maintained, so it cannot drift from the ABI;
- a safe `docling-parse` crate with RAII handles, `Iterator<Item = Result<Page, Error>>`, and schema-generated `PageData` accessors.

The single C header is the source of truth for the sys layer in every language: bindgen for Rust here, and jextract/FFM for Java when that binding arrives (§6 Java). Only the idiomatic wrappers are hand-written; the raw sys layer is generated.

`Page` may be `Send` once native state is immutable. Do not claim `Sync` until same-page concurrent rendering/querying is verified. Miri can validate wrapper-only unsafe code, but not the real C++ library; ASan/UBSan/TSan integration tests cover the native boundary.

### Java

Add Java only for a committed consumer. Use the Foreign Function and Memory API directly or generated bindings if the selected JDK toolchain is stable enough; do not make an early-access `jextract` release a product dependency. Wrap native resources in `AutoCloseable` types and package platform-specific native artifacts separately.

---

## 7. FlatBuffer scope

`page.fbs` is the canonical portable **persistence model** for a `Page` — enough to restore a query-capable page via `Page::from_data()` with the parser and PDF gone. It carries:

- dimensions and coordinate conventions;
- char, word, and line cells;
- shapes and geometry;
- image metadata and optionally encoded bytes;
- widgets and hyperlinks;
- content-presence metadata;
- stable page-level timings that belong in the public contract.

Use explicit presence fields so "not held," "held but not included," and "included but empty" are distinguishable.

The **render closure** (embedded font programs, decoded bitmaps, colorspaces, the render instruction stream) is **out of scope for v1 persistence**: it is heavy, and re-decoding is an acceptable fallback for the rare offline-render need. So a v1 `PageData` restores geometry queries but not `render()`. Serializing the closure for render-restore is a later iteration (§12); when it lands it extends this schema, it does not reshape it.

Document-level metadata, TOC, and annotations should use a small sibling schema if they are required for the first Docling migration. Keep a JSON escape hatch only for debug or genuinely unstable data; do not call the schema the single source of truth while core public results remain untyped JSON.

FlatBuffers is not the source of truth for:

- `Parser`, `Page`, or method behavior;
- decode and render configuration semantics;
- ownership, cancellation, or error contracts;
- internal render instructions;
- unstable debug exports.

Schema evolution follows FlatBuffers compatibility rules: add fields, keep field IDs stable, and test old/new readers. The C ABI and `PageData` schema have separate versioning policies.

---

## 8. What goes away

After Docling migrates to the new API:

- `DoclingPdfParser`, `PdfDocument`, and the non-threaded Python parser surface;
- the raw public `PdfPageDecoder` binding and page-item getter bindings;
- `_to_*_from_decoder()` and `segmented_page_from_decoder()`;
- `SegmentedPdfPage` and related `docling-core` imports from docling-parse;
- eager PIL conversion of embedded images;
- the separate `_threaded_pdf_parser` and `_threaded_pdf_renderer` public classes, replaced by one parser with optional eager rendering;
- `has_tasks()` plus `get_task()`, replaced by a result iterator with terminal states;
- the threaded `DecodeConfig.do_thread_safe` flag, which is currently forced to `true`, and the implementation-specific `release_native_memory_every_n_pages` allocator-trimming knob;
- per-page decoder caches used only by the legacy random-access API;
- nlohmann JSON serialization on hot public page-data paths once no internal/debug caller needs it.

Document metadata, TOC, and annotations are a hard migration gate because the threaded public API does not currently expose the full legacy document surface.

Standalone CLI/debug executables are independent. Keep useful tools; do not make their cleanup part of the bindings project.

### Retained capabilities (successors)

Removing a class does not mean removing what it could do. These current calls have **no line in the new object model above**, yet the capability must survive — v1 must ship an explicit successor for each, or consciously decide against it:

- **`PdfDocument.unload_pages(page_range)`** — range memory release while the document stays loaded. In the new model page memory is caller-owned, so the successor is **dropping the corresponding `Page` handles** (§4 concurrency/memory contract), *not* a parser call. This must be stated explicitly, because the "per-page decoder caches" removed above are exactly the native `unload_document_page` path today's `unload_pages` rides on — the plan removes the mechanism, so it must name the replacement.
- **`DoclingThreadedPdfParser.scheduled_page_count(doc_key)`** — fixed number of pages selected at load time, not a live remaining-work counter. Preserve that cheap capability as `Run::total()`; callers that want progress count emitted results. Do not add synchronized `pages_remaining` state without a demonstrated consumer.
- **`unload_all()`** — drop every loaded document. Trivial convenience over `unload(doc)`; keep or drop, but decide.
- **`set_loglevel()` / the `loglevel` constructor argument** (`fatal|error|warning|info`) — native-engine log verbosity. The core drops Python, not logging control; the C ABI needs a verbosity entry point or an explicit "logging is out of scope" note.
- **`list_loaded_keys()` / `is_loaded()`** — enumerate and query loaded documents. `DocumentId` is a value handle with no listing successor; add a "loaded documents" query or state that the caller tracks its own IDs.
- **`PageParseResult.has_image()`** — folds into `Page::is_renderable()` plus image presence in the `PageData`; no separate call needed, listed here so the mapping is on record.

Renamed calls (successor exists, only the name changes): `intersects_with` → `intersects`, `get_shape_lines` → `shape_lines`, `get_connected_shape_bounding_boxes` → `connected_shape_bounds`.

---

## 9. Packaging and distribution

The native library is built per supported operating system, architecture, compiler/runtime, and package format; it is not literally built once for every ecosystem.

| Consumer | Distribution |
|---|---|
| C/C++ | Installed headers/library plus CMake package artifacts; optionally release archives per platform. |
| Python | Wheel flow via nanobind for Python 3.11+, bundling the native library/extension and schema view code. Select split-mode versus linked wheels as described in §6; bundled QPDF/Blend2D/zlib symbols are vendored and namespaced by the standard repair step (auditwheel/delocate/delvewheel), which is what makes the §11 symbol-export audit enforceable at release time. |
| Rust | Crate that builds vendored native source by default or explicitly links a compatible system installation. Do not download binaries during `build.rs`. |
| Java | Maven artifacts with platform classifiers and a small loader, added only with a consumer. |

The core build must not depend on Python. Resources currently found by importing `docling_parse` need a native policy: either embed the immutable assets or install them beside the library and accept an explicit override path. Choose using wheel/library size and startup measurements.

Define and test the supported platform matrix explicitly. In particular, building an x86 artifact on an ARM runner does not by itself establish x86 runtime support.

---

## 10. Transformation sequence

Each phase must leave a usable, testable system.

### Phase 0 — Inventory and baseline

- Write the behavior contract from current code: page numbering, coordinate systems, content dependencies, query semantics, render behavior, errors, cancellation, and document metadata.
- Record representative throughput, peak RSS, result-queue occupancy, retained-page memory, rerender latency, and Python materialization cost.
- Record the acceptance references for §11 retained-capability coverage: per-range retained-page memory (so the `unload_pages` successor can be shown to reclaim it) and the current static `scheduled_page_count`.
- Choose one vertical-slice corpus page containing text, shapes, images, clipping, and embedded fonts.

### Phase 1 — Extract immutable `PageState`

- Add the worker finalization boundary and stop returning the whole page decoder.
- Move render and geometry queries to `PageState` without changing the current Python API yet.
- Keep the existing serialized one-page isolation path and measure its `make_page_decoder_s` share before considering a larger replacement.
- Destroy transient QPDF/per-page source state before enqueue.
- Fix cancellation so parser destruction unblocks workers waiting on a full result queue.
- Measure memory and throughput against Phase 0.

### Phase 2 — One end-to-end native slice

- Remove Python types/resource discovery from the core path.
- Implement the minimal C ABI for parser/run/page lifetime.
- Implement `Page::data`, `Page::render`, and `Page::intersects` for the vertical slice.
- Author only the schema fields needed by that slice.
- Add the C++ RAII wrapper and one C ABI integration test.

Do not freeze the complete schema or generate three bindings before this slice proves ownership, cancellation, and cost.

### Phase 3 — Complete the page and document contract

- Add remaining cells, shapes, images, widgets, hyperlinks, and required document-level data.
- Add shape-line and connected-bounds queries.
- Confirm decode keeps all semantic content; keep only the render/image-byte decode toggles and the per-call `DataOptions.include` output selection.
- Implement `Page::from_data()` and verify a restored page answers every geometry query (render stays out of scope, §7).
- Add optional eager worker-side `PageData`/render only when the benchmark justifies it.
- Freeze v1 coordinate, presence, content, error, and lifecycle semantics.

### Phase 4 — Python and Docling migration

- Replace pydantic reconstruction with lazy `PageData` views and native `Page` methods.
- Preserve deterministic cleanup and GIL release.
- Migrate Docling, visualization tools, and tests.
- Validate output equivalence where semantics are intended to remain the same.

### Phase 5 — C++ SDK and Rust

- Finalize install/export packaging for the native SDK.
- Add the safe Rust crate and run the same conformance corpus through C++, Python, and Rust.
- Publish only after native artifacts and source-build behavior are reproducible on the declared matrix.

### Phase 6 — Remove legacy surfaces

- Delete the non-threaded parser, raw decoder/getter bindings, pydantic conversion path, and dead JSON serializers.
- Remove `docling-core` from docling-parse's data path and dependency graph.

### Phase 7 — Java on demand

- Validate the chosen supported JDK and FFM approach against a real consumer.
- Add platform-native Maven packaging and the same conformance/lifecycle tests.

---

## 11. Verification and acceptance gates

### API conformance

Run the same corpus and assertions through C++, Python, and Rust:

- absolute one-based page identity and completion-order delivery;
- dimensions, coordinate origins, rotations, and crop behavior;
- content absent versus present-empty semantics;
- `PageData` equivalence across languages;
- render output and query equivalence;
- typed errors for missing content and failed pages;
- explicit second-pass re-decode to gain the render closure;
- identical numeric results under the C locale and a provisioned comma-decimal `LC_NUMERIC`, while asserting that library calls do not change the host process locale;
- **persistence round-trip**: `data()` → drop the parser and source PDF → `Page::from_data()` → every geometry query (`intersects`, `shape_lines`, `connected_shape_bounds`) returns bit-for-bit what the live page did, and `render()` on the restored page fails with a typed error rather than reading freed state.

### Performance and memory

Measure separately:

- source-page isolation;
- PDF decode and derived-cell creation;
- `PageState` finalization;
- `PageData` construction and `from_data()` restore;
- crossing the binding boundary;
- representative lazy field traversal;
- eager and later rendering;
- peak RSS with a slow consumer;
- memory after retaining many `Page`, `PageData`, and `Image` objects.

The new design must not call itself zero-copy without identifying the exact allocation and ownership path. The acceptance comparison is against the current threaded API on representative documents, with both the same queue bound and the same retained-result behavior.

### Native safety

- ASan + UBSan core and C-ABI tests;
- TSan cancellation, queue, shared-cache, and cross-page concurrency tests;
- repeated cancel/destroy while queues are empty and full;
- result/page/data/image lifetime tests across parser unload and destruction, including a restored `from_data()` page outliving both parser and PDF;
- schema verification before any untrusted buffer is exposed to generated accessors;
- symbol-export checks so bundled QPDF, Blend2D, zlib, and other dependencies do not leak into host processes.

### Retained-capability coverage

Every successor named in §8 "Retained capabilities" gets an acceptance test, so a silently dropped capability fails the gate instead of surfacing after migration:

- **Range memory release** — decode N pages, drop the `Page` handles for a sub-range, and assert peak RSS falls by the retained-page cost that range measured in Phase 0. This is the successor to `unload_pages`; a green ASan run is not enough — the test must prove memory is actually reclaimed, not merely that the call is legal.
- **Scheduled total** — assert `Run::total()` equals the fixed page selection and the number of emitted results at `DONE`.
- **Log-verbosity control** — assert each level (`fatal|error|warning|info`) changes engine output through the C ABI, or that §8 recorded the explicit decision to drop it. No successor and no recorded decision = failed gate.
- **Loaded-document query** — assert the "loaded documents" listing (successor to `list_loaded_keys`/`is_loaded`) reflects `load`/`unload`/`unload_all`, or that the caller-tracks-own-IDs decision is recorded.
- **Rename equivalence** — the cross-language conformance corpus exercises `intersects`, `shape_lines`, and `connected_shape_bounds` and asserts output parity with the current `intersects_with` / `get_shape_lines` / `get_connected_shape_bounding_boxes` on the same inputs.

The Phase 0 baseline (§10) must therefore also capture per-range retained-page memory and the current static `scheduled_page_count`, since both are acceptance references above.

---

## 12. Open and deferred decisions

Two kinds of open question. The first must be answered before the v1 contract freezes; the second is deliberately postponed until a workload justifies it.

### Open — must resolve before v1 freeze

Each already has a home section that explains the trade-off in full; this list exists so the pending choice is not lost inside that prose.

- **Shared-font-cache ownership model** (§5, closure audit): fonts co-owned per page via `shared_ptr`, or a refcounted cache co-owned by every `Page` that uses it — never parser-scoped or static. Blocks the Phase 1 closure audit; a wrong answer is a use-after-free, not a preference.
- **Lazy-cache resolution at finalization** (§5): pre-populate `page_font::get_type3_glyph()` and `embedded_font_blob` while QPDF is alive, or make them self-contained and internally synchronized. Blocks Phase 1.
- **Default decode cost toggles** (§3): the `keep_image_bytes` default and whether the common default stays non-renderable — choose from representative memory/throughput measurements, not from the current API by inertia. (Semantic content is always kept; there is no per-content retain mask to tune.) Freezes in Phase 3.
- **Eager vs lazy `PageData` default** (§5): worker-side eager serialization (predictable latency) vs lazy `Page::data()` (no work for unread pages) — decide by benchmark. Freezes in Phase 3.
- **Resource-asset policy** (§9): embed immutable assets in the library, or install them beside it with an explicit override path — choose by wheel/library size and startup measurements. Needed for the Phase 2 native slice.
- **Python wheel ABI mode** (§6): Python 3.11 split-mode frontend with a version-specific backend, or linked per-version/3.12+ stable-ABI wheels — choose from measured call overhead and packaging complexity before Phase 4. Free-threaded artifacts are evaluated separately.

### Deferred — not in v1

- **Render-restore from `PageData`**: serialize the render closure (font programs, bitmaps, colorspaces, render instructions) so a `from_data()` page can `render()` without the PDF. Out of scope for v1 — heavy to serialize, and re-decoding covers the rare offline-render need. When it lands it extends `page.fbs` (§7), it does not reshape it. This is the first thing to iterate on.
- Dynamic retry submission into a currently running batch: add only if two-pass latency is a demonstrated problem. Note re-decode is now rare — only rendering a page decoded non-renderable — so this is even lower priority than before.
- Multiple consumers calling `next()` on one run: add only for a concrete workload.
- Same-page concurrent rendering: enable only after const/thread-safety validation.
- Borrowed document input buffers: start with library-owned input; add borrowing only if input-copy cost is measurable and lifetime can be structural.
- Java binding: wait for a consumer and supported-JDK decision.
- Stable public debug render-instruction format: keep internal unless an external use case survives review.
- A FlatBuffers alternative bake-off: do it only if the vertical slice exposes a concrete blocker.
- WebAssembly / Emscripten target: the stable C ABI, owned-handle, no-foreign-allocator-free design compiles to WASM with little extra work, opening browser-side and serverless/edge parsing with no native dependency. Not core to this plan; revisit as an opportunity once the C ABI is stable. The threaded model is the friction — WASM threads need SharedArrayBuffer and cross-origin isolation, so a WASM build likely degrades to single-threaded `run()`.

These deferrals preserve the controls needed for high-performance implementations without making every caller pay for speculative flexibility.
