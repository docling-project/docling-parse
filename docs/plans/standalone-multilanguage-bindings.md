# docling-pdf: native core, uniform API, Parser and PdfEditor, multi-language bindings

**Status:** draft, **revision 3** (2026-11-25), awaiting external review, then user approval (ledger review protocol). Not approved for implementation.
**Baseline:** `main` at `7af3cf7`; the implementation is identical to `2c1d106` (docling-parse v7.28.0, PR #467 landed as `f906bc4`). All `file:line` references are to that tree unless marked otherwise.
**Inputs:** [LEDGER.md](LEDGER.md) directives U1–U9 and decisions L1–L10 (L2 superseded by L6), Step 0 reports [review/step0-A…F](review/), the [external review](review/step0-external-review.md) and its [validation](review/step0-external-review-validation.md) (accepted changes R1–R7, M1; the validation's classification is authoritative). Appendix A traces every material change.
**Previous revisions:** [rev 2](standalone-multilanguage-bindings.rev2-2026-11-20.md), [rev 1](standalone-multilanguage-bindings.rev1-2026-09-01.md). Rev 2's §0 change log (C1–C18) and its measurements remain the evidence base; this revision cites them as "rev 2 Cn" and corrects them where Step 0 found them stale.

---

## 1. What docling-pdf is

docling-pdf is a standalone native PDF library (fork of docling-parse) with **one public API** that every language exposes with the same names, semantics, numbering and lifetimes (U1). It has two front doors over one core:

- **`Parser`**: threaded, bounded-memory, iterator-based bulk decode and render. The throughput path.
- **`PdfEditor`**: one PDF opened for reading and editing, synchronous single-page reads, writing (L5, L10).

Both return the same immutable **`Page`**. Python uses nanobind (U4). Rust follows soon after the first ABI slice (U9). docling-pdf has **no docling-core or pydantic dependency**, in the library or its tests (U2, L3).

Why (rev 2 C6, still valid): on bo767 at 12 threads native parse+render+text takes 139 s while the Python replay of Docling's backend takes 281 s; Python efficiency is 33% against native 68%. The cost is per-element crossing plus pydantic construction (review D §1.2; C measured ≈5 ms/page, 9 µs/cell, of which getters ≈17% and pydantic plus Python glue the rest). Note (A, C6): at one thread the two are equal, so this is a scaling gap, not a serial cost.

### Kept from rev 2 unchanged

D-K1 (no backward compatibility), D-K4/D-K5 (render config per call, re-decode only to gain a capability, a re-decode returns a new `Page`), D-K7 (a `Page` co-owns its closure), D-K9 (locale-independent numerics), D-K10 (no synchronous `page(n)` on `Parser`), D-R4 (process-global logging), D-R5 (`keep_image_bytes = false`), D-R6 (isolation kept), D-R7 (worker containment), D-R8/D-R9 (cache ownership, redecoder audit), D-N1 (one pipeline, two page sources), D-N2 (editor may decode synchronously), D-N6 (`RenderContext`), D-N7 (render-resolution hint), D-N8 (`EncodedImage`), D-N9 (`Page::text(TextMode)`), D-N10 (core outside `src/pybind/`), D-N13 (per-document cancel), D-N14 (asset policy), D-N15 (Python ≥ 3.11), D-N16 (editor snapshot feeds the `Parser`). Their wording lives in rev 2; where this revision renames (`Document` → `PdfEditor`) or narrows them, the section says so.

---

## 2. Names (U5)

| Item | Name |
|---|---|
| PyPI distribution / import package | `docling-pdf` / `docling_pdf` |
| Native Python module (nanobind) | `docling_pdf._native` (private; the public API is re-exported from `docling_pdf`) |
| pypdf compat module (Python only) | `docling_pdf.compat.pypdf` (`PdfReader`, `PdfWriter`) |
| C header / prefix | `docling_pdf.h`; functions and types `dpdf_*` (`dpdf_page_t`), macros and enum values `DPDF_*` |
| C++ SDK header / namespace | `docling_pdf.hpp`; `namespace docling_pdf` (engine namespaces `pdflib`, `docling` stay internal) |
| CMake project / targets | `project(docling_pdf)`; `docling_pdf_core` (internal engine), `docling_pdf` (shared library, C ABI), `docling_pdf_sdk` (INTERFACE, C++ SDK), `docling_pdf_native` (nanobind module) |
| CMake package | `find_package(DoclingPdf)` → `DoclingPdf::docling_pdf`, `DoclingPdf::sdk` |
| Library files | `libdocling_pdf.so.<abi>` (Linux), `libdocling_pdf.<abi>.dylib` (macOS), `docling_pdf.dll` + import lib (Windows) |
| Rust crates | `docling-pdf-sys` (bindgen over `docling_pdf.h`), `docling-pdf` (safe) |
| Environment / CMake options | `DOCLING_PDF_RESOURCES` (asset override); every `DOCLING_PARSE_*` option becomes `DOCLING_PDF_*` |
| Version | `0.1.0` for the first docling-pdf release (a new package with no compatibility promise, D-K1) |

The rename is Step 2a (§14). Until the C ABI slice exists, the old pybind11 module keeps working under the new package name.

---

## 3. Architecture and the one API spec

```text
  Python (nanobind)      C++ users           Rust (sys + safe)      others (Java, …, later)
        \                    |                     |                      |
         +-- binds --> C++ SDK (header-only)       |                      |
                             |                     |                      |
                             v                     v                      v
            C ABI: libdocling_pdf — the single stable boundary, the only exported symbols
                             |
            native core (C++, internal, unstable): decode → derive cells → finalize → Page storage
```

- **L6/L7.** The C ABI is the single stable boundary, in v1. The header-only C++ SDK is written **only against the C ABI** and is the public C++ API. nanobind binds the **SDK classes**, never core internals. Rust and other languages bind the C ABI. No binding has a private path to the core (R5).
- **L9.** Canonical page content is **native owned storage** built from the existing containers at finalization. The C ABI exposes it as fixed-width **column descriptors**; the SDK and every binding read those same allocations. There is no serialization on the access path. `PageData`/FlatBuffers persistence is out of v1 (L10).
- **One API spec.** `docs/api/spec.md` (created in Step 3b, extended by every slice) lists every public type, member, parameter name and default, error and lifetime rule once. The C header, the SDK, the Python stubs and the Rust crate are checked against it in review, and one conformance fixture set (`tests/conformance/`) runs through C, C++, Python and later Rust. Allowed per-language idioms: iterators, context managers, operators and dunders, keyword arguments, `Result`/exceptions, array protocols, and pure-binding conveniences such as `to_pil()`. A language may not add a capability, rename a member or change a default.

### Normative rules (all surfaces)

1. **Numbering (U8, L8, L10).** Every user-visible page reference is 1-based: inputs, outputs, destinations, selections, insertion positions, handles, errors. Collections are addressed by page number, not by sequence index. Internal offsets stay 0-based and are converted **once, at the C ABI**. No public page-0 or page-minus-1 sentinel; end of iteration is a typed state. Sole exception: `docling_pdf.compat.pypdf`, 0-based by pypdf contract (§7.3). Inventory and migration: §10.
2. **Ownership (L6, R4).** Every handle is reference-counted: `dpdf_<type>_retain` / `dpdf_<type>_release`. A view (column descriptor, string span, image pixels) is valid while its owner handle is retained. A binding that exports a view (ndarray, memoryview, `std::span`-like view, Rust slice) **retains the owner for the view's own lifetime**. `close()` on a wrapper releases only the wrapper's own reference and makes further calls on that wrapper fail with `DPDF_ERR_CLOSED`; storage dies at the last release.
3. **Errors.** Every function returns `dpdf_status` and catches every C++ exception; nothing throws across `extern "C"` or escapes a worker thread (D-R7). Detail is returned through an optional `dpdf_error_t**` out-parameter (category, message, page number if any), itself a released handle. Categories: load `password | damaged | unsupported | io | unknown` (`src/parse/qpdf/load_error.h:16-20`, with `password_supplied`); edit `invalid_edit | stale_handle | write` (`src/edit/edit_error.h`); general `invalid_argument | missing_content | closed | cancelled | fatal | internal`. Bindings map categories to one exception/error type each, with the same names.
4. **ABI evolution (M3b).** No public structs except fixed-width descriptors; extend by adding functions. `dpdf_abi_version()` plus a compile-time macro; wrappers reject an incompatible library at load. Hidden visibility; only `dpdf_*` is exported. No callbacks in the v1 ABI except the write sink and the log callback, both documented as non-reentrant.
5. **No process-state changes.** No call changes the process locale (D-K9, §13.3) or global log level other than through `dpdf_set_log_level`.

---

## 4. Object model

| Concept | Role |
|---|---|
| `Source` | Immutable bytes plus password candidates (today's `pdf_source`, `src/edit/import_document.h:21`). Feeds `Parser` and `PdfEditor`. |
| `Parser`, `Run`, `PageRequest`, `PageResult`, `DocumentId` | Bulk front door (§6). |
| `PdfEditor`, `PageHandle` | Editor front door (§7). |
| `Page` | Immutable result of one page decode; content tables, queries, render (below). |
| `DocumentInfo` | Document-level data: the union of the parser's annotations (form, language, XMP, outline, structure) and the editor's reads (info dict, encryption, permissions, page labels, named and open destinations, viewer settings, attachment metadata, script names) — rev 2 D-R3. One native implementation; the two outline readers (`src/parse/qpdf/outline.h`, `src/edit/outline_ops.h`) merge. Exposed through typed accessors and the same table descriptors as page content. |
| `Image` | Rendered pixels: width, height, stride, pixel-format enum, owned buffer. |
| `EncodedImage` | An image as the PDF stores it: format enum, color-model enum, size, placement box, bytes (D-N8). No PIL mode strings in native types (rev 2 C17; also `page_image.h:40,400`). |
| `RenderContext` | Render caches (D-N6). |

### `Page`

Holds identity (document, 1-based number), geometry (five boxes, rotation, user unit, cell frame), content tables, optional render closure, optional encoded image bytes, timings and recovery diagnostics. It retains no decoder, QPDF object or handle, source buffer or resource object (§8).

```cpp
namespace docling_pdf {
class Page {                                    // copy = retain, destructor = release
public:
    int number() const;                          // 1-based
    Geometry geometry() const;
    bool is_renderable() const;

    CellTable cells(CellKind) const;             // CHAR | WORD | LINE: columns + per-row views
    ShapeTable shapes() const;                   // per painted path: points (flat + offsets), bounds, line width, colours
    ImageTable images() const;                   // bitmap placements and metadata (always)
    std::vector<EncodedImage> encoded_images() const;   // needs keep_image_bytes, else missing_content
    WidgetTable widgets() const;  LinkTable hyperlinks() const;  AnnotationTable annotations() const;

    Image render(const RenderConfig&) const;     // process-default RenderContext
    Image render(const RenderConfig&, RenderContext&) const;
    std::string text(TextMode) const;            // PLAIN | LAYOUT (landed pdf_text_layout algorithm)
    bool intersects(Rect, ContentMask) const;
    Lines shape_lines(const ShapeLineOptions& = {}) const;
    Rects connected_shape_bounds(double tolerance = 0) const;
    Timings timings() const;  Diagnostics diagnostics() const;
};
}
```

- **Tables** are column sets. A column is `{ptr, len, stride, dtype}`; text is `{uint32 offsets, utf8 blob}`; fonts are an interned table plus an index column. Python sees `page.cells(WORD).x0` as a read-only array and `page.cells(WORD)[i].text` as a per-row view; C++ and Rust see spans/slices. Strided columns over today's array-of-structs cells are allowed in the first slice; contiguous columns and a text arena are introduced only where the slice measures a benefit, and the old store is then removed (no two full cell stores).
- **Cell fields** include everything the landed code produces: text, bbox and quad, font, direction, ligature and space flags, `space_width` (required by `text(LAYOUT)`, `docling_editor.h:1106-1117`), clip box, marked-content id and artifact linkage, and the fields from #488/#490 (`text_char_spacing`, `source_glyph_code`, `text_was_normalized`, `omit_from_text_runs`; A §5).
- **`shapes()`** is the public replacement for Docling's private `_require_page_decoder().get_page_shapes()` (A, E, FC2): individual path geometry and per-path bounds, not only connected-component bounds.
- Coordinates: bottom-left origin, relative to the page boundary, rotated by `/Rotate`; one frame for cells, shapes and queries (rev 2 C10).

---

## 5. Decode options and rendering

```cpp
struct DecodeOptions {
    bool renderable = false;                     // keep the render closure
    std::optional<double> render_target_ppu;     // D-N7; derived from an eager RenderConfig
    bool keep_image_bytes = false;               // D-R5
    // bool keep_shapes = true;                  // only if O1 justifies it
    DecodeTuning tuning;                         // sanitization, duplicate removal, ActualText, normalization, clips, page boundary
};
```

Char, word and line cells are always kept; shapes are kept unless O1 adds the opt-out (rev 2 D-R1; the cost shares are re-measured in Step 3a because #490 rewrote cell contraction, A §5). `renderable` implies shapes, embedded font programs, decoded samples and the encoded bytes the redecoder needs, shared by `shared_ptr` where buffers coincide. Asking for content that was not decoded returns `missing_content`, never an empty result. Every "re-decode" produces a new `Page` (rev 2 §3 table still holds, minus its `data()` rows).

**Rendering contract (rev 2 §3, kept).** `RenderConfig` is per call. A request may carry an eager `RenderConfig` that the worker renders before enqueueing. Crop is native (today a PIL crop, `pdf_parser.py:1752-1767`). A finer render after a reduced decode re-decodes from held encoded bytes; a coarser one reuses samples.

---

## 6. Parser

```cpp
docling_pdf::Parser parser({.threads = 8, .max_pending_results = 32});
DocumentId doc = parser.load(Source::from_file("in.pdf", {.password = "…"}));   // typed load error on failure
DocumentInfo info = parser.document_info(doc);                                  // lazy, no page decode
for (PageResult r : parser.run({PageRequest::pages(doc, {1, 3, 5}, opts)})) {
    if (!r) { handle(r.error()); continue; }                                    // page error, run continues
    consume(r.page());
}
parser.unload(doc);
```

- **Loading** is synchronous and reports `page_count` and typed load errors (rev 2 C2). Input is copied **once** into the library (today it is copied twice, `docling_threaded_base.h:395-397`). `dpdf_page_count(Source)` stays a cheap function without a full load (today only a static on the legacy `pdf_parser` binding, `app/pybind_parse.cpp:791,814`).
- **Running.** `PageRequest` = document, selection (all, inclusive 1-based range, or explicit 1-based numbers, sorted and de-duplicated as today), `DecodeOptions`, optional eager `RenderConfig`. Options become per request (today fixed per parser). The scheduler keeps `(doc, range)` cursors instead of one key string per task. One active run per parser, single consumer, completion order. `next()` yields `PAGE | PAGE_ERROR | DONE | CANCELLED
  | FATAL`. `Run::total()` is the selection size; `Run::cancel(doc)` is today's per-document cancel (D-N13);
  destroying the parser cancels, wakes blocked producers and joins (today's `shutdown_workers`).
- **Retries** to gain a capability are new requests; returned values survive `unload()`.
- **Concurrency.** Different pages may be queried and rendered concurrently; same-page concurrency only after the closure audit certifies `const`-safety. Bindings release the GIL around `next()` and native work.
- `release_native_memory_every_n_pages` and `do_thread_safe` are not public (rev 2 §9).

---

## 7. PdfEditor

### 7.1 Contract

`PdfEditor` is rev 2's `Document` under the name used today in Python, and the editor class in **every** language (L5, L10). It is the native `docling_editor` (`src/pybind/docling_editor.h`) made public through the C ABI. There is no second editor API.

```cpp
auto ed = docling_pdf::PdfEditor::open(Source::from_file("in.pdf"), {.strict = false, .read_only = false});
Page p = ed.page(1, {.renderable = true});      // synchronous, decoded under the lock, independent of later edits
PageHandle h = ed.page_handle(1);               // {page number, generation}
ed.rotate_page(h, 90);
ed.append(Source::from_bytes(other), {.pages = {1, 3}, .outline_item = "Appendix"});
Source snapshot = ed.source();                  // D-N16: feeds Parser::load
ed.write_to(sink, output_options);              // or write_to_buffer() / write_to_path()
```

- **States, lock, isolation** as PR #467 defines them: one recursive lock per editor, no shared QPDF between editors; what crosses between editors is a `Source`.
- **Page reads** run the shared pipeline (D-N1) on the live QPDF under the lock and finalize before the lock is released (§8). No per-page cache.
- **Handles** carry a generation; a stale one fails with `stale_handle`. Every page-taking call checks owner and generation in the locked native call; calls that create pages return the new handle from that call. Today `render_page` and `ANY_GENERATION` bypass the check (`docling_editor.h:57-60,1138-1147`); both go.
- **Atomic edits.** A failed edit changes nothing: the whole request is validated before the first mutation.
- **The seven compat-only behaviours (F, FC6) are parameters of this contract**, so no adapter needs private API:
  1. `open(…, strict)` — strict structural validation (`validate_strict`, `edit_bindings.h:226`);
  2. `append(…, outline_item)` — appended pages under a new parent bookmark;
  3. `overlay_page(…, crop, expand)` — clip to the source CropBox, expand the MediaBox;
  4. `remove_page(…, detach_references)`;
  5. `add_annotation(…)` returns the created annotation;
  6. `preserve_page_labels` option (today a `pdf_writer` constructor flag, `pdf_writer.h:102-104`);
  7. `open(…, read_only)` — editing calls fail with `invalid_edit` (today a separate native class, `pdf_reader.h`).
- Native `unsupported` already exists for edits (`form_ops.h:478`, A §6); it joins the shared category list.

### 7.2 Semantics that move native (U1)

Today these live only in Python (rev 2 C16, plus TOC layout and XMP found by F and A-Q6). A Rust or C++ user needs them, so each becomes native in the editor slices (Step 4f):

| Semantics | Today | Native contract |
|---|---|---|
| Password candidates and output encoding | `_pdf_password.py` (SASLprep + NFKC; legacy revisions Latin-1 with UTF-8 fallback, `:50-53`) | Native; SASLprep tables per O6 |
| Values for annotations and viewer settings | `_pdf_syntax` builds PDF-syntax strings (`_pdf_document.py:116-220`) | Typed values or versioned JSON specs with a published JSON Schema (rev 2 D-N5); no caller-built PDF syntax |
| Safe file replacement (mode, ownership, ACL, symlink, fsync, rename) | `_pdf_output.py` | `write_to_path`, implemented once |
| TOC page layout | `_add_table_of_contents` (`_pdf_document.py:1388-1474`) | Native |
| XMP encoding detection | `_decode_xmp`, `_set_xmp_metadata` (`:178-203,1172-1180`) | Native |
| Image import | Pillow (`_pdf_images.py`) | Native accepts JPEG/JPX pass-through and raw pixel buffers; PNG/TIFF/GIF decoding, EXIF orientation, multi-frame stay binding conveniences |

### 7.3 pypdf compat module (Python only, the sole 0-based exception)

`docling_pdf.compat.pypdf` keeps `PdfReader` and `PdfWriter` as a **frozen pypdf 6.21.1 subset**, pure Python over the public `PdfEditor` (≈900 lines today: `pdf_reader.py`, `pdf_writer.py`, `_pdf_compat.py` and the pypdf-shaped page classes in `_pdf_document.py:392-703`). It translates indices and arguments, holds no PDF semantics and uses no private API. pypdf stays a dev-only dependency; the signature-parity test (`test_unit_pdf_compat.py:62-104`) stays; the pin moves only on user demand. No other language gets a pypdf shim. The native `pdf_reader.h`/`pdf_writer.h` facades and the three-class binding template (`edit_bindings.h:1000-1031`) disappear with the pybind11 module.

---

## 8. Page finalization and closure audit

One boundary for both page sources (rev 2 §6, kept):

```text
page source (isolated one-page document | live editor document under its lock)
  -> decode -> derive word/line cells -> optional eager render (worker RenderContext)
  -> move post-decode state into Page storage            <- finalization
  -> destroy decoder, resources, QPDF handles, one-page QPDF and buffer
  -> publish Page (enqueue | return, then release the lock)
```

Page storage reuses the page-item and render-instruction containers. It must not hold page shapes and render geometry as independent full copies (rev 2 C7; today `pdf_decoder<PAGE>` holds `page_cells`, `char_cells`, `cells`, `word_cells`, `line_cells`, `page_shapes`, `shapes`, `page_images`, `images` and `instructions`, A C7); O5 decides how.

**Closure audit** (gate on Steps 3a and 4c): (1) every retained buffer is heap-owned and detached from QPDF — still to certify: `page_image` stream buffers, soft masks, palettes, `tint_colorspace`, the bitmap redecoder's captures, Type3 programs, patterns, shadings, `marked_content_artifact`; (2) nothing a finished `Page` reads is parser-, editor- or `thread_local`-scoped — including the two caches rev 2 missed: the process-wide mutable `freetype_font_cache::default_cache()` (`freetype_font_cache.h:67-72,209`) and the `thread_local` CMYK memo (`blend2d_renderer.h:1656-1672`) (A C8); (3) no lazy QPDF access from `render`, `text`, tables or queries; (4) worker containment (D-R7); (5) proof under ASan/UBSan: decode → finalize → destroy everything else → render and query; for the editor path, decode → finalize → edit the same page → results equal those taken before the edit.

---

## 9. Binding boundary

### 9.1 C ABI handle families

```text
lib        abi_version / set_log_level / set_log_callback / page_count(source)
error      category / message / page_number / release
source     from_file / from_bytes / retain / release
parser     create / load / document_info / unload / retain / release
run        create(parser, requests) / total / next / cancel_document / cancel / release
page       number / geometry / is_renderable / table(kind) / column(table, field) / row_count /
           encoded_images / render / render_with_context / text / intersects / shape_lines /
           connected_bounds / timings / diagnostics / retain / release
image      info / pixels / retain / release          encoded_image  info / bytes / retain / release
render_ctx create / release                          doc_info       section accessors / tables / retain / release
editor     open / create_empty / page / page_handle / <edit operations> / info / source /
           write_to_buffer / write_to_sink / write_to_path / retain / release
```

Column and table descriptors are plain fixed-width structs filled by the call; the owner is the page (or `DocumentInfo`) handle, under §3 rule 2. Editor mutation specs that are large and still evolving cross as versioned JSON validated against a published schema at the ABI (D-N5); the SDK and bindings expose typed builders, never raw JSON, as their input shape (B I18).

The **plain-C consumer test** (`tests/c/`) compiles the installed header with a C compiler (not C++), links the shared library and runs the vertical-slice conformance fixture; it is the guard that the boundary stays C (M1, M3c). It is in CI from Step 3b.

### 9.2 C++ SDK

Header-only over `docling_pdf.h`: RAII classes with the §4 names, exceptions mapped from categories, owning view types (a column view holds a `Page` reference), iterators over `Run`. No STL type or exception crosses the shared library boundary; the SDK may use them internally.

### 9.3 Python (nanobind)

`docling_pdf._native` binds the SDK classes 1:1; `docling_pdf/__init__.py` re-exports them. Columns are `nb::ndarray` objects with an explicit owner capsule that retains the page (nanobind copies when no owner is set, D §3.4); read-only. `Image` exposes the buffer protocol; `to_pil()` is a convenience. Context managers call `close()` (§3 rule 2). `copy`/`deepcopy` return `self` (immutable). Stubs come from `nanobind.stubgen` on a native Linux job and ship with `py.typed`. No pydantic integration in docling-pdf (L3). No free-threaded wheels in v1 (L10); the GIL is released around native work. Python-only conveniences: Pillow conversions and image-import decoding, and the pypdf compat module.

### 9.4 Rust

`docling-pdf-sys` (bindgen) and the safe `docling-pdf` crate: `Clone` = retain, `Drop` = release, slices borrowed from a retained owner, `Iterator<Item = Result<Page, Error>>`, `PdfEditor`. `Page: Send` once storage is immutable; no `Sync` claim before same-page concurrency is certified. Starts at Step 4a and joins every later slice's conformance run.

---

## 10. Page-number inventory and migration (U8, R7)

| Surface today | Base today | Evidence | Target |
|---|---|---|---|
| Threaded result `page_number` | native 0-based, Python `+1` | `pdf_parser.py:1483` | `Page::number()` 1-based, converted in the C ABI |
| End-of-stream result | native `-1`, Python `0` | `docling_threaded_base.h:860-866`; `pdf_parser.py:2062,2072` | typed `DONE` state |
| Load selection `page_numbers` / `page_range` | 1-based (inclusive range) | `pdf_parser.py:1922-1925` | unchanged |
| Raw decoder `get_page_number` | 0-based | `app/pybind_parse.cpp:621-622` | removed with the binding (Step 5b) |
| Legacy `PdfDocument.unload_pages(range)` | half-open range | `pdf_parser.py:1104-1106` | removed (Step 1b) |
| Native editor page arguments | 0-based | `docling_editor.h:57` | 1-based at the C ABI |
| Native `render_page` | 1-based, no generation | `docling_editor.h:1138-1147` | replaced by `page(n).render()` |
| Python `PdfEditor` page arguments | 1-based via `_page_no_index` | `pdf_editor.py:209-230` | native 1-based; wrapper conversion deleted |
| Insertion positions | Python `before_page_no` 1-based, native index 0-based | `pdf_editor.py:423-448` | 1-based `before`; `page_count + 1` appends |
| Editor destinations (outline, links, named, open) | 0-based `page` | `src/edit/object_json.h:140-147`; converted by `_one_based_target`, `pdf_editor.py:67-77` | 1-based in `DocumentInfo` and specs |
| Form widget page lists | 0-based | `src/edit/form_ops.h:330-337`; converted at `pdf_editor.py:287` | 1-based |
| Page-label ranges `set_page_label(from, to, …)` | native 0-based | `docling_editor.h:247`; `pdf_editor.py:583-584` | 1-based |
| `page_labels` | `list[str]` by 0-based position | `_pdf_document.py:888-892` | `DocumentInfo.page_label(n)` by page number |
| Parser outline / structure `page_no` | 1-based | `src/parse/qpdf/outline.h:70-84`; `structure.h:28` | unchanged (merge must not add 1 twice) |
| Errors naming a page | mixed | — | 1-based `page_number` in `dpdf_error` |
| pypdf compat (`pages[0]`, negative indices, slices, `insert_page(index)`) | 0-based | `_pdf_document.py:660-703` | 0-based (sole exception), translated at the compat boundary |

Each row's conversion lands in the slice that exposes the surface (Step 4). Conformance fixture: first page, last page, non-contiguous selection, insert at the end, destination round-trip, widget page list, compat `pages[0]` and `pages[-1]` against `PdfEditor.page(1)` and `page(n)`.

---

## 11. Docling and docling-core (U2, L3, R1)

- **docling-pdf's obligation:** public, documented, cheap accessors (tables, per-row views, `shapes()`, render, encoded images, `DocumentInfo`); no docling-core import anywhere in the repo, tests included, by the end of Step 5a.
- **Docling-side transitional adapter (L10 Q9, R1).** Docling may fill real docling-core objects from docling-pdf tables while native consumption is not ready. It is **labelled transitional and does not satisfy U2.** A faithful adapter must keep per-instance mutable defaults (today `rgba_default.model_copy()` per cell, `pdf_parser.py:587-597`); C's 1.2 µs/cell figure is a simplified construction benchmark with a shared `rgba`, not a measured full-fidelity adapter (R8). The adapter is Docling's code.
- **U2 milestone (owned by Docling/docling-core, tracked in the ledger, not a docling-pdf step gate):** Docling consumes docling-pdf pages without whole-page pydantic reconstruction. Report C's route: docling-core structural protocols plus lazy native views, with Docling changes at its `isinstance(…, PdfTextCell)` sites, `Cluster.cells` typing, mutation sites and the deep copy in `get_cells_in_bbox`. Docling owns the test checklist.
- **Docling migration notes** (for the Docling PR, from A and E): `get_page_shapes` → `Page::shapes()`; `has_tasks`/`get_task` drain in `unload()` → drop or cancel the `Run`; `release_native_memory_every_n_pages` (a Docling CLI option) and `DecodeConfig(enforce_same_font=…)` disappear; `ContentConfig`/`ContentLevel` disappear (content is always held, access is lazy); the `PdfTableOfContents` re-export disappears; the DrawingML rasterizer uses `Parser` plus `render`.

---

## 12. Legacy removal (U3, L4, R2, R3, R5, L10 Q8)

### 12.1 Step 1a — REMOVE-NOW and CLI apps

From E §2–3, corrected by R3 and FC5: the NAIVE renderer (`src/render/naive_renderer.h`, the `NAIVE` enumerator, the include in `src/render.h`) goes **in the same commit as `render.exe`**, because `app/render.cpp:631` instantiates `pdflib::renderer<pdflib::NAIVE>`. Also: `app/{parse,render,analyse,parse_fonts,page_images}.cpp` and their CMake lines (`CMakeLists.txt:182-187`); `plib::parser` (`src/parse/parser.h`, included from `src/parse.h:145`); `bitmap_exporter.h` (only render/analyse include it); the `parse` STATIC library built from `app/parse.cpp`, which contains `main()` (`CMakeLists.txt:221`), replaced by an INTERFACE target `docling_pdf_core`; `<cxxopts.hpp>` moves from `src/parse.h:29` into `app/run_scaling.cpp`; E A2, A3, A5–A13 (legacy overloads, dead CMake files, RHEL no-op job, duplicate PDFs, orphan publications, stale `tests/tools` references, `prune tests/data` in `MANIFEST.in`); `get_thread_safe_page_buffer`; `USE_SYSTEM_DEPS`, `qpdf_compat.h` and `build_rhel.sh` (E D4); `scripts/export_dclx.py` (E D5); `.plans/planned/` (E D3). `run_scaling.exe` stays: it is the published native benchmark driver.

### 12.2 Step 1b — non-threaded facade

Delete `DoclingPdfParser`, `PdfDocument` (`pdf_parser.py:979-1433`), the native `pdf_parser` binding (`app/pybind_parse.cpp:776-1072`), `src/pybind/docling_parser.h`, and the random-access decoder cache in `pdf_decoder<DOCUMENT>` with its `do_thread_safe = false` branch and duplicated `get_meta_xml`/ `get_table_of_contents` (E B4; callers: three C++ probes, ported to `make_thread_safe_page_decoder`). Before that:

- **Groundtruth (R2).** Port the writer in `tests/test_regression_parse.py:594-677` to the threaded parser. **Existing truth is not regenerated**; the pinned dataset and hashes stay. `tests/test_regression_threaded_parse.py:197-210` already compares threaded output to the same truth and is the parity gate. docling-core remains a **test-only** dependency until Step 5a. Annotations/TOC truth has no in-repo writer (R2 corrects E §1.3).
- Port the 36 test files, starting with `tests/pdf_builder.py::parse_page` (16 users); delete the facade's own lifecycle tests (E §4.1). Port or drop the single-threaded arms of the benchmark scripts.
- Static page count and log level move to module-level functions (they are the only reasons three tests and two scripts construct `pdf_parser`, E §4.1).
- **Keep** `has_tasks`/`get_task`: `iterate_results` uses them (`pdf_parser.py:2059-2063`) and so does Docling. They go in Step 4a, when the `Run` iterator replaces them (R5).
- `docling_parse/visualize.py` and `docs/visualisations/` are deleted (it builds docling-core `SegmentedPdfPage` images; E D6).

### 12.3 Later removals

| Item | Goes in | Replacement |
|---|---|---|
| `has_tasks`/`get_task`, the `_threaded_pdf_parser`/`_threaded_pdf_renderer` split, `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe` | 4a | `Run`, per-request options |
| `setlocale` in `__init__.py` | 2d, after the native gate | §13.3 |
| Python import in `docling_resources.h:40` | 2b | library-relative assets (D-N14) |
| pybind11 module, raw `PdfPageDecoder` and getter bindings, `_to_*_from_decoder`, `segmented_page_from_decoder`, `ContentLevel`/`ContentConfig`, pydantic models, deprecated `decode_config` fields (`config.h:40-47`), `pybind11_json.h`, `pdf_reader.h`/`pdf_writer.h` | 5b | the nanobind API |
| `docling-core`, `pydantic`, `pybind11` dependencies | 5a (tests), 5b (runtime, build) | — |
| Duplicate outline readers | 4d | one `DocumentInfo` reader |

### 12.4 Retained capabilities

| Current | Successor |
|---|---|
| `scheduled_page_count`, `all_scheduled_work_completed()` | `Run::total()`, `Run` state |
| `page_count(doc_key)`, static page count | `Parser` load result; `dpdf_page_count(Source)` |
| `cancel(doc_key)`, `unload`, `unload_all` | `Run::cancel(doc)`, `Parser::unload`, convenience `unload_all` |
| `set_loglevel` / `loglevel` arguments | `dpdf_set_log_level` and log callback (D-R4) |
| `get_annotations`, `get_meta`, `get_table_of_contents`, `get_structure` | `DocumentInfo` |
| `get_marked_content`, `get_page_marked_content` | per-cell marked-content columns joined with `DocumentInfo.structure` |
| `PageParseResult.get_page()` (→ `SegmentedPdfPage`) | `Page` tables |
| `_require_page_decoder().get_page_shapes()` (Docling, private) | `Page::shapes()` |
| `has_image()`, `get_image(scale / canvas_size / cropbox)` | `is_renderable()`, `render(RenderConfig{scale \| canvas, crop})` |
| `get_timings()`, `get_decoder_timings()` | `Page::timings()` |
| `take_load_error()` | typed error at load |
| `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes` | `intersects`, `shape_lines`, `connected_shape_bounds` |
| `PdfEditor.extract_text(mode)`, `render_page`, `get_page`, page images | `page(n).text(mode)`, `page(n).render(cfg)`, `page_handle(n)` / `page(n)`, `encoded_images()` |
| `get_source()` / `pdf_source` | `PdfEditor::source()` |
| `_export_render_instructions_json`, `_export_bitmap_artifacts` | internal debug tooling (the render regression uses them) |

---

## 13. Platform, build and packaging

### 13.1 Build

The engine stays header-only behind `docling_pdf_core`; `docling_pdf` (shared) exports only `dpdf_*`. Python is an optional CMake component: configuring the core, the C ABI and the C++ tests must not find Python (today `find_package(pybind11 CONFIG REQUIRED)` is unconditional, `CMakeLists.txt:285`, and `threaded_cancellation` links `pybind11::embed`, `:304-305`). `local_build.py` stops building every target through `--target=install` (`:131`). Python floor 3.11 (`pyproject.toml:31` says `>=3.10` today); one setuptools package declaration instead of two (`setup.py:16` and `pyproject.toml`).

### 13.2 Distribution

| Consumer | Artifact |
|---|---|
| C / C++ | header(s), `docling_pdf` shared library, CMake package `DoclingPdf` |
| Python | nanobind wheels for CPython ≥ 3.11 bundling the shared library and assets; wheel mode per O3; **no free-threaded wheels in v1** (L10) |
| Rust | crate that builds vendored source by default or links a compatible installed library; never downloads binaries |
| Java | not in v1 |

- **Windows amd64: MSVC with the `/MD` runtime** (L10 Q12), like win_arm64 today (`wheels.yml:322`, `/MD` enforced at `CMakeLists.txt:84-86`). This replaces MinGW-w64 and the three copied runtime DLLs (`wheels.yml:258-311`) and is required by nanobind split mode (D §3.1). Decided before the first nanobind slice (Step 2e).
- **Assets (D-N14).** 23 MB located relative to the loaded library (`dladdr` / `GetModuleHandleExW`, UTF-8 and wide paths as fixed in #468), overridable by API or `DOCLING_PDF_RESOURCES`.
- **System fonts.** Pin or record the fallback set used by conformance renders.
- Bundled third-party symbols (QPDF, Blend2D, FreeType, lcms2, libjpeg, OpenJPEG, JBIG2, zlib) stay hidden.

### 13.3 Locale (D-N11 widened per A and FC7)

Today `docling_parse/__init__.py:26-31` switches `LC_NUMERIC` to `"C"` when the decimal point is not `.`. Locale- sensitive parsing at HEAD includes 12 raw `getNumericValue()` sites in the core and 5 calls in `src/edit`, raw `std::stod` in `pdf_function.h:734` and `base_font.h:422-425`, and QPDF helpers that parse reals through `atof` (e.g. `getArrayAsRectangle`, `page_ops.h:206`). Order: (1) route our own calls through the locale-safe wrapper (`utils/numeric.h`), keeping full-token validation in the Type-4 parser; (2) evaluate a per-thread C locale (`uselocale`/`newlocale` on POSIX, `_configthreadlocale` plus `setlocale` on Windows) at worker entry and at the C++/C ABI entry, which also covers QPDF-internal `atof`; (3) gate: a comma-decimal `LC_NUMERIC` conformance test from a **non-Python** host passes and asserts the process locale is unchanged; (4) only then delete the Python `setlocale`.

---

## 14. Sequence

Serial, on `main`, one reviewable commit series per step, at most two subagents, and a recorded independent review before the next step starts (U6, U7). Order per M1. Every step's evidence includes the build of every remaining target, `uv run pytest tests/test_unit_*.py`, and the regression suites the step touches; native steps add the relevant sanitizer job.

**1a — Dead code and CLI apps.** *Goal:* remove what no decision depends on. *Scope:* §12.1. *Exit:* all remaining targets build; unit tests green; `git grep` finds none of the removed symbols. *Verify:* build log, test log, grep.

**1b — Non-threaded facade.** *Goal:* U3/L4. *Scope:* §12.2. *Exit:* threaded regression green against unchanged truth; groundtruth writer runs on the threaded parser; no facade symbol left; `has_tasks`/`get_task` still work. *Verify:* `test_regression_threaded_parse.py`, `test_regression_parse.py` (ported) on the pinned dataset; dataset hashes unchanged.

**2a — Rename to docling-pdf.** *Goal:* U5 on the smaller tree. *Scope:* §2 names for package, import, CMake project/options, resource lookup, error strings; both setuptools declarations reduced to one; `MANIFEST.in`; lockfile; CI guards naming `docling-project/docling-parse` (`ci.yml:25-37`); `docling_parse/pdf_parsers*.so` in `checks.yml` and `regression.yml`; publishing URL (`wheels.yml:384`); Python 3.10 out of classifiers and matrices; `PdfReader`/ `PdfWriter` move to `docling_pdf.compat.pypdf`; README. *Exit (M2a, not M2b):* wheel builds, imports from a clean environment outside the source tree, assets found, CI green; `docling_parse` survives only in changelog/attribution.

**2b — Python-free core target.** *Goal:* D-N10. *Scope:* move `docling_threaded_*`, `docling_editor` and native helpers out of `src/pybind/`; byte input as a span with one copy; GIL handling moves to the binding; native asset lookup (D-N14); pybind11 optional; `threaded_cancellation` without `pybind11::embed`. *Exit:* core and C++ tests configure, build and pass on a machine where CMake finds no Python.

**2c — Worker containment.** *Goal:* D-R7. *Scope:* catch-all around the whole worker entry, including per-worker cache construction and `publish_result`; a terminal fatal state. *Exit:* a C++ test injecting a throw outside a page reaches the fatal state and never calls `std::terminate`.

**2d — Locale.** *Goal:* §13.3. *Exit:* the non-Python comma-locale test passes; then the `setlocale` call is deleted in the same series.

**2e — Windows amd64 on MSVC `/MD`.** *Goal:* L10 Q12. *Scope:* `wheels.yml`, `local_build.py`; drop the MinGW DLL copies. *Exit:* win_amd64 wheel installs and passes unit tests in CI; no MinGW runtime DLL in the wheel.

**3a — Baseline and Page finalization (parser path).** *Goal:* immutable `Page` storage for one representative page (text, shapes, one reduced JPEG, clipping, embedded and Type3 fonts, marked content, a widget). *Scope:* refresh the 7.28.0 baseline (stage shares, native peak RSS, retained memory per page, Python replay; record hashes, flags, dataset revision, queue bound) and fix the §15.2 thresholds; then the finalization pipeline for workers and the closure audit items it reaches; decide O5. *Exit:* ASan/UBSan finalization proof (§8 item 5) for the slice page; results equal today's on the regression corpus.

**3b — C ABI slice, C++ SDK, plain-C test.** *Goal:* prove the boundary. *Scope:* `lib`, `error`, `source`, `parser`, `run`, `page` (tables for cells and shapes, `render`, `intersects`), `image`; header-only SDK over it; `docs/api/spec.md` for this surface; `tests/c/` consumer; `tests/conformance/` fixture. Unfrozen. *Exit:* the C test compiles as C and passes; explicit-release-then-view-use passes under ASan; conformance passes through C and C++.

**3c — nanobind slice.** *Goal:* U4 and U2 on the slice. *Scope:* `docling_pdf._native` binding the 3b SDK classes; columns with owner capsules; `close()`; GIL release; O3 decided by building split and linked wheels. *Exit:* Python conformance passes; `a = page.cells(WORD).x0; page.close(); a.sum()` is valid under ASan; the boundary benchmark (per-cell view and column access, D §3.6) is recorded against the 3a baseline.

**4a — Parser slice and Rust start.** *Scope:* full `PageRequest`/`Run` contract (per-request options, cancel, fatal, unload, `page_count(Source)`, logging); Python `Parser` replaces `DoclingThreadedPdfParser` iteration; `has_tasks`/`get_task` and §12.3's 4a items removed; `docling-pdf-sys` and `docling-pdf` crates over the 3b–4a surface with a Rust conformance job. *Exit:* cancel/destroy with empty and full queues under TSan; conformance in C, C++, Python, Rust.

**4b — Page content and queries.** *Scope:* every table and field of §4, `shapes()`, `text(mode)` against the landed layout algorithm, `shape_lines`, `connected_shape_bounds`; decide O1; page-number rows of §10 that belong to pages. *Exit:* conformance on the regression corpus in all four languages.

**4c — Render, RenderContext, images.** *Scope:* render closure, eager render, native crop, reduced-resolution contract, `RenderContext` with the cache ownership fixes of §8 item 2, `Image`, `EncodedImage` (including how filter-only encodings such as RunLength, Flate and CCITT are reported, A §5). *Exit:* closure audit complete; a finer render after an eager coarse render equals a render decoded at the finer target; render regression green.

**4d — DocumentInfo.** *Scope:* the union model, one outline reader, destination and label rows of §10, parser and editor readers behind one implementation. *Exit:* `get_annotations`/editor-read equivalence on the corpus.

**4e — PdfEditor core.** *Scope:* editor handle family over the existing `docling_editor`: open/create, handles, `page(n)` with editor-path finalization, page edits, append/overlay/remove with F1–F7, forms, outline, annotations, attachments, scripts, encryption options, write to buffer and sink, `source()`. Python `PdfEditor` rebased on the SDK. *Exit:* the mutation test of §8; failed-edit-changes-nothing byte comparison; F1–F7 tests ported from `test_unit_pdf_compat.py:200,219,339,353` to the editor layer; existing editor tests green.

**4f — Editor native semantics.** *Scope:* §7.2; decide O6/O7; JSON Schemas for remaining specs; `write_to_path`. Then rebase `docling_pdf.compat.pypdf` onto the public `PdfEditor` (M3f: editor-layer coverage first, pypdf parity second). *Exit:* encrypted round-trip per security revision; compat parity tests green; no private API used by the compat module.

**5a — docling-pdf-owned groundtruth.** *Goal:* drop the test-only docling-core dependency. *Scope:* a JSON format written from the public API and a comparator owned by docling-pdf; **mechanical** conversion of the existing truth, proven equivalent with the old comparator; accepted known differences recorded as reviewed exceptions. *Exit:* no `docling_core` import in the repository; regression green on converted truth.

**5b — Remove the old Python path.** *Scope:* §12.3 5b items. *Exit:* `pyproject.toml` has no `docling-core`, `pydantic` or `pybind11`; full suite green.

**5c — Release.** *Scope:* artifact checklist deferred from rename (M2b): clean sdist → wheel, binary repair, library-relative search paths, exported-symbol checks, an installed C/C++ consumer through `DoclingPdf::` targets, Rust against installed and vendored builds; performance gates of §15.2. *Exit:* reproducible artifacts on the declared matrix (manylinux x86_64/aarch64, macOS arm64, win_amd64, win_arm64); gates met.

---

## 15. Verification gates (cross-cutting)

### 15.1 Conformance and safety

One fixture set in `tests/conformance/`, run through C, C++, Python and (from 4a) Rust, comparing values with explicit numeric tolerances: 1-based identity and §10 rows; completion order and `Run::total()`; geometry and crop; absent versus empty and `missing_content`; typed load, page and fatal errors; stale and foreign handles; failed-edit atomicity; `PdfEditor.page(n)` equals the `Parser` page for an unedited document; the locale gate. Native safety: ASan/UBSan for core, C ABI and editor; TSan for queues, cancel, `RenderContext` sharing and the editor lock; every row of §12.4 has a test.

### 15.2 Performance

Thresholds (proposed; confirmed against the Step 3a baseline before any architectural comparison, M4a): on bo767 at 12 threads, the Python path that reads what Docling reads (word and line cells, shapes, an eager render) reaches
**≥ 85% of native throughput**, and its peak RSS is **≤ 50% of today's replay** at the same queue bound and retention pattern; live retained storage is measured alongside RSS because allocators keep freed blocks. Nothing is called zero-copy without naming the allocation and owner.

---

## 16. Open questions and deferred items

### Open

| # | Question | Decided in |
|---|---|---|
| O1 | Decode-time `keep_shapes` opt-out (post-#459 synthetic: −91% RSS, −31% time with shapes off, A §6; corpus share unknown) | 3a measurement → 4b |
| O3 | Wheel mode: nanobind split (one wheel per platform; backend 1.0.0 is three months old) or linked per-version, with linked as fallback | 3c |
| O5 | How shapes and render instructions share storage | 3a |
| O6 | SASLprep: vendored NFKC/stringprep tables or bytes-only passwords outside Python | 4f |
| O7 | Which editor specs graduate from JSON to typed ABI functions | 4f |
| O8 | Strided columns over today's cells versus contiguous columns and a text arena (L9 leaves it to measurement) | 3b–3c |
| O9 | Column array type in Python: `nb::array_api` (no numpy dependency) or `nb::numpy` | 3c |
| O10 | Pillow as an optional extra (`docling-pdf[pil]`) once `Image` is a buffer | 4c |
| O11 | Which upstream governance workflows the fork keeps (`cd.yml`, `release.yml`, `mergify.yml`, `dco-advisor.yml`), and the 146 MB of quality-benchmark PNGs | 2a |

### Deferred (not in v1)

- `PageData`/FlatBuffers persistence, `Page::from_data()`, render-restore, and persistence trust-boundary tests (L10 Q10).
- Free-threaded wheels (L10 Q11).
- Java and WebAssembly bindings.
- Cooperative in-flight cancellation, timeouts, per-page memory budgets, dynamic retry submission, multiple consumers per run, borrowed zero-copy input, a multi-reader `PdfEditor`.
- Editor features PR #467 lists as missing (incremental writing, signing, content removal, deduplication, recompression, article threads); a public render-instruction debug format.

---

## Appendix A. Traceability (rev 2 → rev 3)

| # | Change | Source |
|---|---|---|
| T1 | Product renamed docling-pdf; full name table; rename is Step 2a | U5; B §1 U5; validation M2a |
| T2 | C ABI in v1 as the single stable boundary; SDK over the C ABI; Python binds SDK classes; Rust/others on the C ABI (rev 2 D-K8 "C header source of truth" generalized; rev 2 "small RAII wrapper" becomes the public SDK) | L6, L7 (L2 superseded); D §2.1 P2, §4 |
| T3 | One API spec file plus one conformance fixture set; allowed idioms listed | U1; review §3; validation M3a |
| T4 | Canonical content = native owned storage with column descriptors; rev 2 "content crosses as a lazy view over `PageData`" removed; D's canonical FlatBuffer not adopted | L9 (L10 Q7); R6, A-CF; B I1 |
| T5 | `PageData`, `page.fbs`, `document.fbs`, `Page::data()`/`from_data()` (rev 2 D-K3, D-K6, §8, O2) deferred out of v1 | L10 Q10; validation D-PD |
| T6 | `DocumentInfo` crosses by typed accessors and table descriptors instead of `document.fbs` | consequence of T4/T5 (host judgment, see summary) |
| T7 | Ref-counted handles; views retain their owner; `close()` drops only the wrapper's reference | R4; D §3.4 |
| T8 | ABI evolution reduced to one rule; plain-C consumer test from Step 3b | M3b, M3c, M1 |
| T9 | `Document` renamed `PdfEditor` in every language; no second editor API (rev 2 D-R2, §5) | L5, L10 Q6; F §5 |
| T10 | F1–F7 written into the editor contract as parameters | L5; F §3.1, §6; FC6 |
| T11 | pypdf shims become `docling_pdf.compat.pypdf`, frozen 6.21.1, the sole 0-based exception (rev 2 D-N3 narrowed) | L10 Q5 (amends U8); A-Q5; F §5 |
| T12 | Editor C ABI moved from rev 2 Phase 7 into the capability slices (rev 2 D-N4 superseded); no private nanobind bypass | M1 unit 5; R5 |
| T13 | TOC layout and XMP decoding added to the native-semantics list; legacy password encoding corrected to Latin-1 with UTF-8 fallback; native `unsupported` already exists | A-Q6, M3f; A §6, C16 nuance |
| T14 | Page-number inventory with migration; typed end state replaces the `-1`/`0` sentinel; rev 2 §5 "one-based like the PR's `PdfEditor`" corrected (native is 0-based) | U8, L8, R7; A §6 |
| T15 | docling-pdf drops docling-core in library and tests; rev 2 "pydantic views" (§8 `document.fbs`, §7 Python) removed | U2, L3; B I3 |
| T16 | Docling-side adapter labelled transitional, non-U2; U2 milestone owned by Docling; adapter fidelity caveat | R1, R8, L10 Q9; C §4–5 |
| T17 | Public `Page::shapes()` replaces Docling's private `get_page_shapes`; Docling migration notes | A C18, E §1.2, FC2 |
| T18 | Legacy removal moved from rev 2 Phase 6 to Steps 1a/1b; REMOVE-NOW set with render.exe and NAIVE together; CLI apps except `run_scaling` removed (rev 2 §9 "apps independent" replaced) | U3, L4, L10 Q8; E §2–3; R3; validation §3.4 |
| T19 | Facade removal removes `plib::parser` and the `parse` library with `main()`; keeps `has_tasks`/`get_task` until 4a | R5; E §1.5–1.6 |
| T20 | Groundtruth writer ported to the threaded path, truth not regenerated; docling-core test-only until 5a; later mechanical conversion | R2; L4 as amended; E §1.3 corrected |
| T21 | Rev 2 phases 0–8 replaced by Steps 1a–5c in M1's serial order; B's S1–S17 superseded | M1, R5, U6, U7 |
| T22 | Rust starts in Step 4a and joins every later slice; no Rust smoke client in the first slice | U9; M1 trim |
| T23 | Windows amd64 on MSVC `/MD`, decided before nanobind (rev 2 O4, D-N12 closed) | L10 Q12; D §3.1; NB1/NB4 rejected |
| T24 | No free-threaded wheels in v1 (rev 2 §7 "separate decision" closed) | L10 Q11; M4c |
| T25 | Locale migration widened to `std::stod` and QPDF helpers; per-thread C locale evaluated; non-Python gate before removal | A C12, FC7; rev 2 D-N11 |
| T26 | Closure audit adds the mutable FreeType system-font cache and the `thread_local` CMYK memo | A C8 |
| T27 | Cell fields from #488/#490 and `space_width` required; `text(LAYOUT)` targets the landed algorithm | A §5; review §3 |
| T28 | Python floor 3.11 implemented at rename; duplicate setuptools declaration removed | D-N15; B I13; validation M2a |
| T29 | Performance gates get numeric thresholds after a fresh 7.28.0 baseline; C5 shares re-measured | M4a; A C5/C6 |
| T30 | Artifact matrix moved to the release step | M2b (deferred) |
| T31 | Input copied once instead of twice | D A11 |
| T32 | Stale rev 2 facts corrected: `.plans/active/*` now `.plans/completed/*`; C18 (no Docling user of the facade); `page_info` does not decode; arm64 generator is VS 18 2026; replay RSS in MiB | A §1, §4 |
| T33 | Removed as superseded: rev 2 §0 change log and decision record text (kept by reference), §14 rev 1 cross-reference, Phase 1 "keep `PageParseResult` working through pybind11" | B I7; L4 |
| T34 | Not adopted: MinGW/custom nanobind backend, full artifact matrix at rename, ABI struct versioning, persistence trust-boundary tests, free-threading test matrix | validation NB1/NB4, M2b, M3b, M3e, M4c |
