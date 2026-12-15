"""D13 probe: one 612x792 page, crop box 50 60 550 700, word at user (100,150), URI link over user
100 300 200 320, outline /XYZ to user (100, 500). /Rotate 0 and 90. Writes PDFs for the old-side
probe (frames_probe_old.py). HEAD wheel (venv-new)."""
import json, sys
import docling_pdf as dp
from docling_pdf._native import PdfEditor

out = sys.argv[1]
r = lambda b: tuple(round(v, 1) for v in (b.x0, b.y0, b.x1, b.y1))
for rot in (0, 90):
    ed = PdfEditor()
    ed.insert_blank_page(before_page_no=1, width=612, height=792)
    ed.set_page_box(page_no=1, box="crop", bounds=[50, 60, 550, 700])
    ed.draw_text(page_no=1, text="HELLO", x=100, y=150, size=20)
    ed.add_annotation(page_no=1, annotation={"/Subtype": "/Link", "/Rect": [100, 300, 200, 320], "/A": {"/S": "/URI", "/URI": "(https://example.org)"}})
    ed.add_outline_item(title="t", page_no=1, left=100, top=500)
    ed.set_page_rotation(page_no=1, angle=rot)
    v = ed.get_page(page_no=1)
    ann = json.loads(v.annotations)
    print(f"--- /Rotate {rot}")
    print("editor /Rect", [a.get("/Rect") for a in (ann if isinstance(ann, list) else ann.values())])
    data = bytes(ed.to_bytes())
    open(f"{out}/rot{rot}.pdf", "wb").write(data)
    with dp.Parser(threads=1) as p:
        k = p.load(dp.Source.from_bytes(data))
        o = p.document_info(k).outline()
        print("outline point", [(it.x, it.y, it.page_width, it.page_height) for it in o])
        with p.run([dp.PageRequest.all(k)]) as run:
            for res in run:
                pg = res.page
                g = pg.geometry
                print("geometry crop", r(g.crop), "size", (g.width, g.height))
                print("word", [(c.text, *r(c)) for c in pg.cells(dp.CellKind.word_cells)])
                print("link", [r(c) for c in pg.hyperlinks()])
