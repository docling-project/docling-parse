"""Document-key cancellation through the threaded Python API."""

import subprocess
import sys
from io import BytesIO
from pathlib import Path

import pytest

from docling_pdf.pdf_parser import (
    DoclingThreadedPdfParser,
    PdfLoadError,
    RenderConfig,
    ThreadedPdfParserConfig,
)
from tests.pdf_builder import build_pdf, content_stream


@pytest.fixture
def pdf_bytes() -> bytes:
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [4 0 R 5 0 R 6 0 R 7 0 R 8 0 R] /Count 5 >>",
            content_stream("0 0 1 rg 10 10 50 20 re f"),
            *[
                "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 3 0 R >>"
                for _ in range(5)
            ],
        ]
    )


@pytest.fixture(params=["parse", "render"])
def parser(request: pytest.FixtureRequest) -> DoclingThreadedPdfParser:
    return DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(
            threads=1,
            max_concurrent_results=1,
            render_config=RenderConfig() if request.param == "render" else None,
        )
    )


def test_cancel_before_start_and_reload(
    parser: DoclingThreadedPdfParser, pdf_bytes: bytes
) -> None:
    key = parser.load(BytesIO(pdf_bytes), page_numbers=[4, 2, 2])
    assert parser.cancel("unknown") is None  # type: ignore[func-returns-value]
    assert parser.cancel(key) is None  # type: ignore[func-returns-value]
    parser.cancel(key)
    assert parser.page_count(key) == 5
    assert parser.scheduled_page_count(key) == 2
    assert list(parser.iterate_results()) == []
    assert parser.unload(key)

    assert parser.load(BytesIO(pdf_bytes), page_range=(2, 3)) == key
    parser.cancel(key)
    # Loading the same key again before startup replaces the cancelled schedule.
    assert parser.load(BytesIO(pdf_bytes), page_numbers=[5]) == key
    assert [result.page_number for result in parser.iterate_results()] == [5]
    parser.cancel(key)
    assert parser.unload(key)


def test_cancel_partway_through_batch(
    parser: DoclingThreadedPdfParser, pdf_bytes: bytes, tmp_path: Path
) -> None:
    path = tmp_path / "document.pdf"
    path.write_bytes(pdf_bytes)
    keys = {parser.load(path), parser.load(BytesIO(pdf_bytes))}
    results = parser.iterate_results()
    first = next(results)
    assert first.success
    assert first.page_number == 1
    parser.cancel(first.doc_key)
    parser.cancel(first.doc_key)

    other_key = (keys - {first.doc_key}).pop()
    assert [(result.doc_key, result.page_number) for result in results] == [
        (other_key, page) for page in range(1, 6)
    ]
    parser.cancel(other_key)
    parser.unload_all()


def test_cancel_between_has_tasks_and_get_task(
    parser: DoclingThreadedPdfParser,
    pdf_bytes: bytes,
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    key = parser.load(BytesIO(pdf_bytes))
    has_tasks = parser.has_tasks

    def cancel_after_check() -> bool:
        pending = has_tasks()
        parser.cancel(key)
        return pending

    monkeypatch.setattr(parser, "has_tasks", cancel_after_check)
    assert list(parser.iterate_results()) == []
    sentinel = parser.get_task()
    assert sentinel.page_number == 0
    assert not sentinel.success
    assert parser.unload(key)


def test_start_during_stream_read_rejects_load(
    parser: DoclingThreadedPdfParser, pdf_bytes: bytes
) -> None:
    key = parser.load(BytesIO(pdf_bytes), page_numbers=[1])

    class ReentrantStream(BytesIO):
        def read(self, size: int | None = -1) -> bytes:
            # The native loader uses read() without a size. The wrapper hashes
            # the stream with sized reads before calling the native loader.
            if size == -1:
                assert parser.has_tasks()
            return super().read(size)

    stream = ReentrantStream(pdf_bytes + b"\n% second document\n")
    with pytest.raises(
        PdfLoadError, match="Cannot load documents while a threaded batch"
    ):
        parser.load(stream)

    assert [
        (result.doc_key, result.page_number) for result in parser.iterate_results()
    ] == [(key, 1)]
    parser.unload_all()


def test_scheduled_work_status(
    parser: DoclingThreadedPdfParser, pdf_bytes: bytes
) -> None:
    key = parser.load(BytesIO(pdf_bytes))
    assert parser.all_scheduled_work_completed()

    assert parser.has_tasks()
    assert not parser.all_scheduled_work_completed()

    parser.cancel(key)
    assert list(parser.iterate_results()) == []
    parser.unload_all()
    assert parser.all_scheduled_work_completed()


@pytest.mark.parametrize("mode", ["parse", "render"])
def test_destroy_after_cancelling_one_document(pdf_bytes: bytes, mode: str) -> None:
    # Use a child process so a shutdown regression fails with a bounded wait.
    code = """
import sys
from io import BytesIO
from docling_pdf.pdf_parser import (
    DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig,
)

payload = sys.stdin.buffer.read()
parser = DoclingThreadedPdfParser(ThreadedPdfParserConfig(
    threads=1,
    max_concurrent_results=1,
    render_config=RenderConfig() if sys.argv[1] == "render" else None,
))
parser.load(BytesIO(payload))
parser.load(BytesIO(payload + b"\\n% second document\\n"))
assert parser.has_tasks()
first = parser.get_task()
assert first.success
parser.cancel(first.doc_key)
assert not parser.all_scheduled_work_completed()
del parser
"""
    subprocess.run(
        [sys.executable, "-c", code, mode], input=pdf_bytes, check=True, timeout=15
    )


@pytest.mark.parametrize("mode", ["parse", "render"])
@pytest.mark.parametrize("join", ["unload", "destroy"])
def test_worker_join_releases_the_gil(mode: str, join: str) -> None:
    # One slow page keeps the worker busy while unload or destruction joins it.
    text = "1 0 0 1 10 10 Tm (abcdefghij) Tj " * 30000
    pdf_bytes = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream(f"BT /F1 1 Tf {text}ET"),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        ]
    )
    # A child process, so the switch interval and a hang stay contained.
    code = """
import sys
import threading
import time
from io import BytesIO
from docling_pdf.pdf_parser import (
    DoclingThreadedPdfParser, RenderConfig, ThreadedPdfParserConfig,
)

# This thread hands over the GIL only when it blocks, never on a timer.
sys.setswitchinterval(100)
payload = sys.stdin.buffer.read()
parser = DoclingThreadedPdfParser(ThreadedPdfParserConfig(
    threads=1,
    max_concurrent_results=1,
    render_config=RenderConfig() if sys.argv[1] == "render" else None,
))
key = parser.load(BytesIO(payload))
ticks = []
stop = threading.Event()

def heartbeat():
    while not stop.wait(0.001):
        ticks.append(time.monotonic())

helper = threading.Thread(target=heartbeat)
helper.start()
assert parser.has_tasks()
time.sleep(0.1)  # the worker claims the slow page
start = time.monotonic()
if sys.argv[2] == "unload":
    parser.cancel(key)
    assert parser.unload(key)
else:
    del parser
end = time.monotonic()
stop.set()
helper.join()
assert any(start < tick < end for tick in ticks), f"no heartbeat in {end - start:.3f} s"
"""
    subprocess.run(
        [sys.executable, "-c", code, mode, join],
        input=pdf_bytes,
        check=True,
        timeout=30,
    )
