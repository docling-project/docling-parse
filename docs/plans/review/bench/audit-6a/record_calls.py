"""Run Docling's standard PDF pipeline (7.28.0 backend) and log every page-image request the backend receives.

Usage: record_calls.py <pdf-dir> <docs.txt> <max-pages-per-doc> <out.jsonl> [serve]
"serve" adds generate_picture_images=True, images_scale=2.0 (docling-serve's common setting).
One JSON line per backend get_page_image call: doc, page, scale, crop (top-left l,t,r,b in points or null),
plus one "page" line per page with its size and the number of bitmap rects.
"""
import json
import sys
from pathlib import Path

from docling.backend import docling_parse_backend as dpb
from docling.datamodel.base_models import InputFormat
from docling.datamodel.pipeline_options import PdfPipelineOptions
from docling.document_converter import DocumentConverter, PdfFormatOption

pdf_dir, docs, max_pages, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
serve = len(sys.argv) > 5 and sys.argv[5] == "serve"
log = open(out, "a")
done = {json.loads(l)["doc"] for l in open(out) if '"done"' in l} if Path(out).exists() else set()
cur = {"doc": None}

orig = dpb.ThreadedDoclingParsePageBackend.get_page_image


def get_page_image(self, scale=1, cropbox=None):
    crop = None
    if cropbox is not None:
        tl = cropbox.to_top_left_origin(self.get_size().height)
        crop = [tl.l, tl.t, tl.r, tl.b]
    log.write(json.dumps({"kind": "call", "doc": cur["doc"], "page": self.page_no, "scale": scale,
                          "crop": crop}) + "\n")
    return orig(self, scale=scale, cropbox=cropbox)


dpb.ThreadedDoclingParsePageBackend.get_page_image = get_page_image

opts = PdfPipelineOptions()
if serve:
    opts.generate_picture_images = True
    opts.images_scale = 2.0
conv = DocumentConverter(format_options={InputFormat.PDF: PdfFormatOption(pipeline_options=opts)})
for name in [l.strip() for l in open(docs) if l.strip()]:
    if name in done:
        continue
    cur["doc"] = name
    res = conv.convert(Path(pdf_dir) / name, page_range=(1, max_pages))
    for p in res.pages:
        log.write(json.dumps({"kind": "page", "doc": name, "page": p.page_no,
                              "w": p.size.width, "h": p.size.height}) + "\n")
    log.write(json.dumps({"kind": "done", "doc": name, "status": str(res.status)}) + "\n")
    log.flush()
