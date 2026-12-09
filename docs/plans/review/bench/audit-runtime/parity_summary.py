"""Summarise parity.py output: per table, how many pages differ, which fields, and examples."""

import json
import sys
from collections import Counter, defaultdict

TABLES = ["char", "word", "line", "shapes", "images", "image_px", "widgets", "links", "shape_lines", "conn_bounds",
          "marked", "intersects", "geom", "render", "crop", "render2", "page_crop", "page_crop2", "lazy"]


def decoded_summary(pages):
    """--decoded-images (L195 (5)): decoded_image against 7.28.0's Pillow image, per class (filter, colour model,
    bits per component, mask): images, equal, size differs, refused, the mean and max absolute difference, the
    share of pixels off by more than 8 (RGB and alpha maxima apart)."""
    rows = [(p["doc"], p["page"], d) for p in pages for d in p.get("decoded", [])]
    if not rows:
        return
    by = defaultdict(list)
    for doc, page, d in rows:
        by[tuple(d["cls"])].append((doc, page, d))
    print(f"\n== decoded images: {len(rows)} visible images on {len({(r[0], r[1]) for r in rows})} pages in "
          f"{len({r[0] for r in rows})} documents; {sum(1 for r in rows if 'old_none' in r[2])} without a 7.28.0 "
          "Pillow image (B35)")
    print("filter | model | bpc | mask | images | no old image | equal | size differs | refused | mean abs "
          "| max abs (rgb/alpha) | px > 8 | example")
    for cls, items in sorted(by.items(), key=lambda kv: -len(kv[1])):
        cmp = [d for _, _, d in items if "mean" in d]
        n_px = sum(d["n"] for d in cmp)
        print(" | ".join(map(str, cls)), "|", len(items), "|", sum(1 for _, _, d in items if "old_none" in d), "|",
              sum(1 for d in cmp if d["max"] == 0), "|",
              sum(1 for _, _, d in items if "size" in d), "|",
              dict(Counter(d["new_error"] for _, _, d in items if "new_error" in d)) or 0, "|",
              f"{sum(d['mean'] * d['n'] for d in cmp) / n_px:.2f}" if n_px else "-", "|",
              f"{max(d['rgb_max'] for d in cmp)}/{max(d['alpha_max'] for d in cmp)}" if cmp else "-", "|",
              f"{100 * sum(d['gt8'] for d in cmp) / n_px:.1f} %" if n_px else "-", "|",
              next(((doc, page) for doc, page, d in items if d.get("max", 0) > 0 or "size" in d), "-"))


def main(path, n_examples=4):
    docs, pages, dests = [], [], []
    for line in open(path):
        r = json.loads(line)
        {"doc": docs, "dest_points": dests}.get(r.get("kind"), pages).append(r)
    print(f"documents: {len(docs)}  pages: {len(pages)}")
    for k in ("load_err_old", "load_err_new"):
        errs = [(d["doc"], d[k]) for d in docs if d.get(k)]
        print(f"{k}: {len(errs)} {errs[:5]}")
    pc = [(d["doc"], d["pages_old"], d["pages_new"]) for d in docs if d["pages_old"] != d["pages_new"]]
    print("page count differs:", pc[:10])
    for k in ("language", "xmp", "toc"):
        bad = [d for d in docs if k in d and d[k]]
        print(f"doc-level {k}: {len(bad)} documents differ", [(d['doc'], d[k]) for d in bad[:3]])
    print("doc-level toc entries compared:", sum(d.get("toc_n", 0) for d in docs))
    st = Counter((tuple(d["structure"]) for d in docs if "structure" in d))
    print("structure present (old, new):", dict(st))
    print("form present in old annotations:", sum(1 for d in docs if d.get("form_old")))

    for k in ("new_error", "old_missing", "new_missing", "old_error"):
        bad = [(p["doc"], p["page"], p.get(k)) for p in pages if k in p]
        print(f"{k}: {len(bad)} {bad[:5]}")

    totals = Counter()
    for p in pages:
        for k, v in p.get("counts", {}).items():
            totals[k] += v
    print("rows compared (old side):", dict(totals))

    for t in TABLES:
        bad = [p for p in pages if t in p and p[t]]
        if t == "render":
            print(f"\n== render: compared {sum(1 for p in pages if 'render_rgb_equal' in p)} pages")
        if not bad:
            print(f"== {t}: no difference")
            continue
        fields, ndoc = Counter(), {p["doc"] for p in bad}
        rows = 0
        for p in bad:
            v = p[t]
            if isinstance(v, dict):
                for f, c in v.get("per_field", {}).items():
                    fields[f] += c
                rows += v.get("rows_differ", 0) + v.get("only_old", 0) + v.get("only_new", 0)
                if "n_old" in v and v["n_old"] != v.get("n_new"):
                    fields["row_count"] += 1
        print(f"== {t}: {len(bad)} pages in {len(ndoc)} documents differ; rows {rows}; fields {dict(fields)}")
        for p in bad[:n_examples]:
            print("   ", p["doc"], p["page"], json.dumps(p[t])[:700])
        if t in ("render", "crop", "render2", "page_crop", "page_crop2"):
            px = sorted((p[t].get("px_differ", -1), p[t].get("max_abs", -1), p["doc"], p["page"]) for p in bad)
            print("    px_differ max/median:", px[-1], px[len(px) // 2])
            shape = [p for p in bad if "shape_old" in p[t]]
            print("    shape differs:", len(shape))
    print("page.crop at scale 1 and 2 compared on", sum(1 for p in pages if p.get("page_crops")), "pages")
    print("lazy against eager (L236) compared on", sum(1 for p in pages if p.get("lazy_compared")), "pages")
    decoded_summary(pages)
    axis = [p for p in pages if p.get("axis_box")]
    axis_rows = defaultdict(Counter)
    for p in axis:
        for t, v in p["axis_box"].items():
            axis_rows[t].update(v)
    print(f"axis box (new side): {len(axis)} pages with a defect; rows {dict((t, dict(c)) for t, c in axis_rows.items())}")
    # 5c part 2 (L195 (4), L199): the annotation table, new side only
    ann = [p for p in pages if p.get("annotation_table")]
    ann_rows = Counter()
    for p in ann:
        ann_rows.update({k: v for k, v in p["annotation_table"].items() if k != "subset_max_abs"})
    print(f"annotation table (new side): {sum(p.get('annotation_rows', 0) for p in pages)} rows on "
          f"{sum(1 for p in pages if 'annotation_rows' in p)} pages; {len(ann)} pages with a defect {dict(ann_rows)}",
          [(p["doc"], p["page"], p["annotation_table"]) for p in ann[:3]],
          "subset box max abs:", max((p["annotation_table"].get("subset_max_abs", 0) for p in ann), default=0))
    rgb_only = [p for p in pages if "render" in p and p.get("render_rgb_equal")]
    print("render differs only in alpha (RGB equal):", len(rgb_only))
    extra = Counter()
    for p in pages:
        for k, v in (p.get("old_extra") or {}).items():
            extra[k] += v
    print("old model fields without decoder data, violations:", dict(extra))
    new_only = defaultdict(int)
    for p in pages:
        no = p.get("new_only") or {}
        for k, v in (no.get("clip_rows") or {}).items():
            new_only["clip_rows_" + k] += v
        new_only["invisible_images"] += no.get("invisible_images", 0)
        new_only["multi_subpath_paths_old"] += no.get("multi_subpath_paths_old", 0)
    print("new-only data:", dict(new_only))
    rot = Counter(tuple(p["rotation_vs_angle"]) for p in pages if p.get("rotation_vs_angle"))
    print("old angle vs new rotation (where different):", dict(rot))
    # 5c part 2 (L197, L202): the page frame
    print("geometry boxes compared after the page-frame mapping (crop origin not 0):",
          sum(1 for p in pages if p.get("geom_mapped")))
    toc = Counter()
    for d in dests:
        toc.update((d.get("toc_points") or {}).get("counts", {}))
    bad_toc = [(d["doc"], d["toc_points"]) for d in dests
               if set((d.get("toc_points") or {}).get("counts", {})) - {"equal", "equal_mapped"}
               or "n_old" in (d.get("toc_points") or {})]
    print(f"outline points against 7.28.0 after the mapping: {dict(toc)}; documents with a defect: {len(bad_toc)}",
          bad_toc[:3])
    bad = [(d["doc"], d["n_defects"], d["defects"]) for d in dests if d.get("n_defects")]
    print(f"destination points against from_user_space(arguments): checked {sum(d['checked'] for d in dests)}, "
          f"not run {sum(d['not_run'] for d in dests)}, defects {sum(d['n_defects'] for d in dests)}", bad[:3])


if __name__ == "__main__":
    main(sys.argv[1])
