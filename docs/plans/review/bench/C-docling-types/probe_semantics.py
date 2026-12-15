"""Probe how pydantic/docling-core treat a non-pydantic object registered as a virtual subclass.

The "native" class here is a plain __slots__ Python class standing in for a nanobind class.
"""
import copy
import pickle
import warnings

from docling_core.types.doc.base import BoundingBox, CoordOrigin
from docling_core.types.doc.page import (
    BoundingRectangle,
    PdfCellRenderingMode,
    PdfPageBoundaryType,
    PdfPageGeometry,
    PdfTextCell,
    SegmentedPdfPage,
    TextCell,
    TextDirection,
)
from pydantic import BaseModel


class NativeRect:
    __slots__ = ("r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3", "coord_origin")

    def __init__(self, x0, y0, x1, y1):
        self.r_x0, self.r_y0, self.r_x1, self.r_y1 = x0, y0, x1, y0
        self.r_x2, self.r_y2, self.r_x3, self.r_y3 = x1, y1, x0, y1
        self.coord_origin = CoordOrigin.BOTTOMLEFT

    # borrow the docling-core behaviour (methods are plain functions over attributes)
    to_bounding_box = BoundingRectangle.to_bounding_box


class NativeCell:
    __slots__ = ("rect", "text", "orig", "index", "font_name", "font_key", "rendering_mode",
                 "widget", "text_direction", "confidence", "from_ocr", "rgba")

    def __init__(self, i):
        self.rect = NativeRect(i, 0, i + 1, 1)
        self.text = self.orig = f"w{i}"
        self.index = i
        self.font_name = "/Helvetica"
        self.font_key = "F1"
        self.rendering_mode = PdfCellRenderingMode.FILL_TEXT
        self.widget = False
        self.text_direction = TextDirection.LEFT_TO_RIGHT
        self.confidence = 1.0
        self.from_ocr = False
        self.rgba = None

    to_bounding_box = TextCell.to_bounding_box


def geometry():
    bb = BoundingBox(l=0, b=0, r=100, t=100, coord_origin=CoordOrigin.BOTTOMLEFT)
    return PdfPageGeometry(
        angle=0, boundary_type=PdfPageBoundaryType.CROP_BOX,
        rect=BoundingRectangle.from_bounding_box(bb),
        art_bbox=bb, media_bbox=bb, trim_bbox=bb, crop_bbox=bb, bleed_bbox=bb,
    )


def attempt(label, fn):
    with warnings.catch_warnings(record=True) as w:
        warnings.simplefilter("always")
        try:
            r = fn()
            print(f"[OK]   {label}: {r!r:.120}")
        except Exception as e:  # noqa: BLE001
            print(f"[FAIL] {label}: {type(e).__name__}: {str(e).splitlines()[0]:.160}")
        for x in w:
            print(f"       warning: {x.category.__name__}: {str(x.message).splitlines()[0]:.160}")


class ClusterLike(BaseModel):  # mirrors docling.datamodel.base_models.Cluster.cells
    cells: list[TextCell] = []


n = NativeCell(1)
print("== before registration")
attempt("isinstance(n, PdfTextCell)", lambda: isinstance(n, PdfTextCell))
attempt("ClusterLike(cells=[n])", lambda: ClusterLike(cells=[n]))
attempt("SegmentedPdfPage(textline_cells=[n])",
        lambda: SegmentedPdfPage(dimension=geometry(), char_cells=[], word_cells=[], textline_cells=[n]))

PdfTextCell.register(NativeCell)
BoundingRectangle.register(NativeRect)
print("== after PdfTextCell.register(NativeCell) [pydantic ModelMetaclass is an ABCMeta]")
attempt("type(PdfTextCell).__mro__", lambda: [c.__name__ for c in type(PdfTextCell).__mro__])
attempt("isinstance(n, PdfTextCell)", lambda: isinstance(n, PdfTextCell))
attempt("isinstance(n, TextCell)", lambda: isinstance(n, TextCell))
attempt("ClusterLike(cells=[n]) keeps identity",
        lambda: ClusterLike(cells=[n]).cells[0] is n)
attempt("SegmentedPdfPage(textline_cells=[n]) keeps identity",
        lambda: SegmentedPdfPage(dimension=geometry(), char_cells=[], word_cells=[], textline_cells=[n]).textline_cells[0] is n)
sp = SegmentedPdfPage(dimension=geometry(), char_cells=[], word_cells=[], textline_cells=[])
sp.textline_cells = [n]  # docling assigns lists this way (no validate_assignment)
attempt("SegmentedPdfPage.model_dump() with native cell", lambda: sp.model_dump())
attempt("SegmentedPdfPage.model_dump(mode='json') with native cell", lambda: sp.model_dump(mode="json"))
attempt("SegmentedPdfPage.model_dump_json() with native cell", lambda: sp.model_dump_json()[:80])
attempt("ClusterLike.model_construct(cells=[n]).model_dump()", lambda: ClusterLike.model_construct(cells=[n]).model_dump())
attempt("copy.deepcopy(n)", lambda: copy.deepcopy(n).text)
attempt("pickle.dumps(n)", lambda: len(pickle.dumps(n)))
attempt("get_cells_in_bbox(WORD)-like deepcopy path",
        lambda: len(SegmentedPdfPage.model_construct(dimension=geometry(), char_cells=[], word_cells=[n], textline_cells=[]).get_cells_in_bbox(
            cell_unit="word", bbox=BoundingBox(l=0, b=0, r=100, t=100))))
