"""Differential output check: docling-parse 7.28.0 (PyPI wheel) against docling-pdf HEAD.

Both libraries are imported into one interpreter (different module names, separately linked native code) and used
the way a client would: the old threaded parser with get_page()/SegmentedPdfPage, its queries and get_image(); the
new public docling_pdf API (Parser, PageRequest, Page tables, queries, render). Every page is compared field by field
(exact float equality) and pixel by pixel. Nothing here imports docling or the project's own test or bench code.

Modes:
  render    old: threaded renderer, scale 1, every content level materialized, bitmap bytes on
            new: renderable request, eager RenderConfig(scale=1), keep_image_bytes on    (matched settings)
  defaults  old: ThreadedPdfParserConfig()/DecodeConfig() defaults, parse only
            new: PageRequest.range(doc, a, b) with no option, parse only                  (each side's defaults)

Output: one JSON line per page (and one per document for document-level data) with per-table verdicts and the first
examples of each difference; summarise with parity_summary.py.

5c part 2 (L197, L202): the new `geometry` boxes and the destination points are in the page frame. The boxes are
compared with 7.28.0's minus its crop box origin (every mode decodes with the crop box); the outline points with
7.28.0's `destination.point` minus the target page's old crop box origin; and every outline, named and open
destination point (7.28.0 has none for the last two) with `from_user_space()` of its raw `arguments` on the target
page, decoded with the crop box ("dest_points", one line per document after its pages).

5c part 2 (L195 (4), L199): the annotation table, new side only (7.28.0 has none), as the axis box: its rows are the
page's /Annots dictionaries by position (the editor's own JSON walk), the editor view's table has the same rows and raw
/Rect, each page-frame rect is from_user_space() of the raw /Rect, and each widget and link row's `annotation` names a
row of that subtype with the same box ("annotation_table" per page; "annotation_rows" counts the rows).

5c part 2 (L194): on the scale-2 pages, page.crop(probe box 4, 1.0) and page.crop(probe box 4, 2.0) against 7.28.0's
get_image(scale, cropbox) pixel for pixel ("page_crop", "page_crop2"); no difference is allowed.

5c part 2 (L195 (5), --decoded-images, render mode): each visible IMAGES row with a 7.28.0 Pillow image
(`PdfBitmapResource.image.pil_image`, as RGBA) against the new `decoded_image(i)`: size, mean and max absolute
difference, the share of pixels off by more than 8, per class (the last filter and the mask from the page's render
export, the encoded image's colour model and bits per component); "decoded" per page. A listed difference, not a
pass or fail; parity_summary.py prints the class table.

5c part 3 (L236): render mode, one request per document without eager render for the first chunk's pages: on each,
render(1.0) and crop(<whole page>, 1.0), and render(2.0) on the scale-2 pages, against the eager page's render(1.0)
and render(2.0) byte for byte ("lazy"; "lazy_compared" counts the pages). No difference is allowed.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import math
import sys
import time
from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image as PILImage

import docling_pdf as dp
from docling_pdf import _native as dp_native
from docling_core.types.doc import BoundingBox, CoordOrigin
from docling_parse.pdf_parser import (
    ContentConfig,
    DecodeConfig,
    DoclingThreadedPdfParser,
    RenderConfig as OldRenderConfig,
    ThreadedPdfParserConfig,
)

MAX_EXAMPLES = 3


# ---------------------------------------------------------------- canonical rows
def old_cells(cells):
    rows, extra = [], Counter()
    for i, c in enumerate(cells):
        r = c.rect
        rows.append(
            (r.r_x0, r.r_y0, r.r_x1, r.r_y1, r.r_x2, r.r_y2, r.r_x3, r.r_y3,
             c.text, c.font_key, c.font_name, c.rendering_mode,
             c.text_direction.value == "left_to_right", bool(c.widget))
        )
        # fields of the old model that carry no decoder data: check they really carry none
        if c.orig != c.text:
            extra["orig!=text"] += 1
        if c.index != i:
            extra["index!=row"] += 1
        if (c.rgba.r, c.rgba.g, c.rgba.b, c.rgba.a) != (0, 0, 0, 255):
            extra["rgba!=default"] += 1
        if c.confidence != 1.0 or c.from_ocr:
            extra["ocr-fields"] += 1
    return rows, extra


CELL_FIELDS = ["r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3", "text", "font_key", "font_name",
               "rendering_mode", "left_to_right", "widget"]


def new_cells(t):
    cols = [list(getattr(t, f)) for f in CELL_FIELDS[:8]]
    text, fk, fn = t.text(), t.font_key(), t.font_name()
    rm, ltr, wd = list(t.rendering_mode), list(t.left_to_right), list(t.widget)
    rows = [
        (cols[0][i], cols[1][i], cols[2][i], cols[3][i], cols[4][i], cols[5][i], cols[6][i], cols[7][i],
         text[i], fk[i], fn[i], rm[i], bool(ltr[i]), bool(wd[i]))
        for i in range(len(t))
    ]
    clip = sum(t.has_clip_bbox)
    return rows, clip


# the axis box (5c part 1, L195 (6)): new side only, 7.28.0 has no such columns
AXIS_FIELDS = ["x0", "y0", "x1", "y1"]


def new_axis(t):
    c = [list(getattr(t, f)) for f in AXIS_FIELDS]
    return [(c[0][i], c[1][i], c[2][i], c[3][i]) for i in range(len(t))]


def axis_box_defects(n):
    """Per table, the rows whose box is inverted (x0 > x1 or y0 > y1) and, for cells, the rows whose box is not
    exactly the bounds of their four corners; the images, widgets and links boxes are checked for order. Only the
    tables with a defect are listed; None when there is none."""
    out = {}
    for kind in ("char", "word", "line"):
        inverted = not_bounds = 0
        for cell, box in zip(n[kind], n[kind + "_axis"]):
            xs, ys = cell[0:8:2], cell[1:8:2]
            inverted += box[0] > box[2] or box[1] > box[3]
            not_bounds += box != (min(xs), min(ys), max(xs), max(ys))
        if inverted or not_bounds:
            out[kind] = {"inverted": inverted, "not_corner_bounds": not_bounds}
    for kind in ("images", "widgets", "links"):
        inverted = sum(r[0] > r[2] or r[1] > r[3] for r in n[kind])
        if inverted:
            out[kind] = {"inverted": inverted}
    return out or None


SHAPE_FIELDS = ["points", "has_graphics_state", "line_width", "miter_limit", "line_cap", "line_join", "dash_phase",
                "dash_array", "flatness", "rgb_stroking", "rgb_filling"]


def old_shapes(shapes):
    rows, path_ids = [], Counter()
    for s in shapes:
        path_ids[s.index] += 1
        rows.append(
            (tuple((p[0], p[1]) for p in s.points), bool(s.has_graphics_state), s.line_width, s.miter_limit,
             s.line_cap, s.line_join, s.dash_phase, tuple(s.dash_array), s.flatness,
             (s.rgb_stroking.r, s.rgb_stroking.g, s.rgb_stroking.b),
             (s.rgb_filling.r, s.rgb_filling.g, s.rgb_filling.b))
        )
    multi = sum(1 for v in path_ids.values() if v > 1)
    return rows, multi


def new_shapes(t):
    xs, ys = t.x(), t.y()
    cols = {f: list(getattr(t, f)) for f in ["has_graphics_state", "line_width", "miter_limit", "line_cap",
                                             "line_join", "dash_phase", "flatness", "rgb_stroking_r",
                                             "rgb_stroking_g", "rgb_stroking_b", "rgb_filling_r", "rgb_filling_g",
                                             "rgb_filling_b"]}
    da = t.dash_array()
    rows = []
    for i in range(len(t)):
        rows.append(
            (tuple(zip(xs[i].tolist(), ys[i].tolist())), bool(cols["has_graphics_state"][i]), cols["line_width"][i],
             cols["miter_limit"][i], cols["line_cap"][i], cols["line_join"][i], cols["dash_phase"][i],
             tuple(da[i].tolist()), cols["flatness"][i],
             (cols["rgb_stroking_r"][i], cols["rgb_stroking_g"][i], cols["rgb_stroking_b"][i]),
             (cols["rgb_filling_r"][i], cols["rgb_filling_g"][i], cols["rgb_filling_b"][i]))
        )
    return rows


def pil_digest(im):
    if im is None:
        return None
    im = im.convert("RGBA")
    return hashlib.sha256(im.tobytes()).hexdigest()[:16] + f"/{im.width}x{im.height}"


def old_images(res):
    rows, digests = [], []
    for b in res:
        r = b.rect
        rows.append((r.r_x0, r.r_y0, r.r_x2, r.r_y2))
        pil = b.image.pil_image if b.image is not None else None
        digests.append(pil_digest(pil))
    return rows, digests


RAW_MODES = {dp.ColorModel.gray: "L", dp.ColorModel.rgb: "RGB", dp.ColorModel.cmyk: "CMYK",
             dp.ColorModel.other: "RGB"}


def decode_encoded(e):
    """Turn the new EncodedImage bytes into pixels the way the old Python model did (PIL), as a client would."""
    data = bytes(e.bytes)
    if not data:
        return None
    try:
        if e.format in (dp.ImageFormat.jpeg, dp.ImageFormat.jpx):
            return PILImage.open(io.BytesIO(data))
        if e.format == dp.ImageFormat.raw and e.bits_per_component == 8 and e.color_model in RAW_MODES:
            return PILImage.frombytes(RAW_MODES[e.color_model], (e.width, e.height), data)
        if e.color_model == dp.ColorModel.bilevel or e.bits_per_component == 1:
            return PILImage.frombytes("1", (e.width, e.height), data)
    except Exception:
        return None
    return None


def new_images(page, t, with_bytes):
    vis, hv = list(t.is_visible), list(t.has_visible_bbox)
    c = {f: list(getattr(t, f)) for f in ["x0", "y0", "x1", "y1", "visible_x0", "visible_y0", "visible_x1",
                                          "visible_y1"]}
    rows, digests, invisible = [], [], 0
    for i in range(len(t)):
        if not vis[i]:
            invisible += 1
            continue
        if hv[i]:
            rows.append((c["visible_x0"][i], c["visible_y0"][i], c["visible_x1"][i], c["visible_y1"][i]))
        else:
            rows.append((c["x0"][i], c["y0"][i], c["x1"][i], c["y1"][i]))
        if with_bytes:
            digests.append(pil_digest(decode_encoded(page.encoded_image(i))))
    return rows, digests, invisible


def decoded_record(page, old_pils):
    """L195 (5): visible IMAGES row k (the old side's resource k) against decoded_image; "old_none" where 7.28.0 had no
    Pillow image (B35)."""
    meta = {}
    for row in json.loads(dp_native._page_render_export(page)[1]):
        meta.setdefault(row["xobject_key"], row)
    out, k = [], 0
    for i, visible in enumerate(page.images().is_visible):
        if not visible:
            continue
        old = old_pils[k] if k < len(old_pils) else None
        k += 1
        e = page.encoded_image(i)
        m = meta.get(e.name, {})
        mask = "stencil" if m.get("image_mask") else "smask" if m.get("has_soft_mask") else "-"
        rec = {"cls": [(m.get("filters") or ["none"])[-1], e.color_model.name, e.bits_per_component, mask]}
        try:
            new = np.asarray(page.decoded_image(i).pixels)
        except dp.Error as ex:
            rec["new_error"] = type(ex).__name__
            out.append(rec)
            continue
        if old is None:  # 7.28.0 had no Pillow image (B35): the new pixels have nothing to compare with
            rec["old_none"] = 1
        elif new.shape != old.shape:
            rec["size"] = [list(old.shape), list(new.shape)]
        else:
            d = np.abs(old.astype(np.int16) - new.astype(np.int16))
            rec.update(n=int(d.shape[0] * d.shape[1]), mean=float(d.mean()), max=int(d.max()),
                       gt8=int((d.max(axis=2) > 8).sum()), rgb_max=int(d[..., :3].max()),
                       alpha_max=int(d[..., 3].max()))
        out.append(rec)
    return out


def ordered(r):
    """7.28.0's box with its corners ordered: the accepted change of L211 (widgets) and L212 (links), where the new
    side orders a /Rect stored reversed. The axis-box check still catches an unordered box on the new side."""
    return min(r.r_x0, r.r_x2), min(r.r_y0, r.r_y2), max(r.r_x0, r.r_x2), max(r.r_y0, r.r_y2)


def old_widgets(ws):
    return [(*ordered(w.rect), w.widget_text, w.widget_description,
             w.widget_field_name, w.widget_field_type, w.widget_field_flags, w.widget_appearance_state) for w in ws]


def new_widgets(t):
    c = [list(getattr(t, f)) for f in ["x0", "y0", "x1", "y1"]]
    tx, de, fn, ft, ap = t.text(), t.description(), t.field_name(), t.field_type(), t.appearance_state()
    ff = list(t.field_flags)
    return [(c[0][i], c[1][i], c[2][i], c[3][i], tx[i] or None, de[i] or None, fn[i] or None, ft[i] or None, ff[i],
             ap[i] or None) for i in range(len(t))]


def old_links(ls):
    return [(*ordered(h.rect), None if h.uri is None else str(h.uri)) for h in ls]


def new_links(t):
    c = [list(getattr(t, f)) for f in ["x0", "y0", "x1", "y1"]]
    u = t.uri()
    return [(c[0][i], c[1][i], c[2][i], c[3][i], u[i] or None) for i in range(len(t))]


def boxes_old(bbs):
    return [(b.l, b.b, b.r, b.t) for b in bbs]


def boxes_new(t):
    c = [list(getattr(t, f)) for f in ["x0", "y0", "x1", "y1"]]
    return list(zip(*c)) if c[0] else []


def bb(b):
    return (b.l, b.b, b.r, b.t)


def rect(r):
    return (r.x0, r.y0, r.x1, r.y1)


# ---------------------------------------------------------------- comparison
def feq(a, b):
    if a == b:
        return True
    if isinstance(a, float) and isinstance(b, float) and math.isnan(a) and math.isnan(b):
        return True
    if isinstance(a, tuple) and isinstance(b, tuple) and len(a) == len(b):
        return all(feq(x, y) for x, y in zip(a, b))
    return False


def compare_rows(name, old, new, fields=None):
    """Exact comparison of two row lists; returns None when equal, else a description."""
    if len(old) == len(new) and all(feq(a, b) for a, b in zip(old, new)):
        return None
    out = {"n_old": len(old), "n_new": len(new)}
    if len(old) != len(new):
        # first index where they diverge, and whether one is a prefix/multiset of the other
        k = next((i for i, (a, b) in enumerate(zip(old, new)) if not feq(a, b)), min(len(old), len(new)))
        out["first_diverge"] = k
        out["old_at"] = repr(old[k])[:300] if k < len(old) else None
        out["new_at"] = repr(new[k])[:300] if k < len(new) else None
        so, sn = Counter(map(repr, old)), Counter(map(repr, new))
        out["only_old"] = sum((so - sn).values())
        out["only_new"] = sum((sn - so).values())
        out["only_old_ex"] = [r[:200] for r in list((so - sn).elements())[:MAX_EXAMPLES]]
        out["only_new_ex"] = [r[:200] for r in list((sn - so).elements())[:MAX_EXAMPLES]]
        return out
    per_field, examples, rows = Counter(), [], 0
    for i, (a, b) in enumerate(zip(old, new)):
        if feq(a, b):
            continue
        rows += 1
        fl = fields or [str(j) for j in range(len(a))]
        diff_fields = [fl[j] for j in range(len(a)) if not feq(a[j], b[j])]
        for f in diff_fields:
            per_field[f] += 1
        if len(examples) < MAX_EXAMPLES:
            examples.append({"row": i, "fields": diff_fields,
                             "old": [repr(a[fl.index(f)])[:160] for f in diff_fields],
                             "new": [repr(b[fl.index(f)])[:160] for f in diff_fields]})
    out.update(rows_differ=rows, per_field=dict(per_field), examples=examples)
    return out


def pixel_diff(a, b):
    """Exact pixel comparison of two (h, w, 4) uint8 arrays."""
    if a.shape != b.shape:
        return {"shape_old": list(a.shape), "shape_new": list(b.shape)}
    if np.array_equal(a, b):
        return None
    d = np.abs(a.astype(np.int16) - b.astype(np.int16))
    any_ch = d.max(axis=2) > 0
    rgb_any = d[..., :3].max(axis=2) > 0
    ys, xs = np.nonzero(any_ch)
    return {
        "shape": list(a.shape), "px_differ": int(any_ch.sum()), "px_differ_rgb": int(rgb_any.sum()),
        "frac": round(float(any_ch.mean()), 6), "max_abs": int(d.max()),
        "n_gt8": int((d.max(axis=2) > 8).sum()),
        "bbox": [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())],
    }


# ---------------------------------------------------------------- per page
def old_page_record(res, render, scale2, decoded=False):
    rec = {"ok": bool(res.success)}
    if not res.success:
        rec["err"] = res.error_message[:200]
        return rec
    sp = res.get_page()
    d = sp.dimension
    rec["geom"] = {"crop": bb(d.crop_bbox), "media": bb(d.media_bbox), "bleed": bb(d.bleed_bbox),
                   "trim": bb(d.trim_bbox), "art": bb(d.art_bbox), "w": res.page_width, "h": res.page_height,
                   "angle": d.angle}
    extra = Counter()
    for kind, cells in (("char", sp.char_cells), ("word", sp.word_cells), ("line", sp.textline_cells)):
        rows, ex = old_cells(cells)
        rec[kind] = rows
        extra.update({f"{kind}:{k}": v for k, v in ex.items()})
    rec["shapes"], rec["multi_subpath_paths"] = old_shapes(sp.shapes)
    rec["images"], rec["image_px"] = old_images(sp.bitmap_resources)
    if decoded:  # the old Pillow images as RGBA arrays, for decoded_record
        rec["pil"] = [None if b.image is None else np.asarray(b.image.pil_image.convert("RGBA"))
                      for b in sp.bitmap_resources]
    rec["widgets"] = old_widgets(sp.widgets)
    rec["links"] = old_links(sp.hyperlinks)
    rec["shape_lines"] = boxes_old(res.get_shape_lines())
    rec["conn_bounds"] = boxes_old(res.get_connected_shape_bounding_boxes())
    rec["marked"] = [(t.index, t.text, t.mcid, t.artifact_type, t.artifact_subtype) for t in res.get_marked_content()]
    w, h = res.page_width, res.page_height
    rec["probes"] = probe_boxes(w, h, sp)
    rec["intersects"] = [
        res.intersects_with(bbox=BoundingBox(l=b[0], b=b[1], r=b[2], t=b[3], coord_origin=CoordOrigin.BOTTOMLEFT),
                            chars=m == "c", shapes=m == "s", bitmaps=m == "b")
        for b in rec["probes"] for m in "csb"
    ]
    rec["extra"] = dict(extra)
    if render:
        rec["img"] = np.asarray(res.get_image().convert("RGBA"))
        crop = rec["probes"][4]
        rec["crop"] = np.asarray(
            res.get_image(scale=1.0, cropbox=BoundingBox(l=crop[0], b=crop[1], r=crop[2], t=crop[3],
                                                         coord_origin=CoordOrigin.BOTTOMLEFT)).convert("RGBA"))
        if scale2:
            rec["img2"] = np.asarray(res.get_image(scale=2.0).convert("RGBA"))
            rec["crop2"] = np.asarray(
                res.get_image(scale=2.0, cropbox=BoundingBox(l=crop[0], b=crop[1], r=crop[2], t=crop[3],
                                                             coord_origin=CoordOrigin.BOTTOMLEFT)).convert("RGBA"))
    return rec


def probe_boxes(w, h, sp=None):
    # a 3x3 grid, the whole page and a middle box; in the cell frame (bottom-left origin)
    out = []
    for i in range(3):
        for j in range(3):
            out.append((w * i / 3, h * j / 3, w * (i + 1) / 3, h * (j + 1) / 3))
    out.append((0.0, 0.0, w, h))
    out[4] = (w * 0.31, h * 0.27, w * 0.73, h * 0.61)  # odd fractions, exercises crop rounding
    return out


def new_page_record(page, render, scale2, with_bytes):
    rec = {"ok": True}
    g = page.geometry
    rec["geom"] = {"crop": rect(g.crop), "media": rect(g.media), "bleed": rect(g.bleed), "trim": rect(g.trim),
                   "art": rect(g.art), "w": g.width, "h": g.height, "rotation": g.rotation}
    clips = {}
    for kind, ck in (("char", dp.CellKind.char_cells), ("word", dp.CellKind.word_cells),
                     ("line", dp.CellKind.line_cells)):
        t = page.cells(ck)
        rec[kind], clips[kind] = new_cells(t)
        rec[kind + "_axis"] = new_axis(t)
        if kind == "char":
            mc, at, st, tx = list(t.mcid), t.artifact_type(), t.artifact_subtype(), t.text()
            rec["marked"] = [(i, tx[i], mc[i], at[i] or None, st[i] or None) for i in range(len(t))
                             if mc[i] >= 0 or at[i]]
    rec["clip_rows"] = clips
    rec["shapes"] = new_shapes(page.shapes())
    rec["images"], rec["image_px"], rec["invisible_images"] = new_images(page, page.images(), with_bytes)
    rec["widgets"] = new_widgets(page.widgets())
    rec["links"] = new_links(page.hyperlinks())
    rec["shape_lines"] = boxes_new(page.shape_lines())
    rec["conn_bounds"] = boxes_new(page.connected_shape_bounds())
    probes = probe_boxes(g.width, g.height)
    rec["probes"] = probes
    masks = {"c": dp.ContentMask.chars, "s": dp.ContentMask.shapes, "b": dp.ContentMask.bitmaps}
    rec["intersects"] = [page.intersects(dp.Rect(*b), masks[m]) for b in probes for m in "csb"]
    if render:
        rec["img"] = np.asarray(page.render(dp.RenderConfig(scale=1.0)).pixels)
        c = probes[4]
        rec["crop"] = np.asarray(page.render(dp.RenderConfig(scale=1.0, crop=dp.Rect(*c))).pixels)
        if scale2:
            rec["img2"] = np.asarray(page.render(2.0).pixels)
            rec["pcrop1"] = np.asarray(page.crop(dp.Rect(*c), 1.0).pixels)
            rec["pcrop2"] = np.asarray(page.crop(dp.Rect(*c), 2.0).pixels)
    return rec


def compare_page(o, n):
    out = {}
    if not o["ok"]:
        out["old_error"] = o.get("err")
        return out
    go, gn = o["geom"], n["geom"]
    gd = {k: (go_frame(go, k), gn[k]) for k in ("crop", "media", "bleed", "trim", "art", "w", "h")
          if not feq(go_frame(go, k), gn[k])}
    if gd:
        out["geom"] = {k: [repr(v[0]), repr(v[1])] for k, v in gd.items()}
    if go["crop"][:2] != (0.0, 0.0):
        out["geom_mapped"] = 1  # the page's boxes moved (L197); compared after the mapping
    out["rotation_vs_angle"] = [go["angle"], gn["rotation"]] if go["angle"] != gn["rotation"] else None
    for kind in ("char", "word", "line"):
        out[kind] = compare_rows(kind, o[kind], n[kind], CELL_FIELDS)
    out["counts"] = {k: len(o[k]) for k in ("char", "word", "line", "shapes", "images", "widgets", "links")}
    out["axis_box"] = axis_box_defects(n)
    out["shapes"] = compare_rows("shapes", o["shapes"], n["shapes"], SHAPE_FIELDS)
    out["images"] = compare_rows("images", o["images"], n["images"], ["x0", "y0", "x1", "y1"])
    if n["image_px"]:
        out["image_px"] = compare_image_px(o["image_px"], n["image_px"])
    out["widgets"] = compare_rows("widgets", o["widgets"], n["widgets"])
    out["links"] = compare_rows("links", o["links"], n["links"])
    out["shape_lines"] = compare_rows("shape_lines", o["shape_lines"], n["shape_lines"])
    out["conn_bounds"] = compare_rows("conn_bounds", o["conn_bounds"], n["conn_bounds"])
    out["marked"] = compare_rows("marked", o["marked"], n["marked"])
    if not feq(tuple(o["probes"]), tuple(n["probes"])):
        out["probes_differ"] = True
    out["intersects"] = None if o["intersects"] == n["intersects"] else {
        "differ": sum(a != b for a, b in zip(o["intersects"], n["intersects"]))}
    out["old_extra"] = o["extra"] or None
    out["new_only"] = {"clip_rows": n["clip_rows"], "invisible_images": n["invisible_images"],
                       "multi_subpath_paths_old": o["multi_subpath_paths"]}
    if "img" in o:
        out["render"] = pixel_diff(o["img"], n["img"])
        out["render_rgb_equal"] = (o["img"].shape == n["img"].shape
                                   and np.array_equal(o["img"][..., :3], n["img"][..., :3]))
        out["crop"] = pixel_diff(o["crop"], n["crop"])
        if "img2" in o:
            out["render2"] = pixel_diff(o["img2"], n["img2"])
            out["page_crop"] = pixel_diff(o["crop"], n["pcrop1"])
            out["page_crop2"] = pixel_diff(o["crop2"], n["pcrop2"])
            out["page_crops"] = 1  # compared
    return {k: v for k, v in out.items() if v is not None}


def go_frame(go, k):
    """7.28.0's value of geometry field k in the page frame: a box minus the old crop box origin (L197)."""
    if k in ("w", "h"):
        return go[k]
    x, y = go["crop"][0], go["crop"][1]
    b = go[k]
    return (b[0] - x, b[1] - y, b[2] - x, b[3] - y)


def compare_image_px(o, n):
    if len(o) != len(n):
        return {"n_old": len(o), "n_new": len(n)}
    c = Counter()
    ex = []
    for a, b in zip(o, n):
        if a == b:
            c["equal" if a else "both_none"] += 1
        elif a is None:
            c["old_none_new_px"] += 1
        elif b is None:
            c["old_px_new_undecodable"] += 1
        elif a.split("/")[1] != b.split("/")[1]:
            c["size_differs"] += 1
            ex.append([a, b])
        else:
            c["pixels_differ"] += 1
            ex.append([a, b])
    return {"counts": dict(c), "examples": ex[:MAX_EXAMPLES]} if set(c) - {"equal", "both_none"} else None


# ---------------------------------------------------------------- document level
def toc_old(root):
    out = []

    def walk(items, level):
        for it in items:
            d = it.destination
            out.append((it.text, level, None if d is None else d.page_no))
            walk(it.children, level + 1)

    if root is not None:
        walk(root.children, 0)
    return out


def toc_new(t):
    titles, lv, hp, pg = t.title(), list(t.level), list(t.has_page), list(t.page)
    return [(titles[i], lv[i], pg[i] if hp[i] else None) for i in range(len(t))]


def toc_old_points(root):
    """Per item, depth-first: the target page, 7.28.0's destination point (or None) and page size."""
    out = []

    def walk(items):
        for it in items:
            d = it.destination
            out.append(None if d is None else
                       (d.page_no, None if d.point is None else (d.point.x, d.point.y),
                        (d.page_size.width, d.page_size.height)))
            walk(it.children)

    if root is not None:
        walk(root.children)
    return out


def toc_new_points(t):
    hp, pg, hpt, x, y = list(t.has_page), list(t.page), list(t.has_point), list(t.x), list(t.y)
    w, h = list(t.page_width), list(t.page_height)
    return [(pg[i], (x[i], y[i]) if hpt[i] else None, (w[i], h[i])) if hp[i] else None for i in range(len(t))]


# outline.h / enums.h: the argument index of the left and top coordinates by destination kind
LEFT = {1: 0, 4: 0, 8: 0, 5: 0}  # XYZ, FIT_V, FIT_BV, FIT_R
TOP = {1: 1, 3: 0, 7: 0, 5: 3}  # XYZ, FIT_H, FIT_BH, FIT_R


def dest_points(info):
    """Every outline, named and open destination point, by target page: (table, row, kind, arguments, x, y)."""
    by_page = {}
    for name, t in (("outline", info.outline()), ("named", info.named_destinations()),
                    ("open", info.open_destination())):
        hp, pg, hpt, kd = list(t.has_page), list(t.page), list(t.has_point), list(t.kind)
        x, y, args = list(t.x), list(t.y), [list(a) for a in t.arguments()]
        for i in range(len(t)):
            if hp[i] and hpt[i]:
                by_page.setdefault(pg[i], []).append((name, i, kd[i], args[i], x[i], y[i]))
    return by_page


def arg(args, i):
    return args[i] if i is not None and i < len(args) and not math.isnan(args[i]) else None


def check_dest_points(page, items, media_left):
    """L202 (2), new side: each point equals from_user_space() of its raw arguments on this crop-box page (the
    media box's left edge, in PDF user space, for a missing left, as outline.h)."""
    out = []
    for name, i, kind, args, x, y in items:
        left, top = arg(args, LEFT.get(kind)), arg(args, TOP.get(kind))
        want = page.from_user_space(media_left if left is None else left, top) if top is not None else None
        if want != (x, y):
            out.append([name, i, kind, args, [x, y], want])
    return out


# 5c part 2 (L195 (4), L199): the annotation table, new side only
RAW_RECT = ["rect_x0", "rect_y0", "rect_x1", "rect_y1"]


def nan_eq(a, b):
    return a == b or (math.isnan(a) and math.isnan(b))


def table_rows(t, frame):
    cols = [list(t.index), t.subtype()] + [list(getattr(t, f)) for f in RAW_RECT + (AXIS_FIELDS if frame else [])]
    return [tuple(c[i] for c in cols) for i in range(len(t))]


def annotation_record(page, view):
    """The parser's rows (index, subtype, raw rect, page-frame rect), the editor view's (index, subtype, raw rect), the
    "index" of each entry of the view's JSON (the editor's own /Annots walk), and each widget and link row's
    (annotation, box)."""
    return {"rows": table_rows(page.annotations(), True), "view": table_rows(view.annotation_table(), False),
            "json": [a["index"] for a in json.loads(view.annotations)],
            "subsets": {kind: list(zip(t.annotation, *[list(getattr(t, f)) for f in AXIS_FIELDS]))
                        for kind, t in (("/Widget", page.widgets()), ("/Link", page.hyperlinks()))}}


def annotation_defects(page, a):
    """Per check, the rows (pages for the first two) that fail it; None when there is none."""
    out = Counter()
    rows = a["rows"]
    out["positions"] += [r[0] for r in rows] != a["json"]
    out["editor_rows"] += len(a["view"]) != len(rows) or any(
        v[:2] != r[:2] or not all(map(nan_eq, v[2:6], r[2:6])) for v, r in zip(a["view"], rows))
    for r in rows:
        raw = r[2:6]
        want = (math.nan,) * 4 if any(map(math.isnan, raw)) else rect(page.from_user_space(dp.Rect(*raw)))
        out["page_frame"] += not all(map(nan_eq, r[6:10], want))
    by_index = {r[0]: r for r in rows}
    worst = 0.0
    for kind, parts in a["subsets"].items():
        for at, *box in parts:
            if at >= 0:  # -1: the page's non-standard /Annot key
                r = by_index.get(at)
                out["subset_" + kind[1:].lower()] += r is None or r[1] != kind or tuple(box) != r[6:10]
                if r is not None and r[1] == kind:
                    worst = max(worst, *(abs(u - v) for u, v in zip(box, r[6:10])))
    out = {k: v for k, v in out.items() if v}
    if worst:  # a box that differs only past qpdf's six decimals of a copied page's /Rect is that rewrite
        out["subset_max_abs"] = worst
    return out or None


def compare_toc_points(old, new, crop_origin):
    """7.28.0's outline point minus the target page's old crop box origin equals the new point; page sizes equal."""
    c, ex = Counter(), []
    if len(old) != len(new):
        return {"n_old": len(old), "n_new": len(new)}
    for i, (a, b) in enumerate(zip(old, new)):
        if a is None or b is None:
            c["equal" if a == b else "page_differs"] += 1
            continue
        if a[0] != b[0] or not feq(a[2], b[2]):
            c["page_or_size_differs"] += 1
            ex.append([i, a, b])
        elif a[1] is None or b[1] is None:
            c["equal" if a[1] == b[1] else "has_point_differs"] += 1
        elif a[0] not in crop_origin:
            c["target_not_run"] += 1
        else:
            ox, oy = crop_origin[a[0]]
            if (a[1][0] - ox, a[1][1] - oy) == b[1]:
                c["equal_mapped" if (ox, oy) != (0.0, 0.0) else "equal"] += 1
            else:
                c["point_differs"] += 1
                ex.append([i, a, b, [ox, oy]])
    return {"counts": dict(c), "examples": ex[:MAX_EXAMPLES]}


def doc_level(old_parser, key, info, path):
    a = old_parser.get_annotations(key)
    rec = {}
    old_lang = a.language if a else None
    old_xmp = a.meta_xml if a else None
    rec["language"] = None if old_lang == info.language else [old_lang, info.language]
    rec["xmp"] = None if old_xmp == info.xmp_text else [repr(old_xmp)[:120], repr(info.xmp_text)[:120]]
    to, tn = toc_old(a.table_of_contents if a else None), toc_new(info.outline())
    rec["toc"] = compare_rows("toc", to, tn, ["title", "level", "page"])
    rec["toc_n"] = len(to)
    rec["_toc_points"] = (toc_old_points(a.table_of_contents if a else None), toc_new_points(info.outline()))
    old_struct = a.structure if a else None
    new_struct = info.structure_tree
    rec["structure"] = [old_struct is not None, new_struct is not None]
    rec["form_old"] = bool(a and a.form)
    return {k: v for k, v in rec.items() if v is not None}


# ---------------------------------------------------------------- driver
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pdf-dir", required=True)
    ap.add_argument("--files", help="file with one PDF name per line (default: every *.pdf, sorted)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--mode", choices=["render", "defaults"], default="render")
    ap.add_argument("--threads", type=int, default=8)
    ap.add_argument("--chunk", type=int, default=16)
    ap.add_argument("--scale2-every", type=int, default=7, help="also compare scale-2 renders of every Nth page")
    ap.add_argument("--max-pages", type=int, default=0, help="per document, 0 = all")
    ap.add_argument("--decoded-images", action="store_true", help="render mode: decoded_image against 7.28.0's Pillow")
    a = ap.parse_args()

    pdf_dir = Path(a.pdf_dir)
    names = ([l.strip() for l in open(a.files) if l.strip()] if a.files
             else sorted(p.name for p in pdf_dir.glob("*.pdf")))
    render = a.mode == "render"

    if render:
        rc = OldRenderConfig()
        rc.scale = 1.0
        old_cfg = ThreadedPdfParserConfig(threads=a.threads, render_config=rc, page_content_config=ContentConfig())
    else:
        old_cfg = ThreadedPdfParserConfig(threads=a.threads)
    old_parser = DoclingThreadedPdfParser(parser_config=old_cfg, decode_config=DecodeConfig())
    new_parser = dp.Parser(threads=a.threads)
    req_kw = dict(renderable=True, keep_image_bytes=True, eager=dp.RenderConfig(scale=1.0)) if render else {}

    t0 = time.time()
    with open(a.out, "w") as out:
        for di, name in enumerate(names):
            path = pdf_dir / name
            src = dp.Source.from_file(str(path))
            pending, media_left = {}, {}
            try:
                doc = new_parser.load(src)
                n_new = new_parser.page_count(doc)
                pending = dest_points(new_parser.document_info(doc))
                if pending:  # the raw media box left edge, for a missing left (outline.h)
                    ed = dp_native.PdfEditor(source=src, read_only=True)
                    media_left = {pn: ed.get_page(pn).mediabox.x0 for pn in pending}
                    ed.close()
                new_err = None
            except dp.Error as e:
                doc, n_new, new_err = None, 0, f"{type(e).__name__}: {e}"
            try:
                key = old_parser.load(path, page_range=(1, 1))
                n_old = old_parser.page_count(key)
                if doc is not None:
                    drec = doc_level(old_parser, key, new_parser.document_info(doc), path)
                else:
                    drec = {}
                old_parser.cancel(key)
                old_parser.unload(key)
                old_err = None
            except Exception as e:
                n_old, old_err, drec = 0, f"{type(e).__name__}: {e}", {}
            toc_points = drec.pop("_toc_points", ([], []))
            out.write(json.dumps({"doc": name, "kind": "doc", "pages_old": n_old, "pages_new": n_new,
                                  "load_err_old": old_err, "load_err_new": new_err, **drec}) + "\n")
            if old_err or new_err:
                continue
            try:  # the annotation table's editor view
                ed = dp_native.PdfEditor(source=src, read_only=True)
            except dp.Error as e:
                ed = None
                print(f"{name}: no editor for the annotation table: {e}", file=sys.stderr)
            last = n_old if not a.max_pages else min(n_old, a.max_pages)
            crop_origin, dest_bad, dest_n = {}, [], 0
            for first in range(1, last + 1, a.chunk):
                end = min(last, first + a.chunk - 1)
                key = old_parser.load(path, page_range=(first, end))
                olds = {}
                for res in old_parser.iterate_results():
                    try:
                        olds[res.page_number] = old_page_record(res, render, res.page_number % a.scale2_every == 0,
                                                                render and a.decoded_images)
                    except Exception as e:  # a client-visible failure of the old API is a finding, not a crash
                        olds[res.page_number] = {"ok": False, "err": f"client exception {type(e).__name__}: {e}"}
                old_parser.unload(key)
                crop_origin.update({pn: o["geom"]["crop"][:2] for pn, o in olds.items() if o["ok"]})
                lazy = {}
                if render and first == 1:  # L236: one lazy request per document, against the eager pages below
                    lazy_kw = dict(renderable=True, keep_image_bytes=True)
                    with new_parser.run([dp.PageRequest.range(doc, first, end, **lazy_kw)]) as run:
                        for r in run:
                            if r:
                                g, pn = r.page.geometry, r.page_number
                                whole = dp.Rect(0.0, 0.0, g.width, g.height)
                                lazy[pn] = {"render": r.page.render(1.0), "crop": r.page.crop(whole, 1.0)}
                                if pn % a.scale2_every == 0:
                                    lazy[pn]["render2"] = r.page.render(2.0)
                with new_parser.run([dp.PageRequest.range(doc, first, end, **req_kw)]) as run:
                    for r in run:
                        pn = r.page_number
                        o = olds.pop(pn, None)
                        if not r:
                            rec = {"doc": name, "page": pn, "new_error": str(r.error),
                                   "old_ok": None if o is None else o["ok"]}
                        else:
                            try:
                                nrec = new_page_record(r.page, render, pn % a.scale2_every == 0, render)
                                if pn in pending:
                                    dest_n += len(pending[pn])
                                    dest_bad += check_dest_points(r.page, pending.pop(pn), media_left.get(pn))
                                rec = {"doc": name, "page": pn,
                                       **(compare_page(o, nrec) if o else {"old_missing": 1})}
                                if pn in lazy:
                                    ref = {"render": nrec["img"], "crop": nrec["img"], "render2": nrec.get("img2")}
                                    bad = {k: pixel_diff(ref[k], np.asarray(im.pixels))
                                           for k, im in lazy.pop(pn).items()}
                                    rec["lazy_compared"] = 1
                                    if bad := {k: v for k, v in bad.items() if v is not None}:
                                        rec["lazy"] = bad
                                if o and "pil" in o:
                                    rec["decoded"] = decoded_record(r.page, o["pil"])
                                if ed is None:
                                    rec["annotation_table"] = {"no_editor": 1}
                                else:
                                    arec = annotation_record(r.page, ed.get_page(pn))
                                    rec["annotation_rows"] = len(arec["rows"])
                                    if (bad := annotation_defects(r.page, arec)) is not None:
                                        rec["annotation_table"] = bad
                            except Exception as e:
                                rec = {"doc": name, "page": pn, "new_client_exception": f"{type(e).__name__}: {e}",
                                       "old_ok": None if o is None else o["ok"]}
                        out.write(json.dumps(rec, default=str) + "\n")
                for pn, o in olds.items():
                    out.write(json.dumps({"doc": name, "page": pn, "new_missing": 1, "old_ok": o["ok"]}) + "\n")
            out.write(json.dumps({"doc": name, "kind": "dest_points", "checked": dest_n,
                                  "not_run": sum(len(v) for v in pending.values()), "defects": dest_bad[:MAX_EXAMPLES],
                                  "n_defects": len(dest_bad),
                                  "toc_points": compare_toc_points(*toc_points, crop_origin)}, default=str) + "\n")
            new_parser.unload(doc)
            if ed is not None:
                ed.close()
            if di % 10 == 0:
                print(f"[{time.time() - t0:7.1f}s] {di + 1}/{len(names)} {name}", file=sys.stderr, flush=True)
    print(f"done in {time.time() - t0:.1f}s", file=sys.stderr)


if __name__ == "__main__":
    main()
