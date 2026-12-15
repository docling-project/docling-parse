"""Plain values of the one editor's reads, for the editor tests' comparisons.

`docling_pdf.PdfEditor` returns typed tables (`info()`), JSON text and `Rect`s
(spec §11); pages are 1-based. These helpers turn them into the dicts and
lists the tests compare, with 1-based "page" values. pypdf-shaped reads are
`docling_pdf.compat.pypdf`'s, tested there.
"""

import json
import math
from typing import Any

from docling_pdf import DestinationKind, PdfEditor, TextMode

# The PDF name of each destination kind (ISO 32000-1, 12.3.2.2)
_KINDS = {
    DestinationKind.none: None,
    DestinationKind.xyz: "/XYZ",
    DestinationKind.fit: "/Fit",
    DestinationKind.fit_h: "/FitH",
    DestinationKind.fit_v: "/FitV",
    DestinationKind.fit_r: "/FitR",
    DestinationKind.fit_b: "/FitB",
    DestinationKind.fit_bh: "/FitBH",
    DestinationKind.fit_bv: "/FitBV",
    DestinationKind.unknown: None,
}


def text(editor: PdfEditor, page_no: int, *, layout: bool = False) -> str:
    """The page's text with unsaved edits, decoded without shapes and bitmaps."""
    with editor.page(
        page_no, keep_shapes=False, keep_bitmaps=False, create_word_cells=layout
    ) as page:
        return page.text(TextMode.layout if layout else TextMode.plain)


def rendered_page(editor: PdfEditor, page_no: int, scale: float = 1.0) -> Any:
    """The page rendered as a PIL RGBA image: a copy, independent of the native image."""
    from PIL import Image

    with editor.page(page_no, True) as page, page.render(scale) as image:
        return Image.frombytes(
            "RGBA", (image.width, image.height), image.pixels.tobytes()
        )


def add_blank_page(editor: PdfEditor, width: float, height: float) -> Any:
    """An empty page at the end."""
    return editor.insert_blank_page(editor.page_count() + 1, width=width, height=height)


def fields(editor: PdfEditor) -> dict[str, dict[str, Any]]:
    return json.loads(editor.get_fields())


def obj(editor: PdfEditor, object_id: int, depth: int = 3) -> Any:
    return json.loads(editor.get_object(object_id=object_id, depth=depth))


def annotations(view: Any) -> list[dict[str, Any]]:
    return json.loads(view.annotations)


def outline(editor: PdfEditor) -> list[dict[str, Any]]:
    """The outline as a tree: "title", "page" (1-based or None), "url",
    "open", "id" and "children"."""
    tree: list[dict[str, Any]] = []
    stack: list[tuple[int, list[dict[str, Any]]]] = [(-1, tree)]
    with editor.info() as info:
        for item in info.outline():
            node: dict[str, Any] = {
                "title": item.title,
                "page": item.page if item.has_page else None,
                "url": item.url or None,
                "open": item.open,
                "id": item.object,
                "children": [],
            }
            while stack[-1][0] >= item.level:
                stack.pop()
            stack[-1][1].append(node)
            stack.append((item.level, node["children"]))
    return tree


def _destination(row: Any) -> dict[str, Any]:
    return {
        "page": row.page if row.has_page else None,
        "kind": _KINDS[DestinationKind(row.kind)],
        "arguments": [None if math.isnan(v) else v for v in row.arguments],
    }


def named_destinations(editor: PdfEditor) -> dict[str, dict[str, Any]]:
    with editor.info() as info:
        return {row.name: _destination(row) for row in info.named_destinations()}


def open_destination(editor: PdfEditor) -> dict[str, Any] | None:
    with editor.info() as info:
        return next(map(_destination, info.open_destination()), None)


def page_labels(editor: PdfEditor) -> list[str]:
    with editor.info() as info:
        return [info.page_label(n) for n in range(1, editor.page_count() + 1)]


def metadata(editor: PdfEditor) -> dict[str, str]:
    with editor.info() as info:
        return {entry.key: entry.value for entry in info.info()}


def text_fields(editor: PdfEditor) -> dict[str, str]:
    """The value of every text field, by fully qualified name."""
    return {
        name: field["value"]
        for name, field in fields(editor).items()
        if field["kind"] == "text"
    }


def reader(editor: PdfEditor) -> Any:
    """The editor's current state on the pypdf shim, for the reads it owns
    (metadata dict, XMP text, encryption and permissions dicts, attachments,
    scripts, page layout and mode, viewer preferences)."""
    from docling_pdf.compat.pypdf import PdfReader

    return PdfReader(editor)


def box(rect: Any) -> tuple[float, float, float, float]:
    """(x0, y0, x1, y1) of a `Rect`, which has no equality of its own."""
    return (rect.x0, rect.y0, rect.x1, rect.y1)


def size(rect: Any) -> tuple[float, float]:
    """(width, height) of a `Rect`."""
    return (rect.x1 - rect.x0, rect.y1 - rect.y0)
