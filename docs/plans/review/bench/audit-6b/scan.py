"""Inventory annotation subtypes, forms, attachments, XMP and /Info over a PDF set, with HEAD's native editor."""
import collections, json, sys, pathlib
import docling_pdf._native as n

n.set_log_level(n.LogLevel.fatal) if hasattr(n.LogLevel, "fatal") else None
roots = [pathlib.Path(p) for p in sys.argv[1:]]
files = sorted(f for r in roots for f in (r.rglob("*.pdf") if r.is_dir() else [r]))
subtypes = collections.Counter(); docs_with = collections.defaultdict(list)
for f in files:
    try:
        ed = n.PdfEditor(source=n.Source.from_file(str(f)), read_only=True)
    except Exception as e:
        continue
    with ed:
        info = ed.info()
        if len(info.attachments()):
            docs_with["attachments"].append(f.name)
        if info.xmp is not None:
            docs_with["xmp"].append(f.name)
        if len(info.info()):
            docs_with["info"].append(f.name)
        if ed.has_form():
            docs_with["acroform"].append(f.name)
        if ed.has_xfa():
            docs_with["xfa"].append(f.name)
        seen = set()
        for p in range(1, ed.page_count() + 1):
            try:
                with ed.get_page(page_no=p) as v:
                    for a in json.loads(v.annotations):
                        st = a.get("/Subtype", "?")
                        subtypes[st] += 1
                        seen.add(st)
            except Exception:
                pass
        for st in seen:
            docs_with["annot " + st].append(f.name)
print(json.dumps({"files": len(files), "annotation_counts": subtypes,
                  "docs_with": {k: (len(v), v[:6]) for k, v in sorted(docs_with.items())}}, indent=1))
