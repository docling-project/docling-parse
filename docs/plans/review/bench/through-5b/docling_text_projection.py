"""Compare Docling's model-free PDF client with a direct native text projection."""

import json
from argparse import ArgumentParser
from pathlib import Path
from statistics import median
from time import perf_counter

from docling.datamodel.base_models import InputFormat
from docling.datamodel.pipeline_options import NativePdfPipelineOptions
from docling.datamodel.settings import settings
from docling.document_converter import DocumentConverter, NativePdfFormatOption
from docling_core.types.doc import (
    BoundingBox,
    CoordOrigin,
    DocItemLabel,
    DoclingDocument,
    ProvenanceItem,
    Size,
)

import docling_pdf as dp


def direct_projection(source: Path, threads: int):
    start = perf_counter()
    pages = {}
    with dp.Parser(threads=threads) as parser:
        document = parser.load(dp.Source.from_file(source))
        request = dp.PageRequest.all(
            document, keep_char_cells=False, keep_shapes=False, keep_bitmaps=False
        )
        for result in parser.run([request]):
            page = result.page
            geometry = page.geometry
            cells = page.cells(dp.CellKind.line_cells)
            pages[result.page_number] = (
                Size(width=geometry.width, height=geometry.height),
                [
                    (text.replace("\0", "\ufffd"), left, bottom, right, top)
                    for text, left, bottom, right, top in zip(
                        cells.text(),
                        cells.x0,
                        cells.y0,
                        cells.x1,
                        cells.y1,
                        strict=True,
                    )
                    if text
                ],
            )
    parse = perf_counter() - start
    doc = DoclingDocument(name=source.stem)
    for number, (size, records) in sorted(pages.items()):
        doc.add_page(page_no=number, size=size)
        for text, left, bottom, right, top in records:
            bbox = BoundingBox(
                l=left, b=bottom, r=right, t=top, coord_origin=CoordOrigin.BOTTOMLEFT
            )
            doc.add_text(
                label=DocItemLabel.TEXT,
                text=text,
                orig=text,
                prov=ProvenanceItem(page_no=number, bbox=bbox, charspan=(0, len(text))),
            )
    elapsed = perf_counter() - start
    return doc, {
        "total": elapsed,
        "parse_and_projection": parse,
        "assemble_text": elapsed - parse,
    }


def projection(doc: DoclingDocument):
    return [(t.text, t.prov[0].page_no, t.prov[0].bbox.as_tuple()) for t in doc.texts]


def main() -> None:
    cli = ArgumentParser(description=__doc__)
    cli.add_argument("pdf", type=Path)
    cli.add_argument("--threads", type=int, default=4)
    args = cli.parse_args()
    settings.debug.profile_pipeline_timings = True
    converter = DocumentConverter(
        format_options={
            InputFormat.PDF: NativePdfFormatOption(
                pipeline_options=NativePdfPipelineOptions(
                    parser_threads=args.threads,
                    generate_page_images=False,
                    generate_picture_images=False,
                )
            )
        }
    )
    warmup_and_runs = range(4)
    old_rows, new_rows = [], []
    for run in warmup_and_runs:
        start = perf_counter()
        old = converter.convert(args.pdf)
        old_time = perf_counter() - start
        new, new_row = direct_projection(args.pdf, args.threads)
        if run:
            old_rows.append(
                {
                    "total": old_time,
                    **{
                        name: float(old.timings[name].total())
                        for name in (
                            "native_parser_wait",
                            "native_materialize",
                            "doc_assemble",
                        )
                    },
                }
            )
            new_rows.append(new_row)

    left, right = projection(old.document), projection(new)
    assert len(old.document.pages) == len(new.pages)
    pairs = list(zip(left, right, strict=True))
    assert all(a[:2] == b[:2] for a, b in pairs)
    max_bbox_delta = max(
        (abs(x - y) for a, b in pairs for x, y in zip(a[2], b[2], strict=True)),
        default=0.0,
    )
    assert max_bbox_delta < 1e-8
    print(
        json.dumps(
            {
                "docling_pdf_module": dp.__file__,
                "pages": len(new.pages),
                "text_items": len(right),
                "old_picture_items": len(old.document.pictures),
                "max_bbox_delta_pt": max_bbox_delta,
                "existing_docling": {
                    key: median(r[key] for r in old_rows) for key in old_rows[0]
                },
                "native_projection": {
                    key: median(r[key] for r in new_rows) for key in new_rows[0]
                },
            },
            indent=2,
        )
    )


if __name__ == "__main__":
    main()
