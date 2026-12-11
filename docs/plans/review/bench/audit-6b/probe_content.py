"""audit-6b probes: old (docling-parse 7.28.0) and new (HEAD docling_pdf._native) side by side.
Run with the audit-runtime venv-both python, -I. Prints one JSON object per section."""
import hashlib, io, json, pathlib, sys, time
from collections import Counter

import docling_pdf._native as n
from docling_parse.pdf_parser import DoclingPdfParser, DecodeConfig
from docling_parse.pdf_editor import PdfEditor as OldEditor

ROOT = pathlib.Path("<repo>")
REG = ROOT / ".references/docling-pdf-dataset/regression"
FORMS = ROOT / "tests/data/forms"
scan = json.loads((ROOT / "docs/plans/review/bench/audit-6b/scan.json").read_text())
dw = scan["docs_with"]
def out(name, obj): print(json.dumps({name: obj}, default=str))
def new_page(path, pno=1, **kw):
    with n.Parser(threads=1) as p:
        d = p.load(n.Source.from_file(str(path)))
        with p.run([n.PageRequest.pages(d, [pno], **kw)]) as run:
            for r in run:
                return r.page, p.document_info(d)

# 1. do_sanitization True vs False, and orig vs text, on the old library
which = sys.argv[1] if len(sys.argv) > 1 else "all"
if which in ("all", "sanit"):
    files = sorted(REG.glob("*.pdf"))[:60]
    diff = Counter(); orig_ne = 0; cells_seen = 0; pages = 0
    for f in files:
        try:
            docs = {s: DoclingPdfParser().load(str(f), decode_config=DecodeConfig(do_sanitization=s)) for s in (True, False)}
            npg = min(2, docs[True].number_of_pages())
        except Exception:
            continue
        for pno in range(1, npg + 1):
            a, b = (docs[s].get_page(pno) for s in (True, False))
            pages += 1
            for kind in ("char_cells", "word_cells", "textline_cells"):
                ca, cb = getattr(a, kind), getattr(b, kind)
                ka = [(c.text, c.rect.r_x0, c.rect.r_y0, c.rect.r_x2, c.rect.r_y2) for c in ca]
                kb = [(c.text, c.rect.r_x0, c.rect.r_y0, c.rect.r_x2, c.rect.r_y2) for c in cb]
                if ka != kb: diff[kind] += 1
                for c in ca:
                    cells_seen += 1
                    orig_ne += c.orig != c.text
    out("sanitization", {"docs": len(files), "pages": pages, "pages_differing_by_kind": diff,
                         "cells": cells_seen, "cells_orig_ne_text": orig_ne})

# 2. the old document-level form dump, and the new page widgets / editor fields of the same files
if which in ("all", "form"):
    for f in [FORMS / "registration.pdf", FORMS / "f1040.pdf", REG / dw["annot /Widget"][1][0]]:
        doc = DoclingPdfParser().load(str(f))
        ann = doc.get_annotations()
        form = ann.form if ann else None
        text = json.dumps(form)
        fields = form.get("/Fields", []) if isinstance(form, dict) else []
        sample = fields[0] if fields else None
        with n.PdfEditor(source=n.Source.from_file(str(f)), read_only=True) as ed:
            typed = json.loads(ed.get_fields())
            pw = 0
            for pno in range(1, ed.page_count() + 1):
                pg = ed.page(pno, create_word_cells=False, create_line_cells=False, keep_char_cells=False)
                pw += len(pg.widgets())
        out("form:" + f.name, {"old_form_top_keys": sorted(form) if isinstance(form, dict) else form,
                               "old_form_json_bytes": len(text), "old_form_top_fields": len(fields),
                               "old_streams_as_text": text.count("[stream]"),
                               "old_skipped_markers": text.count("[skipping"),
                               "old_sample_field": json.dumps(sample)[:400],
                               "new_get_fields_count": len(typed),
                               "new_get_fields_sample": json.dumps(next(iter(typed.items()), None))[:400],
                               "new_page_widgets_total": pw})

# 3. XMP metadata: old get_meta() (docling-core PdfMetaData) vs new xmp_text and the /Info table
if which in ("all", "meta"):
    for name in dw["xmp"][1][:3] + ["10003567098752154021-14.pdf"]:
        f = REG / name
        doc = DoclingPdfParser().load(str(f))
        meta = doc.get_meta()
        with n.PdfEditor(source=n.Source.from_file(str(f)), read_only=True) as ed:
            info = ed.info()
            infod = {r.key: r.value for r in info.info()}
            xt = info.xmp_text
        out("meta:" + name, {"old_get_meta_data": meta.data if meta else None,
                             "old_meta_xml_len": len(meta.xml) if meta else None,
                             "new_xmp_text_len": len(xt) if xt else None,
                             "new_info_dict": infod})

# 4. attachments: what the old and the new API give
if which in ("all", "attach"):
    for name in dw["attachments"][1][:3]:
        f = REG / name
        doc = DoclingPdfParser().load(str(f))
        ann = doc.get_annotations()
        old_parser_mentions = json.dumps(ann.model_dump(mode="json") if ann else {}).count("EmbeddedFile")
        oe = OldEditor(source=str(f))
        oinfo = oe.attachment_info
        oname = oinfo[0]["name"]
        obytes = oe.get_attachment(name=oname)
        page, info = new_page(f)
        rows = [(r.name, r.filename, r.mime_type, r.file_size) for r in info.attachments()]
        with n.PdfEditor(source=n.Source.from_file(str(f)), read_only=True) as ed:
            nbytes = ed.get_attachment(name=rows[0][0])
        out("attach:" + name, {"old_parser_EmbeddedFile_mentions": old_parser_mentions,
                               "old_editor_info": oinfo[:2], "old_editor_bytes": len(obytes),
                               "old_sha": hashlib.sha256(obytes).hexdigest()[:16],
                               "new_parser_rows": rows[:2], "new_editor_bytes": len(nbytes),
                               "new_sha": hashlib.sha256(nbytes).hexdigest()[:16]})

# 5. links and widgets: parser page tables vs the editor's raw page annotations
if which in ("all", "annots"):
    tot = Counter()
    for name in sorted(set(dw["annot /Link"][1] if False else []) ) or []:
        pass
    docs = [REG / x for x in json.loads((ROOT / "docs/plans/review/bench/audit-6b/scan.json").read_text())["docs_with"]["annot /Link"][1]]
    # scan.json keeps only 6 names per key; rescan the full set
    allf = sorted(REG.glob("*.pdf")) + sorted(FORMS.glob("*.pdf")) + sorted((ROOT / "tests/data/cases").glob("*.pdf"))
    for f in allf:
        try:
            ed = n.PdfEditor(source=n.Source.from_file(str(f)), read_only=True)
        except Exception:
            continue
        with ed:
            try:
                fields = json.loads(ed.get_fields())
            except Exception:
                fields = {}
            tot["typed_field_widget_rects"] += sum(len(v.get("rects", [])) for v in fields.values())
            for pno in range(1, ed.page_count() + 1):
                try:
                    with ed.get_page(page_no=pno) as v:
                        ann = json.loads(v.annotations)
                    pg = ed.page(pno, create_word_cells=False, create_line_cells=False, keep_char_cells=False,
                                 keep_shapes=False, keep_bitmaps=False)
                except Exception:
                    tot["page_errors"] += 1
                    continue
                links = [a for a in ann if a.get("/Subtype") == "/Link"]
                tot["editor_links"] += len(links)
                tot["editor_links_with_A"] += sum("/A" in a for a in links)
                tot["editor_links_dest_only"] += sum("/A" not in a and "/Dest" in a for a in links)
                tot["editor_links_uri"] += sum(isinstance(a.get("/A"), dict) and a["/A"].get("/S") == "/URI" for a in links)
                tot["editor_links_with_page"] += sum("page" in a for a in links)
                hl = pg.hyperlinks()
                tot["parser_hyperlinks"] += len(hl)
                tot["parser_hyperlinks_empty_uri"] += sum(u == "" for u in hl.uri())
                tot["editor_widgets"] += sum(a.get("/Subtype") == "/Widget" for a in ann)
                tot["parser_widgets"] += len(pg.widgets())
                for a in ann:
                    st = a.get("/Subtype")
                    if st not in ("/Link", "/Widget"):
                        tot["other " + str(st)] += 1
                        tot["other_with_Contents"] += "/Contents" in a
    out("annots", tot)
