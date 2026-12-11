#!/usr/bin/env python
"""At the same scale, render(s) and crop(<whole page>, s) give the same pixels on every route (L236).

2206.01062.pdf pages 1, 4, 5 and 9 draw oversampled JPEG images. An eager render at a scale decodes them reduced for
that scale; a page fetched without one, or eagerly rendered at another scale (finer or coarser), and rendered later at
that scale must draw the same samples, byte for byte. The canvas form decodes for the scale it draws at (canvas size
over page size), so at the size of a scale it draws those samples too, on every route (L242).

The synthetic pages hold the image decodes of upstream #493 (L258): an oversampled CMYK JPEG with an inverting
/Decode (decoded reduced, so later renders go through the re-decoder), JPEG and JPEG 2000 soft masks with /Matte, and
a CCITT Group 3 image.
"""

import io

import pytest
from PIL import Image

import docling_pdf as dp
from tests.data_utils import TEST_DATA_DIR
from tests.pdf_builder import as_source, simple_page_pdf, stream_object
from tests.test_unit_ccitt_images import MH_CODES, BitWriter, ccitt_page

SCALES = [1.0, 2.0]


def _encoded(image: Image.Image, image_format: str) -> bytes:
    out = io.BytesIO()
    image.save(out, format=image_format)
    return out.getvalue()


def _one_image_page(image: bytes, *extra: bytes, size: int = 60) -> bytes:
    return simple_page_pdf(
        f"q {size} 0 0 {size} 50 50 cm /Im0 Do Q",
        resources="/XObject << /Im0 5 0 R >>",
        extra_objects=[image, *extra],
    )


def _cmyk_decode_page() -> bytes:
    ink = Image.new("CMYK", (256, 256), (0, 255, 255, 0))
    ink.paste((255, 0, 0, 0), (0, 0, 128, 128))
    ink.paste((0, 0, 255, 64), (128, 128, 256, 256))
    return _one_image_page(
        stream_object(
            "/Type /XObject /Subtype /Image /Width 256 /Height 256 /ColorSpace /DeviceCMYK "
            "/BitsPerComponent 8 /Filter /DCTDecode /Decode [1 0 1 0 1 0 1 0]",
            _encoded(ink, "JPEG"),
        )
    )


def _matte_page(image_format: str, codec: str) -> bytes:
    color = Image.new("RGB", (64, 64), (100, 50, 25))
    color.paste((20, 120, 60), (0, 0, 32, 64))
    mask = Image.new("L", (64, 64), 128)
    mask.paste(255, (0, 0, 64, 16))
    return _one_image_page(
        stream_object(
            "/Type /XObject /Subtype /Image /Width 64 /Height 64 /ColorSpace /DeviceRGB "
            "/BitsPerComponent 8 /Filter /DCTDecode /SMask 6 0 R",
            _encoded(color, "JPEG"),
        ),
        stream_object(
            "/Type /XObject /Subtype /Image /Width 64 /Height 64 /ColorSpace /DeviceGray "
            f"/BitsPerComponent 8 /Filter {codec} /Matte [0 0 0]",
            _encoded(mask, image_format),
        ),
    )


def _ccitt_group3_page() -> bytes:
    writer = BitWriter()
    for row in range(16):
        writer.write("000000000001")
        if 4 <= row < 12:
            writer.write(MH_CODES[("white", 4)] + MH_CODES[("black", 8)])
            writer.write(MH_CODES[("white", 4)])
        else:
            writer.write("101010")  # white run of 16 pixels
    return ccitt_page(
        writer.to_bytes(),
        width=16,
        height=16,
        filters="/CCITTFaxDecode",
        decode_parms="<< /Columns 16 /EndOfLine true >>",
    )


DOCUMENTS = {
    "2206.01062.pdf": [1, 4, 5, 9],
    "cmyk-jpeg-decode": [1],
    "jpeg-soft-mask-matte": [1],
    "jpx-soft-mask-matte": [1],
    "ccitt-group3": [1],
}


def _source(name: str) -> dp.Source:
    built = {
        "cmyk-jpeg-decode": _cmyk_decode_page,
        "jpeg-soft-mask-matte": lambda: _matte_page("JPEG", "/DCTDecode"),
        "jpx-soft-mask-matte": lambda: _matte_page("JPEG2000", "/JPXDecode"),
        "ccitt-group3": _ccitt_group3_page,
    }
    if name in built:
        return as_source(built[name]())
    return dp.Source.from_file(str(TEST_DATA_DIR / "regression" / name))


def _canvas(page: dp.Page, scale: float) -> dp.RenderConfig:
    """The canvas form of the size `render(scale)` gives."""
    image = page.render(scale)
    return dp.RenderConfig(canvas_width=image.width, canvas_height=image.height)


@pytest.fixture(scope="module", params=list(DOCUMENTS))
def routes(request):
    """A document's pages fetched without eager render and with one at each scale; the parser stays open."""
    parser = dp.Parser(threads=2)
    doc = parser.load(_source(request.param))
    pages = DOCUMENTS[request.param]

    def fetch(eager: dp.RenderConfig | None) -> dict[int, dp.Page]:
        with parser.run([dp.PageRequest.pages(doc, pages, True, eager=eager)]) as run:
            return {r.page_number: r.page for r in run}

    got = {"lazy": fetch(None)}
    got.update({f"eager {e:g}": fetch(dp.RenderConfig(scale=e)) for e in SCALES})
    for e in SCALES:  # the canvas form at the scale's size, one request per page (the size is per page)
        got[f"eager canvas {e:g}"] = {}
        for number in pages:
            with parser.run(
                [
                    dp.PageRequest.pages(
                        doc, [number], True, eager=_canvas(got["lazy"][number], e)
                    )
                ]
            ) as run:
                got[f"eager canvas {e:g}"].update({r.page_number: r.page for r in run})
    got["pages"] = pages
    yield got
    parser.close()


@pytest.mark.parametrize("scale", SCALES)
@pytest.mark.parametrize("route", ["lazy", "eager 1", "eager 2"])
def test_render_and_crop_equal_the_eager_image(
    routes, route: str, scale: float
) -> None:
    for number in routes["pages"]:
        expected = bytes(routes[f"eager {scale:g}"][number].render(scale).pixels)
        page = routes[route][number]
        g = page.geometry
        whole = dp.Rect(0.0, 0.0, g.width, g.height)
        assert bytes(page.render(scale).pixels) == expected, (
            f"page {number}: render({scale:g})"
        )
        assert bytes(page.crop(whole, scale).pixels) == expected, (
            f"page {number}: crop({scale:g})"
        )


@pytest.mark.parametrize("scale", SCALES)
@pytest.mark.parametrize(
    "route", ["lazy", "eager 1", "eager 2", "eager canvas 1", "eager canvas 2"]
)
def test_canvas_form_equals_the_scale_form(routes, route: str, scale: float) -> None:
    for number in routes["pages"]:
        expected = bytes(routes[f"eager {scale:g}"][number].render(scale).pixels)
        page = routes[route][number]
        assert bytes(page.render(_canvas(page, scale)).pixels) == expected, (
            f"page {number}: the canvas form at render({scale:g})'s size"
        )
        assert bytes(page.render(scale).pixels) == expected, (
            f"page {number}: render({scale:g})"
        )
