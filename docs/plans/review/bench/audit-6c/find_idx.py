"""Print page, index, text and baseline angle of the first N word cells whose angle is not 0."""
import math, sys
import docling_pdf as dp
p = dp.Parser(threads=1); doc = p.load(dp.Source.from_file(sys.argv[1])); n = int(sys.argv[2])
with p.run([dp.PageRequest.all(doc)]) as run:
    for res in run:
        for i, c in enumerate(res.page.cells(dp.CellKind.word_cells)):
            a = round(math.degrees(math.atan2(c.r_y1 - c.r_y0, c.r_x1 - c.r_x0))) % 360
            if a and n > 0 and len(c.text) > 3:
                print(res.page_number, i, repr(c.text), a); n -= 1
