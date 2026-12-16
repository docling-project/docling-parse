# docling-pdf API specification

**Status: UNFROZEN until `1.0.0` (ABI 1). ABI version 0 in every 0.x release (§1.6).**
This file is the one list of the public surface (plan §3).
The C header (`include/docling_pdf.h`), the C++ SDK (`include/docling_pdf.hpp`), the Python stubs
(`docling_pdf/_native.pyi`) and the Rust crate (`rust/docling-pdf`)
are checked against it in review. Steps 3b and 4a cover the vertical slice and the parser slice of plan §14,
4b.1 the page content tables and geometry in C and C++, 4b.2 the page text, the shape queries and the decode
options in C and C++, 4b.3 all of it in Python, 4b.4 in Rust, 4c.1 the render config, the native crop and the
eager render in C and C++, 4c.2 the encoded images in C and C++, 4c.3 both in Python, 4c.4 both in Rust, 4d.1 the
`DocumentInfo` handle with its parser sections (language, XMP, `marked`, outline) in C and C++ (§5.1, §8.7), 4d.2 its
editor-read sections (version, encryption, page labels, viewer settings, the info dictionary, named and open
destinations, attachments, scripts) in C and C++ (§5.1, §8.8–§8.12), 4d.3 all of `DocumentInfo` in Python, 4d.4 in
Rust, 4e.1 the `PdfEditor` handle without its edits (open, `page(n)`, `info()`, `source()`, `to_bytes()`, the output
options, raw objects) in C and C++ (§11), 4e.2a its page edits, `append` and `overlay_page` in C and C++ (§11),
4e.2b and 4e.2c its other edits, reads and page views in C and C++, 4e.3 the editor in Python, 4e.4 in Rust (§11),
4f.1 passwords (§4), output encryption (§11), XMP text (§5.1, §11) and the encoded image's name (§9) in C and C++,
4f.2 the JSON dictionaries, typed outline and form specs, contents pages and images and 4f.3 the write to a path in
C and C++ (§11), 4f.4 all of 4f in Python, 4f.5 in Rust; §12 lists what is not specified yet.

ABI version 0 cannot tell two development builds or two 0.x minors apart: the version check passes for any pair.
Until the freeze (ABI 1, `1.0.0`) a wrapper ships with, and is tested against, the library it was built with (the
wheel bundles both); §1.6 has the rules of the 0.x releases.

Each entry has one row per language. Columns not yet built say so.

## 1. Conventions

### 1.1 Numbering

- Pages are **1-based** in every input, output and error. The engine's 0-based page offsets are converted once,
  in the C ABI.
- Table rows are **0-based**, in every language.
- There is no page-0 or page-minus-one sentinel. The end of a run is the state `DPDF_RUN_DONE`. "This error
  names no page" is `has_page = false`.

### 1.2 Ownership

- Every handle is reference-counted, except three with one owner and no `retain` (L244, IC10): the caller-owned
  builders `dpdf_request_t` and `dpdf_render_config_t` (§6.1, §7) and `dpdf_error_t` (§1.3), each freed by its one
  `release`. A create, open or `next` call returns a handle with count 1.
  `dpdf_<type>_retain` adds a reference and `dpdf_<type>_release` drops one; the last release frees it.
  Both may be called from any thread. Releasing NULL does nothing.
- A **view** (a `dpdf_column_t`, the spans it points to, image pixels, an error message) is valid while its
  owner is retained:

  | View | Owner |
  |---|---|
  | `dpdf_column_t` and its spans | the `dpdf_table_t` it came from (the table co-owns the page content; the shape bounds, the timing rows and a box table's rows are the table's own) |
  | `dpdf_page_text` | the `dpdf_page_t` (it builds and keeps the text of each mode on its first call) |
  | `dpdf_image_pixels` | the `dpdf_image_t` |
  | `dpdf_encoded_image_bytes`, `dpdf_encoded_image_name` (4f.1) | the `dpdf_encoded_image_t` (it owns a copy of the bytes) |
  | `dpdf_error_message` | the `dpdf_error_t` |
  | `dpdf_document_info_language`, `dpdf_document_info_xmp`, `dpdf_document_info_xmp_text` (4f.1) | the `dpdf_document_info_t` (a snapshot that owns its strings and rows; a table of it retains it) |
  | `dpdf_source_bytes` | the `dpdf_source_t` (4e.1) |

- The JSON text of `dpdf_editor_get_object`, `dpdf_editor_trailer` and `dpdf_editor_root_object` (4e.1, b10) is the
  caller's: a NUL-terminated `char*` freed with `dpdf_text_release` (NULL does nothing).
- A page, document info or source an editor returned outlives the editor (4e.1, b5): none holds a reference to it.

- A document info outlives the document (`dpdf_parser_unload`), the run, parser and source it came from (4d.1).
- A page, table, image or encoded image outlives the run, parser and source it came from; an encoded image also
  outlives its page.
- A binding that exports a view retains its owner for the view's lifetime. `close()` on a wrapper releases
  only that wrapper's reference; later calls on it fail with `CLOSED` (C++: every wrapper; a moved-from
  wrapper is closed too).

### 1.3 Errors

Every function returns a `dpdf_status` (an `int32_t`; the C enum type never crosses), except
`dpdf_abi_version`, `dpdf_version`, the `retain`/`release` functions, `dpdf_error_category` and `dpdf_error_message`, which
cannot fail on a handle the caller holds. No C++ exception crosses the boundary.

The last parameter of a fallible call is `dpdf_error_t** err`, which may be NULL. On failure `*err` is a new
error the caller releases with `dpdf_error_release`; on success `*err` is NULL, with one exception: `dpdf_run_next`
returns `OK` with `*err` set when the result is a page error (state `DPDF_RUN_PAGE_ERROR`, §6.2). If the error itself cannot be
allocated, the status is still returned and `*err` is NULL. A few getters that can fail only on a NULL
argument have no `err` parameter.

| Code | Name | Category | C++ `ErrorCategory` | Python `ErrorCategory` | Rust `ErrorKind` |
|---:|---|---|---|---|---|
| 0 | `DPDF_OK` | — | — | — | — |
| 1 | `DPDF_ERR_PASSWORD` | load: encrypted, password missing or wrong | `password` | `ErrorCategory.password` | `Password` |
| 2 | `DPDF_ERR_DAMAGED` | the file cannot be repaired (load; a DocumentInfo section; an image's samples that do not decode, `dpdf_page_decoded_image`) | `damaged` | `ErrorCategory.damaged` | `Damaged` |
| 3 | `DPDF_ERR_UNSUPPORTED` | a feature the reader does not implement (load; a DocumentInfo section; `dpdf_page_decoded_image` of a 16-bit or `/Lab` image) | `unsupported` | `ErrorCategory.unsupported` | `Unsupported` |
| 4 | `DPDF_ERR_IO` | file missing or unreadable; asset folder missing | `io` | `ErrorCategory.io` | `Io` |
| 5 | `DPDF_ERR_UNKNOWN` | load, page or DocumentInfo section failure without a finer category | `unknown` | `ErrorCategory.unknown` | `Unknown` |
| 6 | `DPDF_ERR_OVER_LIMIT` | a page over a cap (5c part 1, L205 (1)): form XObjects nested deeper than 8 levels (Q104, L255), `max_num_lines`, `max_num_bitmaps` (§6.1) | `over_limit` | `ErrorCategory.over_limit` | `OverLimit` |
| 10 | `DPDF_ERR_INVALID_EDIT` | an edit the editor refuses: a `read_only` editor (4e.1); an edit that cannot apply (4e.2) | `invalid_edit` | `ErrorCategory.invalid_edit` | `InvalidEdit` |
| 11 | `DPDF_ERR_STALE_HANDLE` | a read of an editor page view (4e.2b, §11), or its use as an edit's source page (4e.2c), after its editor's page list changed (a page removed or moved, one inserted before the last) | `stale_handle` | `ErrorCategory.stale_handle` | `StaleHandle` |
| 12 | `DPDF_ERR_WRITE` | writing the document failed (`to_bytes`, `source()` of an edited document; 4f: to a path) | `write` | `ErrorCategory.write` | `Write` |
| 20 | `DPDF_ERR_INVALID_ARGUMENT` | a NULL, out-of-range or ill-timed argument; a number outside its value set (§11, Q84) | `invalid_argument` | `ErrorCategory.invalid_argument` | `InvalidArgument` |
| 21 | `DPDF_ERR_MISSING_CONTENT` | the content was not produced (e.g. render on a non-renderable page) | `missing_content` | `ErrorCategory.missing_content` | `MissingContent` |
| 22 | `DPDF_ERR_CLOSED` | a call on a closed wrapper (C++ and Python; the C ABI never returns it) | `closed` | `ErrorCategory.closed` | — (ownership rules out a closed handle; a 22 maps to `Internal`) |
| 23 | — | unused (5c part 1, L204 (3)): a cancelled run ends quietly (§6), with status `OK` | — | — | — |
| 24 | `DPDF_ERR_FATAL` | the run failed outside a page; it is over | `fatal` | `ErrorCategory.fatal` | `Fatal` |
| 25 | `DPDF_ERR_INTERNAL` | anything unclassified, including out of memory | `internal` | `ErrorCategory.internal` | `Internal` |

An error carries a category (its status code), a UTF-8 message, and a page number when it names a page. The
message texts are not frozen (5c part 3, Q103, L252): they may change in any release, also those this spec quotes;
a caller tells errors apart by the category and the page number.

**C++.** Every non-OK status becomes an exception of its category's type, all derived from
`docling_pdf::Error : std::exception`, which has `category()` (`ErrorCategory`, the codes above), `what()` (the
message) and `std::optional<int> page_number()`: `PasswordError` (with `bool password_supplied()`: the source
carried a password, so it was wrong), `DamagedError`, `UnsupportedError`, `IoError`, `UnknownError`, `OverLimitError`,
`InvalidArgumentError`, `MissingContentError`, `ClosedError`, `FatalError`, `InternalError`,
and (4e.1) `InvalidEditError`, `StaleHandleError`, `WriteError`. The SDK throws the type itself, also when it
rethrows a stored page error (`PageResult::page()`), so `catch (const DamagedError&)` works; it converts on its
own side: no exception crosses the library boundary.

**Python.** The base `docling_pdf._native.Error(RuntimeError)` has `category` (`ErrorCategory`),
`page_number` (`int | None`) and `str(e)` = the message. Each category raises its own subclass, with the C++
names: `PasswordError` (with `password_supplied: bool`), `DamagedError`, `UnsupportedError`, `IoError` (not the
builtin `IOError`, an alias of `OSError`), `UnknownError`, `OverLimitError`, `InvalidArgumentError`, `MissingContentError`,
`ClosedError`, `FatalError`, `InternalError`, and the three edit categories (4e.3)
`InvalidEditError`, `StaleHandleError`, `WriteError`. A stored page error (`PageResult.error`, raised by `PageResult.page`) has its page-error category's class. The Python
editor `docling_pdf.PdfEditor` and `docling_pdf.compat.pypdf` raise them too (5c part 2, Q69): the v7
`pdf_errors` family is gone, and the README's migration notes map its names to these. Argument conversion errors stay `TypeError` (for
example a log level outside `LogLevel`, which therefore never reaches `dpdf_set_log_level`).

**Page errors.** A page error has a category and the 1-based page number. The category (5c part 1, L190): a qpdf
error by its code (`DAMAGED`, `UNSUPPORTED`, `IO`), an object the page needs that is missing from the file
`DAMAGED`, out of memory `INTERNAL`, any other cause `UNKNOWN`; the editor's `page(n)` uses the same rule.
A form XObject that draws itself, directly or through other forms, fails its page as `DAMAGED`; forms nested
deeper than 8 levels fail it as `OVER_LIMIT` (L188 (1), L205 (2); 32 until Q104, L255: 8 levels fit a 1 MB
Windows thread with Type 3 glyphs and tiling cells inside, and real documents nest at most 4). This holds wherever
the form is drawn: page content, an annotation appearance, a Type 3 glyph, a tiling cell or a soft-mask group. Its
message is the engine's and names the same 1-based page ("Error decoding page 1 of …", since 4a.1; plan §10).

### 1.4 Threads, blocking and memory

- `retain` and `release` may be called from any thread.
- A parser and its runs are used by one thread at a time, with two exceptions: `dpdf_run_cancel` and
  `dpdf_run_cancel_document` may be called from any thread, also while another thread is inside
  `dpdf_run_next` on the same run (a blocked `next` wakes); and the last release of a run or parser may come
  from any thread. Releasing a handle while another thread is inside a call **on that handle** is a caller
  error in C; the C++ SDK and Rust rule it out by ownership, Python serialises it.
- Different pages may be read and rendered concurrently.
- One page may be used by any number of threads at once (4c.1, b9): rendered at any configs, its text, tables and
  queries read. A render builds its own renderer and reads the page's render instructions without writing them (a
  render at another scale than the page's decode decodes a JPEG or JPEG 2000 image again into its own copy, §7); the
  process-wide caches it uses (the system font resolver and FreeType's system-font cache) take their locks; the eager image is shared read-only. Certified under
  TSan by `tests/cpp/test_run_lifecycle.cpp` (four threads on one page, after four workers rendered eagerly).
  Python follows it (4c.3, §1.9), and Rust's `Page` is `Clone + Send + Sync` (4c.4, §1.10). The page's one mutable
  state is `dpdf_page_crop`'s slot (5c part 2, L194): a lock in the page serialises the crops that render into it
  (the cut runs outside it, from a shared buffer that survives a replacement), so two threads cropping at two scales
  render in turn and are correct but slow, as 7.28.0's `_scaled_image`; `tests/cpp/test_sdk_conformance.cpp` and
  `test_crop_on_two_threads` crop one page from two threads at two scales.
- One page's encoded images may be built by several threads at once (`dpdf_page_encoded_image`): the call reads the
  finished page's image item (its stream buffers are shared read-only) and builds the bytes into its own handle, a
  copy or a JPEG encode with its own encoder state. Certified under TSan in 4c.4 (a scratch case: four threads
  build every encoded image of one page while two of them also render it and read its text, 200 iterations over
  `images.pdf`, `content.pdf` and `slice.pdf`; a shared write on that path is caught). Python still keeps the GIL
  there (4c.3 D3).
- One page's decoded images may be built by several threads at once (`dpdf_page_decoded_image`, 5c part 2): as
  `dpdf_page_encoded_image`, the call reads the finished page's image item and decodes into its own buffer; nothing
  is kept on the page.
- Tables and images are read-only; any number of threads may read one concurrently.
- `dpdf_parser_document_info` may also be called from another thread than the one using the parser, including while
  that thread is inside `dpdf_run_next` (b2): it checks the document under the parser's bookkeeping lock and builds
  under the document's lock, which the workers take to copy a page out. A document info is read-only and may be read
  by any number of threads. Certified under TSan by `tests/cpp/test_run_lifecycle.cpp` (4d.2, b16: three threads,
  two on one document, call it while the owner consumes a run of both documents).
- `dpdf_page_text` may be called concurrently on one page: the text of each mode is built once, under
  `std::call_once` (b2).
- An editor (4e.1, b3) may be called from any number of threads: each call takes the editor's one lock, so the calls
  on one editor run one at a time (a call waits while another runs, also a long write). `dpdf_editor_page` decodes
  and finalizes the page under that lock (b5); the page it returns is **detached**: it holds nothing of the editor
  and is used as a run's page (any number of threads, §7), while the editor edits, decodes and writes, and after
  its release. So are a document info and a source it returned. Releasing an editor while another thread is inside
  a call on it is a caller error in C, as for every handle. Certified under TSan by
  `tests/cpp/test_run_lifecycle.cpp` (`editor_pages_detached`: one thread renders and reads a page taken from the
  editor while another sets output options, decodes pages, reads `info()` and writes `to_bytes()`, and a third asks
  `page_count` and `is_modified`; a call without the editor's lock is caught).

**Which calls block.** On the calling thread: the first `dpdf_parser_create` of the process (it loads the font
tables); `dpdf_parser_load` and `dpdf_page_count` (the PDF reader parses the file structure, not the pages);
`dpdf_run_next` (until a result arrives or the run ends); the first `dpdf_table_column` of a span field (`text`,
the other string fields, `x`, `y`, `dash_array`) or of the shape bounds on a table (it builds that column's index
or the bounds once per table, under `std::call_once`, so concurrent first reads are safe; b3); the first
`dpdf_page_text` of a mode on a page (it lays the text out once and keeps it, under `std::call_once`; b2; every
later call is O(1)); `dpdf_page_shape_lines` and `dpdf_page_connected_shape_bounds` (they walk the page's shape
instructions on every call and copy the boxes into a new table; the connected bounds are quadratic in the number of
shapes); `dpdf_page_table` of
`TIMINGS` (it copies the page's few dozen timing rows); `dpdf_page_render` and `dpdf_page_render_with_config` (they
render now and convert the canvas to RGBA8, unless the config matches the page's eager render, §7; a crop renders the
whole page, then copies the region; `dpdf_page_crop` renders only on a slot miss, under the page's lock, §7); the first render of the process, caller-side or eager, also builds the
process-wide system font index once); `dpdf_page_encoded_image` (it builds the bytes on every call: a copy of
the stored or defiltered bytes, or a JPEG encode for a Flate image and for a JPEG whose `/Decode` or colour
space needs correcting, §9). An eager render runs in the worker, before the page is queued. A run's last release, a parser's
last release, a new run or a load after a finished run, and `dpdf_parser_unload` wait for the worker threads to
finish the pages they are decoding. `dpdf_run_create` starts the workers and returns; `cancel` returns at once.
`dpdf_parser_document_info` builds the whole snapshot now (b2: no laziness, no cache, nothing at load): it reads the
catalog, the trailer's `/Info`, the `/Metadata` stream, the outline and the named and open destinations with each target
page's dictionary (for the destination geometry), the page labels, the attachments' file specifications (not their
bytes), the scripts and the structure tree (`/MarkInfo /Marked` and the tree's JSON text, 5b.1), but decodes no page; it waits while a worker copies a page out of the same
document. The editor (4e.1): `dpdf_editor_open` reads the file structure (with `strict`, every page's content too);
`dpdf_editor_page` decodes the page now; `dpdf_editor_info` builds a snapshot as `dpdf_parser_document_info`;
`dpdf_editor_to_bytes` writes the whole document unless nothing changed since its last write (the written bytes are
kept until the next edit), and so does `dpdf_editor_source` of an edited document; the first edit copies the
document; the raw-object calls walk at most `depth` levels. Its cost is the legacy `get_annotations()`'s: on the regression corpus at most about 0.9 s, on
`PDF32000_2008.pdf`, nearly all of it the structure tree (scoping F5).
Every other call is O(1) or O(rows of one column).

**What a page computes on access** (5c part 3; `audit-6b` §5). The worker does the whole decode before it delivers
the page: the cells, shapes, image placements (with their samples when `renderable` or `keep_image_bytes`), widgets,
links, annotations, the render instructions and the eager render. Everything else is computed on the call, from what
the page holds; none of it needs the document, run, parser or source still loaded.

| Call | Computed | Kept | Result |
|---|---|---|---|
| a page table (`cells`, `shapes`, `images`, `widgets`, `hyperlinks`, `annotations`) | on the call, O(1) | — | a table over the page's rows (it co-owns them) |
| `timings()` | on the call | — | a copy of the page's timing rows |
| a scalar column (`x0`, …) | on the call, O(1) | — | a view (strided for the cells; Python a zero-copy `memoryview`) |
| a string column (`text`, `font_name`, …; C, C++, Rust) | its index on the first read | by the table | spans over the page's strings |
| a string column in Python (`text()`, `font_name()`, …) | as above | by the table | a new `list[str]` on every call |
| the shape bounds (`x0` … `y1` of `SHAPES`) | on the first read | by the table | four contiguous columns |
| `shape_lines`, `connected_shape_bounds` | on every call | — | a new box table |
| `text(mode)` | on the first call of the mode | by the page | C: a span the page owns; C++, Python, Rust: a copy per call |
| `render(scale)`, `render(config)` | on every call, unless the config gives the eager image (§7) | — | a new image (the eager image shares the page's buffer) |
| `crop(rect, scale)` | the eager image at the eager scale; else one render per new scale | the slot, by the page: one page image until `release_render_cache`, a crop at another scale or the page's last release | a copy of the region |
| `encoded_images()`, `encoded_image(i)` | on every call (a Flate image is JPEG-encoded each time) | — | a new handle with its own bytes |
| `decoded_image(i)` | on every call | — | a new image |
| `Image.to_pil()` (Python) | on the call, no copy | — | a PIL image over the image's pixels, retaining it |

**When memory is released.** Page content (cells, shapes, render instructions) lives while a page, table or
column of it is retained; nothing a run delivered depends on the run, parser, source or document staying
loaded. Results finished but not yet consumed are freed by `cancel` (all), `cancel_document` (that document's)
and the run's last release. A document's parsed structure is freed by `dpdf_parser_unload` or the parser's last
release; the source bytes when the source and every parser that loaded it are released. An image is independent
of its page. A page's eager image is one buffer, shared by the page and every `Image` of it, and freed with the
last of them. `dpdf_page_crop`'s slot holds one more page image (`width × height × 4` bytes at the slot's scale) until
`dpdf_page_release_render_cache`, a crop at another scale (which replaces it) or the page's last release; a
`dpdf_parser_unload` does not reach it (L194, Q72).

**Returning freed memory to the system** (5c part 1, L184 (3), L195 (1)). The parser option
`release_native_memory_every_n_pages` (§5; default 0, off) asks the allocator to return freed heap pages to the
system after every n-th page the parser decodes, counted within each run (the count restarts with every run):
glibc `malloc_trim(0)`, macOS `malloc_zone_pressure_relief`, Windows `HeapCompact` on the process heap; elsewhere
nothing. It is **process-wide**: it trims the whole process's heap, not only this library's, and it runs on the
worker that finished the page. It changes no output.
What it gains (measured on Linux, glibc, the four longest bo767 documents): on a long, heavy document it lowered
the peak resident size by 7–16 %, the memory still held at the end of the run by a third to four fifths (n = 128
to 16), and after `unload` by up to nine tenths; on the other documents the peak changed by less than 10 %. It cost at most a few
percent of wall time. The default stays 0.

### 1.5 Strings and paths

UTF-8 throughout. Inputs are NUL-terminated `const char*`. Table text is `{data, length}` (`dpdf_span_t`) and is
**not** NUL-terminated. So a C++ or Python editor string argument that reaches C as such a `const char*` (a field
value or name, an outline title, metadata, drawn text, an attachment name, a lookup name, …) with a NUL byte is
`INVALID_ARGUMENT` rather than cut there (L132), as are passwords and paths. The Python `PdfEditor` raises what the
native method raises for a refused argument (`InvalidArgumentError`, `InvalidEditError`; 5c part 2). Inputs that carry their length
keep a NUL, as before 4f: the XMP text (`set_xmp_metadata_text`) and strings inside the JSON dictionaries
(`add_annotation`, `set_viewer_preferences`, so `add_uri` too). Rust refuses a NUL in any string (`InvalidArgument`).
Before 4f the Python editor kept the NUL.

### 1.6 ABI evolution

- **The 0.x releases** (L290, L312). docling-pdf is released as `0.x` until `1.0.0`, which freezes ABI 1;
  `DPDF_ABI_VERSION` is `0` in every 0.x release. Within one 0.x minor (`0.1.0` and its patch releases) the rules of
  this section apply: where they say "within ABI 1", read also "within one 0.x minor". A new 0.x minor may break the
  ABI. The ABI number cannot tell one 0.x minor from another: the guard against a library of another minor is the
  shared library's file name, one per minor (from the packaging step on); the Python wheels bundle their own library.
- The public structs are the fixed-width descriptors `dpdf_column_t` and `dpdf_span_t`, which the library fills,
  and the editor's three input structs `dpdf_outline_item_t`, `dpdf_field_changes_t` and `dpdf_picture_t` (§11),
  which the caller fills. The surface grows by adding functions, and an input struct by members appended at its end.
- **`struct_size`** (5c part 3, Q85, L244). Each of the three input structs has `uint32_t struct_size` as its first
  member: the caller sets it to `sizeof` the struct of the header it was compiled with (the C++ SDK and Rust set it
  themselves, Python through the C++ SDK). A size smaller than the library's `sizeof` is `INVALID_ARGUMENT` (`item->struct_size
  is 0, less than sizeof (72)`) and nothing changes; a larger one, a later header's struct with members appended, is
  read up to the members this library knows. `add_images` steps through its array by the first picture's
  `struct_size`, so every picture carries the same size (else `INVALID_ARGUMENT`); with no pictures none is read.
- **Output value sets may grow** (5c part 3, Q94, L244). The closed sets of values the library returns, the pixel
  format (`DPDF_PIXEL_*`), the encoded image's format (`DPDF_IMAGE_FORMAT_*`) and colour model
  (`DPDF_COLOR_MODEL_*`), the encryption method (`DPDF_CRYPT_*`) and the text visibility (`DPDF_TEXT_VISIBILITY_*`,
  §8.1), may gain values within ABI 1, so a caller must expect a number it does not know. No binding fails on one. C
  gives the number. C++ gives it in the enum (the five `enum class`es are `std::int32_t`, and the getters cast, so
  the value is the number, with no enumerator). Python gives a member of the enum that carries the number, named
  `unrecognized_<n>` (`ImageFormat(99)` is `ImageFormat.unrecognized_99`, value 99, the same object every time, not
  in `list(ImageFormat)`; `TextVisibility` is an `IntEnum`, so its member also equals the plain int). Rust's five
  enums are `#[non_exhaustive]` (a `match` needs a `_` arm) with `Unrecognized(i32)`, the number;
  `PixelFormat::code()`, `EncryptionMethod::code()` and `TextVisibility::code()` give the number of any value.
- **Input value sets may grow** (5c part 3, Q97, L252). The sets a caller passes in may gain values within ABI 1:
  the eight editor sets (§11), `DPDF_BOX_*` as a page boundary, the text modes, the log levels, the bit sets
  `DPDF_EDITOR_*`, `DPDF_OVERLAY_*`, `DPDF_CONTENT_*`, `DPDF_OUTLINE_*` and `DPDF_FIELD_*`, and `DPDF_TABLE_*`,
  `DPDF_PASSWORD_*`, `DPDF_ENCRYPT_*` and `DPDF_PIXEL_*` as inputs (the `DPDF_PERMIT_*` bits are the PDF standard's).
  A new value leaves the meaning of the old values and of 0 as it was. A library older than the value refuses it as `INVALID_ARGUMENT` before any
  change, as any number outside its set; nothing reports which values a library knows. C++'s `enum class`es and
  Python's enums gain a member; Rust's input enums are `#[non_exhaustive]`, so a `match` on one needs a `_` arm.
- **The other output sets** (5c part 3, Q98, L252). The status codes may gain values within ABI 1: a code a binding
  does not know is its base error with the library's message (C++ and Python `Error`, Python's `category` the
  member `ErrorCategory.unrecognized_<n>` as above, Rust `ErrorKind::Internal`). The run states
  (`DPDF_RUN_*`), the column dtypes (`DPDF_DTYPE_*`) and the destination kinds (`DPDF_DESTINATION_*`, whose
  `UNKNOWN` is a kind the reader does not know) are closed within ABI 1. The level the log callback receives follows
  the input sets: a callback must expect a level it does not know (Rust's callback gets one as `LogLevel::Fatal`).
- **Tables and JSON reads grow by addition** (5c part 3, Q99, L252). A table (§8) may gain fields, and a JSON read
  (§5.1, §11) keys, within ABI 1, by addition only: no field or key is removed, renamed, retyped or changed in
  meaning. A field is read by name, so an older caller does not see a new one; a JSON consumer ignores the keys it
  does not know. `dpdf_column_t.reserved` stays 0, and neither descriptor grows.
- **Classes** (L187 D2; 5c part 3, Q88, Q102, L244, L252; Q101, L253). Every public C item is **core** (the parser
  and the core edits), **shim** (a `docling_pdf.compat.pypdf` call needs it) or **provisional**; the C++, Python and
  Rust calls over a C function have its class. Core and shim items are frozen with ABI 1 (`1.0.0`) as this section and §2–§11
  describe them. A **provisional** item (§11 lists them; `PROVISIONAL` in `docling_pdf.h`, "Provisional" in the C++,
  Python and Rust docs) is shipped and tested but may change after the freeze. A provisional C function changes its
  parameters only under a new name (the old name removed or kept), so an older caller fails to link or load instead
  of passing wrong arguments; its behaviour may change with a release note. The ABI record of 0.1 (`docs/api/abi/`,
  L290) holds all 207 public functions with their class; during 0.x it is a record, and the check that fails only on
  a change to a core or shim item comes with the 1.0.0 freeze.
- `DPDF_ABI_VERSION` (compile time) and `dpdf_abi_version()` (run time). 0 means unfrozen (every 0.x release); a
  wrapper requires equality.
- The shared library exports `dpdf_*` and nothing else (hidden visibility plus a linker export list;
  `check_exports` tests it).
- One exported entry is not part of the API: `dpdf_private_page_render_export` (declared in the uninstalled
  `src/capi/docling_pdf_private.h`; Python `docling_pdf._native._page_render_export`). It is an **unsupported
  diagnostic**: it returns a renderable page's render instructions and bitmap artifacts in the shapes the render
  references are written in, for the tree's render references and `scripts/inspect_rendering.py`. It has no
  stability promise, is outside ABI 1 and the freeze (the ABI record of 0.1 lists it, marked `private`), and
  may change or go in any release. Owner: the docling-pdf maintainers (code area: the render references,
  `scripts/inspect_rendering.py`).

### 1.7 Process state

- The log level, the log callback and the asset folder are process-global. Set them at **startup**, before the
  first parser.
- No call changes the process locale. No call changes the log level except `dpdf_set_log_level`.
- Calls assume the default floating-point rounding mode (round to nearest) on the calling thread; under another
  mode render sizes and pixels can differ (B38).
- Until it is set, the log level is `ERROR` (L60 A2): failures are reported on stderr, load chatter is not.
- Records at or above the level go to stderr, or to the log callback while one is set (§2). The callback is
  called on the thread that logs, often a worker, one call at a time. It must not call any `dpdf_` function and
  must not block on a lock that a thread calling `dpdf_` might hold. Once `dpdf_set_log_callback` returns, the
  previous callback is not called again.
- The level and the callback belong to the library's own copy of the logging library. In a build against the
  system's shared loguru (`DOCLING_PDF_SYSTEM_LOGURU`) every loguru user in the process shares them: in the RHEL 10
  build (4a.4, CentOS Stream 10) `libdocling_pdf` and `_native` load one `libloguru.so.2` (until 5b the legacy
  `pdf_parsers` module did too, and its records reached a callback set through `_native`).
- The asset folder (`cmap-resources`, `encodings`, `fonts`, `glyphs`) is found in this order:
  `dpdf_set_resources_dir`, the `DOCLING_PDF_RESOURCES` environment variable, `pdf_resources` beside the loaded
  library, then `../share/docling-pdf/pdf_resources` from the library's folder (the native install). It is read
  once, when the first parser is created.

### 1.8 C++ SDK

`include/docling_pdf.hpp`, namespace `docling_pdf`, C++20, header-only over `docling_pdf.h` and the standard
library; CMake target `docling_pdf_sdk`. Installed beside `docling_pdf.h`.

- **Wrappers.** `Source`, `Page`, `CellTable`, `ShapeTable`, `ImageTable`, `WidgetTable`, `LinkTable`,
  `AnnotationTable`, `TimingTable`, `BoxTable`, `OutlineTable`, `InfoTable`, `NamedDestinationTable`,
  `OpenDestinationTable`, `AttachmentTable`, `ScriptTable`, `PdfEditorAnnotationTable` (each a `Table`;
  `AnnotationTable` is a `PdfEditorAnnotationTable` with the page-frame box), `Image`, `EncodedImage`,
  `DocumentInfo` and `PdfEditorPage`: copy = retain, destructor = release. `Parser`, `Run` and (4e.1) `PdfEditor` are move-only. Every wrapper has `close()` and `is_closed()`
  (§1.2).
- **Views.** `Column<T>` (`T` = `double`, `std::int32_t`, `std::uint8_t`, `std::int64_t`), `TextColumn` (rows are
  `std::string_view`) and `SpanColumn<double>` (rows are `std::span<const double>`) **retain their owner**:
  a column stays valid after every wrapper is gone. A column is indexed (`[i]` unchecked, `at(i)` throws
  `invalid_argument`), has `size()` and `stride()`, and is a range with a random-access iterator that
  advances by `stride` bytes. `as_span()` exists only for scalar columns and only when `is_contiguous()`
  (`stride == sizeof(T)`); on a strided column it throws `invalid_argument`. `data()` (scalar columns only)
  is the address of row 0 as `const std::byte*`, NULL when empty, for building a strided array view
  (row `i` is `i * stride()` bytes further). Image pixels, encoded-image bytes and the XMP
  packet are a contiguous `Column<std::uint8_t>`.
- **Borrows.** A `std::string_view` or `std::span` row, `as_span()`, `data()` and a column's iterators borrow from
  the column object and are valid while it lives (plan §3 rule 2); a `Run` iterator borrows from its run.
  None of them can be taken from a temporary (the `&&` overloads are deleted), so
  `page.render(1.0).pixels().as_span()` does not compile: keep the column first. A scalar row is a copy
  and may come from a temporary.
- **ABI check.** The first call that creates a source or parser, or sets process state, compares
  `dpdf_abi_version()` with `DPDF_ABI_VERSION` and throws `internal` on a mismatch.
- **Run.** `for (const PageResult& r : run)` yields every result once; `next()` returns
  `std::optional<PageResult>`, empty at `DONE` and after `cancel()` (`CANCELLED`, A4). A fatal run throws
  `FatalError` from `next()` and from the iterator's increment. A `PageResult` is true for a page; `page()` throws
  the page's error (as its category's type) otherwise; `error()` (the stored `Error`), `document()`
  (`DocumentId`), `page_number()` (1-based). `page()` and `error()` return a copy (`Page`, a retain, no data copied;
  `std::optional<Error>`), not a reference, so `const Page& p = run.next()->page();` binds to a value that lives
  as long as `p` (L250, Q95): a reference into the temporary result would dangle, and a deleted `&&` overload cannot
  refuse that call (`std::optional::operator->` gives an lvalue). `cancel()` and `cancel_document()` may be called from another thread
  while one thread iterates (§1.4).
- **Log callback.** `set_log_callback(LogCallback)` with `LogCallback = std::function<void(LogLevel,
  std::string_view)>`; an empty one restores stderr. The SDK's trampoline takes no lock and swallows an exception
  from the callback (none crosses into the library); only the setter is serialised.

### 1.9 Python

`docling_pdf._native` (nanobind, steps 3c and 4a.3) binds the C++ SDK classes 1:1 under the names of this file.
`docling_pdf` re-exports every public name of `_native` lazily (`import docling_pdf as dp; dp.Parser`), beside
the Python modules, whose names do not collide; `docling_pdf.PdfEditor` is the Python editor (below), a subclass
of `_native.PdfEditor`. Stubs: `docling_pdf/_native.pyi` (from `nanobind.stubgen`),
with `py.typed`.

- **Names.** Classes, members, enums and enum values are the C++ names (`CellKind.word_cells`,
  `ErrorCategory.invalid_argument`). A zero-argument C++ accessor that is O(1) and has no side effect is a
  read-only property (`page.number`, `run.total`, `image.pixels`, `cells.r_x0`, `is_closed`); everything
  else is a method with the C++ name (`text()`, `x()`, `shapes()`, `next()`, `close()`). `DocumentId` is a
  plain `int`. `ParserOptions` become keyword arguments of `Parser(...)`, `DecodeOptions` keyword arguments
  of the `PageRequest` factories: `renderable=False` (also positional), then keyword-only `keep_shapes=True`,
  …, `page_boundary=PageBoundary.crop`, `min_visible_clip_extent=0.001`, `keep_image_bytes=False`,
  `max_num_lines: int | None = None`, `max_num_bitmaps: int | None = None`, `eager: RenderConfig | None = None` (§6.1). `Geometry` is a value (`page.geometry`); `TextMode`,
  `PageBoundary`, `PixelFormat`, `ImageFormat` and `ColorModel` are enums (a value newer than the module is a member
  `unrecognized_<n>`, §1.6). `RenderConfig` is a value with a
  keyword-only constructor and read-write attributes of the C++ field names (§7); `render` takes a scale or a
  `RenderConfig` (two overloads, `render(scale)` and `render(config)`). `DocumentInfo` (4d.3, §5.1): its scalars
  are properties (`info.language`, `info.encryption`, …; `None` where C++ has an empty `std::optional`),
  `page_label(page)` and the six tables are methods (`info.outline()`); `Encryption` is a value;
  `DestinationKind` and `EncryptionMethod` are enums (the `kind` column and the row view's `kind` hold their
  integer values, as C++). The editor's eight value sets are enums too (§11, Q84): an editor call takes the
  enum only, as `page_boundary` and `encrypt`'s `algorithm` do (a `str` is a `TypeError`).
- **Views.** Columns and pixels are read-only, zero-copy `memoryview`s (strided where the column is; never a
  hidden copy). Zero-copy is about the columns: the first read of a text column builds its index (§1.4), `text()` and
  `Cell.text` create Python strings, and `render` converts the canvas into the image's pixels. `EncodedImage.bytes` and
  `DocumentInfo.xmp` are 1-D, contiguous `memoryview`s (`B`); an I64 column is `q`. Each view's owner holds an SDK column, which retains the table, image or encoded
  image (or the `DocumentInfo`), so a view stays valid
  after every wrapper is closed or gone. `np.asarray(view)` is zero-copy. A `memoryview` cannot be copied
  (`copy.copy` raises `TypeError`).
- **Fields** (§8). A scalar field is a `memoryview` property of the table and a `float`, `int` or `bool` (U8)
  of the row view; a SPAN_UTF8 field is a method of the table that copies every row into `str`
  (`cells.font_name() -> list[str]`) and a `str` of the row view; a SPAN_F64 field is a method giving one
  `memoryview` per row (`shapes.x()`) and a `memoryview` of the row view. `column(field)` reads any scalar field.
- **Row views.** `t[i]` (negative `i` counts from the end; `IndexError` out of range) and iteration give row
  views: `Cell` (`CellTable`), `Shape` (`ShapeTable`), `ImagePlacement` (`ImageTable`; `Image` is a rendered
  image, §9), `Widget` (`WidgetTable`), `Link` (`LinkTable`), `Timing` (`TimingTable`); 4d.3: `OutlineItem`
  (`OutlineTable`), `InfoEntry` (`InfoTable`), `NamedDestination` (`NamedDestinationTable`), `OpenDestination`
  (`OpenDestinationTable`), `Attachment` (`AttachmentTable`), `Script` (`ScriptTable`). A table's row views
  share its columns, each taken on its first read through a row view, so a row view builds the index of only
  the string fields it reads (§1.4); a row view stays valid after the table is closed. `BoxTable` (the shape
  queries) has columns only.
- **Wrappers.** `close()`, `is_closed` and `with` on `Source`, `Parser`, `Run`, `Page`, tables, `Image`,
  `EncodedImage`, `DocumentInfo`, `PdfEditor` and `PdfEditorPage`; `close()` drops that wrapper's reference, later
  calls raise `Error(closed)`. `copy.copy`/`copy.deepcopy` of `Source`, `Page`, a table, `Image`, `EncodedImage`,
  `DocumentInfo`, `PdfEditorPage` or a row view return a new wrapper over the same handle with its own close state;
  on `Parser`, `Run` and `PdfEditor` they raise `TypeError` (move-only). Nothing pickles.
- **Editor** (4e.3, §11). `PdfEditor(*, source=None, strict=False, read_only=False, preserve_page_labels=True)`
  (no source: the empty document) and `PdfEditorPage` bind §11 under the C++ names, which are today's Python
  `PdfEditor` names (L99 Q22): the leading page-number parameters (`page_no`, `before_page_no`, `first_page_no`,
  `last_page_no`, `to_page_no`) are positional or keyword (D5, L190), and so are the one or two obvious arguments
  after them (L244, IPY2): `rotate_page(page_no, angle)`, `set_page_rotation(page_no, angle)`, `add_page(page)`,
  `add_annotation(page_no, annotation)`, `remove_annotations(subtypes=None)`, `get_object(object_id)`,
  `add_metadata(infos)`, `set_xmp_metadata(packet)`, `set_page_layout(layout)`, `set_page_mode(mode)`,
  `set_viewer_preferences(preferences)`, `remove_outline_item(item_id)`, `update_form_field_values(fields)`,
  `remove_form_field(name)`, `add_attachment(filename, data)`, `get_attachment(name)`, `remove_attachment(name)`,
  `add_js(javascript)`, `encrypt(user_password, owner_password=None)` and `write_to_path(path)`; every other
  parameter after `page(n)`'s first two (as the `PageRequest` factories) is keyword-only, pages are 1-based, `None`
  is an `std::optional`'s empty value, an array is any sequence of numbers, and a rect (`set_page_box`'s `bounds`,
  `add_link`'s and the form adds' `rect`, `add_radio_group`'s buttons, `update_form_field`'s `rect`) is a `Rect` or
  four numbers, left, bottom, right, top (L244, IPY1).
  `is_modified`, `trailer` and `root_object` are properties (the last two the C++ `trailer(2)` and
  `root_object(3)`, today's Python depths); `get_object(object_id, *, depth=3)`, `get_fields()`, the view's
  `annotations` and the raw objects are JSON text (`json.loads`), as `viewer_preferences` (L99 Q26), not
  dicts as today's Python. `to_bytes()` is a 1-D contiguous `memoryview` (`B`) over the written document (no
  copy). `update_form_field_values(fields)` takes a `dict[str, bool | str]` (a `bool` is `"true"`/`"false"`);
  `remove_annotations(subtypes)` a `str`, a list or `None`; `set_xmp_metadata` and `add_attachment` take `bytes`;
  `get_attachment` returns `bytes`. A view's reads are properties (`page_no`, the five boxes as `Rect`,
  `rotation`, `user_unit`, `annotations`) and raise `StaleHandleError` once the editor's page list changed.
  4f.4 binds 4f.1–4f.3 the same way, under today's Python names where they differ from C++'s: passwords are
  `str` (text, prepared) or `bytes` (used as given); `set_xmp_metadata(packet)` takes `bytes`, a `str` (the C++
  `set_xmp_metadata_text`) or `None`; `encrypt(user_password, owner_password=None, *,
  algorithm=EncryptionAlgorithm.aes_256, permissions=0xF3C)` takes the `/P` bits (`DPDF_PERMIT_*`; the
  `allow_*` names stay in the Python layer, b7); `set_viewer_preferences(preferences)` and
  `add_annotation(page_no, annotation)` take a `dict`, serialized by `json.dumps` (L111; another type is
  `TypeError`), and `add_annotation` returns the created annotation as JSON text; `add_outline_item`, the five
  form adds, `add_table_of_contents` and `add_images` take today's keyword arguments (`color` as a
  sequence, `add_radio_group`'s `buttons` a `dict` of state to rect, in order; no `"#rrggbb"` colour);
  `update_outline_item` and `update_form_field` take only the changes given: `...` (the default) is not given,
  `None` is Python's `None` (today's `_UNSET`); `add_images(pictures=)` takes `Picture`s
  (`Picture(*, width, height, colorspace=Colorspace.rgb, data, is_jpeg=False, invert=False, alpha=None, dpi=None,
  rotate=0)`, the decoded image: Pillow stays in the Python layer); `write_to_path(path)` takes a `str` or an
  `os.PathLike`. Every one releases the GIL for the native call.
- **The Python editor** (5c part 2, L184 (2), L219). `docling_pdf.PdfEditor` is `_native.PdfEditor` plus the
  Python idioms: `PdfEditor(source, *, password=None, …)`, `open(source, *, password=None)` (the reopen, §12) and
  `append(source, page_nos=None, *, password=None, …)` take a path, bytes-like, a binary stream, a `Source` (its own
  password) or another editor (its current state); `write(target)` takes a path (`write_to_path`) or a binary
  stream; `add_image` / `from_images` read images with Pillow (`add_images`); `encrypt` also takes the `allow_*`
  names (b7; `permissions=` or the names, not both); `draw_text`, `add_outline_item` and `update_outline_item`
  also take a `"#rrggbb"` colour; `add_uri` (its `rect` a `Rect` or four numbers, as the native rects),
  `remove_links` and `get_form_text_fields` are conveniences on
  `add_annotation`, `remove_annotations` and `get_fields`; a page size is a `PageSizeName` or two numbers, which may
  be numeric strings (L129). Every other call is the native method as it is, value sets as enums. pypdf-shaped
  reads are `docling_pdf.compat.pypdf`'s; its writer takes pypdf's names (`set_page_layout("/SinglePage")`, the
  `/` optional, `set_page_label`'s `"/r"`), maps them to the enums and refuses an unknown one with
  `InvalidArgumentError` naming it (L247 (2)).
- **Run.** `for r in run` yields every `PageResult` once; `next()` returns `None` at `DONE` and after `cancel()`
  (`CANCELLED`, A4: iteration simply stops); a fatal run raises `FatalError`. `PageResult`: `bool(r)`, `page`
  (raises the page's error), `error` (`Error | None`), `document`, `page_number`. `cancel()` and
  `cancel_document(doc)` may be called from any thread, also while another thread is blocked in `next()`: they
  do not take the run's call mutex. `close()` (and `with`, and destruction) cancels first, so a `next()` on
  another thread returns, then takes the call mutex and releases the run.
- **Log callback.** `set_log_callback(fn)` with `fn(level: LogLevel, message: str)`; `None` restores stderr.
  Delivery is deferred (L60 A3): the library's callback only appends the record to a bounded queue (1024
  records) behind a leaf mutex and never takes the GIL, so a worker never waits for Python. The queue is
  drained on the calling thread, with the GIL held, when a call that released the GIL returns (the list
  below) and in `set_log_callback` itself (records queued before a change go to the previous callable). On
  overflow the newest records are dropped and one record "N log records dropped" (at the highest dropped
  level) follows the kept ones. An exception from `fn` goes to `sys.unraisablehook`; a call into docling-pdf
  from `fn` does not drain again on that thread (its records come with a later drain). Records therefore
  arrive later than in C and C++, and only while some thread calls docling-pdf. Lock order: the engine's
  queue lock, then the logger's lock, then the leaf; the GIL is never taken under any of them.
- **Paths.** `Source.from_file` takes a `str` or an `os.PathLike`, encoded to UTF-8.
- **GIL.** Released around native work: `Parser(...)`, `load`, `unload`, `page_count`, `document_info`, `run`, `next`,
  `cancel`, `cancel_document`, `render`, `text`, `shape_lines`, `connected_shape_bounds`,
  `Source.from_file`/`from_bytes`, the module's `page_count(source)`, every `PdfEditor` call and `PdfEditorPage`
  read (4e.3), and `close()` or destruction of `Parser`, `Run` and `PdfEditor` (which may join the workers); kept while Python is
  finalizing, for O(1) getters, tables, `intersects` and `encoded_images`/`encoded_image` (§1.4 certifies
  concurrent renders, text, tables and queries on one page, not concurrent encoded-image builds). A `Parser` and
  all its runs share one call mutex (`Run`: except `cancel*`; L67 (2)): a `close()` from one thread waits for a
  call another thread is running, and a parser call waits for a run's `next()` on another thread (so a
  `document_info` from a second thread during a run waits for that thread's `next()` to return; between
  `next()` calls it runs at once). A `PdfEditor` has its own call mutex the same way (4e.3): its `close()` waits
  for an edit, `page()` or write another thread is running. A view, and a view or source passed to an edit, is
  copied under the GIL before the GIL is released, so a `close()` of its wrapper on another thread drops only
  that wrapper's reference; the C layer serializes a view's read with its editor (§1.4). One page may
  be used by several threads at once (§1.4, 4c.3): the binding keeps no state of its own on a page, and a render
  copies its page and its `RenderConfig` before it releases the GIL, so a later change to the config does not
  reach a render in progress.

### 1.10 Rust

`rust/` is a Cargo workspace (edition 2021, MSRV 1.75, no third-party dependencies, `Cargo.lock` committed; not
published until 5c). `docling-pdf-sys` holds the committed bindgen output of `docling_pdf.h` (regenerated by
`bindgen.sh` with the pinned bindgen 0.66.1) and links `libdocling_pdf` from `DOCLING_PDF_LIB_DIR`, which must be
set (a build error names it); it exports the directory through `links`, and the safe crate adds it as an rpath for
its own tests (macOS, Linux). `docling-pdf` is the safe crate:

- **Handles.** `Clone` = retain, `Drop` = release, on `Source`, `Page`, the tables, `Image`, `EncodedImage` and
  `DocumentInfo` (a clone of a page is the same page), and (4e.4) `PdfEditorPage`. `Parser`, `Run` and `PdfEditor` are
  not `Clone`. There is no `close()`: ownership makes a closed handle unrepresentable, so `CLOSED` never occurs.
- **Errors.** Every fallible call returns `Result<T, Error>`; `Error { kind: ErrorKind, message: String,
  page_number: Option<i32>, password_supplied: Option<bool> }` implements `std::error::Error`. One type with a `kind`
  enum stands for C++'s and Python's per-category types (the Rust idiom). `password_supplied` is set on `Password`
  errors only. A `LogLevel` cannot hold an unknown level, so `set_log_level` never returns `InvalidArgument`.
- **Views.** `Column<T>` (`T` = `f64`, `i32`, `u8`, `i64`), `TextColumn` (rows `Result<&str>`, UTF-8 checked) and
  `SpanColumn` (rows `&[f64]`) **retain their table**, so a column stays valid after every other handle is gone. A
  scalar column has `len()`, `stride()` (bytes), `get(i) -> Option<T>` (a copy), `iter()` (stride-aware) and
  `as_slice() -> Option<&[T]>`, which is `Some` only when the column is contiguous (the cell columns are strided).
  Image pixels, encoded-image bytes, the XMP packet and (4e.4) `Source::bytes()` are `&[u8]`. A slice, a `&str` row, the pixels and the bytes borrow from
  the column, image, document info or source, so
  `page.cells(CellKind::WordCells)?.r_x0()?.as_slice()` kept beyond its statement does not compile (`compile_fail`
  doctests): keep the column first.
- **Inputs (4f.5).** The editor's eight value sets are enums (§11, Q84; `#[derive(Clone, Copy, Debug,
  PartialEq, Eq, Hash)]`, `#[repr(i32)]` with the C numbers; `#[non_exhaustive]`, as every input enum, §1.6, Q97), `Option` where C has a `_NONE`; a page size is
  `PageSize::Name(PageSizeName)` or `PageSize::Points(f64, f64)`. A password is `Password::Text(&str)` or `Password::Bytes(&[u8])`; JSON dictionaries are `&str`
  (L111, no serde dependency); the typed outline and form specs are structs whose `Option` fields are "not given"
  (Python's `...`/`_UNSET`), `Option<Option<T>>` where Python's `None` clears a member; `Picture` borrows its samples (`colorspace: Colorspace`);
  `write_to_path` takes `impl AsRef<Path>` and refuses a path that is not UTF-8 (`InvalidArgument`).
- **Run.** `impl Iterator for Run` by `&mut` (one consumer, L62 (b)) with `Item = Result<PageResult, Error>`: a
  fatal run yields one `Err` and ends; at `DONE` and after a cancel (A4) the iteration simply ends. `PageResult`:
  `document()`, `page_number()` (1-based), `page() -> Result<&Page, &Error>`, `into_page()`, `error()`;
  `impl From<&Error> for Error` (a clone) lets `let page = r.page()?;` propagate a page error in a function that
  returns `docling_pdf::Result` (L244, IRS1).
  `run.canceller()` returns a `Canceller` (`Clone + Send + Sync`, it retains the run) whose `cancel()` and
  `cancel_document()` may be called from any thread, also while another thread waits in `next`. Dropping a `Run`
  cancels it, so a run ends with its consumer even when a `Canceller` outlives it.
- **Threads.** `Source`, `Page`, the tables (`CellTable`, `ShapeTable`, `ImageTable`, `WidgetTable`, `LinkTable`,
  `TimingTable`, `BoxTable`, and the six DocumentInfo tables), the columns, `Image`, `EncodedImage`, `DocumentInfo`
  and `Canceller` are `Send + Sync`, and (4e.4) `PdfEditor` and `PdfEditorPage`: every editor call, edits included,
  takes `&self` and is serialised by the editor's lock (§1.4), so threads share one editor by reference or `Arc`; a
  view's reads take its editor's lock; a `DocumentInfo` and its tables are immutable once built (§1.4); `Page` is
  `Sync` because every page call reads the finished page and builds its result in a new handle (§1.4: renders,
  text, tables and queries certified in 4c.1, encoded images in 4c.4). `Parser` and `Run` are `Send` only. A
  parser and its runs share one lock around their C calls, so the rule of §1.4 holds even when a run is consumed on
  another thread than its parser; `cancel` and `cancel_document` do not take it. The lock is not fair: a parser call
  from another thread can wait until the run is consumed.
- **Log callback.** `set_log_callback(Option<Box<dyn Fn(LogLevel, &str) + Send + Sync>>)`: direct delivery on the
  logging thread, as in C. The trampoline takes no lock (the setter is serialised by its own mutex) and catches a
  panic of the callback, which never unwinds into the library. From inside the callback, `set_log_callback` and
  `set_log_level` return `InvalidArgument` (L67 (1)).

### 1.11 Coordinates

Two frames (5c part 2, L197, L202), both in PDF points with y up; `/UserUnit` is applied in neither (a page reports
it as `user_unit`).

- **The page frame**: PDF user space turned by the page's `/Rotate` (clockwise, as the page is displayed), then
  shifted so that the bottom-left corner of the turned `page_boundary` box (the crop box by default, §6.1) is
  `(0, 0)`. Its size is `geometry.width` × `geometry.height`; `geometry.rotation` is the `/Rotate` applied, 0, 90, 180
  or 270 (L195 (2)).
- **PDF user space**: the page's raw coordinates as the file stores them, before `/Rotate`, with the origin where the
  file puts it.

| Frame | Values |
|---|---|
| page frame | every position a parsed page reports, from a run or the editor's `page(n)` (§7): the cell corners, axis and clip boxes (§8.1), the shape points and bounds, the image placement and visible boxes (and `EncodedImage.box`), the widget, link and annotation `x0` … `y1` boxes, the five `geometry` boxes, `shape_lines` and `connected_shape_bounds`, the `intersects` box, the render config's `crop` and `crop(rect, scale)`'s `rect` |
| page frame on the **crop box** | the destination points (`x`, `y`) of the outline, named and open destinations, in `document_info` and the editor's `info()` alike, whatever box a page is decoded with (L202, Q73) |
| PDF user space | the editor's own reads and edits (§11; L197 (2)): `set_page_box`, a page view's boxes and its `annotations()` JSON; the `rect_*` of both annotation tables (§8.13, as stored, not ordered); a destination's raw `arguments` (§8.7); `docling_pdf.compat.pypdf` |

**Converters.** A page's `from_user_space` maps a rect or a point of PDF user space into that page's frame, with the
`/Rotate` and `page_boundary` it was decoded with; `to_user_space` is the inverse (§7). They take rects and points;
no matrix is exposed. Their rect result is ordered. To place a destination on a page decoded with another box, map
its raw `arguments` with that page's `from_user_space` (L202 (2)). The turn goes through the sine and cosine the cells use, so
`from_user_space` of a raw `/Rect` equals the parser's box for it; a round trip is within about 1e-13 (the
conformance rows use 1e-9, L221), and a turn by 180 or 270 leaves float noise in turned values
(`499.9999999999999` for a width of 500), as in 7.28.0.

**`Rect`.** Four doubles: `x0`, `y0` (left, bottom), `x1`, `y1` (right, top). C has no rect type and two forms
(L244, IC2): the parser passes four arguments, as values in (`dpdf_page_from_user_space`, `dpdf_page_to_user_space`,
`dpdf_page_crop`, `dpdf_page_intersects`, `dpdf_render_config_set_crop`) and as four pointers out (`dpdf_page_box`, the
converters' results); the editor passes a `double[4]` left, bottom, right, top, in (`add_link`, the form adds,
`dpdf_field_changes_t.rect`; `add_radio_group` four per state) and out (`dpdf_page_view_box`), except
`dpdf_editor_set_page_box`, which takes four arguments `left`, `bottom`, `right`, `top`. C++
`Rect{x0, y0, x1, y1}` (default 0); Python `Rect(x0, y0, x1, y1)` with read-write attributes; Rust `Rect { x0, y0,
x1, y1 }` (`Copy`, `Default`). The type names no frame: each use does. Ordered (`x0 ≤ x1`, `y0 ≤ y1`): the converters'
results, the cell axis box, the shape bounds and the widget, link and page-frame annotation boxes. Inputs that must
be ordered say so (the render `crop`, `crop(rect, scale)`, `set_page_box`).

## 2. Library

| C | C++ | Python | Rust | Parameters | Errors |
|---|---|---|---|---|---|
| `uint32_t dpdf_abi_version(void)` | `std::uint32_t abi_version()` | `abi_version() -> int` | `abi_version() -> u32` | — | — |
| `const char* dpdf_version(void)` (static UTF-8, the CMake project version) | `std::string_view version()` | `docling_pdf.__version__: str` (`_native.version()`); equals the package metadata version | `version() -> &'static str` | — | — |
| `dpdf_set_log_level(int32_t level, err)` | `void set_log_level(LogLevel)` (`info`, `warning`, `error`, `fatal`) | `set_log_level(level: LogLevel)` | `set_log_level(LogLevel) -> Result<()>` (`Info`, `Warning`, `Error`, `Fatal`) | `DPDF_LOG_INFO 0`, `_WARNING 1`, `_ERROR 2`, `_FATAL 3` | `INVALID_ARGUMENT` (unknown level) |
| `dpdf_set_resources_dir(const char* utf8_path, err)` | `void set_resources_dir(const std::string& utf8_path)` | `set_resources_dir(utf8_path: str)` | `set_resources_dir(path: impl AsRef<Path>) -> Result<()>` | an existing directory | `INVALID_ARGUMENT` (NULL; or a parser was already created: the assets are loaded once per process), `IO` (not a directory) |
| `dpdf_set_log_callback(dpdf_log_fn fn_or_null, void* user_data, err)`; `typedef void (*dpdf_log_fn)(void* user_data, int32_t level, const char* message)` | `void set_log_callback(LogCallback)` | `set_log_callback(callback: Callable[[LogLevel, str], None] \| None)` (deferred delivery, §1.9) | `set_log_callback(Option<LogCallback>) -> Result<()>`; `LogCallback = Box<dyn Fn(LogLevel, &str) + Send + Sync>` | `level` is `DPDF_LOG_*`; `message` is UTF-8, valid during the call; NULL (C++: an empty function) restores stderr | — |
| `dpdf_page_count(const dpdf_source_t*, int32_t* count, err)` | `int page_count(const Source&)` | `page_count(source: Source) -> int` | `page_count(&Source) -> Result<i32>` | the page count without loading the source into a parser | as `dpdf_parser_load`: `PASSWORD`, `DAMAGED`, `UNSUPPORTED`, `IO`, `UNKNOWN`; `INVALID_ARGUMENT` (NULL) |

The log level is a plain process-global value that worker threads read; setting it while parsers run is a
benign race (backlog B8), so set it at startup.

## 3. Error

| C | C++ (`Error`) | Python (`Error`) | Rust (`Error`) | Returns |
|---|---|---|---|---|
| `dpdf_status dpdf_error_category(const dpdf_error_t*)` | `ErrorCategory category()` | `e.category: ErrorCategory` | `e.kind: ErrorKind` | the status code; `INVALID_ARGUMENT` for NULL |
| `const char* dpdf_error_message(const dpdf_error_t*)` | `const char* what()` | `str(e)` | `e.message: String` (also `Display`) | UTF-8, NUL-terminated, valid until release; `""` for NULL |
| `dpdf_error_page_number(const dpdf_error_t*, bool* has_page, int32_t* page_number)` | `std::optional<int> page_number()` | `e.page_number: int \| None` | `e.page_number: Option<i32>` | the 1-based page when `has_page`; `INVALID_ARGUMENT` for NULL |
| `void dpdf_error_release(dpdf_error_t*)` | (the SDK copies the error into the exception and releases it) | (copied into the exception) | (copied into the `Error`) | — |

An error is owned by the caller alone; it has no `retain`.

## 4. Source

Immutable input bytes and an optional password.

| C | C++ (`Source`) | Python (`Source`) | Rust (`Source`) | Parameters | Errors | Lifetime |
|---|---|---|---|---|---|---|
| `dpdf_source_from_file(const char* utf8_path, int32_t password_kind, const uint8_t* password_or_null, size_t password_size, dpdf_source_t** out, err)` | `static Source from_file(const std::string& utf8_path, const std::optional<Password>& password = {})`; `Password::text(std::string)`, `Password::bytes(std::span<const std::byte>)` | `Source.from_file(utf8_path: str \| os.PathLike, password: str \| bytes \| None = None)` (4f.4: a `str` is `DPDF_PASSWORD_TEXT`, `bytes` `DPDF_PASSWORD_BYTES`; a `str` that is not UTF-8, with a lone surrogate, is the binding's `TypeError`) | `Source::from_file(path: impl AsRef<Path>, password: Option<Password<'_>>) -> Result<Source>` (a path that is not UTF-8: `InvalidArgument`); `Password::Text(&str)`, `Password::Bytes(&[u8])` (text that is not UTF-8 cannot be a `&str`) | the file is read once, now; the password: none (NULL; the kind and size are then ignored), or `password_size` bytes of a kind: `DPDF_PASSWORD_TEXT` (UTF-8 text) or `DPDF_PASSWORD_BYTES` (used as given) | `IO` (missing or unreadable), `INVALID_ARGUMENT` (NULL path; an unknown kind, a NUL byte in the password, text that is not UTF-8, 5c; C++: a NUL byte in the path, which the C string would cut, 5c) | — |
| `dpdf_source_from_bytes(const void* data, size_t size, int32_t password_kind, const uint8_t* password_or_null, size_t password_size, dpdf_source_t** out, err)` | `static Source from_bytes(std::span<const std::byte>, const std::optional<Password>& password = {})` | `Source.from_bytes(data: bytes, password: str \| bytes \| None = None)` (`bytes` only in 3c; GIL released for the copy) | `Source::from_bytes(data: &[u8], password: Option<Password<'_>>) -> Result<Source>` | the bytes are copied once, now; the caller's buffer may go afterwards; the password as `from_file`'s | `INVALID_ARGUMENT` (NULL, `size == 0`; the password as `from_file`'s) | — |
| `dpdf_source_bytes(const dpdf_source_t*, const uint8_t** data, size_t* size)` (4e.1) | `Column<std::uint8_t> bytes() const` (contiguous, retains the source) | `bytes` (property, 4e.3: a 1-D contiguous `memoryview`, `B`, that retains the source) | `bytes(&self) -> &[u8]` (4e.4, borrowed from the source) | | the source's bytes: the file's or the buffer's copy, or an editor's written document (§11) | `INVALID_ARGUMENT` (NULL) | while the source is retained |
| `dpdf_source_has_password(const dpdf_source_t*, bool* has_password)` | (fills `PasswordError::password_supplied()`) | (fills `PasswordError.password_supplied`) | (fills `Error::password_supplied`) | | whether a password was given | `INVALID_ARGUMENT` (NULL) | — |
| `dpdf_source_retain` / `dpdf_source_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | `Clone` / `Drop` | | | Every parser that loads the source shares its bytes; the source may be released after the load. |

One source constructor per form (5c, L204 (2)): the C-string-password pair and the `_with_password` names (4f.1,
4f.5) are gone. One password preparation for every consumer (5c, L190): a `DPDF_PASSWORD_TEXT` password is prepared once, when the source is made, as the Python editor's
`docling_pdf/_pdf_password.py` did before 4f (deleted in 4f.6b, L115); the parser (`dpdf_parser_load`),
`dpdf_page_count`, an editor's open (§11, 4f.1) and `append` try its candidates in order, the next only after a
wrong-password error. The first candidate is SASLprep (RFC 4013: the stringprep tables of RFC 3454, NFKC from
utf8proc's Unicode version, B47) encoded as UTF-8, or the text unprepared when SASLprep refuses it; non-ASCII text
then tries its Latin-1 bytes (UTF-8 when it is not Latin-1, B48) and its raw UTF-8 (what a parser used before 5c,
so every file it opened still opens). ASCII text is one candidate, its own bytes. Text that is not UTF-8, and a
NUL, are `INVALID_ARGUMENT` when the source is made. A `DPDF_PASSWORD_BYTES` password, and the password of a
source an editor returns (`source()`, `to_bytes()`: the bytes that open it), are one candidate, used as given.
Rows: `slice.tsv` (`page_count_source`, `load_error` on `password_*.pdf`, which pypdf wrote) and `editor4f.tsv`
(`reopen parse`).

## 5. Parser

| C | C++ (`Parser`, move-only) | Python (`Parser`) | Rust (`Parser`, not `Clone`) | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_parser_create(int32_t threads, int32_t max_pending_results, int32_t release_native_memory_every_n_pages, dpdf_parser_t** out, err)` | `explicit Parser(const ParserOptions& = {})`; `ParserOptions{int threads = 4; int max_pending_results = 32; int release_native_memory_every_n_pages = 0;}` (today's Python defaults) | `Parser(threads=4, max_pending_results=32, release_native_memory_every_n_pages=0)` | `Parser::new(options: ParserOptions) -> Result<Parser>`; `ParserOptions { threads: i32, max_pending_results: i32, release_native_memory_every_n_pages: i32 }`, `Default` 4, 32 and 0 | `threads ≥ 1` workers; `max_pending_results ≥ 1` (§6); `release_native_memory_every_n_pages ≥ 0`, 0 off, n: return freed memory to the system after every n-th decoded page (§1.4, process-wide) | `INVALID_ARGUMENT` (`threads < 1`, `max_pending_results < 1`, `release_native_memory_every_n_pages < 0`), `IO` (asset folder missing) |
| `dpdf_parser_load(dpdf_parser_t*, const dpdf_source_t*, uint64_t* doc, err)` | `DocumentId load(const Source&)` (a password error is a `PasswordError` with `password_supplied()`) | `load(source: Source) -> int` | `load(&self, &Source) -> Result<DocumentId>`; `DocumentId(pub u64)` | returns the document id; allowed before and between runs | `PASSWORD`, `DAMAGED`, `UNSUPPORTED`, `IO`, `UNKNOWN`; `INVALID_ARGUMENT` (while a run is running) |
| `dpdf_parser_page_count(const dpdf_parser_t*, uint64_t doc, int32_t* count, err)` | `int page_count(DocumentId)` | `page_count(doc: int) -> int` | `page_count(&self, DocumentId) -> Result<i32>` | | `INVALID_ARGUMENT` (unknown doc) |
| `dpdf_parser_unload(dpdf_parser_t*, uint64_t doc, err)` | `void unload(DocumentId)` | `unload(doc: int)` | `unload(&self, DocumentId) -> Result<()>` | frees the document's parsed structure; pages already returned stay valid | `INVALID_ARGUMENT` (unknown doc; while pages of a run are outstanding: cancel first, or read the run to its end) |
| `dpdf_parser_document_info(const dpdf_parser_t*, uint64_t doc, dpdf_document_info_t** out, err)` | `DocumentInfo document_info(DocumentId) const` | `document_info(doc: int) -> DocumentInfo` | `document_info(&self, DocumentId) -> Result<DocumentInfo>` (takes the parser's call lock, as `page_count`: it waits while another thread is inside the run's `next`) | a snapshot of the document's document-level data (§5.1), built now; allowed whenever the document is loaded: before, between and during runs, from any thread (§1.4) | `INVALID_ARGUMENT` (NULL; unknown doc); `DAMAGED`, `UNSUPPORTED`, `UNKNOWN` (a section's reader fails, §5.1) |
| `dpdf_parser_retain` / `dpdf_parser_release` | destructor, `close()` | `close()`, `with`; `copy` raises `TypeError` | `Drop` | | The last release stops and joins the workers. A run retains its parser, so a parser released while its run lives goes with the run's last release. |

### 5.1 Document info

A **detached snapshot** of one loaded document's document-level data (plan §4, b2): it owns its strings and rows and
holds no reference to the PDF reader, so it outlives `dpdf_parser_unload`, the run, the parser and the source. It is
built at the `dpdf_parser_document_info` call from the readers the legacy path uses, unchanged (b3): the catalog's
`/Lang` (the legacy `language`), the `/Metadata` stream as the legacy editor reads it, the structure tree reader's
`marked` and the parser's outline reader (§8.7); and (4d.2) the legacy editor's readers: `pdf_document_info` (version,
`/Info`, the XMP packet, encryption), `pdf_catalog_ops` (page labels; layout, mode and viewer preferences),
`pdf_attachment_ops` (attachments, scripts), and for named and open destinations the editor's resolver with the outline
walk's destination record (§8.7: 1-based pages, b5's integer-page rule). Their text is fixed into valid UTF-8 (a PDF
name may hold any bytes); on valid input it is the editor's text unchanged. A section whose reader fails fails the
whole call (L97): no snapshot, the reader's qpdf error category (`DAMAGED`, `UNSUPPORTED`, `UNKNOWN`), other reader errors
`UNKNOWN`, with a message naming the section (one reader gives version, `/Info`, XMP and encryption); out of
memory is `INTERNAL` with the allocator's message, which need not name the section. Each call builds a new snapshot; nothing is cached. The structure tree
is one JSON text in the legacy shape (5b.1, L159; it closes 4d.S).
There is no form in `DocumentInfo` (L88): form widgets are the page's `WIDGETS` table (§8.4).

| C | C++ (`DocumentInfo`) | Python | Rust | Returns | Errors |
|---|---|---|---|---|---|
| `dpdf_document_info_language(const dpdf_document_info_t*, bool* has_language, dpdf_span_t* language)` | `std::optional<std::string> language()` (a copy) | `language: str \| None` | `language(&self) -> Option<String>` (a copy) | the catalog's `/Lang` as UTF-8 (fixed into valid UTF-8, as legacy); `has_language` false and `{NULL, 0}` when there is none (an empty `/Lang ()` is present and empty) | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_xmp(const dpdf_document_info_t*, bool* has_xmp, const uint8_t** data, size_t* size)` | `std::optional<Column<std::uint8_t>> xmp()` (contiguous, retains the info) | `xmp: memoryview \| None` (`B`, contiguous, retains the info) | `xmp(&self) -> Option<&[u8]>` (borrowed from the info) | the XMP packet: the `/Metadata` stream's bytes with its filters undone, otherwise as stored (L87; not the legacy `meta_xml`, which deletes line breaks and collapses spaces, B41); no text decoding (`xmp_text`, 4f.1); `has_xmp` false and `NULL, 0` when the catalog has no `/Metadata` stream | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_xmp_text(const dpdf_document_info_t*, bool* has_xmp, dpdf_span_t* text)` (4f.1) | `std::optional<std::string> xmp_text()` | `xmp_text` (property, `str \| None`; 4f.4) | `xmp_text(&self) -> Option<String>` (a copy; 4f.5) | the XMP packet as UTF-8 text, as the Python `_decode_xmp` read it before 4f (b6; deleted in 4f.6b): by a BOM (UTF-8, UTF-16 and UTF-32 either way), a first `<` in UTF-16 or UTF-32 without one, else by the XML declaration's encoding when it is UTF-8/16/32, ISO-8859-1 or ASCII under one of Python's codec names or aliases (`latin-1`, `l1`, `us-ascii`, …), else UTF-8 (Python decodes another declared codec, `cp1252`, as that codec); bytes that do not decode read as one U+FFFD per maximal invalid subpart (Python's `errors="replace"`); owned by the info, decoded when it is built; `has_xmp` false (`NULL`, 0) without a packet | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_marked(const dpdf_document_info_t*, bool* marked)` | `bool marked()` | `marked: bool` | `marked(&self) -> bool` | `/MarkInfo /Marked` of a document that has a structure tree (`/StructTreeRoot`), as the legacy `structure.marked`; false without a structure tree | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_version(const dpdf_document_info_t*, dpdf_span_t* pdf_version, int32_t* extension_level)` | `std::string pdf_version()`, `int extension_level()` | `pdf_version: str`, `extension_level: int` | `pdf_version(&self) -> String`, `extension_level(&self) -> i32` | the header's version (`"1.7"`, as qpdf reads it) and the Adobe extension level (0 when none) | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_encryption(const dpdf_document_info_t*, bool* encrypted, int32_t* revision, int32_t* version, int32_t* permissions, int32_t* stream_method, int32_t* string_method, int32_t* file_method)` | `Encryption encryption()`: `bool encrypted`, `std::int32_t revision`, `version`, `permissions`, `EncryptionMethod stream_method`, `string_method`, `file_method` | `encryption: Encryption` (a value with the C++ fields) | `encryption(&self) -> Encryption` (a `Copy` struct with the C++ fields as `pub` fields; `EncryptionMethod::{None, Rc4, Aes, Aesv3, Unknown}`, `#[non_exhaustive]` with `Unrecognized(i32)` for a newer value, §1.6) | the `/Encrypt` parameters as stored (b9): `/R`, `/V`, the raw signed `/P` (ISO 32000-1 table 22: bit 3 print, 4 modify, 5 copy, 6 annotate, 9 fill forms, 10 extract for accessibility, 11 assemble, 12 high-quality print; nothing enforces them; named by `DPDF_PERMIT_*`, §11, 4f.1) and the methods below; all 0 and `NONE` when the document is not encrypted. qpdf reports the methods only for `/V` 4 and 5 (crypt filters): an RC4 document with `/V` 1 or 2 has `NONE` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_page_label(const dpdf_document_info_t*, int32_t page, dpdf_span_t* label, err)` | `std::string page_label(int page)` (a copy) | `page_label(page: int) -> str` | `page_label(&self, page: i32) -> Result<String>` | the label of the **1-based** page as a viewer shows it (prefix and number in the range's style); `"1"`, `"2"`, … without `/PageLabels`. No list by position (b7) | `INVALID_ARGUMENT` (NULL; `page` outside `1..page count`) |
| `dpdf_document_info_page_layout(const dpdf_document_info_t*, bool* has_layout, dpdf_span_t* layout)`, `dpdf_document_info_page_mode(…, bool* has_mode, dpdf_span_t* mode)` | `std::optional<std::string> page_layout()`, `page_mode()` | `page_layout`, `page_mode: str \| None` | `page_layout(&self)`, `page_mode(&self) -> Option<String>` | the catalog's `/PageLayout`, `/PageMode` name with its slash (`/TwoColumnLeft`, `/UseOutlines`), as the legacy editor; `has_*` false (`{NULL, 0}`) when the entry is missing or not a name | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_viewer_preferences(const dpdf_document_info_t*, bool* has_preferences, dpdf_span_t* json)` | `std::optional<std::string> viewer_preferences()` | `viewer_preferences: str \| None` | `viewer_preferences(&self) -> Option<String>` | `/ViewerPreferences` as compact JSON text (b10): the legacy editor's bounded view (three levels deep, cycles cut, names keep their slash, keys sorted, `{"/Direction":"/R2L","/HideToolbar":true}`; keys below); `has_preferences` false when it is not a dictionary | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_structure_tree(const dpdf_document_info_t*, bool* has_structure, dpdf_span_t* json)` (5b.1) | `std::optional<std::string> structure_tree()` | `structure_tree: str \| None` | `structure_tree(&self) -> Option<String>` | the structure tree reader's output (the one the legacy `get_structure()` returned, L159) as compact JSON text (`json.loads`), invalid UTF-8 replaced as for `viewer_preferences`: an object with `marked`, `role_map`, `namespaces` when the tree has `/Namespaces` (and `role_map_ns` when one of them maps a role), `elements` (each element's type, text entries, attributes, 1-based `page_no` and kids, depth first), keys sorted (keys below); byte-equal to the legacy output on the regression corpus (5b.1); `has_structure` false (`NULL`, 0) without a `/StructTreeRoot` dictionary | `INVALID_ARGUMENT` (NULL) |
| `dpdf_document_info_table(const dpdf_document_info_t*, int32_t kind, dpdf_table_t** out, err)` | `OutlineTable outline()`, `InfoTable info()`, `NamedDestinationTable named_destinations()`, `OpenDestinationTable open_destination()`, `AttachmentTable attachments()`, `ScriptTable scripts()` | `outline()`, `info()`, `named_destinations()`, `open_destination()`, `attachments()`, `scripts()`, the C++ names | the C++ names, `-> Result<OutlineTable>` … `Result<ScriptTable>` | a DocumentInfo table: `DPDF_TABLE_OUTLINE 9` (§8.7), `INFO 10` (§8.8), `NAMED_DESTINATIONS 11` (§8.9), `OPEN_DESTINATION 12` (§8.10), `ATTACHMENTS 13` (§8.11), `SCRIPTS 14` (§8.12); the table retains the info | `INVALID_ARGUMENT` (NULL; a page table kind 1–8 or 15, or an unknown kind). `dpdf_page_table` refuses the DocumentInfo kinds in the same way |
| `dpdf_document_info_retain` / `dpdf_document_info_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | `Clone` / `Drop` (`Clone + Send + Sync`) | | |

| Method (`DPDF_CRYPT_…`, C++ `EncryptionMethod::…`, Rust `EncryptionMethod::Rc4` …) | Code |
|---|---:|
| `NONE` (`none`) | 0 |
| `RC4` (`rc4`) | 1 |
| `AES` (`aes`, AES-128) | 2 |
| `AESV3` (`aesv3`, AES-256) | 3 |
| `UNKNOWN` (`unknown`) | 4 |

**The JSON reads** (5c part 3, Q86 (b), L244). Four reads give JSON text whose shape the library sets and keeps:
`viewer_preferences` and `structure_tree` here, the editor's `get_fields` and a page view's `annotations` (§11).
Each is compact UTF-8 (invalid UTF-8 replaced by U+FFFD), its objects' keys sorted; a key in quotes below is the
library's, a key with a slash is the PDF's. Each table lists every key the library writes, its type, when it is
present, and an output of the conformance fixtures (`tests/conformance/`) as the example.

`viewer_preferences` (`pdf_catalog_ops::read_settings`, `src/edit/catalog_ops.h:164-186`): the
`/ViewerPreferences` dictionary as stored, in the bounded view of a PDF object (`pdf_object_json`,
`src/edit/object_json.h:82-143`); no key is added or required.

| Key | Type | Present | Value |
|---|---|---|---|
| each key of the dictionary, with its slash (`/HideToolbar`, `/Direction`, `/PrintPageRange`, …; ISO 32000-1 table 150) | by its value, below | when the dictionary has it | its value |

Example (`docinfo.pdf`): `{"/Direction":"/R2L","/HideToolbar":true}`.

The bounded view of a PDF value, here and in a page view's `annotations` (§11):

| PDF value | JSON |
|---|---|
| boolean, integer, real | `true` or `false`, a number |
| name | a string with its slash (`"/R2L"`) |
| string | a string, the text as UTF-8 |
| null, or a reference to a missing object | `null` |
| array | an array |
| dictionary; a stream | an object (a stream's is its dictionary), keys with their slash |
| a container past the depth (the preferences: 3 levels, the dictionary the first; an annotation: 4), or an indirect one already on the path (a cycle) | the string `"[...]"` (an array) or `"<<...>>"` (a dictionary) |
| any other object | its PDF syntax as a string |

`structure_tree` (`pdf_structure`, `src/parse/qpdf/structure.h:115-200`; elements `:242-339`, kids `:341-410`):
present when the catalog has a `/StructTreeRoot` dictionary. The top-level object:

| Key | Type | Present | Value |
|---|---|---|---|
| `"marked"` | boolean | always | `/MarkInfo /Marked`; false when absent (as `marked()`) |
| `"role_map"` | object | always | the tree's `/RoleMap`: each type name to the name it maps to, both with their slash; `{}` without one |
| `"namespaces"` | array of strings | the tree has a `/Namespaces` array | the `/NS` URI of each namespace in it, in order (PDF 2.0) |
| `"role_map_ns"` | object | a namespace has a `/RoleMapNS` with an entry | URI to an object of type name to `[type name, URI]`; the URI is `null` for a bare name (the default namespace) |
| `"elements"` | array of elements | always | the elements of the tree's `/K`, in order, each with its kids |

An element:

| Key | Type | Present | Value |
|---|---|---|---|
| `"id"` | string | always | `"obj gen"` of the element's object (`"18 0"`), `""` for a direct object |
| `"order"` | integer | always | its 0-based position in the walk, depth first over the whole tree |
| `"type"` | string | always | `/S` with its slash (`"/P"`), `""` when it is not a name |
| `"kind"` | string | on a kid only | `"element"` (a top-level element has no `"kind"`) |
| `"namespace"` | string | `/NS` is a namespace with an `/NS` string | its URI |
| `"title"`, `"lang"`, `"alt"`, `"actual_text"`, `"expansion"` | string | the entry is a string | `/T`, `/Lang`, `/Alt`, `/ActualText`, `/E` |
| `"element_id"` | string | `/ID` is a string | `/ID` |
| `"page_no"` | integer | `/Pg` is a page of the document | that page, 1-based |
| `"attributes"` | object | the element has `/C` or `/A` | each owner (`/O` with its slash: `/Layout`, `/Table`, …; `""` without `/O`) to an object of attribute name to value: the classes' attributes (`/C`), then the element's own (`/A`) over them |
| `"bbox"` | object | `"attributes"` has a `/Layout` `/BBox` of four numbers and `"page_no"` is set | that box ordered, in the page frame of the crop box (§1.11), as the cells: `"l"`, `"b"`, `"r"`, `"t"` (numbers) and `"coord_origin"` `"BOTTOMLEFT"` |
| `"ref"` | array of strings | `/Ref` is an array | the `"id"` of each object it names |
| `"kids"` | array | always | the kids in `/K`, in order: elements, and the two kinds below |

A kid that is no element:

| Key | Type | Present | Value |
|---|---|---|---|
| `"kind"` | string | always | `"mcid"` (an integer kid or an `/MCR`) or `"objref"` (an `/OBJR`) |
| `"mcid"` | integer | `"mcid"` | the marked-content id; -1 for an `/MCR` without an integer `/MCID` |
| `"obj"` | string | `"objref"` | the `"id"` of its `/Obj`, `""` without one |
| `"subtype"` | string | `"objref"` | its `/Obj`'s `/Subtype` with its slash, `""` without one |
| `"page_no"` | integer | a page is known | an `/MCR`'s or `/OBJR`'s own `/Pg`, else its element's, 1-based |

Left out: an element nested deeper than 64 levels, one already walked (a cycle), and a kid that is neither an
integer nor a dictionary. Example (`docinfo.pdf`):

```json
{"elements":[{"id":"18 0","kids":[{"kind":"mcid","mcid":0,"page_no":1}],"order":0,"page_no":1,"type":"/P"}],"marked":true,"role_map":{}}
```

## 6. Run

### 6.1 Requests

A request names one loaded document, a selection of its pages and how to decode them. The C builder is owned by
the caller (no retain, like `dpdf_error_t`); `dpdf_run_create` copies it. In C++ a `PageRequest` is a value.

| C | C++ (`PageRequest`) | Python | Rust (`PageRequest`) | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_request_create(uint64_t doc, dpdf_request_t** out, err)` | `static PageRequest all(DocumentId, DecodeOptions = {})` | `PageRequest.all(doc, renderable=False)` | `PageRequest::all(doc)` | every page, parse-only | `INVALID_ARGUMENT` (NULL) |
| `dpdf_request_set_range(dpdf_request_t*, int32_t first, int32_t last, err)` | `static PageRequest range(DocumentId, int first, int last, DecodeOptions = {})` | `PageRequest.range(doc, first, last, renderable=False)` (`last` may be any `int`, e.g. `sys.maxsize`) | `PageRequest::range(doc, first, last)` | pages `first..last` inclusive (1-based); a `last` beyond the document is clipped | `INVALID_ARGUMENT` (`first < 1`, `last < first`) |
| `dpdf_request_set_pages(dpdf_request_t*, const int32_t* pages, size_t n, err)` | `static PageRequest pages(DocumentId, std::vector<std::int32_t>, DecodeOptions = {})` | `PageRequest.pages(doc, pages: Sequence[int], renderable=False)` | `PageRequest::pages(doc, &[i32])` | these pages, sorted and de-duplicated; `pages` may be NULL when `n == 0` | `INVALID_ARGUMENT` (a page `< 1`; at `dpdf_run_create`: a page beyond the document) |
| `dpdf_request_set_renderable(dpdf_request_t*, bool renderable, err)` | `DecodeOptions{bool renderable = false; …}` | `renderable=` of the factories; `request.document` | `.renderable(bool)` (a builder; C++ `DecodeOptions`); `request.document()` | keep what `dpdf_page_render` needs (embedded font programs, image samples) for this request's pages; a parse-only page does not defilter the samples of image XObjects (b8); inline images, which come inside the content stream, are still defiltered (B34) | `INVALID_ARGUMENT` (NULL; at `dpdf_run_create`: `renderable` with `keep_shapes` or `keep_bitmaps` off, a render draws both, or with `keep_char_cells`, `create_word_cells` and `create_line_cells` all off, the text is drawn only when a cell table is built, L77) |
| `dpdf_request_set_<option>(dpdf_request_t*, value, err)`, one per decode option below | the `DecodeOptions` field of the same name | the keyword argument of the same name of the factories, keyword-only (`keep_shapes=True`, …; `page_boundary: PageBoundary`) | the `DecodeOptions` field of the same name (public fields, `Default` = the defaults below, `renderable` included; `page_boundary: PageBoundary::Crop`, `Media`), set by `.options(DecodeOptions)`; `.renderable(bool)` sets that one field | the decode options of this request's pages; a request that sets none decodes as before 4b.2 | `INVALID_ARGUMENT` (NULL; a value outside its range) |
| `dpdf_request_set_eager_render(dpdf_request_t*, const dpdf_render_config_t* config_or_null, err)` | `DecodeOptions::eager` (`std::optional<RenderConfig>`) | `eager: RenderConfig \| None = None` of the factories, keyword-only (copied into the request) | `DecodeOptions::eager` (`Option<RenderConfig>`) or `.eager(RenderConfig)` (a builder) | the request's pages are rendered with `config` (copied; NULL clears it) in the worker after decoding, from the finished page, before the page is queued (4c.1, b2); the page keeps that image (§7). Images are decoded for the eager scale: an oversampled JPEG or JPEG 2000 decodes at a reduced resolution (derived, not an option), and a render at another scale, finer or coarser, decodes it again for that scale, so the pixels do not depend on the route (§7, L236; it supersedes D-N7's "none means full resolution"); a config without a scale (a canvas size, or neither) decodes them for the scale it draws at, the canvas size over the page size (§7, L242). The eager render's timings are in `TIMINGS` (§8.6) | `INVALID_ARGUMENT` (NULL request; `config` with a crop, the eager image is the page image; both a scale and a canvas size; at `dpdf_run_create`: an eager render without `renderable`, b3) |
| `dpdf_request_release(dpdf_request_t*)` | (the SDK builds and releases the C requests inside `Parser::run`) | (as C++) | (as C++) | | |

**Decode options** (L69–L71; the defaults are the engine's `decode_config` defaults). Content switched off reads
as `MISSING_CONTENT`, never as an empty result (plan §5).

| Option (C setter `dpdf_request_set_…`, C++ `DecodeOptions::…`) | Type, default | Effect |
|---|---|---|
| `keep_shapes` | bool, true | off: no shapes are kept; `SHAPES`, `dpdf_page_shape_lines`, `dpdf_page_connected_shape_bounds` and `intersects` with `SHAPES` are `MISSING_CONTENT` (L69) |
| `keep_bitmaps` | bool, true | off: no image placements are kept; `IMAGES` and `intersects` with `BITMAPS` are `MISSING_CONTENT` |
| `keep_clips` | bool, true | track clip paths for the cells' clip box (`has_clip_bbox`, `clip_*`) also when shapes are off |
| `keep_char_cells` | bool, true | off: `CHAR_CELLS` is `MISSING_CONTENT`; chars are still built for the word and line cells (L71) |
| `create_word_cells` | bool, true | off: `WORD_CELLS` and `dpdf_page_text(LAYOUT)` are `MISSING_CONTENT` |
| `create_line_cells` | bool, true | off: `LINE_CELLS` and `dpdf_page_text(PLAIN)` are `MISSING_CONTENT` |
| `keep_glyphs` | bool, false | on: a glyph without a Unicode mapping reads `GLYPH<…>` instead of U+FFFD |
| `char_normalization` | bool, true | fold typographic dashes (U+2012–U+2015) and the minus sign (U+2212) to `-`, on top of the folds that always apply (below) |
| `apply_actual_text` | bool, true | substitute `/ActualText` for the text drawn under it |
| `detect_occluded_text` | bool, true | a glyph that a later opaque paint covers entirely reads `visibility` `OCCLUDED` (§8.1): an axis-aligned rectangle fill or an image without mask or soft mask, at full alpha, in the Normal blend mode, inside a clip that is known exactly. Needs `keep_shapes` or `keep_clips` (the clip in force); with both off nothing is occluded. Off: such text reads `PAINTED` (upstream #501, Q121) |
| `remove_duplicate_cells` | bool, true | drop text drawn twice over itself |
| `page_boundary` | `int32_t` box, `DPDF_BOX_CROP` (C++ `PageBoundary::crop`, `media`) | the page frame's origin and extent: the crop box or the media box; any other box is `INVALID_ARGUMENT` |
| `min_visible_clip_extent` | double, `1e-3` | a clip path at most this wide or high does not clip an image (`is_visible`, `visible_*`); not finite or `< 0` is `INVALID_ARGUMENT` |
| `keep_image_bytes` | bool, false | on: `dpdf_page_encoded_image` gives each placement's bytes (§9), also on a parse-only page, which then defilters the image samples as a renderable page does (b12; D-R5); off: it is `MISSING_CONTENT`, also on a renderable page, which holds the samples anyway (one rule per switch, plan §5). With `keep_bitmaps` off there are no placements and it is `MISSING_CONTENT` too (4c.2) |
| `max_num_lines`, `max_num_bitmaps` | `int32_t`, `-1` (C++ `std::optional<int>`, Python `int \| None`, Rust `Option<u32>`; `nullopt`/`None`: no cap) | 5c part 1 (L188 (3)): a page with more shape rows (subpaths, the `SHAPES` table), or more image rows (`IMAGES`), than the cap fails as a page error `OVER_LIMIT`, in a run and in the editor's `page(n)`; at the cap it passes. The counts are the table rows the caller would see, so with `keep_shapes` (`keep_bitmaps`) off a cap never trips. The check runs after the decode: it fails the page, it does not limit the work. Below `-1` is `INVALID_ARGUMENT` (Rust cannot express it) |

With every cell switch off, `intersects` with `CHARS` is `MISSING_CONTENT` (the chars are not built). Not exposed
(L70): the deprecated contraction fields, `populate_json_objects`, the render-internal font-program, image-sample
and resolution switches (`renderable`, `keep_image_bytes` and the eager scale set them, 4c.1, 4c.2), `do_sanitization`,
and `keep_qpdf_warnings`.

**Text folds** (always on; 7.28.0 had no opt-out either; `audit-6b` §4). Each char cell's text is folded before the word
and line cells and `text()` are built from it: the ligatures U+FB00–U+FB04 (`ﬀ ﬁ ﬂ ﬃ ﬄ`) and the glyph names
`f_f`, `f_i`, `f_l`, `f_f_i`, `f_f_l` (also with a leading `/` or `\`) become their letters; U+2000–U+200A become a
space; U+200B–U+200F are removed; U+2010 and U+2011 become `-`; U+2018, U+2019 and U+201B become `'`, U+201C–U+201F
`"`, U+201A `,`; a whole text `/A_B` or `/A_B_C` of single ASCII letters becomes `AB`, `ABC`. `char_normalization`
adds the dashes and the minus above. The text before the folds is not kept.

Several requests may name one document (for example pages 1–3 parse-only and page 5 renderable), but no two
requests of one run may select the same (document, page): that run is refused with `INVALID_ARGUMENT` (L62).
There is no random access to one page of a parser: a page is read by running a request for it.

### 6.2 Runs

| C | C++ (`Run`, move-only) | Python (`Run`) | Rust (`Run`, not `Clone`) | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_run_create(dpdf_parser_t*, const dpdf_request_t* const* requests, size_t n, dpdf_run_t** out, err)` | `Run Parser::run(std::span<const PageRequest>)`, `Run Parser::run(std::initializer_list<PageRequest>)` | `Parser.run(requests: Sequence[PageRequest]) -> Run` | `Parser::run(&self, &[PageRequest]) -> Result<Run>` | `n ≥ 1` requests; starts the workers; retains the parser | `INVALID_ARGUMENT` (no request, NULL, an unknown document, a page beyond the document, overlapping requests, a run of this parser still running), `FATAL` (no worker thread could start; nothing started) |
| `dpdf_run_total(const dpdf_run_t*, int64_t* total)` | `std::int64_t total()` | `total: int` (property) | `total(&self) -> i64` | the sum of the selection sizes, unchanged by cancel | `INVALID_ARGUMENT` (NULL) |
| `dpdf_run_next(dpdf_run_t*, int32_t* state, uint64_t* doc, int32_t* page_number, dpdf_page_t** page, err)` | `std::optional<PageResult> next()`; `begin()`/`end()` | `next() -> PageResult \| None`; `for r in run` | `impl Iterator for Run` (`Item = Result<PageResult>`, by `&mut`: one consumer); `for r in &mut run` | blocks for the next result; single consumer | see below |
| `dpdf_run_cancel(dpdf_run_t*, err)` | `void cancel()` | `cancel()` (without the call mutex, §1.9) | `cancel(&self) -> Result<()>`; from another thread `run.canceller().cancel()` (`Canceller`: `Clone + Send + Sync`) | from any thread; drops every undelivered page; `next` then returns `CANCELLED` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_run_cancel_document(dpdf_run_t*, uint64_t doc, err)` | `void cancel_document(DocumentId)` | `cancel_document(doc: int)` | `cancel_document(&self, DocumentId)`; `Canceller::cancel_document` | from any thread; drops that document's undelivered pages; the run goes on with the others | `INVALID_ARGUMENT` (NULL) |
| `dpdf_run_retain` / `dpdf_run_release` | destructor, `close()` | `close()`, `with`; `copy` raises `TypeError` | `Drop` cancels, then releases; a `Canceller` retains the run | the last release of a running run cancels it, wakes blocked workers and joins them | |

`state` after `dpdf_run_next`:

| State | Status | Out-parameters |
|---|---|---|
| `DPDF_RUN_PAGE` (1) | `OK` | `doc`, `page_number` (1-based), `*page` a new handle |
| `DPDF_RUN_PAGE_ERROR` (2) | `OK` | `doc`, `page_number`; `*err` (if `err` is not NULL) a new error the caller releases: the page error's category (§1.3, page errors) with the page number; `*page` NULL. The run goes on |
| `DPDF_RUN_DONE` (3) | `OK` | the run delivered every page (or `cancel_document` emptied it); later calls return `DONE` again |
| `DPDF_RUN_FATAL` (4) | `FATAL` | `*err` names the cause; the run is over; later calls return `FATAL` again |
| `DPDF_RUN_CANCELLED` (5) | `OK` | `dpdf_run_cancel` ended the run (A4: quietly, not an error); later calls return `CANCELLED` again. C++: `next()` returns `std::nullopt` |

- **Order.** Pages arrive in completion order. No order is promised, for any `threads`, within or across
  documents (L62); each result names its document and page.
- **One running run per parser.** A run is *running* until it is terminal (`DONE`, `CANCELLED`, `FATAL`, or
  every page delivered). A new run, or a load, is refused while one is running. Once it is terminal, a new run or
  a load **detaches** it, without releasing it: the old handle keeps returning its terminal state from `next`, its
  `cancel` calls are no-ops, and its release does not touch the new run (L62). Retries are new runs.
- **`max_pending_results`** bounds the number of finished results queued for the consumer. It does not bound the
  source buffers, the pages being decoded (up to `threads` more), the pages the caller holds, or the size of a
  page.
- **Cancel.** `cancel` and `cancel_document` drop queued and buffered pages at once; pages a worker has already
  claimed finish decoding and are discarded, so a release or a new run after a cancel waits for them (§1.4).
  Repeated calls, an unknown document and calls on a terminal or detached run are no-ops.

## 7. Page

**Frames.** Every position a page reports is in its page frame; the editor (§11) reads and writes PDF user space
(§1.11). The page's `from_user_space` and `to_user_space` (below) map between the two.

**Same pixels on every route (5c part 3, L236).** For one page, one scale and one set of render options, `render(s)`
and `crop(r, s)` (the region `r` of that render) give the same pixels however the page came and whenever it is
rendered: decoded with an eager render at `s`, with one at another scale (finer or coarser), or without one;
rendered at once or later; cut from the eager image, from the crop slot or from a new render. A render at a scale
decodes each JPEG and JPEG 2000 image at the size an eager render at that scale decodes it (reduced when the image
is oversampled, §6.1). The canvas form (a config without a scale: a canvas size, or neither) decodes them the same
way for the scale it draws at, the canvas size over the page size (the larger of the two axes), on every route
(L242). An image inside a tiling pattern decodes for the scale the page draws at, or for the tile's when finer
(L255); a copy of it shifted by a step, where a cell wider or taller than its step overlaps its neighbours, decodes as
the cell itself (Q106, L258). So one output size and one scale drawn at give one image, whatever the form: a render
whose canvas size, scale drawn at and options equal the eager render's returns the eager image (b4). A canvas the size of a scale's
render draws at that scale only up to the rounding of the size to whole pixels, so the two forms of one size can
draw other samples (`fractional.pdf`: a 401 × 401 canvas draws at 2.005, `render(2.0001)` at 2.0001, both 401 ×
401). Against 7.28.0 (L236 (3), L242, L255), these decode for the scale they draw at where 7.28.0 drew other
samples: a coarser render after a finer eager render (7.28.0: the finer samples), a canvas render after an eager
render at a scale (7.28.0: the eager samples, or a decode for the canvas when finer), a render at a scale after an
eager canvas render and the eager canvas render itself (7.28.0: full resolution), and inside a tiling pattern a
finer render after a coarser eager render (7.28.0: the coarser eager samples). An eager render at a scale, rendered
at that scale, is unchanged, but for an overlapping cell drawn finer than the page: 7.28.0 decodes the cell's image
for the tile's scale and draws its shifted copy with the eager samples, coarser, where pdfium and docling-pdf draw
both as the cell (`pattern_overlap_magnified.pdf`: 17,940 of 40,000 pixels, at most 109 of 255, at 1; 72,241 of
160,000, at most 182, at 2), a difference by the owner's choice (Q106, L258).

**The render rule (the owner, L258).** Rendering ahead (an eager render) or later makes no difference, and a render
at a canvas size or at a scale of the same size makes no difference (up to the rounding above); where 7.28.0 is
itself route-dependent or a case is in doubt, the pixels follow what is closer to pdfium.

| C | C++ (`Page`) | Python (`Page`) | Rust (`Page`, `Clone + Send + Sync`) | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_page_number(const dpdf_page_t*, int32_t*)` | `int number()` | `number: int` | `number(&self) -> i32` | 1-based | `INVALID_ARGUMENT` (NULL) |
| `dpdf_page_is_renderable(const dpdf_page_t*, bool*)` | `bool is_renderable()` | `is_renderable: bool` | `is_renderable(&self) -> bool` | the `renderable` of the request that selected the page | `INVALID_ARGUMENT` (NULL) |
| `dpdf_page_box(const dpdf_page_t*, dpdf_box box, double* x0, double* y0, double* x1, double* y1, err)`; `dpdf_page_size(const dpdf_page_t*, double* width, double* height)`; `dpdf_page_rotation(const dpdf_page_t*, int32_t* degrees)`; `dpdf_page_user_unit(const dpdf_page_t*, double*)` | `Geometry geometry()`: `Rect media, crop, bleed, trim, art`; `double width, height`; `int rotation`; `double user_unit` | `geometry: Geometry`, with the same read-only attributes | `geometry(&self) -> Geometry`: `media`, `crop`, `bleed`, `trim`, `art: Rect`; `width`, `height: f64`; `rotation: i32`; `user_unit: f64` (public fields, `Copy`) | `DPDF_BOX_MEDIA 1`, `_CROP 2`, `_BLEED 3`, `_TRIM 4`, `_ART 5`. The boxes are in the page frame (5c part 2, L197): turned by `/Rotate`, less the turned `page_boundary` box's origin, so the crop box reads `0 0 width height` on a crop-box decode and a larger media box can go negative (`offset_crop.pdf` page 2, `/Rotate 90`, crop box `50 60 550 700` in a 612 × 792 media box: crop `0 0 640 500`, media `-60 -62 732 550`; with `page_boundary` the media box, media `0 0 792 612`, crop `60 62 700 562`); 7.28.0 reported them in the stored frame (turned, not shifted), which is the page frame box plus the crop box's turned origin; a missing box is the crop box (bleed, trim, art) or the media box (crop). `size` is the page frame's (the `page_boundary` box, the crop box by default, after `/Rotate`). `rotation` is the `/Rotate` the decoder applied, normalised to 0, 90, 180 or 270; it is not the legacy `PdfPageGeometry.angle`, which is the residual after normalisation (0 for that page; b11). `user_unit` is `/UserUnit`, 1 when absent; nothing else is scaled by it | `INVALID_ARGUMENT` (NULL; unknown `box`) |
| `dpdf_page_from_user_space(const dpdf_page_t*, double x0, double y0, double x1, double y1, double* out_x0, double* out_y0, double* out_x1, double* out_y1, err)`; `dpdf_page_to_user_space(…)`, the same parameters (5c part 2) | `Rect from_user_space(const Rect&)`, `std::pair<double, double> from_user_space(double x, double y)`; `to_user_space`, the same two | `from_user_space(rect: Rect) -> Rect`, `from_user_space(x: float, y: float) -> tuple[float, float]`; `to_user_space`, the same two (overloads) | `from_user_space(&self, Rect) -> Result<Rect>`, `from_user_space_point(&self, f64, f64) -> Result<(f64, f64)>`; `to_user_space`, `to_user_space_point` | `from`: a rect (a point: `x0 == x1`, `y0 == y1`) of PDF user space in this page's page frame, the frame it was decoded with (its `/Rotate` and `page_boundary`): both corners turned and shifted as the cells are; `to`: the inverse. The result is ordered (`x0 ≤ x1`, `y0 ≤ y1`), so `from_user_space` of a link's raw `/Rect` equals its `HYPERLINKS` box even for a `/Rect` stored reversed (L211, L212). The mapping turns by a multiple of 90° through the engine's sine and cosine: a round trip is exact for most values and within about 1e-13 otherwise. No matrix: rect and point calls are the form L197 (3) allows (scoping §3.2.2) | `INVALID_ARGUMENT` (NULL) |
| `dpdf_page_table(const dpdf_page_t*, int32_t kind, dpdf_table_t** out, err)` | `CellTable cells(CellKind)` (`char_cells`, `word_cells`, `line_cells`); `ShapeTable shapes()`; `ImageTable images()`; `WidgetTable widgets()`; `LinkTable hyperlinks()`; `AnnotationTable annotations()`; `TimingTable timings()` | `cells(kind: CellKind) -> CellTable`; `shapes() -> ShapeTable`; `images() -> ImageTable`; `widgets() -> WidgetTable`; `hyperlinks() -> LinkTable`; `annotations() -> AnnotationTable`; `timings() -> TimingTable` | `cells(&self, CellKind) -> Result<CellTable>` (`CharCells`, `WordCells`, `LineCells`); `shapes(&self) -> Result<ShapeTable>`; `images()`, `widgets()`, `hyperlinks()`, `annotations()`, `timings()` `-> Result<ImageTable>`, `Result<WidgetTable>`, `Result<LinkTable>`, `Result<AnnotationTable>`, `Result<TimingTable>` | `DPDF_TABLE_CHAR_CELLS 1`, `_WORD_CELLS 2`, `_LINE_CELLS 3`, `_SHAPES 4`, `_IMAGES 5`, `_WIDGETS 6`, `_HYPERLINKS 7`, `_TIMINGS 8`, `_ANNOTATIONS 15` (§8.13, 5c part 2) | `INVALID_ARGUMENT` (unknown kind), `MISSING_CONTENT` (the table's content was switched off, §6.1) |
| `dpdf_page_render(const dpdf_page_t*, double scale, dpdf_image_t** out, err)` | `Image render(double scale)` | `render(scale: float) -> Image` | `render(&self, scale: f64) -> Result<Image>` | `scale` in multiples of 72 ppi; `dpdf_page_render_with_config` with only the scale set | `INVALID_ARGUMENT` (`scale` not finite or ≤ 0), `MISSING_CONTENT` (not renderable) |
| `dpdf_page_crop(const dpdf_page_t*, double x0, double y0, double x1, double y1, double scale, dpdf_image_t** out, err)`; `dpdf_page_release_render_cache(const dpdf_page_t*)` | `Image crop(const Rect&, double scale)`, `void release_render_cache()` | `crop(rect: Rect, scale: float) -> Image`, `release_render_cache()` (GIL released) | `crop(&self, Rect, f64) -> Result<Image>`, `release_render_cache(&self)` | 5c part 2 (L194, D12): the pixels of `dpdf_page_render_with_config` at `scale` with the crop `rect` (page frame) and the page's eager render options (the defaults on a page without one; the canvas size forms are not taken). At the eager canvas size it is cut from the eager image; at another scale the page is rendered once into the page's one slot and cut from it, later crops at that scale reuse the slot, a crop at a new scale replaces it; never interpolated. The slot is freed by `release_render_cache` and with the page (Q72; a `dpdf_parser_unload` does not reach it; §1.4). Thread-safe (§1.4). The returned image is a copy of the region. `release_render_cache` ignores NULL | `INVALID_ARGUMENT` (NULL; `scale` not finite or ≤ 0; a crop not finite or not `x0 < x1`, `y0 < y1`, or empty on the image), `MISSING_CONTENT` (not renderable) |
| `dpdf_page_render_with_config(const dpdf_page_t*, const dpdf_render_config_t*, dpdf_image_t** out, err)` | `Image render(const RenderConfig&)` | `render(config: RenderConfig) -> Image` (GIL released; the config is copied first) | `render_with(&self, &RenderConfig) -> Result<Image>` | a render config (below). When the page was rendered eagerly and `config` resolves to the same canvas size and has every other option equal, the result is the eager image (the same buffer, no render; b4), cut when `config` has a crop; otherwise the page is rendered now from its instructions with fresh caches. A crop is a box in the page frame (§7 `intersects`); it is mapped onto the canvas, which is always the page's crop box after `/Rotate`, each edge rounded to the nearest pixel (half to even, as the legacy `round`) and clamped to the image; that region is copied into the new image (b8) | `INVALID_ARGUMENT` (NULL; both a scale and a canvas size; a crop empty on the image), `MISSING_CONTENT` (not renderable) |
| `dpdf_page_intersects(const dpdf_page_t*, double x0, double y0, double x1, double y1, uint32_t content_mask, bool* out, err)` | `bool intersects(const Rect&, ContentMask)`; `Rect{x0, y0, x1, y1}`; `ContentMask::chars`, `shapes`, `bitmaps`, combined with `\|` | `intersects(box: Rect, mask: ContentMask) -> bool`; `Rect(x0, y0, x1, y1)`; `ContentMask` is a flag enum (`\|`) | `intersects(&self, Rect, ContentMask) -> Result<bool>`; `Rect { x0, y0, x1, y1 }`; `ContentMask::CHARS`, `SHAPES`, `BITMAPS`, combined with `\|` | a box in the page frame; `CHARS` counts only the cells whose `visibility` is `PAINTED` (§8.1; upstream #501: before, every cell but `Tr` 3 and 7); `DPDF_CONTENT_CHARS 1`, `_SHAPES 2`, `_BITMAPS 4` | `INVALID_ARGUMENT` (mask 0 or unknown bits), `MISSING_CONTENT` (a masked content switched off, §6.1) |
| `dpdf_page_text(const dpdf_page_t*, int32_t mode, dpdf_span_t* out, err)` | `std::string text(TextMode = TextMode::plain)`; `TextMode::plain`, `layout` | `text(mode: TextMode = TextMode.plain) -> str` (GIL released) | `text(&self, TextMode) -> Result<String>` (one copy); `TextMode::Plain`, `Layout`; a mode outside the enum cannot be expressed | `DPDF_TEXT_PLAIN 1`: the line cells' text, one line each, joined by `\n`; `DPDF_TEXT_LAYOUT 2`: the word cells laid out on a character grid that keeps columns, indentation and blank lines (`pdf_text_layout`, `src/edit/text_layout.h`, the one implementation, b7). The span is UTF-8, not NUL-terminated, owned by the page (§1.2); C++ copies it once | `INVALID_ARGUMENT` (NULL, unknown mode), `MISSING_CONTENT` (line cells, for PLAIN, or word cells, for LAYOUT, not created) |
| `dpdf_page_shape_lines(const dpdf_page_t*, bool horizontal, bool vertical, double tolerance, dpdf_table_t** out, err)` | `BoxTable shape_lines(const ShapeLineOptions& = {})`; `ShapeLineOptions{bool horizontal = true; bool vertical = true; double tolerance = 1e-3;}` | `shape_lines(horizontal=True, vertical=True, tolerance=0.001) -> BoxTable` (GIL released) | `shape_lines(&self, ShapeLineOptions) -> Result<BoxTable>`; `ShapeLineOptions { horizontal, vertical, tolerance }`, `Default` as C++ | the visible stroked segments within `tolerance` of horizontal or vertical (in the page frame, after `/Rotate`), clipped, as a **box table**: one row per segment, fields `x0`, `y0`, `x1`, `y1` (F64, contiguous, owned by the table; b9) | `INVALID_ARGUMENT` (NULL; `tolerance` not finite or `< 0`; neither direction), `MISSING_CONTENT` (`keep_shapes` off) |
| `dpdf_page_connected_shape_bounds(const dpdf_page_t*, double tolerance, dpdf_table_t** out, err)` | `BoxTable connected_shape_bounds(double tolerance = 0)` | `connected_shape_bounds(tolerance=0.0) -> BoxTable` (GIL released) | `connected_shape_bounds(&self, tolerance: f64) -> Result<BoxTable>`; `BoxTable`: `x0()` … `y1() -> Result<Column<f64>>`, contiguous (`as_slice()` is `Some`) | the bounds of each group of visible shapes whose boxes touch within `tolerance`, as a box table | as `shape_lines`, without the direction case |
| `dpdf_page_encoded_image_count(const dpdf_page_t*, size_t* count, err)`; `dpdf_page_encoded_image(const dpdf_page_t*, size_t index, dpdf_encoded_image_t** out, err)` | `std::vector<EncodedImage> encoded_images()`; `EncodedImage encoded_image(std::size_t index)` | `encoded_images() -> list[EncodedImage]`; `encoded_image(index: int) -> EncodedImage` (GIL kept, §1.9) | `encoded_images(&self) -> Result<Vec<EncodedImage>>`; `encoded_image(&self, usize) -> Result<EncodedImage>` | one encoded image per `IMAGES` row (§8.3), in its order, visible or not; `count` is that table's row count, but needs `keep_image_bytes` (to loop over `decoded_image`, take the `IMAGES` row count; L244, IC7). Each call builds a new handle with its own copy of the bytes (§9), which outlives the page | `INVALID_ARGUMENT` (NULL; `index >= count`), `MISSING_CONTENT` (decoded without `keep_image_bytes`, or with `keep_bitmaps` off) |
| `dpdf_page_retain` / `dpdf_page_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | `Clone` / `Drop` | | |

**Render config** (4c.1; L79 A1, L80 A3). C: a caller-owned builder like `dpdf_request_t` (no retain):
`dpdf_render_config_create(dpdf_render_config_t** out, err)`, one `dpdf_render_config_set_<option>(config, value,
err)` per option below, `dpdf_render_config_release`; a render or `dpdf_request_set_eager_render` reads it at the
call. C++: `struct RenderConfig` with public fields, the defaults below. Python: `RenderConfig(*, scale=None,
canvas_width=0, canvas_height=0, crop=None, format=PixelFormat.rgba8, …)`, keyword-only, with read-write attributes of
the same names and defaults; they are values (`crop: Rect | None` and `color_widgets: list[int]` of three
are copies: assign a new one to change it); as in C++, the values are
checked when the config is used (a render, or `Parser.run` for `eager`). Rust: `struct RenderConfig` (`Copy`) with
public fields as C++ (`scale: Option<f64>`, `canvas_width`, `canvas_height: i32`, `crop: Option<Rect>`,
`format: PixelFormat`, `color_widgets: [i32; 3]`, …), `Default` = the defaults below, checked when used (a render,
or `Parser::run` for `eager`); `PixelFormat::Unrecognized(n)` reaches the C check and is refused there
(`INVALID_ARGUMENT`, Q94), and Python's `RenderConfig(format=PixelFormat(99))` is a `TypeError`. A setter refuses
a value outside its range with `INVALID_ARGUMENT`; a NULL config is `INVALID_ARGUMENT`.

| Option (C setter `dpdf_render_config_set_…`, C++ `RenderConfig::…`) | Type, default | Effect |
|---|---|---|
| `scale` | double, unset (C++ `std::optional<double>`) | multiples of 72 ppi, finite and `> 0` as a 32-bit float; with neither a scale nor a canvas size the page renders at scale 1; a scale together with a canvas size is refused at the render |
| `canvas_size` (C, `width, height`); C++ `canvas_width`, `canvas_height` | `int32_t`, 0 | the image size in pixels of the page as displayed; 0 derives that side from the other and the page's aspect; both 0: unset; `< 0` is refused |
| `crop` (C `x0, y0, x1, y1`; C++ `std::optional<Rect>`) | none | the region of the image to keep, a box in the page frame (finite, `x0 < x1`, `y0 < y1`); see `dpdf_page_render_with_config` |
| `format` | `int32_t`, `DPDF_PIXEL_RGBA8` (C++ `PixelFormat::rgba8`) | the only format (L80 A3); another value is refused |
| `render_text`, `render_shapes`, `render_shadings` | bool, true | draw the text, the vector shapes, the shadings |
| `render_non_rect_clip_masks` | bool, true | apply non-rectangular clip paths (off: rectangular clips only) |
| `render_soft_masks` | bool, true | composite through `/SMask` soft masks (off: such paint lands unmasked) |
| `min_stroke_width` | double, 1 | the thinnest stroke in device pixels (finite and `>= 0` as a 32-bit float) |
| `resolve_fonts` | bool, true | look a font name up among the system fonts (off: the built-in fallback font) |
| `use_embedded_fonts` | bool, true | draw with an embedded font program when the text has one |
| `font_similarity_cutoff` | double, 0.75 | the least name similarity of a system-font match, in `[0, 1]` |
| `fit_glyph_bbox_to_target` | bool, false | scale glyph outlines to fit the glyph box |
| `draw_text_bbox`, `draw_text_basepoint` | bool, false | debug overlays: each text cell's box, its base point |
| `display_widgets` | bool, false | debug overlay: each widget's box, filled in `color_widgets` |
| `color_widgets` (C `r, g, b`; C++ `std::array<int, 3>`) | `int32_t` × 3, `0, 153, 255` | each channel in `[0, 255]` |
| `glyph_bbox_cache_capacity` (5c part 3, L231) | `int64_t`, 65,536 (Python `int`, Rust `i64`) | the most glyph boxes the render's glyph-box cache keeps, `>= 0` (`< 0` is refused); 0: no cache. No pixel changes. The cache reserves room for that many entries when the render starts (an eager render: when the worker's cache is made, again for a request with another capacity), so a value too large to reserve fails the render (`INTERNAL`, message `glyph_bbox_cache_capacity <n> is too large: cannot reserve the cache`, L244 IC8; an eager render: a page error of that category and message). No upper bound (L188) |

There is no public `RenderContext`: a render creates its caches per call, which costs what the eager worker's warm caches save after the first render of the
process (L62 (4), scoping §3.7).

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
| `DPDF_DTYPE_I64` | 6 | `int64_t` (4d.2, b11: a byte count) |

| C | C++ (`Table` and its kinds) | Python (`Table` and its kinds, as C++) | Rust (`CellTable`, `ShapeTable`, `ImageTable`, `WidgetTable`, `LinkTable`, `AnnotationTable`, `PdfEditorAnnotationTable`, `TimingTable`, `BoxTable`; `OutlineTable`, `InfoTable`, `NamedDestinationTable`, `OpenDestinationTable`, `AttachmentTable`, `ScriptTable`) | Errors |
|---|---|---|---|---|
| `dpdf_table_row_count(const dpdf_table_t*, int64_t* rows)` | `std::size_t size()` | `len(t)` | `len(&self) -> usize` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_table_column(const dpdf_table_t*, const char* field, dpdf_column_t* out, err)` | `template<T> Column<T> column(const std::string& field)`; the typed accessors below, one per field, named as the field | `column(field: str) -> memoryview` (scalar fields); the typed properties below | `column::<T>(&self, field: &str) -> Result<Column<T>>` (`T` = `f64`, `i32`, `u8`, `i64`; also `InvalidArgument` when `T` does not match), `text_column(&self, field) -> Result<TextColumn>` (SPAN_UTF8), `span_column(&self, field) -> Result<SpanColumn>` (SPAN_F64); the typed accessors below | `INVALID_ARGUMENT` (unknown field for the kind; C++ also: `T` does not match the dtype) |
| `dpdf_table_retain` / `dpdf_table_release` | copy / destructor, `close()`; every view retains its table | `copy.copy`/`copy.deepcopy`, `close()`, `with` | `Clone` / `Drop`; every column retains its table | |

### 8.1 Cells (`CHAR_CELLS`, `WORD_CELLS`, `LINE_CELLS`)

| Field | dtype | C++ (`CellTable`) | Python (`CellTable`; row view `Cell`) | Rust (`CellTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `r_x0`, `r_y0` … `r_x3`, `r_y3` | F64 | `Column<double> r_x0()` … `r_y3()` | `r_x0` … `r_y3`: `memoryview` (`d`); `Cell.r_x0` …: `float` | `r_x0()` … `r_y3() -> Result<Column<f64>>` | the four corners of the cell's quadrilateral, in PDF points, in the page frame (origin bottom-left of the page boundary, after `/Rotate`) | 3b |
| `rendering_mode` | I32 | `Column<std::int32_t> rendering_mode()` | `rendering_mode`: `memoryview` (`i`); `Cell.rendering_mode`: `int` | `rendering_mode() -> Result<Column<i32>>` | the PDF text rendering mode (0–7); 0 (fill, the PDF default) when the content stream never set one (`Tr`; upstream #501, Q119) | 3b |
| `left_to_right` | U8 | `Column<std::uint8_t> left_to_right()` | `left_to_right`: `memoryview` (`B`); `Cell.left_to_right`: `bool` | `left_to_right() -> Result<Column<u8>>` | 1 for left-to-right text | 3b |
| `text` | SPAN_UTF8 | `TextColumn text()` | `text() -> list[str]`; `Cell.text`: `str` | `text() -> Result<TextColumn>`; `get(i) -> Result<&str>` | the cell text | 3b |
| `x0`, `y0`, `x1`, `y1` | F64 | `Column<double> x0()` … `y1()` | `memoryview` (`d`); row `float` | `x0()` … `y1() -> Result<Column<f64>>` | the axis-aligned box of the cell, in the page frame: the min and max of its four corners, `x0 <= x1`, `y0 <= y1`, also on `/Rotate` 90, 180 and 270 pages (5c part 1, L195 (6), L205 (4)) | 4b.1 |
| `space_width` | F64 | `Column<double> space_width()` | `memoryview` (`d`); row `float` | `space_width() -> Result<Column<f64>>` | the width of a space in the cell's font and size (the input of `text(LAYOUT)`) | 4b.1 |
| `font_name`, `font_key` | SPAN_UTF8 | `TextColumn font_name()`, `font_key()` | `font_name()`, `font_key() -> list[str]`; row `str` | `font_name()`, `font_key() -> Result<TextColumn>` | the font's base name (`/Helvetica`) and its resource key (`/F1`) | 4b.1 |
| `widget` | U8 | `Column<std::uint8_t> widget()` | `memoryview` (`B`); row `bool` | `widget() -> Result<Column<u8>>` | 1 for text from a widget annotation's appearance | 4b.1 |
| `has_clip_bbox`, `clip_x0` … `clip_y1` | U8, F64 | `Column<std::uint8_t> has_clip_bbox()`; `Column<double> clip_x0()` … `clip_y1()` | `memoryview`s (`B`, `d`); row `bool`, `float` | `has_clip_bbox() -> Result<Column<u8>>`; `clip_x0()` … `clip_y1() -> Result<Column<f64>>` | 1 when a clip was in force when the glyph was painted; then its axis box in the page frame (0 otherwise). A word or line cell has one when all its glyphs share it | 4b.1 |
| `mcid` | I32 | `Column<std::int32_t> mcid()` | `memoryview` (`i`); row `int` | `mcid() -> Result<Column<i32>>` | the `/MCID` of the innermost marked-content sequence, −1 when untagged | 4b.1 |
| `artifact_type`, `artifact_subtype` | SPAN_UTF8 | `TextColumn artifact_type()`, `artifact_subtype()` | `artifact_type()`, `artifact_subtype() -> list[str]`; row `str` | `artifact_type()`, `artifact_subtype() -> Result<TextColumn>` | the `/Type` and `/Subtype` of the enclosing `/Artifact` sequence (`/Pagination`, `/Footer`); empty when none. Marked content (legacy `get_marked_content()`) is the char rows with `mcid >= 0` or a non-empty `artifact_type` | 4b.1 |
| `visibility` | I32 | `Column<std::int32_t> visibility()`; values `TextVisibility` (`enum class`: `painted`, `invisible`, `clip_only`, `clipped_out`, `transparent`, `occluded`) | `visibility`: `memoryview` (`i`); `Cell.visibility`: `TextVisibility` (an `IntEnum`, the same names) | `visibility() -> Result<Column<i32>>`; values `TextVisibility::from_code` (`#[non_exhaustive]`: `Painted`, `Invisible`, `ClipOnly`, `ClippedOut`, `Transparent`, `Occluded`, `Unrecognized(i32)`) | whether the cell's glyphs leave ink on the page, and if not, why: `DPDF_TEXT_VISIBILITY_PAINTED 0` (filled and/or stroked), `_INVISIBLE 1` (`Tr` 3), `_CLIP_ONLY 2` (`Tr` 7, unless a later paint inside that clip shows the glyph), `_CLIPPED_OUT 3` (entirely outside the clip in force), `_TRANSPARENT 4` (every paint its mode uses has constant alpha 0), `_OCCLUDED 5` (covered entirely by a later opaque paint, §6.1 `detect_occluded_text`). An output value set: it may grow (§1.6). Words and lines never mix painted glyphs with glyphs that paint nothing; a word or line is clipped out or occluded only when none of its glyphs is painted. Hidden text is the rows whose `visibility` is not `PAINTED` (upstream #501, Q120, Q122) | upstream port |

**The corners** (5c part 3, L195 (6); `audit-6c` §5). A char cell is the glyph's box in text
space, mapped onto the page: `r0 → r1` is its bottom edge, at the font's descent below the baseline (moved by the
text rise), in the direction the glyphs advance (the text space's x axis); `r1 → r2` and `r0 → r3` go up to the
ascent; `r2` is opposite `r0`. So the text's angle in the page frame is `atan2(r_y1 − r_y0, r_x1 − r_x0)` and its height
`‖r3 − r0‖`. The advance direction is not the reading direction: a right-to-left word drawn glyph by glyph to the
right has `r0` on its left. A word or line cell keeps the order: its corners are the smallest rectangle around its
glyphs' corners along its first glyph's `r0 → r1`. A widget's text cell (`widget` 1) is its box, `r0` bottom-left,
`r1` bottom-right. The `/Rotate` turn moves the four points and keeps their order: on `slice.pdf`'s `/Rotate 90`
page, `r0 → r1` of the word points down the page frame and `r0 → r3` to the right. The axis box `x0` … `y1` is the
minimum and maximum of the four corners.

### 8.2 Shapes (`SHAPES`)

One row per flattened subpath. The points stay per-row spans over the stored shapes; there is no flat point store
(L70). The bounds are computed once per table, on their first read, as four contiguous columns (C++ `as_span()`
works on them); every other field is strided.

| Field | dtype | C++ (`ShapeTable`) | Python (`ShapeTable`; row view `Shape`) | Rust (`ShapeTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `x`, `y` | SPAN_F64 | `SpanColumn<double> x()`, `y()` | `x()`, `y()` `-> list[memoryview]`, one per row, sharing one owner; row `memoryview` | `x()`, `y() -> Result<SpanColumn>`; `get(i) -> Option<&[f64]>` | the subpath's point coordinates, in the page frame | 3b |
| `x0`, `y0`, `x1`, `y1` | F64 (contiguous) | `Column<double> x0()` … `y1()` | `memoryview` (`d`, contiguous); row `float` | `x0()` … `y1() -> Result<Column<f64>>` | the minimum and maximum of `x` and `y`; NaN for a row without points | 4b.1 |
| `has_graphics_state` | U8 | `Column<std::uint8_t> has_graphics_state()` | `memoryview` (`B`); row `bool` | `has_graphics_state() -> Result<Column<u8>>` | 1 when the fields below were recorded | 4b.1 |
| `line_width`, `miter_limit`, `dash_phase`, `flatness` | F64 | `Column<double> line_width()`, … | `memoryview` (`d`); row `float` | `line_width()`, … `-> Result<Column<f64>>` | the graphics state when the path was painted (`w`, `M`, `d`, `i`); −1 (`dash_phase` 0) when `has_graphics_state` is 0 | 4b.1 |
| `line_cap`, `line_join` | I32 | `Column<std::int32_t> line_cap()`, `line_join()` | `memoryview` (`i`); row `int` | `line_cap()`, `line_join() -> Result<Column<i32>>` | `J` and `j`; −1 when `has_graphics_state` is 0 | 4b.1 |
| `dash_array` | SPAN_F64 | `SpanColumn<double> dash_array()` | `dash_array() -> list[memoryview]`; row `memoryview` | `dash_array() -> Result<SpanColumn>` | the dash pattern (`d`); empty for a solid line | 4b.1 |
| `rgb_stroking_r`, `_g`, `_b`, `rgb_filling_r`, `_g`, `_b` | I32 | `Column<std::int32_t> rgb_stroking_r()`, … | `memoryview` (`i`); row `int` | `rgb_stroking_r()`, … `-> Result<Column<i32>>` | the stroking and filling colour, 0–255 per channel | 4b.1 |

### 8.3 Images (`IMAGES`)

One row per image placement, visible or not (the legacy Python path drops the invisible ones). The bytes, format
and colour model of row `i` are encoded image `i` (§9, 4c.2), and its pixels decoded image `i` (§9, 5c part 2).

| Field | dtype | C++ (`ImageTable`) | Python (`ImageTable`; row view `ImagePlacement`) | Rust (`ImageTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `x0`, `y0`, `x1`, `y1` | F64 | `Column<double> x0()` … `y1()` | `memoryview` (`d`); row `float` | `x0()` … `y1() -> Result<Column<f64>>` | the axis box of the placement, in the page frame | 4b.1 |
| `is_visible` | U8 | `Column<std::uint8_t> is_visible()` | `memoryview` (`B`); row `bool` | `is_visible() -> Result<Column<u8>>` | 0 when a clip or the page boundary hides it entirely | 4b.1 |
| `has_visible_bbox`, `visible_x0` … `visible_y1` | U8, F64 | `Column<std::uint8_t> has_visible_bbox()`; `Column<double> visible_x0()` … | `memoryview`s (`B`, `d`); row `bool`, `float` | `has_visible_bbox() -> Result<Column<u8>>`; `visible_x0()` … `-> Result<Column<f64>>` | 1 when a clip cuts it; then the visible part's box (0 otherwise) | 4b.1 |
| `image_width`, `image_height` | I32 | `Column<std::int32_t> image_width()`, `image_height()` | `memoryview` (`i`); row `int` | `image_width()`, `image_height() -> Result<Column<i32>>` | the image's size in samples (`/Width`, `/Height`) | 4b.1 |

### 8.4 Widgets (`WIDGETS`)

| Field | dtype | C++ (`WidgetTable`) | Python (`WidgetTable`; row view `Widget`) | Rust (`WidgetTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `x0`, `y0`, `x1`, `y1` | F64 | `Column<double> x0()` … `y1()` | `memoryview` (`d`); row `float` | `x0()` … `y1() -> Result<Column<f64>>` | the widget's `/Rect`, in the page frame, ordered (`x0 ≤ x1`, `y0 ≤ y1`) whatever corner order the file stores (L211) | 4b.1 |
| `text` | SPAN_UTF8 | `TextColumn text()` | `text() -> list[str]`; row `str` | `text() -> Result<TextColumn>` | the field value (`/V`) | 4b.1 |
| `description` | SPAN_UTF8 | `TextColumn description()` | `description() -> list[str]`; row `str` | `description() -> Result<TextColumn>` | `/TU` | 4b.1 |
| `field_name` | SPAN_UTF8 | `TextColumn field_name()` | `field_name() -> list[str]`; row `str` | `field_name() -> Result<TextColumn>` | the fully qualified field name | 4b.1 |
| `field_type` | SPAN_UTF8 | `TextColumn field_type()` | `field_type() -> list[str]`; row `str` | `field_type() -> Result<TextColumn>` | `/FT`: `/Tx`, `/Btn`, `/Ch`, `/Sig` | 4b.1 |
| `field_flags` | I32 | `Column<std::int32_t> field_flags()` | `memoryview` (`i`); row `int` | `field_flags() -> Result<Column<i32>>` | `/Ff` (bits 1–28 are assigned, so the value fits; b5) | 4b.1 |
| `appearance_state` | SPAN_UTF8 | `TextColumn appearance_state()` | `appearance_state() -> list[str]`; row `str` | `appearance_state() -> Result<TextColumn>` | `/AS`, empty when none | 4b.1 |
| `annotation` | I32 | `Column<std::int32_t> annotation()` | `memoryview` (`i`); row `int` | `annotation() -> Result<Column<i32>>` | the `index` of its `ANNOTATIONS` row (§8.13), a `/Widget` row with the same page-frame box; −1 for a widget from the page's non-standard `/Annot` key | 5c part 2 |

### 8.5 Hyperlinks (`HYPERLINKS`)

| Field | dtype | C++ (`LinkTable`) | Python (`LinkTable`; row view `Link`) | Rust (`LinkTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `x0`, `y0`, `x1`, `y1` | F64 | `Column<double> x0()` … `y1()` | `memoryview` (`d`); row `float` | `x0()` … `y1() -> Result<Column<f64>>` | the link's `/Rect`, in the page frame, ordered (`x0 ≤ x1`, `y0 ≤ y1`) whatever corner order the file stores (L212) | 4b.1 |
| `uri` | SPAN_UTF8 | `TextColumn uri()` | `uri() -> list[str]`; row `str` | `uri() -> Result<TextColumn>` | the `/URI` of its URI action | 4b.1 |
| `annotation` | I32 | `Column<std::int32_t> annotation()` | `memoryview` (`i`); row `int` | `annotation() -> Result<Column<i32>>` | the `index` of its `ANNOTATIONS` row (§8.13), a `/Link` row with the same page-frame box; −1 for a link from the page's non-standard `/Annot` key | 5c part 2 |

### 8.6 Timings (`TIMINGS`)

The page's decode timings, summed per step, sorted by step. Copied when the table opens. A page rendered eagerly
(§6.1) also has `render_page` (the whole eager render) and the renderer's `render_page.*` phases (b6); a
caller-side render does not change the page.

A parser page also has two steps of the worker that made it (5c part 3, L231; the values of `run_scaling`'s
`make_page_decoder_s` and `total_s`): `make_page_decoder`, the making of the page's decoder (the one-page copy of
the document), and `page_total`, the worker's whole time on the page, from making its decoder to the end of its eager
render. The steps run one after another inside that time, so `page_total` is at least the sum of
`make_page_decoder`, `decode_page`, `create_word_cells`, `create_line_cells` and `render_page`; the rest is the
work between them, such as the page's finalization. An editor page (§11) has neither: it decodes the document's own page.

The six step names this section names, `page_total`, `make_page_decoder`, `decode_page`, `create_word_cells`,
`create_line_cells` and `render_page`, are frozen with what they measure (5c part 3, Q89, Q100, L252). Every other
step name (the engine's dotted steps such as `create_word_cells.erase_spaces`, the font steps, `render_page.*`), and
which steps a page has, is diagnostic and may change in any release. The times are never frozen.

| Field | dtype | C++ (`TimingTable`) | Python (`TimingTable`; row view `Timing`) | Rust (`TimingTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `step` | SPAN_UTF8 | `TextColumn step()` | `step() -> list[str]`; row `str` | `step() -> Result<TextColumn>` | the step (`decode_page`, …); `key` before 5c | 4b.1 |
| `seconds` | F64 | `Column<double> seconds()` | `memoryview` (`d`); row `float` | `seconds() -> Result<Column<f64>>` | the summed time in seconds | 4b.1 |

### 8.7 Outline (`OUTLINE`, a DocumentInfo table)

One row per outline item (the bookmarks, 12.3.3), depth-first, as the legacy parser's `table_of_contents` visits them;
a document without `/Outlines` has no rows. The walk is the legacy parser's reader, whose JSON (`get_annotations()`) is
now formatted from the same items (4d.1, b4); the editor's legacy `outline_tree` is a separate reader until 4e/4f.

The **destination record** (b6) is the same group of fields in every table that has a destination: `has_page` …
`arguments`. A destination is resolved as the legacy parser does: `/Dest` or a GoTo action, explicit or named (the
`/Names /Dests` tree or the catalog's `/Dests`); a destination whose page is an integer is a **0-based page index**
(b5: the parser's documented deviation from the specification; since 4f.2 the editor reads it the same way, L114,
which closes B42). `kind`
and `arguments` come from the destination array whenever the item has one (`NONE` and empty otherwise: no
destination, a URI or remote action). The other fields need a page: when the array names no page of this document
(an object outside the page tree, an index past the last page), `has_page` is 0 and they are 0.

| Field | dtype | C++ (`OutlineTable`) | Python (`OutlineTable`; row view `OutlineItem`) | Rust (`OutlineTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `title` | SPAN_UTF8 | `TextColumn title()` | `title() -> list[str]`; `OutlineItem.title`: `str` | `title() -> Result<TextColumn>` | `/Title`, fixed into valid UTF-8 | 4d.1 |
| `level` | I32 | `Column<std::int32_t> level()` | `level`: `memoryview` (`i`); `OutlineItem.level`: `int` | `level() -> Result<Column<i32>>` | the depth: 0 for a top-level item | 4d.1 |
| `has_page`, `page` | U8, I32 | `Column<std::uint8_t> has_page()`, `Column<std::int32_t> page()` | `has_page`: `memoryview` (`B`), `page`: `memoryview` (`i`); `OutlineItem.has_page`: `bool`, `OutlineItem.page`: `int` | `has_page() -> Result<Column<u8>>`, `page() -> Result<Column<i32>>` | 1 and the **1-based** target page when the destination resolves to a page of this document (0 and 0 otherwise) | 4d.1 |
| `kind` | I32 | `Column<std::int32_t> kind()` (values of `DestinationKind`) | `kind`: `memoryview` (`i`); `OutlineItem.kind`: `int` | `kind() -> Result<Column<i32>>` | how the destination positions the page, below; `NONE` without a destination array | 4d.1 |
| `has_point`, `x`, `y` | U8, F64 | `Column<std::uint8_t> has_point()`, `Column<double> x()`, `y()` | `has_point`: `memoryview` (`B`), `x`, `y`: `memoryview` (`d`); `OutlineItem.has_point`: `bool`, `OutlineItem.x`, `OutlineItem.y`: `float` | `has_point() -> Result<Column<u8>>`, `x() -> Result<Column<f64>>`, `y() -> Result<Column<f64>>` | 1 when the destination gives a vertical position (`XYZ`, `FIT_H`, `FIT_BH`, `FIT_R` with a number there); then its point in the target page's page frame on the **crop box** (5c part 2, L197, L202): PDF user space turned by the page's `/Rotate` as its cells are, less the turned crop box's origin, whatever box a page is decoded with (`document_info` takes no request); a missing left is the media box's left edge. 0 otherwise. Docling's top-left `y` is `page_height − y` (B97: right also when the crop box does not start at 0). The legacy parser's `destination.point` was turned, not shifted: this point plus the crop box's turned origin. For a page decoded with another box, `from_user_space` of the raw `arguments` gives the point in that page's frame (L202 (2)) | 4d.1 |
| `page_width`, `page_height` | F64 | `Column<double> page_width()`, `page_height()` | `page_width`: `memoryview` (`d`), `page_height`: `memoryview` (`d`); `OutlineItem.page_width`: `float`, `OutlineItem.page_height`: `float` | `page_width() -> Result<Column<f64>>`, `page_height() -> Result<Column<f64>>` | the target page's crop box size after `/Rotate` (the legacy `page_size`) | 4d.1 |
| `arguments` | SPAN_F64 | `SpanColumn<double> arguments()` | `arguments() -> list[memoryview]`; `OutlineItem.arguments`: `memoryview` | `arguments() -> Result<SpanColumn>` | the destination array after the kind, as stored (`[page /XYZ left top zoom]`: left, top, zoom), in PDF user space (not moved to the page frame); NaN for `null` or another non-number | 4d.1 |
| `url` | SPAN_UTF8 | `TextColumn url()` | `url() -> list[str]`; `OutlineItem.url`: `str` | `url() -> Result<TextColumn>` | the `/URI` of the item's URI action; empty when none | 4d.1 |
| `open` | U8 | `Column<std::uint8_t> open()` | `open`: `memoryview` (`B`); `OutlineItem.open`: `bool` | `open() -> Result<Column<u8>>` | 1 when the item shows its children (`/Count` > 0, or no `/Count`), 0 when closed (`/Count` < 0), as the legacy editor reads it | 4d.1 |
| `object` | I32 | `Column<std::int32_t> object()` | `object`: `memoryview` (`i`); `OutlineItem.object`: `int` | `object() -> Result<Column<i32>>` | the item dictionary's object number (the legacy editor's `id`) | 4d.1 |

| Kind (`DPDF_DESTINATION_…`, C++ `DestinationKind::…`, Rust `DestinationKind::Xyz` …, `FitBh`, `FitBv`; `DestinationKind::try_from(code)`) | Code | Destination |
|---|---:|---|
| `NONE` (`none`) | 0 | no destination array |
| `XYZ` (`xyz`) | 1 | `[page /XYZ left top zoom]` |
| `FIT` (`fit`) | 2 | `[page /Fit]` |
| `FIT_H` (`fit_h`) | 3 | `[page /FitH top]` |
| `FIT_V` (`fit_v`) | 4 | `[page /FitV left]` |
| `FIT_R` (`fit_r`) | 5 | `[page /FitR left bottom right top]` |
| `FIT_B` (`fit_b`) | 6 | `[page /FitB]` |
| `FIT_BH` (`fit_bh`) | 7 | `[page /FitBH top]` |
| `FIT_BV` (`fit_bv`) | 8 | `[page /FitBV left]` |
| `UNKNOWN` (`unknown`) | 9 | a destination array whose kind name this reader does not know, or that has none |

### 8.8 Info dictionary (`INFO`, a DocumentInfo table)

One row per string entry of the trailer's `/Info` (14.3.3), sorted by key bytes, as the legacy editor's `metadata`;
entries of another type (`/Trapped /False`) are not listed.

| Field | dtype | C++ (`InfoTable`) | Python (`InfoTable`; row view `InfoEntry`) | Rust (`InfoTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `key` | SPAN_UTF8 | `TextColumn key()` | `key() -> list[str]`; `InfoEntry.key`: `str` | `key() -> Result<TextColumn>` | the key without its slash (`Title`, `Author`, …) | 4d.2 |
| `value` | SPAN_UTF8 | `TextColumn value()` | `value() -> list[str]`; `InfoEntry.value`: `str` | `value() -> Result<TextColumn>` | the text string as UTF-8 (PDFDocEncoding or UTF-16 decoded) | 4d.2 |

### 8.9 Named destinations (`NAMED_DESTINATIONS`, a DocumentInfo table)

One row per name, sorted by name bytes: the names of the catalog's `/Dests` dictionary (PDF 1.1, without the slash) and
of the `/Names /Dests` tree (PDF 1.2), as the legacy editor's `named_destinations` lists them; a name in both is the
tree's. A name whose value is not a destination array (directly, in a `<< /D [...] >>` dictionary or through another
name) has no row. An integer page is a 0-based page index (b5), in the editor's reads too since 4f.2 (L114).

| Field | dtype | C++ (`NamedDestinationTable`) | Python (`NamedDestinationTable`; row view `NamedDestination`) | Rust (`NamedDestinationTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `name` | SPAN_UTF8 | `TextColumn name()` | `name() -> list[str]`; `NamedDestination.name`: `str` | `name() -> Result<TextColumn>` | the destination's name | 4d.2 |
| `has_page` … `arguments` | | as `OutlineTable` | as `OutlineTable` | as `OutlineTable` | the destination record (§8.7) | 4d.2 |

### 8.10 Open destination (`OPEN_DESTINATION`, a DocumentInfo table)

No row, or one: the catalog's `/OpenAction` when it is a destination array or a GoTo action (explicit or named), as the
legacy editor's `open_destination`; a JavaScript or other action has no row. Fields: the destination record (§8.7),
C++ `OpenDestinationTable` with the same accessors; Python `OpenDestinationTable`, row view `OpenDestination`; Rust
`OpenDestinationTable` with the same accessors.

### 8.11 Attachments (`ATTACHMENTS`, a DocumentInfo table)

One row per embedded file of the `/Names /EmbeddedFiles` tree, sorted by name, as the legacy editor's attachment
list. Metadata only: the bytes are an editor read (4e). A file specification without an embedded file stream has its
names and description, the other fields empty and 0.

| Field | dtype | C++ (`AttachmentTable`) | Python (`AttachmentTable`; row view `Attachment`) | Rust (`AttachmentTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `name` | SPAN_UTF8 | `TextColumn name()` | `name() -> list[str]`; `Attachment.name`: `str` | `name() -> Result<TextColumn>` | the name in the tree | 4d.2 |
| `filename` | SPAN_UTF8 | `TextColumn filename()` | `filename() -> list[str]`; `Attachment.filename`: `str` | `filename() -> Result<TextColumn>` | the file specification's file name (`/UF`, else `/F`) | 4d.2 |
| `description` | SPAN_UTF8 | `TextColumn description()` | `description() -> list[str]`; `Attachment.description`: `str` | `description() -> Result<TextColumn>` | `/Desc`; empty when none | 4d.2 |
| `mime_type` | SPAN_UTF8 | `TextColumn mime_type()` | `mime_type() -> list[str]`; `Attachment.mime_type`: `str` | `mime_type() -> Result<TextColumn>` | the stream's `/Subtype` (`text/plain`); empty when none | 4d.2 |
| `creation_date`, `modification_date` | SPAN_UTF8 | `TextColumn creation_date()`, `modification_date()` | `creation_date() -> list[str]`, `modification_date() -> list[str]`; `Attachment.creation_date`: `str`, `Attachment.modification_date`: `str` | `creation_date() -> Result<TextColumn>`, `modification_date() -> Result<TextColumn>` | `/Params /CreationDate`, `/ModDate` as stored (`D:20260101120000Z`); empty when none | 4d.2 |
| `file_size` | I64 | `Column<std::int64_t> file_size()` | `file_size`: `memoryview` (`q`); `Attachment.file_size`: `int` | `file_size() -> Result<Column<i64>>` | `/Params /Size`, the uncompressed byte count, as stored; 0 when unknown (b11). Not `size`: the C++ `Table::size()` is the row count | 4d.2 |

### 8.12 Scripts (`SCRIPTS`, a DocumentInfo table)

One row per document-level script of the `/Names /JavaScript` tree, sorted by name, as the legacy editor's
`javascript` (b12: with the text, not only the name). Scripts are data: nothing runs them.

| Field | dtype | C++ (`ScriptTable`) | Python (`ScriptTable`; row view `Script`) | Rust (`ScriptTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `name` | SPAN_UTF8 | `TextColumn name()` | `name() -> list[str]`; `Script.name`: `str` | `name() -> Result<TextColumn>` | the name in the tree | 4d.2 |
| `script` | SPAN_UTF8 | `TextColumn script()` | `script() -> list[str]`; `Script.script`: `str` | `script() -> Result<TextColumn>` | the action's `/JS`, a text string or the bytes of a stream; empty when the action has none | 4d.2 |

### 8.13 Annotations (`ANNOTATIONS`, a page table and the editor page view's)

One row per dictionary of the page's `/Annots` array, in array order, whatever its `/Type` and `/Subtype` (5c part 2,
L195 (4), L199). `index` is the entry's position in the array, so a non-dictionary entry leaves a gap and every row
keys back to the file. The parser's table (`dpdf_page_table`, `Page::annotations()`) and the editor page view's
(`dpdf_page_view_annotation_table`, `PdfEditorPage::annotation_table()`, read from the live page when called, §11)
come from one reader, so on the same file they have the same rows and the same raw `/Rect`. `WIDGETS` and
`HYPERLINKS` are subsets: their `annotation` column is the `index` of their row here (a link needs a `/A`, a widget a
known field type, so not every `/Link` or `/Widget` row has one). The editor view's `annotations()` JSON gives the
same `index` as `"index"`.

| Field | dtype | C++ (`AnnotationTable`; the view's `PdfEditorAnnotationTable`) | Python (`AnnotationTable`, row view `Annotation`; the view's `PdfEditorAnnotationTable`, row view `PdfEditorAnnotation`) | Rust (`AnnotationTable`; the view's `PdfEditorAnnotationTable`) | Meaning | Since |
|---|---|---|---|---|---|---|
| `index` | I32 | `Column<std::int32_t> index()` | `memoryview` (`i`); row `int` | `index() -> Result<Column<i32>>` | the entry's position in `/Annots` | 5c part 2 |
| `subtype` | SPAN_UTF8 | `TextColumn subtype()` | `subtype() -> list[str]`; row `str` | `subtype() -> Result<TextColumn>` | the `/Subtype` name as written (`/Link`, `/Widget`, `/Square`); empty when missing | 5c part 2 |
| `rect_x0`, `rect_y0`, `rect_x1`, `rect_y1` | F64 | `Column<double> rect_x0()` … `rect_y1()` | `memoryview` (`d`); row `float` | `rect_x0()` … `rect_y1() -> Result<Column<f64>>` | the `/Rect` in PDF user space **as stored**, not ordered (what the editor reads and writes; L199 (2), L211, L212); NaN where an entry is missing or not a number | 5c part 2 |
| `x0`, `y0`, `x1`, `y1` | F64 | `Column<double> x0()` … `y1()` (`AnnotationTable` only) | `memoryview` (`d`); row `float` (`AnnotationTable` only) | `x0()` … `y1() -> Result<Column<f64>>` (`AnnotationTable` only) | the parser's only: the `/Rect` in the page frame, ordered: `from_user_space` of the raw rect (§1.11), so a link or widget row's box equals its `HYPERLINKS` or `WIDGETS` box; NaN when a raw number is NaN (L199 (3)). The editor view has no page frame: these fields are `INVALID_ARGUMENT` there | 5c part 2 |

## 9. Image

| C | C++ (`Image`) | Python (`Image`) | Rust (`Image`) | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_image_info(const dpdf_image_t*, int32_t* width, int32_t* height, int64_t* stride, int32_t* format)` | `int width()`, `int height()`, `std::int64_t stride()`, `PixelFormat format()` (`rgba8`) | `width`, `height`, `stride`, `format: PixelFormat` | `width()`, `height() -> i32`, `stride() -> i64`, `format() -> PixelFormat` (`Rgba8`) | `format` is `DPDF_PIXEL_RGBA8` (1): 8-bit RGBA, straight alpha, rows top to bottom in display orientation, `stride = width * 4` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_image_pixels(const dpdf_image_t*, const uint8_t** data, size_t* size)` | `Column<std::uint8_t> pixels()` (contiguous: `as_span()`) | `pixels: memoryview`, shape `(height, width, 4)`, strides `(stride, 4, 1)` | `pixels(&self) -> &[u8]` (borrowed from the image) | `size = stride * height`; valid while the image is retained | `INVALID_ARGUMENT` (NULL) |
| `dpdf_image_retain` / `dpdf_image_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | `Clone` / `Drop` | | |

An image is independent of its page. The eager image is shared with its page and every `Image` of it; a cropped
image is a copy of its region. RGBA8 is the only format (L80 A3); the enum leaves room for another without an ABI
break.

**Encoded image** (4c.2; L79 A2, b13). One image placement's bytes as the legacy `get_image_as_bytes()` builds
them, with native enums that say what those bytes are (no PIL mode strings, plan §4).

| C | C++ (`EncodedImage`) | Python (`EncodedImage`) | Rust (`EncodedImage`, `Clone + Send + Sync`) | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_encoded_image_info(const dpdf_encoded_image_t*, int32_t* format, int32_t* color_model, int32_t* width, int32_t* height, int32_t* bits_per_component, double* x0, double* y0, double* x1, double* y1)` | `ImageFormat format()`, `ColorModel color_model()`, `int width()`, `int height()`, `int bits_per_component()`, `Rect box()` | `format: ImageFormat`, `color_model: ColorModel`, `width`, `height`, `bits_per_component: int`, `box: Rect` | `format() -> ImageFormat`, `color_model() -> ColorModel`, `width()`, `height()`, `bits_per_component() -> i32`, `bbox() -> Rect` (`box` is a Rust keyword) | the format and colour model below; the size in samples and the bits per component (`/Width`, `/Height`, `/BitsPerComponent`); the placement box, the `IMAGES` row's `x0` … `y1` | `INVALID_ARGUMENT` (NULL) |
| `dpdf_encoded_image_bytes(const dpdf_encoded_image_t*, const uint8_t** data, size_t* size)` | `Column<std::uint8_t> bytes()` (contiguous: `as_span()`) | `bytes: memoryview` (1-D, `B`, contiguous, read-only; it retains the encoded image) | `bytes(&self) -> &[u8]` (borrowed from the image) | owned by the handle; `size` 0 (`data` NULL) when no bytes could be made (an empty Flate re-encode, no stream data) | `INVALID_ARGUMENT` (NULL) |
| `dpdf_encoded_image_name(const dpdf_encoded_image_t*, dpdf_span_t* name)` (4f.1) | `std::string name()` | `name` (property; 4f.4) | `name(&self) -> String` (a copy; 4f.5) | the resource name the page draws the image under (Python's `PdfImage.name`, `/Im1`; b8), UTF-8 (a name's bytes fixed into valid UTF-8, as the other names: `/Im#FF` reads `/Im\uFFFD`, 4f.5 F2), owned by the handle | `INVALID_ARGUMENT` (NULL) |
| `dpdf_encoded_image_retain` / `dpdf_encoded_image_release` | copy / destructor, `close()` | `copy.copy`/`copy.deepcopy`, `close()`, `with` | `Clone` / `Drop` | | |

| Format (`DPDF_IMAGE_FORMAT_…`, C++ `ImageFormat::…`, Python `ImageFormat.…`, Rust `ImageFormat::Jpeg` …) | Code | The bytes |
|---|---:|---|
| `JPEG` (`jpeg`) | 1 | a `/DCTDecode` stream as stored (any transport filter before it undone), or corrected (re-encoded) when its `/Decode`, bits per component, colour space or image mask needs it; also a Flate-only image, whose defiltered samples are encoded as JPEG (legacy's `"jpeg"`) |
| `JPX` (`jpx`) | 2 | a `/JPXDecode` stream as stored |
| `JBIG2` (`jbig2`) | 3 | the `/JBIG2Decode` codec bytes, without `/JBIG2Globals` (QPDF does not decode JBIG2) |
| `CCITT` (`ccitt`) | 4 | the `/CCITTFaxDecode` codec bytes (QPDF does not decode CCITT; legacy calls them `"raw"`); the parameters are in the PDF's `/DecodeParms`, not here |
| `RAW` (`raw`) | 5 | the samples, defiltered by QPDF (RunLength, LZW, ASCII filters, no filter), `width × height` rows of `components × bits_per_component` bits, each row padded to a byte; also the stored stream of an image QPDF could not defilter (no other enum fits it) |

| Colour model (`DPDF_COLOR_MODEL_…`, C++ `ColorModel::…`, Python `ColorModel.…`, Rust `ColorModel::Gray` …) | Code | Colour space |
|---|---:|---|
| `GRAY` (`gray`) | 1 | `/DeviceGray`; an `/ICCBased` or `/DeviceN` space of 1 component |
| `RGB` (`rgb`) | 2 | `/DeviceRGB`; `/ICCBased` or `/DeviceN` of 3 |
| `CMYK` (`cmyk`) | 3 | `/DeviceCMYK`; `/ICCBased` or `/DeviceN` of 4 |
| `BILEVEL` (`bilevel`) | 4 | an image mask (`/ImageMask true`), 1 bit per sample |
| `OTHER` (`other`) | 5 | every other space (`/Indexed`, `/Lab`, `/Separation`, …; legacy says `"RGB"` for them) |

The colour model describes the colour space, not the bytes of a `JPEG`: a JPEG carries its own components. About
9 % of the regression corpus's placements give no usable image from these bytes (every JBIG2, CCITT, Flate images
with bits per component ≠ 8 or `/Indexed`, a few unreadable JPEGs); `dpdf_page_decoded_image` gives their pixels.

**Decoded image** (5c part 2; L195 (5), D20; closes B35). One placement's samples, decoded on the call at the stored
resolution (no reduction, no cap: `width × height × 4` bytes, L188), through the renderer's colour step, so a render
and a decoded image give a sample the same colour: gray, RGB, CMYK (the renderer's press model), `/Indexed`,
`/Separation` and `/DeviceN` (their tint transforms), the `/Decode` array; straight alpha from the image's `/SMask` or
stencil `/Mask` (on the finer of the two grids); an image mask (stencil) is the placement's fill colour with the
mask as alpha. ICC profiles are ignored (the device space of `/N`), as are colour-key masks and `/Matte` (B94).
Nothing is cached.

| C | C++ | Python | Rust | Parameters | Errors |
|---|---|---|---|---|---|
| `dpdf_page_decoded_image(const dpdf_page_t*, size_t index, dpdf_image_t** out, err)` | `Image Page::decoded_image(std::size_t) const` | `Page.decoded_image(index: int) -> Image` (GIL released) | `decoded_image(&self, usize) -> Result<Image>` | `IMAGES` row `index`; needs `keep_bitmaps` and `renderable` or `keep_image_bytes`. The indices run to the `IMAGES` table's row count (`dpdf_table_row_count`, C++ `images().size()`, Python `len(page.images())`, Rust `images()?.len()`), not `encoded_image_count`, which is `MISSING_CONTENT` without `keep_image_bytes` on a page whose images decode here (L244, IC7) | `INVALID_ARGUMENT` (NULL; `index` past the last row), `MISSING_CONTENT` (no samples kept), `UNSUPPORTED` (16 bits per component until B95 is fixed, Q71; `/Lab`, B94), `DAMAGED` (the samples do not decode), `INTERNAL` (out of memory) |
| — | — | `Image.to_pil() -> PIL.Image.Image` | — | mode `RGBA` over the image's pixels, no copy (`PIL.Image.frombuffer`); the PIL image retains the native image. For rendered pages and decoded images alike; it needs Pillow, from the extra `pil` | |

The colours differ from 7.28.0's Pillow path (its `PdfBitmapResource.image`) where that path decoded differently
(L195 (5), L139): the classes and counts measured on a regression sample are in
`review/step5c-part2-implementation-report.md` ("Agent 4") in `docs/plans/archive/planning-archive.zip`.

## 10. Conformance

`tests/conformance/slice.tsv` runs through every language (C: `tests/c/c_consumer.c`; C++: `tests/cpp/test_sdk_conformance.cpp`;
Python: `tests/test_unit_native_conformance.py`; Rust: `rust/docling-pdf/tests/conformance.rs`). Each table of rows has
an output table beside it, in the same format: `slice_output.tsv`, `docinfo_output.tsv`, `editor_output.tsv` and
`editor4f_output.tsv`. Only C runs them, each right after its table. A row stays in the shared table when it checks
the interface: an interface verb, a status or a password, or the first row of its shape (a verb with the same options
and kind of value). The output table holds the other rows, which check only what the engine computes. Inputs are in the `conformance/` folder of the regression dataset at `HF_DATASET_REVISION` (`cmake -P cmake/conformance_fixtures.cmake` fetches them): `slice.pdf` (two pages; page 1 "Hello world" in Helvetica 12, a filled
black rectangle and a stroked line; page 2 `/Rotate 90` with one word), `pages.pdf` (five pages, one word each),
`damaged_page.pdf` (two pages; the file ends inside page 2's content stream), `encrypted.pdf` (one page, user
password `secret`, written with the dev-only pypdf), `content.pdf` (4b.1; page 1 an en dash, text under a clip, a
tagged span and an artifact, an image placed partly clipped and clipped away, a shape with a full graphics state, a
link and a text widget with an appearance; page 2 five distinct page boxes and `/UserUnit 2`; page 3 (4b.2) a word
drawn twice over itself, a word under `/ActualText` and a glyph without a Unicode mapping), `images.pdf` (4c.1;
page 1 256 × 256 grey noise as `/DCTDecode` drawn into 32 × 32 pt of a 200 × 200 pt page, written with the dev-only
Pillow; page 2 (4c.2) a `/FlateDecode` RGB image, a `/RunLengthDecode` CMYK image, a `/CCITTFaxDecode` image mask
and an unfiltered `/Indexed` image), `docinfo.pdf` (4d.1; two pages, page 2 `/Rotate 90`; `/Lang`, an XMP packet with
line breaks and runs of spaces, `/MarkInfo /Marked` with a one-element structure tree, and an outline of eight items:
an `/XYZ` destination on the rotated page with a `/Fit` child, a URI item, a closed item whose child is a named GoTo
resolved through the `/Names /Dests` tree, an integer page index with `null` arguments, and a name resolved through the
catalog's `/Dests`, and a page index past the last page; 4d.2: an `/Info` dictionary with a UTF-16 value, page labels
roman then decimal with a prefix, page layout and mode, viewer preferences, a GoTo open action on the rotated page,
four named destinations, one attachment and one script), `docinfo_damaged.pdf` (L97; one page whose `/Metadata`
stream says `/FlateDecode` but holds no deflate data, so `document_info` fails), `offset_crop.pdf` (5c part 2; four
pages, crop box `50 60 550 700` in a 612 × 792 media box at `/Rotate` 0, 90, 180 and 270; on the 90 page a URI link
at user `100 300 200 320`, and an outline item, a named destination and the open action at user `(100, 500)`),
`annotations.pdf` (5c part 2; two pages, page 1's `/Annots` mixing the cases of §8.13; with two pages the parser
decodes a copy of the page, whose `/Annots` qpdf rewrites, and the table still reads the file's), `decoded.pdf` (5c
part 2; an RGB image with an `/SMask`, a 16-bit gray image, a `/Lab` image), `jpx.pdf` (5c part 3, L236; `images.pdf`
page 1 with the noise as lossless `/JPXDecode`), `shape_lines.pdf` (5c part 3; 7.28.0's shape geometry page:
two straight lines, a curve, a line clipped away, a line cut by a clip, three filled rects) and `not_a_pdf.bin`,
written by `make_fixtures.py`. A verb
enters this file only if it checks API behaviour (L63); results are compared sorted (L62).

Format: tab-separated `file  verb  args  expected  tolerance`; `#` starts a comment, `-` is an empty field;
within a field, values are separated by spaces or commas. Numbers use `.` and are read in the C locale.
An arg `name=value` (4b.2) is not positional: it sets the decode option `name` (§6.1, plus `renderable`) on the
row's request, for any verb; booleans are `0`/`1`, `page_boundary` takes a box name. The runners' documents are
renderable unless a row sets `renderable=0`. A render option (§7, 4c.1) is a `name=value` arg too and goes to the
row's render config instead: `canvas_width`, `canvas_height`, `crop=x0:y0:x1:y1`, `format`, the switches,
`min_stroke_width`, `font_similarity_cutoff`, `color_widgets=r:g:b`, `glyph_bbox_cache_capacity`; the scale stays
positional (`-`: unset).
The parser option `release_native_memory_every_n_pages=n` (5c part 1) is a `name=value` arg of a run row and goes
to the row's parser. `c_consumer` also counts the releases through the log callback: none at 0, `floor(5 / n)` on
`pages.pdf` at `n` (the INFO record "released native memory after N pages"; its text is not a contract).

| Verb | Args | Expected | Checks |
|---|---|---|---|
| `abi_version` | — | version | `dpdf_abi_version()` equals the header's |
| `version` | — | version text | `dpdf_version()` (C++/Rust `version()`, Python `_native.version()`) equals the build's own declared version; the expected value is the version the fixtures were recorded at and is not compared |
| `log_level` | level | status | the level is validated |
| `resources_dir` | a folder below the fixture dir, or `late` | status | a non-directory is `io`; any call once a parser exists is `invalid_argument` |
| `parser_create` | threads, max_pending_results, release_native_memory_every_n_pages | status | boundary validation |
| `load_error` | password or `-` | status | typed load error (C++: the category's type; `PasswordError::password_supplied()`) |
| `page_count` | — | count | load, page count |
| `source_bytes` | — | count | `from_bytes` copies (the caller's buffer is cleared before the load) |
| `run_total` | — | count | `dpdf_run_total` |
| `run_order` | threads | page numbers | 1-based identity, every page once, end of run as `DONE` |
| `rows` | page, table | rows \| status | row count; an expected status is that of opening the table (`missing_content`) |
| `text` | page, table, row [, field] | text | a text span of `field` (default `text`); row `*` passes when any row has the text; an expected `-` is the empty text |
| `f64` / `i32` / `u8` / `i64` | page, table, row, field | value | one field (`i64` 4d.2) |
| `column` | page, table, field | every row's value | a multi-row, non-unit-stride column read through its stride |
| `points` | page, `shapes`, row, a SPAN_F64 field (`x`, `y`, `dash_array`) | values | a shape's span row |
| `geometry` | page, `media`\|`crop`\|`bleed`\|`trim`\|`art`\|`size`\|`rotation`\|`user_unit` | values | the page boxes in the page frame (5c part 2; 4b.1: in the stored frame), the page frame's size, the applied `/Rotate`, `/UserUnit` (4b.1) |
| `user_space` | page, `rect`\|`point`, `from`\|`to`\|`round`, the values (four or two) | the mapped values | `from_user_space`, `to_user_space`, or (`round`) `from_user_space(to_user_space(v))` (5c part 2); C maps a point as a rect with equal corners, C++, Python and Rust through their point calls. `offset_crop.pdf`: the link's raw `/Rect` maps to its `HYPERLINKS` box on `/Rotate 90`, the round trip on all four rotations, and with `page_boundary=media` the destination's raw arguments map into that page's frame while the destination point stays on the crop box (`docinfo.tsv`) |
| `annotations` | page | each row's `index:subtype`, space-separated (`-`: none) | the page's `ANNOTATIONS` table (§8.13, 5c part 2); the runner also opens an editor on the file (the row's own on `editor.tsv`) and checks that its view's table has the same rows by `index`, with the same `subtype` and raw `rect_*` and no page-frame box; that each page-frame box is `from_user_space` of the raw rect (NaN with a NaN in it); and that each `WIDGETS` and `HYPERLINKS` row's `annotation` names a row of that subtype with the same box. `annotations.pdf`: a `/Dest` link (no `/A`, so not a `HYPERLINKS` row), an integer entry (no row), a `/Rect` with a string (NaN), no `/Subtype` or `/Rect`, a link without `/Type` and its `/Rect` reversed, a `/Widget` with `/Type /Foo`
| `bad_field` | page, table, field | status | unknown field |
| `intersects` | page, `chars`\|`shapes`\|`bitmaps`, x0, y0, x1, y1 | 0 or 1 \| status | `dpdf_page_intersects` |
| `page_text` | page, `plain`\|`layout` | text (`\n` is a newline) \| status | `dpdf_page_text`, read after the run, parser and source are released (the text is the page's; closure item 3) (4b.2) |
| `shape_lines` | page, horizontal, vertical (0/1), tolerance | boxes `x0 y0 x1 y1, …` \| status | `dpdf_page_shape_lines`: the boxes in order, contiguous F64 columns; the `INVALID_ARGUMENT` cases (4b.2) |
| `connected_bounds` | page, tolerance | boxes \| status | `dpdf_page_connected_shape_bounds` (4b.2) |
| `render` | page, scale [, render options] | width, height, stride \| status | image layout; with a render option through `dpdf_page_render_with_config` (4c.1): the canvas forms, the crop (rounding, clamping, the rotated page, the `page_boundary` frames), the `INVALID_ARGUMENT` cases |
| `pixel` | page, scale [, render options], x, y | r, g, b, a | one pixel (no cross-platform image hash); with render options, that each option takes effect and where a crop starts |
| `decoded_image` | page, index | width, height, FNV-1a 64 of the pixels (`-`: not compared) \| status | `decoded_image(index)` (5c part 2, L195 (5)): the stored size, stride `width × 4`, the pixels of each colour case of `images.pdf` page 2 (Flate RGB, RunLength CMYK, the CCITT stencil, `/Indexed`) and `decoded.pdf`'s `/SMask` alpha; a DCT image by size only (a libjpeg build may differ); a parse-only page with `keep_image_bytes`; `MISSING_CONTENT` without kept samples, `UNSUPPORTED` for 16 bits and `/Lab`. Python also checks `Image.to_pil()` (mode, size, a pixel, the native image retained; no row) |
| `crop` | page, eager scale \| `-`, scale, x0, y0, x1, y1 | width, height, stride \| status | `crop(rect, scale)` twice, each byte-equal to `render(scale, crop=rect)` (5c part 2, L194); with an eager render at the second column's scale, cut from the eager image, else from the slot; the rotated page, `page_boundary=media`, and the `MISSING_CONTENT` and `INVALID_ARGUMENT` cases. C also counts the slot renders through the log callback (no row; two crops at 3 render once, one at 2 replaces the slot, another at 2 reuses it, after `release_render_cache` one at 2 renders again; a crop at the eager scale renders none); C++ and Python crop one page from two threads at two scales against the single-thread results |
| `eager` | page, scale [, render options] | width, height, stride \| status | an eager render of the row's config (4c.1): `render(config)` returns the eager image (the same buffer twice), byte-equal to a render of the page from a run without eager render, and a crop of it equals that render's crop; another option renders anew; `TIMINGS` has `render_page` only with eager render; refused without `renderable`, with a crop, with both geometry forms |
| `timing_sum` | page, eager scale \| `-` | `ok` | the page of a one-thread run, with an eager render at the scale or none (5c part 3, L231): its `TIMINGS` has `page_total` and `make_page_decoder`, every value is `>= 0`, and `page_total` is at least the sum of `make_page_decoder`, `decode_page`, `create_word_cells`, `create_line_cells` and `render_page` (within 1e-9 s for the rounding of the sum) |
| `render_after_eager` | page, eager scale, render scale | `equal`\|`unequal` twice | the render rule (§7, L236): eager at the first scale, then a render at the second, against an eager render at the second; then a render at the second of a page without eager render against the same; a finer or a coarser second scale; a scale written `WxH` is the canvas form of that size, so `1 1 200x200` and `1 200x200 1` check that the canvas form equals the scale form of the same size (L242); `fractional.pdf`'s rows check that a size whose two forms draw at other scales does not reuse the eager image (L255). Both `equal` (until part 3 the second was `unequal`, a full-resolution decode) |
| `render_unrenderable` | page, scale | status | `renderable = false` gives `missing_content` |
| `encoded_name` (4f.1, `editor4f.tsv`) | page, `IMAGES` row | the resource name | `dpdf_encoded_image_name` |
| `encoded` | page, `IMAGES` row | format, colour model, width, height, bits per component, byte count (within the tolerance), the first four bytes in hex \| status | `dpdf_page_encoded_image` (4c.2): the enums and the size; the byte count within the row's tolerance (only the Flate re-encode, whose size is the JPEG library's, has one); the box is the `IMAGES` row's; the count is the `IMAGES` row count; `missing_content` without `keep_image_bytes` or with `keep_bitmaps` off, `invalid_argument` past the last row |
| `view_after_release` | page, table, field | the field and text of row 0 | a column stays valid after its page, run, parser and source are released, while its table is retained; so do the page's eager image (the document is rendered eagerly at scale 1), a crop of it and, with `keep_image_bytes=1`, encoded image 0's bytes (4c.2). C++: the column, the text column, the render pixels, the crop and the bytes, read in full after `close()` and every wrapper is gone |
| `select` | `all` \| `range a b` \| `pages a,b,…` | page numbers | the selection: clipping, sort and de-duplication; `run_total` is its size |
| `select_error` | a selection | status | page 0, a page beyond the document, `first < 1`, `last < first`; a decode option out of range, `renderable` with `keep_shapes` or `keep_bitmaps` off (4b.2) or with all three cell switches off (L77) |
| `overlap` | two selections, `/` between | status | requests selecting one (document, page) twice are refused |
| `request_renderable` | page a, page b | render status of a and b | two requests on one document; `is_renderable` and render follow the request |
| `second_run` | `running` \| `done` | status \| page numbers | a run while one is running is refused; after `DONE` a load and a retry run over both documents work |
| `load_during_run` | — | status | a load while a run is running is refused |
| `detached` | `next` \| `cancel` \| `release` | (`cancelled`,) page numbers of the new run | after a new run starts, the old handle's `next` keeps its state, its `cancel`/`cancel_document` and its release leave the new run alone |
| `cancel_document` | — | page numbers | two loads of the file; the first is cancelled before the first `next`: only the second's pages, then `DONE`; repeated and unknown-document calls are no-ops |
| `cancel_run` | — | state | `cancel` before the first `next`: `CANCELLED`, again on the next call, no page (C++: `nullopt`, no exception) |
| `unload` | `done` \| `running` | status | unload after `DONE` (then the document is unknown); refused with pages outstanding, allowed after `cancel` |
| `view_after_unload` | page, table, field | the field and text of row 0 | a page taken before its document is unloaded still gives its tables |
| `page_error` | page | category | the run goes on past a failed page: with the failing (last) page's request first, pages 1 … n−1 all arrive (both requests with the row's decode options; page 1 is requested alone); its error names the 1-based page, in the message too (C++: `page()` throws the category's type) |
| `page_count_source` | password or `-` | count \| status | `dpdf_page_count`; load errors typed as for a load |
| `log_callback` | — | level | at level `ERROR` a failed page count delivers ERROR records and nothing below; none after the callback is unset |
| `info` | `language` \| `xmp` \| `marked` \| `unknown_doc`; 4f.1 (`editor4f.tsv`): `xmp_text` (the byte count, then the text's first 48 bytes); 4d.2: `version` \| `encryption` password-or-`-` \| `page_label` page \| `page_layout` \| `page_mode` \| `viewer_preferences`; 5b.1: `structure_tree` (as `xmp_text`) | the text \| the byte count and the first four bytes in hex \| 0 or 1 \| version and extension level \| encrypted, R, V, P and the three method codes; `absent` \| status | a `DocumentInfo` scalar of the loaded document (4d.1); `absent` when the section has none (not the empty value); `unknown_doc`: `document_info` of a document id the parser does not know; `encryption` loads the file with the password; `page_label 0` and past the last page are `invalid_argument` |
| `info_after_unload` | — | row 0's `title` and `page`, the language | `document_info` while a run is running (b2), then its outline columns after the info and table wrappers are released, the document is unloaded (a later `document_info` of it is `invalid_argument`) and the run, parser and source are gone (4d.1) |

Python checks the class of every expected error and `password_supplied` (no row), and runs the deferred log
delivery, its bounded queue and a deadlock test, and cancel and close from a second thread while `next()`
waits, as tests beside the rows. C++ also checks every typed accessor's dtype and that the shape bounds are contiguous (no row), and runs `closed` (no row): calls on a closed or moved-from wrapper throw `closed`, while copies and
views stay valid; every expected error is checked to be thrown as its category's type. C also checks the default
log level before any `dpdf_set_log_level` (an INFO record is not delivered, an ERROR record is).
Rust does not run `log_level 9`, `page_text … bad` or `page_boundary=trim` (its enums cannot hold the value), runs `format=2` as `PixelFormat::Unrecognized(2)`, which the C check refuses as the row expects (Q94), and has no `closed`; beside the rows it checks the
thread markers (positive in `tests/threads.rs`, negative as `compile_fail` doctests), a run consumed on one thread
and cancelled through its `Canceller` from two others, one page rendered (the eager image, scale 2, a crop) and its
encoded images built from four threads and a clone on a fifth, all equal to the serial results (4c.4), and in `tests/log_callback.rs` a panicking callback and the
setter racing threads that log (the bite, a lock in the trampoline, hangs).
`tests/cpp/test_run_lifecycle.cpp` (not a row) cancels and destroys runs from other threads through the SDK, has
four threads make the first reads of one page's text and one table's span columns and shape bounds at once, and
(4c.1) runs four eager-render workers, then has four threads render one page (the eager image, a finer render that
decodes its JPEG again, a crop) and read its text, a table and a query at once; it is the TSan proof of §1.4.

Tables are `char`, `word`, `line`, `shapes`, `images`, `widgets`, `hyperlinks`, `timings`, and `outline`, `info`,
`named_destinations`, `open_destination`, `attachments`, `scripts` with `doc` in the page column (4d.1, 4d.2): `rows`,
`text`, `f64`, `i32`, `u8`, `i64`, `points` and `bad_field` then read the loaded document's `DocumentInfo` table through
the generic column path; a page table kind with `doc` and a DocumentInfo kind with a page number are
`invalid_argument` (the C++ SDK cannot ask for either, so C++ checks only that the row expects it). An expected `nan`
matches a NaN. The DocumentInfo rows are in `tests/conformance/docinfo.tsv`, run by C, C++ and (4d.3) Python after
`slice.tsv`, and (4d.4) Rust; its output rows are in `docinfo_output.tsv` (C only). As C++, Python and Rust cannot ask for a table kind of the other owner through their
typed calls and check only that the row expects `invalid_argument`. C++ also checks the DocumentInfo tables' accessors' dtypes (no row).
`tests/cpp/test_run_lifecycle.cpp` also has three threads call `document_info` while the owner consumes a run (4d.2);
and (4e.1) `editor_page_after_release`, the proof of b5 under ASan/UBSan: every page of `slice.pdf`, `content.pdf` and
`images.pdf`, taken from an editor (read and edit mode) that is then released with its source, renders (scales 1 and
2) and reads (text, a table, a query, the encoded images) as the pages of an editor still open; and
`editor_pages_detached`, the TSan proof of §1.4's editor rule. `run_lifecycle <dirs> [iterations] [case]` runs one case.

The editor rows (4e.1) are in `tests/conformance/editor.tsv`, run by C, C++, Python (4e.3) and Rust (4e.4) after
`docinfo.tsv`; its output rows are in `editor_output.tsv` (C only). Every row reads its document through an editor: the source is opened by `dpdf_editor_open` and the
pages are `dpdf_editor_page` of every page with the row's decode options; `info` and the `doc` tables read
`dpdf_editor_info`. Editor options are `name=value` args too: `strict`, `read_only`, `preserve_page_labels`
(default 1), `password` (the source's), and `edited=1` (`set_output_options(1, preserve, 0)` after the open: the
row reads the editor's copy). The content and info rows repeat rows of `slice.tsv` and `docinfo.tsv` (or their output tables) with their
values, on both routes. 4e.2a: `do=op:arg:…` (repeatable) applies an edit after the open, in order, so every verb
reads the edited document (the ops and args of `edit`, `-` for a default, `tests/c/c_consumer.c` `apply_edit`); the
file `-` is an empty document (`create_empty`). 4e.2b: `then=op:arg:…` (repeatable, `view` only) applies an edit after
the view is taken; a text arg's `_` is a space. 4e.2c: an op's source page is a file and a page number:
`overlay_page p file source_page …`, `insert_page file source_page before` (`-`: `add_page`); file `self` is a view
of the row's editor, another file a view of another editor that is released at once (the view keeps it), `!file`
the same view made stale (a blank page inserted before its page 1); an op that returns a view gives its `page_no`.
4f.1: `editor4f.tsv`, the same format, holds the rows of 4f (C, C++ and, from 4f.4, Python; Rust from
4f.5; Python passes a row's input that it cannot express, a `str` that is not UTF-8, an algorithm outside the enum,
JSON that is not a `dict`, as a value the binding refuses with `TypeError`, and repeated radio states not at all; Rust
refuses a `t+` token that is not UTF-8 (a `&str`) and an algorithm outside `EncryptionAlgorithm` as
`invalid_argument` in its runner, which counts them (6 inputs)); its output rows are in `editor4f_output.tsv` (C only); a password (`password=`, `reopen`, `encrypt`) is a token: plain text, `t+HEX` (text by its UTF-8 bytes) or
`x+HEX` (bytes); the ops `encrypt algorithm user owner permissions` (owner `-`: none; permissions decimal, `-`:
all), `remove_encryption`, `set_xmp_metadata x+HEX` (the packet's bytes) and `set_xmp_metadata_text` token. The
editor verbs:

| Verb | Args | Expected | Checks |
|---|---|---|---|
| `editor_open` | editor options | status | the open's load errors, `strict` (C++: the category's type, `password_supplied()`) |
| `editor_empty` | — | page count, `is_modified`, the page count of `to_bytes` | `create_empty` (C++ also: `strict` refused) |
| `editor_page` | page [, `eager`] | status | the 1-based range, the decode options' checks, the eager refusal, a page's load error |
| `edit` | an op and its args (4e.1: `set_output_options` compress object_streams linearize; 4e.2a: every page edit, `append`, `overlay_page`) | status, then `is_modified`, then `unchanged` or the returned page number | the edit's status and category; `unchanged`: the written bytes, without the trailer's `/ID` array (qpdf seeds it with the current second, 4f.5 F1), and the page count equal those of a second editor opened the same way without it (scoping §3.6 (a)); `read_only` |
| `is_modified` | — | 0 or 1 | |
| `output` | `source` \| `to_bytes` | page count, has_password, `file` \| `rewritten` | the returned bytes parse (`to_bytes`: with `source()`'s password when they need one); `file` is byte-equal to the fixture; `source()` shares its bytes (the opened source's while unmodified, `to_bytes`'s after an edit) (`to_bytes`, and every `source` but C's: has_password is whether the bytes need one; C checks that `to_bytes` carries none, 5c) |
| `reopen` (4f.1, `editor4f.tsv`) | `open` \| `append` \| `parse` (5c), a password token | `ok`, the page count, then (`open`) the /R and /P it reads \| status | `to_bytes()` as a new source with the token (`-`: none), opened by an editor, appended to an empty one, or (`parse`) counted by `page_count` and loaded by a parser: the encrypted round trip, the password candidates on every route |
| `write_path` (4f.3, `editor4f.tsv`) | a target (`new`, `replace`: a file in the working folder, the second over an existing one; `dir`: the working folder; `missing`: in a folder that does not exist; `empty`: an empty path), a password token | `ok` and the page count \| status | `write_to_path`, then the file opened with the token (`-`: none): the written file, the output password, the refusals |
| `raw` | `get_object` id depth \| `trailer` depth \| `root_object` depth | a substring of the JSON text \| status | b10's views and their argument checks |
| `editor_lifetime` | page, table, field | the field and text of row 0 | the column, a render, `info()` and `source()`'s bytes are unchanged after the editor, its source and its other pages are released |
| `read` (4e.2b) | `get_fields` \| `get_attachment` name \| `has_form` \| `has_xfa` \| `has_form_on_page` page \| (4e.2c) `get_pages_showing_field` name (the views' page numbers, read after the editor is released) | a substring of the JSON text, the attachment's text (`_` a space), 0 or 1 \| status | the editor reads and their argument checks |
| `view` (4e.2b) | page, then `page_no` \| `rotation` \| `user_unit` \| `box` media\|crop\|bleed\|trim\|art \| `annotations` \| `get_page_no` \| `get_page_no_other` | the value(s), a substring of the JSON text \| status | `get_page`'s range; the editor is released before the read (but for `get_page_no`), so the view keeps it alive; `then=` edits that change the page list make every read `stale_handle`; `get_page_no_other`: a view of another editor is `invalid_argument`; C++ and Rust: a box kind the typed calls cannot name expects `invalid_argument` |

Rust's `tests/threads.rs` reads one `DocumentInfo` from four threads and a clone from a fifth (4d.4), and (4e.4) has four
threads edit and read one `PdfEditor` by reference, then moves it to a fifth, where it is dropped; a view of it then reads
on a sixth.
Q84 (L247 (1)): an edit row names an editor value set's member by its engine name (§11's value sets: `crop`,
`/OneColumn`, `/r`, `Helvetica-Bold`, `a4` in any case, …); a name outside the set, or `#n` (the number n, outside
the set: 14 rows), marks the row C and C++ only, since a Python or Rust enum cannot hold it (26 rows: the 14 and
12 unknown names). C and C++ pass the number (an unknown name as -1); Python checks that its binding refuses the
token (`TypeError`) and skips the row, Rust counts it and does not compare its result.
Tolerances are absolute. Python and Rust run every row (4c.3, 4c.4); as for `log_level 9`, a value outside a Python or Rust enum cannot
reach the library, so for `page_boundary=trim`, `page_text … bad` and `format=2` Python checks that the binding refuses it
(`TypeError`), and for the first two Rust only that the row expects `invalid_argument`; Rust runs `format=2` (above). Python also reads each field through its typed property and its row view, and checks beside the
rows that the new views keep their page alive (`test_content_views_keep_their_owner_alive`; 4c.3:
`test_image_views_keep_their_owner_alive` for encoded-image bytes, the eager image and a crop; 4d.3:
`test_info_views_keep_their_owner_alive` for the XMP bytes, DocumentInfo columns, span views and row views).
Until 5b deleted it, `tests/test_regression_native_parity.py` (opt-in,
`DOCLING_PDF_TEST_NATIVE_PARITY=1`) compared every 4b field through `_native` with the legacy decoder on the
regression corpus (4b.3), and (4c.3) the eager image, a render at scale 2 after it, a crop and every encoded image
with the legacy pipeline's `get_image` and `get_image_as_bytes`; (4d.3) every document's `DocumentInfo` with the
legacy parser's `get_annotations()` and the legacy editor's reads, and the 4b comparison called `document_info`
before each document's run; (4e.3) every page of an unedited `PdfEditor` with the `Parser`'s page (§11). Python runs the editor rows' lifetime and copy rules, the ported editor tests and a
`close()` racing a `page()` on another thread in `tests/test_unit_native_editor.py` (4e.3).

## 11. PdfEditor

An editor (4e.1; plan §7.1, §9) opens one document to read it as it is and, from 4e.2, to edit it. It reads the
**current** document: the opened file until the first edit, then its own copy (the first edit copies the document;
`is_modified` is true from then on). Its pages are the parser's `Page` (§7), decoded on the calling thread under the
editor's lock and detached from the editor (§1.4). Python: `docling_pdf._native.PdfEditor` (4e.3, §1.9), and
`docling_pdf.PdfEditor`, its subclass with the Python idioms of §1.9 (5c part 2). For an
unedited document, `page(n)` equals the `Parser`'s page n in every public value, including a render and the
encoded images (the corpus once, 4e.3: 4,686 pages), with two differences of the routes, which read the document's
own page where the parser reads a one-page copy: a page of a document with an AcroForm `/DR` font dictionary
decodes those fonts here also when it has no annotations, so its `TIMINGS` has their steps (8 pages); and an
editor page has no `make_page_decoder` and `page_total` (§8.6; 5c part 3). (A link
whose `/Rect` is stored reversed was the other one, 78 links on 25 pages, until both routes ordered the reported
box, L211, L212.) Rust (4e.4): `docling_pdf::PdfEditor` and `PdfEditorPage` with the C++ names;
every call takes `&self` (the editor is `Send + Sync`, serialised by its lock), C++'s defaulted parameters are
explicit, `std::optional` is `Option`, a JSON text is a `String`, a `Result` carries every error; 4f.5 adds the
4f calls with the input shapes of §1.10.

**Classes** (§1.6; L187 D2, 5c part 3 L244 Q88, L252 Q102, L253 Q101). Every call of this section is core (frozen with
ABI 1, `1.0.0`) but for these. **Provisional** (may change after the freeze, §1.6; their C++, Python and Rust calls too): 31
`dpdf_editor_` functions, `set_output_options`, `get_object`, `trailer`, `root_object`, `move_page`, `scale_page_to`,
`duplicate_page`, `draw_text`, `set_xmp_metadata`, `set_xmp_metadata_text`, `set_page_mode`, `set_open_destination`,
`remove_outline_item`, `clear_outline`, `update_outline_item`, `update_form_field_values`, `flatten_annotations`,
`remove_form_field`, `add_text_field`, `add_checkbox`, `add_choice_field`, `add_radio_group`, `add_signature_field`,
`update_form_field`, `add_table_of_contents`, `add_images`, `set_viewer_preferences`, `add_link`, `remove_attachment`,
`remove_javascript`, `has_form_on_page`; the struct types `dpdf_field_changes_t` and `dpdf_picture_t`; the value sets
`dpdf_page_mode`, `dpdf_object_streams`, `dpdf_page_size_name`, `dpdf_colorspace` and `dpdf_standard_font` with their
constants; and the `DPDF_FIELD_*` bits. **Shim** (frozen, with tests: a `docling_pdf.compat.pypdf` call needs it): 21
`dpdf_editor_` functions, `set_page_box`, `scale_page`, `transform_page`, `transfer_page_rotation_to_content`,
`overlay_page`, `add_metadata`, `set_page_layout`, `set_page_label`, `add_named_destination`, `move_outline_item`,
`add_outline_item`, `set_need_appearances_writer`, `add_annotation`, `remove_annotations`, `add_attachment`,
`get_attachment`, `add_js`, `get_fields`, `has_form`, `has_xfa`, `get_pages_showing_field`; 4 `dpdf_page_view_`
functions, `box`, `rotation`, `user_unit`, `annotations`; `dpdf_text_release` and `dpdf_bytes_release` (27 functions);
the struct type `dpdf_outline_item_t`, the value sets `dpdf_page_layout` and `dpdf_label_style`, and the
`DPDF_OVERLAY_*` and `DPDF_OUTLINE_*` bits. Everything else here is core: the open, the reads, the page edits of L187,
the write, the encryption, the page views' handles and `annotation_table` (Q88), and the `DPDF_EDITOR_*` flags.

**Value sets** (Q84, L244). Each closed set of values an editor call takes is a typedef'd `int32_t` in C with
numbered constants, and an enum of the same name in C++ (`enum class … : std::int32_t`, the C numbers), Python
(`docling_pdf.PageLayout`, …) and Rust (`#[repr(i32)]`). The C constant is the prefix and the name in capitals
(`DPDF_PAGE_LAYOUT_ONE_COLUMN`); C++ and Python write the name as below (`PageLayout::one_column`,
`PageLayout.one_column`), Rust in CamelCase (`PageLayout::OneColumn`, `PageMode::UseOc`). A C `_NONE` (0) is C++'s
`std::nullopt`, Python's `None` and Rust's `None` where the call takes an optional one. A number outside its set
is `INVALID_ARGUMENT` before any change (IC4); C++ can pass one by a cast, a Python or Rust enum cannot hold one
(Python: a `str`, or an `int` that is no member's number, is a `TypeError`). The PDF name is what the editor writes, and the conformance rows'
and `docling_pdf.compat.pypdf`'s spelling (§10).

| Enum (C++, Python, Rust) | C type and prefix | Numbers and names (the PDF name) |
|---|---|---|
| `PageBox` | `dpdf_box`, `DPDF_BOX_` (also `dpdf_page_box`'s) | 1 `media` (`/MediaBox`), 2 `crop` (`/CropBox`), 3 `bleed` (`/BleedBox`), 4 `trim` (`/TrimBox`), 5 `art` (`/ArtBox`) |
| `PageLayout` | `dpdf_page_layout`, `DPDF_PAGE_LAYOUT_` (0 `NONE` removes the entry) | 1 `single_page` (`/SinglePage`), 2 `one_column` (`/OneColumn`), 3 `two_column_left` (`/TwoColumnLeft`), 4 `two_column_right` (`/TwoColumnRight`), 5 `two_page_left` (`/TwoPageLeft`), 6 `two_page_right` (`/TwoPageRight`) |
| `PageMode` | `dpdf_page_mode`, `DPDF_PAGE_MODE_` (0 `NONE` removes the entry) | 1 `use_none` (`/UseNone`), 2 `use_outlines` (`/UseOutlines`), 3 `use_thumbs` (`/UseThumbs`), 4 `full_screen` (`/FullScreen`), 5 `use_oc` (`/UseOC`), 6 `use_attachments` (`/UseAttachments`) |
| `PageLabelStyle` | `dpdf_label_style`, `DPDF_LABEL_STYLE_` (0 `NONE`: the prefix alone) | 1 `decimal` (`/D`), 2 `roman_upper` (`/R`), 3 `roman_lower` (`/r`), 4 `alpha_upper` (`/A`), 5 `alpha_lower` (`/a`) |
| `ObjectStreams` | `dpdf_object_streams`, `DPDF_OBJECT_STREAMS_` | 1 `preserve` (as the source), 2 `generate`, 3 `disable` |
| `PageSizeName` | `dpdf_page_size_name`, `DPDF_PAGE_SIZE_` (0 `NONE`: no name) | 1 `a3` (841.89 × 1190.55 pt), 2 `a4` (595.28 × 841.89), 3 `a5` (419.53 × 595.28), 4 `letter` (612 × 792), 5 `legal` (612 × 1008) |
| `Colorspace` | `dpdf_colorspace`, `DPDF_COLORSPACE_` (the numbers of `DPDF_COLOR_MODEL_*`) | 1 `gray` (1 component), 2 `rgb` (3), 3 `cmyk` (4) |
| `StandardFont` | `dpdf_standard_font`, `DPDF_FONT_` | 1 `helvetica` (`Helvetica`), 2 `helvetica_bold` (`Helvetica-Bold`), 3 `helvetica_oblique`, 4 `helvetica_bold_oblique`, 5 `times_roman` (`Times-Roman`), 6 `times_bold`, 7 `times_italic`, 8 `times_bold_italic`, 9 `courier` (`Courier`), 10 `courier_bold`, 11 `courier_oblique`, 12 `courier_bold_oblique`: the 12 Latin standard Type 1 fonts by `/BaseFont` (no Symbol or ZapfDingbats), nothing embedded |

| C | C++ (`PdfEditor`, move-only) | Rust (`PdfEditor`, `Send + Sync`, not `Clone`) | Parameters | Errors |
|---|---|---|---|---|
| `dpdf_editor_open(const dpdf_source_t*, uint32_t flags, dpdf_editor_t** out, err)`; `flags`: `DPDF_EDITOR_STRICT` 0x1, `DPDF_EDITOR_READ_ONLY` 0x2, `DPDF_EDITOR_PRESERVE_PAGE_LABELS` 0x4 (the usual set; 5c, L204 (4)) | `explicit PdfEditor(const Source&, const EditorOptions& = {})`; `EditorOptions{bool strict = false; bool read_only = false; bool preserve_page_labels = true;}` | `PdfEditor::open(&Source, EditorOptions) -> Result<PdfEditor>`; `EditorOptions { strict, read_only, preserve_page_labels }` (`Default`: false, false, true) | the source's bytes are shared, not copied, and the source may be released after the open; `strict`: a file that needed repairs is refused (F1; `damaged_page.pdf` is); `read_only`: every edit is refused (F7); `preserve_page_labels`: an edit keeps `/PageLabels` (F6); C: each a bit of `flags`; the source's password candidates tried in order (§4) | as `dpdf_parser_load`: `PASSWORD` (C++: `PasswordError` with `password_supplied()`), `DAMAGED` (also every `strict` refusal), `UNSUPPORTED`, `IO`, `UNKNOWN`; `INVALID_ARGUMENT` (NULL; C: a bit of `flags` that is no `DPDF_EDITOR_*` flag; a text password that is not UTF-8 or holds a NUL is refused when the source is made, §4) |
| `dpdf_editor_create_empty(uint32_t flags, dpdf_editor_t** out, err)` (`flags`: 0 or `DPDF_EDITOR_PRESERVE_PAGE_LABELS`) | `explicit PdfEditor(const EditorOptions& = {})` | `PdfEditor::new(EditorOptions) -> Result<PdfEditor>` (`InvalidArgument` for `strict` or `read_only`, as C++) | an empty document (no pages; `is_modified` true: it is the editor's own) | `INVALID_ARGUMENT` for `strict` or `read_only` (they belong to an opened file; C: any bit but `DPDF_EDITOR_PRESERVE_PAGE_LABELS`) |
| `dpdf_editor_page_count(const dpdf_editor_t*, int32_t* count, err)` | `int page_count() const` | `page_count(&self) -> Result<i32>` | the current document's | `INVALID_ARGUMENT` (NULL) |
| `dpdf_editor_is_modified(const dpdf_editor_t*, bool* modified)` | `bool is_modified() const` | `is_modified(&self) -> bool` | true once the editor works on its copy, also after a refused first edit that already copied it (B43) | `INVALID_ARGUMENT` (NULL) |
| `dpdf_editor_page(const dpdf_editor_t*, int32_t page_number, const dpdf_request_t* options_or_null, dpdf_page_t** out, err)` | `Page page(int page_no, const DecodeOptions& = {}) const` | `page(&self, page_no: i32, options: DecodeOptions) -> Result<Page>` (`options.eager` set: `InvalidArgument`) | **1-based**; decoded and finalized now, under the editor's lock (b5), with the decode options of the request (b4: its document and selection are ignored; NULL: the defaults of §6.1); the page owns its content (§7) and holds nothing of the editor | `INVALID_ARGUMENT` (NULL; a page outside `1 … page_count`; the decode options as `dpdf_run_create` checks them; an eager render, b3: render the page instead); the page's load error category (`DAMAGED`, …) with the engine's message, without a page number |
| `dpdf_editor_info(const dpdf_editor_t*, dpdf_document_info_t** out, err)` | `DocumentInfo info() const` | `info(&self) -> Result<DocumentInfo>` | the current document's snapshot (§5.1, the same builder; its destination points in the page frame on the crop box, as the parser's, 5c part 2, L202, Q73, while the editor's other rects and points are in PDF user space); an edited document reports the encryption it is written with (b7: none unless `encrypt` set one, 4f.1) | as `dpdf_parser_document_info` (L97) |
| `dpdf_editor_source(const dpdf_editor_t*, dpdf_source_t** out, err)` | `Source source() const` | `source(&self) -> Result<Source>` | the interchange value (5c, L204 (5)): the bytes the current document is parsed from (b8), with the password that opens them, so it loads as it is: the opened source's bytes and password while unmodified; else the written current state (the same bytes as `to_bytes`, shared, not copied; with the output user password, 4f.1) | `WRITE` (the write failed), `INVALID_ARGUMENT` (NULL) |
| `dpdf_editor_to_bytes(const dpdf_editor_t*, dpdf_source_t** out, err)` | `Column<std::uint8_t> to_bytes() const` (contiguous, retains the bytes) | `to_bytes(&self) -> Result<Bytes>`: `Bytes` retains the written bytes and derefs to `[u8]` (L54, no copy) | the serialization (5c, L204 (5)): the current document written as one complete PDF (b9), always a rewrite, encrypted as `encrypt` set (else unencrypted, whatever the source was); kept until the next edit, so a second call shares the same bytes; bytes only in all four: an encrypted output needs its password (or `source()`, which has it). C returns a source handle, its owned-bytes type, without a password: read it with `dpdf_source_bytes` | `WRITE`, `INVALID_ARGUMENT` (NULL) |
| `dpdf_editor_write_to_path(const dpdf_editor_t*, const char* utf8_path, err)` (4f.3) | `void write_to_path(const std::string& utf8_path) const` | `write_to_path(&self, path: impl AsRef<Path>) -> Result<()>` (4f.5; a path that is not UTF-8 is `InvalidArgument`, before anything is written) | `to_bytes`'s document (encrypted as `encrypt` set) written to the file `utf8_path`, atomically, as today's Python `write(target=path)`: see *Writing to a path* below | `WRITE` (any failure of the write; the target is unchanged and no temporary file is left), `INVALID_ARGUMENT` (NULL, an empty path, C++: a NUL byte; Windows: text that is not UTF-8) |
| `dpdf_editor_set_output_options(dpdf_editor_t*, bool compress_streams, dpdf_object_streams object_streams, bool linearize, err)` | `void set_output_options(bool compress_streams = true, ObjectStreams object_streams = ObjectStreams::preserve, bool linearize = false)` | `set_output_options(&self, compress_streams: bool, object_streams: ObjectStreams, linearize: bool) -> Result<()>` | how `to_bytes` writes. An edit: the editor copies the document (4e.1's only edit) | `INVALID_EDIT` (`read_only`), `INVALID_ARGUMENT` (NULL; an `object_streams` outside its set: nothing changes) |
| `dpdf_editor_get_object(const dpdf_editor_t*, int32_t object_id, int32_t depth, char** json, err)`, `dpdf_editor_trailer(…, int32_t depth, char** json, err)`, `dpdf_editor_root_object(…, int32_t depth, char** json, err)`; `dpdf_text_release(char*)` | `std::string get_object(int object_id, int depth = 3) const`, `std::string trailer(int depth = 2) const`, `std::string root_object(int depth = 3) const` | `get_object(&self, object_id: i32, depth: i32) -> Result<String>`, `trailer(&self, depth: i32)`, `root_object(&self, depth: i32)` (no defaults in Rust: Python's are 3, 2, 3) | compact JSON text (b10) of object `object_id` (≥ 1), the trailer, the catalog: the legacy editor's bounded view, `depth` levels (1 … 32), deeper values and cycles as `"<<...>>"`, names keep their slash, keys sorted; UTF-8, owned by the caller (§1.2) | `INVALID_ARGUMENT` (NULL; `object_id < 1`; no such object; `depth` outside 1 … 32) |
| `dpdf_editor_retain` / `dpdf_editor_release` | destructor, `close()` | `Drop` (not `Clone`) | | the last release frees the document and its copy; pages, infos and sources it returned stay valid (§1.2) |

A read that the engine reports as an invalid edit (an argument it refuses) is `INVALID_ARGUMENT`; only edits give
`INVALID_EDIT`.

**Page edits** (4e.2a; L99 Q22: today's Python `PdfEditor` names and keyword parameters, C++ defaults in their
place). Every page number is **1-based and resolved at the call** against the current page list (no page handle,
no generation). A page number outside `1 … page_count` (an insertion position: `1 … page_count + 1`, the last
appends) is `INVALID_ARGUMENT`, checked first, as Python's `IndexError`. `before_page_no` 0 in C (`append`,
`duplicate_page`; C++ `std::nullopt`, an explicit 0 being `INVALID_ARGUMENT`) is after the last page, resolved by the
engine under the editor's lock (L102 D9), so another thread's page edit cannot turn it into an insertion before the
last. What the engine refuses is `INVALID_EDIT`; a `read_only` editor
refuses every edit (F7). Every edit is serialised by the editor's lock (§1.4), and so is the page-number check, in
a call of its own: when another thread changes the page list between the two, the engine's own range check refuses
the edit. C: every pointer argument non-NULL (`INVALID_ARGUMENT`) except those named `_or_null`.

| C | C++ (`PdfEditor`) | Rust (`PdfEditor`, `Send + Sync`, not `Clone`) | Parameters | Errors |
|---|---|---|---|---|
| `dpdf_editor_remove_page(dpdf_editor_t*, int32_t page_no, bool clean, bool detach_references, err)` | `void remove_page(int page_no, bool clean = false, bool detach_references = true)` | `remove_page(&self, page_no: i32, clean: bool, detach_references: bool) -> Result<()>` | removes the page; destinations to it go (outline items keep their title, without a page); `detach_references` (plan §7.1 item 4): also its structure-tree entries and its widgets (detached from their form fields); `clean`: the page object is deleted, not left unreferenced; page labels follow with `preserve_page_labels` | `INVALID_ARGUMENT` (range) |
| `dpdf_editor_move_page(dpdf_editor_t*, int32_t page_no, int32_t to_page_no, err)` | `void move_page(int page_no, int to_page_no)` | `move_page(&self, page_no: i32, to_page_no: i32)` | `to_page_no` is the page's number afterwards | `INVALID_ARGUMENT` (range) |
| `dpdf_editor_rotate_page(…, int32_t page_no, int32_t angle, err)`, `dpdf_editor_set_page_rotation(…)` | `void rotate_page(int page_no, int angle)`, `void set_page_rotation(int page_no, int angle)` | `rotate_page(&self, page_no: i32, angle: i32)`, `set_page_rotation(…)` | clockwise, a multiple of 90: added to the page's `/Rotate`, or set | `INVALID_EDIT` (not a multiple of 90) |
| `dpdf_editor_set_page_box(…, int32_t page_no, dpdf_box box, double left, double bottom, double right, double top, err)` | `void set_page_box(int page_no, PageBox box, const Rect& bounds)` | `set_page_box(&self, page_no: i32, page_box: PageBox, bounds: Rect)` (`box` is a Rust keyword) | written on the page itself, not on an inherited node | `INVALID_ARGUMENT` (a `box` outside its set), `INVALID_EDIT` (not finite or not `left < right`, `bottom < top`) |
| `dpdf_editor_scale_page(…, int32_t page_no, double sx, double sy, err)`, `dpdf_editor_scale_page_to(…, double width, double height, err)` | `void scale_page(int page_no, double sx, double sy)`, `void scale_page_to(int page_no, double width, double height)` | `scale_page(&self, page_no: i32, sx: f64, sy: f64)`, `scale_page_to(&self, page_no: i32, width: f64, height: f64)` | scales the content, the annotations and every box; `scale_page_to`: by the factors that give the media box this size in points (read in a call of its own, as Python) | `INVALID_EDIT` (a factor not positive; an empty media box) |
| `dpdf_editor_transform_page(…, int32_t page_no, const double ctm[6], err)` | `void transform_page(int page_no, const std::array<double, 6>& ctm)` | `transform_page(&self, page_no: i32, ctm: [f64; 6])` | `a b c d e f` applied to the content and the annotations; the boxes stay | `INVALID_EDIT` (an entry not finite) |
| `dpdf_editor_transfer_page_rotation_to_content(…, int32_t page_no, err)` | `void transfer_page_rotation_to_content(int page_no)` | `transfer_page_rotation_to_content(&self, page_no: i32)` | the page looks the same and its rotation becomes 0 | |
| `dpdf_editor_duplicate_page(…, int32_t page_no, int32_t before_page_no, dpdf_page_view_t** out, err)` | `PdfEditorPage duplicate_page(int page_no, std::optional<int> before_page_no = std::nullopt)` | `duplicate_page(&self, page_no: i32, before_page_no: Option<i32>) -> Result<PdfEditorPage>` (`Some(0)`: `InvalidArgument`) | a copy before `before_page_no` that can be edited on its own (its annotations and fields are its own); returns a view of the copy (4e.2c; 4e.2a returned its number) | `INVALID_ARGUMENT` (range) |
| `dpdf_editor_insert_blank_page(…, int32_t before_page_no, double width, double height, dpdf_page_view_t** out, err)` | `PdfEditorPage insert_blank_page(int before_page_no, double width, double height)` | `insert_blank_page(&self, before_page_no: i32, width: f64, height: f64) -> Result<PdfEditorPage>` | an empty page of this size in points; returns a view of it (4e.2c) | `INVALID_EDIT` (a size not finite or not positive) |
| `dpdf_editor_insert_page(…, const dpdf_page_view_t* page, int32_t before_page_no, dpdf_page_view_t** out, err)`, `dpdf_editor_add_page(…, const dpdf_page_view_t* page, dpdf_page_view_t** out, err)` | `PdfEditorPage insert_page(const PdfEditorPage&, int before_page_no = 1)`, `PdfEditorPage add_page(const PdfEditorPage&)` | `insert_page(&self, page: &PdfEditorPage, before_page_no: i32) -> Result<PdfEditorPage>`, `add_page(&self, page: &PdfEditorPage)` | (4e.2c) a copy of the view's page (a view of this or another editor, its current document) before `before_page_no` (`1 … page_count + 1`), or after the last (`add_page`, resolved under the lock); no outline is imported; returns a view of the copy | `INVALID_ARGUMENT` (range, also 0), `STALE_HANDLE` (the view's editor's page list changed) |
| `dpdf_editor_draw_text(…, int32_t page_no, const char* text, double x, double y, double size, dpdf_standard_font font, double r, double g, double b, err)` | `void draw_text(int page_no, const std::string& text, double x, double y, double size = 12, StandardFont font = StandardFont::helvetica, const std::array<double, 3>& color = {0, 0, 0})` | `draw_text(&self, page_no: i32, text: &str, x: f64, y: f64, size: f64, font: StandardFont, color: [f64; 3])` | UTF-8 `text`, its first baseline at (x, y), a newline 1.2 × `size` lower; `font` a standard font (nothing embedded); `color` r, g, b in 0 … 1 (Python's `"#rrggbb"` form is Python's) | `INVALID_ARGUMENT` (a `font` outside its set, nothing changes), `INVALID_EDIT` (size, color), `UNSUPPORTED` (a character outside WinAnsiEncoding) |
| `dpdf_editor_append(…, const dpdf_source_t* source, const int32_t* page_nos_or_null, size_t count, int32_t before_page_no, bool import_outline, const char* outline_item_or_null, err)` | `void append(const Source&, const AppendOptions& = {})`; `AppendOptions{std::optional<std::vector<int>> page_nos; std::optional<int> before_page_no; bool import_outline = true; std::optional<std::string> outline_item;}` | `append(&self, &Source, &AppendOptions)`; `AppendOptions { page_nos: Option<Vec<i32>>, before_page_no: Option<i32>, import_outline: bool, outline_item: Option<String> }` (`Default`: import_outline true); a `Password` error has `password_supplied` | copies pages of `source` (opened with its own password, a text one prepared as for an open, §4; its bytes shared) before `before_page_no`; `page_nos` 1-based in the source, in any order, repeats allowed (NULL / `nullopt`: every page; empty: nothing changes); `import_outline`: the source's bookmarks that lead to a copied page, pointing at the copy (a bare integer page is a 0-based index into the source's pages, L114, since 4f.3); `outline_item` (F2): a new top-level bookmark on the first copied page, the imported ones under it | `INVALID_ARGUMENT` (a page number `< 1`, the position), `INVALID_EDIT` (a page past the source's last, named 1-based), the source's load error (`PASSWORD`, `DAMAGED`, …) |
| `dpdf_editor_overlay_page(…, int32_t page_no, const dpdf_page_view_t* source_page, uint32_t flags, const double* ctm_or_null, err)`; `flags` (5c part 3, L244 IC1, L250 Q96) an OR of `DPDF_OVERLAY_UNDER` (0x1), `_FIT` (0x2), `_CROP` (0x4), `_EXPAND` (0x8); 0 is every binding's default: over the content, placed by the ctm, not clipped, the media box kept | `void overlay_page(int page_no, const PdfEditorPage& source_page, const OverlayOptions& = {})`; `OverlayOptions{bool over = true; bool fit = false; std::optional<std::array<double, 6>> ctm; bool crop = false; bool expand = false;}` | `overlay_page(&self, page_no: i32, source_page: &PdfEditorPage, &OverlayOptions)`; `OverlayOptions { over, fit, ctm: Option<[f64; 6]>, crop, expand }` (`Default`: over true) | draws the view's page (4e.2c, Python's `source_page`: a view of this or another editor; 4e.2a took a source and a page number) on the page as vector content, over or under its content (its annotations are not copied); `fit`: centred and scaled into the page, or placed by `ctm` (NULL / `nullopt`: identity); `crop` (F3, Python's `_overlay`): clipped to the source page's crop box; `expand` (F3): the media box grows to hold the placed page. C++, Python and Rust build `flags` from their options (`over` false is `UNDER`) | `INVALID_ARGUMENT` (`fit` with a `ctm`, as Python's `ValueError`; the page's range; a bit of `flags` that is no `DPDF_OVERLAY_*`, before the edit), `STALE_HANDLE` (the view's editor's page list changed); a source page past the last is refused by `get_page` on its editor |

Not in 4e.2a, 4e.2b or 4e.2c: Python's `add_blank_page` and `merge` (`insert_blank_page` and `append` do what they
do). Encryption: 4f.1, below; JSON dictionaries, the typed outline and form specs,
contents pages and images: 4f.2, below.

**Encryption** (4f.1; L99 Q24, L110). Passwords are a kind and bytes, as for a source (§4): text
(`DPDF_PASSWORD_TEXT`, UTF-8) is prepared for the algorithm as the pre-4f Python `_pdf_password.output_password` did (AES-256
revisions: SASLprep, then UTF-8; earlier ones: Latin-1, else UTF-8, B48); bytes (`DPDF_PASSWORD_BYTES`) are written
as given. The output is written encrypted from then on, by `to_bytes` and `source()`; `source()` carries the user
password, `to_bytes` the bytes only (5c, L204 (5)).

| C (`dpdf_editor_…`) | C++ (`PdfEditor`) | Rust | Parameters | Errors |
|---|---|---|---|---|
| `encrypt(dpdf_editor_t*, int32_t user_kind, const uint8_t* user_password, size_t user_size, int32_t owner_kind, const uint8_t* owner_password_or_null, size_t owner_size, int32_t algorithm, uint32_t permissions, err)` | `void encrypt(const Password& user_password, const std::optional<Password>& owner_password = std::nullopt, EncryptionAlgorithm algorithm = EncryptionAlgorithm::aes_256, std::uint32_t permissions = DPDF_PERMIT_ALL)`; `enum class EncryptionAlgorithm { rc4_40, rc4_128, aes_128, aes_256_r5, aes_256 }` (the C values) | `encrypt(&self, user_password: Password<'_>, owner_password: Option<Password<'_>>, algorithm: EncryptionAlgorithm, permissions: u32) -> Result<()>` (4f.5); `EncryptionAlgorithm::{Rc4_40, Rc4_128, Aes128, Aes256R5, Aes256}`; `PERMIT_PRINT` … `PERMIT_ALL: u32` (b7) | `algorithm`: `DPDF_ENCRYPT_RC4_40` (/R 2), `RC4_128` (3), `AES_128` (4), `AES_256_R5` (5, deprecated), `AES_256` (6); an empty user password opens without one; no owner password (NULL / `nullopt`): the user password. `permissions`: `DPDF_PERMIT_*` bits, the /P bits of ISO 32000-1 table 22 (`PRINT` 3, `MODIFY` 4, `EXTRACT` 5, `ANNOTATE` 6, `FILL_FORMS` 9, `ACCESSIBILITY` 10, `ASSEMBLE` 11, `PRINT_HIGH_QUALITY` 12; `ALL`), as Python's `allow_*` (print without high quality is Python's `"low"`); /R 2 has no bits 9–12, and /R 4 and later keep bit 10 set (as qpdf writes it) | `INVALID_ARGUMENT` (another algorithm, a bit outside `ALL`, `PRINT_HIGH_QUALITY` without `PRINT`, an unknown kind, a NUL byte, text that is not UTF-8, NULL), `INVALID_EDIT` (`read_only`; neither password set, both empty); nothing changes |
| `remove_encryption(dpdf_editor_t*, err)` | `void remove_encryption()` | `remove_encryption(&self) -> Result<()>` | the output is written unencrypted again | `INVALID_EDIT` (`read_only`) |

**JSON dictionaries** (4f.2; L111, b9, b10). The two open dictionaries, an annotation and the viewer preferences,
are JSON text: a JSON object keyed by PDF name (with or without the slash), the shape of
[`docs/api/schemas/pdf-dictionary.v1.schema.json`](schemas/pdf-dictionary.v1.schema.json) (`$id` ends in
`.v1.schema.json`; the converter is its validator, no validator library, b10). This deviates from plan §9.1's
"typed builders, never raw JSON" for these two only (L111). The C layer writes it as PDF syntax by a port of the pre-4f
Python `_pdf_syntax` (`docling_pdf/_pdf_document.py`, deleted in 4f.6b), rule for rule, so the written dictionary is the one Python
writes for the same dict: a string starting with `/` is a name, except as the direct value of a text key
(`/Contents`, `/URI`, `/T`, `/TU`, `/TM`, `/Subj`, `/RC`, `/M`, `/NM`, `/DA`, `/DS`, `/JS`, `/Lang`, `/F`, `/UF`,
`/Desc`, `/Reason`, `/ContactInfo`, `/Location`), where it is a string; other strings are hexadecimal strings (their
ASCII bytes, else UTF-16BE with a BOM); an integer is written in full (also past 64 bits, as Python's `int`); another
number with up to six decimals, trailing zeros dropped, whatever `LC_NUMERIC` says; a repeated key keeps its first
place and its last value (Python's `dict`). Pinned against that Python on the same inputs by
`tests/cpp/test_pdf_syntax.cpp` (ctest `pdf_syntax`). Differences, all refusals: the top level is a JSON object
(Python's `dict()` also takes a list of pairs), and nesting past 499 containers (qpdf's parser limit) is refused
before the engine. Python keeps passing dicts: `_native` serializes them with `json.dumps` (4f.4).

| C (`dpdf_editor_…`) | C++ (`PdfEditor`) | Rust | Parameters | Errors |
|---|---|---|---|---|
| `set_viewer_preferences(dpdf_editor_t*, const char* json_or_null, err)` | `void set_viewer_preferences(const std::optional<std::string>& json)` | `set_viewer_preferences(&self, json: Option<&str>) -> Result<()>` | replaces the catalog's `/ViewerPreferences` (read back by `info()`'s `viewer_preferences`, §5.1); NULL / `nullopt` removes it | `INVALID_ARGUMENT` (not a JSON object, a value the converter refuses: an empty name, a number that is not finite, a lone surrogate; nothing changes), `INVALID_EDIT` (`read_only`) |
| `add_annotation(dpdf_editor_t*, int32_t page_no, const char* json, char** created_or_null, err)` | `std::string add_annotation(int page_no, const std::string& json)` | `add_annotation(&self, page_no: i32, json: &str) -> Result<String>` | adds the annotation to the page (`/Type /Annot` set); returns (F5) the created annotation as JSON text in the shape of a view's `annotations` (a link into the document has `"page"`, 1-based); C: `*created_or_null` (`dpdf_text_release`; NULL: not read) | `INVALID_ARGUMENT` (range, checked first as Python; then the converter's refusals, nothing changes), `INVALID_EDIT` (`read_only`; no `/Subtype` name or no `/Rect` of four numbers: the engine's) |

**Typed outline items and form fields** (4f.2; L111). Today's Python `add_outline_item`, `update_outline_item`, the
five `add_*` form methods and `update_form_field`, with their defaults; each builds the engine's JSON spec the way
`_pdf_document.py` builds it (`_outline_target`, `_add_field`). An update gives a member or not: C sets its
`DPDF_OUTLINE_*` / `DPDF_FIELD_*` bit in `fields` (another bit: `INVALID_ARGUMENT`), and a set member with a NULL
pointer or page 0 is Python's `None`; C++ uses `std::optional<std::optional<T>>` where `None` differs from not
given. C sets `struct_size` to `sizeof` the struct (§1.6, Q85); the C++ SDK and Rust set it. Page numbers are 1-based and checked first. Rows: `editor4f.tsv`, pinned to the pre-rebase (pybind11) `PdfEditor` on the same
files (ids, item dictionaries, `get_fields` entries, statuses); `c_consumer.c` `typed_spec_case` checks what the C++
types cannot express (no title, unknown bits, a NULL item, a `struct_size` below `sizeof`).

| C (`dpdf_editor_…`) | C++ (`PdfEditor`) | Rust | Parameters | Errors |
|---|---|---|---|---|
| `add_outline_item(…, const dpdf_outline_item_t* item, int32_t parent, int32_t* item_id, err)`; `dpdf_outline_item_t{uint32_t struct_size; uint32_t fields; const char* title; int32_t page_no; const char* url_or_null; const double* left_or_null, *top_or_null, *zoom_or_null, *color_or_null; bool bold, italic, is_open;}` | `int add_outline_item(const OutlineItem&, std::optional<int> parent = std::nullopt)`; `OutlineItem{std::string title; std::optional<int> page_no; std::optional<std::string> url; std::optional<double> left, top, zoom; std::optional<std::array<double, 3>> color; bool bold = false, italic = false, is_open = true;}` | `add_outline_item(&self, item: &OutlineItem, parent: Option<i32>) -> Result<i32>`; `OutlineItem { title: String, page_no: Option<i32>, url: Option<String>, left, top, zoom: Option<f64>, color: Option<[f64; 3]>, bold, italic, is_open: bool }` (`Default`: Python's defaults) | a new last child of `parent` (0 / `nullopt`: the top level); returns its id (the OUTLINE table's `object`). Opens `page_no`, fitted, or at `left`/`top`/`zoom` (`/XYZ`, a missing one keeps the viewer's), or `url`; neither: a heading. C: a member not in `fields` takes Python's default; the title is required. `color` r, g, b in 0 … 1 (`/C`); `bold`, `italic` (`/F`); `is_open` false: folded | `INVALID_ARGUMENT` (a `struct_size` below `sizeof`, no title, a page and a URL, a position without a page, a color outside 0 … 1, the page's range; C++: page 0), `INVALID_EDIT` (an unknown parent; `read_only`); nothing changes |
| `update_outline_item(…, int32_t item_id, const dpdf_outline_item_t* changes, err)` | `void update_outline_item(int item_id, const OutlineChanges&)`; `OutlineChanges{std::optional<std::string> title; std::optional<std::optional<int>> page_no; std::optional<std::optional<std::string>> url; std::optional<std::optional<double>> left, top, zoom; std::optional<std::optional<std::array<double, 3>>> color; std::optional<bool> bold, italic, is_open;}` | `update_outline_item(&self, item_id: i32, changes: &OutlineChanges) -> Result<()>`; `OutlineChanges { title: Option<String>, page_no: Option<Option<i32>>, url: Option<Option<String>>, left, top, zoom: Option<Option<f64>>, color: Option<Option<[f64; 3]>>, bold, italic, is_open: Option<bool> }` (the outer `None`: not given; `Default`: nothing given) | only the members given change; a page or url given replaces the target (both `None`: no target); `left`/`top`/`zoom` need one of them (even as `None`, Python's rule); `color` `None`: the viewer's default | `INVALID_ARGUMENT` (as add, and a position without a page or url given), `INVALID_EDIT` (an unknown id; `read_only`) |
| `add_text_field(…, int32_t page_no, const char* name, const double rect[4], const char* value_or_null, bool multiline, double font_size, bool read_only, bool required, const char* tooltip_or_null, err)` | `void add_text_field(int page_no, const std::string& name, const Rect&, const std::optional<std::string>& value = {}, bool multiline = false, double font_size = 12, bool read_only = false, bool required = false, const std::optional<std::string>& tooltip = {})` | `add_text_field(&self, page_no: i32, name: &str, rect: Rect, value: Option<&str>, multiline: bool, font_size: f64, read_only: bool, required: bool, tooltip: Option<&str>) -> Result<()>` | a text field over `rect` (left, bottom, right, top), framed, its value in Helvetica | `INVALID_ARGUMENT` (range, NULL), `INVALID_EDIT` (the form's refusals: a used name, a name with a period or empty, a font size not positive; `read_only`). A refused add leaves `is_modified` true (B43), as Python |
| `add_checkbox(…, int32_t page_no, const char* name, const double rect[4], bool checked, bool read_only, bool required, const char* tooltip_or_null, err)` | `void add_checkbox(int page_no, const std::string& name, const Rect&, bool checked = false, bool read_only = false, bool required = false, const std::optional<std::string>& tooltip = {})` | `add_checkbox(&self, page_no: i32, name: &str, rect: Rect, checked: bool, read_only: bool, required: bool, tooltip: Option<&str>) -> Result<()>` | on state `/Yes` | as `add_text_field` |
| `add_choice_field(…, int32_t page_no, const char* name, const double rect[4], const char* const* options, size_t count, const char* value_or_null, bool editable, double font_size, bool read_only, bool required, const char* tooltip_or_null, err)` | `void add_choice_field(int page_no, const std::string& name, const Rect&, const std::vector<std::string>& options, const std::optional<std::string>& value = {}, bool editable = false, double font_size = 12, bool read_only = false, bool required = false, const std::optional<std::string>& tooltip = {})` | `add_choice_field(&self, page_no: i32, name: &str, rect: Rect, options: &[&str], value: Option<&str>, editable: bool, font_size: f64, read_only: bool, required: bool, tooltip: Option<&str>) -> Result<()>` | a drop-down list; `value` one of `options` unless `editable` | as `add_text_field`, and `INVALID_EDIT` for a value outside the options |
| `add_radio_group(…, int32_t page_no, const char* name, const char* const* states, const double* rects, size_t count, const char* selected_or_null, bool read_only, bool required, const char* tooltip_or_null, err)` | `void add_radio_group(int page_no, const std::string& name, const std::vector<std::pair<std::string, Rect>>& buttons, const std::optional<std::string>& selected = {}, bool read_only = false, bool required = false, const std::optional<std::string>& tooltip = {})` | `add_radio_group(&self, page_no: i32, name: &str, buttons: &[(&str, Rect)], selected: Option<&str>, read_only: bool, required: bool, tooltip: Option<&str>) -> Result<()>` (buttons in order) | one button per state (Python's `dict`, in order), `states[i]` over `rects[4i … 4i+3]`; `selected` on | as `add_text_field`; `INVALID_ARGUMENT` for a repeated state (a Python `dict` cannot hold one); `INVALID_EDIT` for no buttons or an unknown `selected` |
| `add_signature_field(…, int32_t page_no, const char* name, const double rect[4], bool required, const char* tooltip_or_null, err)` | `void add_signature_field(int page_no, const std::string& name, const Rect&, bool required = false, const std::optional<std::string>& tooltip = {})` | `add_signature_field(&self, page_no: i32, name: &str, rect: Rect, required: bool, tooltip: Option<&str>) -> Result<()>` | an empty signature field (not read-only), for a signing application | as `add_text_field` |
| `update_form_field(…, const char* name, const dpdf_field_changes_t* changes, err)`; `dpdf_field_changes_t{uint32_t struct_size; uint32_t fields; const char* new_name; double rect[4]; bool read_only, required; const char* tooltip_or_null; const char* const* options; size_t option_count;}` | `void update_form_field(const std::string& name, const FieldChanges&)`; `FieldChanges{std::optional<std::string> new_name; std::optional<Rect> rect; std::optional<bool> read_only, required; std::optional<std::optional<std::string>> tooltip; std::optional<std::vector<std::string>> options;}` | `update_form_field(&self, name: &str, changes: &FieldChanges) -> Result<()>`; `FieldChanges { new_name: Option<String>, rect: Option<Rect>, read_only, required: Option<bool>, tooltip: Option<Option<String>>, options: Option<Vec<String>> }` (`None`: not given; `Default`: nothing given) | only the members given change: `new_name` (the last name part), `rect` (a field with one widget), `tooltip` (`None` removes it), `options` (a choice field's) | `INVALID_ARGUMENT` (an unknown bit, NULL, a `struct_size` below `sizeof`), `INVALID_EDIT` (an unknown field, a used name, a new rect for several widgets, options on another kind; `read_only`) |

**Contents pages and images** (4f.2; b11, b12). Line-for-line ports of the pre-4f Python `_add_table_of_contents` (with
`_win_ansi`, `_outline_entries`) and of `_add_image`'s layout (`_pdf_images.layout`, `page_size_of`, `PAGE_SIZES`;
all deleted in 4f.6b, L115),
over the engine's `outline_tree()` and `insert_contents_pages` (generation-checked) and `insert_image_pages`. The
order of those checks is kept: no outline (or no pictures) gives no pages before the size, page size, margin and dpi
are checked (F6). Both insert before `before_page_no` (C: 0 after the last page) and return views of the new pages
(C: an array for `dpdf_page_views_release`). A page size is a `PageSizeName` or a width and height, not both. Images are prepared by the caller (no decoding in C, no JPX; Python decodes with Pillow): one page per picture, all in one edit. Rows: `editor4f.tsv` pins each result to the pre-rebase `PdfEditor` by
the page count and an FNV-1a 64 digest of `to_bytes` without the trailer's `/ID` (the `digest` verb), so every line,
position, label, link and image placement is Python's. The verb writes with `set_output_options(false, disable,
false)`: deflated streams differ between zlib builds (Apple's zlib, zlib-ng on Windows), uncompressed ones do not.

| C (`dpdf_editor_…`) | C++ (`PdfEditor`) | Rust | Parameters | Errors |
|---|---|---|---|---|
| `add_table_of_contents(…, int32_t before_page_no, const char* title, dpdf_standard_font font, double size, const int32_t* max_depth_or_null, dpdf_page_size_name page_size_name, const double* page_size_or_null, dpdf_page_view_t*** views, size_t* count, err)` | `std::vector<PdfEditorPage> add_table_of_contents(int before_page_no = 1, const std::string& title = "Contents", StandardFont font = StandardFont::helvetica, double size = 11, std::optional<int> max_depth = std::nullopt, const std::optional<PageSize>& page_size = std::nullopt)`; `using PageSize = std::variant<PageSizeName, std::array<double, 2>>` | `add_table_of_contents(&self, before_page_no: i32, title: &str, font: StandardFont, size: f64, max_depth: Option<i32>, page_size: Option<PageSize>) -> Result<Vec<PdfEditorPage>>`; `PageSize::Name(PageSizeName)`, `PageSize::Points(f64, f64)` | one line per bookmark (deeper than `max_depth` left out), indented by depth, its page's label on the right, the line a link to the page (a bare integer target is a page index, L114); 72 pt margins, 1.6 × size lines, a 3 × size title; text outside WinAnsi as `?`, long titles cut with `…` by an average-width estimate (0.6 em for Courier, else 0.5); the page size given, else the media box of the page it precedes (the last at the end), else A4 | `INVALID_ARGUMENT` (the position's range, NULL, a size not finite and positive, a `font` or page size name outside its set, a page size not finite and positive, both forms), `INVALID_EDIT` (`read_only`); nothing changes |
| `add_images(…, const dpdf_picture_t* pictures, size_t count, int32_t before_page_no, dpdf_page_size_name page_size_name, const double* page_size_or_null, double margin, const double* dpi_or_null, dpdf_page_view_t*** views, size_t* view_count, err)`; `dpdf_picture_t{uint32_t struct_size; int32_t width, height; dpdf_colorspace colorspace; const uint8_t* data; size_t data_size; bool is_jpeg, invert; const uint8_t* alpha_or_null; size_t alpha_size; const double* dpi_or_null; int32_t rotate;}` | `std::vector<PdfEditorPage> add_images(const std::vector<Picture>&, std::optional<int> before_page_no = std::nullopt, const std::optional<PageSize>& page_size = std::nullopt, double margin = 0, std::optional<double> dpi = std::nullopt)`; `Picture{int width, height; Colorspace colorspace = Colorspace::rgb; std::vector<std::uint8_t> data; bool is_jpeg = false, invert = false; std::vector<std::uint8_t> alpha; std::optional<std::array<double, 2>> dpi; int rotate = 0;}` | `add_images(&self, pictures: &[Picture<'_>], before_page_no: Option<i32>, page_size: Option<PageSize>, margin: f64, dpi: Option<f64>) -> Result<Vec<PdfEditorPage>>`; `Picture<'a> { width, height: i32, colorspace: Colorspace, data: &'a [u8], is_jpeg, invert: bool, alpha: Option<&'a [u8]>, dpi: Option<[f64; 2]>, rotate: i32 }` (borrows the samples, no copy; `Default`: an empty `Rgb` picture) | `Picture` is Python's `_pdf_images.Picture`: a JPEG file stored as it is, or raw samples (gray, rgb, cmyk) with optional opacity; `rotate` clockwise; a picture's resolution not finite and positive counts as none (`_dpi_of`). Without a page size a page is the image at `dpi` (else its own, else 72) plus `margin`; with one the image is centred and scaled into the page inside the margin | `INVALID_ARGUMENT` (the position's range, NULL, a `struct_size` below `sizeof` or not the first picture's, the page size as above, a margin not finite and nonnegative, a `dpi` not finite and positive, a margin that leaves no room, a `colorspace` outside its set), `INVALID_EDIT` (the engine's checks of a picture: sizes, data length, rotation; `read_only`); nothing changes, for any picture. Python raises `ZeroDivisionError` for a zero-sized picture; here the engine refuses it |

**Document edits, forms, annotations, attachments, scripts** (4e.2b; L99 Q22, Q24: today's Python names, plain
values only). Page numbers as for the page edits (1-based, at the call, `INVALID_ARGUMENT` checked first); what the
engine refuses is `INVALID_EDIT`; `read_only` refuses each. C: NULL for an `_or_null` argument is Python's `None`;
arrays of `count` entries; C++: `std::optional` in its place. The results are read back through `info()`'s tables
(§8) and the reads below.

| C (`dpdf_editor_…`) | C++ (`PdfEditor`) | Rust (`PdfEditor`, `Send + Sync`, not `Clone`) | Parameters | Errors |
|---|---|---|---|---|
| `add_metadata(…, const char* const* keys, const char* const* values, size_t count, err)` | `void add_metadata(const std::map<std::string, std::optional<std::string>>&)` | `add_metadata(&self, &[(&str, Option<&str>)])` | `/Info` entries, a key with or without its slash; a NULL value (`nullopt`) removes the entry | `INVALID_EDIT` (an empty key) |
| `set_xmp_metadata(…, const uint8_t* packet_or_null, size_t size, err)` | `void set_xmp_metadata(std::optional<std::span<const std::byte>>)` | `set_xmp_metadata(&self, Option<&[u8]>)` | the XMP packet's bytes (the `str` form: `set_xmp_metadata_text`); NULL removes `/Metadata` | |
| `set_xmp_metadata_text(…, const char* text, size_t size, err)` (4f.1) | `void set_xmp_metadata_text(std::string_view)` | `set_xmp_metadata_text(&self, text: &str) -> Result<()>` (text that is not UTF-8 cannot be a `&str`) | Python's `str` form (b6): a leading U+FEFF dropped, then written in the encoding the XML declaration names (as for `xmp_text`, §5.1; UTF-16 and UTF-32 with a little-endian BOM, as Python), UTF-8 without one | `INVALID_ARGUMENT` (text that is not UTF-8; another declared encoding, which Python writes when it knows it; a character the encoding cannot hold; NULL); nothing changes |
| `set_page_layout(…, dpdf_page_layout layout, err)`, `set_page_mode(…, dpdf_page_mode mode, err)` | `void set_page_layout(std::optional<PageLayout>)`, `void set_page_mode(std::optional<PageMode>)` | `set_page_layout(&self, Option<PageLayout>)`, `set_page_mode(&self, Option<PageMode>)` | the catalog's `/PageLayout`, `/PageMode`; `NONE` (`nullopt`, `None`) removes the entry | `INVALID_ARGUMENT` (a value outside its set) |
| `set_open_destination(…, int32_t page_no, err)` | `void set_open_destination(std::optional<int>)` | `set_open_destination(&self, Option<i32>)` (`Some(0)`: `InvalidArgument`) | the document opens at the page, fitted; C 0 (`nullopt`) removes the open action | `INVALID_ARGUMENT` (range; C++: an explicit 0) |
| `set_page_label(…, int32_t first_page_no, int32_t last_page_no, dpdf_label_style style, const char* prefix_or_null, int32_t start, err)` | `void set_page_label(int first, int last, std::optional<PageLabelStyle> style = std::nullopt, const std::optional<std::string>& prefix = std::nullopt, std::optional<int> start = std::nullopt)` | `set_page_label(&self, first: i32, last: i32, style: Option<PageLabelStyle>, prefix: Option<&str>, start: Option<i32>)` | the range's labels: style (`NONE`: the prefix alone), numbered from `start` (`nullopt`: 1); pages after the range keep theirs | `INVALID_ARGUMENT` (range, a style outside its set), `INVALID_EDIT` (first after last, `start < 1`) |
| `add_named_destination(…, const char* title, int32_t page_no, err)` | `void add_named_destination(const std::string&, int)` | `add_named_destination(&self, &str, i32)` | a fitted destination to the page | `INVALID_ARGUMENT` (range) |
| `remove_outline_item(…, int32_t item_id, err)`, `move_outline_item(…, int32_t item_id, int32_t parent, int32_t index, err)`, `clear_outline(…, err)` | `void remove_outline_item(int)`, `void move_outline_item(int id, std::optional<int> parent, std::optional<int> index)`, `void clear_outline()` | `remove_outline_item(&self, i32)`, `move_outline_item(&self, id: i32, parent: Option<i32>, index: Option<i32>)`, `clear_outline(&self)` | items by the `OUTLINE` table's object id; move: under `parent` (0 / `nullopt`: the top level) at the 0-based `index` among its new siblings (negative / `nullopt`: last), with its children | `INVALID_EDIT` (no such item; a move under itself or its descendant) |
| `update_form_field_values(…, const char* const* names, const char* const* values, size_t count, bool flatten, int32_t* updated, err)` | `int update_form_field_values(const std::map<std::string, std::string>&, bool flatten = false)` | `update_form_field_values(&self, &[(&str, &str)], flatten: bool) -> Result<i32>` | fully qualified or unambiguous partial names; a checkbox takes `true`, `false` or a state; `flatten`: the widgets become page content and the fields go; returns the number set | `INVALID_EDIT` (no form, an unknown name: nothing changes) |
| `set_need_appearances_writer(…, bool state, err)` | `void set_need_appearances_writer(bool = true)` | `set_need_appearances_writer(&self, bool)` | `/NeedAppearances` | `INVALID_EDIT` (no form) |
| `flatten_annotations(…, err)` | `void flatten_annotations()` | `flatten_annotations(&self)` | every visible annotation's appearance is painted into its page and the annotation goes (form widgets and their fields too; links without one stay) | |
| `remove_form_field(…, const char* name, err)` | `void remove_form_field(const std::string&)` | `remove_form_field(&self, &str)` | the field, its kids and widgets | `INVALID_EDIT` (no form, no such field) |
| `add_link(…, int32_t page_no, const double rect[4], int32_t target_page_no, err)` | `void add_link(int, const Rect&, int)` | `add_link(&self, i32, Rect, i32)` | a link over left, bottom, right, top to the target page, fitted | `INVALID_ARGUMENT` (either range), `INVALID_EDIT` (an empty rectangle) |
| `remove_annotations(…, const char* const* subtypes_or_null, size_t count, int32_t* removed, err)` | `int remove_annotations(const std::vector<std::string>& subtypes = {})` | `remove_annotations(&self, &[&str]) -> Result<i32>` (empty: NULL) | from every page, one page per lock as Python, the annotations of these subtypes (`/Link` or `Link`); none given: all but form widgets (`/Widget` removes widgets and their emptied fields); returns the number removed | |
| `add_attachment(…, const char* filename, const uint8_t* data, size_t size, const char* description_or_null, const char* mime_type_or_null, err)` | `void add_attachment(const std::string&, std::span<const std::byte>, std::optional<std::string> description, std::optional<std::string> mime_type)` | `add_attachment(&self, &str, &[u8], description: Option<&str>, mime_type: Option<&str>)` | embeds the bytes, replacing an attachment of that name | `INVALID_EDIT` (an empty name) |
| `remove_attachment(…, const char* name, bool* removed, err)` | `bool remove_attachment(const std::string&)` | `remove_attachment(&self, &str) -> Result<bool>` | false: there was none | |
| `add_js(…, const char* javascript, const char* name_or_null, err)`, `remove_javascript(…, int32_t* removed, err)` | `void add_js(const std::string&, std::optional<std::string> name)`, `int remove_javascript()` | `add_js(&self, &str, name: Option<&str>)`, `remove_javascript(&self) -> Result<i32>` | a document-level script (stored, never run); remove: every script and scripted action, returns their number | |

**Editor reads** (4e.2b). JSON text is compact, UTF-8, keys sorted, owned by the caller (`dpdf_text_release`), in
today's Python shape with 1-based pages (L99 Q26). A destination whose page is a bare integer is the 0-based page
index there (L114, 4f.2: one rule with DocumentInfo's, for outline items, named and open destinations, links and the
table of contents; past the last page or negative, no `"page"`). Before 4f.2 such a link had no `"page"` (b15, B42).

| C (`dpdf_editor_…`) | C++ (`PdfEditor`) | Rust (`PdfEditor`, `Send + Sync`, not `Clone`) | Returns | Errors |
|---|---|---|---|---|
| `get_fields(const …, char** json, err)` | `std::string get_fields() const` | `get_fields(&self) -> Result<String>` | the fields by fully qualified name: kind, type, value, default, flags, states, choices, names, `pages` (distinct, 1-based), `rects`; `{}` without a form (keys below) | |
| `has_form`, `has_xfa(const …, bool*, err)`; `has_form_on_page(const …, int32_t page_no, bool*, err)` | `bool has_form() const`, `bool has_xfa() const`, `bool has_form_on_page(int) const` | `has_form(&self) -> Result<bool>`, `has_xfa(&self)`, `has_form_on_page(&self, i32)` | a catalog `/AcroForm`, an XFA definition in it, a field widget on the page | `INVALID_ARGUMENT` (range) |
| `get_attachment(const …, const char* name, uint8_t** data, size_t* size, err)`; `dpdf_bytes_release(uint8_t*)` | `std::vector<std::uint8_t> get_attachment(const std::string&) const` | `get_attachment(&self, &str) -> Result<Vec<u8>>` (a copy, as C++) | the attachment's content, owned by the caller | `INVALID_ARGUMENT` (no such attachment) |

`get_fields` (one of the four JSON reads, §5.1; `pdf_form_ops::read`, `src/edit/form_ops.h:365-430`, keyed by name in
`dpdf_editor_get_fields`, `src/capi/docling_pdf.cpp:3630`): an object of fully qualified name to field; `{}` when there
is none (also without an `/AcroForm`). A field is a named field (a widget without `/T` counts as its nearest named parent); of two fields
with one name the later stays.

| Key | Type | Present | Value |
|---|---|---|---|
| `"name"` | string | always | the fully qualified name (the field's key) |
| `"partial_name"` | string | always | its own `/T` |
| `"alternate_name"` | string | always | `/TU` (the tooltip), else the fully qualified name |
| `"type"` | string | always | `/FT` with its slash (`"/Tx"`, `"/Btn"`, `"/Ch"`, `"/Sig"`), `""` without one |
| `"kind"` | string | always | `"text"`, `"checkbox"`, `"radio"`, `"pushbutton"`, `"choice"`, `"signature"` or `"other"` |
| `"value"` | string or array of strings | always | `/V`: a name with its slash (a button's `"/Yes"`, `"/Off"`), a string as its text, an array as its strings (a choice with several selected); `""` without one |
| `"default_value"` | as `"value"` | always | `/DV`, as `"value"` |
| `"flags"` | integer | always | `/Ff`, 0 without one |
| `"read_only"` | boolean | always | bit 1 of `"flags"` |
| `"choices"` | array of strings | always | a choice field's options as displayed (of an export and display pair, the display text); `[]` for the other kinds |
| `"states"` | array of strings | always | a checkbox's or radio group's on states: the names of its widgets' normal appearances except `/Off`, with their slash, sorted; `[]` for the other kinds |
| `"rects"` | array of `[left, bottom, right, top]` | always | each widget's `/Rect` in PDF user space as stored (§1.11), as reals |
| `"pages"` | array of integers | always | the distinct 1-based pages that show one of its widgets, ascending |

Example (`editor.pdf`):

```json
{"agree":{"alternate_name":"agree","choices":[],"default_value":"","flags":0,"kind":"checkbox","name":"agree","pages":[1],"partial_name":"agree","read_only":false,"rects":[[20.0,60.0,40.0,80.0]],"states":["/Yes"],"type":"/Btn","value":"/Off"},"name":{"alternate_name":"name","choices":[],"default_value":"","flags":0,"kind":"text","name":"name","pages":[1,2],"partial_name":"name","read_only":false,"rects":[[20.0,100.0,120.0,120.0],[20.0,100.0,120.0,120.0]],"states":[],"type":"/Tx","value":"Value"}}
```

**Page views** (4e.2b; Python's `get_page` → `PdfEditorPage`; L99 Q22: page views only). A view names a page of
the editor's current page list: it retains its editor (refcounted, §1.2), holds the page's 0-based index and the
page list's generation, and decodes nothing; every read is live, under the editor's lock, and first checks the
generation. A page removed or moved, or a page inserted before the last, bumps it, and every read of an older
view is then `STALE_HANDLE` (C++: `StaleHandleError`); pages added after the last and edits within a page (rotation,
boxes, annotations, output options) keep views valid and their reads show the change. The page edits keep taking
page numbers resolved at the call. 4e.2c (L103): `insert_page`, `add_page` and `overlay_page` take a view as their
source page, as Python's `page` and `source_page`: the view's editor (this one or another) gives the bytes it holds
now, checked against the view's generation under its own lock (Python's `other_generation`), then the edit runs
under this editor's lock (the two locks are never held together); the edit keeps no reference to the view.
`duplicate_page`, `insert_blank_page`, `insert_page` and `add_page` return a view of the new page, with the index
and generation the engine returns under the edit's lock.

| C | C++ (`PdfEditorPage`, copyable, retains) | Rust (`PdfEditorPage`, `Clone + Send + Sync`) | Returns | Errors |
|---|---|---|---|---|
| `dpdf_editor_get_page(const dpdf_editor_t*, int32_t page_no, dpdf_page_view_t** out, err)` | `PdfEditorPage PdfEditor::get_page(int) const` | `PdfEditor::get_page(&self, i32) -> Result<PdfEditorPage>` | the view of page `page_no` now (count and generation read together) | `INVALID_ARGUMENT` (range) |
| `dpdf_editor_get_page_no(const dpdf_editor_t*, const dpdf_page_view_t*, int32_t*, err)`, `dpdf_page_view_page_no(const dpdf_page_view_t*, int32_t*, err)` | `int PdfEditor::get_page_no(const PdfEditorPage&) const`, `int page_no() const` | `PdfEditor::get_page_no(&self, &PdfEditorPage) -> Result<i32>`, `page_no(&self) -> Result<i32>` | its 1-based number | `INVALID_ARGUMENT` (a view of another editor), `STALE_HANDLE` |
| `dpdf_page_view_box(…, dpdf_box box, double bounds[4], err)` | `Rect mediabox() const`, `cropbox()`, `bleedbox()`, `trimbox()`, `artbox()` | `mediabox(&self) -> Result<Rect>`, `cropbox()`, `bleedbox()`, `trimbox()`, `artbox()` | a `DPDF_BOX_*` box (left, bottom, right, top) as PDF resolves it (inherited, defaulted) | `INVALID_ARGUMENT` (another kind), `STALE_HANDLE` |
| `dpdf_page_view_rotation(…, int32_t*, err)`, `dpdf_page_view_user_unit(…, double*, err)` | `int rotation() const`, `double user_unit() const` | `rotation(&self) -> Result<i32>`, `user_unit(&self) -> Result<f64>` | `/Rotate` (0, 90, 180, 270), `/UserUnit` (1 when absent) | `STALE_HANDLE` |
| `dpdf_page_view_annotations(…, char** json, err)` | `std::string annotations() const` | `annotations(&self) -> Result<String>` | the page's annotations, one object each keyed by PDF name; `"index"` is its position in `/Annots` (5c part 2, the `index` of §8.13); an annotation whose destination is a page of the document (a link) has `"page"`, 1-based (keys below) | `STALE_HANDLE` |
| `dpdf_page_view_annotation_table(const dpdf_page_view_t*, dpdf_table_t** out, err)` (5c part 2) | `PdfEditorAnnotationTable annotation_table() const` | `annotation_table(&self) -> Result<PdfEditorAnnotationTable>` | the page's `ANNOTATIONS` table (§8.13) read now from the live page: `index`, `subtype`, the raw `rect_*`, no page-frame box; the table owns its rows | `STALE_HANDLE` |
| `dpdf_page_view_retain` / `dpdf_page_view_release` | copy, destructor | `Clone`, `Drop` | | the last release of the view releases its editor |
| `dpdf_editor_get_pages_showing_field(const dpdf_editor_t*, const char* name, dpdf_page_view_t*** views, size_t* count, err)`; `dpdf_page_views_release(dpdf_page_view_t**, size_t count)` | `std::vector<PdfEditorPage> get_pages_showing_field(const std::string&) const` | `get_pages_showing_field(&self, &str) -> Result<Vec<PdfEditorPage>>` (each view's reference moves into the `Vec`; the C array is released) | (4e.2c) views of the distinct pages showing the field with this fully qualified name, in page order, the pages and the generation read under one lock; C: an array the caller owns, `dpdf_page_views_release` releases every view and the array | `INVALID_ARGUMENT` (no such field, also without a form: Python's `KeyError`) |

A page view's `annotations` (one of the four JSON reads, §5.1; `pdf_annotation_ops::read`,
`src/edit/annotation_ops.h:60-105`, its pages made 1-based in `dpdf_page_view_annotations`,
`src/capi/docling_pdf.cpp:3796`): an array of one object per dictionary in the page's `/Annots`, in order; `[]`
without `/Annots`. `add_annotation` returns the created annotation's object in the same shape.

| Key | Type | Present | Value |
|---|---|---|---|
| each key of the annotation's dictionary, with its slash (`/Subtype`, `/Rect`, `/Contents`, `/A`, …), except `/P`, `/Parent`, `/Popup`, `/IRT`, `/AP` and `/Dest` | by its value: the bounded view of §5.1, 4 levels | when the dictionary has it | its value as stored: `/Rect` in PDF user space, not ordered (§1.11); a `/GoTo` action's `/A` without its `/D` |
| `"index"` | integer | always | its 0-based position in `/Annots` (an entry that is not a dictionary has no object but keeps its position), the `index` of §8.13 |
| `"page"` | integer | its `/Dest`, or its `/GoTo` action's `/D`, resolves to a page of this document (a named destination looked up; a bare integer is the 0-based page index, L114) | that page, 1-based |

Example (`destinations.pdf`, page 1):

```json
[{"/Rect":[20,20,80,40],"/Subtype":"/Link","/Type":"/Annot","index":0,"page":2},{"/A":{"/S":"/GoTo"},"/Rect":[20,20,80,40],"/Subtype":"/Link","/Type":"/Annot","index":1,"page":3},{"/Rect":[20,20,80,40],"/Subtype":"/Link","/Type":"/Annot","index":2}]
```

Not in 4e.2c: a view's `images` (Python's decodes the page and exports each image's bytes: 4f, L103 (4)); the
views of a pypdf reader or writer (no such document in C or C++: a view is an editor's); Python's conveniences `remove_links`,
`get_form_text_fields`, `add_uri` (on `add_annotation`, 4f) and `"#rrggbb"`; the XMP `str` form is 4f.1's `set_xmp_metadata_text`.

**Atomicity, per failure class** (scoping §3.6, L62 (e); no rollback):

- *Refused before any change* (a page number out of range, `read_only`, an argument the engine refuses, the
  source's load error): the written bytes, the page count and the generation are unchanged, so views taken
  before stay valid (`editor.tsv`'s `unchanged` rows; the C runner also reads a view of page 1 taken before).
  `is_modified` may still turn true (B43, documented, not fixed): it does for a refused `draw_text`,
  which copies the document before it checks (4e.2a's `overlay_page` did too for a source page past the last; from
  4e.2c `get_page` on the source editor refuses that before the edit), and (4e.2b) for most refused document edits
  (`add_metadata`, `set_page_layout`, `set_page_mode`, `set_page_label`, the outline, `set_need_appearances_writer`,
  `remove_form_field`, `add_link`); a refused `update_form_field_values` leaves it false.
- *Failed while changing* (a qpdf error part-way through, for example while `append` copies page after page): no
  rollback; the document may hold part of the change and stays usable and writable. `add_metadata` checks each
  key as it writes it: a refused key (an empty one) leaves the keys before it, in key order, written (B46).
- *Write failure* (`WRITE`): the document is unchanged.

**Writing to a path** (4f.3, L112): `write_to_path` ports the pre-4f `docling_pdf/_pdf_output.py` `write_path` (deleted in 4f.6b, L125), once,
in the C layer (`src/capi/write_path.h`); the bytes are `to_bytes`'s, written outside the editor's lock.

1. The path is UTF-8 (on Windows converted to wide). Its real path is resolved: symbolic links are followed, a
   dangling one too (the file is created at its target), on every platform (Windows since L132), and the folder is
   made canonical. On Windows another name-surrogate reparse point (a junction,
   a mount point) is not followed and, like a folder, is refused in 2; a reparse point without the name-surrogate bit
   (a cloud placeholder, a WOF-compressed file) is a regular file there, as for Python's `lstat`.
2. A target that exists must be a regular file with one hard link, else `WRITE` ("not a regular file", "multiple
   hard links"); a folder that does not exist is `WRITE` too.
3. The bytes go to a new temporary file beside the target (`.docling-…`; POSIX: mode 0600; Windows: a protected DACL
   granting the current user full access). macOS clears its extended ACL and Linux its `system.posix_acl_access`, so
   a new file has none. When the target exists, the temporary file takes its owner and group (POSIX, only where they
   differ), its mode (POSIX), and its ACL: the macOS extended ACL (`acl_get_link_np` / `acl_set_fd_np`), the Linux
   `system.posix_acl_access` attribute, or the Windows DACL (protected or not) with the owner and group where they
   differ (`GetNamedSecurityInfoW` / `SetSecurityInfo`). A file system without ACLs is not an error.
4. The file is flushed (`fsync`; Windows `FlushFileBuffers`) and closed. If the target appeared, disappeared or was
   replaced by another file meanwhile (another device and inode, or volume and file index), `WRITE` ("changed during
   the write") and the other file stays.
5. The temporary file is renamed over the target (`rename`; Windows `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING |
   MOVEFILE_WRITE_THROUGH`), then the folder is flushed (POSIX; a file system that does not support it is not an
   error).

Any failure before the rename leaves the target as it was and removes the temporary file. On Windows the mode is
not copied: its only bit is the read-only attribute, and a read-only target is not replaced (`WRITE`), as in Python.
Python's `write(target=stream)` (any `write`-able object) stays in Python.

## 12. Not yet specified

Plan §14: `annotations()` and `diagnostics()` are out of 4b (L69);
no `RenderContext` (L62 (4))
and no other pixel format (L80 A3) are planned. `DocumentInfo` (§5.1): link destinations and page-label ranges (4e). The editor (§11):
a view's `images` (L117 (4): 4f.6); the reopen is Python's own (`open()`, 4f.6).
