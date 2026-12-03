# Docling PDF

[![PyPI version](https://img.shields.io/pypi/v/docling-pdf)](https://pypi.org/project/docling-pdf/)
[![PyPI - Python Version](https://img.shields.io/pypi/pyversions/docling-pdf)](https://pypi.org/project/docling-pdf/)
[![uv](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/astral-sh/uv/main/assets/badge/v0.json)](https://github.com/astral-sh/uv)
[![Pybind11](https://img.shields.io/badge/build-pybind11-blue)](https://github.com/pybind/pybind11/)
[![Platforms](https://img.shields.io/badge/platform-macos%20|%20linux%20|%20windows-blue)](https://github.com/docling-project/docling-pdf/)
[![License MIT](https://img.shields.io/github/license/docling-project/docling-pdf)](https://opensource.org/licenses/MIT)

Simple package to extract text, paths and bitmap images with coordinates from programmatic PDFs. This package is used in the [Docling](https://github.com/docling-project/docling) PDF conversion. docling-pdf is a fork of [docling-parse](https://github.com/docling-project/docling-parse).

## Quick start

Install the package from PyPI:

```sh
pip install docling-pdf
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
        print(result.page_number, result.error)  # a dp.UnknownError; result.page raises it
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

### Decode and content configs

Page parsing takes two public configs:

- `DecodeConfig`: how to compute pages. This is fixed when a document is opened.
- `ContentConfig`: what to keep or materialize per page. This can be overridden per page.

Duplicate removal is enabled by default. It removes exact overprints across
the page and nearby same-line copies before building words and lines. The
distance tolerance scales with glyph width so adjacent repeated letters in
very small text survive. Set `DecodeConfig(do_remove_duplicate_cells=False)`
to preserve repeated drawing passes at every cell level.

After construction, repeated words and lines at nearly the same position are
also removed. Full text and font must match, clipping must be compatible, and
the corresponding rotated corners must be closer than 0.5 pt and 10% of the
smaller box dimension. A partial text match or overlapping boxes alone do not
qualify. These passes can remove shifted copies separated by other lines that
the character pass leaves in place.

This option is independent of `do_sanitization`. It changes extracted cells;
the PDF's rendering instructions are preserved.
The native CLI option to preserve copies is `--do-remove-duplicate-cells=false`.

### Clipped text

Some producers fit long text into a table cell by clipping it to the cell's
box (`q <cell> re W n ... Q`): the page shows the part that fits, the text
layer keeps the whole string. Every char, word and line cell carries the
bounding box of the clip it was painted under as `clip_bbox` (`None` when
nothing clipped it), so a consumer can tell which cell a hidden tail belongs
to. Two glyphs under different clips, of which one is cut by its clip, never
join into one word or line. Clip paths are tracked even when shapes are
skipped; `DecodeConfig(keep_clips=False)` turns that off.

### v7 -> v8 migration

v8 renames the package (docling-parse is now docling-pdf), moves the pypdf
compat classes, and drops some legacy API and platforms:

- install `docling-pdf` instead of `docling-parse`
- `import docling_parse` -> `import docling_pdf`; every module moves with it,
  for example `docling_parse.pdf_parser` -> `docling_pdf.pdf_parser`
- `PdfReader` and `PdfWriter` moved to `docling_pdf.compat.pypdf`, and the
  `pdf_reader` and `pdf_writer` modules are gone:
  old `from docling_parse import PdfReader, PdfWriter` -> `from docling_pdf.compat.pypdf import PdfReader, PdfWriter`
- the font override variables `DOCLING_PARSE_FALLBACK_FONT`,
  `DOCLING_PARSE_CJK_FALLBACK_FONT` and `DOCLING_PARSE_ARABIC_FALLBACK_FONT`
  are now `DOCLING_PDF_FALLBACK_FONT`, `DOCLING_PDF_CJK_FALLBACK_FONT` and
  `DOCLING_PDF_ARABIC_FALLBACK_FONT`; the old names are ignored
- importing docling-pdf no longer changes the process locale: v7 switched
  `LC_NUMERIC` to `"C"` at import under a comma-decimal locale, v8 leaves it
  as it is and parses numbers the same under any locale
- `DoclingThreadedPdfParser.has_tasks()` and `get_task()` are gone; iterate
  over `iterate_results()` instead. Page-error messages name the 1-based page
  (`"Error decoding page 1 of …"`), as `page_number` already did
- the non-threaded `DoclingPdfParser` and its `PdfDocument` (random page
  access) are gone: parse with `DoclingThreadedPdfParser` (or the new
  `docling_pdf.Parser` below), inspect single pages with `PdfEditor`
- `visualize.py` is gone; from a checkout, `scripts/inspect_rendering.py`
  renders a page with its boxes
- Python 3.11 or newer is required (v7 supported 3.10)
- building against qpdf 10 (RHEL 9) is no longer supported; the system-library
  build targets RHEL 10 (qpdf 11.8 or newer)

There is no `docling_parse` alias: old imports fail with `ModuleNotFoundError`.

### v6 -> v7 migration

The main API break in v7 is that the old public `DecodePageConfig` selection
flags were split into two concerns:

- `DecodeConfig`: compute-time tuning only
- `ContentConfig`: what to skip, compute, or materialize per page

In practice:

- open-time `decode_config` replaces the old per-page decode tuning
- per-page content selection now lives in `content_config`
- `materialize_bitmap_bytes` became `include_bitmap_bytes`
- threaded `page_materialization_config` became `page_content_config`

Typical migration examples:

- old `DecodePageConfig.keep_char_cells=True` -> `ContentConfig(char_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE)`
- old `DecodePageConfig.create_word_cells=True` without surfacing them everywhere -> `ContentConfig(word_cells_content_level=ContentLevel.COMPUTE)`
- old `materialize_bitmap_bytes=False` -> `ContentConfig(include_bitmap_bytes=False)`

One semantic change matters: `decode_config` is now fixed when the document or
threaded batch is opened. If you want richer page output later, override
`content_config` on `result.get_page(...)` instead. You can only materialize
entities the batch already computed.

### Parallel parsing (multi-threaded)

Parse one or more PDFs in parallel with backpressure:

```python
from docling_pdf.pdf_parser import (
    ContentConfig,
    ContentLevel,
    DecodeConfig,
    DoclingThreadedPdfParser,
    ThreadedPdfParserConfig,
)

parser = DoclingThreadedPdfParser(
    parser_config=ThreadedPdfParserConfig(
        loglevel="fatal",
        threads=4,
        max_concurrent_results=32,
        page_content_config=ContentConfig(
            word_cells_content_level=ContentLevel.COMPUTE,
            line_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
        ),
    ),
    decode_config=DecodeConfig(),
)

doc_key = parser.load("doc_a.pdf", page_numbers=[1, 3, 5])
print(doc_key, parser.page_count(doc_key), parser.scheduled_page_count(doc_key))

for result in parser.iterate_results():
    if not result.success:
        print(result.doc_key, result.page_number, result.error_message)
        continue

    # Batch decode kept word cells in C++, but did not materialize them by default.
    page = result.get_page(
        ContentConfig(
            word_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
            line_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
        )
    )
    print(
        result.doc_key,
        result.page_number,
        len(page.word_cells),
        result.timings.total_s,
    )
```

For threaded parse-and-render workloads, set
`ThreadedPdfParserConfig.render_config` and use `result.get_image()`,
`result.get_image(scale=...)`, or `result.get_image(canvas_size=...)`.

Call `parser.cancel(doc_key)` before or during iteration to discard that
document's pending pages and unread results. The call returns `None` immediately
after removing work from the queue. Workers finish pages they already claimed in
the background and discard their results. Iteration ends as soon as the batch
has no results left to deliver.

After consuming any remaining results, call `unload()` or `unload_all()`.
These calls wait for running workers while other Python threads can continue.
Use `all_scheduled_work_completed()` to check whether all results have been
consumed or discarded and the workers have already exited. The check does not
start the batch; `iterate_results()` does. Destroying the parser discards queued work and
unread results across the batch and joins the workers.

## PDF reading and editing

Use `PdfEditor` for PDF inspection, text extraction, editing and output.
Its methods take named arguments and one-based page numbers.

```python
from docling_pdf import PdfEditor, PdfExtractionMode

with PdfEditor(source="document.pdf") as editor:
    print(editor.page_count(), editor.metadata.get("Title"))
    print(editor.extract_text(page_no=1, extraction_mode=PdfExtractionMode.LAYOUT))
    editor.rotate_page(page_no=1, angle=90)
    editor.write(target="changed.pdf")
```

`PdfEditor(source=..., password=..., strict=..., read_only=..., preserve_page_labels=...)` sets how the
document is opened; `page(page_no=...)`, `info()` and `source()` give the parser's page, document information and
source for the current state, and `encrypt(...)` protects the output. The
[editing guide](./docs/editing.md#opening-options-and-native-access) lists these and the other keyword options.

For existing pypdf applications, `PdfReader` and `PdfWriter` in `docling_pdf.compat.pypdf` support a subset
of pypdf workflows, including zero-based `pages` sequences. See the
[editing guide](./docs/editing.md) and its
[pypdf migration section](./docs/editing.md#migrate-from-pypdf).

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
host. Run with `loglevel="info"` to see which file was chosen for each font.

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
