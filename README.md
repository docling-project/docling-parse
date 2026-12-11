# Docling PDF

[![PyPI version](https://img.shields.io/pypi/v/docling-pdf)](https://pypi.org/project/docling-pdf/)
[![PyPI - Python Version](https://img.shields.io/pypi/pyversions/docling-pdf)](https://pypi.org/project/docling-pdf/)
[![uv](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/astral-sh/uv/main/assets/badge/v0.json)](https://github.com/astral-sh/uv)
[![nanobind](https://img.shields.io/badge/build-nanobind-blue)](https://github.com/wjakob/nanobind)
[![Platforms](https://img.shields.io/badge/platform-macos%20|%20linux%20|%20windows-blue)](https://github.com/docling-project/docling-pdf/)
[![License MIT](https://img.shields.io/github/license/docling-project/docling-pdf)](https://opensource.org/licenses/MIT)

Simple package to extract text, paths and bitmap images with coordinates from programmatic PDFs. This package is used in the [Docling](https://github.com/docling-project/docling) PDF conversion. docling-pdf is a fork of [docling-parse](https://github.com/docling-project/docling-parse).

## Quick start

Install the package from PyPI:

```sh
pip install docling-pdf
```

### From the shell

The package puts the `docling-pdf` command on `PATH`
([experimental](#command-line-tool-experimental)):

```sh
docling-pdf text report.pdf                         # the text of every page, to stdout
docling-pdf table report.pdf --kind word_cells      # every word with its box, as TSV
docling-pdf render report.pdf --scale 2 -o pages/   # pages/report-1.png, pages/report-2.png, ...
docling-pdf text pdfs/ --recursive -o out/          # a folder: one .txt per PDF under out/
```

### The native API (preview)

`docling_pdf.Parser` is the new parser API, the same in C, C++ and Python
([spec](./docs/api/spec.md); unfrozen until docling-pdf v1). It runs requests
for pages on worker threads and yields each page as it completes: **no order is
promised**, and every result names its document and page. The parser has no
random-access page reader by design: a page is read by running a request for
it, which keeps every worker busy.

A whole document:

```python
import docling_pdf as dp

with dp.Parser(threads=4) as parser:
    doc = parser.load(dp.Source.from_file("doc_a.pdf"))  # load errors: dp.DamagedError, dp.PasswordError, ...
    for result in parser.run([dp.PageRequest.all(doc)]):
        if result:
            words = result.page.cells(dp.CellKind.word_cells)
            print(result.page_number, words.text())
```

Selected pages through requests (1-based; one run may hold several requests,
but no two may select the same page), and a page error, which does not stop
the run:

```python
run = parser.run([
    dp.PageRequest.pages(doc, [1, 3, 5]),
    dp.PageRequest.range(doc, 7, 9, renderable=True),  # these pages can be rendered
])
for result in run:
    if not result:
        print(result.page_number, result.error)  # e.g. a dp.DamagedError; result.page raises it
        continue
    if result.page.is_renderable:
        pixels = result.page.render(2.0).pixels  # (height, width, 4) RGBA memoryview
```

Columns are zero-copy, read-only `memoryview`s that keep their page alive, so a
column survives an early `break`; leaving the `with` block cancels the run and
releases it:

```python
with parser.run([dp.PageRequest.all(doc)]) as run:
    for result in run:
        if result:
            x0 = result.page.cells(dp.CellKind.word_cells).r_x0
            break
parser.unload(doc)
print(list(x0))  # np.asarray(x0) is zero-copy too
```

`run.cancel()` may be called from another thread while one iterates; the
iteration then simply stops. Log records go to stderr at level ERROR by
default; `dp.set_log_callback(fn)` delivers them to `fn(level, message)` on the
calling thread when a docling-pdf call returns.

### Page request options

What a page computes is set per request, on `PageRequest.all`, `pages` and
`range`: `keep_char_cells`, `create_word_cells`, `create_line_cells`,
`keep_shapes`, `keep_bitmaps`, `keep_clips`, `keep_image_bytes`,
`page_boundary`, `keep_glyphs`, `char_normalization`, `apply_actual_text`,
`detect_occluded_text` and `remove_duplicate_cells`. There is no separate
content config: a page holds what its request computed.

Duplicate removal is enabled by default. It removes exact overprints across
the page and nearby same-line copies before building words and lines. The
distance tolerance scales with glyph width so adjacent repeated letters in
very small text survive. Pass `remove_duplicate_cells=False` to a request
to preserve repeated drawing passes at every cell level.

After construction, repeated words and lines at nearly the same position are
also removed. Full text and font must match, clipping must be compatible, and
the corresponding rotated corners must be closer than 0.5 pt and 10% of the
smaller box dimension. A partial text match or overlapping boxes alone do not
qualify. These passes can remove shifted copies separated by other lines that
the character pass leaves in place.

This option changes extracted cells; the PDF's rendering instructions are
preserved. The native CLI option to preserve copies is
`--do-remove-duplicate-cells=false`.

### Clipped text

Some producers fit long text into a table cell by clipping it to the cell's
box (`q <cell> re W n ... Q`): the page shows the part that fits, the text
layer keeps the whole string. Every char, word and line cell carries the
bounding box of the clip it was painted under (`has_clip_bbox`, `clip_x0`,
`clip_y0`, `clip_x1`, `clip_y1`), so a consumer can tell which cell a hidden
tail belongs to. Two glyphs under different clips, of which one is cut by its
clip, never join into one word or line. Clip paths are tracked even when
shapes are skipped; `keep_clips=False` on the request turns that off.

### Hidden text

Every char, word and line cell says whether its glyphs leave ink on the page:
`visibility` is a `TextVisibility`, `painted` or the reason it is not
(`invisible` for text rendering mode 3, `clip_only` for mode 7, `clipped_out`,
`transparent`, `occluded` under a later opaque fill or image). Words and lines
never mix painted text with text that paints nothing. Hidden text is the cells
whose `visibility` is not `TextVisibility.painted`. Occlusion detection needs
the clip, so `keep_shapes` or `keep_clips`; `detect_occluded_text=False` on the
request turns it off. `intersects` with chars counts painted cells only.

### docling-parse 7.x -> docling-pdf 0.1 migration

docling-pdf 0.1 renames the package (docling-parse is now docling-pdf), moves
the pypdf compat classes, replaces the legacy Python parser, and drops some
legacy API and platforms:

- install `docling-pdf` instead of `docling-parse`
- `import docling_parse` -> `import docling_pdf`; every remaining module moves
  with it
- the legacy Python parser is gone: the `docling_pdf.pdf_parser` module
  (`DoclingThreadedPdfParser`, `DecodeConfig`, `ContentConfig`, `ContentLevel`,
  pages as docling-core `SegmentedPdfPage`) and the pybind11 module behind it.
  Parse with `docling_pdf.Parser` (above): its pages are column tables, and
  docling-core and pydantic are no longer dependencies
- the non-threaded `DoclingPdfParser` and its `PdfDocument` (random page
  access) are gone: inspect single pages with `PdfEditor`
- `PdfEditor.annotations` is gone: `info()` gives the language, XMP, outline
  and structure tree, `get_fields()` and the pages' widgets the form
- `PdfEditor` is the native editor plus a few Python conveniences (source
  forms, `open`, `write`, Pillow images, `encrypt`'s `allow_*` names,
  `"#rrggbb"` colours, `add_uri`, `remove_links`, `get_form_text_fields`).
  Page numbers are one-based and may be positional. Its reads are typed:
  `info()` tables (metadata, outline, destinations, page labels, attachments,
  encryption), JSON text (`get_fields()`, `get_object()`, `trailer`,
  `root_object`, a page view's `annotations`, `add_annotation`'s result) and
  `Rect` boxes. The 7.x dictionary reads (`metadata`, `outline`,
  `named_destinations`, `page_labels`, `encryption`, `permissions`,
  `attachments`, ...) are `PdfReader`'s and `PdfWriter`'s, also on an editor
  (`PdfReader(editor)`). `extract_text` and `PdfExtractionMode` ->
  `editor.page(n).text(TextMode.layout)`; `render_page` ->
  `editor.page(n, True).render(scale)`; `add_blank_page` ->
  `insert_blank_page(page_count() + 1, ...)`; `merge` -> `append(...,
  before_page_no=...)`; `loglevel=` is gone (`docling_pdf.set_log_level`)
- `docling_pdf.pdf_errors` is gone: `PdfEditor`, `PdfReader` and `PdfWriter`
  raise the `docling_pdf.Error` family, one class per category.
  `PdfPasswordError` -> `PasswordError`; `PdfLoadError` -> `DamagedError`,
  `IoError` or `PasswordError` by category; `PdfEditError` ->
  `InvalidEditError`, `InvalidArgumentError` or the category's class;
  `PdfUnsupportedError` -> `UnsupportedError`; `PdfStaleHandleError` ->
  `StaleHandleError`; `PdfWriteError` -> `WriteError`. Catch
  `docling_pdf.Error` for all of them
- `PdfReader` and `PdfWriter` moved to `docling_pdf.compat.pypdf`, and the
  `pdf_reader` and `pdf_writer` modules are gone:
  old `from docling_parse import PdfReader, PdfWriter` -> `from docling_pdf.compat.pypdf import PdfReader, PdfWriter`
- the font override variables `DOCLING_PARSE_FALLBACK_FONT`,
  `DOCLING_PARSE_CJK_FALLBACK_FONT` and `DOCLING_PARSE_ARABIC_FALLBACK_FONT`
  are now `DOCLING_PDF_FALLBACK_FONT`, `DOCLING_PDF_CJK_FALLBACK_FONT` and
  `DOCLING_PDF_ARABIC_FALLBACK_FONT`; the old names are ignored
- importing docling-pdf no longer changes the process locale: 7.x switched
  `LC_NUMERIC` to `"C"` at import under a comma-decimal locale, 0.1 leaves it
  as it is and parses numbers the same under any locale
- `visualize.py` is gone; from a checkout, `scripts/inspect_rendering.py`
  renders a page with its boxes
- Python 3.11 or newer is required (7.x supported 3.10)
- building against qpdf 10 (RHEL 9) is no longer supported; the system-library
  build targets RHEL 10 (qpdf 11.8 or newer)

There is no `docling_parse` alias: old imports fail with `ModuleNotFoundError`.

### v6 -> v7 migration

v7 split the old `DecodePageConfig` selection flags into an open-time
`DecodeConfig` (compute-time tuning) and a per-page `ContentConfig` (what to
skip, compute or materialize); `materialize_bitmap_bytes` became
`include_bitmap_bytes`. Both configs went with the legacy parser in docling-pdf 0.1.

### Parallel parsing (multi-threaded)

A `Parser` decodes the pages of one or more loaded documents on its worker
threads; `max_pending_results` bounds the finished pages waiting to be read
(backpressure). `release_native_memory_every_n_pages=n` (default 0, off) returns
freed memory to the system after every n-th page; it trims the whole process's
heap and helps mostly on long, heavy documents:

```python
import docling_pdf as dp

with dp.Parser(threads=4, max_pending_results=32) as parser:
    a = parser.load(dp.Source.from_file("doc_a.pdf"))
    b = parser.load(dp.Source.from_file("doc_b.pdf"))
    print(parser.page_count(a), parser.page_count(b))
    requests = [
        dp.PageRequest.pages(a, [1, 3, 5], create_word_cells=False),
        dp.PageRequest.all(b, renderable=True, eager=dp.RenderConfig(scale=2.0)),
    ]
    with parser.run(requests) as run:
        for result in run:
            if not result:
                print(result.document, result.page_number, result.error)
                continue
            lines = result.page.cells(dp.CellKind.line_cells)
            print(result.document, result.page_number, len(lines))
```

A renderable request with `eager=` renders each page on its worker;
`result.page.render(...)` renders a renderable page later, at any scale.
`result.page.crop(rect, scale)` cuts a region at any scale: at the eager scale
from the eager image, at another from one page image the page keeps for that
scale until `page.release_render_cache()` or the page is dropped.
`result.page.decoded_image(i)` decodes the page's `i`-th image (its `images()`
row) into RGBA pixels; `image.to_pil()` gives a Pillow image of any `Image`.
`run.cancel_document(doc)` drops one document's undelivered pages while the run
goes on with the others, and `run.cancel()` stops the run, also from another
thread. `parser.unload(doc)` frees a document once no run has its pages
outstanding; pages already returned stay valid. Leaving the `with` blocks
cancels the run and releases the parser.

## PDF reading and editing

Use `PdfEditor` for PDF inspection, text extraction, editing and output.
Its page numbers are one-based, by position or keyword, and so are the one or
two obvious arguments of about 20 calls (`rotate_page(1, 90)`,
`add_attachment(filename, data)`; [spec §1.9](./docs/api/spec.md)); other
arguments are named.

```python
from docling_pdf import PdfEditor, TextMode

with PdfEditor("document.pdf") as editor:
    print(editor.page_count())
    with editor.page(1) as page:
        print(page.text(TextMode.layout))
    editor.rotate_page(1, angle=90)
    editor.write("changed.pdf")
```

`PdfEditor(source, password=..., strict=..., read_only=..., preserve_page_labels=...)` sets how the
document is opened; `page(page_no)`, `info()` and `source()` give the parser's page, document information and
source for the current state, and `encrypt(...)` protects the output. The
[editing guide](./docs/editing.md#opening-options-and-native-access) lists these and the other keyword options.

For existing pypdf applications, `PdfReader` and `PdfWriter` in `docling_pdf.compat.pypdf` support a subset
of pypdf workflows, including zero-based `pages` sequences. See the
[editing guide](./docs/editing.md) and its
[pypdf migration section](./docs/editing.md#migrate-from-pypdf).

## Command-line tool (experimental)

`docling-pdf` is a shell binding of the [API](./docs/api/spec.md): each command is
an API call or object, each option a parameter's name and each value an enum member's name. **It is experimental:
there is no stability promise in v1, and commands, options and output names may change.**
`docling-pdf <command> --help` lists a command's options with the API name each sets.

`pip install docling-pdf` puts the command on `PATH` (it starts the binary `docling_pdf/docling-pdf` of the package,
which can also be called directly to save the Python start). A native build installs it with
`cmake -B build -DDOCLING_PDF_BUILD_PYTHON=OFF && cmake --build build && cmake --install build --prefix <prefix>`:
`<prefix>/bin/docling-pdf`, with the library and `pdf_resources` in `<prefix>/lib` (on Windows all in `bin`).

The examples run on `tests/data/cases/case_03.pdf` (two pages of a paper) copied to `report.pdf`.
Pages are 1-based everywhere (`--pages 1,3-5,9-`).

### Text and tables

```sh
$ docling-pdf text report.pdf --pages 2 | head -3       # Page.text to stdout, pages separated by a form feed
dolomarlstones (facies 1) at the base are succeeded by
(marly) bioturbated or graded laminated lime mud-
stones (facies 4 and 5) and the potential reservoir
$ docling-pdf text report.pdf --mode layout -o report.txt   # to a file, in layout mode
```

`table` writes one page table by its field names, a `page_number` column first. `--kind` picks the table
(`char_cells`, `word_cells`, `line_cells`, `shapes`, `images`, `widgets`, `hyperlinks`, `annotations`,
`timings`), `--fields` keeps some fields, and `--file-type jsonl` writes JSON lines instead of TSV:

```sh
$ docling-pdf table report.pdf --pages 2 --kind word_cells --fields text,x0,y0,x1,y1 | head -4
page_number	text	x0	y0	x1	y1
2	dolomarlstones	313.0015	693.331038113464	380.57582327999984	702.0593436
2	(facies	382.6789281399998	693.331038113464	411.1978668999997	702.0593436
2	1)	413.3009717599997	693.331038113464	422.7913445199997	702.0593436
$ docling-pdf table report.pdf --pages 2 --kind line_cells --fields text,x0,y0 --file-type jsonl | head -2
{"page_number":2,"text":"dolomarlstones (facies 1) at the base are succeeded by","x0":313.0015,"y0":693.331038113464}
{"page_number":2,"text":"(marly) bioturbated or graded laminated lime mud-","x0":313.0015,"y0":680.4055608734641}
```

`page` writes a page's geometry and every table as one JSON line per page, `geometry` the page boxes as a
table, `info` the document as one JSON object:

```sh
$ docling-pdf page report.pdf | jq -c '{page_number, words: (.word_cells | length)}'
{"page_number":1,"words":504}
{"page_number":2,"words":531}
$ docling-pdf geometry report.pdf | cut -f1-5
page_number	width	height	rotation	user_unit
1	576	756	0	1
2	576	756	0	1
$ docling-pdf info report.pdf --fields page_count,pdf_version
{"page_count":2,"pdf_version":"1.5"}
```

These reads write to stdout without `-o` or with `-o -`, so they pipe:

```sh
$ docling-pdf table report.pdf --kind line_cells --file-type jsonl -o - | jq -r .text | head -2
Table 1. Lower Muschelkalk Facies
Facies
```

### Rendering and images

```sh
$ docling-pdf render report.pdf --scale 2 -o pages/     # one RGBA PNG per page: pages/report-1.png, pages/report-2.png
$ docling-pdf images report.pdf --list                  # the images as a table; without --list, each as a PNG under -o DIR
```

`render` and `images` (without `--list`) write files, so they need `-o DIR` (made if missing).

### Many files

`text`, `table`, `page`, `geometry` and `render` take several files or folders (`--recursive`: their sub-folders
too) and write one output per input under `-o DIR`, mirroring the input tree; a file argument lands directly in
`DIR`. Each file's output is the single-file command's. A file that fails is reported with its path and skipped.

```sh
$ docling-pdf text pdfs --recursive -o out/
$ find out -type f | sort
out/pdfs/2024/c.txt
out/pdfs/a.txt
out/pdfs/b.txt
$ docling-pdf table report.pdf pdfs/a.pdf --kind line_cells -o tables/    # tables/report.tsv, tables/a.tsv
```

### Edits

The edits write `-o OUT` and never an input; only `--in-place` replaces the input. `append` and `remove-page`
refuse an encrypted input: `remove-encryption` first.

```sh
$ docling-pdf append report.pdf pdfs/a.pdf pdfs/b.pdf --pages 1 -o combined.pdf   # report.pdf, a.pdf, then b.pdf's page 1
$ docling-pdf info combined.pdf --fields page_count
{"page_count":4}
$ docling-pdf remove-page combined.pdf --pages 2 -o trimmed.pdf      # remove page 2 (--keep 1-2: keep pages 1-2)
$ docling-pdf remove-page combined.pdf --pages 1 --in-place          # replace combined.pdf
$ docling-pdf append report.pdf pdfs/a.pdf -o report.pdf
docling-pdf: invalid_argument: the output report.pdf is the input report.pdf (only an edit's --in-place may replace its input)
```

### Passwords

`--password TEXT` or `--password-file PATH` (the file's bytes, less one trailing newline) opens an encrypted
input. Here `locked.pdf` is `tests/conformance/encrypted.pdf`, user password `secret`:

```sh
$ docling-pdf text locked.pdf
docling-pdf: password: parsing of 1 from bytesio: invalid password
$ docling-pdf text locked.pdf --password secret
P1
$ docling-pdf remove-encryption locked.pdf --password-file pw.txt -o open.pdf
```

### Help, exit status and log lines

`docling-pdf --help` lists the commands; `docling-pdf <command> --help` lists a command's options with the API
name each sets; `docling-pdf --version` prints `docling-pdf 0.1.0 (ABI 0)`.

The exit status is the `dpdf_status` of the failure: 0 OK, 1 password, 2 damaged, 3 unsupported, 4 io, 5 unknown,
6 over_limit, 10 invalid_edit, 11 stale_handle, 12 write, 20 invalid_argument (also a wrong option), 21
missing_content, 22 closed. With several inputs it is the first failed file's.

```sh
$ docling-pdf text missing.pdf; echo $?
docling-pdf: io: could not open file: missing.pdf
4
$ docling-pdf text report.pdf --mode fancy; echo $?
docling-pdf: invalid_argument: --mode fancy: not one of layout|plain
20
```

By default `--log-level` is `fatal`, so a failure prints only the tool's one-line message on stderr;
`--log-level error`, `warning` or `info` bring the library's own log lines back.

### The `SegmentedPdfPage` names
`page` writes what docling-core's `SegmentedPdfPage` (7.28.0) held, under the API's names
(`docling-pdf page --help` has the same map):

| `SegmentedPdfPage` | Page JSON |
|---|---|
| `dimension` | `geometry`, plus `page_boundary` |
| `dimension.angle` | `geometry.rotation` |
| `dimension.boundary_type` | `page_boundary` (`crop_box` -> `crop`) |
| `dimension.crop_bbox` `{l,t,r,b,coord_origin}` (media, bleed, trim, art) | `geometry.crop` `{x0,y0,x1,y1}` |
| `dimension.rect` | none: `geometry.crop` |
| `textline_cells` | `line_cells` (`char_cells`, `word_cells` keep their names) |
| cell `rect.r_x0` ... `r_y3` | `r_x0` ... `r_y3` |
| cell `text_direction` | `left_to_right` (`true`/`false`) |
| cell `index`, `rgba`, `orig`, `confidence`, `from_ocr` | none (the row's position is its index) |
| `has_chars`, `has_words`, `has_lines` | the section is there or not |
| `bitmap_resources` | `images` (placements only; the pixels and bytes: `docling-pdf images`) |
| `shapes` `points` `[[x, y], ...]` | `shapes` `x`, `y` (two arrays) |
| shape `rgb_stroking` `{r,g,b}`, `rgb_filling` | `rgb_stroking_r`, `_g`, `_b`, `rgb_filling_r`, `_g`, `_b` |
| shape `index`, `parent_id`, `coord_origin` | none |
| `widgets` `rect`, `widget_text`, `widget_description`, `widget_field_name`, `widget_field_type`, `widget_field_flags`, `widget_appearance_state` | `widgets` `x0` ... `y1`, `text`, `description`, `field_name`, `field_type`, `field_flags`, `appearance_state` (plus `annotation`) |
| `hyperlinks` `rect`, `uri` | `hyperlinks` `x0` ... `y1`, `uri` (plus `annotation`) |
| `lines` | none |
| new | the cells' `x0` ... `y1`, `space_width`, `has_clip_bbox`, `clip_*`, `mcid`, `artifact_type`, `artifact_subtype`, `visibility`; the `annotations` and `timings` tables |

## System fonts

A PDF may name a font without embedding it. There is then nothing in the file
to draw with, and the renderer substitutes a face installed on the host --
which is why the same document renders differently on two machines, and why a
container with no fonts in it renders text as `.notdef` boxes ("tofu").

Install the usual desktop font packages for text, plus a CJK face for Chinese,
Japanese and Korean documents:

| | |
|---|---|
| Debian / Ubuntu | `fonts-dejavu-core fonts-liberation2 fonts-freefont-ttf fonts-urw-base35 fonts-noto-core fonts-noto-cjk` |
| Fedora / RHEL | `dejavu-sans-fonts liberation-sans-fonts urw-base35-fonts google-noto-sans-fonts google-noto-sans-cjk-fonts` |

On Fedora and RHEL take the packages **without** `-vf-` in the name. The
variable-font builds carry CFF2 outlines, which the pinned Blend2D cannot read;
such a file is still drawn, through FreeType and without shaping, but the
static build is the better path.

Three environment variables override what gets substituted. Each names a font
**file** (`.ttf`, `.otf`, `.ttc`), and each is tried before the built-in
candidate list -- a path that does not exist, or that neither Blend2D nor
FreeType can open, is skipped rather than fatal:

| Variable | Used for |
|---|---|
| `DOCLING_PDF_FALLBACK_FONT` | the general fallback, when a font name resolves to nothing |
| `DOCLING_PDF_CJK_FALLBACK_FONT` | requests for a CJK family (`/Batang`, `/SimSun`, `/MS Gothic`, ...) |
| `DOCLING_PDF_ARABIC_FALLBACK_FONT` | runs of Arabic script |

Setting them is also how a render is made reproducible across machines: pin the
same file everywhere and the substituted typeface stops being a property of the
host. Run with `docling_pdf.set_log_level(docling_pdf.LogLevel.info)` to see which file was chosen for each font.

## Performance Benchmarks

[`docs/performance_benchmarks.md`](./docs/performance_benchmarks.md) compares `docling-pdf` against the other widely used PDF packages on parsing and rendering, with the methodology and the commands to reproduce it.

The tooling behind it lives under [`scripts/benchmarking/`](./scripts/benchmarking/README.md):

Publish an existing run with `uv run python scripts/tools/update_performance_docs.py --performance-run-dir RUN`
(preview), then add `--apply` after review. Results are organized by dataset and CPU/setup;
publication enforces documentation and image size budgets before writing files.

- [`scripts/benchmarking/run_performance_benchmarking.py`](./scripts/benchmarking/run_performance_benchmarking.py): measure — thread-scaling sweeps and the cross-package comparison
- [`scripts/benchmarking/run_performance_eval.py`](./scripts/benchmarking/run_performance_eval.py): plot — per-page distributions, thread scaling, and per-package correlations
- [`scripts/benchmarking/run_performance_analysis.py`](./scripts/benchmarking/run_performance_analysis.py): drill down — replay the slowest pages with C++ stage timings
- [`scripts/benchmarking/run_quality_benchmarking.py`](./scripts/benchmarking/run_quality_benchmarking.py): compare quality — textual output and rendered pixels across PDF engines

## Development

### CXX

To build the parser, simply run the following command in the root folder,

```sh
rm -rf build; cmake -B ./build; cd build; make
```

### Python

To build the package, simply run (make sure [uv](https://docs.astral.sh/uv/) is [installed](https://docs.astral.sh/uv/getting-started/installation)),

```sh
uv sync
```

The latter will only work after a clean `git clone`. If you are developing and updating C++ code, please use,

```sh
# uv pip install --force-reinstall --no-deps -e .
rm -rf .venv; uv venv; uv pip install --force-reinstall --no-deps -e ".[perf-tools]"
```

or 

```sh
BUILD_THREADS=12 uv pip install --force-reinstall --no-deps -e ".[perf]"
```

To test the package, run:

```sh
uv run pytest ./tests -v -s
```

## Contributing

Please read [Contributing to Docling PDF](https://github.com/docling-project/docling-pdf/blob/main/CONTRIBUTING.md) for details.

## References

If you use Docling in your projects, please consider citing the following:

```bib
@techreport{Docling,
  author = {Docling Team},
  month = {8},
  title = {Docling Technical Report},
  url = {https://arxiv.org/abs/2408.09869},
  eprint = {2408.09869},
  doi = {10.48550/arXiv.2408.09869},
  version = {1.0.0},
  year = {2024}
}
```

## License

The Docling PDF codebase is under MIT license.
For individual model usage, please refer to the model licenses found in the original packages.

## LF AI & Data

Docling (and also docling-pdf) is hosted as a project in the [LF AI & Data Foundation](https://lfaidata.foundation/projects/).

### IBM ❤️ Open Source AI

The project was started by the AI for knowledge team at IBM Research Zurich.
