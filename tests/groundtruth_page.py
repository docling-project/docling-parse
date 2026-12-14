"""The parser groundtruth page record (format 2), without docling-core (step 5a.1).

One record per page, columnar, the columns named as the public `docling_pdf` API names
them, holding what the old `SegmentedPdfPage` comparator compares
(`test_regression_parse.py` `verify_SegmentedPdfPage`) plus each cell's rendering mode and
text direction (format 2, step 5c part 3, L231 (4)), nothing else:

    {"format": 2,
     "crop": [x0, y0, x1, y1],                 # the eps basis
     "char_cells" | "word_cells" | "line_cells":
         {"r_x0" ... "r_y3", "text", "font_key", "font_name", "widget",
          "rendering_mode", "left_to_right"},
     "shapes": {"x", "y", "has_graphics_state", "line_width", "miter_limit", "line_cap",
                "line_join", "dash_phase", "dash_array", "flatness",
                "rgb_stroking_r/g/b", "rgb_filling_r/g/b"},
     "images": {"x0", "y0", "x1", "y1"},       # visible rows; the visible box if any
     "widgets": {"x0" ... "y1", "text", "description", "field_name", "field_type",
                 "field_flags", "appearance_state"},
     "hyperlinks": {"x0" ... "y1", "uri"}}

Absent strings are "" (L143 (3)). The records were converted once from the old
`SegmentedPdfPage` files (5a.2, L140, L147) into the dataset revision of L354;
`record_from_page` writes new ones.

File names: a record is `<doc>.page_no_<n>.page.json` (`.gz` on disk, as `groundtruth_io`
writes it); the textline exports keep their old names,
`<doc>.page_no_<n>.py.json.{char,word,line}.txt`.
"""

from __future__ import annotations

import ipaddress
import os
import re
from collections import Counter
from typing import Any

from tests.data_utils import PARSER_GROUNDTRUTH_DELTA_DIR
from tests.groundtruth_io import (
    StrPath,
    _round_floats,
    dump_groundtruth_json,
    load_groundtruth_json,
)

FORMAT = 2
RECORD_SUFFIX = ".page.json"
TEXTLINE_SEPARATOR = "\t<|special_separator|>\n"
CELL_KINDS = ("char_cells", "word_cells", "line_cells")
RECT = ["r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3"]
BOX = ["x0", "y0", "x1", "y1"]
SHAPE_SCALARS = [
    *("has_graphics_state", "line_width", "miter_limit", "line_cap", "line_join"),
    *("dash_phase", "flatness"),
]
RGB = [f"rgb_{side}_{c}" for side in ("stroking", "filling") for c in "rgb"]
WIDGET_TEXT = ["text", "description", "field_name", "field_type", "appearance_state"]

_SCHEME = re.compile(r"[A-Za-z][A-Za-z0-9+.-]*")
_DEFAULT_PORTS = {"http": "80", "https": "443", "ws": "80", "wss": "443", "ftp": "21"}
# WHATWG percent-encode sets, beyond the C0 controls, space and non-ASCII
_PATH_SET = frozenset(' "#<>?`{}')
_QUERY_SET = frozenset(" \"#<>'")  # special schemes; the others leave "'"
_FRAGMENT_SET = frozenset(' "<>`')


def _encode(text: str, extra: frozenset | str) -> str:
    return "".join(
        "".join(f"%{b:02X}" for b in ch.encode())
        if ch < " " or ch > "~" or ch in extra
        else ch
        for ch in text
    )


def _split_tail(rest: str, extra: frozenset | str, query_set: frozenset | str) -> str:
    """rest = path?query#fragment, each part encoded with its set."""
    rest, hash_, fragment = rest.partition("#")
    path, question, query = rest.partition("?")
    return (
        _encode(path, extra)
        + question
        + _encode(query, query_set)
        + hash_
        + _encode(fragment, _FRAGMENT_SET)
    )


def _dot_segments(path: str) -> str:
    out: list[str] = []
    segments = path.split("/")[1:]
    for k, seg in enumerate(segments):
        last = k == len(segments) - 1
        low = seg.lower()
        if low in ("..", ".%2e", "%2e.", "%2e%2e"):
            if out:
                out.pop()
            if last:
                out.append("")
        elif low in (".", "%2e"):
            if last:
                out.append("")
        else:
            out.append(seg)
    return "/" + "/".join(out)


def normalize_uri(uri: str) -> str:
    """The link uri as the old comparator saw it (L141, Q174): what pydantic's
    `str(AnyUrl(uri))` gives (the WHATWG URL rules), and the string unchanged where
    pydantic refuses it. docling-core's `PdfHyperlink.uri` ran that as its "before"
    validator, so the stored references hold this form. `""` and addresses with no
    scheme (`#page=2`) stay as they are.

    shortcut: user names, IP-v6, non-ASCII or percent-encoded hosts, numeric hosts that
    are not a plain dotted quad, `file:` and non-special `scheme://` addresses raise
    ValueError (none in the dataset); model them when a reference needs one.
    """
    stripped = uri.strip("".join(map(chr, range(0x21))))
    text = stripped.replace("\t", "").replace("\n", "").replace("\r", "")
    scheme, colon, rest = text.partition(":")
    if not colon or not _SCHEME.fullmatch(scheme):
        return uri
    scheme = scheme.lower()

    if scheme == "file" or (scheme not in _DEFAULT_PORTS and rest.startswith("/")):
        raise ValueError(f"normalize_uri does not model this address: {uri!r}")
    if scheme not in _DEFAULT_PORTS:  # an opaque path, as mailto:
        return f"{scheme}:" + _split_tail(rest, "", ' "#<>')

    rest = rest.lstrip("/\\")
    end = min((i for i, ch in enumerate(rest) if ch in "/\\?#"), default=len(rest))
    authority, tail = rest[:end], rest[end:]
    host, _, port = authority.partition(":")
    host = host.lower()
    if not host or re.search(r"[\x00-\x20<>^|\x7f]", host):
        return uri  # pydantic: an empty host or a forbidden host character
    if "@" in authority or not re.fullmatch(r"[a-z0-9._-]+", host):
        raise ValueError(f"normalize_uri does not model this host: {uri!r}")
    last_label = host.rstrip(".").rsplit(".", 1)[-1]
    if re.fullmatch(r"[0-9]+|0x[0-9a-f]*", last_label):
        try:
            ipaddress.IPv4Address(host)  # a plain dotted quad stays as it is
        except ValueError:
            raise ValueError(
                f"normalize_uri does not model this host: {uri!r}"
            ) from None
    if port:
        if not port.isdigit() or int(port) > 65535:
            return uri  # pydantic: invalid port
        port = str(int(port))
    if port and port != _DEFAULT_PORTS[scheme]:
        host += f":{port}"

    if not tail or tail[0] in "?#":
        tail = "/" + tail
    path_end = min((i for i, ch in enumerate(tail) if ch in "?#"), default=len(tail))
    path = _dot_segments(tail[:path_end].replace("\\", "/"))
    return f"{scheme}://{host}" + _split_tail(
        path + tail[path_end:], _PATH_SET, _QUERY_SET
    )


def _rows(table: dict[str, list]) -> int:
    return len(next(iter(table.values())))


# --- writer and reader -------------------------------------------------------------


def record_from_page(page: Any) -> dict[str, Any]:
    """The record of a public `docling_pdf` page, as decoded for the regression
    (`keep_glyphs=True`, the crop box). Values unrounded and the uri raw, as a page under
    test; `write_page_record` rounds and normalises as today's writer does.
    """
    from docling_pdf import _native as dp

    crop = page.geometry.crop
    record: dict[str, Any] = {
        "format": FORMAT,
        "crop": [crop.x0, crop.y0, crop.x1, crop.y1],
    }
    for kind in CELL_KINDS:
        cells = page.cells(getattr(dp.CellKind, kind))
        record[kind] = {
            **{f: cells.column(f).tolist() for f in RECT},
            "text": cells.text(),
            "font_key": cells.font_key(),
            "font_name": cells.font_name(),
            "widget": [bool(v) for v in cells.column("widget").tolist()],
            "rendering_mode": cells.column("rendering_mode").tolist(),
            "left_to_right": [bool(v) for v in cells.column("left_to_right").tolist()],
        }

    shapes = page.shapes()
    record["shapes"] = {
        "x": [v.tolist() for v in shapes.x()],
        "y": [v.tolist() for v in shapes.y()],
        **{f: shapes.column(f).tolist() for f in SHAPE_SCALARS},
        "dash_array": [v.tolist() for v in shapes.dash_array()],
        **{f: shapes.column(f).tolist() for f in RGB},
    }
    record["shapes"]["has_graphics_state"] = [
        bool(v) for v in record["shapes"]["has_graphics_state"]
    ]

    images = page.images()
    col = {
        f: images.column(f).tolist()
        for f in [
            "is_visible",
            "has_visible_bbox",
            *BOX,
            *(f"visible_{b}" for b in BOX),
        ]
    }
    visible = [i for i, v in enumerate(col["is_visible"]) if v]
    record["images"] = {
        f: [
            col[f"visible_{f}" if col["has_visible_bbox"][i] else f][i] for i in visible
        ]
        for f in BOX
    }

    widgets = page.widgets()
    record["widgets"] = {
        **{f: widgets.column(f).tolist() for f in BOX},
        **{f: getattr(widgets, f)() for f in WIDGET_TEXT},
        "field_flags": widgets.column("field_flags").tolist(),
    }
    links = page.hyperlinks()
    record["hyperlinks"] = {
        **{f: links.column(f).tolist() for f in BOX},
        "uri": links.uri(),
    }
    return record


def write_page_record(path: StrPath, record: dict[str, Any]):
    """Write a record as today's writer writes truth: floats rounded to 3 digits and the
    uri as the old model stored it (normalised)."""
    out = _round_floats(record, ndigits=3)
    links = out["hyperlinks"]
    out["hyperlinks"] = {**links, "uri": [normalize_uri(u) for u in links["uri"]]}
    return dump_groundtruth_json(path, out)


def load_page_record(path: StrPath) -> dict[str, Any]:
    record = load_groundtruth_json(path)
    if record.get("format") != FORMAT:
        raise ValueError(f"{path}: format {record.get('format')!r}, expected {FORMAT}")
    return record


def export_textlines(cells: dict[str, list]) -> str:
    """One cell table as the old textline export file holds it: docling-core's
    `export_to_textlines(add_location=True, add_fontkey=True, add_fontname=False,
    add_text_direction=False)`, one line per cell, joined by TEXTLINE_SEPARATOR."""
    lines = []
    for i, text in enumerate(cells["text"]):
        location = "".join(
            f"({cells[f'r_x{k}'][i]:06.02f}, {cells[f'r_y{k}'][i]:06.02f}) "
            for k in range(4)
        )
        lines.append(f"{location}{cells['font_key'][i]:>10} {text}")
    return TEXTLINE_SEPARATOR.join(lines)


# --- comparator: a port of test_regression_parse.py verify_SegmentedPdfPage ---------


def normalize_text(text: str) -> str:
    """Replaces runs of whitespace with one space and strips the ends."""
    return re.sub(r"\s+", " ", text).strip()


def _delta_path(filename: str, unit: str) -> str:
    """Locate generated diagnostics outside the reference groundtruth tree."""
    directory = PARSER_GROUNDTRUTH_DELTA_DIR
    worker = os.getenv("PYTEST_XDIST_WORKER")
    if worker:
        directory = directory / worker
    directory.mkdir(parents=True, exist_ok=True)
    return os.fspath(directory / f"{os.path.basename(filename)}.{unit}.delta.txt")


def _verify_boxes(true: dict, pred: dict, i: int, eps: float) -> None:
    for f in ("x0", "x1"):
        assert abs(true[f][i] - pred[f][i]) < eps, (
            "abs(true_rect[l][0]-pred_rect[l][0])<eps"
        )
    for f in ("y0", "y1"):
        assert abs(true[f][i] - pred[f][i]) < eps, (
            "abs(true_rect[l][1]-pred_rect[l][1])<eps"
        )


def verify_bitmaps(true: dict, pred: dict, eps: float) -> bool:
    # compare the lengths through local variables: a bare `len(x) == len(y)` makes
    # pytest inline both collections into the assertion failure report
    len_true_bitmaps = _rows(true)
    len_pred_bitmaps = _rows(pred)
    assert len_true_bitmaps == len_pred_bitmaps, (
        "bitmap resource count mismatch: "
        f"expected {len_true_bitmaps}, got {len_pred_bitmaps}"
    )
    for i in range(len_true_bitmaps):
        _verify_boxes(true, pred, i, eps)
    return True


def _describe_cell_count_mismatch(true: dict, pred: dict, filename: str) -> str:
    """Dump a cell-count mismatch and return a one-line summary for the assert.

    Writes the full comparison under tests/data/groundtruth_delta/parser and keeps the
    assertion message short.
    """
    delta_path = _delta_path(filename, "cells")

    def keys(cells: dict) -> list[tuple]:
        return [
            (round(x, 2), round(y, 2), t)
            for x, y, t in zip(cells["r_x0"], cells["r_y0"], cells["text"])
        ]

    true_list, pred_list = keys(true), keys(pred)
    true_keys = Counter(true_list)
    pred_keys = Counter(pred_list)

    only_pred = pred_keys - true_keys
    only_true = true_keys - pred_keys

    lines = [
        f"file      : {filename}",
        f"true cells: {len(true_list)}",
        f"pred cells: {len(pred_list)}",
        "",
        f"fonts (true): {dict(Counter(true['font_key']))}",
        f"fonts (pred): {dict(Counter(pred['font_key']))}",
        "",
        f"only in pred ({sum(only_pred.values())} cells, by (x0, y0, text)):",
    ]
    lines += [f"  {count} x {item!r}" for item, count in only_pred.most_common(200)]
    lines += ["", f"only in true ({sum(only_true.values())} cells):"]
    lines += [f"  {count} x {item!r}" for item, count in only_true.most_common(200)]

    first_divergence = next(
        (i for i, (a, b) in enumerate(zip(true_list, pred_list)) if a != b),
        min(len(true_list), len(pred_list)),
    )
    lines += ["", f"first index where the sequences differ: {first_divergence}"]

    with open(delta_path, "w", encoding="utf-8") as fw:
        fw.write("\n".join(lines) + "\n")

    duplicated = sum(count for item, count in only_pred.items() if item in true_keys)

    return (
        f"{sum(only_pred.values())} cell(s) only in pred "
        f"({duplicated} of them duplicates of an existing cell), "
        f"{sum(only_true.values())} only in true, "
        f"first divergence at index {first_divergence}; see {delta_path}"
    )


def verify_cells(true: dict, pred: dict, eps: float, filename: str) -> bool:
    len_true_cells = _rows(true)
    len_pred_cells = _rows(pred)
    if len_true_cells != len_pred_cells:
        summary = _describe_cell_count_mismatch(true, pred, filename)
        raise AssertionError(
            f"len(true_cells)==len(pred_cells) => {len_true_cells} == "
            f"{len_pred_cells} for {filename}: {summary}"
        )

    for i in range(len_true_cells):
        true_text, pred_text = true["text"][i], pred["text"][i]
        assert normalize_text(true_text) == normalize_text(pred_text), (
            f"true_cell.text == pred_cell.text => {true_text} == {pred_text} for {filename}"
        )
        for point_idx in range(4):
            for axis, f in enumerate((f"r_x{point_idx}", f"r_y{point_idx}")):
                t, p = true[f][i], pred[f][i]
                assert abs(t - p) < eps, (
                    f"abs(true_rect[{point_idx}][{axis}]-pred_rect[{point_idx}][{axis}])<eps"
                    f" -> abs({t}-{p})<{eps} for {filename}"
                )
        for f in ("font_key", "font_name", "widget", "rendering_mode", "left_to_right"):
            assert true[f][i] == pred[f][i], (
                f"true_cell.{f} == pred_cell.{f} => {true[f][i]} == {pred[f][i]}"
                f" at cell {i} for {filename}"
            )
    return True


def verify_shapes(true: dict, pred: dict, eps: float) -> bool:
    len_true_shapes = _rows(true)
    len_pred_shapes = _rows(pred)
    assert len_true_shapes == len_pred_shapes, (
        f"len(true_shapes)==len(pred_shapes) => {len_true_shapes} == {len_pred_shapes}"
    )

    for i in range(len_true_shapes):
        true_x, true_y = true["x"][i], true["y"][i]
        pred_x, pred_y = pred["x"][i], pred["y"][i]
        len_true_points = len(true_x)
        len_pred_points = len(pred_x)
        assert len_true_points == len_pred_points, (
            f"len(true_points) == len(pred_points) => {len_true_points} == {len_pred_points}"
        )
        for j in range(len_true_points):
            assert abs(true_x[j] - pred_x[j]) < eps, (
                "abs(true_point[0]-pred_points[l][0])<eps"
            )
            assert abs(true_y[j] - pred_y[j]) < eps, (
                "abs(true_point[1]-pred_points[l][1])<eps"
            )

        assert true["has_graphics_state"][i] == pred["has_graphics_state"][i], (
            "true_shape.has_graphics_state == pred_shape.has_graphics_state"
        )
        for f in ("line_width", "miter_limit"):
            assert abs(true[f][i] - pred[f][i]) < eps, (
                f"abs(true_shape.{f} - pred_shape.{f}) < eps"
            )
        for f in ("line_cap", "line_join"):
            assert true[f][i] == pred[f][i], f"true_shape.{f} == pred_shape.{f}"
        assert abs(true["dash_phase"][i] - pred["dash_phase"][i]) < eps, (
            "abs(true_shape.dash_phase - pred_shape.dash_phase) < eps"
        )
        true_dashes, pred_dashes = true["dash_array"][i], pred["dash_array"][i]
        len_true_dashes = len(true_dashes)
        len_pred_dashes = len(pred_dashes)
        assert len_true_dashes == len_pred_dashes, (
            f"len(true_shape.dash_array) == len(pred_shape.dash_array) => "
            f"{len_true_dashes} == {len_pred_dashes}"
        )
        for j, true_dash in enumerate(true_dashes):
            assert abs(true_dash - pred_dashes[j]) < eps, (
                "abs(true_dash - pred_shape.dash_array[j]) < eps"
            )
        assert abs(true["flatness"][i] - pred["flatness"][i]) < eps, (
            "abs(true_shape.flatness - pred_shape.flatness) < eps"
        )
        for f in RGB:
            assert true[f][i] == pred[f][i], f"true_shape.{f} == pred_shape.{f}"
    return True


def verify_widgets(true: dict, pred: dict, eps: float) -> bool:
    len_true_widgets = _rows(true)
    len_pred_widgets = _rows(pred)
    assert len_true_widgets == len_pred_widgets, (
        f"len(true_widgets)==len(pred_widgets) => {len_true_widgets} == {len_pred_widgets}"
    )
    for i in range(len_true_widgets):
        _verify_boxes(true, pred, i, eps)
        for f in [*WIDGET_TEXT[:4], "field_flags", "appearance_state"]:
            assert true[f][i] == pred[f][i], (
                f"true_widget.widget_{f} == pred_widget.widget_{f}"
            )
    return True


def verify_hyperlinks(true: dict, pred: dict, eps: float) -> bool:
    len_true_hyperlinks = _rows(true)
    len_pred_hyperlinks = _rows(pred)
    assert len_true_hyperlinks == len_pred_hyperlinks, (
        f"len(true_hyperlinks)==len(pred_hyperlinks) => "
        f"{len_true_hyperlinks} == {len_pred_hyperlinks}"
    )
    for i in range(len_true_hyperlinks):
        _verify_boxes(true, pred, i, eps)
        assert true["uri"][i] == normalize_uri(pred["uri"][i]), (
            "true_hyperlink.uri == pred_hyperlink.uri"
        )
    return True


# Reviewed exceptions. The only one: the known difference of the system-library build
# (ledger L38), moved unchanged in behaviour from test_regression_parse.py (5a.3). With
# DOCLING_PDF_TEST_SYSTEM_QPDF=11 (set by the CentOS Stream 10 job), these documents must
# show exactly it: qpdf 11.8 keeps the link annotation (object 200001) that qpdf 12, which
# made the groundtruth, drops as an "impossibly large object id". Any other outcome fails,
# as xfail(strict=True) would.
QPDF11_EXTRA_HYPERLINK = {
    "annots_01.pdf": "https://riverpublishers.com/",
    "annots_02.pdf": "http://laurainthekitchen.com/",
}


def _expected_qpdf11_hyperlinks(true: dict, pred: dict, filename: str) -> dict | None:
    """The hyperlinks to compare against the groundtruth, or None if no exception applies."""
    document = os.path.basename(filename).split(".page_no_")[0]
    if os.getenv("DOCLING_PDF_TEST_SYSTEM_QPDF") != "11":
        return None
    if document not in QPDF11_EXTRA_HYPERLINK:
        return None
    n = _rows(true)
    extra = [normalize_uri(u) for u in pred["uri"][n:]]
    assert extra == [QPDF11_EXTRA_HYPERLINK[document]], (
        f"{document}: expected the known qpdf 11 difference (one extra hyperlink "
        f"{QPDF11_EXTRA_HYPERLINK[document]}), got {extra}"
    )
    return {f: v[:n] for f, v in pred.items()}


def verify_page(true: dict, pred: dict, filename: str) -> list[tuple[str, str]]:
    """Every failure of one page as (part, message): one per cell kind, as the old test
    reports them, and "tables" for the first failure among bitmaps, shapes, widgets and
    links, which are compared once per page (the old test compared them once per cell
    kind, scoping b4). Empty when the page matches. eps is 1/100 of the larger side of the
    truth's crop box, every "< eps" strict, as before."""
    x0, y0, x1, y1 = true["crop"]
    eps = max((x1 - x0) / 100.0, abs(y1 - y0) / 100.0)

    failures = []
    for kind in CELL_KINDS:
        try:
            verify_cells(true[kind], pred[kind], eps=eps, filename=filename)
        except Exception as exc:
            failures.append((kind, str(exc)))
    try:
        verify_bitmaps(true["images"], pred["images"], eps=eps)
        verify_shapes(true["shapes"], pred["shapes"], eps=eps)
        verify_widgets(true["widgets"], pred["widgets"], eps=eps)
        pred_links = _expected_qpdf11_hyperlinks(
            true["hyperlinks"], pred["hyperlinks"], filename
        )
        if pred_links is None:
            pred_links = pred["hyperlinks"]
        verify_hyperlinks(true["hyperlinks"], pred_links, eps=eps)
    except Exception as exc:
        failures.append(("tables", str(exc)))
    return failures
