"""The parse comparator of tests/test_regression_parse.py (docling-parse 7.29.1's) on a
small SegmentedPdfPage: equal pages pass, each compared difference fails, and the
docling-pdf additions (reversed annotation boxes, the qpdf 11 exception) hold."""

import pytest
from docling_core.types.doc.page import SegmentedPdfPage

from tests.test_regression_parse import verify_SegmentedPdfPage

FILE = "doc.pdf.page_no_1.py.json"
BOX = {"l": 0.0, "b": 0.0, "r": 600.0, "t": 800.0}  # eps = 8.0


def _rect(x0, y0, x1, y1):
    return {
        "r_x0": x0, "r_y0": y0, "r_x1": x1, "r_y1": y0,
        "r_x2": x1, "r_y2": y1, "r_x3": x0, "r_y3": y1,
    }  # fmt: skip


def _cell(i, text, x0):
    return {
        "index": i, "rect": _rect(x0, 700.0, x0 + 20.0, 712.0), "text": text,
        "orig": text, "text_direction": "left_to_right", "rendering_mode": 0,
        "widget": False, "font_key": "/F1", "font_name": "/Helv",
    }  # fmt: skip


def _page() -> SegmentedPdfPage:
    cells = [_cell(0, "Hello", 10.0), _cell(1, "world", 40.0)]
    return SegmentedPdfPage.model_validate(
        {
            "dimension": {
                "angle": 0.0, "rect": _rect(0.0, 0.0, 600.0, 800.0),
                "boundary_type": "crop_box", "art_bbox": BOX, "bleed_bbox": BOX,
                "crop_bbox": BOX, "media_bbox": BOX, "trim_bbox": BOX,
            },
            "char_cells": cells, "word_cells": cells, "textline_cells": cells[:1],
            "bitmap_resources": [{"index": 0, "rect": _rect(100.0, 100.0, 200.0, 150.0)}],
            "shapes": [{
                "index": 0, "parent_id": 0, "points": [[0.0, 0.0], [100.0, 50.0]],
                "has_graphics_state": True, "line_width": 1.0, "dash_array": [3.0],
                "rgb_filling": {"r": 255, "g": 128, "b": 0},
            }],
            "widgets": [{
                "index": 0, "rect": _rect(50.0, 50.0, 150.0, 70.0),
                "widget_text": "value", "widget_field_flags": 2,
            }],
            "hyperlinks": [{
                "index": 0, "rect": _rect(10.0, 10.0, 90.0, 20.0),
                "uri": "https://example.com",
            }],
        }
    )  # fmt: skip


def test_equal_pages_pass():
    verify_SegmentedPdfPage(_page(), _page(), filename=FILE)


def _set(path: str, value):
    def change(page):
        *parents, last = path.split(".")
        obj = page
        for name in parents:
            obj = obj[int(name)] if name.isdigit() else getattr(obj, name)
        setattr(obj, last, value)

    return change


@pytest.mark.parametrize(
    "change",
    [
        _set("char_cells.1.text", "word"),
        _set("char_cells.1.rect.r_y2", 720.0),  # 8.0 off: eps is strict
        _set("word_cells.0.font_key", "/F2"),
        _set("word_cells.0.font_name", "/Times"),
        _set("textline_cells.0.widget", True),
        _set("char_cells.0.rendering_mode", 3),
        _set("char_cells.0.text_direction", "right_to_left"),
        _set("bitmap_resources.0.rect.r_x2", 300.0),
        _set("shapes.0.line_width", 9.5),
        _set("shapes.0.dash_array", [3.0, 1.0]),
        _set("shapes.0.rgb_filling.g", 129),
        _set("widgets.0.widget_text", "other"),
        _set("widgets.0.widget_field_flags", 0),
        _set("hyperlinks.0.uri", "https://example.org/"),
        lambda page: page.shapes.clear(),
    ],
)
def test_each_difference_fails(change):
    pred = _page()
    change(pred)
    with pytest.raises(AssertionError):
        verify_SegmentedPdfPage(_page(), pred, filename=FILE)


def test_within_eps_passes():
    pred = _page()
    pred.char_cells[1].rect.r_y2 += 7.9
    verify_SegmentedPdfPage(_page(), pred, filename=FILE)


def test_reversed_annotation_box_in_the_truth():
    """A stored /Rect with its corners reversed equals the ordered box docling-pdf
    reports (L211, L212, L272); a different box still fails."""
    true = _page()
    true.widgets[0].rect = true.widgets[0].rect.model_validate(
        _rect(150.0, 70.0, 50.0, 50.0)
    )
    true.hyperlinks[0].rect = true.hyperlinks[0].rect.model_validate(
        _rect(10.0, 20.0, 90.0, 10.0)
    )
    verify_SegmentedPdfPage(true, _page(), filename=FILE)
    pred = _page()
    pred.widgets[0].rect.r_x1 = pred.widgets[0].rect.r_x2 = 160.0
    with pytest.raises(AssertionError):
        verify_SegmentedPdfPage(true, pred, filename=FILE)


def test_qpdf11_exception(monkeypatch):
    # the RHEL job sets it for the whole run
    monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)
    pred = _page()
    extra = pred.hyperlinks[0].model_copy(
        update={"index": 1, "uri": "https://riverpublishers.com/"}
    )
    pred.hyperlinks.append(extra)
    name = "annots_01.pdf.page_no_1.py.json"
    with pytest.raises(AssertionError):
        verify_SegmentedPdfPage(_page(), pred, filename=name)
    monkeypatch.setenv("DOCLING_PDF_TEST_SYSTEM_QPDF", "11")
    verify_SegmentedPdfPage(_page(), pred, filename=name)
    with pytest.raises(AssertionError, match="known qpdf 11 difference"):
        verify_SegmentedPdfPage(_page(), _page(), filename=name)
    with pytest.raises(AssertionError):
        verify_SegmentedPdfPage(_page(), pred, filename=FILE)
