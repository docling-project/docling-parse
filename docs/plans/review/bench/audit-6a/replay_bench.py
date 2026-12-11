"""Replay Docling's recorded page-image requests (record_calls.py) against 7.28.0 and HEAD.

Usage: replay_bench.py --impl IMPL --calls calls.jsonl --pdf-dir DIR [--threads 4] [--digests out.tsv]
IMPL:
  old        7.28.0: PageParseResult.get_image(scale, cropbox).convert("RGB"), exactly Docling's backend call
  new-crop   HEAD:   page.render(RenderConfig(scale, crop=Rect)) per request -> PIL RGB
  new-slice  HEAD:   one page.render(scale) per (page, scale), kept; each crop is a PIL crop of it -> RGB
  new-np     HEAD:   as new-slice, but the crop is a numpy slice of the RGBA buffer, converted to RGB only for the crop
Both sides: eager render at scale 1 in the workers (Docling's render_scale), one parser per document, the
consumer replays each page's requests in the recorded order. Timed: only the image requests on the consumer
thread. Prints one JSON line.
"""
import argparse, collections, hashlib, json, time
from pathlib import Path
import numpy as np
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("--impl", required=True, choices=["old", "new-crop", "new-slice", "new-np"])
ap.add_argument("--calls", required=True)
ap.add_argument("--pdf-dir", required=True)
ap.add_argument("--threads", type=int, default=4)
ap.add_argument("--digests")
a = ap.parse_args()

calls = collections.defaultdict(list)
for l in open(a.calls):
    r = json.loads(l)
    if r["kind"] == "call":
        calls[(r["doc"], r["page"])].append((float(r["scale"]), r["crop"]))
docs = sorted({d for d, _ in calls}, key=lambda d: d)
spent = collections.Counter(); count = collections.Counter(); pages = 0
dig = open(a.digests, "w") if a.digests else None


def record(doc, page, i, scale, crop, im, dt):
    kind = "crop" if crop else f"full@{scale:g}"
    spent[kind] += dt; count[kind] += 1
    if dig:
        dig.write(f"{doc}\t{page}\t{i}\t{im.size[0]}x{im.size[1]}\t{hashlib.sha256(im.tobytes()).hexdigest()[:16]}\n")


if a.impl == "old":
    from docling_core.types.doc import BoundingBox, CoordOrigin
    from docling_parse.pdf_parser import DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig
    rc = RenderConfig(); rc.scale = 1.0
    for doc in docs:
        p = DoclingThreadedPdfParser(ThreadedPdfParserConfig(loglevel="fatal", threads=a.threads, render_config=rc))
        k = p.load(str(Path(a.pdf_dir) / doc))
        for res in p.iterate_results():
            reqs = calls.get((doc, res.page_number))
            if not reqs:
                continue
            pages += 1
            for i, (s, c) in enumerate(reqs):
                t0 = time.perf_counter()
                box = None if c is None else BoundingBox(l=c[0], t=c[1], r=c[2], b=c[3], coord_origin=CoordOrigin.TOPLEFT)
                im = res.get_image(scale=s, cropbox=box).convert("RGB")
                record(doc, res.page_number, i, s, c, im, time.perf_counter() - t0)
        p.unload(k)
else:
    import docling_pdf as dp
    dp.set_log_level(dp.LogLevel.fatal)
    for doc in docs:
        with dp.Parser(threads=a.threads) as p:
            d = p.load(dp.Source.from_file(str(Path(a.pdf_dir) / doc)))
            with p.run([dp.PageRequest.all(d, renderable=True, eager=dp.RenderConfig(scale=1.0))]) as run:
                for r in run:
                    pg = r.page
                    reqs = calls.get((doc, pg.number))
                    if not reqs:
                        continue
                    pages += 1
                    h = pg.geometry.height; w = pg.geometry.width
                    held = {}
                    for i, (s, c) in enumerate(reqs):
                        t0 = time.perf_counter()
                        if a.impl == "new-crop" or c is None:
                            cfg = dp.RenderConfig(scale=s) if c is None else \
                                dp.RenderConfig(scale=s, crop=dp.Rect(c[0], h - c[3], c[2], h - c[1]))
                            img = pg.render(cfg)
                            if c is None and a.impl != "new-crop":
                                held[s] = img
                            im = Image.frombuffer("RGBA", (img.width, img.height), img.pixels, "raw", "RGBA", 0, 1).convert("RGB")
                        else:
                            img = held.get(s)
                            if img is None:
                                img = held[s] = pg.render(s)
                            sx, sy = img.width / w, img.height / h  # canvas = crop box = cell frame here
                            box = (max(0, round(c[0] * sx)), max(0, round(c[1] * sy)),
                                   min(img.width, round(c[2] * sx)), min(img.height, round(c[3] * sy)))
                            if a.impl == "new-slice":
                                im = Image.frombuffer("RGBA", (img.width, img.height), img.pixels, "raw", "RGBA", 0, 1).crop(box).convert("RGB")
                            else:
                                arr = np.asarray(img.pixels)
                                im = Image.fromarray(np.ascontiguousarray(arr[box[1]:box[3], box[0]:box[2], :3]))
                        record(doc, pg.number, i, s, c, im, time.perf_counter() - t0)
print(json.dumps({"impl": a.impl, "threads": a.threads, "pages": pages,
                  "requests": dict(count), "ms_per_page_total": round(sum(spent.values()) / pages * 1e3, 2),
                  "ms_per_page_by_kind": {k: round(v / pages * 1e3, 2) for k, v in spent.items()},
                  "ms_per_request_by_kind": {k: round(v / count[k] * 1e3, 2) for k, v in spent.items()}}))
