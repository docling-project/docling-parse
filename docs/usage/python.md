# Python

The Python package `docling_pdf` has two parts:

- **The parser** (`Parser`), on this page: it reads many pages on worker threads and gives each page as tables
  of text cells, shapes and images, with their coordinates, and renders pages.
- **The editor** (`PdfEditor`) and the pypdf-style classes: see [Editing PDFs](../editing.md). The editor also
  reads one page at a time, which suits inspecting a single page.

[Installation](../getting_started/installation.md) shows how to install the package. Every name below is in
`docling_pdf`; the examples import it as `dp`. The [concepts](../concepts/index.md) explain the ideas behind the
calls, and the [API specification](../api/spec.md) lists every call.

The examples open `report.pdf`, a three-page paper, and a few small test files.

## Load a document

A `Source` holds the bytes of a PDF: `Source.from_file(path)` reads a file once, `Source.from_bytes(data)` copies
bytes. A `Parser` loads a source and returns a document id, a plain `int`:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    print(parser.page_count(doc))
    info = parser.document_info(doc)
    print(info.pdf_version)
    for entry in info.info():
        print(entry.key, "=", entry.value)
```

```text
3
1.3
CreationDate = D:20040823160434+02'00'
Creator = 3B2 6.05d/W
ModDate = D:20040824123605-04'00'
Producer = PDFlib PLOP 2.0.0p6 (SunOS)/Acrobat Distiller 5.0.5 (Windows)
Title = Whitesides' Group: Writing a Paper
WPS-ARTICLEDOI = 10.1002/adma.200400767
WPS-JOURNALDOI = 10.1002/(ISSN)1521-4095
WPS-PROCLEVEL = 2
```

`Parser(threads=4, max_pending_results=32, release_native_memory_every_n_pages=0)` takes the
[parser options](../concepts/threads-errors-memory.md#threads). Leaving the `with` block, or `parser.close()`,
stops the workers. `document_info(doc)` is a snapshot of the document-level data: the version, the info
dictionary, the outline, the language, the page labels, attachments and more ([spec §5.1](../api/spec.md#51-document-info)).
`dp.page_count(source)` counts the pages without a parser.

A password is the second argument of the source, as text or bytes. A load that fails raises an error of its
category:

```python
import docling_pdf as dp

dp.set_log_level(dp.LogLevel.fatal)  # keep the library's own log lines off stderr
with dp.Parser() as parser:
    for name, password in [("missing.pdf", None), ("locked.pdf", None), ("locked.pdf", "secret")]:
        try:
            doc = parser.load(dp.Source.from_file(name, password))
            print(name, "loaded,", parser.page_count(doc), "page")
        except dp.PasswordError as e:
            print(name, "password error; a password was given:", e.password_supplied)
        except dp.Error as e:
            print(name, e.category, e)
```

```text
missing.pdf ErrorCategory.io could not open file: missing.pdf
locked.pdf password error; a password was given: False
locked.pdf loaded, 1 page
```

## Run requests

A page is read by running a request for it. A request names one document, a selection of its pages and what to
compute for them:

- `PageRequest.all(doc)`: every page;
- `PageRequest.pages(doc, [1, 3, 5])`: these pages;
- `PageRequest.range(doc, 7, 9)`: pages 7 to 9 (a last page past the end is cut to the end).

Pages are numbered from 1. `parser.run(requests)` starts the workers and returns a `Run`, which yields one
`PageResult` per page as the pages finish: **no order is promised**. A result is true for a page; for a page
that failed, `result.error` is the error and `result.page` raises it. A failed page does not stop the run:

```python
import docling_pdf as dp

dp.set_log_level(dp.LogLevel.fatal)
with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("damaged.pdf"))
    for result in parser.run([dp.PageRequest.all(doc)]):
        if result:
            print(result.page_number, "ok:", result.page.text())
        else:
            print(result.page_number, "failed:", type(result.error).__name__, result.error.page_number)
```

<!-- any-order -->
```text
1 ok: P1
2 failed: DamagedError 2
```

One run may hold several requests, also for several documents, but no two requests may select the same page of
the same document. One parser runs one run at a time; a new run can start once the last one is done.

### Request options

What a page computes is set per request, as keyword arguments of `all`, `pages` and `range`. The defaults compute
every table, but neither what a render needs nor the image bytes:

| Option | Default | Effect |
|---|---|---|
| `renderable` | `False` | keep what a render needs |
| `keep_char_cells`, `create_word_cells`, `create_line_cells` | `True` | the char, word and line tables |
| `keep_shapes`, `keep_bitmaps`, `keep_clips` | `True` | the shapes, the image placements, the clip paths |
| `keep_image_bytes` | `False` | the images' encoded bytes (`encoded_images()`) |
| `page_boundary` | `PageBoundary.crop` | measure the page on its crop box or its media box |
| `remove_duplicate_cells`, `char_normalization`, `apply_actual_text`, `detect_occluded_text`, `keep_glyphs` | see [text](../concepts/text.md) | how text is cleaned |
| `max_num_lines`, `max_num_bitmaps` | `None` | fail a page with more shapes or images than this |
| `eager` | `None` | a `RenderConfig`: render each page on its worker ([rendering](#render-a-page)) |

Content that a request switched off is missing, not empty: asking for it raises `MissingContentError`. The spec
has the full list ([§6.1](../api/spec.md#61-requests)).

## Read a page

A `Page` holds its content as tables. `page.text()` gives the text, one line per text line;
`page.text(dp.TextMode.layout)` lays the words out on a grid that keeps columns and indentation:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1])]):
        page = result.page
        geometry = page.geometry
        print(page.number, geometry.width, geometry.height, geometry.rotation)
        print(page.text().splitlines()[:3])
        for line in page.text(dp.TextMode.layout).splitlines()[10:13]:
            print(line)
```

```text
1 595.0 794.0 0
["Whitesides' Group: Writing a Paper**", 'By George M. Whitesides*', '1. What is a Scientific Paper?']
  A paper is an organized description of hypotheses, data and            goes into the organization of the data and into the analysis. It
conclusions, intended to instruct the reader. Papers are a cen-          can be relatively efficient in time to go through several (even
tral part of research. If your research does not generate                many) cycles of an outline before beginning to write text;
```

### Cells

`page.cells(kind)` gives a `CellTable`: `CellKind.char_cells` (one row per glyph), `word_cells` or `line_cells`.
Iterating gives one `Cell` row view per row, with every field as an attribute:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1])]):
        lines = result.page.cells(dp.CellKind.line_cells)
        print(len(lines), "lines")
        line = lines[2]
        print(line.text)
        print(round(line.x0, 2), round(line.y0, 2), round(line.x1, 2), round(line.y1, 2))
        print(line.font_name, line.visibility, line.left_to_right)
```

```text
93 lines
1. What is a Scientific Paper?
49.61 614.67 192.25 625.02
/AEDBKG+AdvPS_TTB TextVisibility.painted True
```

A table is also a set of columns. A number column is a read-only `memoryview` with no copy; NumPy reads it
without a copy too. A text column (`text()`, `font_name()`, ...) is a method that returns a new `list[str]`:

```python
import numpy as np
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1])]):
        words = result.page.cells(dp.CellKind.word_cells)
        x0 = np.asarray(words.x0)
        y1 = np.asarray(words.y1)
        top = y1 > 690  # the words near the top of the page
        print(np.array(words.text())[top])
        print(round(float(x0[top].min()), 2))
```

```text
["Whitesides'" 'Group:' 'Writing' 'a' 'Paper**' 'ESSAY']
49.61
```

Each cell has its axis box (`x0`, `y0`, `x1`, `y1`) and its four corners (`r_x0`, `r_y0` ... `r_x3`, `r_y3`),
which follow turned text. The other fields are the font, the clip box, the marked-content id, the artifact type
and the visibility ([the cell fields](../concepts/documents-and-pages.md#cells)).

### Other tables

| Call | Rows |
|---|---|
| `page.shapes()` | each vector path, with its points (`x()`, `y()`), bounds and graphics state |
| `page.images()` | each image placement, with its box and size in samples |
| `page.widgets()` | each form field widget, with its value and name |
| `page.hyperlinks()` | each link with a URI |
| `page.annotations()` | each annotation of the page |
| `page.timings()` | how long each step of the page took |

`page.shape_lines()` gives the horizontal and vertical stroked lines (table rules, for example), and
`page.intersects(rect, mask)` tells whether text, shapes or images touch a box. Every table and field is in
the spec ([§8](../api/spec.md#8-tables-and-columns)).

## Render a page

A page renders only when its request was `renderable`. `page.render(scale)` renders the whole page; scale 1 is
72 pixels per inch. The result is an `Image`: `width`, `height`, `pixels` (a `(height, width, 4)` RGBA
`memoryview`) and `to_pil()`, a Pillow image over the same pixels (Pillow comes with the extra `pil`):

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1], renderable=True)]):
        page = result.page
        image = page.render(1.0)
        print(image.width, image.height, image.pixels.shape)
        image.to_pil().save("page-1.png")
        title = page.crop(dp.Rect(49, 690, 471, 717), 2.0)
        print(title.width, title.height)
        title.to_pil().save("title.png")
```

```text
595 794 (794, 595, 4)
844 54
```

`page.crop(rect, scale)` renders only a region: `rect` is in the page's coordinates (points, origin bottom-left).
`page.render(dp.RenderConfig(...))` takes more options: a canvas size in pixels instead of a scale, a crop, and
switches for text, shapes, soft masks and fonts ([spec §7](../api/spec.md#7-page)).

A request with `eager=dp.RenderConfig(scale=...)` renders each page on its worker thread, so the image is ready
when the page arrives; `page.render` with the same options then returns that image at once:

```python
import time
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    request = dp.PageRequest.all(doc, renderable=True, eager=dp.RenderConfig(scale=2.0))
    for result in parser.run([request]):
        start = time.perf_counter()
        image = result.page.render(2.0)  # the eager image: no new render
        fast = time.perf_counter() - start < 0.01
        print(result.page_number, image.width, image.height, fast)
```

<!-- any-order -->
```text
3 1190 1588 True
1 1190 1588 True
2 1190 1588 True
```

[Rendering](../concepts/rendering.md) explains eager and later renders, crops and fonts.

## Images

`page.images()` lists where each image is placed. `page.decoded_image(i)` decodes image `i` into RGBA pixels at
its own resolution; it needs a `renderable` request or `keep_image_bytes=True`. `page.encoded_images()` gives the
encoded bytes (JPEG, JPEG 2000, JBIG2, CCITT or raw samples); it needs `keep_image_bytes=True`. They are not always
the stored bytes: an image compressed with Flate comes back as a JPEG, for example
([images in a page](../concepts/rendering.md#images-in-a-page)):

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    for result in parser.run([dp.PageRequest.pages(doc, [1], keep_image_bytes=True)]):
        page = result.page
        for i, placement in enumerate(page.images()):
            print(i, round(placement.x0, 1), round(placement.y0, 1), placement.image_width, placement.image_height)
            page.decoded_image(i).to_pil().save(f"image-{i}.png")
        for encoded in page.encoded_images():
            print(encoded.name, encoded.format, encoded.color_model, len(encoded.bytes))
```

```text
0 388.6 743.6 414 112
/Im1 ImageFormat.ccitt ColorModel.bilevel 670
```

## Parsing in parallel

One parser decodes pages on `threads` worker threads, also pages of several documents in one run.
`max_pending_results` bounds how many finished pages wait for you to read them, so a slow reader holds back the
workers instead of filling memory:

```python
import docling_pdf as dp

with dp.Parser(threads=4, max_pending_results=8) as parser:
    a = parser.load(dp.Source.from_file("report.pdf"))
    b = parser.load(dp.Source.from_file("pdfs/a.pdf"))
    requests = [
        dp.PageRequest.all(a),
        dp.PageRequest.pages(b, [2, 4], create_word_cells=False),
    ]
    counts = {}
    with parser.run(requests) as run:
        print(run.total, "pages")
        for result in run:
            counts[result.document] = counts.get(result.document, 0) + 1
    print(counts[a], counts[b])
```

```text
5 pages
3 2
```

A page and its tables may be read from any thread, also by several threads at once; one parser and its runs are
used from one thread at a time, but for cancelling ([threads](../concepts/threads-errors-memory.md#threads)).
`release_native_memory_every_n_pages=n` returns freed memory to the system after every `n`-th page; it helps
mostly on long, heavy documents and affects the whole process.

`parser.unload(doc)` frees a document's parsed structure once no run has its pages outstanding. Pages already
returned stay valid: they do not need the parser, the run or the source any more.

## Cancel a run

`run.cancel()` drops every page not yet delivered; the iteration then simply stops. `run.cancel_document(doc)`
drops one document's pages and the run goes on with the others. Both may be called from another thread, also
while one thread waits for the next page. Leaving the `with` block of a run cancels it too:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("pdfs/a.pdf"))
    read = 0
    with parser.run([dp.PageRequest.all(doc)]) as run:
        for result in run:
            read += 1
            run.cancel()  # enough: stop after the first page
        print(read, "of", run.total)
```

```text
1 of 5
```

From another thread, the same `run.cancel()`:

```python
import threading
import docling_pdf as dp

with dp.Parser(threads=1, max_pending_results=1) as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    with parser.run([dp.PageRequest.all(doc)]) as run:
        threading.Thread(target=run.cancel).start()
        read = sum(1 for _ in run)
        print(read < run.total)
```

```text
True
```

## Errors

Every error is a `dp.Error` (a `RuntimeError`) with `category` (an `ErrorCategory`), `page_number` (`int` or
`None`) and its message as `str(e)`. Each category has its own class: `PasswordError`, `DamagedError`,
`IoError`, `InvalidArgumentError`, `MissingContentError` and the others
([status codes](../concepts/threads-errors-memory.md#status-codes)). The messages may change in any release;
tell errors apart by their class or category:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    try:
        parser.run([dp.PageRequest.pages(doc, [1]), dp.PageRequest.all(doc)])
    except dp.InvalidArgumentError as e:
        print("refused:", e)
    for result in parser.run([dp.PageRequest.pages(doc, [1], create_word_cells=False)]):
        try:
            result.page.cells(dp.CellKind.word_cells)
        except dp.MissingContentError as e:
            print(e.category)
        try:
            result.page.render(1.0)
        except dp.MissingContentError as e:
            print(e)
```

```text
refused: two requests select page 1 of document 1
ErrorCategory.missing_content
the page was parsed without renderable = true
```

## Logging

The library logs to stderr at level `ERROR` by default. Set the level once, at start-up, before the first parser:

```python
import docling_pdf as dp

dp.set_log_level(dp.LogLevel.warning)  # info, warning, error or fatal
```

`dp.set_log_callback(fn)` sends the records to `fn(level, message)` instead; `None` sends them to stderr again.
The records are delivered on the calling thread, when a docling-pdf call returns, so they may come later than
they were written:

```python
import docling_pdf as dp

records = []
dp.set_log_callback(lambda level, message: records.append((level, message)))
try:
    with dp.Parser() as parser:
        parser.load(dp.Source.from_file("locked.pdf"))
except dp.PasswordError:
    pass
dp.set_log_callback(None)
for level, message in records:
    print(level, message)
```

```text
LogLevel.error could not process buffer by qpdf: parsing of 1 from bytesio: invalid password
LogLevel.error could not decode bytesio object for key=1
```

## Memory and closing

Every object frees its native memory when the last Python reference goes. `close()` and `with` free it at once;
later calls on a closed object raise `ClosedError`. A column, a row view and an image keep what they point into
alive, so they stay valid after their page, table, run and parser are closed:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("report.pdf"))
    with parser.run([dp.PageRequest.pages(doc, [1])]) as run:
        for result in run:
            x0 = result.page.cells(dp.CellKind.word_cells).x0
            break
    parser.unload(doc)
print(len(x0), x0[0])
```

```text
775 49.6063
```

[Threads, errors and memory](../concepts/threads-errors-memory.md#memory-and-ownership) has the rules.

## Editing PDFs

`dp.PdfEditor` opens a PDF to read single pages, change pages, forms, outlines, annotations and attachments, and
write the result. `docling_pdf.compat.pypdf` has `PdfReader` and `PdfWriter` for code written for pypdf. Both are
in [Editing PDFs](../editing.md):

```python
import docling_pdf as dp

with dp.PdfEditor("report.pdf") as editor:
    print(editor.page_count())
    with editor.page(1) as page:
        print(page.text().splitlines()[0])
    editor.rotate_page(1, 90)
    editor.write("rotated-report.pdf")
```

```text
3
Whitesides' Group: Writing a Paper**
```
