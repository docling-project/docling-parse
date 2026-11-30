"""A worker failure outside a page ends threaded iteration with one RuntimeError."""

from io import BytesIO

import pytest

from docling_pdf.pdf_parser import (
    DoclingThreadedPdfParser,
    RenderConfig,
    ThreadedPdfParserConfig,
    _threaded_pdf_renderer,
)
from tests.pdf_builder import build_pdf

FATAL = "threaded worker failed outside a page"


def test_iteration_raises_when_a_worker_fails_outside_a_page() -> None:
    parser = DoclingThreadedPdfParser(
        ThreadedPdfParserConfig(threads=2, render_config=RenderConfig())
    )
    # The public config copies a fixed set of render fields, so swap in a private
    # renderer whose per-worker glyph cache cannot be constructed (it reserves its
    # capacity, which throws std::length_error).
    render_config = RenderConfig()
    render_config.glyph_bbox_cache_capacity = 2**64 - 1
    parser._parser = _threaded_pdf_renderer(
        loglevel="fatal",
        num_threads=2,
        decode_config=parser._cpp_decode_config,
        render_config=render_config,
    )
    key = parser.load(
        BytesIO(
            build_pdf(
                [
                    "<< /Type /Catalog /Pages 2 0 R >>",
                    "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
                    "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>",
                ]
            )
        )
    )

    with pytest.raises(RuntimeError, match=FATAL):
        list(parser.iterate_results())
    # The fatal state is terminal until the documents are unloaded.
    with pytest.raises(RuntimeError, match=FATAL):
        list(parser.iterate_results())
    assert parser.unload(key)
    assert parser.all_scheduled_work_completed()
