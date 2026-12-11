# Documents and pages

The same few objects appear in every language. Their names are the same too: `Parser`, `PageRequest`, `Page`
in Python, C++ and Rust, `dpdf_parser_t`, `dpdf_request_t`, `dpdf_page_t` in C.

## Sources, parsers and documents

- A **source** holds the bytes of one PDF, read from a file or copied from memory, and an optional password. It
  never changes.
- A **parser** owns a set of worker threads. It **loads** a source into a **document** and gives back a document
  id. Loading reads the file's structure (its page tree, its objects) but decodes no page.
- A parser may hold several documents at once. **Unloading** a document frees its parsed structure.

The page count and the document-level data (version, info dictionary, outline, language, page labels,
attachments, scripts, encryption) come from the parser without reading a page: `page_count(doc)` and
`document_info(doc)`, a snapshot that stays valid after the document is unloaded.

## Requests

A page is read by running a **request** for it. There is no call that reads "page 5" directly: every page goes
through the workers, which keeps them all busy.

A request names one loaded document, a selection of its pages and the **request options**, which say what to
compute for those pages:

| Option | Default | What it does |
|---|---|---|
| `renderable` | off | keep what a render needs (fonts and image samples) |
| `keep_char_cells` | on | the char table (chars are still built for words and lines) |
| `create_word_cells` | on | the word table and the layout text |
| `create_line_cells` | on | the line table and the plain text |
| `keep_shapes` | on | the vector paths |
| `keep_bitmaps` | on | the image placements |
| `keep_clips` | on | the clip box of each cell, also without shapes |
| `keep_image_bytes` | off | the images' encoded bytes ([encoded images](rendering.md#images-in-a-page)) |
| `page_boundary` | crop box | measure the page on its crop box or on its media box |
| `min_visible_clip_extent` | 0.001 | a clip path at most this wide does not hide an image |
| `max_num_lines`, `max_num_bitmaps` | no limit | fail a page with more shapes or images than this |
| `eager` | none | render each page on its worker with this render configuration |
| text options | | `remove_duplicate_cells`, `char_normalization`, `apply_actual_text`, `detect_occluded_text`, `keep_glyphs`: see [text](text.md) |

Content that a request switched off is **missing**, not empty: asking a page for it is the error
`MISSING_CONTENT`. A page from a request without `renderable` cannot be rendered, for the same reason. The
spec has the details of every option ([§6.1](../api/spec.md#61-requests)).

## Runs and results

A **run** is a set of requests started together; it may cover pages of several documents. The workers decode the
pages and the run hands out one **result** per page:

- **No order is promised.** Pages arrive as they finish, within a document and across documents. Every result
  names its document and its page number.
- A result holds either a **page** or a **page error**. A page error, for example a damaged page, does not stop
  the run: the other pages still arrive.
- A run ends when every page was delivered, when it is **cancelled**, or, rarely, when it fails as a whole (a
  fatal error).
- No two requests of one run may select the same page of the same document.
- A parser runs one run at a time. Once a run is over, a new run or a new load may start.

Retrying a page means running a new request for it.

## Pages are numbered from 1

Pages are 1-based everywhere: in requests, in results, in errors and in the editor. Table rows are 0-based.

## Pages

A **page** is everything the workers computed for one page, as tables, plus its geometry. It does not depend on
the run, parser, document or source any more: those may be closed while the page is still in use. A page is
read-only, so any number of threads may read and render it at once.

### Coordinates

Every position a page reports is in its **page frame**:

- in PDF points (1/72 inch), with `y` going up;
- turned by the page's `/Rotate`, so the frame is the page as it is displayed;
- with the origin `(0, 0)` at the bottom-left corner of the page boundary, the crop box by default.

The page's geometry gives the frame's `width` and `height`, the `rotation` that was applied (0, 90, 180 or 270),
the `user_unit`, and the five page boxes (media, crop, bleed, trim and art) in the same frame. On a crop-box page
the crop box reads `0 0 width height`, and a larger media box can have negative corners.

Here page 2 of a test file has a crop box of 50 60 550 700 inside a 612 x 792 media box, and `/Rotate 90`:

```python
import docling_pdf as dp

with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file("offset.pdf"))
    for boundary in (dp.PageBoundary.crop, dp.PageBoundary.media):
        for result in parser.run([dp.PageRequest.pages(doc, [2], page_boundary=boundary)]):
            page = result.page
            g = page.geometry
            word = page.cells(dp.CellKind.word_cells)[0]
            print(boundary.name, g.width, g.height, g.rotation)
            print("  crop", g.crop.x0, g.crop.y0, g.crop.x1, g.crop.y1)
            print("  word", word.text, round(word.x0, 2), round(word.y0, 2))
            user = page.to_user_space(dp.Rect(word.x0, word.y0, word.x1, word.y1))
            print("  as stored in the file", round(user.x0, 2), round(user.y0, 2))
```

```text
crop 640.0 500.0 90
  crop 0.0 0.0 640.0 500.0
  word Offset 337.52 417.98
  as stored in the file 100.0 397.52
media 792.0 612.0 90
  crop 60.0 62.0 700.0 562.0
  word Offset 397.52 479.98
  as stored in the file 100.0 397.52
```

The word's place in the file is the same; its place in the page frame depends on the page boundary.
`from_user_space` and `to_user_space` convert a point or a box between the page frame and the coordinates the
file stores (PDF user space). The editor reads and writes PDF user space, as the PDF does
([spec §1.11](../api/spec.md#111-coordinates)).

## Cells

Text is in three tables of **cells**, one row per cell:

| Kind | One row per |
|---|---|
| `char_cells` | glyph |
| `word_cells` | word: chars joined up to a space or a gap |
| `line_cells` | text line: words joined along their baseline |

Every cell has the same fields:

| Fields | Meaning |
|---|---|
| `text` | the text, after the [text clean-up](text.md) |
| `x0`, `y0`, `x1`, `y1` | the axis-aligned box, `x0 ≤ x1`, `y0 ≤ y1` |
| `r_x0`, `r_y0` ... `r_x3`, `r_y3` | the four corners, which follow turned or slanted text; `r0 → r1` is the bottom edge in the writing direction |
| `font_name`, `font_key`, `space_width` | the font's name (`/Helvetica`), its resource key (`/F1`), the width of a space |
| `rendering_mode`, `left_to_right`, `widget` | the PDF text rendering mode, the writing direction, text from a form field |
| `has_clip_bbox`, `clip_x0` ... `clip_y1` | the clip box the text was painted under ([clipped text](text.md#clipped-text)) |
| `visibility` | whether the text leaves ink on the page, and if not, why ([hidden text](text.md#hidden-text)) |
| `mcid`, `artifact_type`, `artifact_subtype` | the marked-content id of tagged PDF, and the artifact type (`/Pagination`, ...) |

A page also gives its text as one string: **plain** (the line cells, one per line) or **layout** (the words on a
character grid that keeps columns and indentation).

## Other page tables

| Table | One row per |
|---|---|
| shapes | vector path: its points, bounds, line width, dash, stroke and fill colour |
| images | image placement: its box, the part a clip leaves visible, its size in samples |
| widgets | form field widget: its box, value, name, type and flags |
| hyperlinks | link with a URI: its box and the URI |
| annotations | dictionary of the page's annotation list, whatever its type |
| timings | step of the page's decode, with the seconds it took |

Two queries build new box tables: the **shape lines** (horizontal and vertical stroked lines, such as table
rules) and the **connected shape bounds** (groups of shapes that touch). `intersects(box, mask)` tells whether
text, shapes or images touch a box.

A table is a set of **columns**. A number column is a view over the page's data, without a copy; the cell
columns are strided (one stored cell between two rows). A text column gives each row as a string. Every table,
field and type is in [spec §8](../api/spec.md#8-tables-and-columns).
