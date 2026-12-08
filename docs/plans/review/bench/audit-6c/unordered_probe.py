"""For a few documents: per page /Rotate, and the first char/word cell whose axis box is unordered, with its corners."""
import sys
import docling_pdf as dp
p = dp.Parser(threads=2)
for path in sys.argv[1:]:
    doc = p.load(dp.Source.from_file(path))
    with p.run([dp.PageRequest.all(doc)]) as run:
        for r in run:
            if not r:
                continue
            pg = r.page
            for kind, ck in (("char", dp.CellKind.char_cells), ("word", dp.CellKind.word_cells)):
                t = pg.cells(ck)
                bad = [c for c in t if c.x0 > c.x1 or c.y0 > c.y1]
                if bad:
                    c = bad[0]
                    q = [round(v, 2) for v in (c.r_x0, c.r_y0, c.r_x1, c.r_y1, c.r_x2, c.r_y2, c.r_x3, c.r_y3)]
                    print(path.rsplit("/", 1)[-1], "p", r.page_number, "rotate", pg.geometry.rotation, kind,
                          f"{len(bad)}/{len(t)}", repr(c.text), "box", [round(v, 2) for v in (c.x0, c.y0, c.x1, c.y1)],
                          "quad", q)
                    break
    p.unload(doc)
