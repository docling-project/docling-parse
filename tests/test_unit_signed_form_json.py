#!/usr/bin/env python
"""The /AcroForm export of a signed, tagged document stays inside the form.

A certification signature carries /Reference[0]/Data, which Acrobat and iText
point back at the catalog. Serialising the form used to follow that reference
into the whole document, and from the structure tree back into every page
once per element that named it, so loading a 90-page signed file took minutes
and gigabytes (docling-parse#399). The fixture is the smallest document with
that shape: one signature field, one structure element per page, pages with a
font. The form export itself is gone (L161); the tests check what the page
widgets, the editor's fields and the document information still show (L165).
"""

import json
import threading

import docling_pdf as dp
from docling_pdf import PdfEditor
from tests import editor_reads as er
from tests.pdf_builder import build_pdf, content_stream, parse_results


def _signed_tagged_pdf(number_of_pages: int = 1) -> bytes:
    # object numbers, in the order build_pdf assigns them
    first_page = 3
    first_content = first_page + number_of_pages
    field = first_content + number_of_pages
    signature = field + 1
    struct_tree_root = signature + 1
    first_element = struct_tree_root + 1
    font = first_element + number_of_pages

    def page(i: int) -> str:
        annots = f" /Annots [{field} 0 R]" if i == 0 else ""
        return (
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] "
            f"/Contents {first_content + i} 0 R "
            f"/Resources << /Font << /F1 {font} 0 R >> >>{annots} "
            f"/StructParents {i} >>"
        )

    kids = " ".join(f"{first_page + i} 0 R" for i in range(number_of_pages))
    elements = " ".join(f"{first_element + i} 0 R" for i in range(number_of_pages))
    parent_tree = " ".join(
        f"{i} [{first_element + i} 0 R]" for i in range(number_of_pages)
    )

    objects: list[str | bytes] = [
        # 1: the form, next to the structure tree it must not drag in
        "<< /Type /Catalog /Pages 2 0 R /MarkInfo << /Marked true >> "
        f"/StructTreeRoot {struct_tree_root} 0 R "
        f"/AcroForm << /Fields [{field} 0 R] /SigFlags 3 >> >>",
        # 2
        f"<< /Type /Pages /Kids [{kids}] /Count {number_of_pages} >>",
    ]
    objects.extend(page(i) for i in range(number_of_pages))
    objects.extend(
        content_stream("BT /F1 12 Tf 20 100 Td (signed) Tj ET")
        for _ in range(number_of_pages)
    )
    objects.extend(
        [
            # the signature field, merged with its widget on the first page
            "<< /FT /Sig /T (Signature1) /Type /Annot /Subtype /Widget /F 4 "
            f"/Rect [0 0 0 0] /P {first_page} 0 R /V {signature} 0 R >>",
            # the signature; /Data is the catalog, as Acrobat and iText write it
            "<< /Type /Sig /Filter /Adobe.PPKLite /SubFilter /adbe.pkcs7.detached "
            "/ByteRange [0 0 0 0] /Contents <3030> /M (D:20261016120000Z) "
            "/Reference [<< /Type /SigRef /TransformMethod /DocMDP "
            "/TransformParams << /Type /TransformParams /P 2 /V /1.2 >> "
            "/DigestMethod /SHA256 /Data 1 0 R >>] >>",
            f"<< /Type /StructTreeRoot /K [{elements}] "
            f"/ParentTree << /Nums [{parent_tree}] >> >>",
        ]
    )
    objects.extend(
        f"<< /Type /StructElem /S /P /P {struct_tree_root} 0 R "
        f"/Pg {first_page + i} 0 R /K [0] >>"
        for i in range(number_of_pages)
    )
    objects.append("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    assert len(objects) == font
    return build_pdf(objects)


def _assert_signature_field(page, fields: dict) -> None:
    # the form is no longer dumped (L161): the page widgets and the editor's
    # fields still show the signature field, and nothing else (L165)
    assert [(w.field_name, w.field_type) for w in page.widgets()] == [
        ("Signature1", "/Sig")
    ]
    assert {name: f["type"] for name, f in fields.items()} == {"Signature1": "/Sig"}


def test_signature_reference_does_not_expand_the_document():
    pdf = _signed_tagged_pdf()
    with PdfEditor(source=pdf) as editor:
        fields = er.fields(editor)
    page = parse_results(pdf)[1].page
    _assert_signature_field(page, fields)

    # the page behind the signature still decodes as before
    assert [cell.text for cell in page.cells(dp.CellKind.line_cells)] == ["signed"]


def test_annotations_are_served_while_the_workers_copy_pages():
    """The document information is requested while several workers copy pages out
    of the document.

    Once from the main thread for every result, and continuously from a second
    thread: the first request contends with a page write, the later ones must
    not queue behind one, and none of them may disturb the pages.
    """
    number_of_pages = 12
    dp.set_log_level(dp.LogLevel.fatal)
    parser = dp.Parser(threads=4, max_pending_results=2)
    doc = parser.load(dp.Source.from_bytes(_signed_tagged_pdf(number_of_pages)))

    def _assert_info() -> None:
        # the structure tree is what the dropped form dump was dragging in
        tree = parser.document_info(doc).structure_tree
        assert tree is not None
        assert len(json.loads(tree)["elements"]) == number_of_pages

    results = parser.run([dp.PageRequest.all(doc)])
    # the first result starts the workers: from here on, pages are being
    # copied out of the document while the information is requested
    pages = [next(results)]

    done = threading.Event()
    failures: list[Exception] = []

    def request_info_continuously() -> None:
        try:
            while not done.is_set():
                _assert_info()
        except Exception as exc:  # reported on the main thread below
            failures.append(exc)

    requester = threading.Thread(target=request_info_continuously)
    requester.start()
    try:
        for result in results:
            pages.append(result)
            _assert_info()
    finally:
        done.set()
        requester.join()

    assert not failures, failures
    assert sorted(page.page_number for page in pages) == list(
        range(1, number_of_pages + 1)
    )
    for page in pages:
        assert page, page.error
        assert [c.text for c in page.page.cells(dp.CellKind.line_cells)] == ["signed"]
    parser.close()
