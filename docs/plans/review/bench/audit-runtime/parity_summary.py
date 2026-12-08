"""Summarise parity.py output: per table, how many pages differ, which fields, and examples."""

import json
import sys
from collections import Counter, defaultdict

TABLES = ["char", "word", "line", "shapes", "images", "image_px", "widgets", "links", "shape_lines", "conn_bounds",
          "marked", "intersects", "geom", "render", "crop", "render2"]


def main(path, n_examples=4):
    docs, pages = [], []
    for line in open(path):
        r = json.loads(line)
        (docs if r.get("kind") == "doc" else pages).append(r)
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
        if t in ("render", "crop", "render2"):
            px = sorted((p[t].get("px_differ", -1), p[t].get("max_abs", -1), p["doc"], p["page"]) for p in bad)
            print("    px_differ max/median:", px[-1], px[len(px) // 2])
            shape = [p for p in bad if "shape_old" in p[t]]
            print("    shape differs:", len(shape))
    axis = [p for p in pages if p.get("axis_box")]
    axis_rows = defaultdict(Counter)
    for p in axis:
        for t, v in p["axis_box"].items():
            axis_rows[t].update(v)
    print(f"axis box (new side): {len(axis)} pages with a defect; rows {dict((t, dict(c)) for t, c in axis_rows.items())}")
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


if __name__ == "__main__":
    main(sys.argv[1])
