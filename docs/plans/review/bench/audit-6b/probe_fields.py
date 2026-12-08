"""Per document: widget annotations on pages vs page WIDGETS rows vs get_fields rects/pages (HEAD)."""
import json, pathlib, sys
import docling_pdf._native as n
ROOT = pathlib.Path("<repo>")
files = sorted((ROOT / ".references/docling-pdf-dataset/regression").glob("*.pdf")) + sorted((ROOT / "tests/data/forms").glob("*.pdf"))
for f in files:
    try:
        ed = n.PdfEditor(source=n.Source.from_file(str(f)), read_only=True)
    except Exception:
        continue
    with ed:
        if not ed.has_form():
            continue
        fields = json.loads(ed.get_fields())
        rects = sum(len(v.get("rects", [])) for v in fields.values())
        nopages = sum(1 for v in fields.values() if not v.get("pages"))
        w = 0
        for p in range(1, ed.page_count() + 1):
            with ed.get_page(page_no=p) as v:
                w += sum(a.get("/Subtype") == "/Widget" for a in json.loads(v.annotations))
        print(f.name, "fields", len(fields), "field_rects", rects, "fields_without_pages", nopages, "page_widget_annots", w)
