"""Probe: parse and render an arbitrary page range and page list through the public Python API."""
import sys
import docling_pdf as dp

pdf = sys.argv[1]
p = dp.Parser(threads=4)
doc = p.load(dp.Source.from_file(pdf))
print("page_count", p.page_count(doc))
for label, req in [
    ("range 3..6", dp.PageRequest.range(doc, 3, 6, renderable=True)),
    ("pages [17,2,9,2]", dp.PageRequest.pages(doc, [17, 2, 9, 2], renderable=True)),
    ("range 16..999 (clipped)", dp.PageRequest.range(doc, 16, 999)),
    ("eager render pages [1,18]", dp.PageRequest.pages(doc, [1, 18], renderable=True, eager=dp.RenderConfig(scale=1.0))),
]:
    got = []
    with p.run([req]) as run:
        for r in run:
            pg = r.page
            extra = ""
            if pg.is_renderable:
                img = pg.render(1.0)
                extra = f" {img.width}x{img.height}"
            got.append(f"{r.page_number}:{len(pg.cells(dp.CellKind.word_cells))}w{extra}")
    print(label, "->", sorted(got, key=lambda s: int(s.split(':')[0])))
# second run on the same loaded document, a different selection: no reload needed
with p.run([dp.PageRequest.pages(doc, [5])]) as run:
    print("second run pages [5] ->", [r.page_number for r in run])
try:
    p.run([dp.PageRequest.pages(doc, [19])])
except dp.Error as e:
    print("page 19 ->", type(e).__name__, e)
