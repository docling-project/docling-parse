"""The form XObject guard (5c part 1, L188 (1)), once through Python.

A form that draws itself, two forms that draw each other, and 9 nested forms (one over the cap of 8, Q104)
fail the page; such chains overflowed the stack before the guard. The parser and the editor run in a child
process, so a regression kills the child, not pytest. With the guard the failing page raises its category's error
(self and cycle: DamagedError, the deep chain: OverLimitError), the page before it arrives, and the
child exits normally. The fixtures are tests/conformance/form_*.pdf (make_fixtures.py form_pdf).
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
CONFORMANCE = REPO_ROOT / "tests" / "conformance"

CHILD = """
import sys
from docling_pdf import _native as dp

source = dp.Source.from_file(sys.argv[1])
parser = dp.Parser(threads=1)
doc = parser.load(source)
results = {r.page_number: r for r in parser.run([dp.PageRequest.all(doc)])}
editor = dp.PdfEditor(source=source)
try:
    editor.page(2)
    edited = "ok"
except dp.Error as exc:
    edited = type(exc).__name__
error = results[2].error
print(bool(results[1]), type(error).__name__, error.page_number, edited)
"""


def _run(name: str) -> list[str]:
    completed = subprocess.run(
        [sys.executable, "-c", CHILD, str(CONFORMANCE / name)],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert completed.returncode == 0, (
        f"the child exited with {completed.returncode} "
        f"(negative values are signals)\n{completed.stderr[-2000:]}"
    )
    return completed.stdout.split()


def test_form_drawing_itself_fails_the_page_as_damaged() -> None:
    assert _run("form_self.pdf") == ["True", "DamagedError", "2", "DamagedError"]


def test_form_cycle_fails_the_page_as_damaged() -> None:
    assert _run("form_cycle.pdf") == ["True", "DamagedError", "2", "DamagedError"]


def test_forms_deeper_than_the_cap_fail_the_page_as_over_limit() -> None:
    # page 1 draws 8 nested forms (the cap) and arrives; page 2 draws 9
    assert _run("form_deep.pdf") == ["True", "OverLimitError", "2", "OverLimitError"]
