# docling-pdf API specification

**Status: UNFROZEN until step 4a. ABI version 0.** This file is the one list of the public surface (plan §3).
The C header (`include/docling_pdf.h`), the C++ SDK (`include/docling_pdf.hpp`), the Python stubs
(`docling_pdf/_native.pyi`) and the Rust crate (4a)
are checked against it in review. Step 3b covers the vertical slice of plan §14 "3b"; §11 lists what is not
specified yet.

Each entry has one row per language. Columns not yet built say so.

## 1. Conventions

### 1.1 Numbering

- Pages are **1-based** in every input, output and error. The engine's 0-based page offsets are converted once,
  in the C ABI.
- Table rows are **0-based**, in every language.
- There is no page-0 or page-minus-one sentinel. The end of a run is the state `DPDF_RUN_DONE`. "This error
  names no page" is `has_page = false`.

### 1.2 Ownership

- Every handle is reference-counted. A create, open or `next` call returns a handle with count 1.
  `dpdf_<type>_retain` adds a reference and `dpdf_<type>_release` drops one; the last release frees it.
  Both may be called from any thread. Releasing NULL does nothing.
- A **view** (a `dpdf_column_t`, the spans it points to, image pixels, an error message) is valid while its
  owner is retained:

  | View | Owner |
  |---|---|
  | `dpdf_column_t` and its spans | the `dpdf_table_t` it came from (in 3b the owner of a column is the table, which co-owns the page content) |
  | `dpdf_image_pixels` | the `dpdf_image_t` |
  | `dpdf_error_message` | the `dpdf_error_t` |

- A page, table or image outlives the run, parser and source it came from.
- A binding that exports a view retains its owner for the view's lifetime. `close()` on a wrapper releases
  only that wrapper's reference; later calls on it fail with `CLOSED` (C++: every wrapper; a moved-from
  wrapper is closed too).

### 1.3 Errors

Every function returns a `dpdf_status` (an `int32_t`; the C enum type never crosses), except
`dpdf_abi_version`, the `retain`/`release` functions, `dpdf_error_category` and `dpdf_error_message`, which
cannot fail on a handle the caller holds. No C++ exception crosses the boundary.

The last parameter of a fallible call is `dpdf_error_t** err`, which may be NULL. On failure `*err` is a new
error the caller releases with `dpdf_error_release`; on success `*err` is NULL. If the error itself cannot be
allocated, the status is still returned and `*err` is NULL. A few getters that can fail only on a NULL
argument have no `err` parameter.

| Code | Name | Category | C++ `ErrorCategory` | Python `ErrorCategory` |
|---:|---|---|---|---|
| 0 | `DPDF_OK` | — | — | — |
| 1 | `DPDF_ERR_PASSWORD` | load: encrypted, password missing or wrong | `password` | `ErrorCategory.password` |
| 2 | `DPDF_ERR_DAMAGED` | load: the file cannot be repaired | `damaged` | `ErrorCategory.damaged` |
| 3 | `DPDF_ERR_UNSUPPORTED` | load: a feature the reader does not implement | `unsupported` | `ErrorCategory.unsupported` |
| 4 | `DPDF_ERR_IO` | file missing or unreadable; asset folder missing | `io` | `ErrorCategory.io` |
| 5 | `DPDF_ERR_UNKNOWN` | load or page failure without a finer category | `unknown` | `ErrorCategory.unknown` |
| 10 | `DPDF_ERR_INVALID_EDIT` | reserved (4e) | `invalid_edit` | `ErrorCategory.invalid_edit` |
| 11 | `DPDF_ERR_STALE_HANDLE` | reserved (4e) | `stale_handle` | `ErrorCategory.stale_handle` |
| 12 | `DPDF_ERR_WRITE` | reserved (4e) | `write` | `ErrorCategory.write` |
| 20 | `DPDF_ERR_INVALID_ARGUMENT` | a NULL, out-of-range or ill-timed argument | `invalid_argument` | `ErrorCategory.invalid_argument` |
| 21 | `DPDF_ERR_MISSING_CONTENT` | the content was not produced (e.g. render on a non-renderable page) | `missing_content` | `ErrorCategory.missing_content` |
| 22 | `DPDF_ERR_CLOSED` | a call on a closed wrapper (SDK and bindings) | `closed` | `ErrorCategory.closed` |
| 23 | `DPDF_ERR_CANCELLED` | reserved (4a) | `cancelled` | `ErrorCategory.cancelled` |
| 24 | `DPDF_ERR_FATAL` | the run failed outside a page; it is over | `fatal` | `ErrorCategory.fatal` |
| 25 | `DPDF_ERR_INTERNAL` | anything unclassified, including out of memory | `internal` | `ErrorCategory.internal` |

An error carries a category (its status code), a UTF-8 message, and a page number when it names a page.

**C++.** Every non-OK status becomes one exception type, `docling_pdf::Error : std::exception`, with
`category()` (`ErrorCategory`, the codes above), `what()` (the message) and `std::optional<int> page_number()`.
Per-category types and their names are settled with Python's error classes in 4a. The SDK converts on its own
side: no exception crosses the library boundary.

**Python.** One exception type, `docling_pdf._native.Error(RuntimeError)`, with `category` (`ErrorCategory`),
`page_number` (`int | None`) and `str(e)` = the message. Argument conversion errors stay `TypeError` (for
example a log level outside `LogLevel`, which therefore never reaches `dpdf_set_log_level`). Per-category
subclasses and their mapping onto `PdfLoadError`/`PdfPasswordError` are 4a.

**3b limits.** A page error has category `UNKNOWN` and the 1-based page number. Its message is the engine's
and names the **0-based** page ("Error decoding page 0 of …"); 4a rewrites it (plan §10).

### 1.4 Threads

- `retain` and `release` may be called from any thread.
- A parser and its run are used by one thread at a time. Releasing either while another thread is inside a
  call on it is undefined in 3b (4a defines cancel and destroy).
- Different pages may be read and rendered concurrently.
- One page is used by one thread at a time until the closure audit (4c) certifies it.
- Tables and images are read-only; any number of threads may read one concurrently.

### 1.5 Strings and paths

UTF-8 throughout. Inputs are NUL-terminated `const char*`. Table text is `{data, length}` (`dpdf_span_t`) and is
**not** NUL-terminated.

### 1.6 ABI evolution

- The only public structs are the fixed-width descriptors `dpdf_column_t` and `dpdf_span_t`. The surface grows
  by adding functions.
- `DPDF_ABI_VERSION` (compile time) and `dpdf_abi_version()` (run time). 0 means unfrozen; a wrapper requires
  equality.
- The shared library exports `dpdf_*` and nothing else (hidden visibility plus a linker export list;
  `check_exports` tests it).

### 1.7 Process state

- The log level and the asset folder are process-global. Set both at **startup**, before the first parser.
- No call changes the process locale. No call changes the log level except `dpdf_set_log_level`.
- Until it is set, the log level is the logging library's default (every message to stderr). Call
  `dpdf_set_log_level` first.
- The asset folder (`cmap-resources`, `encodings`, `fonts`, `glyphs`) is found in this order:
  `dpdf_set_resources_dir`, the `DOCLING_PDF_RESOURCES` environment variable, `pdf_resources` beside the loaded
  library. It is read once, when the first parser is created.

### 1.8 C++ SDK

`include/docling_pdf.hpp`, namespace `docling_pdf`, C++20, header-only over `docling_pdf.h` and the standard
library; CMake target `docling_pdf_sdk`. Installed beside `docling_pdf.h`.

- **Wrappers.** `Source`, `Page`, `CellTable`, `ShapeTable` (both a `Table`) and `Image`: copy = retain,
  destructor = release. `Parser` and `Run` are move-only. Every wrapper has `close()` and `is_closed()`
  (§1.2).
- **Views.** `Column<T>` (`T` = `double`, `std::int32_t`, `std::uint8_t`), `TextColumn` (rows are
  `std::string_view`) and `SpanColumn<double>` (rows are `std::span<const double>`) **retain their owner**:
  a column stays valid after every wrapper is gone. A column is indexed (`[i]` unchecked, `at(i)` throws
  `invalid_argument`), has `size()` and `stride()`, and is a range with a random-access iterator that
  advances by `stride` bytes. `as_span()` exists only for scalar columns and only when `is_contiguous()`
  (`stride == sizeof(T)`); on a strided column it throws `invalid_argument`. `data()` (scalar columns only)
  is the address of row 0 as `const std::byte*`, NULL when empty, for building a strided array view
  (row `i` is `i * stride()` bytes further). Image pixels are a contiguous `Column<std::uint8_t>`.
- **Borrows.** A `std::string_view` or `std::span` row, `as_span()`, `data()` and a column's iterators borrow from
  the column object and are valid while it lives (plan §3 rule 2); a `Run` iterator borrows from its run.
  None of them can be taken from a temporary (the `&&` overloads are deleted), so
  `page.render(1.0).pixels().as_span()` does not compile: keep the column first. A scalar row is a copy
  and may come from a temporary.
- **ABI check.** The first call that creates a source or parser, or sets process state, compares
  `dpdf_abi_version()` with `DPDF_ABI_VERSION` and throws `internal` on a mismatch.
- **Run.** `for (const PageResult& r : run)` yields every result once; `next()` returns
  `std::optional<PageResult>`, empty at `DONE`. A fatal run throws `Error(fatal)` from `next()` and from the
  iterator's increment. A `PageResult` is true for a page; `page()` throws the page's error otherwise;
  `error()`, `document()` (`DocumentId`), `page_number()` (1-based).

### 1.9 Python

`docling_pdf._native` (nanobind, step 3c) binds the C++ SDK classes 1:1 under the names of this file; it is
not re-exported from `docling_pdf` until 4a. Stubs: `docling_pdf/_native.pyi` (from `nanobind.stubgen`), with
`py.typed`.

- **Names.** Classes, members, enums and enum values are the C++ names (`CellKind.word_cells`,
  `ErrorCategory.invalid_argument`). A zero-argument C++ accessor that is O(1) and has no side effect is a
  read-only property (`page.number`, `run.total`, `image.pixels`, `cells.r_x0`, `is_closed`); everything
  else is a method with the C++ name (`text()`, `x()`, `shapes()`, `next()`, `close()`). `DocumentId` is a
  plain `int`. `ParserOptions` become keyword arguments of `Parser(...)`.
- **Views.** Columns and pixels are read-only, zero-copy `memoryview`s (strided where the column is; never a
  hidden copy). Each view's owner holds an SDK column, which retains the table or image, so a view stays valid
  after every wrapper is closed or gone. `np.asarray(view)` is zero-copy. A `memoryview` cannot be copied
  (`copy.copy` raises `TypeError`).
- **Row views.** `CellTable[i]` (negative `i` counts from the end; `IndexError` out of range) and iteration
  give `Cell` row views. A table takes its columns once, on the first row access, and its row views share
  them; a row view stays valid after the table is closed. `ShapeTable` has columns only (row views come with
  4b's shape fields).
- **Wrappers.** `close()`, `is_closed` and `with` on `Source`, `Parser`, `Run`, `Page`, tables and `Image`;
  `close()` drops that wrapper's reference, later calls raise `Error(closed)`. `copy.copy`/`copy.deepcopy`
  of `Source`, `Page`, a table, `Image` or a `Cell` return a new wrapper over the same handle with its own
  close state; on `Parser` and `Run` they raise `TypeError` (move-only). Nothing pickles.
- **Run.** `for r in run` yields every `PageResult` once; `next()` returns `None` at `DONE`; a fatal run
  raises `Error(fatal)`. `PageResult`: `bool(r)`, `page` (raises the page's `Error`), `error`
  (`Error | None`), `document`, `page_number`.
- **GIL.** Released around native work: `Parser(...)`, `load`, `run`, `next`, `render`,
  `Source.from_file`/`from_bytes`, and `close()` or destruction of `Parser` and `Run` (which may join the
  workers); kept while Python is finalizing and for O(1) getters. `Parser` and `Run` serialise their calls:
  a `close()` from one thread waits for a call another thread is running. One page is still used by one
  thread at a time (§1.4).

## 2. Library

| C | C++ | Python | Rust (4a) | Parameters | Errors |
|---|---|---|---|---|---|
| `uint32_t dpdf_abi_version(void)` | `std::uint32_t abi_version()` | `abi_version() -> int` | | — | — |
| `dpdf_set_log_level(int32_t level, err)` | `void set_log_level(LogLevel)` (`info`, `warning`, `error`, `fatal`) | `set_log_level(level: LogLevel)` | | `DPDF_LOG_INFO 0`, `_WARNING 1`, `_ERROR 2`, `_FATAL 3` | `INVALID_ARGUMENT` (unknown level) |
| `dpdf_set_resources_dir(const char* utf8_path, err)` | `void set_resources_dir(const std::string& utf8_path)` | `set_resources_dir(utf8_path: str)` | | an existing directory | `INVALID_ARGUMENT` (NULL; or a parser was already created: the assets are loaded once per process), `IO` (not a directory) |

The log level is a plain process-global value that worker threads read; setting it while parsers run is a
benign race (backlog B8), so set it at startup.

## 3. Error

| C | C++ (`Error`) | Python (`Error`) | Returns |
|---|---|---|---|
| `dpdf_status dpdf_error_category(const dpdf_error_t*)` | `ErrorCategory category()` | `e.category: ErrorCategory` | the status code; `INVALID_ARGUMENT` for NULL |
| `const char* dpdf_error_message(const dpdf_error_t*)` | `const char* what()` | `str(e)` | UTF-8, NUL-terminated, valid until release; `""` for NULL |
| `dpdf_error_page_number(const dpdf_error_t*, bool* has_page, int32_t* page_number)` | `std::optional<int> page_number()` | `e.page_number: int \| None` | the 1-based page when `has_page`; `INVALID_ARGUMENT` for NULL |
| `void dpdf_error_release(dpdf_error_t*)` | (the SDK copies the error into the exception and releases it) | (copied into the exception) | — |

An error is owned by the caller alone; it has no `retain`.

## 4. Source

Immutable input bytes and an optional password.

| C | C++ (`Source`) | Python (`Source`) | Parameters | Errors | Lifetime |
|---|---|---|---|---|---|
| `dpdf_source_from_file(const char* utf8_path, const char* password_or_null, dpdf_source_t** out, err)` | `static Source from_file(const std::string& utf8_path, const std::optional<std::string>& password = {})` | `Source.from_file(utf8_path: str, password: str \| None = None)` | the file is read once, now | `IO` (missing or unreadable), `INVALID_ARGUMENT` (NULL) | — |
| `dpdf_source_from_bytes(const void* data, size_t size, const char* password_or_null, dpdf_source_t** out, err)` | `static Source from_bytes(std::span<const std::byte>, const std::optional<std::string>& password = {})` | `Source.from_bytes(data: bytes, password: str \| None = None)` (`bytes` only in 3c; GIL released for the copy) | the bytes are copied once, now; the caller's buffer may go afterwards | `INVALID_ARGUMENT` (NULL, `size == 0`) | — |
| `dpdf_source_retain` / `dpdf_source_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | | | Every parser that loads the source shares its bytes; the source may be released after the load. |

The password is passed to the PDF reader unchanged.

## 5. Parser

| C | C++ (`Parser`, move-only) | Python (`Parser`) | Parameters | Errors |
|---|---|---|---|---|
| `dpdf_parser_create(int32_t threads, int32_t max_pending_results, bool renderable, dpdf_parser_t** out, err)` | `explicit Parser(const ParserOptions& = {})`; `ParserOptions{int threads = 4; int max_pending_results = 32; bool renderable = false;}` (today's Python defaults) | `Parser(threads=4, max_pending_results=32, renderable=False)` | `threads ≥ 1` workers; at most `max_pending_results ≥ 1` finished pages wait for the consumer; `renderable` keeps what `dpdf_page_render` needs (embedded font programs) | `INVALID_ARGUMENT` (`threads < 1`, `max_pending_results < 1`), `IO` (asset folder missing) |
| `dpdf_parser_load(dpdf_parser_t*, const dpdf_source_t*, uint64_t* doc, err)` | `DocumentId load(const Source&)` | `load(source: Source) -> int` | returns the document id | `PASSWORD`, `DAMAGED`, `UNSUPPORTED`, `IO`, `UNKNOWN`; `INVALID_ARGUMENT` (after the run was created) |
| `dpdf_parser_page_count(const dpdf_parser_t*, uint64_t doc, int32_t* count, err)` | `int page_count(DocumentId)` | `page_count(doc: int) -> int` | | `INVALID_ARGUMENT` (unknown doc) |
| `dpdf_parser_retain` / `dpdf_parser_release` | destructor, `close()` | `close()`, `with`; `copy` raises `TypeError` | | The last release stops and joins the workers. A run retains its parser. |

The decode options are fixed in 3b: the engine defaults, with word and line cells created. Per-request options
come in 4a.

## 6. Run

One run per parser in 3b. It covers every page of every loaded document; selection, cancel and unload come
in 4a.

| C | C++ (`Run`, move-only) | Python (`Run`) | Parameters | Errors |
|---|---|---|---|---|
| `dpdf_run_create(dpdf_parser_t*, dpdf_run_t** out, err)` | `Run Parser::run()` | `Parser.run() -> Run` | starts the workers; retains the parser | `INVALID_ARGUMENT` (a second run), `FATAL` |
| `dpdf_run_total(const dpdf_run_t*, int64_t* total)` | `std::int64_t total()` | `total: int` (property) | pages the run will deliver | `INVALID_ARGUMENT` (NULL) |
| `dpdf_run_next(dpdf_run_t*, int32_t* state, uint64_t* doc, int32_t* page_number, dpdf_page_t** page, err)` | `std::optional<PageResult> next()`; `begin()`/`end()` | `next() -> PageResult \| None`; `for r in run` | blocks for the next result; single consumer | see below |
| `dpdf_run_retain` / `dpdf_run_release` | destructor, `close()` | `close()`, `with`; `copy` raises `TypeError` | | |

`state` after `dpdf_run_next`:

| State | Status | Out-parameters |
|---|---|---|
| `DPDF_RUN_PAGE` (1) | `OK` | `doc`, `page_number` (1-based), `*page` a new handle |
| `DPDF_RUN_PAGE_ERROR` (2) | `OK` | `doc`, `page_number`; `*err` (if `err` is not NULL) the page error, `UNKNOWN` with the page number; `*page` NULL |
| `DPDF_RUN_DONE` (3) | `OK` | the run delivered every page; later calls return `DONE` again |
| `DPDF_RUN_FATAL` (4) | `FATAL` | `*err` names the cause; the run is over |

Pages arrive in completion order; with `threads = 1` that is document order.

## 7. Page

| C | C++ (`Page`) | Python (`Page`) | Parameters | Errors |
|---|---|---|---|---|
| `dpdf_page_number(const dpdf_page_t*, int32_t*)` | `int number()` | `number: int` | 1-based | `INVALID_ARGUMENT` (NULL) |
| `dpdf_page_is_renderable(const dpdf_page_t*, bool*)` | `bool is_renderable()` | `is_renderable: bool` | the parser's `renderable` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_page_table(const dpdf_page_t*, int32_t kind, dpdf_table_t** out, err)` | `CellTable cells(CellKind)` (`char_cells`, `word_cells`, `line_cells`); `ShapeTable shapes()` | `cells(kind: CellKind) -> CellTable`; `shapes() -> ShapeTable` | `DPDF_TABLE_CHAR_CELLS 1`, `_WORD_CELLS 2`, `_LINE_CELLS 3`, `_SHAPES 4` | `INVALID_ARGUMENT` (unknown kind), `MISSING_CONTENT` (the cells were not created) |
| `dpdf_page_render(const dpdf_page_t*, double scale, dpdf_image_t** out, err)` | `Image render(double scale)` | `render(scale: float) -> Image` | `scale` in multiples of 72 ppi | `INVALID_ARGUMENT` (`scale` not finite or ≤ 0), `MISSING_CONTENT` (not renderable) |
| `dpdf_page_intersects(const dpdf_page_t*, double x0, double y0, double x1, double y1, uint32_t content_mask, bool* out, err)` | `bool intersects(const Rect&, ContentMask)`; `Rect{x0, y0, x1, y1}`; `ContentMask::chars`, `shapes`, `bitmaps`, combined with `\|` | `intersects(box: Rect, mask: ContentMask) -> bool`; `Rect(x0, y0, x1, y1)`; `ContentMask` is a flag enum (`\|`) | a box in the cell frame; `DPDF_CONTENT_CHARS 1`, `_SHAPES 2`, `_BITMAPS 4` | `INVALID_ARGUMENT` (mask 0 or unknown bits) |
| `dpdf_page_retain` / `dpdf_page_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | | |

## 8. Tables and columns

```c
typedef struct dpdf_column_t {
    const void* data;     /* first element; NULL when length == 0 */
    int64_t     length;   /* rows */
    int64_t     stride;   /* bytes between rows; a multiple of the element size */
    int32_t     dtype;    /* DPDF_DTYPE_* */
    int32_t     reserved; /* 0 */
} dpdf_column_t;
typedef struct dpdf_span_t { const void* data; int64_t length; } dpdf_span_t;
```

Row `i` of a column is at `(const char*)data + i * stride`. A column is **not** contiguous in general: the
cell columns are strided views over the stored cells (stride = the size of one stored cell), so nothing is
copied.

| dtype | Code | Row element |
|---|---:|---|
| `DPDF_DTYPE_F64` | 1 | `double` |
| `DPDF_DTYPE_I32` | 2 | `int32_t` |
| `DPDF_DTYPE_U8` | 3 | `uint8_t` (0 or 1 for flags) |
| `DPDF_DTYPE_SPAN_UTF8` | 4 | `dpdf_span_t` over UTF-8 bytes |
| `DPDF_DTYPE_SPAN_F64` | 5 | `dpdf_span_t` over `double`s |

| C | C++ (`Table`, `CellTable`, `ShapeTable`) | Python (`Table`, `CellTable`, `ShapeTable`) | Errors |
|---|---|---|---|
| `dpdf_table_row_count(const dpdf_table_t*, int64_t* rows)` | `std::size_t size()` | `len(t)` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_table_column(const dpdf_table_t*, const char* field, dpdf_column_t* out, err)` | `template<T> Column<T> column(const std::string& field)`; the typed accessors below | `column(field: str) -> memoryview` (scalar fields); the typed properties below | `INVALID_ARGUMENT` (unknown field for the kind; C++ also: `T` does not match the dtype) |
| `dpdf_table_retain` / `dpdf_table_release` | copy / destructor, `close()`; every view retains its table | `copy.copy`/`copy.deepcopy`, `close()`, `with` | |

### 8.1 Cells (`CHAR_CELLS`, `WORD_CELLS`, `LINE_CELLS`)

| Field | dtype | C++ (`CellTable`) | Python (`CellTable`; row view `Cell`) | Meaning | Since |
|---|---|---|---|---|---|
| `r_x0`, `r_y0` … `r_x3`, `r_y3` | F64 | `Column<double> r_x0()` … `r_y3()` | `r_x0` … `r_y3`: `memoryview` (`d`); `Cell.r_x0` …: `float` | the four corners of the cell's quadrilateral, in PDF points, in the page frame (origin bottom-left of the page boundary, after `/Rotate`) | 3b |
| `rendering_mode` | I32 | `Column<std::int32_t> rendering_mode()` | `rendering_mode`: `memoryview` (`i`); `Cell.rendering_mode`: `int` | the PDF text rendering mode (0–7); −1 when the content stream never set one (`Tr`) | 3b |
| `left_to_right` | U8 | `Column<std::uint8_t> left_to_right()` | `left_to_right`: `memoryview` (`B`); `Cell.left_to_right`: `bool` | 1 for left-to-right text | 3b |
| `text` | SPAN_UTF8 | `TextColumn text()` | `text() -> list[str]`; `Cell.text`: `str` | the cell text | 3b |

### 8.2 Shapes (`SHAPES`)

One row per flattened subpath.

| Field | dtype | C++ (`ShapeTable`) | Python (`ShapeTable`) | Meaning | Since |
|---|---|---|---|---|---|
| `x`, `y` | SPAN_F64 | `SpanColumn<double> x()`, `y()` | `x()`, `y()` `-> list[memoryview]`, one per row, sharing one owner | the subpath's point coordinates, in the page frame | 3b |

## 9. Image

| C | C++ (`Image`) | Python (`Image`) | Parameters | Errors |
|---|---|---|---|---|
| `dpdf_image_info(const dpdf_image_t*, int32_t* width, int32_t* height, int64_t* stride, int32_t* format)` | `int width()`, `int height()`, `std::int64_t stride()`, `PixelFormat format()` (`rgba8`) | `width`, `height`, `stride`, `format: PixelFormat` | `format` is `DPDF_PIXEL_RGBA8` (1): 8-bit RGBA, straight alpha, rows top to bottom in display orientation, `stride = width * 4` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_image_pixels(const dpdf_image_t*, const uint8_t** data, size_t* size)` | `Column<std::uint8_t> pixels()` (contiguous: `as_span()`) | `pixels: memoryview`, shape `(height, width, 4)`, strides `(stride, 4, 1)` | `size = stride * height`; valid while the image is retained | `INVALID_ARGUMENT` (NULL) |
| `dpdf_image_retain` / `dpdf_image_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | | |

An image is independent of its page.

## 10. Conformance

`tests/conformance/slice.tsv` runs through every language (C: `tests/c/c_consumer.c`; C++: `tests/cpp/test_sdk_conformance.cpp`;
Python: `tests/test_unit_native_conformance.py`; Rust 4a). Inputs are committed: `slice.pdf` (two pages; page 1 "Hello world" in Helvetica 12, a filled
black rectangle and a stroked line; page 2 `/Rotate 90` with one word) and `not_a_pdf.bin`, written by
`make_fixtures.py`.

Format: tab-separated `file  verb  args  expected  tolerance`; `#` starts a comment, `-` is an empty field;
within a field, values are separated by spaces or commas. Numbers use `.` and are read in the C locale.

| Verb | Args | Expected | Checks |
|---|---|---|---|
| `abi_version` | — | version | `dpdf_abi_version()` equals the header's |
| `log_level` | level | status | the level is validated |
| `resources_dir` | a folder below the fixture dir, or `late` | status | a non-directory is `io`; any call once a parser exists is `invalid_argument` |
| `parser_create` | threads, max_pending_results | status | boundary validation |
| `load_error` | — | status | typed load error |
| `page_count` | — | count | load, page count |
| `source_bytes` | — | count | `from_bytes` copies (the caller's buffer is cleared before the load) |
| `run_total` | — | count | `dpdf_run_total` |
| `run_order` | threads | page numbers | 1-based identity, completion order, end of run as `DONE` |
| `rows` | page, table | rows | row count |
| `text` | page, table, row | text | a text span |
| `f64` / `i32` / `u8` | page, table, row, field | value | one field |
| `column` | page, table, field | every row's value | a multi-row, non-unit-stride column read through its stride |
| `points` | page, `shapes`, row, `x`\|`y` | values | a shape's point list |
| `bad_field` | page, table, field | status | unknown field |
| `intersects` | page, `chars`\|`shapes`\|`bitmaps`, x0, y0, x1, y1 | 0 or 1 | `dpdf_page_intersects` |
| `render` | page, scale | width, height, stride | image layout |
| `pixel` | page, scale, x, y | r, g, b, a | one pixel (no cross-platform image hash) |
| `render_unrenderable` | page, scale | status | `renderable = false` gives `missing_content` |
| `view_after_release` | page, table, field | the field and text of row 0 | a column stays valid after its page, run, parser and source are released, while its table is retained. C++: the column, the text column and the page's render pixels, read in full after `close()` and every wrapper is gone |

C++ also runs `closed` (no row): calls on a closed or moved-from wrapper throw `closed`, while copies and
views stay valid.

Tables are `char`, `word`, `line`, `shapes`. Tolerances are absolute.

## 11. Not yet specified

Plan §14: `PageRequest`, per-request decode options, page selection, cancel, unload, `page_count(Source)`,
`document_info`, the log callback (4a); geometry, every other table and field, `text(mode)`, `shape_lines`,
`connected_shape_bounds`, timings, diagnostics (4b); `RenderConfig`, `RenderContext`, eager render, other pixel
formats, `EncodedImage` (4c); `DocumentInfo` (4d); the editor (4e, 4f).

The log callback, when it comes (4a), is serialised across threads, must not call any `dpdf_` function, and must
not block on a lock that a thread calling `dpdf_` might hold.
