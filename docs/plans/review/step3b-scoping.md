# Step 3b scoping: C ABI slice, header-only C++ SDK, plain-C consumer test

Read-only investigation at `7f6b40c` (branch `main`, tree clean). Inputs: `LEDGER.md` (L6, L7, L9, L24, L29, L32, L35, L40, L42, L44–L51, the 3a step-log row, the Post-v1 backlog), plan §3, §4, §5, §6, §9.1, §9.2, §10, §13.1, §13.2, §14 ("3b", the migration rule, "4a"–"4c"), §15.1, §16 O8, `review/step3a2-implementation-report.md` and `review/step3a3-implementation-report.md`, and the code in `src/engine/`, `src/parse/pdf_decoders/page_storage.h`, `src/resources.h`, `src/parse/pdf_resources/page_font.h`, `CMakeLists.txt`, `.github/workflows/checks.yml`, `.pre-commit-config.yaml` and `tests/cpp/`. Nothing was built, run or downloaded. The only commands that ran were `grep`, `sed`, `ls`, `wc` and `git ls-files`, plus a read of the fetched loguru source in `build/_deps/`. All line references are to `7f6b40c`.

**Short version.** 3b fits in **two serial sub-steps**, reviewed together. 3b.1 builds the C ABI, the shared library and the plain-C test. 3b.2 builds the C++ SDK, the C++ conformance runner and the sanitizer proofs. The slice needs no new engine machinery. It needs five small engine changes:

- the engine constructor must stop writing the global log level (plan §3 rule 5);
- a load overload that shares the `Source` buffer, so input is copied once (§6);
- the font-table mutex (L29);
- a check that makes the asset setter fail once the assets are loaded (L24);
- argument validation at the boundary (`max_pending_results = 0` hangs the engine).

There are **two genuine user decisions**: whether 3b uses the Windows VM (recommended: no, the VM comes first in 3c), and whether the log callback moves to 4a (recommended: yes; plan §14 already lists "logging" in 4a's scope).

The main technical constraint: the core is header-only, but it has **non-inline definitions in headers** (`page_font.h:341`, `page_storage.h:328`). So the C ABI must be **one translation unit**, as `app/pybind_parse.cpp` and `app/run_scaling.cpp` already are.

---

## 1. Slice surface

### 1.1 Conventions (all functions)

- **Header** `include/docling_pdf.h` (plan §2), plain C99, `extern "C"` guard, `DPDF_API` visibility/`dllexport` macro, `#define DPDF_ABI_VERSION 0` (0 = unfrozen; the SDK requires exact equality with `dpdf_abi_version()`).
- **Status.** `typedef int32_t dpdf_status;` with fixed enumerators; the enum type itself never crosses (its C size is implementation-defined). All of plan §3 rule 3's categories are reserved now, so the numbering never moves: `DPDF_OK 0`; load `DPDF_ERR_PASSWORD 1, _DAMAGED 2, _UNSUPPORTED 3, _IO 4, _UNKNOWN 5` (from `src/parse/qpdf/load_error.h:16-20`); edit `_INVALID_EDIT 10, _STALE_HANDLE 11, _WRITE 12` (reserved for 4e, `src/edit/edit_error.h:17-19`); general `_INVALID_ARGUMENT 20, _MISSING_CONTENT 21, _CLOSED 22, _CANCELLED 23, _FATAL 24, _INTERNAL 25`.
- **Error out-parameter.** The last parameter is `dpdf_error_t** err`, which may be NULL. On failure `*err` is a new error the caller releases; if allocating the error itself fails, the status is still returned and `*err` is NULL. Every entry point is wrapped in one `try { … } catch(const std::exception&) {…} catch(...) {…}` (rule 3). `std::bad_alloc` and anything unclassified become `INTERNAL`.
- **"Every function returns `dpdf_status`"** (rule 3). Exempt are the functions that cannot fail on a handle the caller holds: `dpdf_abi_version`, every `*_retain`/`*_release` (NULL is a no-op, as for `free`), `dpdf_error_category` and `dpdf_error_message`. Getters such as page number and row count return a status plus an out-parameter.
- **Handles** are opaque pointers to heap objects with an atomic reference count. A handle is returned with count 1. `retain`/`release` are safe from any thread.
- **Numbering** (rule 1). Engine page numbers are 0-based (`docling_threaded_results.h:32`; `page_storage.h:30`, "the decoder's original (0-based) page number"). The C ABI adds 1 exactly once: in `dpdf_page_number`, the `page_number` out-parameter of `dpdf_run_next`, and `dpdf_error_page_number`. Neither 0 nor −1 is a public sentinel: the end of a run is the state `DONE`, and "this error names no page" is a `false` return.
- **Strings** are UTF-8. Inputs are NUL-terminated `const char*`; table text is `{ptr, len}` and not NUL-terminated.

### 1.2 Functions

| Family | Signature sketch | Ownership / lifetime | Errors | Maps to |
|---|---|---|---|---|
| lib | `uint32_t dpdf_abi_version(void)` | — | — | new |
| lib | `dpdf_status dpdf_set_log_level(int32_t level, dpdf_error_t**)` (`DPDF_LOG_INFO/WARNING/ERROR/FATAL`) | process-global (D-R4) | `INVALID_ARGUMENT` | `docling::set_loglevel_with_label`, `src/engine/docling_threaded_base.h:39-61` |
| lib | `dpdf_status dpdf_set_resources_dir(const char* utf8_path, dpdf_error_t**)` | process-global; **startup only** (§5.2) | `IO` (not a directory), `INVALID_ARGUMENT` (NULL, or assets already loaded) | `resource_utils::set_resources_dir`, `src/resources.h:35-39`; `utils::filesystem::from_utf8`, `src/parse/utils/utf8_path.h:17` |
| error | `dpdf_status dpdf_error_category(const dpdf_error_t*)`; `const char* dpdf_error_message(const dpdf_error_t*)`; `dpdf_status dpdf_error_page_number(const dpdf_error_t*, bool* has, int32_t* page_number)`; `void dpdf_error_release(dpdf_error_t*)` | owned by the caller; the message is valid until release; no retain (never shared) | — | load: `take_load_error`, `docling_threaded_base.h:444-458` (category strings → codes); page: `page_task_result::error_message`, `docling_threaded_results.h:33` |
| source | `dpdf_status dpdf_source_from_file(const char* utf8_path, const char* password_or_null, dpdf_source_t**, dpdf_error_t**)`; `dpdf_status dpdf_source_from_bytes(const void* data, size_t size, const char* password_or_null, dpdf_source_t**, dpdf_error_t**)`; `retain`/`release` | immutable; `from_bytes` copies **once**; `from_file` reads once | `IO` (file), `INVALID_ARGUMENT` (NULL, `size == 0`) | `pdflib::pdf_source`, `src/edit/import_document.h:21-41`; `utils::filesystem::read_binary_file`, `src/parse/utils/files.h:18-35` |
| parser | `dpdf_status dpdf_parser_create(int32_t threads, int32_t max_pending_results, bool renderable, dpdf_parser_t**, dpdf_error_t**)`; `retain`/`release` (the last release cancels, wakes and joins: `shutdown_workers`) | one per engine | `INVALID_ARGUMENT` (`threads < 1`, `max_pending_results < 1`: 0 drops every page through `get_task`'s `active_workers == 0`, and a pending bound of 0 blocks `publish_result` forever, `:827-833`); `IO` (asset folder missing: `page_font.h:383-387` throws) | `docling_threaded_parser`, `src/engine/docling_threaded_parser.h:12-27`; constructor `docling_threaded_base.h:219-244`; `renderable` sets `decode_config::extract_font_programs` (`src/parse/config.h:56`) |
| parser | `dpdf_status dpdf_parser_load(dpdf_parser_t*, const dpdf_source_t*, uint64_t* doc, dpdf_error_t**)` | the decoder shares the source's buffer (§5.6); the source may be released afterwards | load categories (`PASSWORD`, `DAMAGED`, `UNSUPPORTED`, `IO`, `UNKNOWN`); `INVALID_ARGUMENT` (load after the run started, `validate_load_state` `:654-665`) | `load_document_from_bytesio`, `:375-439` (new buffer overload, §5.6); key = decimal string of an internal counter |
| parser | `dpdf_status dpdf_parser_page_count(const dpdf_parser_t*, uint64_t doc, int32_t*, dpdf_error_t**)` | — | `INVALID_ARGUMENT` (unknown doc) | `number_of_pages`, `:468-471` |
| run | `dpdf_status dpdf_run_create(dpdf_parser_t*, dpdf_run_t**, dpdf_error_t**)`: every loaded document, all pages; `dpdf_status dpdf_run_total(const dpdf_run_t*, int64_t*)`; `release` | the run retains its parser; one run per parser in 3b | `INVALID_ARGUMENT` (a second run); `FATAL` (`has_tasks` throws, `:787-806`) | `has_tasks` (starts the workers), `scheduled_number_of_pages`, `:488-498` |
| run | `dpdf_status dpdf_run_next(dpdf_run_t*, int32_t* state, uint64_t* doc, int32_t* page_number, dpdf_page_t** page, dpdf_error_t**)`; `state` ∈ `DPDF_RUN_PAGE \| _PAGE_ERROR \| _DONE \| _FATAL` | blocks; single consumer; `*page` is a new handle (`PAGE` only); on `PAGE_ERROR` `*err` holds the page error (`UNKNOWN`, 1-based page number) and the call returns `DPDF_OK` | `FATAL` (`get_task` throws, `:891-904`) | `get_task`, `:891-930`; the end sentinel `page_number = -1` (`:907-913`) becomes `DONE` |
| page | `dpdf_status dpdf_page_number(const dpdf_page_t*, int32_t*)`; `dpdf_status dpdf_page_is_renderable(const dpdf_page_t*, bool*)`; `retain`/`release` | the page holds `shared_ptr<page_storage>`; it outlives the run, the parser and the source (proved in 3a.3) | `INVALID_ARGUMENT` | `page_task_result::page`, `docling_threaded_results.h:36`; `page_storage::get_page_number`, `page_storage.h:30` |
| page | `dpdf_status dpdf_page_table(const dpdf_page_t*, int32_t kind, dpdf_table_t**, dpdf_error_t**)`; `kind` ∈ `DPDF_TABLE_CHAR_CELLS \| _WORD_CELLS \| _LINE_CELLS \| _SHAPES` | the table co-owns the storage and owns its span arrays (§2) | `INVALID_ARGUMENT`; `MISSING_CONTENT` when word/line cells were not created (`has_word_cells`/`has_line_cells`, `:44-45`; always created with 3b's fixed config) | `get_char_cells` `:40`, `get_word_cells` `:41`, `get_line_cells` `:42`, `get_page_shapes` `:33` |
| page | `dpdf_status dpdf_table_row_count(const dpdf_table_t*, int64_t*)`; `dpdf_status dpdf_table_column(const dpdf_table_t*, const char* field, dpdf_column* out, dpdf_error_t**)`; `retain`/`release` | `out` is a view, valid while the table is retained | `INVALID_ARGUMENT` (unknown field for the kind) | §2 |
| page | `dpdf_status dpdf_page_render(const dpdf_page_t*, double scale, dpdf_image_t**, dpdf_error_t**)` | the image owns its pixels; it is independent of the page | `MISSING_CONTENT` (page not renderable); `INVALID_ARGUMENT` (`scale` not finite or ≤ 0) | `renderer<BLEND2D>(config)` over `get_instructions()`, the body of pybind's `render_image`, `app/pybind_parse.cpp:804-822`; `render_config::scale`, `src/render/config.h:109` |
| page | `dpdf_status dpdf_page_intersects(const dpdf_page_t*, double x0, double y0, double x1, double y1, uint32_t content_mask, bool* out, dpdf_error_t**)`; `content_mask` bits `DPDF_CONTENT_CHARS \| _SHAPES \| _BITMAPS` | — | `INVALID_ARGUMENT` (mask 0 or unknown bits) | `page_storage::intersects_with`, `page_storage.h:328-421` |
| image | `dpdf_status dpdf_image_info(const dpdf_image_t*, int32_t* width, int32_t* height, int64_t* stride, int32_t* format)`; `dpdf_status dpdf_image_pixels(const dpdf_image_t*, const uint8_t** data, size_t* size)`; `retain`/`release` | pixels valid while the image is retained; `DPDF_PIXEL_RGBA8` (straight alpha, `docling_threaded_results.h:47-50`), `stride = width * 4` | `INVALID_ARGUMENT` | `renderer::get_canvas` / `get_shape`, `src/render/blend2d_renderer.h:138,144` |

**Thread rules for 3b (spec).**
- `retain` and `release` may be called from any thread.
- A parser and its run are used by one thread at a time. Releasing either while another thread is inside a call on it is undefined in 3b; 4a defines cancel and destroy under TSan.
- Different pages may be read and rendered concurrently (plan §6).
- One page is used by one thread at a time until the closure audit certifies `const`-safety (4c).
- Tables and images are read-only and safe to read concurrently.

**What a 3b page error message says.** The engine's message names the **0-based** page ("Error decoding page " + 0-based number, `docling_threaded_parser.h:102`; renderer `:190`). The 1-based number travels in `dpdf_error_page_number`. Rewriting the message belongs to plan §10's "Errors naming a page" row (4a). Pre-existing; noted in the spec.

### 1.3 What 3b deliberately leaves out

| Left out | Goes to | Why not now |
|---|---|---|
| `PageRequest`, per-request `DecodeOptions`, page selection, `Run::cancel(doc)`, `cancel`, `CANCELLED`, `unload`, parser reuse after a run, `page_count(Source)`, `document_info`, the log callback, a fatal-injection conformance row, TSan for cancel/destroy | **4a** (plan §14 4a: "full `PageRequest`/`Run` contract (per-request options, cancel, fatal, unload, `page_count(Source)`, logging)") | 3b runs every loaded page with the engine's existing contract. It adds no scheduler work, and the scheduler rework (cursors, per-request options) is 4a's. |
| Geometry (five boxes, rotation), every cell field beyond the slice columns, the interned font table, the other tables (images, widgets, links, annotations), `text(mode)`, `shape_lines`, `connected_shape_bounds`, timings, diagnostics | **4b** | §14 4b: "every table and field of §4". |
| `RenderConfig` (canvas size, crop, flags), eager render, `render_with_context`, `RenderContext`, other pixel formats, `EncodedImage` | **4c** | §14 4c. 3b renders only by scale, and only on demand. |
| `DocumentInfo` | 4d | — |
| Editor family | 4e/4f | — |
| `password_supplied`, typed password preparation | 4a (typed load errors), 4f (O6) | 3b passes the password bytes through unchanged, as today. |
| CMake package `DoclingPdf`, an installed-tree consumer through `find_package`, asset install layout, Windows exports check (`dumpbin`) | 5c (installed consumer), 3c (Windows) | §14 5c's artifact checklist. |

---

## 2. Column descriptors

### 2.1 Descriptor

```c
typedef struct dpdf_column {
    const void* data;     /* first element; NULL when length == 0 */
    int64_t     length;   /* rows */
    int64_t     stride;   /* bytes between consecutive rows; a multiple of the element size */
    int32_t     dtype;    /* DPDF_DTYPE_F64 | _I32 | _U8 | _SPAN_UTF8 | _SPAN_F64 */
    int32_t     reserved; /* 0 */
} dpdf_column;

typedef struct dpdf_span { const void* data; int64_t length; } dpdf_span;  /* bytes (UTF-8) or elements (f64) */
```

The two structs are the only public structs (rule 4). For span dtypes, `data` points to an array of `dpdf_span` with `stride = sizeof(dpdf_span)`. The promise "stride is a multiple of the element size" is there for 3c: nanobind and DLPack strides count elements, not bytes. It holds today because `page_item<PAGE_CELL>` contains doubles, so `sizeof` is a multiple of 8. The C ABI `static_assert`s it, together with `sizeof(int) == 4` and `sizeof(bool) == 1`.

### 2.2 Mapping from today's storage

| Table | Storage | 3b columns | Kind of column |
|---|---|---|---|
| char / word / line cells | `std::vector<page_item<PAGE_CELL>>` (`page_cells.h:42`): array of structs, public members | `r_x0 … r_y3` (8 × f64, `page_cell.h:66-73`), `rendering_mode` (i32, `:76`), `left_to_right` (u8, `:59`) | **strided view over the AoS**: `data = &cells[0].field`, `stride = sizeof(page_item<PAGE_CELL>)`. No copy. |
| same | `std::string text` (`page_cell.h:75`) | `text` | `SPAN_UTF8`: the table builds one `dpdf_span[n]` of `{text.data(), text.size()}` when it is created (16 B per row) |
| shapes | `std::vector<page_item<PAGE_SHAPE>>` (`page_shapes.h:40`); each shape owns `std::vector<double> x, y` (`page_shape.h:86-88`), and they are private | `x`, `y` | `SPAN_F64`: one `dpdf_span[n]` per column from `get_x()`/`get_y()` (`page_shape.h:28-29`, const references). These are per-row point lists, equivalent to plan §4's "points (flat + offsets)". |

The table handle builds the span arrays **eagerly** when it is created. It then needs no lazy cache, the page stays immutable, and concurrent reads of one table need no lock. The table holds `shared_ptr<page_storage>`, so it keeps the storage alive by itself. This differs slightly from plan §9.1 ("the owner is the page"): in 3b the owner of a column view is the **table** handle, which co-owns the page's storage. Rule 2 still holds (a view is valid while its owner is retained). The spec records it this way.

Fields are named by string (`dpdf_table_column(t, "r_x0", …)`), not by enum. There is then one field list (in the spec), new fields need no enum mirrored into every binding, and an unknown name is `INVALID_ARGUMENT`. The name is looked up once per column, so the string compare is not on a hot path.

What the C ABI must **not** call: `page_storage::get()` and `page_item<PAGE_SHAPE>::get()`. The shapes getter rounds the stored coordinates in place (`page_shape.h:150-155`, backlog B7), and every column reads the raw members.

Shape scalars (`line_width`, colours, dash) are private and only reachable through by-value getters (`page_shape.h:74-82`). A strided column over them would need reference getters or a `friend`. The cell columns already prove the strided-scalar path, so 3b exposes only `x` and `y` for shapes. The rest goes to 4b, which defines every field.

### 2.3 O8: what 3b does, what 3c measures

- **3b:** strided columns over the existing array of structs, and text as a bulk `{ptr, len}` span table. No structure-of-arrays copy, no text arena, so there are never two full cell stores (§4).
- **Left to measurement in 3c** (L46: the boundary benchmark is a design measurement of column versus per-row access):
  - whether a strided `x0` ndarray (stride ≈ `sizeof(page_cell)`, several hundred bytes) costs measurably more than a contiguous column in what Docling reads;
  - whether building Python `str` objects from spans dominates text access, in which case an arena does not help.

  Contiguous columns or an arena come only if that measurement shows a benefit, and then the old store goes (plan §4).

---

## 3. C++ SDK

**Where.** `include/docling_pdf.hpp` (plan §2), with `#include "docling_pdf.h"` and the standard library only. CMake `INTERFACE` target `docling_pdf_sdk` links `docling_pdf`. Namespace `docling_pdf`. **C++20**, which the project already uses (`CMakeLists.txt:69`), for `std::span`. The SDK checks `dpdf_abi_version() == DPDF_ABI_VERSION` once, in its first factory call, and throws `Error(INTERNAL)` on a mismatch (rule 4).

| Class | Over | Notes |
|---|---|---|
| `Error : std::exception` | `dpdf_error_t` | `category()` (an `enum class ErrorCategory` mirroring the codes), `what()`, `std::optional<int> page_number()`. **One type in 3b**; whether each category gets its own type, and their names, is settled in the spec at 4a, when Python's `PdfPasswordError` and friends move onto the SDK (§9 b13). |
| `Source` | source | `static Source from_file(std::string_view, std::optional<std::string> password)`, `from_bytes(std::span<const std::byte>, …)`; copy = retain |
| `Parser` | parser | `Parser(ParserOptions{threads, max_pending_results, renderable})` (a C++-only struct; nothing crosses as a struct); `DocumentId load(const Source&)`; `int page_count(DocumentId)`; `Run run()`; move-only (plan §9.3: `Parser` and `Run` are not copyable) |
| `Run` | run | move-only; `total()`; input iterator over `PageResult`; `FATAL` throws `Error` from the increment; `DONE` ends the iteration |
| `PageResult` | `run_next`'s out-parameters | `explicit operator bool`, `page()`, `error()`, `document()`, `page_number()` |
| `Page` | page | copy = retain; `number()`, `is_renderable()`, `cells(CellKind)`, `shapes()`, `render(double scale)`, `intersects(Rect, ContentMask)`, `close()`: releases this wrapper's reference; later calls throw `Error(CLOSED)` (rule 2; checked in the SDK, no C call) |
| `CellTable`, `ShapeTable` | table | copy = retain; `size()`; typed accessors for the slice fields (`r_x0()` … `r_y3()`, `rendering_mode()`, `left_to_right()`, `text()`; `x()`, `y()`) |
| `Column<T>` | `dpdf_column` + a retained table | owning view: indexed, random-access iterator that advances by `stride` bytes; `is_contiguous()`; `as_span()` only when contiguous, otherwise it throws `Error(INVALID_ARGUMENT)` (§4, §9.2, T38) |
| `TextColumn`, `SpanColumn<T>` | span dtypes + a retained table | yield `std::string_view` / `std::span<const T>`. Each row is contiguous in itself, so a per-row span is honest. |
| `Image` | image | copy = retain; `width()`, `height()`, `stride()`, `format()`, `std::span<const std::uint8_t> pixels()` (contiguous by construction) |
| `Rect`, `ContentMask`, `CellKind` | plain C++ | — |

Every view type holds its owner. That is exactly what the ASan exit proves (§6.3). No STL type or exception crosses the boundary (§9.2): the SDK converts every non-OK status into an `Error` on its own side.

---

## 4. Build and packaging

### 4.1 Targets

```cmake
option(DOCLING_PDF_BUILD_C_API "Build libdocling_pdf (C ABI), the C++ SDK target and their tests" OFF)
add_library(docling_pdf SHARED src/capi/docling_pdf.cpp)   # the only TU (header-only core, see below)
target_link_libraries(docling_pdf PRIVATE docling_pdf_core)
target_include_directories(docling_pdf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(docling_pdf PRIVATE DPDF_BUILDING)
set_target_properties(docling_pdf PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden
                      VISIBILITY_INLINES_HIDDEN ON VERSION ${PROJECT_VERSION} SOVERSION 0)
# + the linker export list below
add_library(docling_pdf_sdk INTERFACE)
target_link_libraries(docling_pdf_sdk INTERFACE docling_pdf)
```

- **One translation unit, by necessity.** The core defines statics and member functions out of line in headers: `font_glyphs pdf_resource<PAGE_FONT>::glyphs = font_glyphs();` (`page_font.h:341`), and `page_storage::intersects_with` (`page_storage.h:328`, not `inline`), among others. Two TUs including `parse.h` fail to link. `src/capi/docling_pdf.cpp` is therefore the whole C ABI, as `app/pybind_parse.cpp` is the whole Python module.
- **Default OFF in 3b.** The wheel build runs `--target=install` over every target (plan §13.1, `local_build.py`). With the option ON, every wheel build would compile a second full engine TU (minutes) that nothing in the wheel uses until 3c. 3c turns it on by default, when the nanobind module links it. The no-Python `checks.yml` step and the local test builds pass `-DDOCLING_PDF_BUILD_C_API=ON`.
- **Coexistence with pybind11.** `pdf_parsers` keeps linking `docling_pdf_core` directly until 3c/5b (migration rule). The two binaries each embed the core with their own process statics (font tables, asset folder, loguru), and 3b never loads both in one process. Hidden visibility also keeps the library's inline functions from interposing with the module's on ELF, which matters for `resource_utils::loaded_binary_dir`, whose `dladdr` must resolve to the library itself (`src/resources.h:79-84`).
- **No-Python build.** Nothing new needs Python. The new targets sit next to the threaded tests and work with `DOCLING_PDF_BUILD_PYTHON=OFF`.

### 4.2 Exports: hidden visibility alone is not enough

The bundled dependencies (qpdf, libjpeg-turbo, OpenJPEG, lcms2, FreeType) are static libraries built by their own build systems with **default visibility**. Linked into an ELF shared library, their symbols are exported, which is L38's 5c finding about the bundled Linux module. Plan §3 rule 4 says only `dpdf_*` is exported, so 3b uses a **linker export list** as well as the visibility presets:

| Platform | Mechanism | Check (a ctest case, `tests/c/check_exports.cmake` run by `cmake -P` with `${CMAKE_NM}`) |
|---|---|---|
| Linux | `LINKER:--version-script=src/capi/docling_pdf.map` (`{ global: dpdf_*; local: *; };`) | `nm -D --defined-only`: every name starts with `dpdf_`, apart from an explicit allowlist of linker-defined symbols (`_init`, `_fini`, `_edata`, `_end`, `__bss_start`, if the toolchain emits them) |
| macOS | `LINKER:-exported_symbols_list,src/capi/docling_pdf.exp` (`_dpdf_*`, ld64 accepts wildcards) | `nm -gU`: every name starts with `_dpdf_` |
| Windows | MSVC exports only `__declspec(dllexport)`, so nothing else is exported | 3c (`dumpbin /exports`, §4.4) |

### 4.3 Install layout

3b adds `install(TARGETS docling_pdf …)` (lib, plus bin for the Windows DLL) and `install(FILES include/docling_pdf.h include/docling_pdf.hpp DESTINATION include)`. That is enough to make the header **the installed header**: `tests/c` compiles against `include/` only, which is exactly the directory that is installed. No CMake package config and no asset install in 3b. The asset lookup beside the loaded library would put `pdf_resources/` in `lib/`, which a distribution packager would not accept, so where installed assets live is decided with the installed consumer in 5c. The C test finds the assets through `dpdf_set_resources_dir` (§5.2), with `DOCLING_PDF_RESOURCES` cleared in its ctest environment, so it also proves the public setter.

### 4.4 Windows: does 3b need the MSVC compile on the UTM VM?

**Recommendation: no.** Reasons:

- The 3b exit names no platform.
- Everything Windows-specific in the slice already compiles on MSVC:
  - the whole engine as a DLL with `/MD` (the `.pyd`, 2e.2);
  - the `GetModuleHandleExW` asset lookup;
  - the locale guard's Windows branch.
- What is new is small and standard: a `DPDF_API` macro (`__declspec(dllexport)` under `DPDF_BUILDING`, `dllimport` otherwise, `__attribute__((visibility("default")))` elsewhere), and a C99 test under `cl /std:c11`.
- The Windows-only failure modes are cheap to fix where they show up:
  - the test executable not finding the DLL at runtime (`RUNTIME_OUTPUT_DIRECTORY` or `PATH` in the ctest environment);
  - an MSVC C-mode warning in the header.
- 3c needs the VM anyway: nanobind split mode needs MSVC (§13.2). Its first task can be building `docling_pdf` and running `tests/c` on win_arm64, with the user asked first as expected.

The cost of waiting: a C header change found in 3c lands there, before anything binds to it in a frozen way (the ABI is unfrozen until 4a).

---

## 5. Deferred items landing in 3b

### 5.1 L29 font-table initialisation race: **in 3b (3b.1 code, 3b.2 proof)**

- **Where.**
  - `pdf_resource<PAGE_FONT>::initialise` (`src/parse/pdf_resources/page_font.h:362-424`) fills four process-wide tables (`:238-241`, defined at `:341…`). Each table guards itself with an unsynchronised `bool initialized` (`glyphs.h:45,123,160`; `font_cids.h:36,100,149`; `encodings.h:24,44,63`; `base_fonts.h:67,191,272`).
  - It is called from every engine constructor (`docling_threaded_base.h:243`) and from the editor (`src/engine/docling_editor.h:459`).
  - Through the C ABI, two threads calling `dpdf_parser_create` at the same time both see `false` and write the maps.
- **Fix.** A function-local `static std::mutex` with a `lock_guard` over the whole body of `initialise`, plus a "startup only" comment on `resource_utils::set_resources_dir` (`src/resources.h:35`). A second caller waits, then sees `initialized == true` under the mutex, so it has a happens-before edge with the writer. Workers of an engine that is already running only read the tables. About 3 lines. Plus a `static bool is_initialised()` read under the same mutex, for the setter (§5.2), about 6 lines.
- **Also needed for the TSan proof to be clean.** The engine constructor writes `loguru::g_stderr_verbosity` (a plain global) on every construction (`docling_threaded_base.h:230` → `:39-61`). That also breaks plan §3 rule 5 once the constructor is reachable through the C ABI. Change the constructor's `std::string loglevel` to `std::optional<std::string>` and skip the write when it is empty. The C ABI passes `nullopt`. The pybind registration (`app/pybind_parse.cpp:965`, `:1284`, `init<const std::string&, …>`) converts implicitly, so Python behaviour is unchanged.
- **Test (L40: a concurrency claim, so one load and one bite, sized to it).** `tests/cpp/test_font_init_concurrency.cpp` through the C ABI: 8 threads behind a barrier each call `dpdf_parser_create` and release it. Build only this target with `-fsanitize=thread`, and run it once with the fix (TSan clean) and once with the mutex removed (TSan reports the race in `initialise`; the bite). Route: Apple clang TSan on macOS first (cheap; 3a.3's macOS problem was the ASan runtime). If TSan does not start there, use the arm64 container (`detect_deadlocks=0` if loguru's recursive mutex is noisy). Nothing in this path touches the uninstrumented qpdf.
- **Not covered, recorded.** `dpdf_set_log_level` writing `g_stderr_verbosity` while workers read it is a formal data race; it is benign on every target, and Python has it today. The spec says "set the level before creating parsers". **Backlog candidate (pre-existing).**

### 5.2 L24 public asset override: **in 3b**

`dpdf_set_resources_dir(const char* utf8_path, dpdf_error_t**)`:
- converts the path with `from_utf8` (`utf8_path.h:17`; correct on Windows);
- rejects a path that is not a directory (`IO`) **before** setting it (today's internal setter stores the path first and returns `exists`, `src/resources.h:35-39`);
- rejects any call after the font tables are loaded (`INVALID_ARGUMENT`, "assets are loaded once per process; call before the first parser").

Without the last check, a late call returns success and silently changes nothing, because the tables are loaded once per process. That check is the cheapest honest form of L29's "startup only". The lookup order (setter → `DOCLING_PDF_RESOURCES` → beside the library) is unchanged. The C++ SDK gets `docling_pdf::set_resources_dir(std::string_view)`. Tests:
- the C consumer finds its assets only through the setter (environment variable cleared);
- one row calls it again after creating a parser and expects `INVALID_ARGUMENT`;
- the existing `resource_lookup` cases stay as they are.

### 5.3 L35/B4 caller-thread locale guard: **not needed in 3b**

The C ABI's caller-thread entries that parse anything are `dpdf_parser_load` and `dpdf_source_from_file`:
- `dpdf_parser_load` runs `processMemoryFile` plus `getAllPages` (`src/parse/pdf_decoders/document.h:289-347`). It is the same function L35 evaluated: bundled QPDF keeps real tokens as strings at load, and `getAllPages` converts no numbers.
- `dpdf_source_from_file` reads bytes only.

`dpdf_page_*` reads finished storage and parses nothing. Render rasterises decoded instructions. The workers stay guarded (`docling_threaded_base.h:746`). L33's rule is that the guard is kept only where a test shows it is needed, so no guard is added. **Optional, cheap evidence:** register the C consumer a second time with `LC_ALL=de_DE.UTF-8`. The C test calls `setlocale(LC_ALL, "")` and then checks that `setlocale(LC_ALL, NULL)` is unchanged at the end, which covers rule 5. It skips with 77 when the locale is missing, as `locale_numeric` does, and `checks.yml` already runs `locale-gen de_DE.UTF-8`. If it shows a difference, a one-line `c_numeric_locale_scope` in `dpdf_parser_load` fixes it. Otherwise B4 stays in the backlog unchanged. `page_count(Source)`, the other caller-thread entry of plan §13.3, comes in 4a and reuses the same path.

### 5.4 L32 log callback: **recommended to move to 4a (user decision A2)**

- **Facts.**
  - loguru calls its callbacks while holding its process-wide `s_mutex` (`build/_deps/logurugitrepo-src/loguru.cpp:1389`, callback loop `:1440-1450`).
  - The engine logs while holding `queue_mutex`: the whole load runs under it (`docling_threaded_base.h:382` through the QPDF parse and its `LOG_S`, `:388`, `:411`, `:420`; `document.h:301-347`), and so does `validate_load_state`'s error (`:666`).
  - L32 fixed the one destructor-under-lock path (`fail_run`, `:882-887`).
- **What follows.** A callback that takes another lock can deadlock against a thread that holds that lock and calls into the engine. The Python GIL is that lock: the binding releases the GIL around `load`, the loading thread then holds `queue_mutex` while QPDF logs, and the callback waits for the GIL, while a Python thread that holds the GIL calls `has_tasks` and waits for `queue_mutex`.
- **What a correct callback needs.** Either the load parses outside `queue_mutex`, or delivery is deferred (a bounded queue drained outside every engine lock). Both touch the load and run machinery 4a reworks.
- **The plan already places it.** §14 4a lists "logging" in the full Run contract, and nothing in 3b or 3c needs a callback: Python has none today (L32), and 3c binds the slice.
- **What 3b ships.** `dpdf_set_log_level` only.
- **The rule written into the spec now, for 4a:** the callback is serialised across threads, must not call any `dpdf_` function, and must not block on a lock that a thread calling `dpdf_` might hold.

---

## 6. Tests

### 6.1 `tests/conformance/`: fixture format and first rows

- **Inputs, committed and small.**
  - `slice.pdf`: 2 pages, a few KB, generated once with `tests/pdf_builder.py`. Page 1 has "Hello world" in Helvetica 12 at a known position, a filled black rectangle and a stroked line. Page 2 has `/Rotate 90` and one word.
  - `not_a_pdf.bin`: a few bytes of text.

  `tests/data/` is gitignored and absent in CI (L49), so the conformance set must not depend on it. Only two PDFs are tracked in the repository today, both under `docs/` (`git ls-files '*.pdf'`).
- **Format.** `slice.tsv`, tab-separated, `#` comments:

  ```
  # file    verb    args (space-separated)    expected    tolerance
  ```

  The verbs are a closed list. C reads it with `fgets` and `strtok`, and C++, Python (3c) and Rust (4a) read it just as easily. JSON would need a parser in C. The C runner's `strtod` is outside the locale lint's scope (`.pre-commit-config.yaml:46`, `src|app` only), and a C program starts in the "C" locale. If §5.3's comma-locale run is adopted, the runner parses the fixture **before** it calls `setlocale(LC_ALL, "")`.
- **First rows** (each runs in C and C++; plan §15.1's names in brackets):

| Row | Checks |
|---|---|
| `page_count slice.pdf → 2`; `run_total → 2` | load, `Run::total()` |
| `run_order threads=1 → 1,2`; `page_number` per result | 1-based identity, completion order (§10 rows: threaded `page_number`, end of stream as `DONE`) |
| `rows 1 word → 2`; `text 1 word 0 → Hello`; `f64 1 word 0 r_x0 → <value> ±0.01` | tables, text spans |
| `stride 1 char r_x0 → > 8`, then iterate every row equal to the per-row values | a multi-row, non-unit-stride column; `as_span()` throws in C++ |
| `rows 1 shapes → n`; `points 1 shapes 0 x → <values>` | shape spans |
| `intersects 1 chars <box over the text> → 1`; `<empty area> → 0`; `shapes <box over the line> → 1` | `intersects` |
| `render 1 1.0 → 612 792 rgba8 stride=2448`; `pixel 1 1.0 <inside the rectangle> → 0 0 0 255` | render, image (dimensions and one robust pixel, no cross-platform hash) |
| `render_unrenderable` (parser with `renderable=false`) `→ missing_content` | absent versus `missing_content` |
| `load_error not_a_pdf.bin → damaged`; `parser_create threads=0 → invalid_argument` | typed load error; boundary validation |
| `set_resources_dir after create → invalid_argument` | §5.2 |
| `view_after_release` (§6.3) | lifetime |

- **Expected values.** The implementing agent fills them in once from the C ABI and **cross-checks them once against today's Python path** (`tests/pdf_builder.py::parse_page`, same document), recording the comparison in the report. That gives an independent oracle without new infrastructure.

### 6.2 `tests/c/`

- `tests/c/c_consumer.c`: a ctest target with `LANGUAGES C`, `C_STANDARD 99`, `C_EXTENSIONS OFF`, `-Wall -Wextra -Wpedantic -Werror` (GCC/Clang). Its own include path is `include/` only. It links the `docling_pdf` shared target, whose link to the core is PRIVATE, so no C++ include or library leaks in.
- Arguments: the conformance folder and the asset folder (environment variable cleared).
- `check_exports` (§4.2) as a second ctest case.
- Route: **macOS** in 3b.1 (Apple clang as the C compiler), then the **arm64 Ubuntu container** in 3b.2 (GCC 13, the Linux export list, ASan).

### 6.3 ASan exit: explicit release, then use of a view

- **C++ (`tests/cpp/test_sdk_conformance.cpp`, which also runs every TSV row).**
  1. Take `auto x0 = page.cells(WORD).r_x0(); auto text = …text(); auto px = page.render(1.0).pixels();`.
  2. Then `page.close()`, destroy the `Run` and the `Parser`, and drop every other wrapper.
  3. Then read every element of `x0`, `text` and `px`. They stay valid because each view retains its table or image, and the table co-owns the storage.
  4. Calling `page.number()` after `close()` throws `Error(CLOSED)`.
- **C.** Take a column, release the page, the run and the parser, read the column (the table is still retained), then release the table.
- **"A released one is caught" (the bite, never committed, run once in the container).** Patch `Column<T>` so that it does not retain its table, or make the C runner release the table before reading. ASan must report `heap-use-after-free` in the read.
- **Route.** The arm64 Ubuntu 24.04 container with 3a.3's flags and suppressions (L48: `-fno-sanitize-address-use-after-scope`, the `arm_neon.h` UBSan suppression, `detect_stack_use_after_return=0`, `detect_leaks=0`). The shared library is built with the same sanitizer flags. macOS ASan stays out (3a.3 §9). In the same container session:
  - the Linux build of `docling_pdf`;
  - `check_exports` (the version script);
  - `c_consumer` and `sdk_conformance` under ASan/UBSan;
  - the existing `page_finalization` is not rerun, since the core is unchanged on that path.

### 6.4 `checks.yml`

The no-Python step (`checks.yml:85-92`) gains `-DDOCLING_PDF_BUILD_C_API=ON` and the targets `docling_pdf c_consumer sdk_conformance` in its `--target` list. That step runs every registered ctest case, so an unbuilt one fails it, as 3a.3 noted. This puts the C test "in CI from 3b" (plan §9.1). **CI has never run (Q16)**, so the change is verified by replaying the step's exact commands locally on macOS, as for 2b and 3a.3, and recorded as locally approximated. The conformance rows need no corpus, so unlike `page_finalization` they will run, not skip, once CI runs.

---

## 7. `docs/api/spec.md` skeleton

```markdown
# docling-pdf API specification            (status: UNFROZEN until 4a; ABI version 0)

## 1. Conventions
1.1 Numbering (1-based pages; 0-based table rows; no 0/-1 sentinels)
1.2 Ownership (retain/release; views valid while their owner is retained; close())
1.3 Errors (status codes table: code, name, C++ ErrorCategory, Python name [3c]; error fields)
1.4 Threads (per-object rules of §1.2 above)
1.5 Strings and paths (UTF-8; spans not NUL-terminated)
1.6 ABI evolution (no structs but descriptors; abi_version; exported symbols)
1.7 Process state (log level and asset folder: process-global, startup only; never the locale)

## 2. Library            dpdf_abi_version | dpdf_set_log_level | dpdf_set_resources_dir
## 3. Error              category | message | page_number
## 4. Source             from_file | from_bytes
## 5. Parser             create(threads, max_pending_results, renderable) | load | page_count
## 6. Run                create | total | next (PAGE | PAGE_ERROR | DONE | FATAL)
## 7. Page               number | is_renderable | table(kind) | render(scale) | intersects(rect, mask)
## 8. Tables and columns descriptor; dtypes; per kind: field | dtype | unit/frame | since
   8.1 Cells (CHAR | WORD | LINE): r_x0..r_y3, rendering_mode, left_to_right, text
   8.2 Shapes: x, y
## 9. Image              info | pixels (RGBA8, straight alpha)
## 10. Conformance       fixture format (TSV verbs), row list, tolerances
## 11. Not yet specified (pointer to plan §14 4a–4f)

Per entry, one table: | C | C++ | Python (3c) | Rust (4a) | parameters and defaults | errors | lifetime |
```

Each entry is written once, with the C name, the C++ member and placeholders for Python and Rust. That is the single list the review checks the header and the SDK against (plan §3).

---

## 8. Proposed split

Serial, on `main`, each sub-step with its own implementation agent and commits, reviewed together (as L17, L23, L37, L44). 3b.1 alone is a reviewable boundary, but 3b's exit (ASan, C++ conformance) needs both.

### 3b.1: C ABI, shared library, plain-C consumer

- **Goal.** The C boundary exists and a C program uses it.
- **Scope.**
  - `include/docling_pdf.h`; `src/capi/docling_pdf.cpp` (one TU); `src/capi/docling_pdf.{map,exp}`.
  - CMake (§4.1–4.3).
  - The engine changes: optional log level (§5.1), the shared-buffer load overload (§9 b6), the font-table mutex and `is_initialised` (§5.1), the setter checks (§5.2).
  - `tests/conformance/` (PDFs, TSV), `tests/c/c_consumer.c`, `check_exports`.
  - `docs/api/spec.md` with the C column.
  - The `checks.yml` step.
- **Exit.**
  - `c_consumer` compiles as C99 with `-Wpedantic -Werror` and passes every C row on macOS.
  - `check_exports` passes on macOS.
  - The pybind module still builds.
- **Verification (L40).**
  - Checkpoint commits: build plus the directly affected tests.
  - At the end: ctest in both builds (Python on: 14 + new; Python off with the C API: 6 + new).
  - The pytest files that exercise the touched engine code: `test_unit_threaded_*`, `test_unit_resource_lookup.py`, `test_unit_page_count.py`, `test_unit_load_failure*.py`.
  - The cross-check of the fixture values against the Python path.
  - The local replay of the `checks.yml` step.
  - No full suite and no sanitizers in 3b.1.
- **Cost.** The larger half: about 900–1200 new lines (C ABI ~700, C runner ~300, CMake ~60, engine ~30), one agent context. If its context grows, the host may stop it after the "C ABI compiles and the export check passes" checkpoint and resume with a fresh agent.

### 3b.2: C++ SDK, C++ conformance, sanitizer proofs, final checks

- **Goal.** The 3b exit.
- **Scope.**
  - `include/docling_pdf.hpp` and `docling_pdf_sdk`.
  - `tests/cpp/test_sdk_conformance.cpp` (every TSV row, `view_after_release`, `closed`).
  - `tests/cpp/test_font_init_concurrency.cpp`.
  - The spec's C++ column.
  - The container session (§6.3), the TSan run (§5.1).
- **Exit.**
  - Conformance passes through C and C++.
  - Explicit release then view use passes under ASan in both languages, and the bite fails with `heap-use-after-free`.
  - TSan is clean on concurrent parser creation, and the bite (mutex removed) reports.
  - `check_exports` passes on Linux.
- **Verification.**
  - The sanitizer runs once each, with one bite each (concurrency and lifetime claims).
  - Then, once: the whole `uv run pytest tests` (baseline 1292/2/15 of 1309), ctest in both builds, `uv run pre-commit run --all-files`.
- **Cost.** About 600–800 new lines. Container wall time about 2–3 h (the bundled dependencies rebuilt with sanitizer flags as in 3a.3, plus the TSan build). One agent.

Then the external review (Codex) of `3b.1..3b.2`, its validation, and fix-ups per L40.

---

## 9. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | Does 3b use the Windows UTM VM (MSVC compile of `libdocling_pdf`, `dllexport`, the C test under `cl`)? | (i) no, the first Windows build of the C ABI opens 3c, asked then; (ii) yes, one VM session at the end of 3b.1 (≈1 h: `git bundle` over SSH, a configure and build, ctest) | **(i)**. The 3b exit names no platform. MSVC already builds the whole engine as a `/MD` DLL (2e.2). 3c needs the VM anyway (§4.4). |
| A2 | Does the log callback (`dpdf_set_log_callback`, L32) come in 3b? | (i) move it to 4a with the lock audit, 3b ships `dpdf_set_log_level` only; (ii) 3b with deferred delivery (a queue drained outside every engine lock, about +150 lines plus a delivery thread or a drain call); (iii) 3b as a direct loguru callback with a "non-reentrant, must not block" rule | **(i)**. Plan §14 4a already lists "logging". The engine holds `queue_mutex` across the whole QPDF load while it logs (§5.4), so (iii) deadlocks once Python's GIL is the lock, and (ii) reworks load and run machinery that 4a replaces. Nothing in 3b or 3c needs a callback. L51 listed the item for 3b because L32 assumed it would land there. |

Nothing else needs the user. The public names follow plan §2 (`docling_pdf.h`, `docling_pdf.hpp`, `dpdf_*`, `docling_pdf::`) and the engine's existing words (`DOCLING_PDF_RESOURCES` → `dpdf_set_resources_dir`). The surface stays unfrozen until 4a, and the user sees the names in `spec.md` at the review.

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Two sub-steps, reviewed together (§8) | Sized by context; the C ABI is reviewable alone, the exit needs both. |
| b2 | The C ABI is one TU, `src/capi/docling_pdf.cpp` | Out-of-line definitions in core headers (§4.1). |
| b3 | The owner of a column view is a **table handle** that co-owns the storage and owns eagerly built span arrays; fields are named by string; strides are multiples of the element size | No mutable cache in an immutable page; one field list; nanobind/DLPack element strides in 3c (§2). |
| b4 | The 3b run covers every loaded document, all pages; no selection, cancel or unload; one run per parser | The engine's contract as it is; 4a owns `PageRequest`/`Run` (§1.3). |
| b5 | `renderable` is a parser option; `render(scale)` only; a non-renderable page gives `MISSING_CONTENT` | Today renderability is a pipeline choice (`pdf_parser.py:1436-1450`); `RenderConfig` is 4c's. |
| b6 | Engine: `load_document_from_buffer(key, shared_ptr<std::string>, …)` (the span overload becomes copy + call); the constructor's log level becomes optional; the ABI validates `threads ≥ 1` and `max_pending_results ≥ 1` | §6: input is copied once (today `from_bytes` plus the engine's copy at `:390-391` would be two); rule 5; `max_pending_results = 0` hangs `publish_result` (`:827-833`), `threads = 0` silently drops every page. |
| b7 | Font-table mutex in `initialise`; the setter fails after the tables are loaded and on a non-directory; TSan proof with a bite | L29; a silent no-op setter is a trap (§5.1, §5.2). |
| b8 | No caller-thread locale guard; optionally the comma-locale C test variant as evidence | L33/L35's evidence rule (§5.3). |
| b9 | `DOCLING_PDF_BUILD_C_API` default OFF until 3c; hidden visibility **plus** a linker export list; `SOVERSION 0`; header and library install rules only | Wheel build time; bundled static dependencies are not hidden (§4.2); installed-consumer packaging is 5c's. |
| b10 | `tests/c` is C99, pedantic, `-Werror`, against `include/` only; the SDK is C++20 | It proves the header is C; the project's standard; `std::span`. |
| b11 | Status-code exemptions: `abi_version`, `retain`/`release`, `error_category`/`error_message` | They cannot fail; otherwise rule 3 as written. |
| b12 | `DPDF_ABI_VERSION 0` = unfrozen; the SDK requires equality | Rule 4 without pretending stability. |
| b13 | Page errors in 3b: category `UNKNOWN`, 1-based page number, the engine's message unchanged; one C++ `Error` type | The engine loses the exception type of page failures; the §10 message row and the per-category type names belong to 4a with Python's error classes. |
| b14 | Conformance in TSV with committed generated PDFs; expected values cross-checked once against the Python path | It runs in CI without the corpus; trivial to read in C; an independent oracle (§6.1). |
| b15 | Sanitizer routes: ASan/UBSan in the arm64 container (L48 flags); TSan on macOS first, the container as fallback | Proven routes; cheapest first. |

### Bugs and gaps noticed (classification)

| Item | Class | Action |
|---|---|---|
| `docling_threaded_base` constructor writes the global log level on every construction (`:230`) | pre-existing; conflicts with rule 5 once reachable through the C ABI | fix in 3b.1 (b6), as the exit needs it |
| `max_pending_results = 0` hangs `publish_result`; `threads = 0` drops every page | pre-existing (no validation in the engine) | validated at the C ABI in 3b.1; the engine stays as it is |
| Concurrent first-time font-table initialisation races (`page_font.h:362`) | pre-existing (L29) | fix in 3b.1 |
| `resource_utils::set_resources_dir` stores a non-existent path, and a call after the first engine has no effect on the font tables (`resources.h:35-39`) | pre-existing (internal API) | the public setter validates and refuses late calls (§5.2) |
| Page-error messages name the 0-based page (`docling_threaded_parser.h:102`, `docling_threaded_renderer.h:190`) | pre-existing | 4a (§10 "Errors naming a page") |
| `dpdf_set_log_level` (like today's Python level) writes `g_stderr_verbosity` while workers read it | pre-existing, benign | **backlog candidate**; spec says "startup only" |
| The whole document load runs under `queue_mutex` (`:382`), so `has_tasks`/`cancel_document` callers wait for a full QPDF parse | pre-existing | 4a (with the log callback, §5.4) |
| Every engine construction logs `pdf_resources_dir` at WARNING (`:236`) | pre-existing, noise | **backlog candidate** |
| `page_item<PAGE_SHAPE>::get()` rounds in place (B7) | pre-existing (upstream) | the C ABI never calls it (§2.2) |

### Top risks

1. **The Linux export check.** Only the version script keeps the bundled qpdf, libjpeg and other symbols out. Its linker-defined leftovers need the allowlist. It is first proven in the container (3b.2), so a surprise there sends a fix back into 3b.1's CMake.
2. **Build time.** A second full engine TU (comparable to `pdf_parsers`) in every build with the C API on, including the `checks.yml` no-Python step.
3. **Sanitizer routes.** The container rebuilds the bundled dependencies with sanitizer flags. TSan on aarch64 can fail to start (VMA layout), in which case macOS TSan is the only cheap route.
4. **CI has never run (Q16).** The `checks.yml` change and the Linux behaviour of the C test are verified only locally.
