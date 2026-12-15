#!/usr/bin/env python
import glob
import os
import re
from collections import Counter
from typing import List, Union

import pytest
from docling_core.types.doc.base import BoundingBox, CoordOrigin
from docling_core.types.doc.page import (
    BitmapResource,
    BoundingRectangle,
    ColorRGBA,
    Coord2D,
    PdfHyperlink,
    PdfPageBoundaryType,
    PdfPageGeometry,
    PdfShape,
    PdfTextCell,
    PdfWidget,
    SegmentedPdfPage,
    TextCell,
    TextCellUnit,
    TextDirection,
)

import docling_pdf
import tests.pdf_builder as builder
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.data_utils import (
    DATASET_REGRESSION_DIR,
    PARSER_GROUNDTRUTH_DELTA_DIR,
    PARSER_GROUNDTRUTH_DIR,
)
from tests.groundtruth_io import (
    _round_floats,
    dump_groundtruth_json,
    groundtruth_exists,
    load_segmented_page,
    must_write_reference,
    read_groundtruth_text,
    write_groundtruth_text,
)
from tests.outline_fixtures import (
    build_destination_kinds,
    build_destination_references,
    build_malformed_outline,
    build_rotated_pages,
)


def _delta_path(filename: str, unit: str) -> str:
    """Locate generated diagnostics outside the reference groundtruth tree."""
    directory = PARSER_GROUNDTRUTH_DELTA_DIR
    worker = os.getenv("PYTEST_XDIST_WORKER")
    if worker:
        directory = directory / worker
    directory.mkdir(parents=True, exist_ok=True)
    return os.fspath(directory / f"{os.path.basename(filename)}.{unit}.delta.txt")


def write_textline_delta(lines: List[str], filename: str, separator: str) -> None:
    with open(filename, "w", encoding="utf-8") as fw:
        fw.write(separator.join(lines))


def save_as_json_rounded(page: SegmentedPdfPage, filename, ndigits=3):
    """Save SegmentedPdfPage as JSON with floats rounded to ndigits."""
    out = _round_floats(page.export_to_dict(), ndigits=ndigits)
    dump_groundtruth_json(filename, out)


GROUNDTRUTH_FOLDER = os.fspath(PARSER_GROUNDTRUTH_DIR)
REGRESSION_FOLDER = os.fspath(DATASET_REGRESSION_DIR / "*.pdf")


# docling-pdf: the page under test as the SegmentedPdfPage docling-parse 7.29.1 built,
# so the comparator and the writer below stay docling-parse's.
def segmented_page(page) -> SegmentedPdfPage:
    """A `docling_pdf` page (decoded with keep_glyphs, the crop box) as a
    SegmentedPdfPage. docling-pdf has no cell `index`, `orig`, `rgba` or shape
    `parent_id`: they get the values docling-parse always wrote (the position, the
    text, opaque black, 0; L140). Bitmaps are the visible images at their visible box,
    without the embedded image data (L147). Absent widget strings and uris are None,
    as docling-parse left them."""

    def bbox(box) -> BoundingBox:
        return BoundingBox(
            l=box.x0, b=box.y0, r=box.x1, t=box.y1, coord_origin=CoordOrigin.BOTTOMLEFT
        )

    def axis_rect(x0, y0, x1, y1) -> BoundingRectangle:
        return BoundingRectangle.from_bounding_box(
            BoundingBox(l=x0, b=y0, r=x1, t=y1, coord_origin=CoordOrigin.BOTTOMLEFT)
        )

    def columns(table, names) -> dict:
        return {name: table.column(name).tolist() for name in names}

    def cells(kind) -> List[Union[PdfTextCell, TextCell]]:
        table = page.cells(kind)
        rect = [f"r_{axis}{k}" for k in range(4) for axis in "xy"]
        col = columns(table, [*rect, "rendering_mode", "widget", "left_to_right"])
        return [
            PdfTextCell(
                index=i,
                rect=BoundingRectangle(**{f: col[f][i] for f in rect}),
                text=text,
                orig=text,
                rendering_mode=col["rendering_mode"][i],
                widget=bool(col["widget"][i]),
                font_key=font_key,
                font_name=font_name,
                text_direction=TextDirection.LEFT_TO_RIGHT
                if col["left_to_right"][i]
                else TextDirection.RIGHT_TO_LEFT,
            )
            for i, (text, font_key, font_name) in enumerate(
                zip(table.text(), table.font_key(), table.font_name())
            )
        ]

    shapes = page.shapes()
    rgb = [f"rgb_{side}_{c}" for side in ("stroking", "filling") for c in "rgb"]
    scalars = [
        *("has_graphics_state", "line_width", "miter_limit", "line_cap", "line_join"),
        *("dash_phase", "flatness"),
    ]
    col = columns(shapes, [*scalars, *rgb])
    pdf_shapes = [
        PdfShape(
            index=i,
            parent_id=0,
            points=[Coord2D(px, py) for px, py in zip(x.tolist(), y.tolist())],
            **{f: col[f][i] for f in scalars},
            dash_array=dash_array.tolist(),
            rgb_stroking=ColorRGBA(**{c: col[f"rgb_stroking_{c}"][i] for c in "rgb"}),
            rgb_filling=ColorRGBA(**{c: col[f"rgb_filling_{c}"][i] for c in "rgb"}),
        )
        for i, (x, y, dash_array) in enumerate(
            zip(shapes.x(), shapes.y(), shapes.dash_array())
        )
    ]

    box = ["x0", "y0", "x1", "y1"]
    images = columns(
        page.images(),
        ["is_visible", "has_visible_bbox", *box, *(f"visible_{b}" for b in box)],
    )
    visible = [i for i, v in enumerate(images["is_visible"]) if v]
    bitmaps = [
        BitmapResource(
            index=k,
            rect=axis_rect(
                *(
                    images[f"visible_{b}" if images["has_visible_bbox"][i] else b][i]
                    for b in box
                )
            ),
        )
        for k, i in enumerate(visible)
    ]

    widgets = page.widgets()
    col = columns(widgets, [*box, "field_flags"])
    text = {
        f: getattr(widgets, f)()
        for f in ("text", "description", "field_name", "field_type", "appearance_state")
    }
    pdf_widgets = [
        PdfWidget(
            index=i,
            rect=axis_rect(*(col[b][i] for b in box)),
            **{f"widget_{f}": values[i] or None for f, values in text.items()},
            widget_field_flags=col["field_flags"][i],
        )
        for i in range(len(col["field_flags"]))
    ]

    links = page.hyperlinks()
    col = columns(links, box)
    pdf_links = [
        PdfHyperlink(
            index=i, rect=axis_rect(*(col[b][i] for b in box)), uri=uri or None
        )
        for i, uri in enumerate(links.uri())
    ]

    geometry = page.geometry
    crop = bbox(geometry.crop)
    return SegmentedPdfPage(
        dimension=PdfPageGeometry(
            angle=geometry.rotation,
            rect=BoundingRectangle.from_bounding_box(crop),
            boundary_type=PdfPageBoundaryType.CROP_BOX,
            art_bbox=bbox(geometry.art),
            bleed_bbox=bbox(geometry.bleed),
            crop_bbox=crop,
            media_bbox=bbox(geometry.media),
            trim_bbox=bbox(geometry.trim),
        ),
        bitmap_resources=bitmaps,
        char_cells=cells(docling_pdf.CellKind.char_cells),
        word_cells=cells(docling_pdf.CellKind.word_cells),
        textline_cells=cells(docling_pdf.CellKind.line_cells),
        shapes=pdf_shapes,
        widgets=pdf_widgets,
        hyperlinks=pdf_links,
    )


def verify_bitmap_resources(
    true_bitmap_resources: List[BitmapResource],
    pred_bitmap_resources: List[BitmapResource],
    eps: float,
) -> bool:

    # compare the lengths through local variables: a bare `len(x) == len(y)` makes
    # pytest inline both collections into the assertion failure report
    len_true_bitmaps = len(true_bitmap_resources)
    len_pred_bitmaps = len(pred_bitmap_resources)
    assert len_true_bitmaps == len_pred_bitmaps, (
        "bitmap resource count mismatch: "
        f"expected {len_true_bitmaps}, got {len_pred_bitmaps}"
    )

    for i, true_bitmap_resource in enumerate(true_bitmap_resources):
        pred_bitmap_resource = pred_bitmap_resources[i]

        assert true_bitmap_resource.index == pred_bitmap_resource.index, (
            "true_bitmap_resource.ordering == pred_bitmap_resource.ordering"
        )

        true_rect = true_bitmap_resource.rect.to_polygon()
        pred_rect = pred_bitmap_resource.rect.to_polygon()

        for point_idx in range(4):
            assert abs(true_rect[point_idx][0] - pred_rect[point_idx][0]) < eps, (
                "abs(true_rect[l][0]-pred_rect[l][0])<eps"
            )
            assert abs(true_rect[point_idx][1] - pred_rect[point_idx][1]) < eps, (
                "abs(true_rect[l][1]-pred_rect[l][1])<eps"
            )

    return True


def normalize_text(text: str) -> str:
    """
    Removes multiple consecutive spaces from the given text and replaces them with a single space.

    Args:
        text (str): The input string.

    Returns:
        str: The processed string with multiple spaces replaced by a single space.
    """
    return re.sub(r"\s+", " ", text).strip()


def _describe_cell_count_mismatch(
    true_cells: List[Union[PdfTextCell, TextCell]],
    pred_cells: List[Union[PdfTextCell, TextCell]],
    filename: str,
) -> str:
    """Dump a cell-count mismatch and return a one-line summary for the assert.

    A count mismatch says nothing about *which* cells appeared or vanished, and
    the interesting cases so far have been intermittent, so the run that hits
    one is the only chance to see it. Write the full comparison under
    tests/data/groundtruth_delta/parser and keep the assertion message short.
    """
    delta_path = _delta_path(filename, "cells")

    def key(cell) -> tuple:
        rect = cell.rect
        return (round(rect.r_x0, 2), round(rect.r_y0, 2), cell.text)

    true_keys = Counter(key(cell) for cell in true_cells)
    pred_keys = Counter(key(cell) for cell in pred_cells)

    only_pred = pred_keys - true_keys
    only_true = true_keys - pred_keys

    def fonts(cells) -> Counter:
        return Counter(getattr(cell, "font_key", "?") for cell in cells)

    lines = [
        f"file      : {filename}",
        f"true cells: {len(true_cells)}",
        f"pred cells: {len(pred_cells)}",
        "",
        f"fonts (true): {dict(fonts(true_cells))}",
        f"fonts (pred): {dict(fonts(pred_cells))}",
        "",
        f"only in pred ({sum(only_pred.values())} cells, by (x0, y0, text)):",
    ]
    lines += [f"  {count} x {item!r}" for item, count in only_pred.most_common(200)]
    lines += ["", f"only in true ({sum(only_true.values())} cells):"]
    lines += [f"  {count} x {item!r}" for item, count in only_true.most_common(200)]

    first_divergence = next(
        (i for i, (a, b) in enumerate(zip(true_cells, pred_cells)) if key(a) != key(b)),
        min(len(true_cells), len(pred_cells)),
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


def verify_cells(
    true_cells: List[Union[PdfTextCell, TextCell]],
    pred_cells: List[Union[PdfTextCell, TextCell]],
    eps: float,
    filename: str,
) -> bool:

    len_true_cells = len(true_cells)
    len_pred_cells = len(pred_cells)
    if len_true_cells != len_pred_cells:
        summary = _describe_cell_count_mismatch(true_cells, pred_cells, filename)
        raise AssertionError(
            f"len(true_cells)==len(pred_cells) => {len_true_cells} == "
            f"{len_pred_cells} for {filename}: {summary}"
        )

    for i, true_cell in enumerate(true_cells):
        pred_cell = pred_cells[i]

        assert true_cell.index == pred_cell.index, "true_cell.index == pred_cell.index"

        assert (
            # true_cell.text == pred_cell.text
            normalize_text(true_cell.text) == normalize_text(pred_cell.text)
        ), (
            f"true_cell.text == pred_cell.text => {true_cell.text} == {pred_cell.text} for {filename}"
        )
        assert (
            # true_cell.orig == pred_cell.orig
            normalize_text(true_cell.orig) == normalize_text(pred_cell.orig)
        ), (
            f"true_cell.orig == pred_cell.orig => {true_cell.orig} == {pred_cell.orig} for {filename}"
        )

        true_rect = true_cell.rect.to_polygon()
        pred_rect = pred_cell.rect.to_polygon()

        for point_idx in range(4):
            assert abs(true_rect[point_idx][0] - pred_rect[point_idx][0]) < eps, (
                f"abs(true_rect[{point_idx}][0]-pred_rect[{point_idx}][0])<eps -> abs({true_rect[point_idx][0]}-{pred_rect[point_idx][0]})<{eps} for {filename}"
            )

            assert abs(true_rect[point_idx][1] - pred_rect[point_idx][1]) < eps, (
                f"abs(true_rect[{point_idx}][1]-pred_rect[{point_idx}][1])<eps -> abs({true_rect[point_idx][1]}-{pred_rect[point_idx][1]})<{eps} for {filename}"
            )

        # docling-pdf: a truth cell that loaded as a plain TextCell would skip every
        # check below, which docling-parse's `return False` let pass unnoticed
        assert isinstance(true_cell, PdfTextCell), (
            f"true_cell is a {type(true_cell).__name__} for {filename}"
        )
        if isinstance(true_cell, PdfTextCell) and isinstance(pred_cell, PdfTextCell):
            assert true_cell.font_key == pred_cell.font_key, (
                "true_cell.font_key == pred_cell.font_key"
            )
            assert true_cell.font_name == pred_cell.font_name, (
                "true_cell.font_name == pred_cell.font_name"
            )

            assert true_cell.widget == pred_cell.widget, (
                "true_cell.widget == pred_cell.widget"
            )

            assert true_cell.rgba.r == pred_cell.rgba.r, (
                "true_cell.rgba.r == pred_cell.rgba.r"
            )
            assert true_cell.rgba.g == pred_cell.rgba.g, (
                "true_cell.rgba.g == pred_cell.rgba.g"
            )
            assert true_cell.rgba.b == pred_cell.rgba.b, (
                "true_cell.rgba.b == pred_cell.rgba.b"
            )
            assert true_cell.rgba.a == pred_cell.rgba.a, (
                "true_cell.rgba.a == pred_cell.rgba.a"
            )

            # docling-pdf: the owner asked for these two as well (L231 (4))
            assert true_cell.rendering_mode == pred_cell.rendering_mode, (
                f"true_cell.rendering_mode == pred_cell.rendering_mode => "
                f"{true_cell.rendering_mode} == {pred_cell.rendering_mode} at cell {i} for {filename}"
            )
            assert true_cell.text_direction == pred_cell.text_direction, (
                f"true_cell.text_direction == pred_cell.text_direction => "
                f"{true_cell.text_direction} == {pred_cell.text_direction} at cell {i} for {filename}"
            )
        else:
            return False

    return True


def verify_shapes(
    true_shapes: List[PdfShape], pred_shapes: List[PdfShape], eps: float
) -> bool:

    len_true_shapes = len(true_shapes)
    len_pred_shapes = len(pred_shapes)
    assert len_true_shapes == len_pred_shapes, (
        f"len(true_shapes)==len(pred_shapes) => {len_true_shapes} == {len_pred_shapes}"
    )

    for i, true_shape in enumerate(true_shapes):
        pred_shape = pred_shapes[i]

        assert true_shape.index == pred_shape.index, (
            "true_shape.index == pred_shape.index"
        )

        assert true_shape.parent_id == pred_shape.parent_id, (
            "true_shape.parent_id == pred_shape.parent_id"
        )

        true_points = true_shape.points
        pred_points = pred_shape.points

        len_true_points = len(true_points)
        len_pred_points = len(pred_points)
        assert len_true_points == len_pred_points, (
            f"len(true_points) == len(pred_points) => {len_true_points} == {len_pred_points}"
        )

        for point_idx, true_point in enumerate(true_points):
            assert abs(true_point[0] - pred_points[point_idx][0]) < eps, (
                "abs(true_point[0]-pred_points[l][0])<eps"
            )
            assert abs(true_point[1] - pred_points[point_idx][1]) < eps, (
                "abs(true_point[1]-pred_points[l][1])<eps"
            )

        assert true_shape.has_graphics_state == pred_shape.has_graphics_state, (
            "true_shape.has_graphics_state == pred_shape.has_graphics_state"
        )

        assert abs(true_shape.line_width - pred_shape.line_width) < eps, (
            "abs(true_shape.line_width - pred_shape.line_width) < eps"
        )
        assert abs(true_shape.miter_limit - pred_shape.miter_limit) < eps, (
            "abs(true_shape.miter_limit - pred_shape.miter_limit) < eps"
        )
        assert true_shape.line_cap == pred_shape.line_cap, (
            "true_shape.line_cap == pred_shape.line_cap"
        )
        assert true_shape.line_join == pred_shape.line_join, (
            "true_shape.line_join == pred_shape.line_join"
        )
        assert abs(true_shape.dash_phase - pred_shape.dash_phase) < eps, (
            "abs(true_shape.dash_phase - pred_shape.dash_phase) < eps"
        )
        len_true_dashes = len(true_shape.dash_array)
        len_pred_dashes = len(pred_shape.dash_array)
        assert len_true_dashes == len_pred_dashes, (
            f"len(true_shape.dash_array) == len(pred_shape.dash_array) => "
            f"{len_true_dashes} == {len_pred_dashes}"
        )
        for j, true_dash in enumerate(true_shape.dash_array):
            assert abs(true_dash - pred_shape.dash_array[j]) < eps, (
                "abs(true_dash - pred_shape.dash_array[j]) < eps"
            )
        assert abs(true_shape.flatness - pred_shape.flatness) < eps, (
            "abs(true_shape.flatness - pred_shape.flatness) < eps"
        )

        assert true_shape.rgb_stroking.r == pred_shape.rgb_stroking.r, (
            "true_shape.rgb_stroking.r == pred_shape.rgb_stroking.r"
        )
        assert true_shape.rgb_stroking.g == pred_shape.rgb_stroking.g, (
            "true_shape.rgb_stroking.g == pred_shape.rgb_stroking.g"
        )
        assert true_shape.rgb_stroking.b == pred_shape.rgb_stroking.b, (
            "true_shape.rgb_stroking.b == pred_shape.rgb_stroking.b"
        )

        assert true_shape.rgb_filling.r == pred_shape.rgb_filling.r, (
            "true_shape.rgb_filling.r == pred_shape.rgb_filling.r"
        )
        assert true_shape.rgb_filling.g == pred_shape.rgb_filling.g, (
            "true_shape.rgb_filling.g == pred_shape.rgb_filling.g"
        )
        assert true_shape.rgb_filling.b == pred_shape.rgb_filling.b, (
            "true_shape.rgb_filling.b == pred_shape.rgb_filling.b"
        )

    return True


# docling-pdf: annotation boxes are reported ordered (x0 <= x1, y0 <= y1; L211, L212);
# three stored boxes keep the PDF's reversed /Rect (L272). Same corners otherwise.
def _ordered_polygon(rect: BoundingRectangle):
    return BoundingRectangle.from_bounding_box(rect.to_bounding_box()).to_polygon()


def verify_widgets(
    true_widgets: List[PdfWidget], pred_widgets: List[PdfWidget], eps: float
) -> bool:

    len_true_widgets = len(true_widgets)
    len_pred_widgets = len(pred_widgets)
    assert len_true_widgets == len_pred_widgets, (
        f"len(true_widgets)==len(pred_widgets) => {len_true_widgets} == {len_pred_widgets}"
    )

    for i, true_widget in enumerate(true_widgets):
        pred_widget = pred_widgets[i]

        assert true_widget.index == pred_widget.index, (
            "true_widget.index == pred_widget.index"
        )

        true_rect = _ordered_polygon(true_widget.rect)
        pred_rect = _ordered_polygon(pred_widget.rect)

        for point_idx in range(4):
            assert abs(true_rect[point_idx][0] - pred_rect[point_idx][0]) < eps, (
                "abs(true_rect[l][0]-pred_rect[l][0])<eps"
            )
            assert abs(true_rect[point_idx][1] - pred_rect[point_idx][1]) < eps, (
                "abs(true_rect[l][1]-pred_rect[l][1])<eps"
            )

        assert true_widget.widget_text == pred_widget.widget_text, (
            "true_widget.widget_text == pred_widget.widget_text"
        )
        assert true_widget.widget_description == pred_widget.widget_description, (
            "true_widget.widget_description == pred_widget.widget_description"
        )
        assert true_widget.widget_field_name == pred_widget.widget_field_name, (
            "true_widget.widget_field_name == pred_widget.widget_field_name"
        )
        assert true_widget.widget_field_type == pred_widget.widget_field_type, (
            "true_widget.widget_field_type == pred_widget.widget_field_type"
        )
        assert true_widget.widget_field_flags == pred_widget.widget_field_flags, (
            "true_widget.widget_field_flags == pred_widget.widget_field_flags"
        )
        assert (
            true_widget.widget_appearance_state == pred_widget.widget_appearance_state
        ), "true_widget.widget_appearance_state == pred_widget.widget_appearance_state"

    return True


def verify_hyperlinks(
    true_hyperlinks: List[PdfHyperlink],
    pred_hyperlinks: List[PdfHyperlink],
    eps: float,
) -> bool:

    len_true_hyperlinks = len(true_hyperlinks)
    len_pred_hyperlinks = len(pred_hyperlinks)
    assert len_true_hyperlinks == len_pred_hyperlinks, (
        f"len(true_hyperlinks)==len(pred_hyperlinks) => "
        f"{len_true_hyperlinks} == {len_pred_hyperlinks}"
    )

    for i, true_hyperlink in enumerate(true_hyperlinks):
        pred_hyperlink = pred_hyperlinks[i]

        assert true_hyperlink.index == pred_hyperlink.index, (
            "true_hyperlink.index == pred_hyperlink.index"
        )

        true_rect = _ordered_polygon(true_hyperlink.rect)
        pred_rect = _ordered_polygon(pred_hyperlink.rect)

        for point_idx in range(4):
            assert abs(true_rect[point_idx][0] - pred_rect[point_idx][0]) < eps, (
                "abs(true_rect[l][0]-pred_rect[l][0])<eps"
            )
            assert abs(true_rect[point_idx][1] - pred_rect[point_idx][1]) < eps, (
                "abs(true_rect[l][1]-pred_rect[l][1])<eps"
            )

        assert str(true_hyperlink.uri) == str(pred_hyperlink.uri), (
            "true_hyperlink.uri == pred_hyperlink.uri"
        )

    return True


# docling-pdf: the one reviewed exception, the known difference of the system-library
# build (L38). With DOCLING_PDF_TEST_SYSTEM_QPDF=11 (set by the CentOS Stream 10 job)
# these documents must show exactly it: qpdf 11.8 keeps the link annotation (object
# 200001) that qpdf 12, which made the groundtruth, drops as an "impossibly large object
# id". Any other outcome fails, as xfail(strict=True) would.
QPDF11_EXTRA_HYPERLINK = {
    "annots_01.pdf": "https://riverpublishers.com/",
    "annots_02.pdf": "http://laurainthekitchen.com/",
}


def _expected_qpdf11_hyperlinks(
    true_hyperlinks: List[PdfHyperlink],
    pred_hyperlinks: List[PdfHyperlink],
    filename: str,
) -> List[PdfHyperlink]:
    """The predicted hyperlinks to compare against the groundtruth."""
    document = os.path.basename(filename).split(".page_no_")[0]
    if (
        os.getenv("DOCLING_PDF_TEST_SYSTEM_QPDF") != "11"
        or document not in QPDF11_EXTRA_HYPERLINK
    ):
        return pred_hyperlinks
    n = len(true_hyperlinks)
    extra = [str(link.uri) for link in pred_hyperlinks[n:]]
    assert extra == [QPDF11_EXTRA_HYPERLINK[document]], (
        f"{document}: expected the known qpdf 11 difference (one extra hyperlink "
        f"{QPDF11_EXTRA_HYPERLINK[document]}), got {extra}"
    )
    return pred_hyperlinks[:n]


def verify_SegmentedPdfPage(
    true_page: SegmentedPdfPage,
    pred_page: SegmentedPdfPage,
    filename: str,
    cell_unit: TextCellUnit | None = None,
):

    eps = max(true_page.dimension.width / 100.0, true_page.dimension.height / 100.0)

    verify_bitmap_resources(
        true_page.bitmap_resources, pred_page.bitmap_resources, eps=eps
    )

    if cell_unit in (None, TextCellUnit.CHAR):
        verify_cells(
            true_page.char_cells, pred_page.char_cells, eps=eps, filename=filename
        )
    if cell_unit in (None, TextCellUnit.WORD):
        verify_cells(
            true_page.word_cells, pred_page.word_cells, eps=eps, filename=filename
        )
    if cell_unit in (None, TextCellUnit.LINE):
        verify_cells(
            true_page.textline_cells,
            pred_page.textline_cells,
            eps=eps,
            filename=filename,
        )

    verify_shapes(true_page.shapes, pred_page.shapes, eps=eps)
    verify_widgets(true_page.widgets, pred_page.widgets, eps=eps)
    pred_hyperlinks = _expected_qpdf11_hyperlinks(
        true_page.hyperlinks, pred_page.hyperlinks, filename
    )
    verify_hyperlinks(true_page.hyperlinks, pred_hyperlinks, eps=eps)


def test_reference_documents_from_filenames(update_groundtruth: bool):

    pdf_docs = sorted(glob.glob(REGRESSION_FOLDER))

    assert len(pdf_docs) > 0, "len(pdf_docs)==0 -> nothing to test"

    # docling-parse's DecodeConfig(keep_glyphs=True, keep_qpdf_warnings=False,
    # do_sanitization=True) and the crop box: keep_glyphs below, the rest are defaults
    parser = docling_pdf.Parser(threads=4)

    # Each entry: (doc_name, page_no_str, mode, success, error_msg)
    results: List[tuple] = []

    for pdf_doc_path in pdf_docs:
        rname = os.path.basename(pdf_doc_path)
        print(f"parsing {pdf_doc_path}")

        try:
            doc = parser.load(docling_pdf.Source.from_file(pdf_doc_path))
        except Exception as exc:
            results.append((rname, "N/A", "parser", False, str(exc)))
            continue

        # don't do all pages of big pdf's: only the pages verified below are decoded
        n_pages = parser.page_count(doc)
        requested = PARSER_PAGE_RESTRICTIONS.get(rname)

        if requested is None:
            page_numbers = list(range(1, n_pages + 1))
            request = docling_pdf.PageRequest.all(doc, keep_glyphs=True)
        else:
            page_numbers = sorted(p for p in requested if 1 <= p <= n_pages)
            request = docling_pdf.PageRequest.pages(doc, page_numbers, keep_glyphs=True)
            for page_no in sorted(set(requested) - set(page_numbers)):
                results.append(
                    (
                        rname,
                        str(page_no),
                        "page",
                        False,
                        f"restricted page {page_no} does not exist, "
                        f"the document has {n_pages} page(s)",
                    )
                )

        page_results = {result.page_number: result for result in parser.run([request])}

        for page_no in page_numbers:
            fname = os.path.join(
                GROUNDTRUTH_FOLDER, rname + f".page_no_{page_no}.py.json"
            )

            SPECIAL_SEPERATOR = "\t<|special_separator|>\n"

            page_failed = False

            try:
                if page_no not in page_results:
                    raise AssertionError(f"no result for page {page_no}")
                # raises with the error message when the page failed to decode
                pred_page = segmented_page(page_results[page_no].page)
                print(f" -> Page {page_no} has {len(pred_page.textline_cells)} cells.")

                # docling-pdf: a missing reference fails unless --update-groundtruth
                # (L62 (f)); docling-parse wrote it and passed
                if must_write_reference(
                    groundtruth_exists(fname), update_groundtruth, fname
                ):
                    save_as_json_rounded(pred_page, fname)

                    for unit in [
                        TextCellUnit.CHAR,
                        TextCellUnit.WORD,
                        TextCellUnit.LINE,
                    ]:
                        lines = pred_page.export_to_textlines(
                            cell_unit=unit,
                            add_fontkey=True,
                            add_fontname=False,
                            add_location=True,
                            add_text_direction=False,
                        )
                        _fname = fname + f".{unit}.txt"
                        write_groundtruth_text(_fname, SPECIAL_SEPERATOR.join(lines))
                else:
                    for unit in [
                        TextCellUnit.CHAR,
                        TextCellUnit.WORD,
                        TextCellUnit.LINE,
                    ]:
                        _lines = pred_page.export_to_textlines(
                            cell_unit=unit,
                            add_fontkey=True,
                            add_fontname=False,
                            add_location=True,
                            add_text_direction=False,
                        )

                        _fname = fname + f".{unit}.txt"
                        delta_fname = _delta_path(fname, str(unit))

                        content = read_groundtruth_text(_fname)
                        lines = content.split(SPECIAL_SEPERATOR) if content else []

                        len_true_lines = len(lines)
                        len_pred_lines = len(_lines)

                        try:
                            assert len_true_lines == len_pred_lines, (
                                f"len(true_lines) == len(pred_lines) => {len_true_lines} == {len_pred_lines} in {unit} from {os.path.basename(_fname)} for {os.path.basename(pdf_doc_path)}"
                            )
                        except AssertionError as exc:
                            write_textline_delta(_lines, delta_fname, SPECIAL_SEPERATOR)
                            results.append(
                                (rname, str(page_no), str(unit), False, str(exc))
                            )
                            page_failed = True
                        else:
                            if os.path.exists(delta_fname):
                                os.remove(delta_fname)

                    true_page = load_segmented_page(fname)
                    for unit in [
                        TextCellUnit.CHAR,
                        TextCellUnit.WORD,
                        TextCellUnit.LINE,
                    ]:
                        try:
                            verify_SegmentedPdfPage(
                                true_page, pred_page, filename=fname, cell_unit=unit
                            )
                        except Exception as exc:
                            results.append(
                                (rname, str(page_no), str(unit), False, str(exc))
                            )
                            page_failed = True

                if not page_failed:
                    results.append((rname, str(page_no), "all", True, ""))
            except Exception as exc:
                results.append((rname, str(page_no), "page", False, str(exc)))

        parser.unload(doc)

    # --- results table ---
    from tabulate import tabulate

    def _trunc(v, n=128):
        s = str(v)
        return s if len(s) <= n else s[: n - 3] + "..."

    table = [
        (_trunc(doc), page, mode, "PASS" if ok else "FAIL", _trunc(err))
        for doc, page, mode, ok, err in results
    ]
    print(
        "\n"
        + tabulate(
            table,
            headers=["document", "page", "mode", "status", "error"],
            tablefmt="grid",
        )
        + "\n"
    )

    failed = [(doc, page, mode, err) for doc, page, mode, ok, err in results if not ok]
    # the failures are already printed in the table above, so assert on the count:
    # `assert not failed` would repeat every error message in the pytest report
    num_failed = len(failed)
    assert num_failed == 0, f"{num_failed} page(s) failed: " + ", ".join(
        f"{doc}@{page}[{mode}]" for doc, page, mode, _ in failed
    )


def _pypdf_outline(items: list, level: int = 0) -> list[tuple[int, str]]:
    """pypdf's nested outline, flattened depth first to (level, title)."""
    rows = []
    for item in items:
        if isinstance(item, list):
            rows += _pypdf_outline(item, level + 1)
        else:
            rows.append((level, item.title))
    return rows


@pytest.mark.parametrize(
    "name",
    [
        "1019970077588-3.pdf",  # nested outline, Korean titles, no XMP
        "1020000079773-1.pdf",  # outline and an XMP packet
        "10003567098752154021-14.pdf",  # info dictionary only
    ],
)
def test_document_info_matches_pypdf(name: str):
    """The outline, the info dictionary and the XMP packet equal what pypdf
    reads from the same file."""
    import pypdf

    path = DATASET_REGRESSION_DIR / name
    reader = pypdf.PdfReader(path)
    parser = docling_pdf.Parser(threads=1)
    doc = parser.load(docling_pdf.Source.from_file(os.fspath(path)))
    info = parser.document_info(doc)

    assert [(item.level, item.title) for item in info.outline()] == _pypdf_outline(
        reader.outline
    )
    metadata = reader.metadata
    assert metadata, f"{name}: every chosen document has an info dictionary"
    expected_info = {key[1:]: str(value) for key, value in metadata.items()}
    assert {entry.key: entry.value for entry in info.info()} == expected_info
    xmp = reader.xmp_metadata
    expected_xmp = None if xmp is None else xmp.stream.get_data()
    assert (None if info.xmp is None else bytes(info.xmp)) == expected_xmp


def test_fillable_form_widget_field_identity():
    page = builder.parse_results(
        "tests/data/regression/fillable_form.pdf", page_numbers=[1]
    )[1].page
    widgets = {widget.field_name: widget for widget in page.widgets()}

    assert widgets["Invoice date.0"].field_flags == 8388608
    assert widgets["Ult Consignee Type"].field_flags == 131072
    # every reported box is ordered, also the one whose /Rect stores y0 > y1 (L211)
    assert all(w.x0 <= w.x1 and w.y0 <= w.y1 for w in page.widgets())


TOC_PDF = "tests/data/regression/table_of_contents_01.pdf"


def _native_outline(source: Union[str, bytes]) -> List[docling_pdf.OutlineItem]:
    """The document's (non-empty) outline, depth first, from `document_info()`.

    An item's destination is its page (`has_page`, `page`), `kind`, point
    (`has_point`, `x`, `y`) and page size; docling-core's tree held it as
    `destination`, None where the page did not resolve.
    """
    parser = docling_pdf.Parser(threads=1)
    doc = parser.load(builder.as_source(source))
    items = list(parser.document_info(doc).outline())
    assert items, "the document should have an outline"
    return items


def _native_by_title(items: List[docling_pdf.OutlineItem]) -> dict:
    return {item.title: item for item in items}


def _kind(item: docling_pdf.OutlineItem) -> docling_pdf.DestinationKind:
    return docling_pdf.DestinationKind(item.kind)


def _children(items: List[docling_pdf.OutlineItem], title: str) -> List[str]:
    """The titles one level below `title` in the depth-first list."""
    start = next(i for i, item in enumerate(items) if item.title == title)
    level = items[start].level
    children = []
    for item in items[start + 1 :]:
        if item.level <= level:
            break
        if item.level == level + 1:
            children.append(item.title)
    return children


# a flat list: no "<root>" node and no cached tree to compare (L173 D7)
def test_table_of_contents():
    """Test table of contents extraction from PDF documents."""
    items = _native_outline(TOC_PDF)

    # Verify expected top-level entries exist
    top_level_titles = [item.title for item in items if item.level == 0]
    assert len(top_level_titles) > 0, "Root TOC should have at least one child"
    assert "Introduction" in top_level_titles, "TOC should contain 'Introduction'"
    assert "Model Architecture" in top_level_titles, (
        "TOC should contain 'Model Architecture'"
    )
    assert "Conclusion" in top_level_titles, "TOC should contain 'Conclusion'"

    # Verify nested structure exists
    nested_titles = _children(items, "Model Architecture")
    assert len(nested_titles) >= 2, (
        "'Model Architecture' should have at least 2 children"
    )
    assert "Dense Models" in nested_titles, "Should contain 'Dense Models' nested entry"
    assert "Mixture-of-Expert models" in nested_titles, (
        "Should contain 'Mixture-of-Expert models' nested entry"
    )

    levels = {item.title: item.level for item in items}
    assert levels["Introduction"] == 0, "Top-level entries should be at level 0"
    assert levels["Dense Models"] == 1, "Nested entries should be at level 1"


# the outline item has no coord_origin: points are in PDF page space (L173 D7)
def test_table_of_contents_resolves_named_goto_destinations():
    """The outline of table_of_contents_01.pdf reaches its pages via /A /GoTo names."""
    items = _native_outline(TOC_PDF)

    number_of_pages = builder.loaded_page_count(TOC_PDF)
    entries = _native_by_title(items)

    # 'Introduction' is /A << /S /GoTo /D (section.1) >>, resolved through the
    # /Names /Dests name tree to [<page 2> /XYZ 108 490.534 null]
    introduction = entries["Introduction"]
    assert introduction.has_page, "'Introduction' should resolve to a destination"
    assert introduction.page == 2
    assert _kind(introduction) == docling_pdf.DestinationKind.xyz
    assert introduction.has_point
    assert abs(introduction.x - 108.0) < 1e-3
    assert abs(introduction.y - 490.534) < 1e-3
    assert abs(introduction.page_width - 612.0) < 1e-3
    assert abs(introduction.page_height - 792.0) < 1e-3

    assert entries["Model Architecture"].has_page
    assert entries["Model Architecture"].page == 3

    # Every resolved destination lands on a real page, at a position on that page.
    resolved = 0
    for dest in items:
        if not dest.has_page:
            # this fixture is a 4-page excerpt, so later sections target pages that
            # were cut away and are no longer part of the page tree
            continue
        resolved += 1
        assert 1 <= dest.page <= number_of_pages
        assert dest.has_point
        assert 0.0 <= dest.y <= dest.page_height

    assert resolved > 0, "at least some destinations should resolve"


def test_outline_destination_kinds():
    """Every explicit-destination syntax of ISO 32000-1, table 151, is understood."""
    entries = _native_by_title(_native_outline(build_destination_kinds()))
    K = docling_pdf.DestinationKind

    expected_kinds = {
        "XYZ": K.xyz,
        "XYZ null top": K.xyz,
        "XYZ all null": K.xyz,
        "Fit": K.fit,
        "FitH": K.fit_h,
        "FitV": K.fit_v,
        "FitR": K.fit_r,
        "FitB": K.fit_b,
        "FitBH": K.fit_bh,
        "FitBV": K.fit_bv,
        "no kind": K.unknown,
    }
    for title, kind in expected_kinds.items():
        dest = entries[title]
        assert dest.has_page, f"'{title}' should resolve to a destination"
        assert _kind(dest) == kind, f"'{title}' should have kind {kind}"
        assert dest.page == 1, f"'{title}' should target the first page"

    # only the syntaxes that carry a vertical position produce a point
    with_point = {"XYZ", "FitH", "FitR", "FitBH"}
    for title in expected_kinds:
        dest = entries[title]
        assert dest.has_page
        assert dest.has_point == (title in with_point), (
            f"'{title}' should {'' if title in with_point else 'not '}carry a point"
        )

    xyz = entries["XYZ"]
    assert xyz.has_page and xyz.has_point
    assert abs(xyz.x - 108.0) < 1e-3
    assert abs(xyz.y - 702.0) < 1e-3

    # a null coordinate means "retain the current value", so it is not a position
    assert not entries["XYZ null top"].has_point
    assert not entries["XYZ all null"].has_point

    # an item without /Dest and without /A has nowhere to go
    assert not entries["no destination"].has_page


def test_outline_destination_references():
    """Explicit, named and action destinations all reach the same page."""
    entries = _native_by_title(_native_outline(build_destination_references()))

    for title in [
        "explicit",
        "named string",
        "named object",
        "goto action",
        "goto action named",
    ]:
        dest = entries[title]
        assert dest.has_page, f"'{title}' should resolve to a destination"
        assert dest.page == 2, f"'{title}' should target page 2"
        assert dest.has_point
        assert abs(dest.y - 702.0) < 1e-3

    # /GoToR points into another document, so it has no page in this one
    assert not entries["remote action"].has_page, (
        "a remote destination should not resolve to a page of this document"
    )


# no coord_origin to compare: outline points and cells share PDF page space (L173 D7)
def test_outline_destinations_follow_page_rotation():
    """A destination lands on its heading whatever the page's /Rotate angle."""
    entries = _native_by_title(_native_outline(build_rotated_pages()))
    pages = builder.parse_results(build_rotated_pages())

    for page_no, title in enumerate(
        ["Rotate0", "Rotate90", "Rotate180", "Rotate270"], start=1
    ):
        dest = entries[title]
        assert dest.has_page, f"'{title}' should resolve to a destination"
        assert dest.page == page_no
        assert dest.has_point

        page = pages[page_no].page
        cells = [
            c
            for c in page.cells(docling_pdf.CellKind.word_cells)
            if c.text.strip() == title
        ]
        assert len(cells) == 1, f"page {page_no} should hold exactly one '{title}'"

        bbox = builder.cell_box(cells[0])

        # The destination points at the top-left of the heading, so it sits within a
        # line's height of the decoded cell. Without the /Rotate transform it would
        # be most of a page away on three of these four pages.
        eps = 20.0
        assert bbox.l - eps <= dest.x <= bbox.r + eps, (
            f"'{title}' destination x={dest.x} is not near the cell {bbox}"
        )
        assert bbox.b - eps <= dest.y <= bbox.t + eps, (
            f"'{title}' destination y={dest.y} is not near the cell {bbox}"
        )

        # the rotated page is reported upright, so the size follows the rotation.
        # The 90/270 rotation matrix goes through the media box corners, so the
        # dimensions come back with a floating-point residue instead of exactly.
        width, height = (792.0, 612.0) if page_no in (2, 4) else (612.0, 792.0)
        assert abs(dest.page_width - width) < 1e-3
        assert abs(dest.page_height - height) < 1e-3


def test_outline_survives_malformed_entries():
    """Cycles, missing titles and dangling pages degrade instead of throwing."""
    entries = _native_outline(build_malformed_outline())
    assert 0 < len(entries) < 100, "a cyclic outline must not walk forever"

    titles = [entry.title for entry in entries]
    assert "looping next" in titles
    assert "looping child" in titles
    assert "dangling page" in titles
    assert "" in titles, "an item without /Title should keep an empty title"

    by_title = _native_by_title(entries)

    # a /FitH destination on a real page still resolves
    untitled = by_title[""]
    assert untitled.has_page
    assert untitled.page == 2
    assert _kind(untitled) == docling_pdf.DestinationKind.fit_h

    # a destination page that is not in the page tree cannot be numbered
    assert not by_title["dangling page"].has_page


def test_table_of_contents_none_for_pdf_without_toc():
    """Test that TOC is None for PDFs without table of contents."""
    # font_01.pdf is a simple PDF without TOC
    parser = docling_pdf.Parser(threads=1)
    doc = parser.load(docling_pdf.Source.from_file("tests/data/regression/font_01.pdf"))
    info = parser.document_info(doc)
    assert info is not None, "Annotations should not be None even without TOC"
    # docling-core's None outline is an empty table
    assert len(info.outline()) == 0, (
        "table_of_contents should be None for PDF without TOC"
    )
