"""A one-page PDF with a /FileAttachment annotation whose file is NOT in /Names /EmbeddedFiles,
plus one name-tree attachment. What can each library hand out? venv-both python, -I. argv[1]: output dir."""
import json, pathlib, sys
out_dir = pathlib.Path(sys.argv[1]); out_dir.mkdir(parents=True, exist_ok=True)
payload_a, payload_t = b"annotation-attached bytes\n", b"name-tree bytes\n"
objs = [
    b"<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << /Names [(tree.txt) 7 0 R] >> >> >>",
    b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
    b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Annots [4 0 R] /Contents 8 0 R >>",
    b"<< /Type /Annot /Subtype /FileAttachment /Rect [10 10 30 30] /Contents (a note) /FS 5 0 R /Name /Paperclip >>",
    b"<< /Type /Filespec /F (annot.txt) /UF (annot.txt) /EF << /F 6 0 R >> >>",
    b"<< /Type /EmbeddedFile /Length %d >>\nstream\n" % len(payload_a) + payload_a + b"\nendstream",
    b"<< /Type /Filespec /F (tree.txt) /UF (tree.txt) /EF << /F 9 0 R >> >>",
    b"<< /Length 0 >>\nstream\n\nendstream",
    b"<< /Type /EmbeddedFile /Length %d >>\nstream\n" % len(payload_t) + payload_t + b"\nendstream",
]
pdf = bytearray(b"%PDF-1.7\n"); offs = []
for i, o in enumerate(objs, 1):
    offs.append(len(pdf)); pdf += b"%d 0 obj\n" % i + o + b"\nendobj\n"
x = len(pdf); pdf += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
for o in offs: pdf += b"%010d 00000 n \n" % o
pdf += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)
path = out_dir / "fileattachment.pdf"; path.write_bytes(pdf)

import docling_pdf._native as n
from docling_parse.pdf_parser import DoclingPdfParser
from docling_parse.pdf_editor import PdfEditor as OldEditor
res = {}
doc = DoclingPdfParser().load(str(path)); sp = doc.get_page(1)
res["old_parser_page"] = {"widgets": len(sp.widgets), "hyperlinks": len(sp.hyperlinks), "cells": len(sp.char_cells)}
oe = OldEditor(source=str(path))
res["old_editor_attachment_info"] = [a["name"] for a in oe.attachment_info]
res["old_editor_page_annotation"] = oe.get_page(page_no=1).annotations
with n.PdfEditor(source=n.Source.from_file(str(path)), read_only=True) as ed:
    res["new_info_attachments"] = [r.name for r in ed.info().attachments()]
    res["new_get_attachment_tree"] = ed.get_attachment(name="tree.txt")
    try:
        res["new_get_attachment_annot"] = ed.get_attachment(name="annot.txt")
    except Exception as e:
        res["new_get_attachment_annot"] = f"{type(e).__name__}: {e}"
    with ed.get_page(page_no=1) as v:
        res["new_editor_page_annotation"] = json.loads(v.annotations)
    pg = ed.page(1)
    res["new_parser_page"] = {"widgets": len(pg.widgets()), "hyperlinks": len(pg.hyperlinks()),
                              "chars": len(pg.cells(n.CellKind.char_cells))}
print(json.dumps(res, default=lambda b: b.decode() if isinstance(b, bytes) else str(b), indent=1))
