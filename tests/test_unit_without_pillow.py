"""Pillow is optional (the extra `pil`): without it the package parses and renders, and each call that needs
Pillow raises a ModuleNotFoundError that names the extra."""

import subprocess
import sys
from pathlib import Path

CONFORMANCE = Path(__file__).parent / "conformance"

# Run in a child process: `sys.modules["PIL"] = None` blocks every Pillow import there.
_CHILD = """
import sys

sys.modules["PIL"] = None
conformance = sys.argv[1]

import docling_pdf as dp
from docling_pdf.compat.pypdf import PdfReader


def needs_pillow(call):
    try:
        call()
    except ModuleNotFoundError as error:
        assert 'docling-pdf[pil]' in str(error), error
    else:
        raise AssertionError("no ModuleNotFoundError")


with dp.Parser() as parser:
    doc = parser.load(dp.Source.from_file(conformance + "/slice.pdf"))
    run = parser.run([dp.PageRequest.all(doc, renderable=True)])
    page = next(iter(run)).page
    assert len(page.cells(dp.CellKind.char_cells)) > 0
    image = page.render(1.0)
    assert len(image.pixels) == image.height
    needs_pillow(image.to_pil)

needs_pillow(lambda: dp.PdfEditor.from_images(images=[b"\\xff\\xd8\\xff"]))
with PdfReader(conformance + "/images.pdf") as reader:
    (picture, *_) = [i for p in reader.pages for i in p.images]
    needs_pillow(picture.to_pil)
"""


def test_without_pillow() -> None:
    subprocess.run(
        [sys.executable, "-c", _CHILD, str(CONFORMANCE)], check=True, timeout=60
    )
