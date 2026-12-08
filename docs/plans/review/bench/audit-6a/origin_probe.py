"""Where does each API put a point? One page, crop box offset from the media box, /Rotate 90.
Draws text at user-space (100, 150), a link and a text field over user-space (100, 300, 200, 320)."""
import json
import docling_pdf as dp
from docling_pdf._native import PdfEditor

ed = PdfEditor()
ed.insert_blank_page(before_page_no=1, width=612, height=792)
ed.set_page_box(page_no=1, box="crop", bounds=[50, 60, 550, 700])
ed.draw_text(page_no=1, text="HELLO", x=100, y=150, size=20)
ed.add_link(page_no=1, rect=[100, 300, 200, 320], target_page_no=1)
ed.add_text_field(page_no=1, name="f", rect=[100, 400, 200, 420], value="v")
for rot in (0, 90):
    ed.set_page_rotation(page_no=1, angle=rot)
    v = ed.get_page(page_no=1)
    r = lambda b: (b.x0, b.y0, b.x1, b.y1)
    print(f"--- /Rotate {rot}")
    print("editor view cropbox", r(v.cropbox), "mediabox", r(v.mediabox))
    ann = json.loads(v.annotations)
    print("editor view annotations /Rect", [a.get("/Rect") for a in (ann if isinstance(ann, list) else ann.values())])
    print("editor get_fields rects", {k: f.get("rects") for k, f in json.loads(ed.get_fields()).items()})
    data = bytes(ed.to_bytes())
    with dp.Parser(threads=1) as p:
        k = p.load(dp.Source.from_bytes(data))
        with p.run([dp.PageRequest.all(k)]) as run:
            for res in run:
                pg = res.page
                g = pg.geometry
                print("parser geometry media", r(g.media), "crop", r(g.crop), "size", (g.width, g.height), "rotation", g.rotation)
                w = pg.cells(dp.CellKind.word_cells)
                print("parser word", [(c.text, round(c.x0, 1), round(c.y0, 1), round(c.x1, 1), round(c.y1, 1)) for c in w])
                print("parser links", [(round(c.x0, 1), round(c.y0, 1), round(c.x1, 1), round(c.y1, 1)) for c in pg.hyperlinks()])
                print("parser widgets", [(round(c.x0, 1), round(c.y0, 1), round(c.x1, 1), round(c.y1, 1)) for c in pg.widgets()])
                img = pg.render(dp.RenderConfig(scale=1.0)) if pg.is_renderable else None
