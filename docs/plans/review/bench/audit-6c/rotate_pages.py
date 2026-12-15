"""Per /Rotate value over a PDF folder: pages, char/word/line cells, and how many have an unordered axis box
(x0 > x1 or y0 > y1); plus unordered cells on /Rotate 0 pages."""
import sys
from collections import Counter, defaultdict
from pathlib import Path
import docling_pdf as dp
p = dp.Parser(threads=8)
pages, cells, bad = Counter(), defaultdict(Counter), defaultdict(Counter)
for f in sorted(Path(sys.argv[1]).glob("*.pdf")):
    try:
        doc = p.load(dp.Source.from_file(str(f)))
    except dp.Error:
        continue
    with p.run([dp.PageRequest.all(doc)]) as run:
        for r in run:
            if not r:
                continue
            rot = r.page.geometry.rotation; pages[rot] += 1
            for kind, ck in (("char", dp.CellKind.char_cells), ("word", dp.CellKind.word_cells), ("line", dp.CellKind.line_cells)):
                t = r.page.cells(ck)
                x0, y0, x1, y1 = (getattr(t, k).tolist() for k in ("x0", "y0", "x1", "y1"))
                cells[rot][kind] += len(t)
                bad[rot][kind] += sum(1 for i in range(len(t)) if x0[i] > x1[i] or y0[i] > y1[i])
    p.unload(doc)
for rot in sorted(pages):
    print(f"/Rotate {rot}: pages {pages[rot]}", {k: f"{bad[rot][k]}/{cells[rot][k]}" for k in ("char", "word", "line")})
