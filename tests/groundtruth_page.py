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

Absent strings are "" (the old files omit them, L143 (3)). Dropped from the old files after
a check that they hold the placeholder the legacy builder writes (L140): cell `rgba`,
`orig`, every `index`, shape `parent_id`. Cell `rendering_mode` is copied as is and
`text_direction` becomes `left_to_right` ("left_to_right" true, "right_to_left" false, any
other value refused). Dropped unchecked because nothing compares them: the other
`dimension` boxes, `has_*`, the empty `lines`, cell `confidence`, `from_ocr`, shape
`coord_origin` and colour alpha; and
the embedded bitmap data, bitmap `mode` and `image` (L147, superseding L144: the public API
cannot reproduce it and nothing compares it). A page-level `image` or a bitmap `uri` is
still refused (unseen keys).

File names (5a.2): a record is `<doc>.page_no_<n>.page.json` (`.gz` on disk, as
`groundtruth_io` writes it) beside the old `.py.json`; the textline exports keep their
names, `<doc>.page_no_<n>.py.json.{char,word,line}.txt`.

5a.2 ran the converter and the equivalence check; since 5a.3 the parse regressions compare
through this module only.
"""

from __future__ import annotations

import os
import re
from collections import Counter
from typing import Any

from pydantic import AnyUrl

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
CELL_FIELDS = ["text", "font_key", "font_name", "widget", "rendering_mode"]
# the old files' text_direction values; the public API has the left_to_right flag
TEXT_DIRECTION = {"left_to_right": True, "right_to_left": False}
SHAPE_SCALARS = [
    *("has_graphics_state", "line_width", "miter_limit", "line_cap", "line_join"),
    *("dash_phase", "flatness"),
]
RGB = [f"rgb_{side}_{c}" for side in ("stroking", "filling") for c in "rgb"]
WIDGET_TEXT = ["text", "description", "field_name", "field_type", "appearance_state"]

# docling-core's ColorMixin.rgba default, which the legacy builder gives every cell
RGBA_DEFAULT = {"r": 0, "g": 0, "b": 0, "a": 255}

# Every key of the old files (all 1,021 of them, and the legacy pages); anything else
# refuses the file, so the conversion drops only what the module docstring lists.
OLD_KEYS = {
    "page": {
        *("dimension", "bitmap_resources", "char_cells", "word_cells"),
        *("textline_cells", "has_chars", "has_words", "has_lines", "widgets"),
        *("hyperlinks", "lines", "shapes"),
    },
    "cell": {
        *("index", "rgba", "rect", "text", "orig", "text_direction", "confidence"),
        *("from_ocr", "rendering_mode", "widget", "font_key", "font_name"),
    },
    "shape": {
        *("index", "parent_id", "points", "coord_origin", "has_graphics_state"),
        *("line_width", "miter_limit", "line_cap", "line_join", "dash_phase"),
        *("dash_array", "flatness", "rgb_stroking", "rgb_filling"),
    },
    "bitmap": {"index", "rect", "mode", "image"},
    "widget": {"index", "rect", *(f"widget_{f}" for f in WIDGET_TEXT)}
    | {"widget_field_flags"},
    "link": {"index", "rect", "uri"},
}


class ConversionError(ValueError):
    """An old file that does not fit the record; `problems` lists every reason."""

    def __init__(self, problems: list[str]):
        super().__init__("\n".join(problems))
        self.problems = problems


def normalize_uri(uri: str) -> str:
    """The link uri as the old comparator saw it (L141).

    docling-core's `PdfHyperlink.uri` (`AnyUrl | str | None`) runs this as its "before"
    validator: pydantic's `AnyUrl(v)`, and the string unchanged where that fails. `""`
    fails, so it stays `""` (the old model held None there, on both sides).
    """
    try:
        return str(AnyUrl(uri))
    except Exception:
        return uri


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


# --- converter and legacy adapter ---------------------------------------------------


def _axis_box(rect: dict, where: str, problems: list[str]) -> list[float]:
    """x0, y0, x1, y1 of the axis rectangle the legacy builder writes for bitmaps,
    widgets and links ((x0,y0), (x1,y0), (x1,y1), (x0,y1)); the old comparator's
    four-point check sees each coordinate twice, so the box gives the same verdict."""
    if not (
        rect["r_x1"] == rect["r_x2"]
        and rect["r_x3"] == rect["r_x0"]
        and rect["r_y1"] == rect["r_y0"]
        and rect["r_y3"] == rect["r_y2"]
    ):
        problems.append(f"{where}.rect is not an axis rectangle: {rect}")
    return [rect["r_x0"], rect["r_y0"], rect["r_x2"], rect["r_y2"]]


def order_annotation_boxes(record: dict[str, Any]) -> list[dict[str, Any]]:
    """Orders each widget and link box of a converted record (`x0 <= x1`, `y0 <= y1`),
    in place, as docling-pdf reports them (L211, L212, L272); the old files store the
    PDF's `/Rect` corners as given. Only the order of a box's numbers changes.
    Returns one entry per changed box: table, index, box before and after."""
    changes = []
    for table in ("widgets", "hyperlinks"):
        columns = record[table]
        for i, box in enumerate(zip(*(columns[f] for f in BOX))):
            x0, y0, x1, y1 = box
            after = [min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)]
            if after != list(box):
                for f, v in zip(BOX, after):
                    columns[f][i] = v
                changes.append(
                    {"table": table, "index": i, "before": list(box), "after": after}
                )
    return changes


def _absent_string(row: dict, key: str, where: str, problems: list[str], mapped):
    value = row.get(key)
    if value is None:
        mapped[where] += 1
        return ""
    if value == "":  # would merge with the absent value
        problems.append(f"{where} holds an explicit empty string")
    return str(value)


def convert_page(old: dict[str, Any]) -> tuple[dict[str, Any], Counter]:
    """An old `SegmentedPdfPage` dict (a `.py.json.gz` file) as a record.

    Pure: every carried value is unchanged; the dropped fields are the module docstring's.
    Returns the record and the count of absent strings mapped to "" per table field.
    Raises ConversionError listing every placeholder (L140), polygon, key or empty
    string that does not fit.
    """
    problems: list[str] = []
    mapped: Counter = Counter()

    def check(ok: bool, what: str) -> None:
        if not ok:
            problems.append(what)

    def keys(row: dict, kind: str, where: str) -> None:
        extra = sorted(set(row) - OLD_KEYS[kind])
        check(not extra, f"{where}: unknown keys {extra}")

    record: dict[str, Any] = {"format": FORMAT}
    try:
        keys(old, "page", "page")
        check(not old["lines"], "page: non-empty lines")
        crop = old["dimension"]["crop_bbox"]
        record["crop"] = [crop["l"], crop["b"], crop["r"], crop["t"]]

        for kind, old_kind in zip(
            CELL_KINDS, ("char_cells", "word_cells", "textline_cells")
        ):
            rows = old[old_kind]
            for i, c in enumerate(rows):
                keys(c, "cell", f"{kind}[{i}]")
                check(c["index"] == i, f"{kind}[{i}].index is {c['index']}")
                check(c["rgba"] == RGBA_DEFAULT, f"{kind}[{i}].rgba is {c['rgba']}")
                check(c["orig"] == c["text"], f"{kind}[{i}].orig differs from text")
                check(
                    c["text_direction"] in TEXT_DIRECTION,
                    f"{kind}[{i}].text_direction is {c['text_direction']!r}",
                )
            record[kind] = {
                **{f: [c["rect"][f] for c in rows] for f in RECT},
                **{f: [c[f] for c in rows] for f in CELL_FIELDS},
                "left_to_right": [
                    TEXT_DIRECTION.get(c["text_direction"]) for c in rows
                ],
            }

        rows = old["shapes"]
        for i, s in enumerate(rows):
            keys(s, "shape", f"shapes[{i}]")
            check(s["index"] == i, f"shapes[{i}].index is {s['index']}")
            check(s["parent_id"] == 0, f"shapes[{i}].parent_id is {s['parent_id']}")
        record["shapes"] = {
            "x": [[p[0] for p in s["points"]] for s in rows],
            "y": [[p[1] for p in s["points"]] for s in rows],
            **{f: [s[f] for s in rows] for f in SHAPE_SCALARS},
            "dash_array": [list(s["dash_array"]) for s in rows],
            **{
                f"rgb_{side}_{c}": [s[f"rgb_{side}"][c] for s in rows]
                for side in ("stroking", "filling")
                for c in "rgb"
            },
        }

        rows = old["bitmap_resources"]
        boxes: list[list[float]] = []
        for i, b in enumerate(rows):
            keys(b, "bitmap", f"images[{i}]")
            check(b["index"] == i, f"images[{i}].index is {b['index']}")
            boxes.append(_axis_box(b["rect"], f"images[{i}]", problems))
        record["images"] = {f: [box[k] for box in boxes] for k, f in enumerate(BOX)}

        rows = old["widgets"]
        boxes = []
        text: dict[str, list[str]] = {f: [] for f in WIDGET_TEXT}
        for i, w in enumerate(rows):
            keys(w, "widget", f"widgets[{i}]")
            check(w["index"] == i, f"widgets[{i}].index is {w['index']}")
            boxes.append(_axis_box(w["rect"], f"widgets[{i}]", problems))
            for f in WIDGET_TEXT:
                text[f].append(
                    _absent_string(w, f"widget_{f}", f"widgets.{f}", problems, mapped)
                )
        record["widgets"] = {
            **{f: [box[k] for box in boxes] for k, f in enumerate(BOX)},
            **text,
            "field_flags": [w["widget_field_flags"] for w in rows],
        }

        rows = old["hyperlinks"]
        boxes, uris = [], []
        for i, h in enumerate(rows):
            keys(h, "link", f"hyperlinks[{i}]")
            check(h["index"] == i, f"hyperlinks[{i}].index is {h['index']}")
            boxes.append(_axis_box(h["rect"], f"hyperlinks[{i}]", problems))
            uris.append(_absent_string(h, "uri", "hyperlinks.uri", problems, mapped))
        record["hyperlinks"] = {
            **{f: [box[k] for box in boxes] for k, f in enumerate(BOX)},
            "uri": uris,
        }
    except (KeyError, TypeError, IndexError) as exc:
        problems.append(f"unexpected shape: {exc!r}")

    if problems:
        raise ConversionError(problems)
    return record, mapped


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
