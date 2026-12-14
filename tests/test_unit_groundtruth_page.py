"""The format-2 parser groundtruth record (tests/groundtruth_page.py, step 5a.1) on small
synthetic records."""

import pytest

import tests.groundtruth_page as gp

CROP = [0.0, 0.0, 600.0, 800.0]  # eps = 8.0
EPS = 8.0
FILE = "doc.pdf.page_no_1.page.json"


def _cells(text, x0, x1):
    n = len(text)
    return {
        "r_x0": list(x0), "r_y0": [700.0] * n, "r_x1": list(x1), "r_y1": [700.0] * n,
        "r_x2": list(x1), "r_y2": [712.25] * n, "r_x3": list(x0), "r_y3": [712.25] * n,
        "text": text, "font_key": ["/F1"] * n, "font_name": ["/Helv"] * n,
        "widget": [False] * n, "rendering_mode": [0, -1][:n],
        "left_to_right": [True, False][:n],
    }  # fmt: skip


def _record():
    """A small format-2 record: two chars and words, one line, one shape, two images,
    a widget and two links (one without a uri)."""
    return {
        "format": 2,
        "crop": list(CROP),
        "char_cells": _cells(["Hello", "world"], [10.0, 40.0], [30.5, 60.5]),
        "word_cells": _cells(["Hello", "world"], [10.0, 40.0], [30.5, 60.5]),
        "line_cells": _cells(["Hello world"], [10.0], [30.5]),
        "shapes": {
            "x": [[0.0, 100.0, 100.0]], "y": [[0.0, 0.0, 50.0]],
            "has_graphics_state": [True], "line_width": [1.0], "miter_limit": [10.0],
            "line_cap": [0], "line_join": [1], "dash_phase": [0.0], "flatness": [1.0],
            "dash_array": [[3.0, 1.5]],
            "rgb_stroking_r": [0], "rgb_stroking_g": [0], "rgb_stroking_b": [0],
            "rgb_filling_r": [255], "rgb_filling_g": [128], "rgb_filling_b": [0],
        },
        "images": {
            "x0": [100.0, 300.0], "y0": [100.0, 100.0],
            "x1": [200.0, 400.0], "y1": [150.0, 150.0],
        },
        "widgets": {
            "x0": [50.0], "y0": [50.0], "x1": [150.0], "y1": [70.0],
            "text": ["value"], "description": [""], "field_name": ["name"],
            "field_type": ["/Tx"], "appearance_state": [""], "field_flags": [2],
        },
        "hyperlinks": {
            "x0": [10.0, 10.0], "y0": [10.0, 30.0], "x1": [90.0, 90.0], "y1": [20.0, 40.0],
            "uri": ["https://example.com/", ""],
        },
    }  # fmt: skip


def test_write_load_round_trip(tmp_path):
    record = _record()
    record["char_cells"]["r_x0"][0] = 10.00049  # rounded to 3 digits on write
    record["hyperlinks"]["uri"][0] = "https://example.com"  # normalised on write
    gp.write_page_record(tmp_path / FILE, record)
    assert gp.load_page_record(tmp_path / FILE) == _record()
    assert gp.verify_page(_record(), _record(), FILE) == []


def test_load_refuses_another_format(tmp_path):
    gp.dump_groundtruth_json(tmp_path / FILE, {"format": 1})
    with pytest.raises(ValueError, match="format 1"):
        gp.load_page_record(tmp_path / FILE)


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
        # seen in the dataset: the "/" before a query, a space in the path, a NUL at the end
        ("http://a.com/?q=%2F", "http://a.com?q=%2F", True),
        ("http://a.com/x.aspx%20(", "http://a.com/x.aspx (", True),
        ("mailto:a@b.edu", "mailto:a@b.edu\x00", True),
    ],
)
def test_comparator_normalises_the_predicted_uri(truth, raw, ok):
    true, pred = _record(), _record()
    true["hyperlinks"]["uri"][0] = truth
    pred["hyperlinks"]["uri"][0] = raw
    assert (gp.verify_page(true, pred, FILE) == []) is ok


# pydantic's str(AnyUrl(raw)) for each (Q174: normalize_uri replaces it)
@pytest.mark.parametrize(
    "raw, expected",
    [
        ("HTTPS://Example.COM/Path?Q=1#F", "https://example.com/Path?Q=1#F"),
        ("  http://a.com  ", "http://a.com/"),
        ("HTTP://a.com/x\tY\n", "http://a.com/xY"),
        ("http:a.com", "http://a.com/"),
        ("http:\\\\a.com\\b", "http://a.com/b"),
        ("http://a.com#", "http://a.com/#"),
        ("http://a.com:080/x", "http://a.com/x"),
        ("https://a.com:443", "https://a.com/"),
        ("http://a.com:8080", "http://a.com:8080/"),
        ("http://a.com:/", "http://a.com/"),
        ("http://a.com/./b/../c/%2e/%2E%2e/d", "http://a.com/d"),
        ("http://a.com/b/.", "http://a.com/b/"),
        ("http://a.com/a^b`c{d}e|f", "http://a.com/a^b%60c%7Bd%7De|f"),
        ("http://a.com/?a`{}'\"<>", "http://a.com/?a`{}%27%22%3C%3E"),
        ("http://a.com/#a`{}'\"<> j", "http://a.com/#a%60{}'%22%3C%3E%20j"),
        ("http://a.com/ä?ä#ä", "http://a.com/%C3%A4?%C3%A4#%C3%A4"),
        ("http://a.com/%zz%41", "http://a.com/%zz%41"),
        ("http://1.2.3.4/", "http://1.2.3.4/"),
        ("mailto:a b?x y#z w", "mailto:a b?x%20y#z%20w"),
        ("mailto:ä", "mailto:%C3%A4"),
        ("javascript:alert(1)", "javascript:alert(1)"),
        # pydantic refuses these, so they stay as they are
        ("http://a.com:99999/", "http://a.com:99999/"),
        ("http://", "http://"),
        ("http://a b.com/", "http://a b.com/"),
        ("1a:b", "1a:b"),
    ],
)
def test_normalize_uri(raw, expected):
    assert gp.normalize_uri(raw) == expected


@pytest.mark.parametrize(
    "raw", ["http://u:p@a.com/", "http://ä.com/", "http://01.2.3.4/", "file:///x"]
)
def test_normalize_uri_refuses_what_it_does_not_model(raw):
    with pytest.raises(ValueError, match="does not model"):
        gp.normalize_uri(raw)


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
