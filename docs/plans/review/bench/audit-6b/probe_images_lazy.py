"""audit-6b: images old vs new, and what is lazy on a HEAD page. venv-both python, -I."""
import io, json, pathlib, sys, time
from collections import Counter
from PIL import Image as PILImage
import docling_pdf._native as n
from docling_parse.pdf_parser import DoclingPdfParser

ROOT = pathlib.Path("<repo>")
REG = ROOT / ".references/docling-pdf-dataset/regression"
def out(name, obj): print(json.dumps({name: obj}, default=str), flush=True)

which = sys.argv[1] if len(sys.argv) > 1 else "all"
files = sorted(REG.glob("*.pdf"))[::4][:60]

if which in ("all", "images"):
    old = Counter(); new = Counter()
    for f in files:
        try:
            doc = DoclingPdfParser().load(str(f))
            npg = min(2, doc.number_of_pages())
        except Exception:
            continue
        for pno in range(1, npg + 1):
            sp = doc.get_page(pno)
            for br in sp.bitmap_resources:
                old["placements"] += 1
                if br.image is None:
                    old["placeholder"] += 1; continue
                old["pil_cached_before_access"] += br.image._pil is not None
                old["uri_png_data"] += str(br.image.uri).startswith("data:image/png;base64,")
                try:
                    im = br.image.pil_image
                    old["mode " + im.mode] += 1
                except Exception as e:
                    old["pil_error " + type(e).__name__] += 1
        with n.Parser(threads=2) as p:
            d = p.load(n.Source.from_file(str(f)))
            with p.run([n.PageRequest.range(d, 1, npg, keep_image_bytes=True)]) as run:
                for r in run:
                    if not r: continue
                    pg = r.page
                    vis = sum(pg.images().is_visible) if len(pg.images()) else 0
                    new["rows"] += len(pg.images()); new["visible_rows"] += vis
                    for e in pg.encoded_images():
                        key = f"{e.format.name}/{e.color_model.name}"
                        new["fmt " + key] += 1
                        data = bytes(e.bytes)
                        if not data:
                            new["empty " + key] += 1; continue
                        try:
                            if e.format.name in ("jpeg", "jpx"):
                                PILImage.open(io.BytesIO(data)).load()
                            elif e.format.name == "raw":
                                mode = {"gray": "L", "rgb": "RGB", "cmyk": "CMYK", "bilevel": "1"}.get(e.color_model.name)
                                PILImage.frombytes(mode, (e.width, e.height), data)
                            else:
                                raise ValueError("no decoder")
                            new["pil_ok " + key] += 1
                        except Exception as ex:
                            new["pil_fail " + key] += 1
    out("images_old", old); out("images_new", new)

if which in ("all", "lazy"):
    f = REG / (sys.argv[2] if len(sys.argv) > 2 else "10003567098752154021-14.pdf")
    pno = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    p = n.Parser(threads=1)
    d = p.load(n.Source.from_file(str(f)))
    run = p.run([n.PageRequest.pages(d, [pno], True, keep_image_bytes=True)])
    page = next(iter(run)).page
    t = {}
    def tm(label, fn):
        s = time.perf_counter(); v = fn(); t[label] = round((time.perf_counter() - s) * 1e3, 3); return v
    tm("open word table #1", lambda: page.cells(n.CellKind.word_cells))
    wt = tm("open word table #2", lambda: page.cells(n.CellKind.word_cells))
    tm("x0 column #1", lambda: wt.x0); tm("x0 column #2", lambda: wt.x0)
    tm("text column #1 (list[str])", lambda: wt.text()); tm("text column #2", lambda: wt.text())
    tm("page.text() #1", lambda: page.text()); tm("page.text() #2", lambda: page.text())
    st = page.shapes()
    tm("shape bounds x0 #1", lambda: st.x0); tm("shape bounds x0 #2", lambda: st.x0)
    tm("render(1) #1", lambda: page.render(1.0)); tm("render(1) #2", lambda: page.render(1.0)); tm("render(2) #1", lambda: page.render(2.0)); tm("render(2) #2", lambda: page.render(2.0))
    t["word rows"] = len(wt); t["image rows"] = len(page.images())
    tm("encoded_images #1", lambda: page.encoded_images()); tm("encoded_images #2", lambda: page.encoded_images())
    # after the run, the document and the parser are gone
    run.close(); p.unload(d); p.close()
    after = {}
    for label, fn in [("cells", lambda: len(page.cells(n.CellKind.line_cells))), ("text", lambda: len(page.text())),
                      ("render", lambda: page.render(1.0).width), ("encoded_images", lambda: len(page.encoded_images())),
                      ("old table column", lambda: len(wt.text()))]:
        try:
            after[label] = fn()
        except Exception as e:
            after[label] = "ERROR " + type(e).__name__ + ": " + str(e)
    xv = wt.x0
    page.close()
    try:
        after["column kept after page.close()"] = len(xv)
        after["table text after page.close()"] = len(wt.text())
    except Exception as e:
        after["after page.close()"] = "ERROR " + str(e)
    try:
        page.cells(n.CellKind.word_cells)
    except Exception as e:
        after["page.cells after page.close()"] = "ERROR " + type(e).__name__
    out("lazy_ms", t); out("after_close", after)
