"""Self-check of parity.py: a real page compared with itself is equal; one perturbed value per table is caught.

Usage: parity_selfcheck.py file.pdf [page]; page 2 of tests/conformance/offset_crop.pdf (/Rotate 90, crop box
50 60 550 700) exercises the page-frame mapping of 5c part 2."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np  # noqa: E402

import docling_pdf as dp  # noqa: E402
from docling_pdf import _native as dp_native  # noqa: E402
import parity  # noqa: E402
from docling_parse.pdf_parser import (ContentConfig, DecodeConfig, DoclingThreadedPdfParser,  # noqa: E402
                                      RenderConfig, ThreadedPdfParserConfig)

pdf = sys.argv[1]
pn = int(sys.argv[2]) if len(sys.argv) > 2 else 1
rc = RenderConfig(); rc.scale = 1.0
op = DoclingThreadedPdfParser(ThreadedPdfParserConfig(threads=1, render_config=rc, page_content_config=ContentConfig()),
                              DecodeConfig())
k = op.load(pdf, page_range=(pn, pn))
o = parity.old_page_record(next(op.iterate_results()), True, True)
np_ = dp.Parser(threads=1)
d = np_.load(dp.Source.from_file(pdf))
checks = 0
with np_.run([dp.PageRequest.range(d, pn, pn, renderable=True, keep_image_bytes=True,
                                   eager=dp.RenderConfig(scale=1.0))]) as run:
    page = next(iter(run)).page
    n = parity.new_page_record(page, True, True, True)
    # 5c part 2, the destination points against from_user_space() of the raw arguments (L202 (2))
    pts = [("named", 0, 1, [100.0, 500.0, 0.0], *page.from_user_space(100.0, 500.0)),  # XYZ
           ("open", 0, 3, [500.0], *page.from_user_space(-7.0, 500.0)),  # FIT_H: the media left edge
           ("outline", 0, 5, [10.0, 20.0, 30.0, 40.0], *page.from_user_space(10.0, 40.0))]  # FIT_R: left, top
    assert parity.check_dest_points(page, pts, -7.0) == []
    pts[1] = pts[1][:4] + (pts[1][4] + 1e-12, pts[1][5])
    assert len(parity.check_dest_points(page, pts, -7.0)) == 1; checks += 1
    # 5c part 2, the annotation table (L195 (4), L199): one perturbation per check
    with dp_native.PdfEditor(source=dp.Source.from_file(pdf)) as ed:
        a = parity.annotation_record(page, ed.get_page(pn))
    assert parity.annotation_defects(page, a) is None, parity.annotation_defects(page, a)
    if a["rows"]:
        print("annotation rows", len(a["rows"]), "links", len(a["subsets"]["/Link"]))
        a["json"].append(99)
        assert parity.annotation_defects(page, a) == {"positions": 1}; checks += 1
        a["json"].pop()
        v = a["view"][0]; a["view"][0] = (v[0], v[1], v[2] + 1e-12, *v[3:])
        assert parity.annotation_defects(page, a) == {"editor_rows": 1}; checks += 1
        a["view"][0] = v
        r = a["rows"][0]; a["rows"][0] = (*r[:6], r[6] + 1e-12, *r[7:])
        defects = parity.annotation_defects(page, a)
        assert defects["page_frame"] == 1 and set(defects) <= {"page_frame", "subset_link", "subset_widget",
                                                               "subset_max_abs"}, defects
        checks += 1
        a["rows"][0] = r
        for kind in ("/Link", "/Widget"):
            if a["subsets"][kind]:
                s = a["subsets"][kind][0]; a["subsets"][kind][0] = (s[0], s[1] - 1e-12, *s[2:])
                defects = parity.annotation_defects(page, a)
                assert 0 < defects.pop("subset_max_abs") < 1e-9, defects
                assert defects == {"subset_" + kind[1:].lower(): 1}, defects; checks += 1
                a["subsets"][kind][0] = s
    # 5c part 2, --decoded-images (L195 (5)): the page's own decoded images as the old side are equal; one changed
    # sample is measured
    t = page.images()
    own = [np.asarray(page.decoded_image(i).pixels).copy() for i in range(len(t)) if t.is_visible[i]]
    if own:
        assert all(d.get("max") == 0 for d in parity.decoded_record(page, own)), parity.decoded_record(page, own)
        own[0][0, 0, 0] ^= 1
        assert parity.decoded_record(page, own)[0]["max"] == 1; checks += 1
base = parity.compare_page(o, n)
assert set(base) <= {"counts", "new_only", "render_rgb_equal", "geom_mapped", "rotation_vs_angle",
                     "page_crops"}, base  # class 5
print("page", pn, "crop origin", o["geom"]["crop"][:2], "mapped" if "geom_mapped" in base else "not mapped")
# 5c part 2, the geometry boxes after the page-frame mapping (L197)
media = n["geom"]["media"]
n["geom"]["media"] = (media[0] + 1e-12, *media[1:])
assert parity.compare_page(o, n)["geom"].keys() == {"media"}; checks += 1
n["geom"]["media"] = media
# 5c part 2, the outline points against 7.28.0 after the mapping
ox, oy = o["geom"]["crop"][:2]
size = (o["geom"]["w"], o["geom"]["h"])
old_toc = [(pn, (100.0, 500.0), size), None, (pn, None, size)]
new_toc = [(pn, (100.0 - ox, 500.0 - oy), size), None, (pn, None, size)]
got = parity.compare_toc_points(old_toc, new_toc, {pn: (ox, oy)})["counts"]
assert set(got) <= {"equal", "equal_mapped"} and sum(got.values()) == 3, got
new_toc[0] = (pn, (100.0 - ox, 500.0 - oy + 1e-9), size)
assert parity.compare_toc_points(old_toc, new_toc, {pn: (ox, oy)})["counts"].get("point_differs") == 1; checks += 1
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
# 5c part 2, page.crop against 7.28.0's get_image(scale, cropbox) (L194)
for k, t in (("pcrop1", "page_crop"), ("pcrop2", "page_crop2")):
    keep = n[k]; px = keep.copy(); px[1, 2, 0] ^= 1; n[k] = px
    assert parity.compare_page(o, n)[t]["px_differ"] == 1; checks += 1
    n[k] = keep
print("self-check passed,", checks, "perturbations caught")
