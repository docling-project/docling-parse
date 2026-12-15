"""docling_pdf._native.PdfEditor: close() racing a call, moved out of test_unit_native_editor.py because
its pass depends on a time window (L349).

CI does not run them (it picks tests/test_unit_*.py); run them with `uv run pytest tests/test_measured_*.py`.
"""

import subprocess
import sys

from tests.test_unit_native_conformance import _slow_pdf

# ---- close() racing a call (scoping §10 risk 6, 4a.3's guard) ----------------

_CLOSE_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
ed = dp.PdfEditor(source=dp.Source.from_bytes(sys.stdin.buffer.read()))
got = {}
def worker():
    got["page"] = ed.page(1)  # a decode well over a second, without the GIL
    got["done"] = time.monotonic()
helper = threading.Thread(target=worker)
helper.start()
time.sleep(0.3)  # the worker is inside page(1)
asked = time.monotonic()
ed.close()
closed = time.monotonic()
helper.join()
assert asked < got["done"], "page(1) held the GIL"
assert closed >= got["done"], "close() did not wait for the call"
assert ed.is_closed
try:
    ed.page_count()
    raise AssertionError("a call after close()")
except dp.ClosedError:
    pass
assert len(got["page"].cells(dp.CellKind.word_cells)) > 0  # the page outlives the editor
print(f"{closed - asked:.3f}")
"""


def test_close_waits_for_a_call_on_another_thread():
    # Bite: close() without the call mutex releases the editor under the decode: it returns
    # before the call (or the child crashes).
    out = subprocess.run(
        [sys.executable, "-c", _CLOSE_CHILD],
        input=_slow_pdf(),
        check=True,
        timeout=60,
        capture_output=True,
    ).stdout
    assert float(out.split()[-1]) > 0.1  # close() waited for the rest of the decode
