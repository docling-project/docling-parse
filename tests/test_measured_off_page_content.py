"""Off-page cells in one pass: the speed limit moved out of test_unit_off_page_content.py (L349).

CI does not run them (it picks tests/test_unit_*.py); run them with `uv run pytest tests/test_measured_*.py`.
"""

import time

import docling_pdf as dp
from tests.pdf_builder import parse_page
from tests.test_unit_off_page_content import _page


def test_many_cells_outside_the_page_parse_in_linear_time():
    # About 100,000 character cells above the page. Erasing them one at a time
    # moved about 5 billion cells and took about a minute; one pass takes well
    # under a second.
    pdf = _page(40, 1_800)

    started = time.monotonic()
    page = parse_page(pdf)
    elapsed = time.monotonic() - started

    assert len(page.cells(dp.CellKind.line_cells)) == 40
    assert elapsed < 10.0, f"parsing took {elapsed:.1f} s"
