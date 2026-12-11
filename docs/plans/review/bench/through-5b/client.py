"""Public client: extract word and line text/anchors, optionally sample the render."""
import collections
import io
import resource
import sys
import time
import zlib
from pathlib import Path

mode, thread_arg, profile, manifest = sys.argv[1:]
threads = int(thread_arg)
render = profile == "render"
if mode == "old":
    from docling_parse.pdf_parser import (
        ContentConfig,
        ContentLevel,
        DecodeConfig,
        DoclingThreadedPdfParser,
        RenderConfig,
        ThreadedPdfParserConfig,
    )

    content = ContentConfig(
        char_cells_content_level=ContentLevel.COMPUTE,
        shapes_content_level=ContentLevel.COMPUTE,
        bitmaps_content_level=ContentLevel.COMPUTE,
        include_bitmap_bytes=False,
    )
    old_render = RenderConfig() if render else None
    if old_render is not None:
        old_render.scale = 1.0

    def open_parser(data):
        config = ThreadedPdfParserConfig(
            threads=threads, max_concurrent_results=32,
            page_content_config=content, render_config=old_render,
        )
        parser = DoclingThreadedPdfParser(
            config, DecodeConfig(release_native_memory_every_n_pages=0)
        )
        key = parser.load(io.BytesIO(data))
        return parser, key, parser.iterate_results(), parser.page_count(key)

    def consume(page):
        if not page.success:
            raise RuntimeError(page.error_message)
        model = page.get_page()
        for rows in (model.word_cells, model.textline_cells):
            totals["cells"] += len(rows)
            text = "\0".join(c.text for c in rows).encode()
            totals["utf8"] += len(text)
            totals["text_crc"] += zlib.crc32(text)
            totals["x"] += sum(c.rect.r_x0 for c in rows)
            totals["y"] += sum(c.rect.r_y0 for c in rows)
        if render:
            image = page.get_image(scale=1.0)
            w, h = image.size
            px = image.load()
            totals["image_px"] += w * h
            totals["r"] += sum(px[x, y][0]
                               for y in range(0, h, max(1, h // 16))
                               for x in range(0, w, max(1, w // 16)))

else:
    from docling_pdf import CellKind, PageRequest, Parser, RenderConfig, Source
    cfg = RenderConfig(scale=1.0) if render else None

    def open_parser(data):
        parser = Parser(threads=threads, max_pending_results=32)
        key = parser.load(Source.from_bytes(data))
        run = parser.run([PageRequest.all(key, renderable=render, eager=cfg)])
        return parser, key, run, parser.page_count(key)

    def consume(result):
        page = result.page
        for kind in (CellKind.word_cells, CellKind.line_cells):
            rows = page.cells(kind)
            totals["cells"] += len(rows)
            text = "\0".join(rows.text()).encode()
            totals["utf8"] += len(text)
            totals["text_crc"] += zlib.crc32(text)
            totals["x"] += sum(rows.r_x0)
            totals["y"] += sum(rows.r_y0)
        if render:
            image = page.render(cfg)
            w, h = image.width, image.height
            px = image.pixels
            totals["image_px"] += w * h
            totals["r"] += sum(px[y, x, 0]
                               for y in range(0, h, max(1, h // 16))
                               for x in range(0, w, max(1, w // 16)))

totals = collections.Counter()
wall = 0.0
consume_wall = 0.0
for entry in Path(manifest).read_text().splitlines():
    path, expected = entry.split("\t")
    data = Path(path).read_bytes()
    start = time.perf_counter()
    parser, key, results, reported_pages = open_parser(data)
    expected = int(expected)
    assert reported_pages == expected, (path, reported_pages, expected)
    page_count = 0
    for result in results:
        consume_start = time.perf_counter()
        consume(result)
        consume_wall += time.perf_counter() - consume_start
        page_count += 1
        del result
    assert page_count == expected, (path, page_count, expected)
    totals["pages"] += page_count
    del results
    parser.unload(key)
    del parser
    wall += time.perf_counter() - start
    del data

print(mode, profile, threads, f"{wall:.6f}", resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,
      totals["pages"], totals["cells"], totals["utf8"], totals["text_crc"],
      f'{totals["x"]:.4f}', f'{totals["y"]:.4f}', totals["image_px"], totals["r"], f"{consume_wall:.6f}")
