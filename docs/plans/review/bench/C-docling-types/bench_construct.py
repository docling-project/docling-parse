"""Per-cell construction cost of the candidate representations (pure Python, no getter cost)."""
import copy
import timeit

from docling_core.types.doc.base import BoundingBox, CoordOrigin
from docling_core.types.doc.page import (
    BoundingRectangle,
    PdfCellRenderingMode,
    PdfTextCell,
    TextDirection,
)

RGBA = PdfTextCell.model_fields["rgba"].get_default(call_default_factory=True)
V = dict(x0=1.0, y0=2.0, x1=3.0, y1=4.0, text="word", font_key="F1", font_name="/Helvetica", mode=0)
BL = CoordOrigin.BOTTOMLEFT
LTR = TextDirection.LEFT_TO_RIGHT
FILL = PdfCellRenderingMode.FILL_TEXT


def validated(i, v=V):  # what docling_parse/pdf_parser.py:621-655 does today
    return PdfTextCell(
        rect=BoundingRectangle(r_x0=v["x0"], r_y0=v["y0"], r_x1=v["x1"], r_y1=v["y0"],
                               r_x2=v["x1"], r_y2=v["y1"], r_x3=v["x0"], r_y3=v["y1"]),
        rgba=RGBA.model_copy(), text=v["text"], orig=v["text"], font_key=v["font_key"],
        font_name=v["font_name"], widget=False, text_direction=LTR, index=i, rendering_mode=v["mode"],
    )


def constructed(i, v=V):  # model_construct, nested
    return PdfTextCell.model_construct(
        rect=BoundingRectangle.model_construct(r_x0=v["x0"], r_y0=v["y0"], r_x1=v["x1"], r_y1=v["y0"],
                                               r_x2=v["x1"], r_y2=v["y1"], r_x3=v["x0"], r_y3=v["y1"],
                                               coord_origin=BL),
        rgba=RGBA, text=v["text"], orig=v["text"], font_key=v["font_key"], font_name=v["font_name"],
        widget=False, text_direction=LTR, index=i, rendering_mode=FILL, confidence=1.0, from_ocr=False,
    )


_new = object.__new__
_set = object.__setattr__
CELL_FIELDS = frozenset(PdfTextCell.model_fields)
RECT_FIELDS = frozenset(BoundingRectangle.model_fields)


def raw(i, v=V):  # what a C++ producer could do via the C API: __new__ + fill __dict__ (no validation)
    r = _new(BoundingRectangle)
    _set(r, "__dict__", {"r_x0": v["x0"], "r_y0": v["y0"], "r_x1": v["x1"], "r_y1": v["y0"],
                         "r_x2": v["x1"], "r_y2": v["y1"], "r_x3": v["x0"], "r_y3": v["y1"], "coord_origin": BL})
    _set(r, "__pydantic_fields_set__", set(RECT_FIELDS))
    _set(r, "__pydantic_extra__", None)
    _set(r, "__pydantic_private__", None)
    c = _new(PdfTextCell)
    _set(c, "__dict__", {"index": i, "rgba": RGBA, "rect": r, "text": v["text"], "orig": v["text"],
                         "text_direction": LTR, "confidence": 1.0, "from_ocr": False, "rendering_mode": FILL,
                         "widget": False, "font_key": v["font_key"], "font_name": v["font_name"]})
    _set(c, "__pydantic_fields_set__", set(CELL_FIELDS))  # must be a fresh mutable set: assignment adds to it
    _set(c, "__pydantic_extra__", None)
    _set(c, "__pydantic_private__", None)
    return c


class SlotRect:
    __slots__ = ("r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3", "coord_origin")


class SlotCell:  # stand-in for a nanobind object holding the same fields
    __slots__ = ("index", "rect", "text", "orig", "font_key", "font_name", "rendering_mode")


def slots(i, v=V):
    r = SlotRect()
    r.r_x0 = v["x0"]; r.r_y0 = v["y0"]; r.r_x1 = v["x1"]; r.r_y1 = v["y0"]
    r.r_x2 = v["x1"]; r.r_y2 = v["y1"]; r.r_x3 = v["x0"]; r.r_y3 = v["y1"]; r.coord_origin = BL
    c = SlotCell()
    c.index = i; c.rect = r; c.text = v["text"]; c.orig = v["text"]
    c.font_key = v["font_key"]; c.font_name = v["font_name"]; c.rendering_mode = 0
    return c


N = 20000
for name, fn in [("validated (today)", validated), ("model_construct", constructed),
                 ("raw __dict__ fill", raw), ("__slots__ object", slots)]:
    t = min(timeit.repeat(lambda: [fn(i) for i in range(N)], number=1, repeat=5))
    print(f"{name:22s}: {t / N * 1e6:6.2f} us/cell")

c = validated(1)
raw_c = raw(1)
assert raw_c.model_dump() == c.model_dump(), "raw-filled model must dump identically"
assert isinstance(raw_c, PdfTextCell)
h = 100.0
for name, stmt in [
    ("cell.to_top_left_origin (docling flip)", lambda: c.to_top_left_origin(h)),
    ("cell.rect.to_bounding_box()", lambda: c.rect.to_bounding_box()),
    ("copy.deepcopy(cell) (get_cells_in_bbox)", lambda: copy.deepcopy(c)),
    ("cell.model_copy(deep=False)", lambda: c.model_copy()),
    ("BoundingBox(...) validated", lambda: BoundingBox(l=0, t=1, r=2, b=3, coord_origin=BL)),
]:
    t = min(timeit.repeat(stmt, number=N, repeat=5))
    print(f"{name:42s}: {t / N * 1e6:6.2f} us/op")
