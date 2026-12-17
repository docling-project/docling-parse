# Render a page

[Editing overview](../editing.md) · [Page geometry](pages.md)

`PdfEditor` renders a page through the parser's renderer: `editor.page(n, True)`
decodes the page with what rendering needs, and `page.render(scale)` returns its
pixels as a `docling_pdf.Image` (RGBA, 8 bits per channel). The example saves
it with Pillow (`pip install "docling-pdf[pil]"`).

```python
from PIL import Image

from docling_pdf import PdfEditor

with PdfEditor("document.pdf") as editor:
    with editor.page(1, True) as page, page.render(2.0) as image:
        picture = Image.frombytes(
            "RGBA", (image.width, image.height), image.pixels.tobytes()
        )
picture.save("page-1.png")
```

`page_no` starts at **1**. `scale` is pixels per PDF point: 1.0 is 72 dpi at
the usual `UserUnit=1`, 2.0 gives 144 dpi. `render(config)` takes a
`docling_pdf.RenderConfig` instead (canvas size, crop, what to draw).

## Preview unsaved edits

```python
from docling_pdf import PdfEditor

with PdfEditor("document.pdf") as editor:
    editor.rotate_page(1, angle=90)
    editor.draw_text(1, text="DRAFT", x=72, y=120, size=32, color="#c00000")
    modified = editor.is_modified
    with editor.page(1, True) as page, page.render(2.0) as image:
        preview = bytes(image.pixels.tobytes())
    assert editor.is_modified == modified
    editor.write("previewed.pdf")
```

Rendering uses the current document, including edits not yet written to a
path. It leaves the document's modification state unchanged. Rendering
accounts for the page crop box and display rotation. `image.pixels` is a
read-only view of the image's own pixels; copy it before the image is closed.

## Resource use

Larger scales increase pixel count in both dimensions, so doubling the scale
uses roughly four times the pixel memory. Font programs and image samples are
requested when rendering; opening an editor does not rasterize its pages.

Missing embedded fonts can require system font substitution. Results then
depend on the available fonts; see [system-font setup](../getting_started/installation.md#system-fonts).
Rendering remains subject to the renderer's supported PDF features.

`PdfReader` and `PdfWriter` do not render; use an Editor when a preview is
needed (`PdfEditor(reader_or_writer_bytes)`).

A page number out of range and a scale that is not finite and positive raise
`InvalidArgumentError`.
