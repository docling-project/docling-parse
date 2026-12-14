"""The format-2 parser groundtruth record (tests/groundtruth_page.py, step 5a.1) on small
synthetic records."""

import copy

import pytest

import tests.groundtruth_page as gp

CROP = [0.0, 0.0, 600.0, 800.0]  # eps = 8.0
EPS = 8.0
FILE = "doc.pdf.page_no_1.page.json"


def _rect(x0, y0, x1, y1):
    return dict(
        r_x0=x0, r_y0=y0, r_x1=x1, r_y1=y0, r_x2=x1, r_y2=y1, r_x3=x0, r_y3=y1,
        coord_origin="BOTTOMLEFT",
    )  # fmt: skip


def _cell(i, text, x):
    return {
        "index": i, "rgba": {"r": 0, "g": 0, "b": 0, "a": 255},
        "rect": _rect(x, 700.0, x + 20.5, 712.25), "text": text, "orig": text,
        "text_direction": "left_to_right", "confidence": 1.0, "from_ocr": False,
        "rendering_mode": 0, "widget": False, "font_key": "/F1", "font_name": "/Helv",
    }  # fmt: skip


def _old_page():
    """An old SegmentedPdfPage dict, as today's .py.json.gz files hold it."""
    box = {"l": 0.0, "t": 800.0, "r": 600.0, "b": 0.0, "coord_origin": "BOTTOMLEFT"}
    cells = [_cell(0, "Hello", 10.0), _cell(1, "world", 40.0)]
    cells[1].update(text_direction="right_to_left", rendering_mode=-1)
    return {
        "dimension": {
            "angle": 0.0, "rect": _rect(0.0, 0.0, 600.0, 800.0),
            "boundary_type": "crop_box",
            **{f"{b}_bbox": dict(box) for b in ("art", "bleed", "crop", "media", "trim")},
        },
        "bitmap_resources": [
            {"index": 0, "rect": _rect(100.0, 100.0, 200.0, 150.0), "mode": "placeholder"},
            {"index": 1, "rect": _rect(300.0, 100.0, 400.0, 150.0), "mode": "embedded",
             "image": {"mimetype": "image/png", "dpi": 72, "size": {"width": 1.0,
                       "height": 1.0}, "uri": "data:image/png;base64,iVBORw0KGgo="}},
        ],
        "char_cells": cells, "word_cells": copy.deepcopy(cells),
        "textline_cells": [_cell(0, "Hello world", 10.0)],
        "has_chars": True, "has_words": True, "has_lines": True,
        "widgets": [
            {"index": 0, "rect": _rect(50.0, 50.0, 150.0, 70.0),
             "widget_field_name": "name", "widget_field_type": "/Tx",
             "widget_field_flags": 2, "widget_text": "value"},
        ],
        "hyperlinks": [
            {"index": 0, "rect": _rect(10.0, 10.0, 90.0, 20.0),
             "uri": "https://example.com/"},
            {"index": 1, "rect": _rect(10.0, 30.0, 90.0, 40.0)},
        ],
        "lines": [],
        "shapes": [
            {"index": 0, "parent_id": 0, "points": [[0.0, 0.0], [100.0, 0.0], [100.0, 50.0]],
             "coord_origin": "BOTTOMLEFT", "has_graphics_state": True, "line_width": 1.0,
             "miter_limit": 10.0, "line_cap": 0, "line_join": 1, "dash_phase": 0.0,
             "dash_array": [3.0, 1.5], "flatness": 1.0,
             "rgb_stroking": {"r": 0, "g": 0, "b": 0, "a": 255},
             "rgb_filling": {"r": 255, "g": 128, "b": 0, "a": 255}},
        ],
    }  # fmt: skip


def _record():
    return gp.convert_page(_old_page())[0]


# --- converter ---------------------------------------------------------------------


def test_convert_round_trip(tmp_path):
    old = _old_page()
    record, mapped = gp.convert_page(copy.deepcopy(old))
    assert record["format"] == 2 and record["crop"] == CROP
    assert record["line_cells"]["text"] == ["Hello world"]
    assert record["char_cells"]["r_x2"] == [30.5, 60.5]
    assert record["char_cells"]["rendering_mode"] == [0, -1]
    assert record["char_cells"]["left_to_right"] == [True, False]
    assert record["shapes"]["x"] == [[0.0, 100.0, 100.0]]
    assert record["shapes"]["dash_array"] == [[3.0, 1.5]]
    assert record["shapes"]["rgb_filling_g"] == [128]
    assert record["images"]["x1"] == [200.0, 400.0]
    # the bitmap data is dropped (L147)
    assert sorted(record["images"]) == sorted(gp.BOX)
    assert record["widgets"]["description"] == [""]
    assert record["widgets"]["field_flags"] == [2]
    assert record["hyperlinks"]["uri"] == ["https://example.com/", ""]
    # absent strings -> "" is counted (L143 (3))
    assert mapped == {
        "widgets.description": 1, "widgets.appearance_state": 1, "hyperlinks.uri": 1,
    }  # fmt: skip

    gp.write_page_record(tmp_path / FILE, record)
    assert gp.load_page_record(tmp_path / FILE) == record
    assert gp.verify_page(record, record, FILE) == []


def test_load_refuses_another_format(tmp_path):
    gp.dump_groundtruth_json(tmp_path / FILE, {"format": 1})
    with pytest.raises(ValueError, match="format 1"):
        gp.load_page_record(tmp_path / FILE)


def _set(path, value):
    def mutate(old):
        *parents, last = path
        target = old
        for key in parents:
            target = target[key]
        target[last] = value

    return mutate


REFUSALS = {
    "cell rgba": (
        _set(("word_cells", 1, "rgba"), {"r": 1, "g": 0, "b": 0, "a": 255}),
        "word_cells[1].rgba",
    ),
    "cell orig": (_set(("char_cells", 0, "orig"), "Hallo"), "char_cells[0].orig"),
    "cell index": (_set(("textline_cells", 0, "index"), 3), "line_cells[0].index"),
    "shape index": (_set(("shapes", 0, "index"), 1), "shapes[0].index"),
    "shape parent_id": (_set(("shapes", 0, "parent_id"), 2), "shapes[0].parent_id"),
    "bitmap index": (_set(("bitmap_resources", 1, "index"), 0), "images[1].index"),
    "bitmap polygon": (
        _set(("bitmap_resources", 0, "rect", "r_x1"), 201.0),
        "images[0].rect is not an axis rectangle",
    ),
    "widget polygon": (
        _set(("widgets", 0, "rect", "r_y3"), 71.0),
        "widgets[0].rect is not an axis rectangle",
    ),
    "link polygon": (
        _set(("hyperlinks", 1, "rect", "r_y1"), 31.0),
        "hyperlinks[1].rect is not an axis rectangle",
    ),
    "widget index": (_set(("widgets", 0, "index"), 1), "widgets[0].index"),
    "link index": (_set(("hyperlinks", 1, "index"), 0), "hyperlinks[1].index"),
    "empty uri": (_set(("hyperlinks", 0, "uri"), ""), "hyperlinks.uri holds"),
    "empty widget text": (_set(("widgets", 0, "widget_text"), ""), "widgets.text"),
    "unknown key": (
        _set(("shapes", 0, "rgba"), {"r": 0}),
        "shapes[0]: unknown keys ['rgba']",
    ),
    "page image": (_set(("image",), {"uri": "data:"}), "page: unknown keys ['image']"),
    "bitmap uri": (
        _set(("bitmap_resources", 0, "uri"), "data:image/png;base64,"),
        "images[0]: unknown keys ['uri']",
    ),
    "lines": (_set(("lines",), [{"x": 1}]), "page: non-empty lines"),
    "text direction": (
        _set(("word_cells", 0, "text_direction"), "unspecified"),
        "word_cells[0].text_direction is 'unspecified'",
    ),
    "missing key": (lambda old: old["char_cells"][0].pop("font_key"), "font_key"),
}


@pytest.mark.parametrize("name", REFUSALS)
def test_convert_refuses(name):
    mutate, expected = REFUSALS[name]
    old = _old_page()
    mutate(old)
    with pytest.raises(gp.ConversionError) as info:
        gp.convert_page(old)
    assert any(expected in p for p in info.value.problems), info.value.problems


def test_convert_lists_every_problem():
    old = _old_page()
    old["char_cells"][1]["orig"] = "x"
    old["hyperlinks"][0]["rect"]["r_x3"] = 11.0
    with pytest.raises(gp.ConversionError) as info:
        gp.convert_page(old)
    assert len(info.value.problems) == 2, info.value.problems


def test_export_textlines():
    record = _record()
    assert gp.export_textlines(record["char_cells"]) == (
        "(010.00, 700.00) (030.50, 700.00) (030.50, 712.25) (010.00, 712.25)        /F1 Hello"
        "\t<|special_separator|>\n"
        "(040.00, 700.00) (060.50, 700.00) (060.50, 712.25) (040.00, 712.25)        /F1 world"
    )
    assert gp.export_textlines({f: [] for f in record["char_cells"]}) == ""


# --- comparator --------------------------------------------------------------------

# (table, column, row, item in a nested column or None, cell-kind part or "tables")
TOLERANT = [
    *(("char_cells", f, 1, None, "char_cells") for f in gp.RECT),
    ("word_cells", "r_x0", 0, None, "word_cells"),
    ("line_cells", "r_y3", 0, None, "line_cells"),
    *(("images", f, 1, None, "tables") for f in gp.BOX),
    ("shapes", "x", 0, 2, "tables"),
    ("shapes", "y", 0, 1, "tables"),
    ("shapes", "line_width", 0, None, "tables"),
    ("shapes", "miter_limit", 0, None, "tables"),
    ("shapes", "dash_phase", 0, None, "tables"),
    ("shapes", "dash_array", 0, 1, "tables"),
    ("shapes", "flatness", 0, None, "tables"),
    *(("widgets", f, 0, None, "tables") for f in gp.BOX),
    *(("hyperlinks", f, 1, None, "tables") for f in gp.BOX),
]


def _moved(table, column, row, item, delta):
    pred = _record()
    values = pred[table][column]
    if item is None:
        values[row] += delta
    else:
        values[row][item] += delta
    return pred


@pytest.mark.parametrize("table, column, row, item, part", TOLERANT)
def test_comparator_eps_is_strict_and_from_the_truth(table, column, row, item, part):
    true = _record()
    assert (
        gp.verify_page(true, _moved(table, column, row, item, 0.99 * EPS), FILE) == []
    )
    assert (
        gp.verify_page(true, _moved(table, column, row, item, -0.99 * EPS), FILE) == []
    )
    failures = gp.verify_page(true, _moved(table, column, row, item, 1.01 * EPS), FILE)
    assert [p for p, _ in failures] == [part]
    # eps comes from the truth's crop box, not the prediction's
    pred = _moved(table, column, row, item, 0.99 * EPS)
    pred["crop"] = [0.0, 0.0, 6000.0, 8000.0]
    assert gp.verify_page(true, pred, FILE) == []
    true["crop"] = [0.0, 0.0, 300.0, 100.0]  # eps 3.0
    assert [p for p, _ in gp.verify_page(true, pred, FILE)] == [part]


EXACT = [
    ("char_cells", "font_key", 0, "/F2", "char_cells"),
    ("word_cells", "font_name", 1, "/Times", "word_cells"),
    ("line_cells", "widget", 0, True, "line_cells"),
    ("char_cells", "rendering_mode", 1, 3, "char_cells"),
    ("word_cells", "rendering_mode", 0, -1, "word_cells"),
    ("char_cells", "left_to_right", 0, False, "char_cells"),
    ("word_cells", "left_to_right", 1, True, "word_cells"),
    ("shapes", "has_graphics_state", 0, False, "tables"),
    ("shapes", "line_cap", 0, 1, "tables"),
    ("shapes", "line_join", 0, 0, "tables"),
    *(("shapes", f, 0, 7, "tables") for f in gp.RGB),
    *(("widgets", f, 0, "x", "tables") for f in gp.WIDGET_TEXT),
    ("widgets", "field_flags", 0, 0, "tables"),
    ("hyperlinks", "uri", 0, "https://example.org", "tables"),
]


@pytest.mark.parametrize("table, column, row, value, part", EXACT)
def test_comparator_exact_fields(table, column, row, value, part):
    pred = _record()
    pred[table][column][row] = value
    assert [p for p, _ in gp.verify_page(_record(), pred, FILE)] == [part]


@pytest.mark.parametrize("table", ["images", "shapes", "widgets", "hyperlinks"])
def test_comparator_counts(table):
    pred = _record()
    pred[table] = {f: v[:-1] for f, v in pred[table].items()}
    failures = gp.verify_page(_record(), pred, FILE)
    assert [p for p, _ in failures] == ["tables"]


def test_comparator_shape_point_and_dash_counts():
    for column in ("x", "dash_array"):
        pred = _record()
        pred["shapes"][column][0].append(0.0)
        assert [p for p, _ in gp.verify_page(_record(), pred, FILE)] == ["tables"]


def test_comparator_normalises_whitespace_only():
    pred = _record()
    pred["line_cells"]["text"] = ["  Hello \t\n world "]
    assert gp.verify_page(_record(), pred, FILE) == []
    pred["line_cells"]["text"] = ["Hello World"]
    failures = gp.verify_page(_record(), pred, FILE)
    assert failures == [
        (
            "line_cells",
            f"true_cell.text == pred_cell.text => Hello world == Hello World for {FILE}",
        )
    ]


@pytest.mark.parametrize(
    "truth, raw, ok",
    [
        ("https://example.com/", "https://example.com", True),  # pydantic adds the "/"
        ("https://example.com/", "https://example.com/", True),
        ("https://example.com/a%20b", "https://example.com/a b", True),
        ("http://example.com/", "HTTP://EXAMPLE.com", True),
        ("#page=2", "#page=2", True),  # not a URL: compared as the string
        ("", "", True),  # no uri on either side
        ("https://example.com/", "", False),
        ("https://example.com/", "https://example.org", False),
    ],
)
def test_comparator_normalises_the_predicted_uri(truth, raw, ok):
    true, pred = _record(), _record()
    true["hyperlinks"]["uri"][0] = truth
    pred["hyperlinks"]["uri"][0] = raw
    assert (gp.verify_page(true, pred, FILE) == []) is ok


def test_cell_count_mismatch_is_described(tmp_path, monkeypatch):
    monkeypatch.setattr(gp, "PARSER_GROUNDTRUTH_DELTA_DIR", tmp_path)
    monkeypatch.delenv("PYTEST_XDIST_WORKER", raising=False)
    pred = _record()
    cells = pred["char_cells"]
    for f in cells:
        cells[f].append(cells[f][0])  # a duplicate of the first cell
    (part, message), *rest = gp.verify_page(_record(), pred, FILE)
    assert part == "char_cells" and rest == []
    delta = tmp_path / f"{FILE}.cells.delta.txt"
    assert message == (
        f"len(true_cells)==len(pred_cells) => 2 == 3 for {FILE}: "
        "1 cell(s) only in pred (1 of them duplicates of an existing cell), "
        f"0 only in true, first divergence at index 2; see {delta}"
    )
    text = delta.read_text()
    assert (
        "only in pred (1 cells, by (x0, y0, text)):\n  1 x (10.0, 700.0, 'Hello')"
        in text
    )
    assert "fonts (pred): {'/F1': 3}" in text


def test_qpdf11_exception(monkeypatch):
    # the RHEL job sets it for the whole run
    monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)
    true = _record()
    pred = _record()
    for f, v in pred["hyperlinks"].items():
        v.append("https://riverpublishers.com" if f == "uri" else 0.0)
    name = "annots_01.pdf.page_no_1.page.json"
    assert [p for p, _ in gp.verify_page(true, pred, name)] == ["tables"]
    monkeypatch.setenv("DOCLING_PDF_TEST_SYSTEM_QPDF", "11")
    assert gp.verify_page(true, pred, name) == []
    assert [p for p, _ in gp.verify_page(true, _record(), name)] == ["tables"]
    assert [p for p, _ in gp.verify_page(true, pred, FILE)] == ["tables"]


def test_order_annotation_boxes():
    """The dataset build orders reversed widget and link boxes and lists each (L272)."""
    record = {
        "widgets": {"x0": [449.441, 1.0], "y0": [77.0959, 2.0],
                    "x1": [559.899, 3.0], "y1": [63.058, 4.0], "text": ["a", "b"]},
        "hyperlinks": {"x0": [9.0], "y0": [572.405], "x1": [5.0], "y1": [559.04],
                       "uri": ["u"]},
    }  # fmt: skip
    changes = gp.order_annotation_boxes(record)
    assert record["widgets"] == {
        "x0": [449.441, 1.0], "y0": [63.058, 2.0],
        "x1": [559.899, 3.0], "y1": [77.0959, 4.0], "text": ["a", "b"],
    }  # fmt: skip
    assert record["hyperlinks"] == {
        "x0": [5.0], "y0": [559.04], "x1": [9.0], "y1": [572.405], "uri": ["u"],
    }  # fmt: skip
    assert changes == [
        {"table": "widgets", "index": 0,
         "before": [449.441, 77.0959, 559.899, 63.058],
         "after": [449.441, 63.058, 559.899, 77.0959]},
        {"table": "hyperlinks", "index": 0,
         "before": [9.0, 572.405, 5.0, 559.04], "after": [5.0, 559.04, 9.0, 572.405]},
    ]  # fmt: skip
    assert gp.order_annotation_boxes(record) == []
