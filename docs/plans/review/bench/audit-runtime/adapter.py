"""The "transitional adapter" of plan §11: docling-core's SegmentedPdfPage built from docling-pdf columns.

Builds what docling-parse 7.28.0's get_page() built for Docling's content config (word and line cells
materialized, bitmap placements without bytes, widgets, hyperlinks, the page geometry), field for field as
docling_parse/pdf_parser.py:_to_cells_from_decoder etc. did, including the per-cell rgba copy the plan calls out.

  faithful: validated pydantic construction, per-cell rgba copy (what 7.28.0 did)
  construct: model_construct() (no validation), still a per-cell rgba copy
"""

from __future__ import annotations

from docling_core.types.doc import BoundingBox, CoordOrigin
from docling_core.types.doc.page import (
    BitmapResource,
    BoundingRectangle,
    PdfHyperlink,
    PdfPageBoundaryType,
    PdfPageGeometry,
    PdfTextCell,
    PdfWidget,
    SegmentedPdfPage,
    TextDirection,
)
from docling_core.types.doc.document import ImageRefMode

import docling_pdf as dp

RGBA_DEFAULT = PdfTextCell.model_fields["rgba"].get_default(call_default_factory=True)
LTR, RTL = TextDirection.LEFT_TO_RIGHT, TextDirection.RIGHT_TO_LEFT
BL = CoordOrigin.BOTTOMLEFT


def _cells(t, construct):
    n = len(t)
    if n == 0:
        return []
    q = [getattr(t, f).tolist() for f in ("r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3")]
    text, fk, fn = t.text(), t.font_key(), t.font_name()
    rm, ltr, wd = t.rendering_mode.tolist(), t.left_to_right.tolist(), t.widget.tolist()
    out = []
    if construct:
        mk_r, mk_c = BoundingRectangle.model_construct, PdfTextCell.model_construct
        for i in range(n):
            out.append(mk_c(
                rect=mk_r(r_x0=q[0][i], r_y0=q[1][i], r_x1=q[2][i], r_y1=q[3][i], r_x2=q[4][i], r_y2=q[5][i],
                          r_x3=q[6][i], r_y3=q[7][i], coord_origin=BL),
                rgba=RGBA_DEFAULT.model_copy(), text=text[i], orig=text[i], font_key=fk[i], font_name=fn[i],
                widget=bool(wd[i]), text_direction=LTR if ltr[i] else RTL, index=i, rendering_mode=rm[i],
                confidence=1.0, from_ocr=False))
    else:
        for i in range(n):
            out.append(PdfTextCell(
                rect=BoundingRectangle(r_x0=q[0][i], r_y0=q[1][i], r_x1=q[2][i], r_y1=q[3][i], r_x2=q[4][i],
                                       r_y2=q[5][i], r_x3=q[6][i], r_y3=q[7][i]),
                rgba=RGBA_DEFAULT.model_copy(), text=text[i], orig=text[i], font_key=fk[i], font_name=fn[i],
                widget=bool(wd[i]), text_direction=LTR if ltr[i] else RTL, index=i, rendering_mode=rm[i]))
    return out


def _quad(x0, y0, x1, y1):
    return BoundingRectangle(r_x0=x0, r_y0=y0, r_x1=x1, r_y1=y0, r_x2=x1, r_y2=y1, r_x3=x0, r_y3=y1)


def _bbox(r):
    return BoundingBox(l=r.x0, b=r.y0, r=r.x1, t=r.y1, coord_origin=BL)


def segmented_page(page, construct=False):
    g = page.geometry
    crop = g.crop
    dim = PdfPageGeometry(
        angle=0.0, boundary_type=PdfPageBoundaryType.CROP_BOX, rect=_quad(crop.x0, crop.y0, crop.x1, crop.y1),
        art_bbox=_bbox(g.art), media_bbox=_bbox(g.media), trim_bbox=_bbox(g.trim), crop_bbox=_bbox(crop),
        bleed_bbox=_bbox(g.bleed))
    words = _cells(page.cells(dp.CellKind.word_cells), construct)
    lines = _cells(page.cells(dp.CellKind.line_cells), construct)
    im = page.images()
    bitmaps = []
    vis, hv = im.is_visible.tolist(), im.has_visible_bbox.tolist()
    cols = [getattr(im, f).tolist() for f in ("x0", "y0", "x1", "y1", "visible_x0", "visible_y0", "visible_x1",
                                              "visible_y1")]
    for i in range(len(im)):
        if not vis[i]:
            continue
        b = [c[i] for c in (cols[4:] if hv[i] else cols[:4])]
        bitmaps.append(BitmapResource(index=len(bitmaps), rect=_quad(*b), uri=None, image=None,
                                      mode=ImageRefMode.PLACEHOLDER))
    w = page.widgets()
    wc = [getattr(w, f).tolist() for f in ("x0", "y0", "x1", "y1")]
    wt, wdsc, wfn, wft, wap, wff = (w.text(), w.description(), w.field_name(), w.field_type(),
                                    w.appearance_state(), w.field_flags.tolist())
    widgets = [PdfWidget(index=i, rect=_quad(wc[0][i], wc[1][i], wc[2][i], wc[3][i]), widget_text=wt[i] or None,
                         widget_description=wdsc[i] or None, widget_field_name=wfn[i] or None,
                         widget_field_type=wft[i] or None, widget_field_flags=wff[i],
                         widget_appearance_state=wap[i] or None) for i in range(len(w))]
    h = page.hyperlinks()
    hc = [getattr(h, f).tolist() for f in ("x0", "y0", "x1", "y1")]
    hu = h.uri()
    links = [PdfHyperlink(index=i, rect=_quad(hc[0][i], hc[1][i], hc[2][i], hc[3][i]), uri=hu[i] or None)
             for i in range(len(h))]
    sp = SegmentedPdfPage(dimension=dim, char_cells=[], word_cells=words, textline_cells=lines,
                          has_chars=False, has_words=len(words) > 0, has_lines=len(lines) > 0,
                          bitmap_resources=bitmaps, shapes=[], widgets=widgets, hyperlinks=links)
    return sp
