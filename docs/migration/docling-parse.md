# Migrating from docling-parse

docling-pdf is the successor of docling-parse. This page moves Python code from **docling-parse 7.x** to
**docling-pdf 0.1**. The parser is new: it gives pages as tables of columns instead of docling-core
`SegmentedPdfPage` objects, so parsing code changes. The editor (`PdfEditor`) and the pypdf-style classes keep
most of their calls.

<!-- not-final: versioning | "docling-pdf 0.1" names the first release; recheck the version named here at each 0.x minor and at 1.0 -->

## What changes

### The package

<!-- not-final: packaging | the package name, the Python versions and the system-library build target; recheck when 0.1.0 is published and with the packaging step (Q150) -->

- Install `docling-pdf` instead of `docling-parse`.
- `import docling_parse` becomes `import docling_pdf`; every remaining module moves with it. There is no
  `docling_parse` alias: an old import fails with `ModuleNotFoundError`.
- docling-core and pydantic are no longer dependencies.
- Python 3.11 or newer is required (7.x supported 3.10).
- The font override variables `DOCLING_PARSE_FALLBACK_FONT`, `DOCLING_PARSE_CJK_FALLBACK_FONT` and
  `DOCLING_PARSE_ARABIC_FALLBACK_FONT` are now `DOCLING_PDF_FALLBACK_FONT`, `DOCLING_PDF_CJK_FALLBACK_FONT` and
  `DOCLING_PDF_ARABIC_FALLBACK_FONT`; the old names are ignored.
- Importing docling-pdf no longer changes the process locale. 7.x switched `LC_NUMERIC` to `"C"` at import under a
  comma-decimal locale; 0.1 leaves it as it is and reads numbers the same under any locale.
- The log level is set once for the process with `docling_pdf.set_log_level(...)`; the parsers' and the editor's
  `loglevel=` arguments are gone. The default level is now `error` (7.x parsers defaulted to `"fatal"`), so the
  library's own error records appear on stderr. `docling_pdf.set_log_level(docling_pdf.LogLevel.fatal)` restores
  the quiet 7.x behaviour.
- `visualize.py` is gone; from a checkout, `scripts/inspect_rendering.py` renders a page with its boxes.
- Building against qpdf 10 (RHEL 9) is no longer supported; the system-library build targets RHEL 10 (qpdf 11.8
  or newer).

### The parser

- The `docling_parse.pdf_parser` module is gone: `DoclingPdfParser` and its `PdfDocument`,
  `DoclingThreadedPdfParser`, `ThreadedPdfParserConfig`, `PageParseResult`, `DecodeConfig`, `ContentConfig`,
  `ContentLevel`, and the pybind11 module behind them.
- Parse with `docling_pdf.Parser` ([Python usage](../usage/python.md)). It always works on worker threads; pages
  arrive in the order they finish. Its pages are column tables, not `SegmentedPdfPage`.
- `DecodeConfig` and `ContentConfig` become keyword arguments of the request (`PageRequest.all`, `pages`,
  `range`): `do_remove_duplicate_cells` is `remove_duplicate_cells`, `do_char_normalization` is
  `char_normalization`, `keep_glyphs`, `keep_clips`, `apply_actual_text`, `max_num_lines`, `max_num_bitmaps`
  and `min_visible_clip_extent` keep their names, and a `ContentLevel.SKIP` is a `keep_*`/`create_*` switch set
  to `False`. `boundary_type` is `page_boundary` (`PageBoundary.crop` or `media`) and `include_bitmap_bytes` is
  `keep_image_bytes`. There is no separate "materialize" step: a page holds what its request computed.
- `release_native_memory_every_n_pages` moves from `DecodeConfig` to `Parser(...)`, and `threads` and
  `max_concurrent_results` of `ThreadedPdfParserConfig` are `Parser(threads=..., max_pending_results=...)`. The
  other `DecodeConfig` fields (`do_sanitization`, `enforce_same_font`, the tolerance and merge factors,
  `do_thread_safe`, `keep_qpdf_warnings`) have no counterpart.
- The non-threaded `DoclingPdfParser` and its random page access are gone. To inspect one page, use
  `PdfEditor(...).page(n)`, which returns the same `Page`.

### The editor

- `PdfEditor` is the native editor plus a few Python conveniences (source forms, `open`, `write`, Pillow
  images (extra `pil`), `encrypt`'s `allow_*` names, `"#rrggbb"` colours, `add_uri`, `remove_links`,
  `get_form_text_fields`).
  Page numbers are 1-based and may be positional.
- Its reads are typed: `info()` tables (metadata, outline, destinations, page labels, attachments, encryption),
  JSON text (`get_fields()`, `get_object()`, `trailer`, `root_object`, a page view's `annotations`,
  `add_annotation`'s result) and `Rect` boxes.
- The 7.x dictionary reads (`metadata`, `outline`, `named_destinations`, `page_labels`, `encryption`,
  `permissions`, `attachments`, ...) are `PdfReader`'s and `PdfWriter`'s, also on an editor
  (`PdfReader(editor)`).
- `PdfEditor.annotations` is gone: `info()` gives the language, XMP, outline and structure tree, and
  `get_fields()` and the pages' widgets give the form.
- `extract_text(page_no=n)` and `PdfExtractionMode` become `editor.page(n).text()` and
  `editor.page(n).text(TextMode.layout)`; `render_page(page_no=n, scale=s)` becomes
  `editor.page(n, True).render(s).to_pil()`; `add_blank_page` becomes
  `insert_blank_page(page_count() + 1, ...)`; `merge` becomes `append(..., before_page_no=...)`.
- `PdfReader` and `PdfWriter` moved to `docling_pdf.compat.pypdf`, and the `pdf_reader` and `pdf_writer` modules
  are gone: `from docling_parse import PdfReader, PdfWriter` becomes
  `from docling_pdf.compat.pypdf import PdfReader, PdfWriter`.

### Errors

`docling_pdf.pdf_errors` is gone: the parser, `PdfEditor`, `PdfReader` and `PdfWriter` raise the
`docling_pdf.Error` family, one class per category ([status codes](../concepts/threads-errors-memory.md#status-codes)).
Catch `docling_pdf.Error` for all of them.

| docling-parse 7.x | docling-pdf 0.1 |
|---|---|
| `PdfPasswordError` | `PasswordError` |
| `PdfLoadError` | `PasswordError`, `DamagedError`, `UnsupportedError`, `IoError` or `UnknownError`, by category |
| `PdfEditError` | `InvalidEditError`, `InvalidArgumentError` or the category's class |
| `PdfUnsupportedError` | `UnsupportedError` |
| `PdfStaleHandleError` | `StaleHandleError` |
| `PdfWriteError` | `WriteError` |

## Side by side

The docling-parse 7.x code below is from its 7.28.0 README and sources, and is not run here. The docling-pdf code
is run as shown, on `report.pdf`, a three-page paper.

### Read the words of every page

docling-parse 7.x:

<!-- no-run: docling-parse 7.x -->
```python
from docling_core.types.doc.page import TextCellUnit
from docling_parse.pdf_parser import DoclingPdfParser

parser = DoclingPdfParser(loglevel="fatal")
pdf_doc = parser.load(path_or_stream="report.pdf")
for page_no, page in pdf_doc.iterate_pages():
    for word in page.iterate_cells(unit_type=TextCellUnit.WORD):
        print(page_no, word.text, word.rect.r_x0, word.rect.r_y0)
```

docling-pdf 0.1:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.all(doc)]):
        for word in result.page.cells(dp.CellKind.word_cells):
            print(result.page_number, word.text, word.r_x0, word.r_y0)
```

Pages arrive in the order they finish, not in page order. `word.x0` ... `word.y1` is the axis-aligned box, and
the columns (`words.r_x0`, ...) read the whole table at once.

### Parse in parallel, with page errors and timings

docling-parse 7.x:

<!-- no-run: docling-parse 7.x -->
```python
from docling_parse.pdf_parser import DoclingThreadedPdfParser, ThreadedPdfParserConfig

parser = DoclingThreadedPdfParser(parser_config=ThreadedPdfParserConfig(threads=4, max_concurrent_results=32))
doc_key = parser.load("report.pdf", page_numbers=[1, 3])
for result in parser.iterate_results():
    if not result.success:
        print(result.doc_key, result.page_number, result.error_message)
        continue
    page = result.get_page()
    print(result.doc_key, result.page_number, len(page.word_cells), result.timings.total_s)
```

docling-pdf 0.1:

```python
import docling_pdf as dp

with dp.Parser(threads=4, max_pending_results=32) as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1, 3])]):
        if not result:
            print(result.document, result.page_number, result.error)
            continue
        page = result.page
        total = next(t.seconds for t in page.timings() if t.step == "page_total")
        print(result.document, result.page_number, len(page.cells(dp.CellKind.word_cells)), total > 0)
```

<!-- any-order -->
```text
1 3 582 True
1 1 775 True
```

The pages to read are chosen per run, not per load: a load reads the document, and each request selects pages.

### Render pages

docling-parse 7.x rendered through the threaded parser's `render_config` and `result.get_image(...)`:

<!-- no-run: docling-parse 7.x -->
```python
from docling_parse.pdf_parser import DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig

render_config = RenderConfig()
render_config.scale = 2.0
parser = DoclingThreadedPdfParser(parser_config=ThreadedPdfParserConfig(render_config=render_config))
parser.load("report.pdf")
for result in parser.iterate_results():
    image = result.get_image(scale=2.0)  # a PIL image
```

docling-pdf 0.1:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    request = dp.PageRequest.all(doc, renderable=True, eager=dp.RenderConfig(scale=2.0))
    for result in parser.run([request]):
        image = result.page.render(2.0).to_pil()  # the eager image, rendered on the worker
        print(result.page_number, image.size)
```

<!-- any-order -->
```text
3 (1190, 1588)
1 (1190, 1588)
2 (1190, 1588)
```

`eager=` renders on the workers, as `render_config` did; without it, `page.render(scale)` renders on your thread.
`get_image(cropbox=...)` becomes `page.crop(rect, scale)`, and `get_image(canvas_size=...)` becomes
`page.render(dp.RenderConfig(canvas_width=..., canvas_height=...))`.

### Cancel, unload, log level and errors

| docling-parse 7.x | docling-pdf 0.1 |
|---|---|
| `parser.cancel(doc_key)` | `run.cancel_document(doc)`; `run.cancel()` for the whole run |
| `parser.unload(doc_key)`, `unload_all()` | `parser.unload(doc)`; closing the parser |
| `parser.page_count(doc_key)` | `parser.page_count(doc)`; `dp.page_count(source)` without a parser |
| `pdf_doc.get_meta()`, `get_table_of_contents()`, `get_annotations()` | `parser.document_info(doc)`: `info()`, `outline()`, `language`, `xmp`, `structure_tree`, ... |
| `loglevel="fatal"` | `dp.set_log_level(dp.LogLevel.fatal)` |
| `except PdfPasswordError` | `except dp.PasswordError` |

```python
import docling_pdf as dp

dp.set_log_level(dp.LogLevel.fatal)
try:
    with dp.Parser() as parser:
        parser.load(dp.Source.from_file("locked.pdf"))
except dp.PasswordError as e:
    print(type(e).__name__, e.category)
with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("locked.pdf", "secret"))
    print(parser.page_count(doc))
```

```text
PasswordError ErrorCategory.password
1
```

### The editor

docling-parse 7.x:

<!-- no-run: docling-parse 7.x -->
```python
from docling_parse import PdfEditor, PdfExtractionMode

editor = PdfEditor(source="report.pdf")
text = editor.extract_text(page_no=1, extraction_mode=PdfExtractionMode.LAYOUT)
image = editor.render_page(page_no=1, scale=2.0)
```

docling-pdf 0.1:

```python
import docling_pdf as dp

with dp.PdfEditor("report.pdf") as editor:
    text = editor.page(1).text(dp.TextMode.layout)
    image = editor.page(1, True).render(2.0).to_pil()
    print(len(text) > 0, image.size)
```

```text
True (1190, 1588)
```

## `SegmentedPdfPage` names

<!-- not-final: cli | the page command's JSON names; recheck when the command line is declared stable (1.0) -->

Where docling-core's `SegmentedPdfPage` (7.28.0) held a page, docling-pdf has a `Page` with tables. The names are
the API's: the same in the Python attributes, the table field names and the JSON of the
[command line](../usage/cli.md)'s `page` command.

| `SegmentedPdfPage` | docling-pdf |
|---|---|
| `dimension` | `page.geometry`, plus the request's `page_boundary` |
| `dimension.angle` | `geometry.rotation` |
| `dimension.boundary_type` | `page_boundary` (`crop_box` becomes `crop`) |
| `dimension.crop_bbox` `{l,t,r,b,coord_origin}` (media, bleed, trim, art) | `geometry.crop` `{x0,y0,x1,y1}`, bottom-left origin |
| `dimension.rect` | none: `geometry.crop`, or `geometry.media` when the request's `page_boundary` is `media` |
| `char_cells`, `word_cells` | `page.cells(CellKind.char_cells)`, `cells(CellKind.word_cells)` |
| `textline_cells` | `page.cells(CellKind.line_cells)` |
| cell `rect.r_x0` ... `r_y3` | `r_x0` ... `r_y3` |
| cell `text_direction` | `left_to_right` (`True`/`False`) |
| cell `index`, `rgba`, `orig`, `confidence`, `from_ocr` | none (the row's position is its index) |
| `has_chars`, `has_words`, `has_lines` | `len(page.cells(kind)) > 0`; a table the request switched off raises `MissingContentError` |
| `bitmap_resources` | `page.images()` (placements); the pixels and bytes: `decoded_image(i)`, `encoded_images()` |
| `shapes` `points` `[[x, y], ...]` | `page.shapes()` `x`, `y` (two arrays per row) |
| shape `rgb_stroking` `{r,g,b}`, `rgb_filling` | `rgb_stroking_r`, `_g`, `_b`, `rgb_filling_r`, `_g`, `_b` |
| shape `index`, `parent_id`, `coord_origin` | none |
| `widgets` `rect`, `widget_text`, `widget_description`, `widget_field_name`, `widget_field_type`, `widget_field_flags`, `widget_appearance_state` | `page.widgets()` `x0` ... `y1`, `text`, `description`, `field_name`, `field_type`, `field_flags`, `appearance_state` (plus `annotation`) |
| `hyperlinks` `rect`, `uri` | `page.hyperlinks()` `x0` ... `y1`, `uri` (plus `annotation`) |
| `lines` | none |
| new | the cells' `x0` ... `y1`, `space_width`, `has_clip_bbox`, `clip_*`, `mcid`, `artifact_type`, `artifact_subtype`, `visibility`; the `annotations()` and `timings()` tables |

Every position is in the page frame: points, origin at the bottom-left of the page boundary, after `/Rotate`
([coordinates](../concepts/documents-and-pages.md#coordinates)). A clip box is `has_clip_bbox` and
`clip_x0` ... `clip_y1` where 7.x had `clip_bbox` (`None` when nothing clipped).
