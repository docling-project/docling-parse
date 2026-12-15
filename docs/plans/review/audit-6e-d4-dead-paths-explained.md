# Audit 6e: D4 explained (cxxopts, load-time page selection, "nothing reaches")

> **Note (2026-12-08, L196).** The owner answered D4 (L189): order A; **cxxopts stays as is** (§1 choice 1, not the recommended 2); `run_scaling`'s `do_sanitization` and `keep_qpdf_warnings` flags are dropped. Decisions go by existing docling-parse consumers, including unknown ones (§3's test).

Scope: the owner's three questions on D4 (`audit-0-master-report.md` §3 D4). HEAD `935ffe2`; 7.28.0 is `2c1d106`.
Read-only. Probes and their output: `bench/audit-6e/` (`probe_pages.py`, `probe_pages.c`, `probe_pages_*.txt`).
Docling's 7.28.0 backend was read in a local Docling checkout (`origin/main` `cefbff1b`).

## 1. What cxxopts is

- cxxopts is a small header-only C++ library that reads command-line flags (`--threads 1,2,4`, `-r`). No code of
  it runs inside the parser.
- At HEAD one program uses it: `app/run_scaling.cpp:12`, 27 flags at `:946-972`, error catch at `:1215`.
  No library source includes it (`git grep cxxopts -- src include` finds nothing).
- 7.28.0 had five such programs: `parse`, `render`, `analyse`, `run_scaling` (built, `CMakeLists.txt:182-186`) and
  `page_images` (commented out, `:187`). You dropped four of them in L10 Q8 and kept `run_scaling`.
- It ships in nothing. 7.28.0 installed only the Python module (`CMakeLists.txt:321`). HEAD installs the library,
  `docling_pdf.h`/`.hpp` and the Python module (`CMakeLists.txt:340-341,449-451`). Probe: `strings` finds
  "cxxopts" 0 times in `libdocling_pdf.dylib` and `_native*.so`, 31 times in `run_scaling.exe`.
- But every build needs it. It sits in the shared dependency list (`CMakeLists.txt:155`) that the library core
  also takes (`:207-211`). `run_scaling.exe` is an unconditional target (`:191`), and the wheel build runs the
  `install` target (`local_build.py:120-121`), which builds all targets. So each wheel build fetches cxxopts from
  GitHub (`cmake/extlib_cxxopts.cmake:17-38`) and compiles the 1,227-line benchmark. A system-packages build needs
  `cxxopts-devel` (`CMakeLists.txt:124`, `.github/workflows/checks.yml:126`).
- Three ways forward (D4 says "your call"):
  1. Keep as is. No work. Every build keeps fetching or requiring it.
  2. Keep cxxopts, but give it only to `run_scaling` and build `run_scaling` only on request, like the test
     programs (`CMakeLists.txt:213-294`). About 5 CMake lines. The benchmark script already builds that one
     target (`scripts/benchmarking/refresh_performance_benchmarks.sh:290`), so it only needs the switch.
     Library and wheel builds stop needing cxxopts.
  3. Replace it with hand-written flag parsing in `run_scaling`. Removes the 45-line `extlib_cxxopts.cmake`,
     3 CMake lines and the CI package. Adds code for 27 flags (my estimate: 80-120 lines). "~50 lines of CMake" in
     D4 counts only what goes away, not what comes in.

## 2. Load-time page selection

**What it is.** In 7.28.0 you picked pages when you loaded the document:
`parser.load("doc_a.pdf", page_numbers=[1, 3, 5])` or `page_range=(first, last)` (7.28.0
`docling_parse/pdf_parser.py:1909-1977`; the README showed it, 7.28.0 `README.md:206`). The engine stored the list
per document and the next batch ran those pages. Docling's backend uses it:
`self.parser.load(..., page_range=(min(start, sys.maxsize), min(end, sys.maxsize)))`
(`docling/backend/docling_parse_backend.py:422-426`).

**At HEAD, in the engine** (`src/engine/docling_threaded_base.h`): the `page_numbers`/`page_range` parameters of
three load functions (`:111-129`), `normalise_page_selection` (`:630-711`), the per-document list
`key2scheduled_pages` (`:220`), `scheduled_number_of_pages` (`:542`) and `scheduled_run()` (`:873-884`), which
turns the stored lists into a run. Who calls it: `run_scaling` for `--max-pages` (`app/run_scaling.cpp:792-807`) and
C++ tests (`tests/cpp/test_locale.cpp:132`, `test_page_finalization.cpp:353`, `test_threaded_cancellation.cpp:59,143`,
`test_worker_containment.cpp:77,202`, `probe_retained_memory.cpp:125`). The public load passes no selection
(`src/capi/docling_pdf.cpp:1366`), so every product load stores a full list that nothing reads.

**At HEAD, for users: selection per run request.** You load once, then each run names its pages:

| Language | Range | List | Where |
|---|---|---|---|
| C | `dpdf_request_set_range(q, first, last)` | `dpdf_request_set_pages(q, pages, n)` | `include/docling_pdf.h:266-270`, `src/capi/docling_pdf.cpp:1449-1483`, resolved at `:1019-1044` |
| C++ | `PageRequest::range(doc, first, last)` | `PageRequest::pages(doc, {...})` | `include/docling_pdf.hpp:1474-1479,1560-1563` |
| Python | `PageRequest.range(doc, first, last)` | `PageRequest.pages(doc, [...])` | `src/python/native.cpp:1246-1254`, `docling_pdf/_native.pyi:1711-1715` |
| Rust | `PageRequest::range(doc, first, last)` | `PageRequest::pages(doc, &[...])` | `rust/docling-pdf/src/run.rs:354-363,400-403` |

Spec: `docs/api/spec.md` §6.1, rows at `:531-533`. The rules match the old ones: 1-based, range end clipped to the
document, list sorted and de-duplicated, a page past the end is an error (compare `docling_threaded_base.h:651-710`
with `docling_pdf.cpp:1019-1044`). A run takes several documents, each with its own selection (spec `:571`).

**Probes.** Same 18-page file (`tests/data/regression/10003567098752154021-14.pdf`):
- Python (`probe_pages_py.txt`): range 3..6 gives pages 3-6, parsed and rendered (494x703). List [17, 2, 9, 2]
  gives 2, 9, 17. Range 16..999 gives 16-18. Eager render of [1, 18] works. A second run on the same loaded
  document (page 5) needs no reload. Page 19 is refused: "out of range (18 pages)".
- C (`probe_pages_c.txt`): range 3..6 and list {17, 2, 9, 2} through `dpdf_run_create`, each page rendered.
- One gap: `PageRequest.range(doc, 17, sys.maxsize)` raises `TypeError` (2^31-1 works). Docling's backend passes
  `sys.maxsize`, so its adapter must clip, or D5's fix must land. D5 already lists this.

**What deleting the engine path removes.** The code above, and the unused list on each load. `run_scaling
--max-pages` and the C++ tests move to run requests. `cancel_document` keeps its "is this loaded" check on
`key2doc` instead of `key2scheduled_pages` (`docling_threaded_base.h:589`).
**What it does not remove.** Any user's way to choose pages. Range and list selection in all four languages,
per run, are untouched. Users notice nothing.

## 3. "Nothing in the product reaches it": what 7.28.0 consumers had, and what HEAD gives them

How "unreached" was checked at HEAD, and it holds:
- The public library includes only two engine headers: the editor and the parser engine
  (`src/capi/docling_pdf.cpp:37-38`). The Python module (`src/python/native.cpp`) and Rust go through the C
  functions only.
- The library exports only `dpdf_*` symbols (`src/capi/docling_pdf.map`; 199 found in the built library).
- Installed headers are `docling_pdf.h` and `docling_pdf.hpp` only (`CMakeLists.txt:341`). No engine header ships.
- audit-2 §2 grepped every name over `src include app tests rust/src docling_pdf scripts`. My re-run matches:
  `git grep` of each name below finds only `run_scaling`, the C++ tests, or the declaration itself.

Where the earlier wording was too strong: "unreached" and "dead" describe the old **code** at HEAD. They do not
describe the **capability**. Two items were exactly what Docling and the README taught in 7.28.0. Their
capability moved to the request API in 4a and 4c; only the old code is left behind. 7.28.0 shipped only the
Python package (C++ headers were not installed). A consumer that built from source (the source package includes
`src/` and `app/`, 7.28.0 `MANIFEST.in`) could reach any engine class. v8 changes the package and drops that
whole Python layer anyway (`README.md:115-135`). So the test for unknown consumers is "is the capability still
there?", not "is the old function still there?".

| Item | 7.28.0 public entry point (who could use it) | HEAD covers it with | Lost |
|---|---|---|---|
| `docling_threaded_renderer` (`src/engine/docling_threaded_renderer.h`, 204 lines) | `DoclingThreadedPdfParser` with a `render_config` (7.28.0 `pdf_parser.py:1894-1907`). That is Docling's default render path (`docling_parse_backend.py:380-403`). Also `run_scaling --mode render` | `PageRequest.*(..., renderable=True, eager=RenderConfig(scale=s))` in four languages. The render runs in the worker (`docling_threaded_parser.h:110-133`). It also gets the old engine's "decode scans down to the render scale" hint (`docling_pdf.cpp:1737-1739`). Parity against the old engine: 0 mismatches over 1,021 pages of 466 documents (`step4c3-implementation-report.md:12-13`) | Nothing for users. `run_scaling` render mode must switch first |
| Load-time page selection | `load(..., page_numbers=, page_range=)`, `scheduled_page_count` (7.28.0 `pdf_parser.py:1909-1990`); README; Docling | Per-request `range`/`pages` (§2) | Nothing. Selection moves from load to run |
| Engine `load_document(key, filename, ...)`, `load_document_from_bytesio` | `load(Path)` and `load(BytesIO)` (7.28.0 `pdf_parser.py:1946-1970`) | `Source.from_file` / `from_bytes` + `Parser.load` (`docling_pdf.cpp:1259-1280,1351`). Both read the whole file into memory, as before (`document.h:261-268`) | Nothing |
| `get_document_decoder` (`docling_threaded_base.h:143`) | Bound in the native module, not used by the 7.28.0 Python package (no hit in `docling_parse/*.py`). Only a direct user of the native module | `Parser.document_info(doc)` (`docling_pdf.h:256`) | Nothing found |
| `get_document_timings`, `pdf_timings::get_decode_page_keys` | `Timings.decode_page_keys()` (7.28.0 `pdf_parser.py:357`) | The per-page timings table (spec §8.6); `get_document_timings` has one caller, an off-by-default test (`tests/cpp/test_structure_concurrency.cpp:34`) | No document-level timing total; no user asked for one |
| Editor `open_file`, `open_source` | `PdfEditor(path or other document)` (7.28.0 `_pdf_document.py:714-724`) | `PdfEditor(source=...)` | Nothing |
| Editor `document_settings` | page layout, page mode, viewer preferences (7.28.0 `_pdf_document.py:860-862`) | `info()`; the C layer reads the settings directly (`docling_pdf.cpp:901-910`) | Nothing |
| Editor `extract_text`, `render_page`, `page_images` | `extract_text`, `render_page`, page `images` (7.28.0 `_pdf_document.py:359-377`, `pdf_editor.py:153-168`) | `ed.page(n).text(mode)`, `ed.page(n, renderable=True).render(s)`, `images()`/`encoded_images()` (`_native.pyi`, `Page`) | Nothing |
| Editor `take_import_source` | appending pages from another open editor without copying its bytes (7.28.0 `edit_bindings.h:375-392`) | `append(source=other.source(), ...)` (`_native.pyi:1900`) | At most one copy of the other document's bytes (not measured) |
| `page_storage::get` JSON dump (`page_storage.h:78,593-613`) | None in Python. In 7.28.0 its forerunner `pdf_decoder<PAGE>::get` was called only by the `parse` program's JSON output (`src/parse/parser.h:262`, `app/parse.cpp:208,262`). audit-2 says "pybind11 `get`"; that is wrong: that `get` returned the page object and timings (7.28.0 `app/pybind_parse.cpp:1107-1115`). `page_storage` itself is new in the port (`b252cb4`) | The column tables. Now used only as a snapshot in two tests (`test_page_finalization.cpp:209`, `test_locale.cpp:139`) | The `parse` program's JSON: already settled by L10 Q8. The tests need another snapshot |
| B26: `font_cids::decode_all`, `base_fonts::verify_all`, `font_glyphs::print_unknown_glyphs` | Only the `parse_fonts` program (7.28.0 `app/parse_fonts.cpp:48-60`), a maintainer check of the bundled font tables | Nothing | That check. Settled by L10 Q8 (program dropped) |
| `run_scaling`'s route (engine directly, `app/run_scaling.cpp:7-8,1150-1158`) | A source-build benchmark, never installed; used by the benchmark scripts and README numbers (audit-6a §3.3) | The C++ SDK has parse, selection, eager render | Flags with no public route: memory trim (D14, coming), `do_sanitization` (L185), `keep_qpdf_warnings`, `max_num_lines`/`max_num_bitmaps` (no effect, D17) |

Also corrected: audit-6a §3.1 says the parser path has "no downscale hint". It has one (`docling_pdf.cpp:1737-1739`).
Not in D4 and not checked here: `get_marked_content` (same audit-2 row; marked content now comes as cell columns,
`docling_pdf.cpp:646-648`).

## 4. D4 restated

Every capability a 7.28.0 consumer had through these paths is either in the HEAD public API in four languages
(page selection, render during the parse, loading, the editor calls) or was removed by your earlier decisions
(the CLI programs, L10 Q8; random page access in the parser, L62 and L184 (4)). Nothing in D4 removes a user
capability. It removes second copies of code whose job the request API now does.

- **A. Delete, in order** (as D4): the memory-release option exists (D14) → port `run_scaling` onto the C++ SDK
  (selection by request, render mode by eager render) → delete the renderer engine, the load-time selection, the
  uncalled engine and editor methods, `page_storage::get` (give the two tests another snapshot) and B26.
- **B. Keep the renderer engine** only for `run_scaling`'s render mode while B57 (memory measurement) is open;
  delete the rest. It keeps an engine no user can reach, so its only value is a benchmark baseline.
- **C. Keep everything.** It costs a second engine API to keep correct (~2k lines with D6/D18, audit-0 row 3.5).

**Recommendation: A.** It keeps every capability a 7.28.0 consumer had. The Docling-facing pieces (range
selection, render during the parse) are shipped, specified (spec §6.1) and proven against the old engine
(0 mismatches, 4c.3). One gap stays outside D4: a `sys.maxsize` range end in Python (D5). Before the port,
decide what `run_scaling` does with `do_sanitization` and `keep_qpdf_warnings`: drop the flags, or wait for D17/L185.
For cxxopts, choice 2 in §1 is the least work that stops every build from needing it.
