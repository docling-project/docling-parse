#!/usr/bin/env python
"""Assembly of small PDFs in memory, for tests that need one exact construct.

The focused tests build the document they are about: a page carrying a single
/Separation fill, one tiling pattern, one Type3 glyph. Written out as a file
that would be a binary fixture nobody can review; written out as objects it is
the test's own input, and a reader can see what the renderer was handed.

`test_unit_actual_text.py` and `test_unit_standard_font_widths.py` each grew their own
`_build_pdf`; both are text-only, and half of what the render fixes touch is
image data. This builder takes `bytes` for stream payloads, so a fixture can
carry a real JPEG or a packed sub-byte raster.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import NamedTuple

Object = str | bytes


def _as_bytes(obj: Object) -> bytes:
    return obj if isinstance(obj, bytes) else obj.encode("latin-1")


def build_pdf(objects: list[Object]) -> bytes:
    """Serialise `objects` as PDF objects 1..N with a valid xref table.

    Object *i* in the list is object number *i+1*, so a reference written into
    another object reads `<n> 0 R` with n counted from one. The catalog is
    expected first, as in every fixture here.
    """
    out = b"%PDF-1.7\n"
    offsets: list[int] = []

    for index, obj in enumerate(objects, start=1):
        offsets.append(len(out))
        out += f"{index} 0 obj\n".encode("latin-1") + _as_bytes(obj) + b"\nendobj\n"

    xref_offset = len(out)
    count = len(objects) + 1
    out += f"xref\n0 {count}\n".encode("latin-1")
    out += b"0000000000 65535 f \n"
    for offset in offsets:
        out += f"{offset:010d} 00000 n \n".encode("latin-1")
    out += (
        f"trailer\n<< /Size {count} /Root 1 0 R >>\nstartxref\n{xref_offset}\n".encode(
            "latin-1"
        )
    )
    out += b"%%EOF\n"
    return out


def stream_object(dictionary: str, payload: bytes) -> bytes:
    """A stream object whose /Length matches `payload` exactly.

    `dictionary` is the stream dictionary without the enclosing `<<`/`>>`, and
    without /Length: that is filled in here, since getting it wrong is the
    classic way to build a fixture that only some parsers accept.
    """
    head = f"<< {dictionary} /Length {len(payload)} >>\nstream\n".encode("latin-1")
    return head + payload + b"\nendstream"


def content_stream(content: str) -> bytes:
    return stream_object("", content.encode("latin-1"))


def simple_page_objects(
    content: str,
    *,
    resources: str = "",
    media_box: str = "[0 0 200 200]",
    extra_objects: list[Object] | None = None,
) -> list[Object]:
    """Catalog, page tree, one page and its content stream.

    The page's /Resources is given as raw dictionary text so a fixture can name
    the object numbers of whatever it appended through `extra_objects`, which
    start at 5.
    """
    resources_entry = f" /Resources << {resources} >>" if resources else ""
    objects: list[Object] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        f"<< /Type /Page /Parent 2 0 R /MediaBox {media_box}"
        f"{resources_entry} /Contents 4 0 R >>",
        content_stream(content),
    ]
    objects.extend(extra_objects or [])
    return objects


def simple_page_pdf(
    content: str,
    *,
    resources: str = "",
    media_box: str = "[0 0 200 200]",
    extra_objects: list[Object] | None = None,
) -> bytes:
    return build_pdf(
        simple_page_objects(
            content,
            resources=resources,
            media_box=media_box,
            extra_objects=extra_objects,
        )
    )


def postscript_function(body: str, *, domain: str, range_: str) -> bytes:
    """A Type 4 (PostScript calculator) function object."""
    return stream_object(
        f"/FunctionType 4 /Domain {domain} /Range {range_}",
        body.encode("latin-1"),
    )


def exponential_function(c0: str, c1: str, *, domain: str = "[0 1]") -> str:
    """A Type 2 (exponential interpolation) function object."""
    return f"<< /FunctionType 2 /Domain {domain} /C0 {c0} /C1 {c1} /N 1 >>"


class RenderedPage:
    """A renderable native page with its eager render: what the legacy threaded
    parser's render result gave the tests, under its names. `options` are the
    `RenderConfig` the eager render was made with (`scale`, ...)."""

    def __init__(self, page, **options):
        self.page = page
        self.options = options

    def get_image(self, scale: float | None = None, crop=None):
        """The page as a PIL RGBA image: the eager render, or a render with the
        same options at `scale`; `crop` is a `docling_pdf.Rect` in the cell frame
        (bottom-left origin)."""
        from PIL import Image

        import docling_pdf as dp

        options = dict(self.options, crop=crop)
        if scale is not None:
            options["scale"] = scale
        with self.page.render(dp.RenderConfig(**options)) as image:
            size, data = (image.width, image.height), image.pixels.tobytes()
        return Image.frombytes("RGBA", size, data)


def render_results(
    source,
    *,
    page_numbers: list[int] | None = None,
    decode: dict | None = None,
    **render_options,
) -> dict:
    """Decode and render a PDF on the native parser: `RenderedPage`s by page number.

    `decode` holds `PageRequest`'s decode options (the defaults otherwise);
    `render_options` are the eager `RenderConfig`'s (`scale`, ...). A failed page
    raises its error.
    """
    import docling_pdf as dp

    results = parse_results(
        source,
        page_numbers=page_numbers,
        renderable=True,
        eager=dp.RenderConfig(**render_options),
        **(decode or {}),
    )
    return {n: RenderedPage(r.page, **render_options) for n, r in results.items()}


def render_page(pdf_bytes: bytes, *, scale: float = 2.0, page_no: int = 1):
    """Parse and render one page of an in-memory PDF on the native parser.

    Glyphs kept and the page renderable, with an eager render at `scale`, as the
    legacy threaded parser rendered it. The result keeps what the tests need.
    """
    result = render_results(
        pdf_bytes, page_numbers=[page_no], decode={"keep_glyphs": True}, scale=scale
    ).get(page_no)
    assert result is not None, f"page {page_no} produced no render result"
    return result


def parse_annotations(source, *, password: str | None = None):
    """The annotations of a PDF (form, metadata, outline, structure tree), read
    through the threaded parser without decoding a page."""
    from io import BytesIO

    from docling_pdf.pdf_parser import (
        DoclingThreadedPdfParser,
        ThreadedPdfParserConfig,
    )

    parser = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=1)
    )
    if isinstance(source, bytes):
        source = BytesIO(source)
    key = parser.load(source, password=password)
    try:
        return parser.get_annotations(key)
    finally:
        parser.unload(key)


def as_source(source, password: str | None = None):
    import docling_pdf as dp

    if hasattr(source, "getvalue"):  # a BytesIO
        source = source.getvalue()
    if isinstance(source, bytes):
        return dp.Source.from_bytes(source, password)
    return dp.Source.from_file(source, password)


def parse_results(
    source,
    *,
    password: str | None = None,
    page_numbers: list[int] | None = None,
    **options,
) -> dict:
    """Decode a PDF on the native parser and return its results by page number.

    `source` is PDF bytes, a path or a BytesIO; only `page_numbers` are decoded when given;
    `options` are `PageRequest`'s decode options (`keep_glyphs`, ...). A failed
    page is a result that is false, and its `.page` raises its error.
    """
    import docling_pdf as dp

    parser = dp.Parser(threads=1)
    doc = parser.load(as_source(source, password))
    request = (
        dp.PageRequest.all(doc, **options)
        if page_numbers is None
        else dp.PageRequest.pages(doc, page_numbers, **options)
    )
    return {result.page_number: result for result in parser.run([request])}


def loaded_page_count(source, *, password: str | None = None) -> int:
    """The page count the native parser reports once `source` is loaded.

    No page is decoded. `source` is PDF bytes, a path or a BytesIO.
    """
    import docling_pdf as dp

    parser = dp.Parser(threads=1)
    return parser.page_count(parser.load(as_source(source, password)))


def parse_page(
    pdf_bytes: bytes, *, page_no: int = 1, do_char_normalization: bool = True
):
    """Parse one page of an in-memory PDF on the native parser, glyphs kept."""
    return parse_results(
        pdf_bytes,
        page_numbers=[page_no],
        keep_glyphs=True,
        char_normalization=do_char_normalization,
    )[page_no].page


class Box(NamedTuple):
    l: float  # noqa: E741 (docling-core's name)
    b: float
    r: float
    t: float

    @property
    def width(self) -> float:
        return self.r - self.l

    @property
    def height(self) -> float:
        return abs(self.t - self.b)


def cell_box(cell) -> Box:
    """The box over a cell's four corners, as docling-core's
    `BoundingRectangle.to_bounding_box()` computed it (bottom-left origin)."""
    xs = (cell.r_x0, cell.r_x1, cell.r_x2, cell.r_x3)
    ys = (cell.r_y0, cell.r_y1, cell.r_y2, cell.r_y3)
    return Box(min(xs), min(ys), max(xs), max(ys))


def table_boxes(table) -> list[Box]:
    """The rows of a table with x0, y0, x1, y1 columns (a `BoxTable`, ...)."""
    columns = (table.column(f).tolist() for f in ("x0", "y0", "x1", "y1"))
    return [Box(*row) for row in zip(*columns)]


def visible_image_boxes(page) -> list[Box]:
    """The page's visible images, each by its visible box where it has one: the
    bitmaps docling-core's page listed (`bitmap_resources`)."""
    return [
        Box(i.visible_x0, i.visible_y0, i.visible_x1, i.visible_y1)
        if i.has_visible_bbox
        else Box(i.x0, i.y0, i.x1, i.y1)
        for i in page.images()
        if i.is_visible
    ]


def structure_tree(source, *, password: str | None = None) -> dict | None:
    """The document's structure tree as the native `DocumentInfo` JSON (L159), or None."""
    import json

    import docling_pdf as dp

    parser = dp.Parser(threads=1)
    tree = parser.document_info(parser.load(as_source(source, password))).structure_tree
    return None if tree is None else json.loads(tree)


def structure_elements(tree: dict) -> list[dict]:
    """Every element of a structure tree, depth first (the logical content order)."""
    stack = list(reversed(tree.get("elements", [])))
    elements = []
    while stack:
        element = stack.pop()
        elements.append(element)
        stack.extend(
            k for k in reversed(element.get("kids", [])) if k["kind"] == "element"
        )
    return elements


def structure_bbox(element: dict) -> Box | None:
    """An element's Layout /BBox in the cell frame, as the JSON carries it."""
    bbox = element.get("bbox")
    return None if bbox is None else Box(bbox["l"], bbox["b"], bbox["r"], bbox["t"])


@dataclass(frozen=True)
class MarkedContentTag:
    index: int  # the char cell's row
    text: str
    box: Box
    mcid: int
    artifact_type: str | None
    artifact_subtype: str | None


def marked_content(page) -> list[MarkedContentTag]:
    """The char cells inside a marked-content sequence with an /MCID or inside an
    /Artifact: the legacy `get_marked_content()` tags, read from the native cells."""
    import docling_pdf as dp

    return [
        MarkedContentTag(
            i,
            c.text,
            cell_box(c),
            c.mcid,
            c.artifact_type or None,
            c.artifact_subtype or None,
        )
        for i, c in enumerate(page.cells(dp.CellKind.char_cells))
        if c.mcid >= 0 or c.artifact_type
    ]


def legacy_parse_results(
    source,
    *,
    decode_config=None,
    content_config=None,
    boundary_type=None,
    password: str | None = None,
    page_numbers: list[int] | None = None,
) -> dict:
    """Legacy path (until 5b.6): decode a PDF on the threaded parser and return its results by page number.

    `source` is PDF bytes, a path or a BytesIO; only `page_numbers` are decoded
    when given. A page that failed is a result with `success == False`, and its
    `get_page()` raises. The parser is unloaded before returning; the results
    keep what the tests need.
    """
    from io import BytesIO

    from docling_core.types.doc.page import PdfPageBoundaryType

    from docling_pdf.pdf_parser import (
        DoclingThreadedPdfParser,
        ThreadedPdfParserConfig,
    )

    parser = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(
            loglevel="fatal",
            threads=1,
            boundary_type=boundary_type or PdfPageBoundaryType.CROP_BOX,
            page_content_config=content_config,
        ),
        decode_config=decode_config,
    )
    if isinstance(source, bytes):
        source = BytesIO(source)
    key = parser.load(source, password=password, page_numbers=page_numbers)
    try:
        return {result.page_number: result for result in parser.iterate_results()}
    finally:
        parser.unload(key)
