"""Old side of frames_probe.py: docling-parse 7.28.0 + docling-core (venv-both)."""
import sys
from docling_parse.pdf_parser import DoclingPdfParser

for rot in (0, 90):
    doc = DoclingPdfParser(loglevel="fatal").load(f"{sys.argv[1]}/rot{rot}.pdf")
    toc = doc.get_table_of_contents()
    d = toc.children[0].destination
    pg = doc.get_page(1)
    print(f"--- /Rotate {rot}")
    print("toc point", d.point, d.page_size, "top-left", d.to_top_left_origin().point)
    print("dimension rect", [round(v, 1) for v in pg.dimension.rect.to_bounding_box().as_tuple()],
          "crop_bbox", pg.dimension.crop_bbox.as_tuple(), "height", pg.dimension.height)
    print("word", [(c.text, c.rect.to_bounding_box().as_tuple()) for c in pg.word_cells])
    print("link", [h.rect.to_bounding_box().as_tuple() for h in pg.hyperlinks])
    tl = pg.word_cells[0]; tl.to_top_left_origin(pg.dimension.height)
    print("word top-left", tl.rect.to_bounding_box().as_tuple(), tl.rect.coord_origin)
