"""docling_pdf._native: checks moved out of test_unit_native_conformance.py because they measure: the C heap a
closed cell table still holds and the time window of the GIL check; and the log queue's overflow.

CI does not run them (it picks tests/test_unit_*.py); run them with `uv run pytest tests/test_measured_*.py`.
"""

import gc
import re
import subprocess
import sys
import time
from typing import Any

import pytest

from docling_pdf import _native as dp
from tests.pdf_builder import build_pdf, content_stream

dp.set_log_level(dp.LogLevel.fatal)  # first (L53)


def _heap_in_use() -> int | None:
    """Bytes the C heap has handed out (macOS, glibc >= 2.33), else None."""
    import ctypes

    if sys.platform == "win32":
        return None
    libc = ctypes.CDLL(None)
    if hasattr(libc, "malloc_zone_statistics"):
        stats = (ctypes.c_size_t * 4)()  # blocks (padded), size_in_use, max, allocated
        libc.malloc_zone_statistics(None, stats)
        return int(stats[1])
    if hasattr(libc, "mallinfo2"):
        names = "arena ordblks smblks hblks hblkhd usmblks fsmblks uordblks fordblks keepcost"
        fields = [(n, ctypes.c_size_t) for n in names.split()]
        libc.mallinfo2.restype = type(
            "mallinfo2", (ctypes.Structure,), {"_fields_": fields}
        )
        info = libc.mallinfo2()
        return int(info.uordblks + info.hblkhd)
    return None


@pytest.mark.parametrize("how", ["close", "exit"])
def test_closed_cell_table_releases_its_page(how: str) -> None:
    # Row access caches owning columns in the table; closing must drop them (3c review P2).
    if _heap_in_use() is None:
        pytest.skip("no C heap statistics on this platform")
    pdf_bytes = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream(
                "BT /F1 1 Tf " + "1 0 0 1 10 10 Tm (ab cd) Tj " * 2000 + "ET"
            ),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        ]
    )

    def closed_table(keep_row: bool) -> tuple[dp.CellTable, Any]:
        parser = dp.Parser(threads=1, max_pending_results=1)
        doc = parser.load(dp.Source.from_bytes(pdf_bytes))
        result = parser.run([dp.PageRequest.all(doc)]).next()
        assert result
        table = result.page.cells(dp.CellKind.word_cells)
        row = table[0]
        if how == "close":
            table.close()
        else:
            with table:
                pass
        return table, row if keep_row else None  # page, run, parser and source end here

    def held(keep_row: bool) -> int:
        gc.collect()
        base = _heap_in_use()
        table, row = closed_table(keep_row)
        gc.collect()
        grown = _heap_in_use() - base  # type: ignore[operator]
        if keep_row:
            assert row.text == "ab"  # a surviving row keeps reading its page
        del table, row
        return grown

    held(False)  # warm-up: font and resource caches
    with_row, without_row = held(True), held(False)
    assert with_row > 1_000_000  # the probe sees the page
    assert without_row < with_row / 10, (without_row, with_row)


_GIL_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
sys.setswitchinterval(100)  # this thread hands over the GIL only when it blocks
parser = dp.Parser(threads=1, max_pending_results=1)
doc = parser.load(dp.Source.from_bytes(sys.stdin.buffer.read()))
run = parser.run([dp.PageRequest.all(doc)])
ticks, stop = [], threading.Event()
def heartbeat():
    while not stop.wait(0.001):
        ticks.append(time.monotonic())
helper = threading.Thread(target=heartbeat)
helper.start()
if sys.argv[1] == "text":
    page = run.next().page  # outside the timed window
time.sleep(0.1)  # the worker claims the slow page
start = time.monotonic()
if sys.argv[1] == "next":
    assert run.next()
elif sys.argv[1] == "text":
    for _ in range(10):  # ~4 ms to build, ~1 ms per copy of the 4.6 MB text
        assert page.text(dp.TextMode.layout)
else:
    run.close()  # the last references join the busy worker
    parser.close()
end = time.monotonic()
stop.set()
helper.join()
assert any(start < t < end for t in ticks), f"no heartbeat in {end - start:.3f} s"
"""


@pytest.mark.parametrize("mode", ["next", "close", "text"])
def test_native_work_releases_the_gil(mode: str) -> None:
    if mode == "text":
        # words on a grid (one spot would drop them as duplicates)
        text = "".join(
            f"1 0 0 1 {10 + 60 * (i % 100)} {10 + 2 * (i // 100)} Tm (abcdefghij) Tj "
            for i in range(30000)
        )
    else:
        text = "1 0 0 1 10 10 Tm (abcdefghij) Tj " * 30000
    box = "0 0 6100 700" if mode == "text" else "0 0 200 200"  # the grid on the page
    pdf_bytes = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            f"<< /Type /Page /Parent 2 0 R /MediaBox [{box}]"
            " /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream(f"BT /F1 1 Tf {text}ET"),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        ]
    )
    subprocess.run(
        [sys.executable, "-c", _GIL_CHILD, mode],
        input=pdf_bytes,
        check=True,
        timeout=60,
    )


def _many_pages_pdf(pages: int) -> bytes:
    # each page has its own width and text, so its log records name it
    kids = " ".join(f"{3 + 2 * i} 0 R" for i in range(pages))
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        f"<< /Type /Pages /Kids [{kids}] /Count {pages} >>",
    ]
    font = 3 + 2 * pages
    for i in range(pages):
        objects.append(
            f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {600 + i} 792]"
            f" /Resources << /Font << /F1 {font} 0 R >> >> /Contents {4 + 2 * i} 0 R >>"
        )
        objects.append(content_stream(f"BT /F1 12 Tf 72 700 Td (Page {i}) Tj ET"))
    objects.append("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    return build_pdf(objects)


def test_log_queue_drops_newest_and_counts() -> None:
    """The queue keeps the oldest records and delivers one "N log records dropped" for the rest."""
    pdf = _many_pages_pdf(LOG_DROP_PAGES)
    messages: list[str] = []
    held: list[dp.Run] = []  # a run the callback reads to its end
    read_in_callback: list[int] = []

    def on_log(level: Any, message: str) -> None:
        messages.append(message)
        if held:
            # docling-pdf calls from the callback do not drain the queue: the worker's records pile up in it
            read_in_callback.append(sum(1 for _ in held.pop()))

    def workload(hold: bool) -> int:
        # one worker, one page ahead: the records queue in one order on both runs
        parser = dp.Parser(threads=1, max_pending_results=1)
        doc = parser.load(dp.Source.from_bytes(pdf))
        run = parser.run([dp.PageRequest.all(doc)])
        messages.clear()  # what the worker logs from here on
        read_in_callback.clear()
        if hold:
            held.append(run)
        return sum(1 for _ in run) + sum(read_in_callback)

    dp.set_log_level(dp.LogLevel.info)
    dp.set_log_callback(on_log)
    try:
        # warm-up: the first use of a base font logs it once per process
        workload(hold=False)
        assert workload(hold=False) == LOG_DROP_PAGES  # drained at every next()
        reference = list(messages)
        assert workload(hold=True) == LOG_DROP_PAGES
        assert read_in_callback, "no record was delivered while the run was read"
    finally:
        held.clear()
        dp.set_log_callback(None)
        dp.set_log_level(dp.LogLevel.fatal)
    drops = [i for i, m in enumerate(messages) if m.endswith(" log records dropped")]
    assert len(drops) == 1, f"{len(reference)} records, drops at {drops}: more pages?"
    kept = drops[0]

    def untimed(lines: list[str]) -> list[str]:
        # only timings differ between the runs
        return [re.sub(r" in [\d.e+-]+ \[sec\]", " in # [sec]", m) for m in lines]

    assert kept > 0
    # the first page's records, then the next pages', with no later page's in between
    assert untimed(messages[:kept]) == untimed(reference[:kept])
    dropped = int(messages[kept].split()[0])
    assert dropped > 0 and len(messages) - 1 + dropped == len(reference)


LOG_DROP_PAGES = 400
