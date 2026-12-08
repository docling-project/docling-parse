"""Self-check of parity.py: a real page compared with itself is equal; one perturbed value per table is caught."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np  # noqa: E402

import docling_pdf as dp  # noqa: E402
import parity  # noqa: E402
from docling_parse.pdf_parser import (ContentConfig, DecodeConfig, DoclingThreadedPdfParser,  # noqa: E402
                                      RenderConfig, ThreadedPdfParserConfig)

pdf = sys.argv[1]
rc = RenderConfig(); rc.scale = 1.0
op = DoclingThreadedPdfParser(ThreadedPdfParserConfig(threads=1, render_config=rc, page_content_config=ContentConfig()),
                              DecodeConfig())
k = op.load(pdf, page_range=(1, 1))
o = parity.old_page_record(next(op.iterate_results()), True, True)
np_ = dp.Parser(threads=1)
d = np_.load(dp.Source.from_file(pdf))
with np_.run([dp.PageRequest.range(d, 1, 1, renderable=True, keep_image_bytes=True,
                                   eager=dp.RenderConfig(scale=1.0))]) as run:
    n = parity.new_page_record(next(iter(run)).page, True, True, True)
base = parity.compare_page(o, n)
assert set(base) <= {"counts", "new_only", "render_rgb_equal"}, base
checks = 0
for kind in ("char", "word", "line"):
    if n[kind]:
        r = list(n[kind][0]); r[8] = r[8] + "x"; n[kind][0] = tuple(r)
        assert parity.compare_page(o, n)[kind]["per_field"] == {"text": 1}; checks += 1
        n[kind][0] = o[kind][0]
        r = list(n[kind][-1]); r[0] = r[0] + 1e-12; n[kind][-1] = tuple(r)
        assert parity.compare_page(o, n)[kind]["per_field"] == {"r_x0": 1}; checks += 1
        n[kind][-1] = o[kind][-1]
for kind in ("char", "word", "line"):
    box = n[kind + "_axis"][0] if n[kind + "_axis"] else None
    if box and box[0] != box[2]:
        n[kind + "_axis"][0] = (box[2], box[1], box[0], box[3])  # x0 and x1 swapped
        assert parity.compare_page(o, n)["axis_box"][kind] == {"inverted": 1, "not_corner_bounds": 1}; checks += 1
        n[kind + "_axis"][0] = box
if n["shapes"]:
    n["shapes"].pop(); assert "shapes" in parity.compare_page(o, n); checks += 1
img = n["img"].copy(); img[3, 5, 1] ^= 1; n["img"] = img
c = parity.compare_page(o, n)
assert c["render"]["px_differ"] == 1 and c["render"]["bbox"] == [5, 3, 5, 3]; checks += 1
print("self-check passed,", checks, "perturbations caught")
