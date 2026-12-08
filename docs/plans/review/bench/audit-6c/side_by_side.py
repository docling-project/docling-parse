"""One rotated cell, 7.28.0 (SegmentedPdfPage + docling-core BoundingRectangle) against HEAD (CellTable row).
Args: pdf page kind index. Run in venv-both (both libraries + docling-core)."""
import math, sys
import docling_pdf as dp
from docling_parse.pdf_parser import DecodeConfig, DoclingThreadedPdfParser, ThreadedPdfParserConfig

path, page_no, kind, idx = sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4])
R = lambda v: round(v, 3)
old = DoclingThreadedPdfParser(parser_config=ThreadedPdfParserConfig(threads=1), decode_config=DecodeConfig())
key = old.load(path, page_range=(page_no, page_no))
for res in old.iterate_results():
    sp = res.get_page()
    c = {"char": sp.char_cells, "word": sp.word_cells, "line": sp.textline_cells}[kind][idx]
    r = c.rect
    bb = r.to_bounding_box()
    print("7.28.0", type(c).__name__, repr(c.text), "rect", type(r).__name__,
          [R(v) for v in (r.r_x0, r.r_y0, r.r_x1, r.r_y1, r.r_x2, r.r_y2, r.r_x3, r.r_y3)], r.coord_origin.name)
    print("  rect.angle_360", r.angle_360, "width", R(r.width), "height", R(r.height),
          "to_bounding_box l b r t", [R(v) for v in (bb.l, bb.b, bb.r, bb.t)],
          "text_direction", c.text_direction.name, "rendering_mode", c.rendering_mode, "dimension.angle", sp.dimension.angle)
old.unload(key)

p = dp.Parser(threads=1)
doc = p.load(dp.Source.from_file(path))
with p.run([dp.PageRequest.range(doc, page_no, page_no)]) as run:
    for res in run:
        t = res.page.cells({"char": dp.CellKind.char_cells, "word": dp.CellKind.word_cells,
                            "line": dp.CellKind.line_cells}[kind])
        c = t[idx]
        q = (c.r_x0, c.r_y0, c.r_x1, c.r_y1, c.r_x2, c.r_y2, c.r_x3, c.r_y3)
        # docling-core's own angle rule, recomputed from the corners
        dx = (c.r_x1 + c.r_x2 - c.r_x0 - c.r_x3) / 2; dy = (c.r_y1 + c.r_y2 - c.r_y0 - c.r_y3) / 2
        print("HEAD  ", type(c).__name__, repr(c.text), "r_x0..r_y3", [R(v) for v in q])
        print("  x0 y0 x1 y1", [R(v) for v in (c.x0, c.y0, c.x1, c.y1)], "left_to_right", c.left_to_right,
              "rendering_mode", c.rendering_mode, "geometry.rotation", res.page.geometry.rotation,
              "angle from corners", round(math.degrees(math.atan2(dy, dx))) % 360)
