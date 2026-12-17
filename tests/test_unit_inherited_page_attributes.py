#!/usr/bin/env python
"""A page reads /Rotate, /CropBox, /MediaBox and /Resources from the page tree.

These four entries are inheritable (ISO 32000-1, 7.7.3.4 and Table 30): a page
that does not set one takes the value of its nearest ancestor in the page tree.
A page that inherits a value must therefore come out exactly like its twin that
sets the same value on the page itself: the same page size, the same cells, the
same rendered image, outline destination and structure box. /BleedBox, /TrimBox
and /ArtBox are not inheritable and stay page-only.

Where the page tree is read as written, an inherited value used to be missed:
one-page documents in the parsers, every page in PdfEditor, and outline and
structure frames read before any page was decoded. The parsers decode a page of
a longer document from a one-page copy, and qpdf makes that copy by first
moving every inherited value onto the pages of the source document itself. So
once one page of such a document is decoded, the whole document reads right.

Ported from docling-parse (#510) onto docling-pdf's public API: the page size is
`Page.geometry`'s, the editor is `docling_pdf.PdfEditor`, the outline and the
structure tree are `Parser.document_info`'s.
"""

from pathlib import Path

import pytest

import docling_pdf as dp
from docling_pdf import PdfEditor
from tests import editor_reads
from tests.pdf_builder import (
    as_source,
    build_pdf,
    content_stream,
    parse_page,
    render_page,
    stream_object,
    structure_elements,
    structure_tree,
    visible_image_boxes,
)
from tests.rendering_regression import (
    flatten_on_white,
    image_comparison_failed,
    measure_image_pair,
    render_pypdfium_page,
)

MEDIA_BOX = "[0 0 300 400]"
CROP_BOX = "[20 30 260 380]"
CONTENT = (
    "BT /F1 12 Tf 40 340 Td (ALPHA) Tj ET\n"
    "BT /F1 12 Tf 150 200 Td (MIDDLE) Tj ET\n"
    "BT /F1 12 Tf 200 60 Td (OMEGA) Tj ET\n"
)
LAYOUT_BBOX = "[35 335 90 355]"

Layout = tuple[tuple[float, float], dict[str, tuple[float, ...]]]


def _pdf(
    *,
    page: str = "",
    parent: str = "",
    grandparent: str | None = None,
    pages: int = 1,
    media: str = "page",
    fonts: dict[str, str] | None = None,
    outline: bool = False,
    tagged: bool = False,
    content: str = CONTENT,
    shared: str | bytes | None = None,
) -> bytes:
    """`pages` identical pages under one /Pages node.

    `page` goes on every page, `parent` on the /Pages node that holds them, and
    `grandparent`, when given, on a root /Pages node above that one. `media`
    names the level that carries the /MediaBox, and `fonts` maps a level to the
    /BaseFont of the /F1 in that level's /Resources. With `outline`, one
    bookmark points at a position on the first page; with `tagged`, one
    structure element carries a Layout /BBox on the first page. `shared` is
    one more object, which any level refers to by writing SHARED_REF.
    """
    fonts = {"page": "Helvetica"} if fonts is None else fonts
    objects: list[str | bytes | None] = []

    def reserve() -> int:
        objects.append(None)
        return len(objects)

    def add(body: str | bytes) -> int:
        objects.append(body)
        return len(objects)

    catalog = reserve()
    root = reserve()
    holder = reserve() if grandparent is not None else root
    stream = add(content_stream(content))
    entries = {"page": page, "parent": parent, "grandparent": grandparent or ""}
    if shared is not None:
        reference = f"{add(shared)} 0 R"
        entries = {k: v.replace("SHARED_REF", reference) for k, v in entries.items()}
    entries[media] += f" /MediaBox {MEDIA_BOX}"
    for level, base_font in fonts.items():
        font = add(f"<< /Type /Font /Subtype /Type1 /BaseFont /{base_font} >>")
        entries[level] += f" /Resources << /Font << /F1 {font} 0 R >> >>"
    kids = [reserve() for _ in range(pages)]
    kids_array = " ".join(f"{kid} 0 R" for kid in kids)

    catalog_extra = ""
    if outline:
        outlines = reserve()
        item = add(
            f"<< /Title (ALPHA) /Parent {outlines} 0 R /Dest [{kids[0]} 0 R /XYZ 40 352 0] >>"
        )
        objects[outlines - 1] = (
            f"<< /Type /Outlines /First {item} 0 R /Last {item} 0 R /Count 1 >>"
        )
        catalog_extra += f" /Outlines {outlines} 0 R"
    if tagged:
        tree = reserve()
        element = add(
            f"<< /Type /StructElem /S /P /P {tree} 0 R /Pg {kids[0]} 0 R /K [0] "
            f"/A << /O /Layout /BBox {LAYOUT_BBOX} >> >>"
        )
        objects[tree - 1] = f"<< /Type /StructTreeRoot /K [{element} 0 R] >>"
        catalog_extra += f" /MarkInfo << /Marked true >> /StructTreeRoot {tree} 0 R"

    objects[catalog - 1] = f"<< /Type /Catalog /Pages {root} 0 R{catalog_extra} >>"
    if grandparent is not None:
        objects[root - 1] = (
            f"<< /Type /Pages /Kids [{holder} 0 R] /Count {pages} {entries['grandparent']} >>"
        )
        objects[holder - 1] = (
            f"<< /Type /Pages /Parent {root} 0 R /Kids [{kids_array}] "
            f"/Count {pages} {entries['parent']} >>"
        )
    else:
        objects[root - 1] = (
            f"<< /Type /Pages /Kids [{kids_array}] /Count {pages} {entries['parent']} >>"
        )
    for kid in kids:
        objects[kid - 1] = (
            f"<< /Type /Page /Parent {holder} 0 R {entries['page']} "
            f"/Contents {stream} 0 R >>"
        )
    filled = [obj for obj in objects if obj is not None]
    assert len(filled) == len(objects)
    return build_pdf(filled)


def _layout(page: dp.Page) -> Layout:
    words = {}
    for r in page.cells(dp.CellKind.word_cells):
        words[r.text] = tuple(
            round(v, 3)
            for v in (r.r_x0, r.r_y0, r.r_x1, r.r_y1, r.r_x2, r.r_y2, r.r_x3, r.r_y3)
        )
    geometry = page.geometry
    size = (round(geometry.width, 3), round(geometry.height, 3))
    return size, words


def _parsed(pdf_bytes: bytes, page_no: int = 1) -> Layout:
    return _layout(parse_page(pdf_bytes, page_no=page_no))


def _rendered(pdf_bytes: bytes) -> tuple[Layout, tuple[int, int]]:
    result = render_page(pdf_bytes, scale=1.0)
    image = result.get_image()
    return _layout(result.page), (image.width, image.height)


def _edited(pdf_bytes: bytes, page_no: int) -> tuple[tuple[int, int], str]:
    with PdfEditor(source=pdf_bytes) as editor:
        image = editor_reads.rendered_page(editor, page_no, scale=1.0)
        text = editor_reads.text(editor, page_no, layout=True)
    return (image.width, image.height), text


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


@pytest.mark.parametrize("key, value", [("/Rotate", "90"), ("/CropBox", CROP_BOX)])
def test_an_inherited_indirect_value_reads_like_the_page_s_own(key, value):
    inherited = _parsed(_pdf(parent=f"{key} SHARED_REF", shared=value))
    own = _parsed(_pdf(page=f"{key} {value}"))

    assert inherited == own


def test_a_null_page_value_falls_back_to_the_inherited_one():
    inherited = _parsed(_pdf(page="/Rotate null", parent="/Rotate 90"))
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

    trim = parse_page(pdf_bytes).geometry.trim

    assert (trim.x0, trim.y0, trim.x1, trim.y1) == (0.0, 0.0, 300.0, 400.0)
    assert _parsed(pdf_bytes) == _parsed(_pdf())


@pytest.mark.parametrize(
    "attributes", [f"/CropBox {CROP_BOX} /Rotate 90", "/Rotate 270"]
)
def test_two_page_documents_read_inherited_attributes(attributes):
    for page_no in (1, 2):
        inherited = _parsed(_pdf(parent=attributes, pages=2), page_no)
        own = _parsed(_pdf(page=attributes, pages=2), page_no)

        assert inherited == own


@pytest.mark.parametrize("pages", [1, 2])
@pytest.mark.parametrize("level", ["parent", "grandparent"])
def test_an_inherited_media_box_reads_like_the_page_s_own(level, pages):
    for page_no in range(1, pages + 1):
        inherited = _parsed(_pdf(grandparent="", media=level, pages=pages), page_no)
        own = _parsed(_pdf(grandparent="", pages=pages), page_no)

        assert inherited == own
        assert inherited[0] == (300.0, 400.0)


@pytest.mark.parametrize("level", ["parent", "grandparent"])
def test_inherited_resources_read_like_the_page_s_own(level):
    inherited = _parsed(_pdf(grandparent="", fonts={level: "Helvetica"}))
    own = _parsed(_pdf(grandparent=""))

    assert inherited == own
    assert set(inherited[1]) == {"ALPHA", "MIDDLE", "OMEGA"}


def test_the_page_s_own_resources_win_over_inherited_ones():
    overridden = _parsed(_pdf(fonts={"page": "Helvetica", "parent": "Courier"}))
    plain = _parsed(_pdf())

    assert overridden == plain


def test_the_nearest_ancestor_s_resources_win():
    inherited = _parsed(
        _pdf(grandparent="", fonts={"parent": "Helvetica", "grandparent": "Courier"})
    )
    own = _parsed(_pdf(grandparent=""))

    assert inherited == own


def _image_counts(pdf_bytes: bytes) -> tuple[int, int]:
    import pypdfium2 as pdfium
    import pypdfium2.raw as pdfium_raw

    page = parse_page(pdf_bytes, page_no=1)
    pdfium_page = pdfium.PdfDocument(pdf_bytes)[0]
    pdfium_images = [
        obj
        for obj in pdfium_page.get_objects()
        if obj.type == pdfium_raw.FPDF_PAGEOBJ_IMAGE
    ]
    return len(visible_image_boxes(page)), len(pdfium_images)


def test_an_ancestor_above_the_parent_adds_no_image_to_a_page_with_resources():
    image = stream_object(
        "/Type /XObject /Subtype /Image /Width 2 /Height 2 "
        "/ColorSpace /DeviceGray /BitsPerComponent 8",
        bytes(4),
    )
    content = CONTENT + "q 50 0 0 50 120 120 cm /Im1 Do Q\n"
    xobjects = "/Resources << /XObject << /Im1 SHARED_REF >> >>"
    on_the_page = _pdf(page=xobjects, fonts={}, content=content, shared=image)
    above_the_parent = _pdf(grandparent=xobjects, content=content, shared=image)

    assert _image_counts(on_the_page) == (1, 1)
    assert _image_counts(above_the_parent) == (0, 0)


def test_an_ancestor_above_the_parent_adds_no_font_to_a_page_with_resources():
    content = CONTENT + "BT /F2 12 Tf 40 100 Td (TWO) Tj ET\n"
    courier = "<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>"
    inherited = _parsed(
        _pdf(
            grandparent="/Resources << /Font << /F2 SHARED_REF >> >>",
            content=content,
            shared=courier,
        )
    )
    without = _parsed(_pdf(grandparent="", content=content))

    assert inherited == without


def test_two_page_documents_read_inherited_resources():
    for page_no in (1, 2):
        inherited = _parsed(
            _pdf(grandparent="", fonts={"grandparent": "Helvetica"}, pages=2), page_no
        )
        own = _parsed(_pdf(grandparent="", pages=2), page_no)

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


def test_render_of_an_inherited_page_matches_pypdfium(tmp_path: Path):
    pdf_bytes = _pdf(parent=f"/CropBox {CROP_BOX} /Rotate 90")
    path = tmp_path / "inherited.pdf"
    path.write_bytes(pdf_bytes)

    actual = flatten_on_white(render_page(pdf_bytes, scale=2.0).get_image())
    expected = flatten_on_white(render_pypdfium_page(path, 1, scale=2.0))
    comparison = measure_image_pair("inherited.pdf", 1, actual, expected)

    assert not image_comparison_failed(comparison), comparison


@pytest.mark.parametrize("pages", [1, 2])
@pytest.mark.parametrize(
    "attributes, image_size",
    [("/Rotate 90", (400, 300)), (f"/CropBox {CROP_BOX}", (240, 350))],
)
def test_editor_follows_inherited_attributes(attributes, image_size, pages):
    for page_no in range(1, pages + 1):
        inherited = _edited(_pdf(parent=attributes, pages=pages), page_no)
        own = _edited(_pdf(page=attributes, pages=pages), page_no)

        assert inherited == own
        assert inherited[0] == image_size


@pytest.mark.parametrize("pages", [1, 2])
def test_editor_reads_inherited_resources(pages):
    for page_no in range(1, pages + 1):
        inherited = _edited(
            _pdf(grandparent="", fonts={"grandparent": "Helvetica"}, pages=pages),
            page_no,
        )
        own = _edited(_pdf(grandparent="", pages=pages), page_no)

        assert inherited == own
        assert "ALPHA" in inherited[1]


def _first_destination(pdf_bytes: bytes) -> dict:
    parser = dp.Parser(threads=1)
    with parser.document_info(parser.load(as_source(pdf_bytes))) as info:
        item = info.outline()[0]
        assert item.has_page
        return {
            "page": item.page,
            "kind": item.kind,
            "point": (item.x, item.y) if item.has_point else None,
            "page_size": {"width": item.page_width, "height": item.page_height},
        }


@pytest.mark.parametrize("pages", [1, 2])
def test_outline_destinations_follow_inherited_attributes(pages):
    attributes = f"/CropBox {CROP_BOX} /Rotate 90"
    inherited = _first_destination(_pdf(parent=attributes, pages=pages, outline=True))
    own = _first_destination(_pdf(page=attributes, pages=pages, outline=True))

    assert inherited == own
    assert inherited["page_size"] == {"width": 350.0, "height": 240.0}


def _structure_bbox(pdf_bytes: bytes) -> tuple[float, float, float, float]:
    structure = structure_tree(pdf_bytes)
    assert structure is not None
    (element,) = [e for e in structure_elements(structure) if e["type"] == "/P"]
    bbox = element.get("bbox")
    assert bbox is not None
    return (bbox["l"], bbox["b"], bbox["r"], bbox["t"])


@pytest.mark.parametrize("pages", [1, 2])
def test_structure_boxes_follow_inherited_attributes(pages):
    attributes = f"/CropBox {CROP_BOX} /Rotate 90"
    inherited = _structure_bbox(_pdf(parent=attributes, pages=pages, tagged=True))
    own = _structure_bbox(_pdf(page=attributes, pages=pages, tagged=True))

    assert inherited == own
