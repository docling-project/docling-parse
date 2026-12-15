"""Measure repeated OCR-like crop requests on a page already rendered at 1x."""
import hashlib
import io
import sys
import time
from pathlib import Path

mode, path = sys.argv[1:]
data = Path(path).read_bytes()
boxes = [(20 + 26 * i, 45, 70 + 26 * i, 95) for i in range(12)]
if mode == "old":
    from docling_core.types.doc import BoundingBox, CoordOrigin
    from docling_parse.pdf_parser import (
        DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig,
    )

    config = RenderConfig()
    config.scale = 1.0
    parser = DoclingThreadedPdfParser(ThreadedPdfParserConfig(
        threads=1, render_config=config,
    ))
    key = parser.load(io.BytesIO(data), page_numbers=[1])
    page, = parser.iterate_results()

    def crop_pixels(box):
        x0, y0, x1, y1 = box
        rect = BoundingBox(l=x0, b=y0, r=x1, t=y1, coord_origin=CoordOrigin.BOTTOMLEFT)
        return page.get_image(scale=3.0, cropbox=rect).tobytes()

else:
    from docling_pdf import PageRequest, Parser, Rect, RenderConfig, Source
    from PIL import Image

    parser = Parser(threads=1)
    key = parser.load(Source.from_bytes(data))
    result, = parser.run([PageRequest.pages(
        key, [1], renderable=True, eager=RenderConfig(scale=1.0),
    )])
    page = result.page
    if mode == "new":
        def crop_pixels(box):
            return page.render(RenderConfig(scale=3.0, crop=Rect(*box))).pixels.tobytes()
    elif mode == "new-reuse":
        full = None
        height = page.geometry.height
        width = page.geometry.width

        def crop_pixels(box):
            global full
            if full is None:
                image = page.render(3.0)
                full = Image.frombuffer("RGBA", (image.width, image.height), image.pixels)
            x0, y0, x1, y1 = box
            sx, sy = full.width / width, full.height / height
            return full.crop((round(x0 * sx), round((height - y1) * sy),
                              round(x1 * sx), round((height - y0) * sy))).tobytes()

start = time.perf_counter()
digests = [hashlib.sha256(crop_pixels(box)).hexdigest() for box in boxes]
print(mode, len(boxes), f"{time.perf_counter() - start:.6f}",
      hashlib.sha256("".join(digests).encode()).hexdigest())
parser.unload(key)
