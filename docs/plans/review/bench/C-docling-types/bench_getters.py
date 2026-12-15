"""Split today's get_page() cost: pybind getter crossings vs pydantic construction."""
import sys, time
from docling_parse.pdf_parser import ContentConfig, ContentLevel, DecodeConfig, DoclingThreadedPdfParser, ThreadedPdfParserConfig
C, M, S = ContentLevel.COMPUTE, ContentLevel.COMPUTE_AND_MATERIALIZE, ContentLevel.SKIP
cc = ContentConfig(char_cells_content_level=C, word_cells_content_level=M, line_cells_content_level=M,
                   shapes_content_level=S, bitmaps_content_level=M, include_bitmap_bytes=False)
p = DoclingThreadedPdfParser(parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=1, render_config=None, page_content_config=cc), decode_config=DecodeConfig())
p.load(sys.argv[1], page_range=(1, int(sys.argv[2])))
res = list(p.iterate_results())
t = time.perf_counter(); n = 0
for r in res:
    d = r._require_page_decoder()
    for cont in (d.get_word_cells(), d.get_line_cells()):
        for c in cont:
            (c.r_x0, c.r_y0, c.r_x1, c.r_y1, c.r_x2, c.r_y2, c.r_x3, c.r_y3, c.text, c.text, c.font_key,
             c.font_name, c.widget, c.left_to_right, c.rendering_mode, c.has_clip_bbox)
            n += 1
dt = time.perf_counter() - t
print(f"getter crossings only: {dt * 1e6 / n:.2f} us/cell over {n} cells")
