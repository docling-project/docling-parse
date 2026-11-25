import sys, time, gc
sys.path.insert(0, sys.argv[1])
import ext, numpy as np
from docling_core.types.doc.page import PdfTextCell, BoundingRectangle, TextDirection, ColorRGBA
N = 20000
p = ext.Page(N)
def t(label, fn, reps=3):
    best = min((lambda: (lambda s: (fn(), time.perf_counter() - s)[1])(time.perf_counter()))() for _ in range(reps))
    print(f"{label:58s} {best*1e3:8.2f} ms  {best/N*1e9:8.0f} ns/cell")
rgba = ColorRGBA(r=0, g=0, b=0, a=255)
def pyd():
    out = []
    for i in range(N):
        v = p.cell(i)
        out.append(PdfTextCell(rect=BoundingRectangle(r_x0=v.r_x0, r_y0=v.r_y0, r_x1=v.r_x1, r_y1=v.r_y1, r_x2=v.r_x2, r_y2=v.r_y2, r_x3=v.r_x3, r_y3=v.r_y3),
            rgba=rgba.model_copy(), text=v.text, orig=v.text, font_key="F1", font_name="Helv", widget=False,
            text_direction=TextDirection.LEFT_TO_RIGHT, index=i, rendering_mode=v.rendering_mode))
    return out
def views_read():
    s = 0.0
    for i in range(N):
        v = p.cell(i)
        s += v.r_x0 + v.r_y0 + v.r_x2 + v.r_y2; _ = v.text
    return s
def views_make():
    return [p.cell(i) for i in range(N)]
def cols():
    x0 = p.column(0); y0 = p.column(1); x2 = p.column(4); y2 = p.column(5)
    return float((x0 + y0 + x2 + y2).sum()), p.texts()
t("A pydantic PdfTextCell+BoundingRectangle per cell (today-like)", pyd, 2)
t("B nanobind CellView per cell, read 4 coords + text", views_read)
t("C nanobind CellView objects only (list of views)", views_make)
t("D zero-copy numpy columns (4) + texts list", cols)
c = p.column(0); del p; gc.collect(); print("column outlives page object:", c[:3], c.flags['OWNDATA'], c.flags['WRITEABLE'])
