# Audit 4 — API coherence across languages, PdfEditor fit, Docling fit

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - §4.3 and §5 (5): Python ≥ 3.11 is settled, and Docling drops 3.10 (L184 (1)).
> - §5 (1): one Python editor is settled (L184 (2)). The other §5 questions are in the [master report §3](audit-0-master-report.md#3-decisions-needing-your-input-q54).

Auditor: independent read-only audit (2026-12-08), HEAD `f8ff92f`. Scope: `docs/api/spec.md`,
`include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/python/native.cpp`, `docling_pdf/` (stub and Python
package), `rust/docling-pdf`; Docling at `<dev>/docling_release` (`0814d649`, read-only).
Method: name extraction from the header, stub (Python `ast`) and Rust crate, reading, and light Python probes against
the in-tree module (`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync python …`; scripts in
`/tmp/audit-api/`). No build, no test run (another agent is benchmarking). Not redone: audit-3's findings D1–D13 (two
Python editors, two exception hierarchies, password preparation only in the editor); they are referenced by id.

## 0. Verdict in brief

- **Coherence: good below Python's public layer, broken at it.** C, C++, Python's native module and Rust expose the
  same concepts with the same names, defaults (decode options, render config, parser options checked field by
  field), 1-based pages and error categories; the 70 editor operations have identical names in all four. The gaps:
  (1) `docling_pdf.PdfEditor`, the class users import and the docs teach, is a different v7-shaped API with its own
  errors (audit-3 D1/D2); (2) the Python image idioms the plan promised (`to_pil()`, buffer protocol on `Image`) do
  not exist on the native types; (3) a page error has no category (always `UNKNOWN`) in every language; (4) no
  library version accessor anywhere; (5) naming drift: four names for "page number", two for page boxes,
  string-typed enums on the editor's write side.
- **Idioms:** C++ is the most natural; Rust is idiomatic with small warts (edits on `&self`, `get` returning `Option`
  on one column type and `Result` on another, signed sizes, double `Result`); C is a conventional handle API with
  one trap (`dpdf_run_next` reports a page error with status OK and an error object); Python is efficient but
  thin (no `repr`, no value equality, `Rect` not unpackable, keyword-only page numbers on edits).
- **PdfEditor:** a feature that landed upstream one day before the fork (PR #467, which the user's own review
  asked to change), with **no consumer** in Docling or anywhere in the dev tree, now ≈40 % of every binding and ≈60 %
  of the conformance fixtures. It is cleanly separable from the parser (only four read helpers are shared).
  Recommendation: one Python editor now; split it into its own module/package before the ABI freeze if Docling
  should depend on a parsing-only artifact.
- **Docling fit: the parser half fits; U2 does not follow from it.** Every Docling backend call maps onto
  docling-pdf (one migration trap: Docling's default page range end `sys.maxsize` overflows `PageRequest.range`).
  But Docling's downstream code needs mutable docling-core `TextCell` objects; rebuilding `SegmentedPdfPage` costs
  ≈960 pydantic objects and ≈1.6 ms on the median page (measured micro-cost), above the 1.25 ms per page the
  parser delivers at 12 threads, so **a Docling-side rebuild moves the bottleneck back into Docling**. A lazy
  adapter (lines eager, words/chars on demand) cuts that by ≈88 % without docling-core changes; the real U2 needs
  docling-core protocols and Docling changes. Docling also has to raise its Python floor from 3.10 to 3.11.

## 1. Cross-language matrix

### 1.1 Coverage counts

Command: `grep -o 'dpdf_[a-z0-9_]*(' include/docling_pdf.h | sort -u` → 198 functions
(`/tmp/audit-api/c_funcs.txt`): editor 74, page 26 (incl. 7 `page_view`), render config 20, request 19,
document info 14, source 8, run 7, parser 7, encoded image 5, table 4, image 4, error 4, lib 5, text/bytes release 2.

Per language (public members of the classes that wrap those C families; `/tmp/audit-api/` scripts, Python
`ast` over `_native.pyi`, regex over `include/docling_pdf.hpp` and `rust/docling-pdf/src/*.rs`):

| Surface | C | C++ | Python native | Rust |
|---|---:|---:|---:|---:|
| `PdfEditor` operations (without open/create/retain/release) | 70 | 70 + overloads | 69 (C's `set_xmp_metadata_text` folded into `set_xmp_metadata(packet: str \| bytes)`, spec §1.9) | 70 |
| `PdfEditorPage` reads | 7 `dpdf_page_view_*` | 9 | 9 | 9 |
| `Page` | 16 | 17 | 17 | 17 (`render` + `render_with`) |
| `DocumentInfo` | 14 | 18 | 18 | 18 |
| Parser / Run / Request | 7 / 7 / 19 setters | `Parser` 6, `Run` 5 + iterator, `PageRequest` 3 factories + `DecodeOptions` struct | 6 / 5 / 3 factories with 15 keywords | 6 / 4 + `Iterator` + `Canceller` / 3 factories + 3 builder methods |
| Tables | 4 generic + field names | 13 typed table classes | 13 tables + 12 row-view classes | 13 typed tables (macro) |
| Error categories | 14 codes | 14 exception types | 14 exception types | 1 `Error` with 14 `ErrorKind`s |

The editor names agree exactly across C, C++, Python native and Rust (diff script output: the only member
missing anywhere is `set_xmp_metadata_text` in Python, by spec). That part of U1 is met.

### 1.2 Matrix

"=" means same name, parameters and defaults as the spec row; differences are spelled out. Spec = `docs/api/spec.md`.

| Concept | Spec | C | C++ | Python (native) | Rust | Flags |
|---|---|---|---|---|---|---|
| Source | §4 `from_file`, `from_bytes`, typed password pair, `bytes`, `has_password` | 4 constructors (D9: two pairs), `dpdf_source_bytes` | `from_file(path, optional<string>)`, `from_file(path, Password)`, same for bytes | `Source.from_file(path, password: str \| bytes \| None)` (one call per input, an allowed idiom) | `from_file`, `from_file_with_password`, same for bytes | C/Rust carry the D9 pair; Python folds it. A text password is prepared by the editor but not by the parser (D7) |
| Parser | §5 `threads=4`, `max_pending_results=32` | `dpdf_parser_create(threads, max_pending)` | `ParserOptions{4, 32}` | `Parser(threads=4, max_pending_results=32)` | `ParserOptions` `Default` 4/32 | = |
| PageRequest / DecodeOptions | §6.1, 15 options | 19 setters, defaults in header comments | `DecodeOptions` struct | 15 keywords on each factory | `DecodeOptions` + builder `renderable()`, `eager()`, `options()` | Defaults identical in all four (checked: `docling_pdf.hpp:1449-1466`, `_native.pyi:1707`, `run.rs:305-324`). Rust has two ways to set `renderable` (builder and `options`) |
| Run / PageResult | §6.2 | `dpdf_run_next` → state + page/err | `optional<PageResult> next()`, input iterator | `for r in run`, `next()` → `None` | `Iterator<Item = Result<PageResult>>`, `PageResult::page() -> Result<&Page, &Error>` | Page error category is always `UNKNOWN` in every language (spec §1.3) — a caller cannot tell a damaged page from an unsupported one. C: page error comes with status **OK** and `*err` set (`docling_pdf.hpp:1379` comment), against the rule "on success `*err` is NULL" (spec §1.3) |
| Page | §7 | `dpdf_page_*` (box by `DPDF_BOX_*` int) | `Page` | `Page` (`number`, `geometry`, `is_renderable` properties) | `Page` | Rust `render_with` for `render(config)` (spec-recorded; no overloading). `text(mode=plain)` default in C++/Python, required in Rust (language) |
| Tables / columns | §8 | `dpdf_table_column(table, "name")` | typed `Column<T>`, `TextColumn` | `memoryview` properties for scalars, **methods** for text (`cells.text()`), **row views** `Cell`, … | typed columns, **no row views** | Row views exist only in Python (plan §4 allows); flags are `uint8_t`/`u8`, not `bool`, in C++ and Rust |
| render / Image | §7, §9 | `dpdf_page_render(_with_config)`, RGBA8 only | `render(double)`, `render(RenderConfig)` | `render(scale)`, `render(config)`; `Image.pixels` memoryview | `render`, `render_with`; `pixels() -> &[u8]` | Plan §9.3 "`Image` exposes the buffer protocol; `to_pil()`": **neither exists** in Python (P3). Only RGBA8 (L80 A3); Docling converts every image to RGB (§4) |
| EncodedImage | §9 | `dpdf_encoded_image_*` | `box()` | `.box` | `bbox()` | `bbox` in Rust (`box` is a keyword) |
| DocumentInfo | §5.1, §8.7–8.12 | 14 functions; outline etc. as tables | 18 | 18 (scalars as properties) | 18 | = ; structure tree and viewer preferences are untyped JSON text (audit-3 §1.3) |
| PdfEditor | §11 | `dpdf_editor_*` | `PdfEditor(source, EditorOptions)` | `_native.PdfEditor(*, source=None, …)` **and** `docling_pdf.PdfEditor` (wrapper, v7 shapes, D1) | `PdfEditor::open(&Source, EditorOptions)`, `new()` | Native: names equal. Python's public name `docling_pdf.PdfEditor` is the wrapper, which differs: 28 extra members (`merge`, `add_uri`, `add_image`, `extract_text`, `render_page`, `metadata`, `outline`, `write(target=)`, `open()`, …), lacks `write_to_path`/`add_images`/`is_closed`, raises `pdf_errors` and `IndexError`, returns `PdfBox` (probe `py_err.py`) |
| Errors | §1.3, 14 categories | `int32_t` codes + `dpdf_error_t` | one exception class per category | one exception class per category (+ a second hierarchy in the wrapper, D2) | one `Error` + `ErrorKind` | Mapping table identical. `CANCELLED` and Rust `Closed` are never produced (audit-3 §4) |
| Logging | §2, §1.7 | level + callback | = | = (deferred delivery) | = (direct delivery) | Process-global level; Docling today sets a log level **per parser** (`loglevel="fatal"`, `docling_parse_backend.py:401`) — that knob has no equivalent |
| Version | §2 `abi_version()` only | `dpdf_abi_version()` = 0 | `abi_version()` | `abi_version()`; no `docling_pdf.__version__` (probe: `hasattr` → `False`; `importlib.metadata` → `8.0.0`) | `abi_version()` | **No library version accessor in any language**; ABI 0 "cannot tell two development builds apart" (spec header) |
| Lifetime / close | §1.2 | retain/release; `request`, `render_config` caller-owned, no retain | copy = retain; `Parser`, `Run`, `PdfEditor` move-only; `close()` | `close()`, `with`; `copy` retains; `Parser`/`Run`/`PdfEditor` refuse copy | `Clone`/`Drop`, no `close()` | Coherent |
| Page numbering | §1.1, 1-based | `page_number` (run, error, `dpdf_editor_page`), `page_no` (edits) | `number()`, `page_number()`, `page_no` | `Page.number`, `PageResult.page_number`, `Error.page_number`, `PdfEditorPage.page_no`, `OutlineItem.page` | as C++ | 1-based everywhere (U8 met). Four names for "page number" (`number`, `page_number`, `page_no`, `page`) |
| Page boxes | — | `dpdf_page_box(int kind)`; `dpdf_editor_set_page_box(const char* box)` | `Geometry.media`… / `PdfEditorPage::mediabox()`… / `set_page_box(int, std::string)` | same | same | Two names for one box (`media` on `Geometry`, `mediabox` on the editor view) and two encodings of the box kind (int on read, string on write) |

**Gaps that break the "one API" promise** (ranked):

1. Python's public editor is not the spec'd one (D1/D2): the documented quick start (`docs/editing.md:14-20`,
   `README.md:198-204`) teaches `extract_text`, `render_page`, `write(target=)`, `metadata`, which no other language
   has, and its errors are a different hierarchy. A C++/Rust user reading the Python guide finds none of it.
2. Plan §9.3's Python image idioms (buffer protocol, `to_pil()`) are missing on the native types; only the wrapper's
   `PdfImage` has `to_pil()` (and it misreads CCITT, audit-3 §1.2).
3. Page errors carry no category (always `UNKNOWN`), in all languages.
4. No library version in any language.
5. Cosmetic but visible: four names for the page number, two for page boxes, string-typed enums on the editor's
   write side (`box`, `object_streams`, `colorspace`, `page_size_name`, `layout`, `mode`, `style`: 8 parameters,
   `grep -oE 'const char\* [a-z_]+' include/docling_pdf.h`) against int enums on the read side.

No capability was found that C++ or Rust add over the spec. Python adds row views (allowed by plan §4), and the
wrapper adds `add_uri`/`remove_links`/`merge`/`from_images`/`extract_text`/`render_page` (D10; `merge` and
`from_images` are compositions of native calls).

## 2. Idioms per language

### 2.1 Python (native `docling_pdf._native`, re-exported by `docling_pdf`)

Probes: `/tmp/audit-api/py_tasks.py`, `py_err.py`, `py_idioms.py` on `tests/conformance/content.pdf` and
`editor.pdf`.

| # | Finding | Evidence |
|---|---|---|
| P1 | Value types have no value semantics: `Rect(0,0,1,1) == Rect(0,0,1,1)` is `False`, hash is by identity, a `Rect` cannot be unpacked (`x0, y0, x1, y1 = r` → `TypeError: cannot unpack non-iterable`) | `py_idioms.py` output |
| P2 | No `__repr__` anywhere: `Rect`, `Geometry`, `Page`, `Cell`, `PageResult` print as `<docling_pdf._native.Rect object at 0x…>` | `py_idioms.py` |
| P3 | Plan §9.3 promised "`Image` exposes the buffer protocol; `to_pil()` is a convenience". Neither exists on the native `Image` or `EncodedImage`: `memoryview(img)` → `TypeError: a bytes-like object is required`; `hasattr(img, "to_pil")` → `False`. `to_pil()` exists only on the v7 wrapper's `PdfImage` (`docling_pdf/_pdf_document.py:322`), and page PIL only through the wrapper's `render_page` | `py_tasks.py`; `grep -rn to_pil docling_pdf/` |
| P4 | Same field, two access forms: `cells.x0` is a property (`memoryview`), `cells.text` is a method (`cells.text()` → `list[str]`), `cells[0].text` a property. Spec rule (§1.9: span fields are methods because they copy), but surprising | `py_idioms.py` |
| P5 | Editor page numbers are keyword-only: `ed.rotate_page(1, 90)` → `TypeError: incompatible function arguments`; must write `ed.rotate_page(page_no=1, angle=90)`. `PdfEditor.page(page_no, renderable=False, *, …)` on the native class is positional, on the wrapper keyword-only (`pe.page(1)` → `TypeError`) | `_native.pyi:1864`, `pdf_editor.py:155-158`; probe |
| P6 | Tables support `len`, `t[i]`, negative `i`, iteration, but no slicing (`cells[0:2]` → `TypeError`) | probe |
| P7 | Enum members are lower-case (`CellKind.word_cells`, `PixelFormat.rgba8`, `ErrorCategory.invalid_argument`): legal, but PEP 8 and the stdlib use UPPER_CASE for enum members | `_native.pyi` |
| P8 | `PdfEditor.to_bytes()` returns a `memoryview`, not `bytes` (spec §1.9: "no copy"); a reader of the name expects `bytes` | `_native.pyi:1841` |
| P9 | Good: context managers on every handle; `copy.copy` of `Page` retains, of `Parser` raises `TypeError`; `np.asarray(cells.x0)` is zero-copy and strided (`float64`, strides `(456,)`, `OWNDATA False`); `pickle` refused | probe |
| P10 | A wrong password raises `PasswordError` **and** prints four `ERR|` lines to stderr at the default level (`document.h:342 could not process buffer by qpdf: … invalid password`, `docling_threaded_base.h:465 could not decode bytesio object for key=1`). Error texts leak internals ("bytesio", "key=1") and differ per door: editor "PDF buffer: invalid password", parser "parsing of 1 from bytesio: invalid password" | `py_err.py` output |

### 2.2 C

| # | Finding | Evidence |
|---|---|---|
| C1 | Good: `int32_t` status on every call, `dpdf_error_t**` last and optional, opaque reference-counted handles, `extern "C"`, visibility macro, NULL-tolerant release, ownership written in comments next to most functions | `include/docling_pdf.h:31-55,163-190` |
| C2 | The one exception to the error rule is the hottest call: `dpdf_run_next` returns `DPDF_OK` with `state == DPDF_RUN_PAGE_ERROR` **and** a new `*err`. A C caller that follows the general rule ("on success `*err` is NULL") leaks it, or reads it as a fatal error | `docling_pdf.hpp:1379` ("a page error comes with status OK and *err set"); spec §1.3 |
| C3 | Boolean traps: `dpdf_editor_open(src, false, false, true, &ed, &err)` (strict, read_only, preserve_page_labels) | `docling_pdf.h:527` |
| C4 | Mixed enum encodings: boxes are `DPDF_BOX_*` ints on `dpdf_page_box` and a string on `dpdf_editor_set_page_box`; 8 string-typed enum parameters on the editor | `docling_pdf.h:585` |
| C5 | Two caller-owned handles (`dpdf_request_t`, `dpdf_render_config_t`) with no `retain`, against "every handle is reference-counted"; documented in the typedef comments | `docling_pdf.h:166,170` |
| C6 | JSON text out with no schema for reads (`get_fields`, view `annotations`, `structure_tree`, `viewer_preferences`, raw objects) | audit-3 §1.3 |

### 2.3 C++ SDK

| # | Finding | Evidence |
|---|---|---|
| X1 | Good: RAII, copy = retain for immutable values, move-only `Parser`/`Run`/`PdfEditor`, a moved-from wrapper is closed; exceptions typed per category under `Error : std::exception`; `DocumentId` is an `enum class`; designated initialisers for options; `&&`-deleted overloads stop borrowing from temporaries; `const` on reads, non-`const` on edits | `docling_pdf.hpp:319-414,1354-1440,1693-1720` |
| X2 | `Column::at()` throws `InvalidArgumentError`, not `std::out_of_range`; `operator[]` takes `std::int64_t` while `size()` is `std::size_t`, so the natural `for (std::size_t i …) col[i]` mixes signedness | `docling_pdf.hpp:363-379` |
| X3 | Flags are `Column<std::uint8_t>` (`left_to_right`, `widget`, `has_clip_bbox`, `is_visible`), not `bool` | `docling_pdf.hpp:449-517` |
| X4 | `PdfEditor::to_bytes()` returns `Column<std::uint8_t>`; `set_page_box(int, const std::string& box, Rect)` takes the box as a string | `docling_pdf.hpp:1751, 1815` |
| X5 | Copy of a `Page` is a second reference to the same page, not a value copy; fine because a page is immutable, but `PdfEditorPage` copies share a live view that goes stale with edits | spec §1.8, §11 |

### 2.4 Rust

| # | Finding | Evidence |
|---|---|---|
| R1 | Good: `Result<T, Error>` everywhere, `Clone` = retain, `Drop` = release, borrowed `&[T]`/`&str` tied to a kept column (`compile_fail` doctests), `Iterator` + `FusedIterator` on `Run`, `Canceller` for cross-thread cancel, the log trampoline catches panics, no third-party dependencies | `run.rs:481-595`, `page.rs:525-640`, `lib.rs:214` |
| R2 | Every edit takes `&self` (the editor's lock is interior), so `let ed = PdfEditor::open(…)?; ed.rotate_page(1, 90)?;` mutates through a shared reference. It is what makes `PdfEditor: Sync`, but a Rust reader expects `&mut self` for a mutation | `editor.rs:558` |
| R3 | `to_bytes() -> Result<Source>` (not `Vec<u8>` or a byte view) | `editor.rs:496` |
| R4 | Sibling types disagree on `get`: `Column::get(i) -> Option<T>`, `TextColumn::get(i) -> Result<&str>` | `page.rs:389,450` |
| R5 | Signed sizes from C leak through: `Image::width() -> i32`, `Image::stride() -> i64` but `Column::stride() -> usize`; page numbers `i32` | `page.rs:384,817-828` |
| R6 | Two levels of `Result` per page: `for r in run { let r = r?; match r.page() { Ok(p) … Err(e) … } }` (outer = fatal run, inner = page error). Defensible, but every consumer writes it | `run.rs:542-585` |
| R7 | Strings for enums (`set_page_box(page_no, box_name: &str, …)`) and JSON in/out as `&str`/`String` (no serde, by L111) | `editor.rs:567,974,1108` |

### 2.5 The same three tasks in each language

Task A: parse with 8 threads, read word text and boxes. Task B: render page 1 at scale 2. Task C: open an editor,
rotate page 1, write to a file. Python was run (`/tmp/audit-api/py_tasks.py`); C, C++ and Rust are written from the
headers and crate (not compiled: no builds allowed).

**Python**

```python
import docling_pdf as dp
with dp.Parser(threads=8) as parser:                                    # A
    doc = parser.load(dp.Source.from_file("in.pdf"))
    for r in parser.run([dp.PageRequest.all(doc)]):
        if not r: print(r.page_number, r.error); continue
        words = r.page.cells(dp.CellKind.word_cells)
        texts, x0, y0, x1, y1 = words.text(), words.x0, words.y0, words.x1, words.y1   # list[str] + memoryviews
with dp.Parser(threads=1) as parser:                                    # B
    doc = parser.load(dp.Source.from_file("in.pdf"))
    page = next(iter(parser.run([dp.PageRequest.pages(doc, [1], renderable=True)]))).page
    img = page.render(2.0)          # img.pixels is a memoryview; no to_pil(), no buffer protocol
ed = dp._native.PdfEditor(source=dp.Source.from_file("in.pdf"))        # C, the spec'd editor
ed.rotate_page(page_no=1, angle=90)  # rotate_page(1, 90) is a TypeError
ed.write_to_path(path="out.pdf")
pe = dp.PdfEditor(source="in.pdf")                                      # C, the public (wrapper) editor
pe.rotate_page(page_no=1, angle=90); pe.write(target="out.pdf")
```

Judgement: A and B are short and idiomatic apart from `text()` being a method; B needs a renderable request up
front (no random access on `Parser`, by design) and the user converts pixels to PIL by hand. C exists twice, with
different constructors (`Source` vs path), write calls (`write_to_path(path=)` vs `write(target=)`) and errors;
keyword-only page numbers are un-Pythonic for the primary argument.

**C**

```c
dpdf_error_t* err = NULL; dpdf_source_t* src; dpdf_parser_t* parser; uint64_t doc;
dpdf_request_t* req; dpdf_run_t* run;
dpdf_source_from_file("in.pdf", NULL, &src, &err);                     /* A (each call: check status) */
dpdf_parser_create(8, 32, &parser, &err);
dpdf_parser_load(parser, src, &doc, &err);
dpdf_request_create(doc, &req, &err);
const dpdf_request_t* reqs[] = {req};
dpdf_run_create(parser, reqs, 1, &run, &err);
for (;;) {
    int32_t state, pno; uint64_t d; dpdf_page_t* page = NULL;
    if (dpdf_run_next(run, &state, &d, &pno, &page, &err) != DPDF_OK) break;      /* fatal */
    if (state == DPDF_RUN_DONE || state == DPDF_RUN_CANCELLED) break;
    if (state == DPDF_RUN_PAGE_ERROR) { dpdf_error_release(err); err = NULL; continue; } /* status was OK */
    dpdf_table_t* words; dpdf_column_t text, x0;
    dpdf_page_table(page, DPDF_TABLE_WORD_CELLS, &words, &err);
    dpdf_table_column(words, "text", &text, &err);
    dpdf_table_column(words, "x0", &x0, &err);
    for (int64_t i = 0; i < text.length; ++i) {
        const dpdf_span_t* s = (const dpdf_span_t*)((const char*)text.data + i * text.stride);
        double x = *(const double*)((const char*)x0.data + i * x0.stride);
        printf("%.*s %g\n", (int)s->length, (const char*)s->data, x);
    }
    dpdf_table_release(words); dpdf_page_release(page);
}
/* B: request with dpdf_request_set_pages(req, &one, 1, &err) and dpdf_request_set_renderable(req, true, &err), then */
dpdf_image_t* img; dpdf_page_render(page, 2.0, &img, &err);
int32_t w, h, fmt; int64_t stride; dpdf_image_info(img, &w, &h, &stride, &fmt);
const uint8_t* px; size_t n; dpdf_image_pixels(img, &px, &n);
/* C */
dpdf_editor_t* ed; dpdf_editor_open(src, false, false, true, &ed, &err);
dpdf_editor_rotate_page(ed, 1, 90, &err);
dpdf_editor_write_to_path(ed, "out.pdf", &err);
dpdf_editor_release(ed);
```

Judgement: ordinary for a C library of this kind (cf. pdfium's FPDF API); strided columns make the loop verbose
but explicit. The page-error special case (C2) and the three bare bools (C3) are the traps.

**C++**

```cpp
namespace dp = docling_pdf;
dp::Parser parser({.threads = 8});                                     // A
auto doc = parser.load(dp::Source::from_file("in.pdf"));
auto run = parser.run({dp::PageRequest::all(doc)});
for (const dp::PageResult& r : run) {
    if (!r) { std::cerr << r.error()->what() << '\n'; continue; }
    auto words = r.page().cells(dp::CellKind::word_cells);
    auto text = words.text(); auto x0 = words.x0(); auto y0 = words.y0();   // keep the columns: rows borrow
    for (std::int64_t i = 0; i < static_cast<std::int64_t>(text.size()); ++i)
        std::cout << text[i] << ' ' << x0[i] << ' ' << y0[i] << '\n';
}
auto run2 = parser.run({dp::PageRequest::pages(doc, {1}, {.renderable = true})});   // B
dp::Image img = run2.next()->page().render(2.0);
auto px = img.pixels();            // Column<uint8_t>; px.as_span() is valid while px lives
dp::PdfEditor ed(dp::Source::from_file("in.pdf"));                     // C
ed.rotate_page(1, 90);
ed.write_to_path("out.pdf");
```

Judgement: the most natural of the four. Oddities: the signed index (X2) and `run2.next()` returning an optional
that must be checked before `->`.

**Rust**

```rust
use docling_pdf::*;
let parser = Parser::new(ParserOptions { threads: 8, ..Default::default() })?;   // A
let doc = parser.load(&Source::from_file("in.pdf", None)?)?;
for r in parser.run(&[PageRequest::all(doc)])? {
    let r = r?;                                                        // Err: the run failed
    let Ok(page) = r.page() else { eprintln!("{}", r.error().unwrap()); continue };
    let words = page.cells(CellKind::WordCells)?;
    let (text, x0, y0) = (words.text()?, words.x0()?, words.y0()?);
    for i in 0..words.len() { println!("{} {} {}", text.get(i)?, x0.get(i).unwrap(), y0.get(i).unwrap()); }
}
let mut run = parser.run(&[PageRequest::pages(doc, &[1]).renderable(true)])?;     // B
let img = run.next().expect("one result")?.into_page()?.render(2.0)?;
let (w, h, stride, rgba) = (img.width(), img.height(), img.stride(), img.pixels());
let ed = PdfEditor::open(&Source::from_file("in.pdf", None)?, EditorOptions::default())?;   // C
ed.rotate_page(1, 90)?;                                                // no `mut`: edits take &self
ed.write_to_path("out.pdf")?;
```

Judgement: idiomatic error handling and borrowing; the `get` mismatch (R4), the double `Result` (R6) and edits on
`&self` (R2) are what a Rust reviewer would comment on.

**Overall idiom verdict.** The C, C++ and Rust surfaces are each a credible native API with small, fixable
oddities. Python's native module is efficient but thin on everyday Python value behaviour (no `repr`, no value
equality, no unpacking, no `to_pil`), and its public editor is a different API.

## 3. PdfEditor fit

### 3.1 What it is and where it came from

- Origin: docling-parse PR #467, `f906bc4` "feat: add native PDF editing and pypdf migration APIs (#467)",
  2026-11-24, **one day before the fork baseline**: 216 files, +20,733/−320 (`git show --shortstat f906bc4`). It
  added the native `docling_editor` (`src/pybind/docling_editor.h`, now `src/engine/docling_editor.h`, 2,250 lines),
  `src/edit/` and a 2.9k-line Python layer (`pdf_editor.py`, `_pdf_document.py`, …) plus pypdf-shaped
  `PdfReader`/`PdfWriter`. The user's own review of that PR (`<dev>/docling-parse-pr-467-review-consolidated.md`)
  ended "**request changes**" (silent document damage on forms and handles, pypdf differences, slow loops).
- The port made it a first-class front door: L5 (user: keep `PdfReader`, `PdfWriter` and `PdfEditor`;
  investigation F had found "dropping `PdfEditor` loses nothing (it is a 1-based keyword wrapper)"), L10 Q6
  (`PdfEditor` is the editor class in every language), L99 Q22 (the uniform API is "today's Python `PdfEditor`"
  names), L126/L127 (the Python class keeps v7 return types and `pdf_errors`).

### 3.2 How much of the product it is

| Layer | Editor part | Whole layer | Share | Evidence |
|---|---:|---:|---:|---|
| C ABI functions | 74 `dpdf_editor_*` + 8 page-view/text helpers | 198 | 37–41 % | `/tmp/audit-api/c_funcs.txt` |
| C ABI implementation | ≈2,860 lines (1,449 of the 3,005 lines of exported definitions in `docling_pdf.cpp`, plus `write_path.h` 503, `pdf_syntax.h` 210, `pdf_password.h` 154, `stringprep_tables.h` 227, `xmp_text.h` 316) | 5,543 | ≈52 % | script over `src/capi/docling_pdf.cpp`; `wc -l src/capi/*` |
| C++ SDK | ≈790 lines (`docling_pdf.hpp:1607-2396`) | 2,396 | 33 % | |
| nanobind | ≈550 lines (`native.cpp:1296-1848`) | 1,848 | 30 % | |
| Rust | `editor.rs` 1,496 | 3,941 hand-written | 38 % | |
| Python package | `pdf_editor.py`, `_pdf_document.py`, `_pdf_images.py`, `_pdf_output.py`, `pdf_errors.py` = 3,093; `compat/pypdf` 1,128 | ≈4,400 | ≈95 % of the hand-written Python | `wc -l` |
| Engine | `src/edit/` 6,493 (of which 1,516 are read helpers the parser also uses: `document_info.h`, `catalog_ops.h`, `attachment_ops.h`, `text_layout.h`) + `docling_editor.h` 2,250 | `src/parse` 43,334, `src/render` 9,225 | ≈14 % of engine lines | `find src/... | xargs wc -l` |
| Conformance fixtures | `editor.tsv` 384 + `editor4f.tsv` 349 rows | 1,230 rows | 60 % (so ≈60 % of the ≈10k lines of four runners) | `wc -l tests/conformance/*.tsv` |
| Python editor tests | ≈5,900 lines (`test_unit_pdf_editor*.py`, `test_unit_native_editor.py`, compat, forms, output, parity, `test_write_path.cpp`, `test_pdf_syntax.cpp`) | | | `wc -l` |
| Binary | not measurable without an editor-less build; by symbol name ≥3.6 % of `libdocling_pdf` text, plus qpdf's writer, encryption and form helpers that only the editor needs | 10.2 MB dylib | lower bound | `nm -n` + `c++filt` over `docling_pdf/libdocling_pdf.dylib` (`/tmp/audit-api/syms.txt`) |

Of the port's new binding code (C ABI + SDK + nanobind + Rust ≈13.7k lines, audit-3 §3.1) **about 42 % (≈5.7k) is
the editor**, before the Python wrapper and tests.

### 3.3 Who uses it

- **Docling: nothing.** Docling imports docling-parse in three places, all parsing or rendering:
  `docling/backend/docling_parse_backend.py:43`, `docling/utils/pdf_outline.py:33` (`PdfTableOfContents`, typing),
  `docling/backend/docx/drawingml/utils.py:32` (render LibreOffice's PDF). `rg -n 'PdfEditor|pdf_editor|compat\.pypdf'
  docling_release/docling` is empty.
- **Elsewhere in `<dev>`** (`rg -l -g '*.py'` excluding venvs, `site-packages`, build
  dirs and this repo): `docling_pdf` is imported nowhere; `PdfEditor` appears only in
  `docling-parse-pr-467-review-probes/` (the PR review's repro scripts). No PDF writing was found in
  `docling_release/docling`, `docling-jobkit` or `<private-repo>` (only `<private-repo>/examples/split_processing.py`
  reads with pypdf).
- So the editor has no known consumer; its users are hypothetical pypdf migrants (README "migrate from pypdf",
  `docs/editing.md:1-5`).

### 3.4 Coupling to the parse core

- Editor → core: `page(n)` runs the shared decode pipeline under the editor lock (`dpdf_editor_page`), `info()` builds
  the same `DocumentInfo`, `source()` feeds `Parser.load` (D-N16). `src/engine/docling_editor.h` and `src/edit/*`
  include `parse.h`, `parse/qpdf/outline_helper.h`, `load_error.h`, `numeric.h`, `render/blend2d_renderer.h`
  (`grep -hoE '#include <(parse|render|engine|edit)[^>]*>' src/edit/*.h src/engine/docling_editor.h`).
- Core → editor tree: the parser path uses four **read** helpers that live under `src/edit/`:
  `document_info.h`, `catalog_ops.h`, `attachment_ops.h` (`DocumentInfo`) and `text_layout.h` (`Page::text`)
  (`src/capi/docling_pdf.cpp:28-31`, `:867`, `:2095`). Nothing in `src/parse` or `src/render` includes `src/edit`.
- The write side (page/form/annotation/navigation/structure/attachment edits, import, object JSON, encryption, safe
  write, XMP text, SASLprep, PDF syntax) is used by the editor only. So the split line is clean: read helpers would
  move to `src/parse`, everything else is editor-only. Shared costs are qpdf (needed by both; the editor also pulls
  qpdf's writer and form helpers) and the C ABI's single library.

### 3.5 Does an editing API belong in Docling's parsing backend?

For Docling, no: Docling needs none of it, and it makes up ≈40 % of every binding, ≈60 % of the conformance
fixtures and most of the Python package's hand-written code. Its presence also produced the Python incoherence (D1,
D2, D7) and the stringly-typed write side (§1.2). For docling-pdf as a "standalone asset" (U1) an editor is a
legitimate product, but it is a different product (pypdf/pikepdf territory) with its own risk profile (writing
files, encryption, forms: the code the PR review flagged as silently damaging documents). What the parser
genuinely shares with it is small: the decode pipeline for `page(n)` and the read-only `DocumentInfo`.

The two-layer Python editor (`docling_pdf.PdfEditor` over `_native.PdfEditor`) is the worst of both: two classes
with the same name and largely the same method names, different calling conventions, return types, errors and
page-view classes (probe `py_err.py`: `IndexError` vs `InvalidArgumentError`, `PdfBox` vs `Rect`, `write(target=)` vs
`write_to_path(path=)`), the documented one being the non-spec one. It costs ≈2.6k lines (audit-3 rank 1).

### 3.6 Options

| Option | What changes | Cost / risk | Gain |
|---|---|---|---|
| A. Keep as is | nothing | Python keeps two editors and two error trees; ≈40 % of binding/test upkeep for an unused feature; every ABI freeze (5c) freezes 74 editor functions too | none |
| B. One editor: `docling_pdf.PdfEditor = _native.PdfEditor` + small idioms (path/stream input, `to_pil`, write to a stream); `compat.pypdf` the only facade | delete ≈2.6k Python lines, `pdf_errors`, the 0-based middle layer; rewrite compat onto native (it already uses only the public editor, L130); docs | reverses L126/L127; v7 editor callers break (no known caller: §3.3) | Python matches C/C++/Rust (U1); one error hierarchy |
| C. Separate package/module over the same core: `docling-pdf` = parser + `DocumentInfo` (+ maybe read-only `page(n)`); `docling-pdf-edit` (or `docling_pdf.edit`, built as a second library/target over the same core and C ABI style) | move `dpdf_editor_*` to a second header/library (`docling_pdf_edit.h`), the SDK/nanobind/Rust editor parts to their own modules/crates, the editor rows to their own fixture set; move the four read helpers to `src/parse` | build and packaging work (a second wheel or an optional native module; a second Rust crate); two version lines | Docling's dependency shrinks to what it uses; the 5c freeze of the parser ABI is not tied to the editor; editor can ship later or at its own pace |
| D. Drop the editor from v1 (keep it on a branch) | delete the editor layers; keep the read helpers | loses the work, and the 7 contract behaviours F found; the user rejected dropping in L5 | largest simplification |

My recommendation: **B now** (it is the U1 fix and needs no build change), and **C before the 5c ABI freeze** if the
user wants Docling to depend on a parsing-only artifact. D contradicts L5.

## 4. Docling fit

### 4.1 What Docling reads today, and what a docling-pdf backend would call

Docling `0814d649`, `docling/backend/docling_parse_backend.py` (494 lines) and its callers (`rg` of the
`PdfPageBackend` methods outside `docling/backend/`; 40 call sites in pipelines, OCR, layout, table, form and
page-preprocessing models). Docling's defaults: words and lines materialised, chars computed but not
materialised (materialised only for `text_cell_unit=CHAR`, `document_converter.py:425`), bitmaps without bytes
unless `generate_picture_images`, eager render at `render_scale` 1.0 (`backend_options.py:423`), one parser per
document, `loglevel="fatal"`.

| Docling backend call (callers) | What it reads in docling-parse 7.28 | docling-pdf call | Fit |
|---|---|---|---|
| load (`__init__`) | `DoclingThreadedPdfParser(...).load(stream, password, page_range=(start, min(end, sys.maxsize)))` | `Source.from_bytes/from_file(…, password)`, `Parser(threads=, max_pending_results=)`, `PageRequest.range(doc, start, end, keep_char_cells=…, keep_image_bytes=…, renderable=…, eager=RenderConfig(scale=render_scale))` | **Trap:** Docling's default range end is `sys.maxsize` (`settings.py:25`); `PageRequest.range(d, 1, sys.maxsize)` → `TypeError` (int32; probe). Clamp to `2**31-1` or use `all()` |
| `iter_pages`, `cancel`, `unload` | `iterate_results()`, `cancel(key)`, `unload(key)` | `for r in run`, `run.cancel_document(doc)`, `parser.unload(doc)` (refused while pages are outstanding: cancel first) | fits |
| `page_no`, `is_valid`, `get_error_message`, `get_size` | result fields | `r.page_number`, `bool(r)`, `str(r.error)`, `page.geometry.width/height` | fits |
| `get_segmented_page` → `parsed_page` (all pipelines; OCR, layout post-processing, form, page assemble, heading hierarchy, native pipeline) | the whole `SegmentedPdfPage` (pydantic), then Docling flips every cell to top-left in place and replaces `\x00` | columns of `cells(word_cells/line_cells/char_cells)`, `widgets()`, `hyperlinks()`, `images()`, `geometry` | **the U2 problem**, §4.2 |
| `get_text_cells`, `get_visible_text_cells` (OCR) | `textline_cells`, filtered by rendering mode | `cells(line_cells)` + `rendering_mode` column | fits as columns; Docling wants `TextCell` objects |
| `get_text_in_rect(bbox)` (table models, VLM) | Python loop over line cells, `intersection_over_self > 0.5` | none native; a numpy mask over `x0…y1` + `text()` | **missing natively** (vectorisable in Python) |
| `get_bitmap_rects`, `get_embedded_image(bbox)` (OCR, picture images) | `bitmap_resources[i].rect`, decoded `pil_image` | `images()` columns; `encoded_images()` bytes + format/colour model | rects fit; **decoded pixels moved to the client** (audit-1 §2.3; B35 post-v1). Alternative: `render(RenderConfig(crop=…, scale=…))` |
| `has_content_in(bbox, chars, shapes, bitmaps)` (OCR) | `intersects_with` (either origin) | `page.intersects(Rect, ContentMask)` (bottom-left only) | fits after a coordinate flip |
| `get_shape_lines`, `get_connected_shape_bounding_boxes` (preprocessing, OCR, forms) | native queries → `BoundingBox` per box | `shape_lines(...)`, `connected_shape_bounds(...)` → `BoxTable` | fits |
| `get_thin_shape_boxes(max_thickness)` (forms) | **private** `_require_page_decoder().get_page_shapes()`, Python min/max per shape | `shapes()` `x0…y1` (precomputed bounds) + numpy filter | fits, better than today |
| `get_page_image(scale, cropbox)` (layout 1.0, preprocessing 1.0, tables 2.0, OCR crops at the OCR scale, `Page.get_image` cache) | `get_image(scale, cropbox).convert("RGB")` | `render(RenderConfig(scale=…, crop=Rect(...)))` → RGBA8 `Image` → `PIL.Image.frombuffer("RGBA", …, img.pixels, "raw", "RGBA", img.stride, 1).convert("RGB")` | fits; no `to_pil()` (P3) and **RGBA8 only**, so every page image costs a conversion pass (as today) |
| `get_document_outline` (heading hierarchy) | `get_annotations().table_of_contents.iterate()`: title, level, `page_no`, top-left point | `parser.document_info(doc).outline()`: `title`, `level`, `page`, `has_point`, `y`, `page_height` | fits (`y_top = page_height - y`) |
| decode knobs | `enforce_same_font`, `do_char_normalization`, `release_native_memory_every_n_pages=128`, per-parser `loglevel` | `char_normalization`; others gone; `set_log_level` is process-global | `enforce_same_font` was **already unread** at `2c1d106` (audit-2 row 25), so Docling's option did nothing; the release knob has no route (B57, user-accepted) |
| DrawingML rasteriser (`docx/drawingml/utils.py`) | threaded parser + `RenderConfig` | `Parser` + `PageRequest(renderable=True, eager=…)` | fits |

**Over-provided for Docling:** the whole `PdfEditor` (§3), the editor-read `DocumentInfo` sections (info dictionary,
named/open destinations, attachments, scripts, encryption, viewer preferences, page labels), encoded images on the
default path, timings, and `keep_char_cells=True` as the default (Docling would pass `False` unless
`text_cell_unit=CHAR`).

**Missing for Docling:** decoded bitmap pixels (or a documented "render the crop" recipe), a text-in-rect query
(optional; vectorisable), RGB8 output (optional; L80 A3 says no other format), a top-left frame option (optional;
one numpy subtraction on columns), a non-int32 range end (or Docling clamps).

### 4.2 Does the cost move into Docling?

Docling's downstream code works on docling-core objects, and not read-only:

- `Page.parsed_page: SegmentedPdfPage | None` (`datamodel/base_models.py:598`), `Cluster.cells: list[TextCell]`
  (`:378`, pydantic-validated); the backend mutates every cell in place (`to_top_left_origin`, text replace,
  `docling_parse_backend.py:167-178`); OCR re-indexes cells and **replaces** `parsed_page.textline_cells`
  (`base_ocr_model.py:667-693`); the layout post-processor writes `parsed_page.textline_cells = self.cells`
  (`utils/layout_postprocessor.py:215`); four `isinstance(cell, PdfTextCell)` sites (`base_ocr_model.py:142`,
  `heading_hierarchy_model.py:291`, `form_field_model.py:151`, backend `:77`); `generate_parsed_pages=True`
  (default `False`) puts `SegmentedPdfPage` into the public `ConversionResult`.
- Fields actually read downstream (script over `docling/` outside `backend/`): `rect` 24 reads in 10 files, `text`
  41/18, `index` 19/7, `from_ocr` 9/3, `confidence` 8/4, `font_name` 1, `rendering_mode` 1, `widget` 1; **never**
  `orig`, `rgba`, `font_key`, `text_direction`. docling-pdf has every field Docling reads except the placeholders
  `index` (= row), `confidence` (1.0), `from_ocr` (False) (audit-1 §2.2: always constant in 7.28).
- Who needs which cells: **line cells** always (every one is assigned to a cluster); **word cells** only in the form
  model when structures exist (`form_field_model.py:145`, reduced at once to `(text, box tuple, painted)`), in
  OCR full-page mode (filtered) and in the native pipeline with `WORD` unit; **char cells** only for `CHAR` unit.

Per-cell objects a typical page creates (120 regression documents, 1,511 pages, `/tmp/audit-api/py_counts.py`):

| | median | mean | p90 |
|---|---:|---:|---:|
| word cells | 281 | 308 | 612 |
| line cells | 38 | 61 | 130 |
| char cells (only for `CHAR` unit) | 1,487 | 1,750 | 3,298 |

A faithful `SegmentedPdfPage` builds, per word or line cell, a `PdfTextCell`, a `BoundingRectangle` and its own
`ColorRGBA` (plan §11): ≈3 pydantic objects × 319 cells ≈ **960 objects on the median page**, ≈2,200 at p90,
≈5,400 with char cells. Measured construction cost (`/tmp/audit-api/cell_cost.py`, Docling's venv, Python 3.12,
pydantic 2.14, synthetic values, validated construction as 7.28 did): **4.0–4.3 µs per cell plus 1.1–1.2 µs for
Docling's in-place flip**, i.e. ≈1.6 ms per median page, ≈3.9 ms at p90, ≈9.8 ms with char cells.

Against audit-1 §3.2 (measured on bo767): the new Python consumer spends 0.40–0.53 ms per page and the workers
deliver one page every 1.25 ms at 12 threads (parse). An adapter adding ≈1.6 ms per page on the same consumer
thread exceeds that budget, so **yes: a Docling-side `SegmentedPdfPage` rebuild moves the bottleneck back into
Docling** for the parse stage (the old consumer cost was 2.35–2.48 ms per page; the adapter would land at roughly
2 ms). audit-1 §4 (end-to-end adapter measurement) was still `PENDING` when I wrote this; its number supersedes my
micro-estimate. Whether it shows end-to-end depends on Docling's model stages (layout/table inference), which I did
not measure; it does show in parse-only, native-pipeline and high-thread runs, and it holds the GIL.

### 4.3 Python floor

docling-pdf `requires-python = ">=3.11"` (`pyproject.toml:30`, D-N15); Docling `requires-python = '>=3.10,<4.0'`
(`docling_release/pyproject.toml:46`) and its `AGENTS.md:57` asks for public APIs compatible with Python 3.10+.
Python 3.10 reached end of life in October 2026 (D-N15's own reasoning). Docling either raises its floor to 3.11
(simplest), or depends on `docling-pdf; python_version >= "3.11"` and keeps the docling-parse backend for 3.10 (two
backends to maintain). The two distributions do not share a module name (`docling_parse` vs `docling_pdf`, no alias:
audit-3 §1.1), so they can be installed side by side during a migration (not tested in one process).

### 4.4 Recommended shape of the integration

1. **docling-pdf** (small): keep the parser front door as is; add, or document as a recipe, the three Docling
   helpers whose absence pushes per-cell work into Python: text in a rectangle, decoded image pixels (or "render
   the crop"), and optionally a top-left frame flag. Accept `int64` (or clamp) for a range end. Split or drop the
   editor from what Docling installs (§3.6).
2. **Docling backend** (medium, Docling's code): a `DoclingPdfPageBackend` that serves the queries straight from
   columns (`get_text_in_rect`, `get_bitmap_rects`, `has_content_in`, shape queries, `get_thin_shape_boxes`,
   `get_page_image`, outline) with no per-cell objects; builds **line cells eagerly** as docling-core objects
   (38 median, ≈0.2 ms) and **word/char cells lazily**, only when a consumer asks (form model with structures, OCR
   full-page, `WORD`/`CHAR` unit). That needs a lazy accessor on the backend (e.g. `get_word_cells()`), changing the
   five `parsed_page.word_cells` / three `char_cells` sites (`rg 'parsed_page\.(word_cells|char_cells)'`). This is
   still "transitional" by plan §11's definition, but it removes ≈88 % of the per-cell objects on the median page
   (319 → 38) without touching docling-core.
3. **docling-core + Docling** (large; the real U2): plan §11 / review C's route — structural protocols instead of
   `isinstance(PdfTextCell)` (4 sites), `Cluster.cells` typed by a protocol, mutation sites (in-place flip, OCR
   replacement, post-processor assignment) changed to produce new objects, and `generate_parsed_pages` serialising
   from columns. Only this satisfies U2 as the user wrote it ("Docling must not simply re-serialize into
   `SegmentedPdfPage`").

**Is docling-pdf's current shape right for Docling?** The parser half is: zero-copy columns, the shape queries
Docling uses (including the formerly private per-shape access), eager render plus native crop, outline as a table,
and measured parity with 7.28 (audit-1 §2). Its Python row views make a lazy adapter cheap to write. What is wrong
for Docling is the weight around it (the editor, the editor-read document sections, two Python editors) and a few
missing conveniences listed in 4.1. U2 itself cannot be met by docling-pdf alone; it is a Docling/docling-core
change, as plan §11 already says.

## 5. Decisions for the user

1. **Python editor:** one editor (`docling_pdf.PdfEditor` = native + idioms, `compat.pypdf` the only facade), or keep
   the v7 wrapper and rename it `docling_pdf.compat.docling_parse`? (reverses L126/L127; no known caller, §3.3)
2. **Editor packaging:** keep the editor in the same library and ABI freeze (5c), move it to its own module/package
   over the same core, or defer it from v1? (§3.6; L5 rejected dropping)
3. **Docling integration target:** accept a transitional (lazy) Docling adapter as the first Docling PR, with U2 as a
   later docling-core + Docling milestone, or require the protocol route first? Who owns the Docling PR?
4. **Add to docling-pdf for Docling:** text-in-rect query, decoded image pixels (B35, now post-v1), int64 range end,
   optional top-left frame, optional RGB8 output (reverses L80 A3). Which, if any, before v1?
5. **Python floor:** ask Docling maintainers to move to ≥ 3.11 (3.10 is past end of life), or lower docling-pdf's
   floor to 3.10?
6. **Small coherence fixes** (no user decision needed unless the user wants to review them): page-error categories;
   `docling_pdf.__version__` and a `dpdf_version()`; `repr`/`__eq__` on Python value types and `Rect` unpacking;
   `to_pil()` and the buffer protocol on `Image`; positional `page_no`; int enums instead of strings on the
   editor's write side; C `dpdf_run_next` page-error convention documented in the header.

## 6. Not checked / limits

- No build, no test run; C, C++ and Rust snippets in §2.5 were not compiled. Rust and C++ behaviour read from source.
- Binary share of the editor is a name-based lower bound; an editor-less build would give the real number.
- The adapter cost is a micro-benchmark with synthetic cell values (Docling's venv, Python 3.12); audit-1 §4's
  end-to-end measurement was `PENDING` at the time of writing and supersedes it.
- Docling model-stage costs (layout, table inference) were not measured, so whether the moved bottleneck shows
  end-to-end in a full Docling run is open.
- Side-by-side loading of docling-parse 7.28 and docling-pdf in one process was not tried.
