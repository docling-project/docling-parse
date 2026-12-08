"""Per-page cost of building docling-core's SegmentedPdfPage: old get_page() against the adapter over new columns.

Times only the model construction on the consumer thread (the decode happens in the workers before):
  old        PageParseResult.get_page() with Docling's content config (7.28.0's own conversion)
  faithful   adapter.segmented_page(page)            (validated pydantic, per-cell rgba copy)
  construct  adapter.segmented_page(page, True)      (model_construct, no validation)
  columns    reading the same fields as columns only (what a native consumer pays; no model)
Also checks that the adapter's model equals old get_page()'s model field for field (cells, bitmaps, widgets, links).
"""

import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import adapter  # noqa: E402
import docling_pdf as dp  # noqa: E402
from docling_parse.pdf_parser import (ContentConfig, ContentLevel, DecodeConfig, DoclingThreadedPdfParser,  # noqa: E402
                                      ThreadedPdfParserConfig)


def cells_key(cells):
    return [(c.rect.r_x0, c.rect.r_y0, c.rect.r_x1, c.rect.r_y1, c.rect.r_x2, c.rect.r_y2, c.rect.r_x3, c.rect.r_y3,
             c.text, c.orig, c.font_key, c.font_name, c.rendering_mode, c.text_direction, c.widget, c.index,
             c.rgba, c.confidence, c.from_ocr) for c in cells]


def model_key(sp):
    return (cells_key(sp.word_cells), cells_key(sp.textline_cells),
            [(b.rect, b.mode, b.image, b.index) for b in sp.bitmap_resources],
            [w.model_dump() for w in sp.widgets], [h.model_dump() for h in sp.hyperlinks],
            sp.dimension.crop_bbox, sp.dimension.media_bbox)


def columns_only(page):
    n = 0
    for k in (dp.CellKind.word_cells, dp.CellKind.line_cells):
        t = page.cells(k)
        for f in ("r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3"):
            getattr(t, f).tolist()
        t.text(); t.font_key(); t.font_name(); t.rendering_mode.tolist(); t.left_to_right.tolist()
        t.widget.tolist()
        n += len(t)
    im = page.images()
    for f in ("x0", "y0", "x1", "y1", "visible_x0", "visible_y0", "visible_x1", "visible_y1", "is_visible"):
        getattr(im, f).tolist()
    w, h = page.widgets(), page.hyperlinks()
    w.text(); h.uri()
    return n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pdf-dir", required=True)
    ap.add_argument("--files", required=True)
    ap.add_argument("--max-pages", type=int, default=1500)
    a = ap.parse_args()
    paths = [str(Path(a.pdf_dir) / l.strip()) for l in open(a.files) if l.strip()]

    cc = ContentConfig(char_cells_content_level=ContentLevel.COMPUTE,
                       word_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
                       line_cells_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE,
                       shapes_content_level=ContentLevel.COMPUTE,
                       bitmaps_content_level=ContentLevel.COMPUTE_AND_MATERIALIZE, include_bitmap_bytes=False)
    old = DoclingThreadedPdfParser(ThreadedPdfParserConfig(threads=4, page_content_config=cc),
                                   DecodeConfig(enforce_same_font=True))
    new = dp.Parser(threads=4)
    t = {"old": 0.0, "faithful": 0.0, "construct": 0.0, "columns": 0.0}
    pages = cells = mismatch = 0
    for path in paths:
        if pages >= a.max_pages:
            break
        key = old.load(path)
        olds = {}
        for res in old.iterate_results():
            t0 = time.perf_counter()
            sp = res.get_page()
            t["old"] += time.perf_counter() - t0
            olds[res.page_number] = model_key(sp)
        old.unload(key)
        doc = new.load(dp.Source.from_file(path))
        with new.run([dp.PageRequest.all(doc, keep_char_cells=False)]) as run:
            for r in run:
                page = r.page
                t0 = time.perf_counter(); sp_f = adapter.segmented_page(page); t1 = time.perf_counter()
                sp_c = adapter.segmented_page(page, True); t2 = time.perf_counter()
                cells += columns_only(page); t3 = time.perf_counter()
                t["faithful"] += t1 - t0; t["construct"] += t2 - t1; t["columns"] += t3 - t2
                ok = olds.pop(r.page_number) == model_key(sp_f)
                mismatch += 0 if ok else 1
                pages += 1
        new.unload(doc)
    print(json.dumps({
        "pages": pages, "word_plus_line_cells": cells, "adapter_model_mismatch_pages": mismatch,
        "us_per_page": {k: round(v / pages * 1e6, 1) for k, v in t.items()},
        "us_per_cell": {k: round(v / max(cells, 1) * 1e6, 3) for k, v in t.items()},
        "ceiling_pages_per_s_single_consumer": {k: round(pages / v, 1) for k, v in t.items() if v},
    }, indent=1))


if __name__ == "__main__":
    main()
