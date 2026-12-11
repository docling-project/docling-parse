"""Time today's Python materialization (get_page -> SegmentedPdfPage) against the native decode,
with Docling's production content selection (docling/backend/docling_parse_backend.py:96-127),
no render. Then time Docling's per-cell post-pass (get_segmented_page: flip + U+0000 replace)."""
import sys
import time

from docling_parse.pdf_parser import (
    ContentConfig,
    ContentLevel,
    DecodeConfig,
    DoclingThreadedPdfParser,
    ThreadedPdfParserConfig,
)

pdf, n_pages = sys.argv[1], int(sys.argv[2])
C, M, S = ContentLevel.COMPUTE, ContentLevel.COMPUTE_AND_MATERIALIZE, ContentLevel.SKIP
cc = ContentConfig(
    char_cells_content_level=C,
    word_cells_content_level=M,
    line_cells_content_level=M,
    shapes_content_level=S,
    bitmaps_content_level=M,
    include_bitmap_bytes=False,
)
parser = DoclingThreadedPdfParser(
    parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=1, render_config=None, page_content_config=cc),
    decode_config=DecodeConfig(),
)
t0 = time.perf_counter()
key = parser.load(pdf, page_range=(1, n_pages))
results = list(parser.iterate_results())
t_native = time.perf_counter() - t0

t_mat = t_post = 0.0
n_words = n_lines = 0
for r in results:
    t = time.perf_counter()
    sp = r.get_page()
    t_mat += time.perf_counter() - t
    n_words += len(sp.word_cells)
    n_lines += len(sp.textline_cells)
    t = time.perf_counter()
    h = sp.dimension.height
    for tc in (*sp.textline_cells, *sp.char_cells, *sp.word_cells):
        tc.to_top_left_origin(h)
        tc.text = tc.text.replace("\x00", "�")
        tc.orig = tc.orig.replace("\x00", "�")
    t_post += time.perf_counter() - t

n = len(results)
cells = n_words + n_lines
print(f"pages={n} words={n_words} lines={n_lines} cells/page={cells / n:.0f}")
print(f"native decode (1 thread, incl. load)   : {t_native * 1e3 / n:8.2f} ms/page")
print(f"python get_page() materialization       : {t_mat * 1e3 / n:8.2f} ms/page  ({t_mat * 1e6 / cells:.2f} us/cell)")
print(f"docling flip+replace post-pass          : {t_post * 1e3 / n:8.2f} ms/page  ({t_post * 1e6 / cells:.2f} us/cell)")
