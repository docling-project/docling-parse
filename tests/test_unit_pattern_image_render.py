#!/usr/bin/env python
"""An image inside a tiling pattern decodes no coarser than the page's render scale (5c part 3 fix-up, F2, L255).

tests/conformance/pattern_image.pdf draws a 256 x 256 JPEG in a tiling cell at half the page's scale. 7.28.0 decodes
it for the eager scale and draws those samples in the tile, so an eager render at a scale, rendered at that scale,
must equal 7.28.0's byte for byte (L236 (3)). The references are the SHA-256 of 7.28.0's RGBA pixels: docling-parse
7.28.0's DoclingThreadedPdfParser with RenderConfig.scale = s, then get_image(scale=s).convert("RGBA").
"""

import hashlib

import pytest

import docling_pdf as dp
from tests.data_utils import TESTS_DIR

PDF = TESTS_DIR / "conformance" / "pattern_image.pdf"

REFERENCE_7_28_0 = {
    1.0: "e66ccd53e35c7a4dc947d9db8676d76597973470539ece624deb05832d85a9b3",
    2.0: "5c000d8e182da9442d2970498f0ab78add901db48841345cc67199eb497edf59",
}


@pytest.mark.parametrize("scale", sorted(REFERENCE_7_28_0))
def test_eager_render_in_a_pattern_equals_7_28_0(scale: float) -> None:
    parser = dp.Parser(threads=1)
    doc = parser.load(dp.Source.from_file(str(PDF)))
    with parser.run(
        [dp.PageRequest.pages(doc, [1], True, eager=dp.RenderConfig(scale=scale))]
    ) as results:
        page = next(iter(results)).page
        image = page.render(scale)
        digest = hashlib.sha256(bytes(image.pixels)).hexdigest()
    parser.close()
    assert (image.width, image.height) == (200 * scale, 200 * scale)
    assert digest == REFERENCE_7_28_0[scale]
