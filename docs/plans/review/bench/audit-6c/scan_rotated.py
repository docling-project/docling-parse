"""Find word cells whose baseline (corner 0 -> corner 1) is not horizontal, with docling-pdf (HEAD wheel).
Prints per document: pages, words, words by baseline angle bucket (degrees, rounded to 1), and unordered axis boxes."""
import math, sys
from collections import Counter
from pathlib import Path
import docling_pdf as dp

pdf_dir = Path(sys.argv[1])
names = sorted(p.name for p in pdf_dir.glob("*.pdf"))
p = dp.Parser(threads=8)
tot = Counter()
for name in names:
    try:
        doc = p.load(dp.Source.from_file(str(pdf_dir / name)))
    except dp.Error:
        continue
    ang, unordered, n = Counter(), Counter(), 0
    with p.run([dp.PageRequest.all(doc)]) as run:
        for r in run:
            if not r:
                continue
            for kind, ck in (("char", dp.CellKind.char_cells), ("word", dp.CellKind.word_cells),
                             ("line", dp.CellKind.line_cells)):
                t = r.page.cells(ck)
                x0, y0, x1, y1 = (list(getattr(t, f)) for f in ("r_x0", "r_y0", "r_x1", "r_y1"))
                bx0, by0, bx1, by1 = (list(getattr(t, f)) for f in ("x0", "y0", "x1", "y1"))
                for i in range(len(t)):
                    if bx0[i] > bx1[i] or by0[i] > by1[i]:
                        unordered[kind] += 1
                    if kind != "word":
                        continue
                    n += 1
                    dx, dy = x1[i] - x0[i], y1[i] - y0[i]
                    if dx == 0 and dy == 0:
                        continue
                    a = round(math.degrees(math.atan2(dy, dx))) % 360
                    if a not in (0,):
                        ang[a] += 1
    p.unload(doc)
    tot["words"] += n
    tot.update({f"unordered_{k}": v for k, v in unordered.items()})
    if ang or unordered:
        top = ",".join(f"{a}:{c}" for a, c in ang.most_common(6))
        print(f"{name}\twords={n}\tnon0={sum(ang.values())}\t{top}\tunordered={dict(unordered)}", flush=True)
print("TOTAL", dict(tot))
