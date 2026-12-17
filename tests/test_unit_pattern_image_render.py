#!/usr/bin/env python
"""An image inside a tiling pattern decodes no coarser than the page's render scale (5c part 3 fix-up, F2, L255).

tests/conformance/pattern_image.pdf draws a 256 x 256 JPEG in a tiling cell at half the page's scale. 7.28.0 decodes
it for the eager scale and draws those samples in the tile, so an eager render at a scale, rendered at that scale,
must equal 7.28.0's byte for byte (L236 (3)). The references are the SHA-256 of 7.28.0's RGBA pixels: docling-parse
7.28.0's DoclingThreadedPdfParser with RenderConfig.scale = s, then get_image(scale=s).convert("RGBA").
"""

import hashlib

import pypdfium2
import pytest
from PIL import Image, ImageChops

import docling_pdf as dp
from tests.data_utils import TESTS_DIR

# pattern_nested.pdf: the same pattern inside an outer one drawn at twice the page's scale (P1, L257): every tile at any
# depth decodes for the page's scale, not for its parent tile's
REFERENCE_7_28_0 = {
    "pattern_image.pdf": {
        1.0: "e66ccd53e35c7a4dc947d9db8676d76597973470539ece624deb05832d85a9b3",
        2.0: "5c000d8e182da9442d2970498f0ab78add901db48841345cc67199eb497edf59",
    },
    "pattern_nested.pdf": {
        1.0: "063d23e6d2a77e92e8b75c02d9c49a099d298d7f04857142d1077fe3c166db64",
        2.0: "3e3122ecaf5fa368dd2cdbc03e9cd4eb070b3fac594c0b07b04cfbfb01fbabff",
    },
    # a cell wider than its step: the copy shifted by a step is drawn as the cell itself (Q106, L258)
    "pattern_overlap.pdf": {
        1.0: "cf4c601e7759cef15f27fc81eeb58a63c882b91086e7f70cf331e1fde104cc98",
        2.0: "c15502d62c7678620ecc828fa3c7d35cc963af6be75949965a7defdfe16d0977",
    },
}

# pattern_overlap_magnified.pdf: an overlapping cell drawn at twice the page's scale. 7.28.0 decodes the cell's image
# for the tile's scale but draws its shifted copy with the eager samples, coarser; docling-pdf decodes both for the
# tile's scale, which is closer to pdfium. The sums are 7.28.0's distance from pypdfium2 5.14.0 (summed absolute RGBA
# channel differences; 7.28.0's own hashes edae5e1a...f428 at 1, 72982130...add2a at 2).
MAGNIFIED_OVERLAP = {1.0: 1_480_059, 2.0: 12_521_973}


def _eager_render(name: str, scale: float) -> dp.Image:
    parser = dp.Parser(threads=1)
    doc = parser.load(dp.Source.from_file(str(TESTS_DIR / "conformance" / name)))
    with parser.run(
        [dp.PageRequest.pages(doc, [1], True, eager=dp.RenderConfig(scale=scale))]
    ) as results:
        image = next(iter(results)).page.render(scale)
    parser.close()
    assert (image.width, image.height) == (200 * scale, 200 * scale)
    return image


@pytest.mark.parametrize(
    "name,scale", [(name, s) for name, refs in REFERENCE_7_28_0.items() for s in refs]
)
def test_eager_render_in_a_pattern_equals_7_28_0(name: str, scale: float) -> None:
    image = _eager_render(name, scale)
    assert (
        hashlib.sha256(bytes(image.pixels)).hexdigest() == REFERENCE_7_28_0[name][scale]
    )


@pytest.mark.parametrize("scale", sorted(MAGNIFIED_OVERLAP))
def test_magnified_overlapping_cell_is_closer_to_pdfium_than_7_28_0(
    scale: float,
) -> None:
    image = _eager_render("pattern_overlap_magnified.pdf", scale)
    document = pypdfium2.PdfDocument(
        str(TESTS_DIR / "conformance" / "pattern_overlap_magnified.pdf")
    )
    reference = document[0].render(scale=scale).to_pil().convert("RGBA")
    document.close()
    ours = Image.frombytes("RGBA", (image.width, image.height), bytes(image.pixels))
    assert ours.size == reference.size
    histogram = ImageChops.difference(ours, reference).histogram()
    distance = sum((level % 256) * count for level, count in enumerate(histogram))
    assert distance < MAGNIFIED_OVERLAP[scale]
