# PDF reading and editing

`PdfEditor` is the preferred docling-pdf API for reading, extracting text
from, editing and writing PDFs. Use `PdfReader` and `PdfWriter` when migrating
existing pypdf code that uses the [supported workflows](#migrate-from-pypdf).

## Quick start

Open a PDF, count its pages, extract layout text, rotate the first page,
and preview and save the result.

```python
from docling_pdf import PdfEditor, TextMode

with PdfEditor("document.pdf") as editor:
    with editor.info() as info:
        title = {entry.key: entry.value for entry in info.info()}.get("Title")
    print(editor.page_count(), title)
    with editor.page(1) as page:
        print(page.text(TextMode.layout))
    editor.rotate_page(1, angle=90)
    with editor.page(1, True) as page, page.render(2.0) as image:
        print(image.width, image.height)  # RGBA pixels in image.pixels
    editor.write("changed.pdf")
```

`editor.page(n)` is the page decoded now, with unsaved edits, as a parser page
(`docling_pdf.Page`): `text()` is reading-order lines (`TextMode.plain`),
`text(TextMode.layout)` keeps line and column spacing in fixed-width text.
`editor.page(n, True)` can also be rendered. [Rendering](editing/rendering.md)

## Guides

| Guide | Topics |
|---|---|
| [Pages](editing/pages.md) | Opening, text extraction, assembly, geometry, stamps and watermarks |
| [Navigation](editing/navigation.md) | Bookmarks, destinations, labels and contents pages; preservation limits |
| [Forms](editing/forms.md) | Inspect, fill, create, update, remove and flatten fields |
| [Annotations and attachments](editing/annotations-and-attachments.md) | Links, comments, embedded files and scripts |
| [Text and images](editing/text-and-images.md) | Draw text, export images and create PDFs from images |
| [Rendering](editing/rendering.md) | Render a selected page, including unsaved edits |
| [Output and encryption](editing/output-and-encryption.md) | Paths, streams, passwords, permissions and serialization |

## Page numbers and page views

Page numbers are one-based and may be passed by position or by keyword
(`editor.rotate_page(1, angle=90)` or `rotate_page(page_no=1, angle=90)`); the
other arguments are keywords. Use one-based numbers for `page_no`,
`before_page_no` and the source pages in `page_nos`. The same numbering
applies to destination, bookmark, form and link results from the Editor.
Bookmark sibling positions such as `move_outline_item(index=0)` use
zero-based positions within their parent.

| Task | Editor call |
|---|---|
| Count pages | `editor.page_count()` |
| Inspect first-page geometry or annotations | `editor.get_page(1)` |
| Extract text from the first page | `editor.page(1).text()` |
| List text that leaves no ink (hidden, clipped out, covered) | the cells of `editor.page(1)` whose `visibility` is not `TextVisibility.painted` ([Pages](editing/pages.md)) |
| Remove the first page | `editor.remove_page(page_no=1)` |
| Copy the first and third source pages | `editor.append(source=other, page_nos=[1, 3])` |

`get_page` returns a read-only view (`PdfEditorPage`) with a one-based
`page_no`, the five boxes as `Rect` (`x0`, `y0`, `x1`, `y1`), `rotation`,
`user_unit`, `annotations` (JSON text) and `annotation_table()` (one row per
`/Annots` entry with its raw `/Rect`, the rows of the parser's `Page.annotations()`). Use the
Editor methods to change pages. Iterate over page numbers with
`range(1, editor.page_count() + 1)`.

## Opening options and native access

| Option or call | Effect |
|---|---|
| `PdfEditor(source, password=...)` | `source` is a path, bytes, a binary stream, a `docling_pdf.Source` (with its own password) or another editor (its current state). `password` is text or bytes. Text is tried prepared by SASLprep, then as Latin-1 and as plain UTF-8; bytes are used as they are. `append(..., password=...)` takes the same for the copied document. |
| `strict=True` | Refuses a file that needed repairs with `DamagedError`. |
| `read_only=True` | Every edit raises `InvalidEditError`. |
| `preserve_page_labels=False` | Page edits leave `/PageLabels` alone, as pypdf does. |
| `editor.page(page_no=1, ...)` | The page decoded now, with unsaved edits, as a parser page (`docling_pdf.Page`); the keywords are the parser's decode options, `renderable=True` for rendering. |
| `editor.info()` | A `docling_pdf.DocumentInfo` snapshot of the document with unsaved edits; its pages are one-based. |
| `editor.source()` | The document as a `docling_pdf.Source`, for the parser or another editor; it carries the output password `encrypt` set. |
| `remove_page(page_no=..., detach_references=True)` | Also removes the document's bookmarks, destinations and links to the page; `False` leaves them, as pypdf does. |
| `append(source=..., outline_item="Title")` | Adds a bookmark with that title for the first copied page. |
| `overlay_page(..., crop=True, expand=True)` | `crop` clips the placed page to its crop box; `expand` grows this page's boxes to hold it. |
| `add_annotation(page_no=..., annotation={...})` | Returns the annotation as JSON text, as the page's `annotations` show it, with a one-based link target. |
| `encrypt(user_password=..., owner_password=..., algorithm=EncryptionAlgorithm.aes_256, allow_print=..., ...)` | Encrypts what is written from then on; `permissions=` takes the `/P` bits instead of the `allow_*` names. [Output and encryption](editing/output-and-encryption.md) |

`strict` and `read_only` need a `source`. `open(source)` reopens with the
options the editor was created with; earlier page views keep showing the
previous document.

## Document information

These properties are available on Reader and Writer (`docling_pdf.compat.pypdf`;
`PdfReader(editor)` reads an editor's current state):

| Property | Result |
|---|---|
| `metadata` | `/Info` strings as a dictionary: `{"Title": "..."}` |
| `xmp_metadata` | Raw XMP packet as text, or `None` |
| `pdf_header`, `pdf_version` | Header such as `"%PDF-1.7"`, and version such as `"1.7"` |
| `is_encrypted`, `encryption` | Encryption status and parameters |
| `permissions` | Permission booleans, or `None` for an unencrypted document |
| `outline` | Bookmark dictionaries with resolved page targets |
| `named_destinations`, `open_destination` | Resolved destinations |
| `page_labels` | Display labels, one per page |
| `page_layout`, `page_mode`, `viewer_preferences` | Viewer settings |
| `attachment_info`, `attachments`, `javascript` | Embedded-file metadata, bytes and scripts |

Use `editor.has_form()`, `editor.has_form_on_page(page_no=1)`, and
`editor.has_xfa()` to check for form data. Reader and Writer expose `has_form`
and `has_xfa` as properties. [Form inspection](editing/forms.md#read-fields)

These are detached Python values, not pypdf's `DocumentInformation`,
`Destination` or `Field` objects. Editing a returned dictionary does not edit
the PDF. On `PdfEditor` the same information is `info()`'s typed tables
(`info()`, `outline()`, `named_destinations()`, `open_destination()`,
`page_label(n)`, `attachments()`, `scripts()`, `encryption`, ...; pages one-based), and
`get_fields()`, `get_object(object_id=12, depth=2)`, `trailer` and
`root_object` are read-only JSON text (`json.loads`).

## Behavior to know about

- **Lazy work.** Opening parses document structure. Text, image and render
  requests decode the current page directly. Editing and serialization run
  in C++. The editing benchmark measures opening, operations and writing
  separately. [Editing benchmark](https://github.com/docling-project/docling-parse/blob/main/scripts/benchmarking/README.md#editing-benchmark)
- **Source ownership.** Input streams are read and never closed by the library.
  An opened document costs at least its input byte size in memory. An editor
  starts a separate editing copy on its first change. Copied page streams
  belong to the destination, and the cache of parsed import sources is bounded.
- **Logging.** Creating an Editor, Reader or Writer preserves the process
  logging level. Editor calls use the existing native logging configuration.
- **Page handles.** Removing or moving pages, or inserting before existing
  pages, invalidates old handles with `StaleHandleError`. Take a new handle
  afterward. In-place edits and appending at the end keep them valid.
- **Thread safety.** Calls on one object are serialized. Use separate objects
  for parallel throughput.
- **Signatures.** Output is a full rewrite; existing digital signatures do not
  remain valid. Signature fields can be created, but signing and signature
  validation are not implemented.
- **Permissions and scripts.** Permission flags are reported, not enforced.
  JavaScript is stored, listed and removed; it is never executed by this library.

Errors are the `docling_pdf.Error` family ([spec §1.3](api/spec.md)), one class
per category, also from `PdfReader` and `PdfWriter`:

| Exception | Meaning |
|---|---|
| `PasswordError`, `DamagedError`, `IoError` | Input could not be opened |
| `InvalidArgumentError` | An argument out of range, such as a page number |
| `InvalidEditError` | An edit the document refuses |
| `UnsupportedError` | A requested feature is unsupported |
| `StaleHandleError` | A handle no longer identifies its original page |
| `WriteError` | Serialization or output failed |

Python argument and stream operations can also raise `TypeError`,
`ValueError` or `OSError`.

## API coverage

| Workflow | Current support and limits |
|---|---|
| Input and pages | Paths, bytes, binary streams, passwords, and read-only page views |
| Text extraction | `editor.page(n).text()`, `TextMode.plain` and `TextMode.layout`; invisible text as char, word or line cells filtered on `visibility` |
| Assembly | Clone, append, insert, delete, reorder, duplicate and blank pages |
| Geometry and composition | Boxes, rotation, scale, affine transforms, vector overlays and underlays |
| Navigation | Read/add/edit/move/remove bookmarks; contents pages; read/add named destinations; page labels and viewer settings |
| Forms | Read/fill/create/update/remove/flatten; XFA presence only |
| Annotations and attachments | Read/add/remove annotations and links; read/add/replace/remove attachments; script storage/removal |
| Text drawing | Twelve Latin standard fonts and WinAnsi characters |
| Images | Export; new image pages, including multi-frame files; no image replacement or placement on existing pages |
| Rendering | `editor.page(n, True).render(scale)` |
| Encryption | AES-256 editor default; pypdf-compatible writer algorithm and permission arguments |
| Output | Stream compression, object streams and linearization; full rewrites |
| Raw PDF objects | Read-only JSON text on Editor; no editable object/stream model |
| Missing workflows | Incremental writing, text/image removal, deduplication, image recompression, article threads and signing |

## Migrate from pypdf

The compatibility reference is pypdf 6.21.4. The
`xref_stream_maximum_entries` reader option is specific to pypdf. The native
reader delegates cross-reference parsing to qpdf.

For code that uses the workflows below, start by switching the import and
running the application's tests against its PDFs.

```python
# Replace: from pypdf import PdfReader, PdfWriter
from docling_pdf.compat.pypdf import PdfReader, PdfWriter

with PdfReader("document.pdf") as reader, PdfWriter() as writer:
    print(reader.pages[0].extract_text(extraction_mode="layout"))
    writer.add_page(reader.pages[0])
    writer.append("appendix.pdf", pages=[0, 2])
    writer.write("assembled.pdf")
```

| Workflow | Compatibility calls covered by tests | Contract |
|---|---|---|
| Open, count and select pages | `PdfReader(source)`, `get_num_pages()`, `get_page(0)`, `pages[-1]`, `pages[:2]` | Reader and Writer page indices and page numbers are zero-based. |
| Extract text | `page.extract_text()`, `page.extract_text(extraction_mode="layout")` | Returns docling-pdf text in the selected mode. |
| Assemble and write | `add_page`, `insert_page`, `append`, `merge`, `add_blank_page`, `insert_blank_page`, `remove_page`, `write` | `write` returns `(opened_by_writer, stream)`. A Writer bound to a new or empty target writes at context exit. |
| Compose pages | `writer.pages[i].merge_page(page2, expand=False, over=True)` | Positional arguments follow pypdf. The source is clipped to its CropBox. Expansion grows the destination MediaBox. |
| Inspect forms | `get_fields`, `get_form_text_fields`, `get_pages_showing_field` | Fields are detached Python dictionaries. |
| Encrypt output | `writer.encrypt(..., algorithm=...)` | Accepts pypdf's algorithm and permission flags. |

Metadata, outlines, destinations and annotations return docling-pdf's
inspection data. A destination whose page is a bare integer reports that
zero-based page index, where pypdf reads an object number. `add_attachment` and `add_named_destination` return
`None`. Use the Editor for form authoring, TOC generation, image import,
text drawing and output options.

The compatibility adapters raise `UnsupportedError` for cases including
text visitors and custom extraction options, `expand=True` with
`add_transformation()`, nonempty `excluded_fields` or `excluded_keys`,
non-default root-object recovery limits, subtree form traversal, and fit modes
other than `/Fit` (plus `/XYZ` for bookmarks). Writer constructor options
`incremental=True`, `full=True`, `keep_initial_header=True` and custom
incremental clone limits also raise that error.
