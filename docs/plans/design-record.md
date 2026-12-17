# docling-pdf design record

Why docling-pdf is built the way it is. This page is for a maintainer who never saw the planning. It gives the
reasons; the rules themselves are in the [API specification](../api/spec.md) and the user docs, and this page links
to them instead of repeating them. Where a reader may want the decision record, an ID such as (L62) points to
[LEDGER.md](LEDGER.md). The final plan, [standalone-multilanguage-bindings.md](standalone-multilanguage-bindings.md),
stays for the record; where it and the ledger differ, the ledger wins.

Known open findings and limits are in [open-findings.md](open-findings.md).

## 1. Goals

docling-pdf is the successor of docling-parse. The owner set nine directives at the start (U1–U9). In plain words:

- **U1. One library, one API.** docling-pdf is a standalone native library, fast from Python, with more languages
  later. Every language exposes the same API: the same names, meanings, page numbers and lifetimes. There is no
  low-level C API beside a different high-level Python API.
- **U2. No copies and no serialization at the boundary.** Reading a page from Python must not copy its content or
  build Python objects for every cell. docling-core and its Pydantic page models (`SegmentedPdfPage`) go. Docling
  must not simply rebuild those models on its side, because that only moves the cost.
- **U3. Remove the legacy code**: the non-threaded parser and every other dead or old path.
- **U4. Python uses nanobind**, not pybind11.
- **U5. The new name is docling-pdf.**
- **U6 and U7. Small, reviewed steps.** The work runs in sized steps that a fresh reader can resume from the
  ledger, with at most two helpers at a time, serial commits on one branch, and an independent review before the
  next step (section 13).
- **U8. Pages are numbered from 1** on every surface, in every language (section 6).
- **U9. Rust soon**, and other languages later, without retrofitting.

U1, U2 and U9 together are why the C interface came first and every other language sits on it (L6).

## 2. The layers and the one stable boundary

The layers, bottom up (also in [AGENTS.md](../../AGENTS.md)):

1. the native core in C++ (`src/parse/`, `src/render/`, `src/edit/`, `src/engine/`): internal, may change freely;
2. the C interface (`include/docling_pdf.h`, implemented in `src/capi/`): **the one stable boundary**;
3. the header-only C++ SDK on the C interface (`include/docling_pdf.hpp`);
4. the Python module on the C++ SDK (nanobind, `src/python/`) and the package `docling_pdf/`;
5. the Rust crates on the C interface (`rust/docling-pdf-sys/`, `rust/docling-pdf/`).

The command line in `app/` is a client of the library, not a layer of it (section 11).

**Why the C interface first (L6).** The first plan had no C interface (L2). It was reversed before any code: if the
C++ SDK came first, it would use things that cannot cross a C boundary (exceptions, templates, standard containers,
shared ownership), and a C layer added later would need a retrofit. With the SDK written only against the C
interface, every language reaches the same entry points, the uniform API follows from the structure, and one
prebuilt library works across compilers and standard libraries. nanobind binds the public C++ SDK classes, never
the core (L7). No binding has a private path to the core.

**One export rule.** The shared library exports `dpdf_*` and nothing else; a check tests it. One exported entry is
not API: the private render export, an unsupported diagnostic for the render references and
`scripts/inspect_rendering.py` (L158, L189). See [spec §1.6](../api/spec.md#16-abi-evolution).

**Names.** The package is `docling-pdf` (import `docling_pdf`). C uses `dpdf_*` for functions and types and
`DPDF_*` for constants. C++ uses `namespace docling_pdf`. The crates are `docling-pdf-sys` and `docling-pdf`. The
editor class is `PdfEditor` in every language (L10). In the interface layer (the C++ header, `src/capi/`,
`src/python/`), functions, members and parameters are snake_case and types are CamelCase; the core keeps its own
style (L372). The plan's name table is [plan §2](standalone-multilanguage-bindings.md#2-names-u5).

**One API across C, C++, Python and Rust.** [The specification](../api/spec.md) lists every public type, call,
parameter, default, error and lifetime rule once, with one row per language. Each language uses its own idioms on
top of the same calls: C++ exceptions, Python properties and enums, a Rust `Result` with one error type. Every API
change reaches all four languages, the spec and the conformance tables in the same change (section 12). The
project also keeps one way per operation, with the arguments checked once, at the C interface.

## 3. ABI rules, errors and statuses

**How the interface grows.** Within one 0.x minor (and within ABI 1 from 1.0 on), the surface grows only by new
functions and by members appended to the three caller-filled input structs. Each input struct starts with
`struct_size`, so an older caller's smaller struct is refused and a newer caller's larger one is read up to what the
library knows (L244). Value sets the library returns may gain values, so every binding accepts a number it does not
know; value sets a caller passes may gain values, and an older library refuses a new one as an invalid argument
(L244, L252). Tables and JSON reads grow by new fields and keys only. The rules are in
[spec §1.6](../api/spec.md#16-abi-evolution).

**Why so few structs.** The only public structs are the two fixed-width descriptors the library fills (column and
span) and the three editor input structs. Everything else is an opaque handle. This keeps the layout of the
interface out of the way of later growth.

**Classes of calls (L187, L253).** Every public C item is *core* (the parser and the core edits), *shim* (needed by
`docling_pdf.compat.pypdf`) or *provisional* (the editor's long tail). Core and shim items freeze with ABI 1;
provisional items may still change after it, but a provisional C function changes its parameters only under a new
name, so an old caller fails to link instead of passing wrong arguments. The owner's rule: what a pypdf-shim user
could expect to work must work in the first release; obscure calls may wait.

**Versions and the freeze (L285, L290, L312).** The first release is `0.1.0`, a 0.x version, because the owner does
not want the ABI treated as final yet. `DPDF_ABI_VERSION` is 0 in every 0.x release and cannot tell two minors
apart, so the native library's file name carries the minor (`libdocling_pdf.so.0.1`), as other 0.x libraries do;
the system loader then refuses a library of another minor. A start-up check of the minor was considered and
dropped (L312). `1.0.0` freezes ABI 1. The ABI record of 0.1 in [docs/api/abi/](../api/abi/README.md) lists every
public function with its class; the check that fails on a change to a core or shim item comes with the freeze. The
user-facing promise is [stability.md](../stability.md).

**Errors.** Every C function returns a status code and catches every C++ exception; nothing throws across the
boundary or escapes a worker thread. Detail comes through an optional error out-parameter: a category (the status
code), a message, and a page number when it names a page. C++ and Python raise one exception class per category;
Rust has one error type with a kind, which is the Rust idiom. Messages are not frozen: callers tell errors
apart by category and page (L252). The table of codes is [spec §1.3](../api/spec.md#13-errors); the user view is
[status codes](../concepts/threads-errors-memory.md#status-codes).

Decisions behind the error model:

- **A page error does not end the run.** It is delivered in place of the page, with its 1-based number, and the
  run goes on; only a failure outside any page is fatal ([page errors](../concepts/threads-errors-memory.md#page-errors)).
- **A cancelled run ends quietly** with status OK; iteration simply stops (L60).
- **Out of memory is `INTERNAL`** everywhere, the editor included (L207).
- **Content switched off reads as `MISSING_CONTENT`**, never as an empty result, so "not asked for" and "empty"
  cannot be confused (plan §5).
- **PDF input is not trusted.** Each number a document declares is limited before the library allocates or loops on
  it, and an input over a limit is a typed error (`OVER_LIMIT`), not a crash. The owner allowed crash fixes before
  the first release but no new limits that docling-parse did not have (L188); the form nesting cap is 8 levels, sized
  so that the deepest case fits a 1 MB Windows thread (L255, L266). The other limits wait in the backlog.

## 4. Object model and ownership

The objects ([spec §4](../api/spec.md#4-source) to [§11](../api/spec.md#11-pdfeditor);
[documents and pages](../concepts/documents-and-pages.md)):

- `Source`: immutable input bytes and an optional password. One password preparation serves the parser and the
  editor (L190).
- `Parser`, `Run`, `PageRequest`, `PageResult`: the bulk front door. A parser loads documents; a run decodes the
  pages that its requests select, on worker threads.
- `PdfEditor`: the editing front door, for one document (section 8).
- `Page`: the immutable result of one page decode, the same type from both front doors.
- Tables and columns: the page content (cells, shapes, images, widgets, links, annotations, timings).
- `Image` (rendered pixels), `EncodedImage` (an image as the PDF stores it), `DocumentInfo` (a detached snapshot of
  the document-level data).

**Why a page is detached.** A page is finished before it is delivered: the worker decodes it, derives the word and
line cells, optionally renders it, moves what it keeps into the page's own storage, and destroys the decoder, the
PDF reader's objects and the one-page copy (plan §8). A page therefore holds no decoder, file handle or source
buffer, and outlives its run, parser, source and document. This is what makes pages safe to share across threads
and cheap to keep.

**Ownership.** Every handle is reference-counted, except the three caller-owned builders (request, render config,
error), which have one owner (L244). A view (a column, a span, image pixels, a message) is valid while its owner is
retained, and every binding that hands out a view retains the owner for the view's lifetime. So a column stays
valid after every other wrapper is gone. Rules: [spec §1.2](../api/spec.md#12-ownership).

**Zero copy (U2).** Page content is native storage, exposed through fixed-width column descriptors (pointer,
length, stride, type) that every binding reads in place (L10). The cell columns are strided views over the existing
cell structs, not a second contiguous copy, chosen after measurement (L57). Python sees
read-only `memoryview`s and NumPy can wrap them without a copy. What is not zero copy is said so in the spec: the
first read of a text column builds its index once, a Python text column becomes a new list of strings, and a render
converts the canvas into the image's pixels. Nothing is called zero copy without naming the allocation and its owner.

**What a page keeps, and when memory goes.** Page content lives while any page, table or column of it is retained;
the result queue is freed by cancel or the run's release; a document's parsed structure by `unload`. A page's eager
image is one buffer shared with every `Image` of it. The crop slot holds one more page image until it is released
or replaced (L194). The parser option `release_native_memory_every_n_pages` asks the allocator to return freed
memory to the system; it stayed as a public option in every language because it helps long, heavy documents
(L184). Details: [spec §1.4](../api/spec.md#14-threads-blocking-and-memory),
[memory and ownership](../concepts/threads-errors-memory.md#memory-and-ownership).

## 5. Threads

**Workers, and no promised order.** A parser decodes pages on its own worker threads. Pages arrive in the order they
finish; no order is promised for any thread count, within or across documents, and each result names its document
and page (L62). The owner's directive: random page access is not a feature of the parser. Only out-of-order
delivery gives full parallel efficiency, and that was the key design decision of docling-parse's threaded parser.
So `Parser` has no `page(n)`; a page is read by running a request for it. The editor is the stated exception: it
must read any page on request (L62). Conformance tests therefore compare results sorted.

**Runs.** One parser has at most one running run; a new run or a load is refused until it is over, and then the old
run is detached, not released (L62). Two requests of one run may not select the same page. `max_pending_results`
bounds the finished pages waiting for the consumer, so a slow reader holds back the workers instead of filling
memory ([spec §6.2](../api/spec.md#62-runs)).

**Cancellation.** `cancel` and `cancel_document` may be called from any thread, also while another thread waits in
`next`, and the waiting call wakes. Queued pages are dropped at once; a page a worker already started finishes and is
discarded. A page cannot be interrupted once it starts: cooperative cancellation inside a page, timeouts and
per-page budgets were left out of the first release (plan §16).

**What is thread-safe.** A parser and its runs are used by one thread at a time (cancel excepted). A delivered page
is read-only: any number of threads may read and render one page at once, at any scale; the one mutable part, the
crop slot, takes a lock. These guarantees are checked under the data-race checker. An editor may be called from any
thread; its calls take one lock and run in turn. The log level, log callback and asset folder are process-global
and are set at start-up. The full list is [spec §1.4](../api/spec.md#14-threads-blocking-and-memory) and
[spec §1.7](../api/spec.md#17-process-state); the user view is
[who may call what](../concepts/threads-errors-memory.md#who-may-call-what).

**Python and threads.** The binding releases the interpreter lock around native work and serialises the calls on
one parser. Log records from workers go to a bounded queue and are delivered on a calling thread, so a worker never
waits for Python (L60). Free-threaded Python wheels are not built (L10).

## 6. Pages are 1-based

Every page number a user sees is 1-based: inputs, outputs, selections, insertion positions, destinations and errors,
in every language (U8, L8). The engine's 0-based offsets are converted once, at the C interface. There is no page-0
or minus-one sentinel: the end of a run is a state, and "this error names no page" is a flag. Table rows stay
0-based, as arrays do in each language. An integer page in a PDF destination is read as a 0-based index in the
file and reported 1-based (L114).

The one 0-based exception is `docling_pdf.compat.pypdf`, because it mirrors pypdf, whose `pages[0]` is the first
page (L10). See [spec §1.1](../api/spec.md#11-numbering) and
[pages are numbered from 1](../concepts/documents-and-pages.md#pages-are-numbered-from-1).

## 7. Parsing, decoding and rendering options

**Decode options are per request**, not per parser, so one run can parse some pages and render others
([spec §6.1](../api/spec.md#61-requests)). A page keeps what its request computed: char, word and line cells always,
shapes unless switched off (a measured opt-out, L69), the render closure when `renderable`, the stored image bytes
when `keep_image_bytes`. The two row caps `max_num_lines` and `max_num_bitmaps` work, because the old API already
promised them (L188). Text folds (ligatures, odd spaces and quotes) are always applied, as in docling-parse.

**Render options are per call.** A `RenderConfig` gives a scale or a canvas size, a crop and the pixel format. A
request may carry an eager render config, which the worker renders before it delivers the page, so rendering runs in
parallel with decoding. There is no public render context: each render builds its own caches, which costs about what
a warm worker saves after the first render of the process (L62, L80). A crop is native and renders the page only on
a slot miss, so many crops of one page at one scale are cheap, as in 7.28.0 (L194).

**The render rule (L236, L242, L258).** For one page, one scale and one set of options, every route gives the same
pixels: rendered eagerly or later, by scale or by a canvas of the same size, cut from the eager image, the crop slot
or a new render. Each image is decoded for the scale it is drawn at, by one rule. Where docling-parse 7.28.0 gave
different pixels by route, or a case was in doubt, the pixels follow what is closer to pdfium. This changed some
pixels against 7.28.0 on purpose; the spec lists the cases ([spec §7](../api/spec.md#7-page)).

**Coordinates (L197, L202).** A parsed page reports every position in its page frame: PDF user space turned by
`/Rotate` and moved so that the chosen page box starts at (0, 0). Document-level destination points use the crop
box. The editor reads and writes raw PDF user space. Each page converts between the two. See
[spec §1.11](../api/spec.md#111-coordinates). The user guide is [rendering](../concepts/rendering.md).

## 8. The editor

`PdfEditor` is docling-parse's native editor made public through the C interface, and the one editor class in every
language (L5, L10). Its design ([spec §11](../api/spec.md#11-pdfeditor), [the editing guide](../editing.md)):

- **One document, one lock.** An editor reads the current document: the opened file until the first edit, then its
  own copy. Every call takes the editor's lock. No two editors share a PDF reader; what passes between them is a
  `Source`.
- **`page(n)` returns the parser's `Page`**, decoded under the lock and detached from the editor, so it stays valid
  while the editor edits and after it is gone. For an unedited document it equals the parser's page.
- **Page views go stale.** A page view used after the editor's page list changed fails with `STALE_HANDLE` instead
  of reading the wrong page.
- **Compatibility behaviours are parameters** (`strict`, `read_only`, an outline item for appended pages, and
  others), so no adapter needs private API (plan §7.1).
- **Semantics that lived only in Python moved native**, so C++ and Rust users get them: password preparation
  (SASLprep, with a vendored normalizer, L110), safe file replacement in `write_to_path`, the table-of-contents
  layout and XMP encoding (plan §7.2).
- **Inputs are typed where they are fixed** (outline items, the five form-field kinds, encryption) and JSON text
  with a published schema where they are large and still evolving (annotations, viewer preferences) (L111).
- **Unencrypted output is reproducible**: the trailer ID is derived from the content, so the same edit gives the
  same bytes (L332).
- **The long tail is provisional** (section 3).

In Python, `docling_pdf.PdfEditor` is the native editor plus a few idioms: file-like sources, `write` to a stream,
Pillow images, colour strings (L219). The older second Python editor was removed (L184). `compat.pypdf` keeps
`PdfReader` and `PdfWriter` as a frozen pypdf subset over the one editor, because dropping them would have lost
behaviour users rely on (L5). Known edge cases, such as a refused first edit that marks the document modified, are
in [behavior to know about](../editing.md#behavior-to-know-about).

## 9. The bindings

**C++ SDK** ([spec §1.8](../api/spec.md#18-c-sdk), [C++ usage](../usage/cpp.md)). Header-only, C++20, over
`docling_pdf.h` and the standard library. Copying a wrapper retains, destroying it releases; `Parser`, `Run` and
`PdfEditor` are move-only. Each status becomes an exception of its category's type, converted on the SDK's side.
Columns retain their owner. A borrowed span or string view cannot be taken from a temporary (the overloads are
deleted), so the common dangling-view mistake does not compile. The SDK checks the ABI number on first use.

**Python** ([spec §1.9](../api/spec.md#19-python), [Python usage](../usage/python.md)). nanobind, not pybind11
(U4, the owner's choice). The module binds the C++ SDK
classes one to one under their C++ names; an O(1) accessor without side effects is a property. Columns are
read-only `memoryview`s that keep their owner alive. The interpreter lock is released around native work. Pillow
is an optional extra, `docling-pdf[pil]`, needed only to turn images into PIL images and for the editor's image
import (L374); the package has no required dependency. The wheels use the stable Python ABI from 3.12 on, plus one
wheel for 3.11, so a release has ten wheels and stays within PyPI's project size limit for longer (L332).

**Rust** ([spec §1.10](../api/spec.md#110-rust), [Rust usage](../usage/rust.md)). `docling-pdf-sys` holds committed
bindgen output; `docling-pdf` is the safe crate. `Clone` retains, `Drop` releases, every fallible call returns a
`Result`, and ownership makes a closed handle impossible. Pages, tables and images are `Send + Sync`; a parser and
its run are `Send`, and a `Canceller` cancels from another thread. Enums are non-exhaustive, so a new value does not
break a `match`. The workspace has no third-party dependencies and supports Rust 1.75. The crates are not on
crates.io yet and link a library found through `DOCLING_PDF_LIB_DIR`
([installation](../getting_started/installation.md#rust)).

## 10. What was removed, and the compatibility breaks

**docling-core and Pydantic at run time (U2, L3).** The parser no longer builds `SegmentedPdfPage` objects. Pages
are column tables that Python reads in place. docling-pdf does not own docling-core compatibility: an adapter to
docling-core, if Docling wants one, lives on the Docling side, and docling-pdf's duty is stable, documented and cheap
accessors (L3, L10). docling-core stays only as a development dependency of the tests: the parse regression reads
the unchanged docling-parse reference data through it, with upstream's comparator, so the comparison is the same one
upstream runs (L363).

**The legacy parser facade (U3, L4).** The non-threaded `DoclingPdfParser`, its `PdfDocument`, the native random-access
decoder cache and `plib::parser` were deleted right after the planning step. Docling no longer used them, and they
were a second way to parse. To inspect one page, use the editor's `page(n)`.

**The pybind11 module** and its raw decoder bindings went once the nanobind module covered everything (U4).

**The old apps.** `parse`, `render`, `analyse`, `parse_fonts` and `page_images`, with the naive renderer, were
deleted (L10). `run_scaling` stayed as the native benchmark driver and was moved onto the public C++ SDK (L189).
`visualize.py` went with docling-core. A new command line was written later on the public API (section 11).

**Compatibility breaks and why.** The details and code examples are in the
[migration guide](../migration/docling-parse.md#what-changes).

| Break | Why |
|---|---|
| New package and import name, no `docling_parse` alias | the rename (U5); an alias would hide which library runs |
| Python 3.11 or newer | the owner dropped 3.10, as Docling does (L184) |
| Pages are column tables, not `SegmentedPdfPage` | no Pydantic and no copies at the boundary (U2) |
| No random page access in the parser; pages in completion order | parallel efficiency (L62) |
| Every page number 1-based, also in the editor's destinations and labels | one rule everywhere (U8) |
| One error family with one class per category | the same categories in all four languages (spec §1.3) |
| Log level set once per process; default `error`, not `fatal` | process-global logging; failures should be visible (L60) |
| Importing no longer changes the process locale | numbers are read the same under any locale (plan §13.3) |
| `DOCLING_PARSE_*` variables become `DOCLING_PDF_*` | the rename (U5) |
| `PdfEditor.annotations` gone; reads are typed tables or JSON text | one `DocumentInfo` reader and one form source (L160, L111) |
| `PdfReader`/`PdfWriter` move to `docling_pdf.compat.pypdf` | the pypdf surface is a frozen shim, separate from the API (L5) |
| Some render pixels differ from 7.28.0 | the render rule: same pixels on every route, closer to pdfium (L258) |
| Pillow is optional | no required dependency (L374) |
| No build against qpdf 10 (RHEL 9) | the system-library target is RHEL 10 (plan §13.4) |

## 11. Build, packaging and platforms

**Build** ([building](../development/building.md)). CMake. The engine is a header-only internal target; the shared
library exports only the C interface; Python is an optional part, so the core, the C interface and the C++ tests
build without Python. Windows builds with MSVC and the shared runtime (L10).

**Bundled by default, system libraries by choice (L11, L12).** Every dependency is bundled by default, and each has
its own switch to use the system copy, so a distribution can avoid bundling what it ships. The target is RHEL 10
with its qpdf 11.8. Blend2D (a pinned fork) and the JBIG2 decoder are always bundled. What the older system qpdf
cannot process is not tested against it (L338). See
[the system-library build](../development/building.md#the-system-library-build).

**Assets.** The 23 MB asset folder (character maps, encodings, font metrics, glyph lists) is found without Python:
by API, by `DOCLING_PDF_RESOURCES`, beside the library, or under `share/docling-pdf/` in a native install
([spec §1.7](../api/spec.md#17-process-state)).

**Locale.** No call changes the process locale; numbers in PDFs are parsed the same under any locale (plan §13.3).

**Distribution (L288, L332).** Wheels on PyPI for Linux (glibc, x86-64 and ARM64), macOS 14 or newer on Apple
silicon, and Windows (x86-64 and ARM64); macOS on Intel is not shipped. A native install tree with a per-minor
library name, a CMake package and a pkg-config file. A source release that builds offline, and release archives on
GitHub. Free-threaded wheels, crates.io and system packages come later. See
[installation](../getting_started/installation.md) and [releasing](../development/releasing.md). Releases and the
publishing workflow were frozen until the last of the four upstream pull requests was merged (L369).

**The command line** ([usage](../usage/cli.md)). The `docling-pdf` command ships with the packages (L285). It is
experimental: its commands, options and output names may change in any release, also a patch release
([stability](../stability.md#the-command-line-is-experimental)). Its batch mode uses one parser and groups files by
page count and size, from measurements (L323).

## 12. Verification

**Conformance in every language** ([spec §10](../api/spec.md#10-conformance),
[conformance tests](../development/testing.md#conformance-tests)). One set of shared tables runs through C, C++,
Python and Rust, so every language is checked against the same rows. A row stays shared when it checks the
interface (a verb, a status, a password, or the first row of its shape); the rows that only check computed values
run in C only, in the `*_output.tsv` tables (L376). The fixture files and tables live in the regression dataset
on Hugging Face, fetched with `cmake/conformance_fixtures.cmake`; only their generator,
`tests/conformance/make_fixtures.py`, is in git (L376). A plain-C consumer compiles the installed header with a C
compiler, which guards that the boundary stays C.

**The regression corpus is the oracle** ([tests/README.md](../../tests/README.md),
[maintainer procedure](../development/maintainers.md)). The reference data in the regression dataset decides text,
images and renders. A reference is never skipped, regenerated or edited to make a test pass, and a change that alters
output lists the pages that change and why ([ground truth](../../CONTRIBUTING.md#ground-truth),
[rendering changes](../../CONTRIBUTING.md#rendering-changes)). Before the upstream fixes were ported, a delta report
compared every page against 7.28.0, with a pdfium reference for each difference, and the owner accepted the report (L248, L261,
L267).

**Memory and data-race checks** ([testing](../development/testing.md#memory-data-race-and-fuzz-checks)). Builds with
the memory, undefined-behaviour and leak checkers, a data-race build, and a fuzz program on the C interface are run
by hand before a release. Their findings are information for later work, not release blockers (L362). Each guard
against hostile input has a small hostile file that fails without it.

**Performance.** There are no fixed performance gates (L45). The early threshold idea (Python at 85 % of native) was
dropped, because measuring the legacy Python path made no sense: the comparison runs on the finished path, with
docling-core gone (L46). Results are published per dataset and machine in
[performance benchmarks](../performance_benchmarks.md). Tests that measure time or memory are in
`tests/test_measured_*.py`, which the automated checks do not run (L349).

**Rules of the work.** A step fixed only what it introduced, what blocked it, and critical bugs; everything else went
to the backlog (L42). Verification was proportional to the claim (L40). Every fix comes with a test that fails
without it.

## 13. How the work was run

The port followed one plan and a decision ledger that recorded every decision with its reason, so the work could be
resumed by a fresh reader. Each step had an independent review before the next began, and larger steps also had
external reviews, whose findings were checked before they were applied. The owner made the scoping decisions, and
the ledger marks which decisions were the owner's.
The result was delivered as four stacked pull requests on upstream docling-parse (#525 to #528), squash-merged into
`main` bottom-up: first upstream's preparation, then the library, then the runtime fixes, then the command line,
the distribution and this archive (L367, L369). The working records (the full ledger, the plan revisions and the
step reports) are in [archive/planning-archive.zip](archive/planning-archive.zip), and every file of the planning
folder is in the git history of the fork branch `docling-pdf` before the compression.
