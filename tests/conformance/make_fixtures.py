#!/usr/bin/env python
"""Writes the conformance inputs (slice.pdf, pages.pdf, damaged_page.pdf,
encrypted.pdf, password_aes256.pdf, password_rc4.pdf, password_raw.pdf, content.pdf, images.pdf, jpx.pdf, docinfo.pdf, docinfo_damaged.pdf, editor.pdf, destinations.pdf,
image_name.pdf, rotated.pdf, form_self.pdf, form_cycle.pdf, form_deep.pdf,
form_appearance_deep.pdf, form_smask_deep.pdf, inverted_rect.pdf, offset_crop.pdf, annotations.pdf, decoded.pdf,
shape_lines.pdf, fractional.pdf, pattern_image.pdf, pattern_nested.pdf, visibility.pdf, not_a_pdf.bin).

Run from the repository root: `uv run python tests/conformance/make_fixtures.py`.
The files are not in git: they live in the conformance/ folder of the regression
dataset with the row tables (slice.tsv, docinfo.tsv, editor.tsv, editor4f.tsv and
their *_output.tsv), and cmake/conformance_fixtures.cmake fetches them. Rerun this
only to change a file, then update the rows that read it; review and publish as in
"Change a conformance fixture" in docs/development/maintainers.md.
password_aes256.pdf and password_raw.pdf come out different on every run (random
AES-256 salts): publish them only when their generator changes.
"""

from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))

from tests.pdf_builder import build_pdf, content_stream, stream_object  # noqa: E402

FONT = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"

# The form guard's cap (stream.h form_level::max_depth, Q104): the deep fixtures nest FORM_CAP forms on page 1
# and one more on page 2.
FORM_CAP = 8

# Page 1: text, a filled black rectangle, a stroked line. Page 2: /Rotate 90, one word.
PAGE_1 = (
    "BT /F1 12 Tf 72 700 Td (Hello world) Tj ET\n"
    "0 0 0 rg 100 500 200 100 re f\n"
    "0 0 0 RG 2 w 100 400 m 400 400 l S\n"
)
PAGE_2 = "BT /F1 12 Tf 72 700 Td (Rotated) Tj ET\n"


def slice_pdf() -> bytes:
    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R >> >>"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [4 0 R 6 0 R] /Count 2 >>",
            FONT,
            page + " /Contents 5 0 R >>",
            content_stream(PAGE_1),
            page + " /Rotate 90 /Contents 7 0 R >>",
            content_stream(PAGE_2),
        ]
    )


def pages_pdf(count: int = 5) -> bytes:
    """`count` pages with one word each, P1 ... Pn (object 4 + i is page i, its content follows)."""
    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /Font << /F1 3 0 R >> >>"
    kids = " ".join(f"{4 + 2 * i} 0 R" for i in range(count))
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        f"<< /Type /Pages /Kids [{kids}] /Count {count} >>",
        FONT,
    ]
    for i in range(count):
        objects.append(page + f" /Contents {5 + 2 * i} 0 R >>")
        objects.append(content_stream(f"BT /F1 12 Tf 20 100 Td (P{i + 1}) Tj ET"))
    return build_pdf(objects)


def damaged_page_pdf() -> bytes:
    """Two pages; the file ends inside object 7, page 2's content stream (a page error,
    the construction of tests/test_unit_damaged_pages.py, docling-parse#374)."""
    pdf = pages_pdf(2)
    return pdf[: pdf.index(b"7 0 obj") + 5]


def form_pdf(draws: list[int | None], page_1_form: int | None = None) -> bytes:
    """Two pages and len(draws) form XObjects (5c part 1, the form guard): form i draws form
    draws[i], or shows the word Deep for None. Page 2 draws form 0; page 1 draws form
    page_1_form, or shows the word P1."""
    first = 8  # the object number of form 0

    def xobject(i: int) -> str:
        return f"/XObject << /Fm0 {first + i} 0 R >>"

    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /Font << /F1 3 0 R >>"
    word = "BT /F1 12 Tf 20 100 Td ({}) Tj ET"
    page_1 = (
        ("/Fm0 Do", xobject(page_1_form))
        if page_1_form is not None
        else (word.format("P1"), "")
    )
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [4 0 R 6 0 R] /Count 2 >>",
        FONT,
        f"{page} {page_1[1]} >> /Contents 5 0 R >>",
        content_stream(page_1[0]),
        f"{page} {xobject(0)} >> /Contents 7 0 R >>",
        content_stream("/Fm0 Do"),
    ]
    for target in draws:
        resources, body = (
            ("/Font << /F1 3 0 R >>", word.format("Deep"))
            if target is None
            else (xobject(target), "/Fm0 Do")
        )
        objects.append(
            stream_object(
                f"/Type /XObject /Subtype /Form /BBox [0 0 200 200] /Resources << {resources} >>",
                body.encode("latin-1"),
            )
        )
    return build_pdf(objects)


def form_entry_pdf(via: str) -> bytes:
    """Two pages, each drawing a chain of nested forms from another entry than `Do` (5c part 1 fix-up,
    L214 (1)): via "appearance" the chain's root is a /Square annotation's /AP /N, via "smask" it is the
    /G group of the soft mask the page paints with. Page 1's chain has FORM_CAP forms (the cap, root
    included), page 2's one more. Objects 3 and 4 are the pages, 5..8 their contents and annotations, the
    forms follow.
    The appearance root resolves /F through the page's /XObject (page.h passes page_xobjects), so the
    page carries it too."""
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 >>",
    ]
    per_page: list[str | bytes] = []
    forms: list[str | bytes] = []
    for page_index, n in enumerate((FORM_CAP, FORM_CAP + 1)):
        root = 9 + len(forms)
        content, annot = 5 + 2 * page_index, 6 + 2 * page_index
        page = f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents {content} 0 R"
        if via == "appearance":
            objects.append(
                f"{page} /Resources << /XObject << /F {root + 1} 0 R >> >> /Annots [{annot} 0 R] >>"
            )
            per_page.append(content_stream(""))
        else:
            objects.append(
                f"{page} /Resources << /ExtGState << /G << /Type /ExtGState /SMask << /Type /Mask"
                f" /S /Luminosity /G {root} 0 R >> >> >> >> >>"
            )
            per_page.append(content_stream("/G gs 0 0 0 rg 10 10 100 100 re f"))
        per_page.append(
            f"<< /Type /Annot /Subtype /Square /Rect [10 10 110 110] /AP << /N {root} 0 R >> >>"
        )
        for i in range(n):
            last = i + 1 == n
            group = (
                " /Group << /S /Transparency /CS /DeviceGray >>"
                if via == "smask" and i == 0
                else ""
            )
            resources = (
                ""
                if last
                else f" /Resources << /XObject << /F {root + i + 1} 0 R >> >>"
            )
            body = b"0 0 0 rg 0 0 10 10 re f" if last else b"/F Do"
            forms.append(
                stream_object(
                    f"/Type /XObject /Subtype /Form /BBox [0 0 100 100]{group}{resources}",
                    body,
                )
            )
    return build_pdf([*objects, *per_page, *forms])


def inverted_rect_pdf() -> bytes:
    """One page (/Rotate 0) with a link and a widget whose /Rect store their corners reversed (5c part 1
    fix-up, L211, L212): the reported boxes are ordered, x0 <= x1 and y0 <= y1."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R /Annots [5 0 R 6 0 R] >>",
            content_stream("BT ET"),
            "<< /Type /Annot /Subtype /Link /Rect [200 520 72 500] /A << /S /URI /URI (https://example.com/a) >> >>",
            "<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /V (Value) /Rect [272 420 72 400] >>",
        ]
    )


def encrypted_pdf() -> bytes:
    """One page, user password "secret" (RC4, so pypdf needs no crypto package)."""
    return pypdf_encrypted("secret", "RC4-128", owner_password="owner")


def pypdf_encrypted(
    user_password: str | bytes, algorithm: str, owner_password: str | None = None
) -> bytes:
    """One page encrypted by pypdf, the external writer (AES needs the `cryptography` package, dev only)."""
    from io import BytesIO

    from pypdf import PdfReader, PdfWriter  # dev only

    writer = PdfWriter(clone_from=PdfReader(BytesIO(pages_pdf(1))))
    writer.encrypt(
        user_password=user_password,  # type: ignore[arg-type]  # pypdf takes bytes, writes them unprepared
        owner_password=owner_password,
        algorithm=algorithm,
    )
    out = BytesIO()
    writer.write(out)
    return out.getvalue()


# content.pdf page 1 (4b.1): an en dash (WinAnsi 0x96), text under a clip, a tagged span and an
# artifact, one image placed twice (partly clipped, clipped away), a stroked and filled
# rectangle with a full graphics state, a link and a text widget with an appearance.
CONTENT_1 = (
    "BT /F1 12 Tf 72 720 Td (Range 1\\2262) Tj ET\n"
    "q 72 680 30 20 re W n BT /F1 12 Tf 72 685 Td (Clipped) Tj ET Q\n"
    "/P << /MCID 0 >> BDC BT /F1 12 Tf 72 650 Td (Tagged) Tj ET EMC\n"
    "/Artifact << /Type /Pagination /Subtype /Footer >> BDC BT /F1 10 Tf 72 40 Td (Footer) Tj ET EMC\n"
    "q 300 600 50 50 re W n 40 0 0 40 320 620 cm /Im1 Do Q\n"
    "q 0 0 10 10 re W n 40 0 0 40 320 300 cm /Im1 Do Q\n"
    "q 1 0.2 0 RG 0 0.6 1 rg 3 w 1 J 2 j 5 M [4 2] 1 d 2 i 300 100 100 50 re B Q\n"
)


# Page 3 (4b.2's decode options): a word drawn twice over itself, a word under /ActualText, and
# a glyph without a Unicode mapping (/F2 maps code 65 to the glyph-index name /g123).
CONTENT_3 = (
    "BT /F1 12 Tf 72 700 Td (Twice) Tj ET\n"
    "BT /F1 12 Tf 72 700 Td (Twice) Tj ET\n"
    "/Span << /ActualText (Replaced) >> BDC BT /F1 12 Tf 72 650 Td (Actual) Tj ET EMC\n"
    "BT /F2 12 Tf 72 600 Td (A) Tj ET\n"
)


def content_pdf() -> bytes:
    """Page 1: CONTENT_1. Page 2: one word, five distinct page boxes and /UserUnit 2.
    Page 3: CONTENT_3."""
    font = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [4 0 R 11 0 R 14 0 R] /Count 3 >>",
            font,
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792]"
            " /Resources << /Font << /F1 3 0 R >> /XObject << /Im1 6 0 R >> >>"
            " /Contents 5 0 R /Annots [7 0 R 8 0 R] >>",
            content_stream(CONTENT_1),
            stream_object(
                "/Type /XObject /Subtype /Image /Width 3 /Height 2 /ColorSpace /DeviceGray"
                " /BitsPerComponent 8",
                b"\x00\xff\x00\xff\x00\xff",
            ),
            "<< /Type /Annot /Subtype /Link /Rect [72 500 200 520]"
            " /A << /S /URI /URI (https://example.com/a) >> >>",
            "<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /TU (Your name) /V (Value)"
            " /Ff 4096 /Rect [72 400 272 420] /AP << /N 9 0 R >> >>",
            stream_object(
                "/Type /XObject /Subtype /Form /BBox [0 0 200 20] /Resources << /Font << /F1 3 0 R >> >>",
                b"BT /F1 10 Tf 2 5 Td (Value) Tj ET",
            ),
            content_stream("BT /F1 12 Tf 72 700 Td (Boxes) Tj ET"),
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /CropBox [10 20 600 780]"
            " /BleedBox [5 10 605 785] /TrimBox [15 25 595 775] /ArtBox [20 30 590 770]"
            " /UserUnit 2 /Resources << /Font << /F1 3 0 R >> >> /Contents 10 0 R >>",
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica"
            " /Encoding << /Type /Encoding /Differences [65 /g123] >> >>",
            content_stream(CONTENT_3),
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792]"
            " /Resources << /Font << /F1 3 0 R /F2 12 0 R >> >> /Contents 13 0 R >>",
        ]
    )


def rotated_pdf() -> bytes:
    """content.pdf page 1 (CONTENT_1: text, an image, a link, a widget) three times, at /Rotate 90, 180 and
    270 (5c part 1, the axis box)."""
    font = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [7 0 R 10 0 R 13 0 R] /Count 3 >>",
        font,
        content_stream(CONTENT_1),
        stream_object(
            "/Type /XObject /Subtype /Image /Width 3 /Height 2 /ColorSpace /DeviceGray /BitsPerComponent 8",
            b"\x00\xff\x00\xff\x00\xff",
        ),
        stream_object(
            "/Type /XObject /Subtype /Form /BBox [0 0 200 20] /Resources << /Font << /F1 3 0 R >> >>",
            b"BT /F1 10 Tf 2 5 Td (Value) Tj ET",
        ),
    ]
    for rotate in (90, 180, 270):
        page = len(objects) + 1
        objects += [
            f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Rotate {rotate}"
            " /Resources << /Font << /F1 3 0 R >> /XObject << /Im1 5 0 R >> >>"
            f" /Contents 4 0 R /Annots [{page + 1} 0 R {page + 2} 0 R] >>",
            "<< /Type /Annot /Subtype /Link /Rect [72 500 200 520]"
            " /A << /S /URI /URI (https://example.com/a) >> >>",
            f"<< /Type /Annot /Subtype /Widget /FT /Tx /T (name{rotate}) /V (Value)"
            " /Rect [72 400 272 420] /AP << /N 6 0 R >> >>",
        ]
    return build_pdf(objects)


def jpx_pdf() -> bytes:
    """5c part 3 (L236): images.pdf page 1 with the noise as lossless /JPXDecode, so a render at a scale on
    every route (lazy, eager at that scale, eager at another) draws the samples OpenJPEG reduces for it."""
    import io
    import random

    from PIL import Image  # dev only

    jpx = io.BytesIO()
    noise = random.Random(0).randbytes(256 * 256)
    Image.frombytes("L", (256, 256), noise).save(jpx, format="JPEG2000", no_jp2=True)
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /XObject << /Im1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream("q 32 0 0 32 84 84 cm /Im1 Do Q\n"),
            stream_object(
                "/Type /XObject /Subtype /Image /Width 256 /Height 256"
                " /ColorSpace /DeviceGray /BitsPerComponent 8 /Filter /JPXDecode",
                jpx.getvalue(),
            ),
        ]
    )


def noise_jpeg() -> bytes:
    """256x256 grey noise as a JPEG (images.pdf page 1's image)."""
    import io
    import random

    from PIL import Image  # dev only

    jpeg = io.BytesIO()
    Image.frombytes("L", (256, 256), random.Random(0).randbytes(256 * 256)).save(
        jpeg, format="JPEG", quality=75
    )
    return jpeg.getvalue()


NOISE_IMAGE = (
    "/Type /XObject /Subtype /Image /Width 256 /Height 256 /ColorSpace /DeviceGray /BitsPerComponent 8"
    " /Filter /DCTDecode"
)


def images_pdf() -> bytes:
    """Page 1 (4c.1, the reduced-resolution contract): 256x256 grey noise as /DCTDecode drawn into
    32x32 points of a 200x200 page, so scale 1 decodes it at 1/8 and scale 2 at 1/4 (as
    tests/test_unit_rerender_reduced_bitmaps.py). Page 2 (4c.2, the encoded-image formats): a
    /FlateDecode RGB image (handed on re-encoded as JPEG), a /RunLengthDecode CMYK image (the
    defiltered samples), a /CCITTFaxDecode image mask (the codec bytes: eight all-white G4 rows,
    then EOFB) and an unfiltered /Indexed image (a colour space the enums call OTHER)."""
    import zlib

    cmyk = bytes(range(0, 256, 16))  # 2x2 samples of 4 bytes
    image = "/Type /XObject /Subtype /Image"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R 6 0 R] /Count 2 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /XObject << /Im1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream("q 32 0 0 32 84 84 cm /Im1 Do Q\n"),
            stream_object(NOISE_IMAGE, noise_jpeg()),
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /XObject << /Im2 8 0 R /Im3 9 0 R /Im4 10 0 R /Im5 11 0 R >> >>"
            " /Contents 7 0 R >>",
            content_stream(
                "q 40 0 0 20 20 20 cm /Im2 Do Q\n"
                "q 20 0 0 20 100 20 cm /Im3 Do Q\n"
                "q 20 0 0 20 20 100 cm /Im4 Do Q\n"
                "q 20 0 0 20 100 100 cm /Im5 Do Q\n"
            ),
            stream_object(
                f"{image} /Width 4 /Height 2 /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode",
                zlib.compress(bytes(range(0, 240, 10))),
            ),
            stream_object(
                f"{image} /Width 2 /Height 2 /ColorSpace /DeviceCMYK /BitsPerComponent 8"
                " /Filter /RunLengthDecode",
                bytes([len(cmyk) - 1]) + cmyk + b"\x80",
            ),
            stream_object(
                f"{image} /Width 8 /Height 8 /ImageMask true /BitsPerComponent 1"
                " /Filter /CCITTFaxDecode /DecodeParms << /K -1 /Columns 8 /Rows 8 >>",
                b"\xff\x00\x10\x01",
            ),
            stream_object(
                f"{image} /Width 2 /Height 2 /ColorSpace [/Indexed /DeviceRGB 1 <ff000000ff00>]"
                " /BitsPerComponent 8",
                b"\x00\x01\x01\x00",
            ),
        ]
    )


def decoded_pdf() -> bytes:
    """5c part 2 (L195 (5), Q71): the decoded-image cases images.pdf lacks. One page: a 2x1 /DeviceRGB image
    (red, green) with a 2x1 /SMask (255, 0), so the alpha is the mask; a 2x1 16-bit /DeviceGray image (black,
    white; refused, B95); a 1x1 /Lab image (refused)."""
    image = "/Type /XObject /Subtype /Image"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /XObject << /Im1 5 0 R /Im2 7 0 R /Im3 8 0 R >> >> /Contents 4 0 R >>",
            content_stream(
                "q 40 0 0 20 20 20 cm /Im1 Do Q\n"
                "q 40 0 0 20 100 20 cm /Im2 Do Q\n"
                "q 20 0 0 20 20 100 cm /Im3 Do Q\n"
            ),
            stream_object(
                f"{image} /Width 2 /Height 1 /ColorSpace /DeviceRGB /BitsPerComponent 8 /SMask 6 0 R",
                b"\xff\x00\x00\x00\xff\x00",
            ),
            stream_object(
                f"{image} /Width 2 /Height 1 /ColorSpace /DeviceGray /BitsPerComponent 8",
                b"\xff\x00",
            ),
            stream_object(
                f"{image} /Width 2 /Height 1 /ColorSpace /DeviceGray /BitsPerComponent 16",
                b"\x00\x00\xff\xff",
            ),
            stream_object(
                f"{image} /Width 1 /Height 1 /ColorSpace [/Lab << /WhitePoint [0.9505 1 1.089] >>]"
                " /BitsPerComponent 8",
                b"\x80\x80\x80",
            ),
        ]
    )


# docinfo.pdf (4d.1): an XMP packet with line breaks and runs of spaces (the raw bytes differ
# from the legacy normalized text).
XMP = (
    '<?xpacket begin="" id="W5M0MpCehiHzreSzNTczkc9d"?>\n'
    '<x:xmpmeta xmlns:x="adobe:ns:meta/">\n'
    '  <rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#">\n'
    '    <rdf:Description rdf:about="" xmlns:dc="http://purl.org/dc/elements/1.1/">\n'
    "      <dc:title>Two  spaces</dc:title>\n"
    "    </rdf:Description>\n"
    "  </rdf:RDF>\n"
    "</x:xmpmeta>\n"
    '<?xpacket end="r"?>'
)


def docinfo_pdf() -> bytes:
    """Two pages (page 2 /Rotate 90) with /Lang, XMP, /MarkInfo and a one-element structure tree,
    and an outline: an /XYZ item on the rotated page with a /Fit child, a URI item, a closed item
    whose child is a named GoTo (the /Names /Dests tree), an integer page index with null
    arguments, a name resolved through the catalog's /Dests, and a page index past the end.
    4d.2: an /Info dictionary (a UTF-16 value, a non-string entry), page labels (roman, then
    decimal with a prefix), page layout and mode, viewer preferences, a GoTo open action on the
    rotated page, two more named destinations (an integer page in the tree, a << /D >> entry in
    /Dests), one attachment and one document-level script."""
    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R >> >>"
    pdf = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /Outlines 9 0 R /Lang (en-US) /Metadata 8 0 R"
            " /MarkInfo << /Marked true >> /StructTreeRoot 17 0 R"
            " /Names << /Dests 20 0 R /EmbeddedFiles 23 0 R /JavaScript 26 0 R >> /Dests 21 0 R"
            " /PageLabels << /Nums [0 << /S /r >> 1 << /S /D /P (p-) >>] >>"
            " /PageLayout /TwoColumnLeft /PageMode /UseOutlines"
            " /ViewerPreferences << /HideToolbar true /Direction /R2L >>"
            " /OpenAction << /S /GoTo /D [6 0 R /XYZ 10 300 null] >> >>",
            "<< /Type /Pages /Kids [4 0 R 6 0 R] /Count 2 >>",
            FONT,
            page + " /Contents 5 0 R /StructParents 0 >>",
            content_stream(
                "/P << /MCID 0 >> BDC BT /F1 12 Tf 72 700 Td (Document info) Tj ET EMC\n"
            ),
            page + " /Rotate 90 /Contents 7 0 R >>",
            content_stream(PAGE_2),
            stream_object("/Type /Metadata /Subtype /XML", XMP.encode("latin-1")),
            "<< /Type /Outlines /First 10 0 R /Last 22 0 R /Count 7 >>",
            "<< /Title (Rotated) /Parent 9 0 R /Next 12 0 R /First 11 0 R /Last 11 0 R /Count 1"
            " /Dest [6 0 R /XYZ 100 500 0] >>",
            "<< /Title (Fit child) /Parent 10 0 R /Dest [4 0 R /Fit] >>",
            "<< /Title (Link) /Parent 9 0 R /Prev 10 0 R /Next 13 0 R"
            " /A << /S /URI /URI (https://example.com/docinfo) >> >>",
            "<< /Title (Closed) /Parent 9 0 R /Prev 12 0 R /Next 15 0 R /First 14 0 R /Last 14 0 R /Count -1 >>",
            "<< /Title (Named) /Parent 13 0 R /A << /S /GoTo /D (chapter) >> >>",
            "<< /Title (Index) /Parent 9 0 R /Prev 13 0 R /Next 16 0 R /Dest [1 /XYZ null 700 null] >>",
            "<< /Title (Legacy) /Parent 9 0 R /Prev 15 0 R /Next 22 0 R /Dest /legacy >>",
            "<< /Type /StructTreeRoot /K 18 0 R /ParentTree 19 0 R >>",
            "<< /Type /StructElem /S /P /P 17 0 R /Pg 4 0 R /K 0 >>",
            "<< /Nums [0 [18 0 R]] >>",
            "<< /Names [(chapter) [4 0 R /FitH 600] (index) [1 /Fit]] >>",
            "<< /legacy [4 0 R /FitR 10 20 30 40] /wrapped << /D [6 0 R /FitH 400] >> >>",
            "<< /Title (Missing) /Parent 9 0 R /Prev 16 0 R /Dest [9 /FitH 100] >>",
            "<< /Names [(notes.txt) 24 0 R] >>",
            "<< /Type /Filespec /F (notes.txt) /UF (notes.txt) /Desc (Some notes) /EF << /F 25 0 R >> >>",
            stream_object(
                "/Type /EmbeddedFile /Subtype /text#2Fplain"
                " /Params << /Size 11 /CreationDate (D:20260101120000Z) /ModDate (D:20260102120000Z) >>",
                b"hello notes",
            ),
            "<< /Names [(init) 27 0 R] >>",
            "<< /S /JavaScript /JS (var x = 1;) >>",
            "<< /Title (Document info) /Author <FEFF00C40073> /Trapped /False >>",
        ]
    )
    # build_pdf writes no /Info
    return pdf.replace(b"/Root 1 0 R >>", b"/Root 1 0 R /Info 28 0 R >>")


def docinfo_damaged_pdf() -> bytes:
    """One page whose /Metadata stream says /FlateDecode but holds no deflate data: the
    document-info reader throws, so document_info fails (L97)."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /Metadata 4 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>",
            stream_object(
                "/Type /Metadata /Subtype /XML /Filter /FlateDecode", b"garbage"
            ),
        ]
    )


def editor_pdf() -> bytes:
    """4e.2b: two pages (E1, E2, 200 x 200) with an AcroForm: a text field "name" whose two widgets are on
    pages 1 and 2, a checkbox "agree" (field and widget in one) on page 1; on page 2 a link to page 1 and a
    link whose destination page is an integer (L114: the 0-based page index, page 1)."""
    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /Font << /F1 3 0 R >> >>"
    widget = "<< /Type /Annot /Subtype /Widget /Parent 8 0 R /Rect [20 100 120 120]"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [8 0 R 11 0 R] /DA (/Helv 0 Tf 0 g)"
            " /DR << /Font << /Helv 3 0 R >> >> >> >>",
            "<< /Type /Pages /Kids [4 0 R 5 0 R] /Count 2 >>",
            FONT,
            page + " /Contents 6 0 R /Annots [9 0 R 11 0 R] >>",
            page + " /Contents 7 0 R /Annots [10 0 R 12 0 R 13 0 R] >>",
            content_stream("BT /F1 12 Tf 20 170 Td (E1) Tj ET"),
            content_stream("BT /F1 12 Tf 20 170 Td (E2) Tj ET"),
            "<< /FT /Tx /T (name) /V (Value) /DA (/Helv 10 Tf 0 g) /Kids [9 0 R 10 0 R] >>",
            widget + " /P 4 0 R >>",
            widget + " /P 5 0 R >>",
            "<< /Type /Annot /Subtype /Widget /FT /Btn /T (agree) /V /Off /AS /Off /P 4 0 R"
            " /Rect [20 60 40 80] /AP << /N << /Yes 14 0 R /Off 15 0 R >> >> >>",
            "<< /Type /Annot /Subtype /Link /Rect [20 20 80 40] /Dest [4 0 R /Fit] >>",
            "<< /Type /Annot /Subtype /Link /Rect [100 20 180 40] /Dest [0 /Fit] >>",
            stream_object(
                "/Type /XObject /Subtype /Form /BBox [0 0 20 20]", b"0 0 20 20 re f"
            ),
            stream_object("/Type /XObject /Subtype /Form /BBox [0 0 20 20]", b""),
        ]
    )


def destinations_pdf() -> bytes:
    """4f.2 (L114): three pages (D1, D2, D3) whose destinations name the page by a bare integer, the 0-based
    page index: an /OpenAction [2 /Fit]; outline items [1 /XYZ null 700 null], a GoTo [2 /FitH 100] and
    [-1 /Fit]; a named destination "n0" [0 /FitH 600] in the /Names /Dests tree and "past" [3 /Fit] in the
    catalog's /Dests; on page 1 links to [1 /Fit], a GoTo [2 /FitH 100] and [3 /Fit] (past the last page)."""
    page = "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /Font << /F1 3 0 R >> >>"
    link = "<< /Type /Annot /Subtype /Link /Rect [20 20 80 40]"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /Outlines 10 0 R /OpenAction [2 /Fit]"
            " /Names << /Dests << /Names [(n0) [0 /FitH 600]] >> >> /Dests << /past [3 /Fit] >> >>",
            "<< /Type /Pages /Kids [4 0 R 5 0 R 6 0 R] /Count 3 >>",
            FONT,
            page + " /Contents 7 0 R /Annots [14 0 R 15 0 R 16 0 R] >>",
            page + " /Contents 8 0 R >>",
            page + " /Contents 9 0 R >>",
            content_stream("BT /F1 12 Tf 20 170 Td (D1) Tj ET"),
            content_stream("BT /F1 12 Tf 20 170 Td (D2) Tj ET"),
            content_stream("BT /F1 12 Tf 20 170 Td (D3) Tj ET"),
            "<< /Type /Outlines /First 11 0 R /Last 13 0 R /Count 3 >>",
            "<< /Title (Index) /Parent 10 0 R /Next 12 0 R /Dest [1 /XYZ null 700 null] >>",
            "<< /Title (Action) /Parent 10 0 R /Prev 11 0 R /Next 13 0 R /A << /S /GoTo /D [2 /FitH 100] >> >>",
            "<< /Title (Negative) /Parent 10 0 R /Prev 12 0 R /Dest [-1 /Fit] >>",
            link + " /Dest [1 /Fit] >>",
            link + " /A << /S /GoTo /D [2 /FitH 100] >> >>",
            link + " /Dest [3 /Fit] >>",
        ]
    )


def image_name_pdf() -> bytes:
    """4f.5 fix-up F2: one page drawing one 1x1 grey image under the resource name /Im#FF, a byte that is not
    UTF-8 (the encoded image's name is fixed into valid UTF-8: "/Im\ufffd")."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100]"
            " /Resources << /XObject << /Im#FF 5 0 R >> >> /Contents 4 0 R >>",
            content_stream("q 50 0 0 50 25 25 cm /Im#FF Do Q\n"),
            stream_object(
                "/Type /XObject /Subtype /Image /Width 1 /Height 1 /ColorSpace /DeviceGray /BitsPerComponent 8",
                b"\x80",
            ),
        ]
    )


def offset_crop_pdf() -> bytes:
    """5c part 2 (L197, L202, B97): four pages, crop box 50 60 550 700 in a 612 x 792 media box, /Rotate 0,
    90, 180 and 270; on the 90 page a URI link at user 100 300 200 320, and an outline item, a named
    destination and the open action at user (100, 500) there."""
    page = (
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /CropBox [50 60 550 700]"
        " /Resources << /Font << /F1 3 0 R >> >> /Contents 4 0 R"
    )
    dest = "[6 0 R /XYZ 100 500 0]"
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R /Outlines 9 0 R"
            f" /Names << /Dests << /Names [(offset) {dest}] >> >> /OpenAction << /S /GoTo /D {dest} >> >>",
            "<< /Type /Pages /Kids [5 0 R 6 0 R 7 0 R 8 0 R] /Count 4 >>",
            FONT,
            content_stream("BT /F1 12 Tf 100 400 Td (Offset) Tj ET"),
            page + " >>",
            page + " /Rotate 90 /Annots [11 0 R] >>",
            page + " /Rotate 180 >>",
            page + " /Rotate 270 >>",
            "<< /Type /Outlines /First 10 0 R /Last 10 0 R /Count 1 >>",
            f"<< /Title (Offset) /Parent 9 0 R /Dest {dest} >>",
            "<< /Type /Annot /Subtype /Link /Rect [100 300 200 320] /A << /S /URI /URI (https://example.com/o) >> >>",
        ]
    )


def annotations_pdf() -> bytes:
    """5c part 2 (L195 (4), L199): page 1's /Annots holds, by position, 0 a /Dest link (no /A: not a
    HYPERLINKS row), 1 an integer (no row), 2 a /Square whose /Rect has a string, 3 a dictionary without
    /Subtype or /Rect, 4 a URI link without /Type, its /Rect reversed, 5 a /Widget with /Type /Foo (the parser
    skips it as a widget). Page 2 is empty: with two pages the parser decodes a copy of page 1, whose /Annots
    qpdf rewrites (dictionaries only, each /Rect ordered)."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R 10 0 R] /Count 2 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R"
            " /Annots [5 0 R 42 6 0 R 7 0 R 8 0 R 9 0 R] >>",
            content_stream("BT ET"),
            "<< /Type /Annot /Subtype /Link /Rect [10 10 50 30] /Dest [3 0 R /Fit] >>",
            "<< /Type /Annot /Subtype /Square /Rect [60 (x) 100 40] >>",
            "<< /Type /Annot /Contents (no subtype) >>",
            "<< /Subtype /Link /Rect [300 700 100 650] /A << /S /URI /URI (https://example.com/b) >> >>",
            "<< /Type /Foo /Subtype /Widget /FT /Tx /T (other) /Rect [72 100 172 120] >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R >>",
        ]
    )


def fractional_pdf() -> bytes:
    """5c part 3 fix-up (F1, L255): images.pdf page 1's noise drawn 31.99 x 31.99 points of a 200 x 200 page.
    Scales 2.0001, 2.001 and the 401 x 401 canvas (2.005) give the same 401 x 401 canvas, but 2.0001 decodes the
    image at 1/4 (63.98 pixels) and the other two at 1/2 (64.01, 64.14)."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /XObject << /Im1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream("q 31.99 0 0 31.99 0 0 cm /Im1 Do Q\n"),
            stream_object(NOISE_IMAGE, noise_jpeg()),
        ]
    )


def pattern_image_pdf() -> bytes:
    """5c part 3 fix-up (F2, L255): a tiling pattern fills the 200 x 200 page; its 160 x 160 cell, scaled by
    /Matrix [0.5 0 0 0.5 0 0], draws images.pdf page 1's noise in 128 x 128 pattern units, so the tile draws at
    half the page's scale. The image decodes for the page's scale, as 7.28.0 at the eager scale."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Pattern << /P0 6 0 R >> >> /Contents 4 0 R >>",
            content_stream("/Pattern cs /P0 scn 0 0 200 200 re f\n"),
            stream_object(NOISE_IMAGE, noise_jpeg()),
            stream_object(
                "/Type /Pattern /PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 160 160] /XStep 160"
                " /YStep 160 /Matrix [0.5 0 0 0.5 0 0] /Resources << /XObject << /Im0 5 0 R >> >>",
                b"q 128 0 0 128 0 0 cm /Im0 Do Q\n",
            ),
        ]
    )


def pattern_nested_pdf() -> bytes:
    """5c part 3 second fix-up (P1, L257): pattern_image.pdf's inner pattern drawn inside an outer tiling pattern
    whose 80 x 80 cell is scaled by /Matrix [2 0 0 2 0 0]: the outer tile draws at twice the page's scale, the inner
    one at the page's scale. The image decodes for the page's scale, as 7.28.0 at the eager scale, not for the outer
    tile's."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Pattern << /P1 7 0 R >> >> /Contents 4 0 R >>",
            content_stream("/Pattern cs /P1 scn 0 0 200 200 re f\n"),
            stream_object(NOISE_IMAGE, noise_jpeg()),
            stream_object(
                "/Type /Pattern /PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 160 160] /XStep 160"
                " /YStep 160 /Matrix [0.5 0 0 0.5 0 0] /Resources << /XObject << /Im0 5 0 R >> >>",
                b"q 128 0 0 128 0 0 cm /Im0 Do Q\n",
            ),
            stream_object(
                "/Type /Pattern /PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 80 80] /XStep 80"
                " /YStep 80 /Matrix [2 0 0 2 0 0] /Resources << /Pattern << /P0 6 0 R >> >>",
                b"/Pattern cs /P0 scn 0 0 80 80 re f\n",
            ),
        ]
    )


def pattern_overlap_pdf() -> bytes:
    """5c part 3 third fix-up (Q106, L258): pattern_image.pdf's pattern with a cell wider than its step (BBox 240,
    XStep 160) and the noise at x = 100, so the tile draws the image again shifted by a step (8.7.3.1). The shifted
    copy decodes as the cell itself on every route, and at the eager scale as 7.28.0."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Pattern << /P0 6 0 R >> >> /Contents 4 0 R >>",
            content_stream("/Pattern cs /P0 scn 0 0 200 200 re f\n"),
            stream_object(NOISE_IMAGE, noise_jpeg()),
            stream_object(
                "/Type /Pattern /PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 240 160] /XStep 160"
                " /YStep 160 /Matrix [0.5 0 0 0.5 0 0] /Resources << /XObject << /Im0 5 0 R >> >>",
                b"q 128 0 0 128 100 0 cm /Im0 Do Q\n",
            ),
        ]
    )


def pattern_overlap_magnified_pdf() -> bytes:
    """As pattern_overlap.pdf, the tile at twice the page's scale (/Matrix [2 0 0 2 0 0], BBox 120, XStep 80, the
    noise 64 units wide at x = 50): the cell's image and its shifted copy both decode for the tile's scale, closer
    to pdfium than 7.28.0, which draws the copy with the samples of the page's scale (Q106, L258)."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Pattern << /P0 6 0 R >> >> /Contents 4 0 R >>",
            content_stream("/Pattern cs /P0 scn 0 0 200 200 re f\n"),
            stream_object(NOISE_IMAGE, noise_jpeg()),
            stream_object(
                "/Type /Pattern /PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 120 80] /XStep 80"
                " /YStep 80 /Matrix [2 0 0 2 0 0] /Resources << /XObject << /Im0 5 0 R >> >>",
                b"q 64 0 0 64 50 0 cm /Im0 Do Q\n",
            ),
        ]
    )


def shape_lines_pdf() -> bytes:
    """5c part 3 (audit-2 §3.2 (1)): one 200 x 200 page with 7.28.0's shape geometry content stream
    (tests/test_regression_threaded_parse.py, _write_shape_geometry_pdf): two straight lines, a Bezier curve,
    a line clipped away, a line half clipped, three filled rects."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /CropBox [0 0 200 200] /Contents 4 0 R >>",
            content_stream(
                "q\n1 w\n10 10 m 110 10 l S\n20 20 m 20 120 l S\n30 30 m 45 50 55 50 70 30 c S\n"
                "q\n0 0 50 50 re W n\n10 60 m 110 60 l S\nQ\n"
                "q\n0 0 80 80 re W n\n10 70 m 110 70 l S\nQ\n"
                "120 120 30 30 re f\n140 140 30 30 re f\n10 150 10 10 re f\nQ\n"
            ),
        ]
    )


def visibility_pdf() -> bytes:
    """Upstream #501 (Q120, Q121): one painted word, one Tr 3 word, one word under a later opaque white fill."""
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [4 0 R] /Count 1 >>",
            FONT,
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R >> >>"
            " /Contents 5 0 R >>",
            content_stream(
                "BT /F1 12 Tf 72 700 Td (Shown) Tj ET\n"
                "q BT /F1 12 Tf 72 600 Td 3 Tr (Hidden) Tj ET Q\n"
                "BT /F1 12 Tf 72 500 Td (Covered) Tj ET 1 g 60 490 200 30 re f\n"
            ),
        ]
    )


if __name__ == "__main__":
    (HERE / "slice.pdf").write_bytes(slice_pdf())
    (HERE / "pages.pdf").write_bytes(pages_pdf())
    (HERE / "damaged_page.pdf").write_bytes(damaged_page_pdf())
    (HERE / "encrypted.pdf").write_bytes(encrypted_pdf())
    # one password preparation (5c part 1): pypdf prepares "\ufb01x" with SASLprep ("fix") under AES-256 and
    # writes "\u00e9" as Latin-1 under RC4; given the UTF-8 bytes of "\ufb01x" it writes them unprepared
    (HERE / "password_aes256.pdf").write_bytes(pypdf_encrypted("\ufb01x", "AES-256"))
    (HERE / "password_rc4.pdf").write_bytes(pypdf_encrypted("\u00e9", "RC4-128"))
    (HERE / "password_raw.pdf").write_bytes(
        pypdf_encrypted("\ufb01x".encode(), "AES-256")
    )
    (HERE / "content.pdf").write_bytes(content_pdf())
    (HERE / "images.pdf").write_bytes(images_pdf())
    (HERE / "jpx.pdf").write_bytes(jpx_pdf())
    (HERE / "rotated.pdf").write_bytes(rotated_pdf())
    (HERE / "docinfo.pdf").write_bytes(docinfo_pdf())
    (HERE / "docinfo_damaged.pdf").write_bytes(docinfo_damaged_pdf())
    (HERE / "editor.pdf").write_bytes(editor_pdf())
    (HERE / "destinations.pdf").write_bytes(destinations_pdf())
    (HERE / "image_name.pdf").write_bytes(image_name_pdf())
    # form 0 draws itself; forms 0 and 1 draw each other
    (HERE / "form_self.pdf").write_bytes(form_pdf([0]))
    (HERE / "form_cycle.pdf").write_bytes(form_pdf([1, 0]))
    # FORM_CAP + 1 nested forms from page 2, FORM_CAP from page 1 (the guard's cap, stream.h form_level)
    (HERE / "form_deep.pdf").write_bytes(
        form_pdf([*range(1, FORM_CAP + 1), None], page_1_form=1)
    )
    # the same cap from an annotation appearance and from a soft-mask group
    (HERE / "form_appearance_deep.pdf").write_bytes(form_entry_pdf("appearance"))
    (HERE / "form_smask_deep.pdf").write_bytes(form_entry_pdf("smask"))
    (HERE / "inverted_rect.pdf").write_bytes(inverted_rect_pdf())
    (HERE / "offset_crop.pdf").write_bytes(offset_crop_pdf())
    (HERE / "annotations.pdf").write_bytes(annotations_pdf())
    (HERE / "decoded.pdf").write_bytes(decoded_pdf())
    (HERE / "shape_lines.pdf").write_bytes(shape_lines_pdf())
    (HERE / "visibility.pdf").write_bytes(visibility_pdf())
    (HERE / "fractional.pdf").write_bytes(fractional_pdf())
    (HERE / "pattern_image.pdf").write_bytes(pattern_image_pdf())
    (HERE / "pattern_nested.pdf").write_bytes(pattern_nested_pdf())
    (HERE / "pattern_overlap.pdf").write_bytes(pattern_overlap_pdf())
    (HERE / "pattern_overlap_magnified.pdf").write_bytes(
        pattern_overlap_magnified_pdf()
    )
    (HERE / "not_a_pdf.bin").write_bytes(b"this is not a PDF\n")
