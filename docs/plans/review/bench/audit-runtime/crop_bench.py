"""Docling's crop pattern: several crops of one page at a scale other than the eager one (table model: scale 2,
OCR: scale 3). Old: PageParseResult.get_image(scale, cropbox) caches the last scaled image per result for cropped
requests. New: Page.render(RenderConfig(scale, crop)) renders the whole page for every crop (spec §1.4).
Times N crops per page on a single consumer, eager render at scale 1 on both sides (Docling's setting).
"""
import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument("--impl", choices=["old", "new", "new-cached"], required=True)
ap.add_argument("--pdf-dir", required=True)
ap.add_argument("--files", required=True)
ap.add_argument("--max-pages", type=int, default=200)
ap.add_argument("--crops", type=int, default=4)
ap.add_argument("--scale", type=float, default=2.0)
a = ap.parse_args()
paths = [str(Path(a.pdf_dir) / l.strip()) for l in open(a.files) if l.strip()]


def boxes(w, h, n):
    return [(w * 0.1, h * (0.1 + 0.2 * i), w * 0.9, h * (0.25 + 0.2 * i)) for i in range(n)]


t_crop = 0.0
pages = 0
if a.impl == "old":
    from docling_core.types.doc import BoundingBox, CoordOrigin
    from docling_parse.pdf_parser import DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig
    rc = RenderConfig(); rc.scale = 1.0
    for path in paths:
        if pages >= a.max_pages:
            break
        p = DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="fatal", threads=4, render_config=rc))
        k = p.load(path)
        for res in p.iterate_results():
            if pages >= a.max_pages:
                continue
            t0 = time.perf_counter()
            for b in boxes(res.page_width, res.page_height, a.crops):
                im = res.get_image(scale=a.scale, cropbox=BoundingBox(l=b[0], b=b[1], r=b[2], t=b[3],
                                                                      coord_origin=CoordOrigin.BOTTOMLEFT))
                im.convert("RGB")
            t_crop += time.perf_counter() - t0
            pages += 1
        p.unload(k)
else:
    import docling_pdf as dp
    dp.set_log_level(dp.LogLevel.fatal)
    for path in paths:
        if pages >= a.max_pages:
            break
        with dp.Parser(threads=4) as p:
            d = p.load(dp.Source.from_file(path))
            with p.run([dp.PageRequest.all(d, renderable=True, eager=dp.RenderConfig(scale=1.0))]) as run:
                for r in run:
                    if pages >= a.max_pages:
                        continue
                    page = r.page
                    g = page.geometry
                    t0 = time.perf_counter()
                    if a.impl == "new":
                        for b in boxes(g.width, g.height, a.crops):
                            img = page.render(dp.RenderConfig(scale=a.scale, crop=dp.Rect(*b)))
                            np.asarray(img.pixels)[..., :3].copy()
                    else:  # the client renders once at that scale and slices (rounding as spec §7)
                        full = np.asarray(page.render(a.scale).pixels)
                        hh, ww = full.shape[:2]
                        for b in boxes(g.width, g.height, a.crops):
                            x0, x1 = round(b[0] * ww / g.width), round(b[2] * ww / g.width)
                            y0, y1 = round((g.height - b[3]) * hh / g.height), round((g.height - b[1]) * hh / g.height)
                            full[y0:y1, x0:x1, :3].copy()
                    t_crop += time.perf_counter() - t0
                    pages += 1
print(json.dumps({"impl": a.impl, "pages": pages, "crops_per_page": a.crops, "scale": a.scale,
                  "ms_per_page": round(t_crop / pages * 1e3, 2)}))
