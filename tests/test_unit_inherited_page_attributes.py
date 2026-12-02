#!/usr/bin/env python
"""A page reads /Rotate and /CropBox from the page tree when it does not set them.

/MediaBox, /CropBox, /Resources and /Rotate are inheritable (ISO 32000-1,
7.7.3.4 and Table 30): a page that does not set one takes the value of its
nearest ancestor in the page tree. A page that inherits /Rotate or /CropBox
must therefore come out exactly like its twin that sets the same value on the
page itself: the same page size, the same cells and the same rendered image.
/BleedBox, /TrimBox and /ArtBox are not inheritable and stay page-only.

The cells of a document with more pages came out right before: each page is
copied into a one-page document before decoding, and that copy carries the
inherited values on the page. A one-page document is decoded as it is, and the
outline reads its page frames from the document as it is, whatever its length.
"""

from io import BytesIO

import pytest
from docling_core.types.doc.page import SegmentedPdfPage

from docling_parse.pdf_parser import DoclingPdfParser
from tests.pdf_builder import build_pdf, content_stream, parse_page, render_page

MEDIA_BOX = "[0 0 300 400]"
CROP_BOX = "[20 30 260 380]"
CONTENT = (
    "BT /F1 12 Tf 40 340 Td (ALPHA) Tj ET\n"
    "BT /F1 12 Tf 150 200 Td (MIDDLE) Tj ET\n"
    "BT /F1 12 Tf 200 60 Td (OMEGA) Tj ET\n"
)

Layout = tuple[tuple[float, float], dict[str, tuple[float, ...]]]


def _pdf(
    *,
    page: str = "",
    parent: str = "",
    grandparent: str | None = None,
    pages: int = 1,
    outline: bool = False,
) -> bytes:
    """`pages` identical pages under one /Pages node.

    `page` goes on every page, `parent` on the /Pages node that holds them, and
    `grandparent`, when given, on a root /Pages node above that one. With
    `outline`, one bookmark points at a position on the first page.
    """
    root = 2
    holder = 3 if grandparent is not None else root
    font = holder + 1
    content = font + 1
    kids = list(range(content + 1, content + 1 + pages))
    kids_array = " ".join(f"{kid} 0 R" for kid in kids)

    outlines = content + 1 + pages
    catalog_outline = f" /Outlines {outlines} 0 R" if outline else ""

    objects: list[str | bytes] = [f"<< /Type /Catalog /Pages 2 0 R{catalog_outline} >>"]
    if grandparent is not None:
        objects.append(f"<< /Type /Pages /Kids [3 0 R] /Count {pages} {grandparent} >>")
        objects.append(
            f"<< /Type /Pages /Parent 2 0 R /Kids [{kids_array}] /Count {pages} {parent} >>"
        )
    else:
        objects.append(
            f"<< /Type /Pages /Kids [{kids_array}] /Count {pages} {parent} >>"
        )
    objects.append("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    objects.append(content_stream(CONTENT))
    for _ in kids:
        objects.append(
            f"<< /Type /Page /Parent {holder} 0 R /MediaBox {MEDIA_BOX} {page} "
            f"/Resources << /Font << /F1 {font} 0 R >> >> /Contents {content} 0 R >>"
        )
    if outline:
        item = outlines + 1
        objects.append(
            f"<< /Type /Outlines /First {item} 0 R /Last {item} 0 R /Count 1 >>"
        )
        objects.append(
            f"<< /Title (ALPHA) /Parent {outlines} 0 R /Dest [{kids[0]} 0 R /XYZ 40 352 0] >>"
        )
    return build_pdf(objects)


def _layout(page: SegmentedPdfPage) -> Layout:
    words = {}
    for cell in page.word_cells:
        r = cell.rect
        words[cell.text] = tuple(
            round(v, 3)
            for v in (r.r_x0, r.r_y0, r.r_x1, r.r_y1, r.r_x2, r.r_y2, r.r_x3, r.r_y3)
        )
    size = (round(page.dimension.width, 3), round(page.dimension.height, 3))
    return size, words


def _parsed(pdf_bytes: bytes, page_no: int = 1) -> Layout:
    return _layout(parse_page(pdf_bytes, page_no=page_no))


def _rendered(pdf_bytes: bytes) -> tuple[Layout, tuple[int, int]]:
    result = render_page(pdf_bytes, scale=1.0)
    image = result.get_image()
    return _layout(result.get_page()), (image.width, image.height)


@pytest.mark.parametrize("angle", [90, 180, 270, -90])
def test_inherited_rotate_reads_like_the_page_s_own(angle):
    inherited = _parsed(_pdf(parent=f"/Rotate {angle}"))
    own = _parsed(_pdf(page=f"/Rotate {angle}"))

    assert inherited == own
    expected_size = (400.0, 300.0) if angle % 180 else (300.0, 400.0)
    assert inherited[0] == expected_size


def test_inherited_crop_box_reads_like_the_page_s_own():
    inherited = _parsed(_pdf(parent=f"/CropBox {CROP_BOX}"))
    own = _parsed(_pdf(page=f"/CropBox {CROP_BOX}"))

    assert inherited == own
    assert inherited[0] == (240.0, 350.0)


def test_inherited_crop_box_and_rotate_read_like_the_page_s_own():
    inherited = _parsed(_pdf(parent=f"/CropBox {CROP_BOX} /Rotate 90"))
    own = _parsed(_pdf(page=f"/CropBox {CROP_BOX} /Rotate 90"))

    assert inherited == own
    assert inherited[0] == (350.0, 240.0)


def test_attributes_are_inherited_from_the_grandparent():
    inherited = _parsed(_pdf(grandparent=f"/CropBox {CROP_BOX} /Rotate 90"))
    own = _parsed(_pdf(page=f"/CropBox {CROP_BOX} /Rotate 90"))

    assert inherited == own


def test_the_nearest_ancestor_wins():
    inherited = _parsed(_pdf(parent="/Rotate 90", grandparent="/Rotate 180"))
    own = _parsed(_pdf(page="/Rotate 90"))

    assert inherited == own


def test_the_page_s_own_value_wins_over_an_inherited_one():
    overridden = _parsed(
        _pdf(
            page=f"/Rotate 0 /CropBox {MEDIA_BOX}",
            parent=f"/Rotate 90 /CropBox {CROP_BOX}",
        )
    )
    plain = _parsed(_pdf())

    assert overridden == plain


def test_an_inherited_trim_box_is_not_applied():
    pdf_bytes = _pdf(parent="/TrimBox [50 50 250 350]")

    parser = DoclingPdfParser(loglevel="fatal")
    doc = parser.load(BytesIO(pdf_bytes))
    try:
        trim = doc.get_page(1).dimension.trim_bbox
    finally:
        doc.unload()

    assert (trim.l, trim.b, trim.r, trim.t) == (0.0, 0.0, 300.0, 400.0)
    assert _parsed(pdf_bytes) == _parsed(_pdf())


@pytest.mark.parametrize(
    "attributes", [f"/CropBox {CROP_BOX} /Rotate 90", "/Rotate 270"]
)
def test_two_page_documents_read_inherited_attributes(attributes):
    for page_no in (1, 2):
        inherited = _parsed(_pdf(parent=attributes, pages=2), page_no)
        own = _parsed(_pdf(page=attributes, pages=2), page_no)

        assert inherited == own


@pytest.mark.parametrize(
    "attributes, image_size",
    [("/Rotate 90", (400, 300)), (f"/CropBox {CROP_BOX}", (240, 350))],
)
def test_threaded_render_follows_inherited_attributes(attributes, image_size):
    inherited, inherited_image = _rendered(_pdf(parent=attributes))
    own, own_image = _rendered(_pdf(page=attributes))

    assert inherited == own
    assert inherited_image == own_image == image_size


def _first_destination(pdf_bytes: bytes) -> dict:
    parser = DoclingPdfParser(loglevel="fatal")
    doc = parser.load(BytesIO(pdf_bytes))
    try:
        toc = doc.get_table_of_contents()
        assert toc is not None
        destination = toc.children[0].destination
        assert destination is not None
        return destination.model_dump()
    finally:
        doc.unload()


@pytest.mark.parametrize("pages", [1, 2])
def test_outline_destinations_follow_inherited_attributes(pages):
    attributes = f"/CropBox {CROP_BOX} /Rotate 90"
    inherited = _first_destination(_pdf(parent=attributes, pages=pages, outline=True))
    own = _first_destination(_pdf(page=attributes, pages=pages, outline=True))

    assert inherited == own
    assert inherited["page_size"] == {"width": 350.0, "height": 240.0}
