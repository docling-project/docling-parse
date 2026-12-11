"""Every hyperlink of the given documents: is old str(uri) == new raw uri passed through the old model's type?"""
import sys
from pathlib import Path

import docling_pdf as dp
from docling_core.types.doc.page import BoundingRectangle, PdfHyperlink
from docling_parse.pdf_parser import DoclingThreadedPdfParser, ThreadedPdfParserConfig

R = BoundingRectangle(r_x0=0, r_y0=0, r_x1=1, r_y1=0, r_x2=1, r_y2=1, r_x3=0, r_y3=1)
tot = raw = norm = 0
for name in open(sys.argv[2]).read().split():
    f = str(Path(sys.argv[1]) / name)
    o = DoclingThreadedPdfParser(ThreadedPdfParserConfig(threads=4))
    o.load(f)
    olds = {r.page_number: [None if h.uri is None else str(h.uri) for h in r.get_page().hyperlinks]
            for r in o.iterate_results()}
    p = dp.Parser(threads=4)
    d = p.load(dp.Source.from_file(f))
    for r in p.run([dp.PageRequest.all(d)]):
        for a, u in zip(olds[r.page_number], r.page.hyperlinks().uri(), strict=True):
            n = PdfHyperlink(index=0, rect=R, uri=u or None).uri
            tot += 1
            raw += a == (u or None)
            norm += a == (None if n is None else str(n))
print(f"links {tot}: raw-equal {raw}, equal after the old model's URL normalisation {norm}")
