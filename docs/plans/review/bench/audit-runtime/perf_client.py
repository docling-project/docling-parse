"""Throughput client: the per-page work Docling's threaded docling-parse backend does, through each Python API.

impl:
  old      docling-parse 7.28.0 DoclingThreadedPdfParser, configured exactly as Docling's
           ThreadedDoclingParseDocumentBackend configures it, consumed through get_page() (SegmentedPdfPage),
           get_shape_lines(), get_connected_shape_bounding_boxes() and get_image(scale=1).convert("RGB").
  new-col  docling-pdf Parser, reading the same data as whole columns (numpy over the memoryviews, text() lists).
  new-row  docling-pdf Parser, reading the same data cell by cell through the row views (for c in table).
  new-adapter[-construct]  docling-pdf Parser, building docling-core's SegmentedPdfPage from the columns
           (adapter.py, plan §11's transitional adapter), then read like `old` (needs docling-core installed).
workload:
  parse    word + line cells (8 quad coordinates, text, font name/key, rendering mode), image placements, widgets,
           hyperlinks, shape lines, connected shape bounds. Char cells computed but not materialized (Docling).
  render   parse + the page image at scale 1 (eager render in the worker), handed to PIL and converted to RGB.
schedule:
  perdoc   one parser per document, documents one after another (what Docling does: one backend per document)
  all      one parser, every document loaded, one run over all of them

Prints one JSON line: wall, CPU, main-thread CPU, time blocked waiting for pages, peak RSS, pages, checksum.
The timer starts before the first parser is constructed and stops after the last one is closed; imports, file
listing and the page-cache warm-up are outside it.
"""

from __future__ import annotations

import argparse
import json
import os
import resource
import sys
import time
from pathlib import Path

import numpy as np
from PIL import Image as PILImage


def acc_new_cells_col(t):
    s = 0.0
    for f in ("r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3"):
        s += float(np.asarray(getattr(t, f)).sum())
    s += float(np.asarray(t.rendering_mode).sum())
    n = sum(map(len, t.text())) + sum(map(len, t.font_name())) + sum(map(len, t.font_key()))
    return s, n, len(t)


def acc_new_cells_row(t):
    s, n, k = 0.0, 0, 0
    for c in t:
        s += c.r_x0 + c.r_y0 + c.r_x1 + c.r_y1 + c.r_x2 + c.r_y2 + c.r_x3 + c.r_y3 + c.rendering_mode
        n += len(c.text) + len(c.font_name) + len(c.font_key)
        k += 1
    return s, n, k


def acc_box_cols(t, fields=("x0", "y0", "x1", "y1")):
    return sum(float(np.asarray(getattr(t, f)).sum()) for f in fields), len(t)


def consume_new(page, rowwise, render, dp):
    s, n, k = 0.0, 0, 0
    for kind in (dp.CellKind.word_cells, dp.CellKind.line_cells):
        t = page.cells(kind)
        a, b, c = acc_new_cells_row(t) if rowwise else acc_new_cells_col(t)
        s += a; n += b; k += c
    im = page.images()
    if rowwise:
        for p in im:
            if p.is_visible:
                s += (p.visible_x0 + p.visible_y0 + p.visible_x1 + p.visible_y1) if p.has_visible_bbox else (
                    p.x0 + p.y0 + p.x1 + p.y1)
                k += 1
        for w in page.widgets():
            s += w.x0 + w.y0 + w.x1 + w.y1; n += len(w.text) + len(w.field_name); k += 1
        for h in page.hyperlinks():
            s += h.x0 + h.y0 + h.x1 + h.y1; n += len(h.uri); k += 1
    else:
        vis = np.asarray(im.is_visible).astype(bool)
        hv = np.asarray(im.has_visible_bbox).astype(bool)
        for f in ("x0", "y0", "x1", "y1"):
            plain, visb = np.asarray(getattr(im, f)), np.asarray(getattr(im, "visible_" + f))
            s += float(np.where(hv, visb, plain)[vis].sum())
        k += int(vis.sum())
        w = page.widgets()
        a, c = acc_box_cols(w); s += a; k += c
        n += sum(map(len, w.text())) + sum(map(len, w.field_name()))
        h = page.hyperlinks()
        a, c = acc_box_cols(h); s += a; k += c
        n += sum(map(len, h.uri()))
    for bt in (page.shape_lines(), page.connected_shape_bounds()):
        a, c = acc_box_cols(bt); s += a; k += c
    if render:
        img = page.render(1.0)  # the eager image: same scale, every other option default
        arr = np.asarray(img.pixels)
        pil = PILImage.frombuffer("RGBA", (img.width, img.height), arr, "raw", "RGBA", img.stride, 1)
        rgb = pil.convert("RGB")
        s += rgb.width + rgb.height + rgb.getpixel((rgb.width // 2, rgb.height // 2))[0]
    return s, n, k


def consume_adapter(page, render, construct, dp):
    import adapter
    from docling_core.types.doc import BoundingBox, CoordOrigin

    sp = adapter.segmented_page(page, construct)
    bl = CoordOrigin.BOTTOMLEFT
    sl = page.shape_lines()
    cb = page.connected_shape_bounds()
    boxes = [[BoundingBox(l=a, b=b, r=c, t=d, coord_origin=bl)
              for a, b, c, d in zip(t.x0.tolist(), t.y0.tolist(), t.x1.tolist(), t.y1.tolist())] for t in (sl, cb)]
    image = None
    if render:
        img = page.render(1.0)
        image = PILImage.frombuffer("RGBA", (img.width, img.height), np.asarray(img.pixels), "raw", "RGBA",
                                    img.stride, 1)
    return read_segmented(sp, boxes, image)


def consume_old(res, render):
    sp = res.get_page()
    boxes = (res.get_shape_lines(), res.get_connected_shape_bounding_boxes())
    return read_segmented(sp, boxes, res.get_image(scale=1.0) if render else None)


def read_segmented(sp, boxes, image):
    s, n, k = 0.0, 0, 0
    for cells in (sp.word_cells, sp.textline_cells):
        for c in cells:
            r = c.rect
            s += r.r_x0 + r.r_y0 + r.r_x1 + r.r_y1 + r.r_x2 + r.r_y2 + r.r_x3 + r.r_y3 + c.rendering_mode
            n += len(c.text) + len(c.font_name) + len(c.font_key)
            k += 1
    for b in sp.bitmap_resources:
        r = b.rect
        s += r.r_x0 + r.r_y0 + r.r_x2 + r.r_y2; k += 1
    for w in sp.widgets:
        r = w.rect
        s += r.r_x0 + r.r_y0 + r.r_x2 + r.r_y2; k += 1
        n += len(w.widget_text or "") + len(w.widget_field_name or "")
    for h in sp.hyperlinks:
        r = h.rect
        s += r.r_x0 + r.r_y0 + r.r_x2 + r.r_y2; k += 1
        n += len(str(h.uri)) if h.uri is not None else 0
    for bl in boxes:
        for bb in bl:
            s += bb.l + bb.b + bb.r + bb.t; k += 1
    if image is not None:
        rgb = image.convert("RGB")
        s += rgb.width + rgb.height + rgb.getpixel((rgb.width // 2, rgb.height // 2))[0]
    return s, n, k


class Stats:
    def __init__(self):
        self.s = 0.0; self.n = 0; self.k = 0; self.pages = 0; self.errors = 0; self.wait = 0.0

    def add(self, t):
        self.s += t[0]; self.n += t[1]; self.k += t[2]; self.pages += 1


def run_old(paths, threads, render, schedule, release, st):
    from docling_parse.pdf_parser import (ContentConfig, ContentLevel, DecodeConfig, DoclingThreadedPdfParser,
                                          RenderConfig, ThreadedPdfParserConfig)

    def make():
        # docling/backend/docling_parse_backend.py: _make_docling_parse_decode_config / _page_content_config
        dc = DecodeConfig(enforce_same_font=True, do_char_normalization=True)
        dc.release_native_memory_every_n_pages = release
        cc = ContentConfig(
            char_cells_content_level=ContentLevel.COMPUTE,
            word_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
            line_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
            shapes_content_level=ContentLevel.COMPUTE,
            bitmaps_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
            include_bitmap_bytes=False,
        )
        rc = None
        if render:
            rc = RenderConfig()
            rc.scale = 1.0
        return DoclingThreadedPdfParser(
            parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=threads, render_config=rc,
                                                  page_content_config=cc),
            decode_config=dc)

    def drain(p):
        it = p.iterate_results()
        while True:
            t = time.perf_counter()
            res = next(it, None)
            st.wait += time.perf_counter() - t
            if res is None:
                return
            if not res.success:
                st.errors += 1
                continue
            st.add(consume_old(res, render))

    if schedule == "perdoc":
        for path in paths:
            p = make()
            key = p.load(path)
            drain(p)
            p.unload(key)
            del p
    else:
        p = make()
        keys = [p.load(path) for path in paths]
        drain(p)
        for key in keys:
            p.unload(key)


def run_new(paths, threads, render, schedule, impl, st):
    import docling_pdf as dp

    if impl.startswith("new-adapter"):
        construct = impl.endswith("construct")
        consume = lambda page: consume_adapter(page, render, construct, dp)  # noqa: E731
    else:
        consume = lambda page: consume_new(page, impl == "new-row", render, dp)  # noqa: E731

    kw = dict(keep_char_cells=False)
    if render:
        kw.update(renderable=True, eager=dp.RenderConfig(scale=1.0))

    def drain(run):
        while True:
            t = time.perf_counter()
            r = run.next()
            st.wait += time.perf_counter() - t
            if r is None:
                return
            if not r:
                st.errors += 1
                continue
            st.add(consume(r.page))

    if schedule == "perdoc":
        for path in paths:
            with dp.Parser(threads=threads, max_pending_results=32) as p:
                doc = p.load(dp.Source.from_file(path))
                with p.run([dp.PageRequest.all(doc, **kw)]) as run:
                    drain(run)
                p.unload(doc)
    else:
        with dp.Parser(threads=threads, max_pending_results=32) as p:
            docs = [p.load(dp.Source.from_file(path)) for path in paths]
            with p.run([dp.PageRequest.all(d, **kw) for d in docs]) as run:
                drain(run)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--impl", choices=["old", "new-col", "new-row", "new-adapter", "new-adapter-construct"],
                    required=True)
    ap.add_argument("--workload", choices=["parse", "render"], required=True)
    ap.add_argument("--threads", type=int, required=True)
    ap.add_argument("--pdf-dir", required=True)
    ap.add_argument("--files", required=True)
    ap.add_argument("--schedule", choices=["perdoc", "all"], default="perdoc")
    ap.add_argument("--release", type=int, default=128, help="old only: release_native_memory_every_n_pages")
    ap.add_argument("--profile", help="write a cProfile of the run to this file")
    a = ap.parse_args()

    paths = [str(Path(a.pdf_dir) / l.strip()) for l in open(a.files) if l.strip()]
    for p in paths:  # warm the page cache outside the timer
        Path(p).read_bytes()
    render = a.workload == "render"
    # every library import happens here, outside the timer (the old module pulls in docling-core and pydantic)
    if a.impl == "old":
        import docling_parse.pdf_parser  # noqa: F401
    else:
        import docling_pdf as dp

        dp.set_log_level(dp.LogLevel.fatal)  # as Docling sets loglevel="fatal" on the old parser
        if a.impl.startswith("new-adapter"):
            sys.path.insert(0, str(Path(__file__).resolve().parent))
            import adapter  # noqa: F401
            import docling_core.types.doc  # noqa: F401
    st = Stats()
    load0 = os.getloadavg()[0]
    ru0 = resource.getrusage(resource.RUSAGE_SELF)
    th0 = time.thread_time()
    t0 = time.perf_counter()
    prof = None
    if a.profile:
        import cProfile
        prof = cProfile.Profile()
        prof.enable()
    if a.impl == "old":
        run_old(paths, a.threads, render, a.schedule, a.release, st)
    else:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        run_new(paths, a.threads, render, a.schedule, a.impl, st)
    if prof:
        prof.disable()
        prof.dump_stats(a.profile)
    wall = time.perf_counter() - t0
    th = time.thread_time() - th0
    ru = resource.getrusage(resource.RUSAGE_SELF)
    print(json.dumps({
        "client": f"py-{a.impl}", "workload": a.workload, "threads": a.threads, "schedule": a.schedule,
        "release": a.release if a.impl == "old" else None, "python": sys.version.split()[0],
        "pages": st.pages, "errors": st.errors, "wall_s": round(wall, 3), "pages_per_s": round(st.pages / wall, 1),
        "cpu_s": round((ru.ru_utime - ru0.ru_utime) + (ru.ru_stime - ru0.ru_stime), 2),
        "main_thread_cpu_s": round(th, 2), "wait_s": round(st.wait, 2),
        "peak_rss_mib": round(ru.ru_maxrss / 2**20, 1),  # macOS: bytes
        "checksum": [round(st.s, 3), st.n, st.k], "load1_start": round(load0, 2),
        "load1_end": round(os.getloadavg()[0], 2),
    }))


if __name__ == "__main__":
    main()
