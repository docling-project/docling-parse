"""Corpus parity of docling_pdf._native against the legacy decoder (step 4b.3, scoping §5).

Opt-in: set DOCLING_PDF_TEST_NATIVE_PARITY=1. The corpus runs once per slice through the
common engine (L62 (3)), so the whole suite does not repeat it.

Every regression PDF is decoded twice, both with the default decode config: through _native
(C ABI -> engine) and through the legacy DoclingThreadedPdfParser (pybind11 -> the same
engine), over the pages the parse regression verifies (REGRESSION_PAGE_SELECTION; a document
it does not list, whole, as test_regression_parse.py does). Every 4b field is compared
exactly, value by value, against the legacy PdfPageDecoder (_require_page_decoder()): the
char, word and line cells, the shapes and their bounds, images, widgets, hyperlinks, the
timing keys, the geometry, shape_lines and connected_shape_bounds against the legacy queries,
and text(PLAIN/LAYOUT) against PdfEditor.extract_text.

Known difference (spec §7, scoping b11): Geometry.rotation is the /Rotate the decoder applied;
the legacy PdfPageDimension.get_angle() is the residual after normalisation (0 for a /Rotate 90
page). They are not meant to be equal: rotation and user_unit are compared with the editor's
page (PdfEditorPage.rotation, .user_unit), which reads the page dictionary, and the pages
where the legacy angle differs from rotation are only counted.
"""

import glob
import math
import os
import time
from collections import Counter
from dataclasses import dataclass, field
from typing import Any

import pytest

from docling_pdf import _native as dp
from docling_pdf.pdf_editor import PdfEditor, PdfExtractionMode
from docling_pdf.pdf_parser import DoclingThreadedPdfParser, ThreadedPdfParserConfig
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.test_regression_parse import REGRESSION_FOLDER

pytestmark = pytest.mark.skipif(
    os.getenv("DOCLING_PDF_TEST_NATIVE_PARITY") != "1",
    reason="opt-in corpus run: DOCLING_PDF_TEST_NATIVE_PARITY=1",
)

BOX = ["x0", "y0", "x1", "y1"]
CELL_SCALARS = [
    *("r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3"),
    *BOX,
    *("space_width", "rendering_mode", "left_to_right", "widget", "mcid"),
    *("has_clip_bbox", "clip_x0", "clip_y0", "clip_x1", "clip_y1"),
]
CELL_TEXT = ["text", "font_name", "font_key", "artifact_type", "artifact_subtype"]
IMAGE_SCALARS = [
    *BOX,
    *("is_visible", "has_visible_bbox", "image_width", "image_height"),
    *("visible_x0", "visible_y0", "visible_x1", "visible_y1"),
]
WIDGET_TEXT = ["text", "description", "field_name", "field_type", "appearance_state"]
SHAPE_SCALARS = {  # new field -> legacy getter
    "has_graphics_state": "get_has_graphics_state",
    "line_width": "get_line_width",
    "miter_limit": "get_miter_limit",
    "line_cap": "get_line_cap",
    "line_join": "get_line_join",
    "dash_phase": "get_dash_phase",
    "flatness": "get_flatness",
}
KINDS = {
    "char": (dp.CellKind.char_cells, "get_char_cells"),
    "word": (dp.CellKind.word_cells, "get_word_cells"),
    "line": (dp.CellKind.line_cells, "get_line_cells"),
}


def _same(a: Any, b: Any) -> bool:
    return a == b or (
        isinstance(a, float)
        and isinstance(b, float)
        and math.isnan(a)
        and math.isnan(b)
    )


@dataclass
class Tally:
    values: Counter = field(default_factory=Counter)  # values compared, per table.field
    mismatches: list[str] = field(default_factory=list)
    counts: Counter = field(default_factory=Counter)  # documents, pages, notes

    def check(self, where: str, name: str, new: list, old: list) -> None:
        """Every value of one field of one page, exactly."""
        rows = old if len(old) >= len(new) else new
        self.values[name] += sum(len(r) if isinstance(r, list) else 1 for r in rows)
        if new == old:
            return
        if len(new) != len(old):
            self.mismatches.append(
                f"{where} {name}: {len(new)} rows, legacy {len(old)}"
            )
            return
        for i, (a, b) in enumerate(zip(new, old)):
            if not (
                _same(a, b)
                or (isinstance(a, list) and len(a) == len(b) and all(map(_same, a, b)))
            ):
                self.mismatches.append(f"{where} {name}[{i}]: {a!r}, legacy {b!r}")
                return


def _bounds(values: list[float]) -> tuple[float, float]:
    return (min(values), max(values)) if values else (math.nan, math.nan)


def _compare_page(
    t: Tally, where: str, page: dp.Page, old: Any, result: Any, editor_page: Any
) -> None:
    for kind_name, (kind, getter) in KINDS.items():
        cells = page.cells(kind)
        rows = list(getattr(old, getter)())
        for f in CELL_SCALARS:
            t.check(
                where,
                f"{kind_name}.{f}",
                cells.column(f).tolist(),
                [getattr(c, f) for c in rows],
            )
        for f in CELL_TEXT:
            t.check(
                where,
                f"{kind_name}.{f}",
                getattr(cells, f)(),
                [getattr(c, f) for c in rows],
            )

    shapes = page.shapes()
    rows = list(old.get_page_shapes())
    xs, ys = [list(s.get_x()) for s in rows], [list(s.get_y()) for s in rows]
    t.check(where, "shapes.x", [v.tolist() for v in shapes.x()], xs)
    t.check(where, "shapes.y", [v.tolist() for v in shapes.y()], ys)
    t.check(
        where,
        "shapes.dash_array",
        [v.tolist() for v in shapes.dash_array()],
        [list(s.get_dash_array()) for s in rows],
    )
    xb, yb = [_bounds(x) for x in xs], [_bounds(y) for y in ys]
    for f, legacy in zip(
        BOX,
        (
            [b[0] for b in xb],
            [b[0] for b in yb],
            [b[1] for b in xb],
            [b[1] for b in yb],
        ),
    ):
        t.check(where, f"shapes.{f}", shapes.column(f).tolist(), legacy)
    for f, getter in SHAPE_SCALARS.items():
        t.check(
            where,
            f"shapes.{f}",
            shapes.column(f).tolist(),
            [getattr(s, getter)() for s in rows],
        )
    for k, channel in enumerate("rgb"):
        t.check(
            where,
            f"shapes.rgb_stroking_{channel}",
            shapes.column(f"rgb_stroking_{channel}").tolist(),
            [s.get_rgb_stroking_ops()[k] for s in rows],
        )
        t.check(
            where,
            f"shapes.rgb_filling_{channel}",
            shapes.column(f"rgb_filling_{channel}").tolist(),
            [s.get_rgb_filling_ops()[k] for s in rows],
        )
    # one subpath per stored shape: the legacy Python path splits a shape by get_i() pairs
    t.counts["shapes with more than one subpath"] += sum(
        list(s.get_i()) != [0, len(x)] for s, x in zip(rows, xs)
    )

    images, rows = page.images(), list(old.get_page_images())
    for f in IMAGE_SCALARS:
        t.check(
            where,
            f"images.{f}",
            images.column(f).tolist(),
            [getattr(i, f) for i in rows],
        )
    widgets, rows = page.widgets(), list(old.get_page_widgets())
    for f in [*BOX, "field_flags"]:
        t.check(
            where,
            f"widgets.{f}",
            widgets.column(f).tolist(),
            [getattr(w, f) for w in rows],
        )
    for f in WIDGET_TEXT:
        t.check(
            where, f"widgets.{f}", getattr(widgets, f)(), [getattr(w, f) for w in rows]
        )
    links, rows = page.hyperlinks(), list(old.get_page_hyperlinks())
    for f in BOX:
        t.check(
            where,
            f"hyperlinks.{f}",
            links.column(f).tolist(),
            [getattr(h, f) for h in rows],
        )
    t.check(where, "hyperlinks.uri", links.uri(), [h.uri for h in rows])
    t.check(
        where, "timings.key", sorted(page.timings().key()), sorted(old.get_timings())
    )

    g, dim = page.geometry, old.get_page_dimension()
    for box in ("media", "crop", "bleed", "trim", "art"):
        r = getattr(g, box)
        t.check(
            where,
            f"geometry.{box}",
            [r.x0, r.y0, r.x1, r.y1],
            list(getattr(dim, f"get_{box}_bbox")()),
        )
    t.check(
        where,
        "geometry.size",
        [g.width, g.height],
        [result.page_width, result.page_height],
    )
    t.check(where, "geometry.rotation (editor)", [g.rotation], [editor_page.rotation])
    t.check(
        where, "geometry.user_unit (editor)", [g.user_unit], [editor_page.user_unit]
    )
    t.counts["pages where legacy angle != rotation (known)"] += (
        dim.get_angle() != g.rotation
    )

    def boxes(table: dp.BoxTable) -> list[list[float]]:
        return [list(b) for b in zip(*(table.column(f).tolist() for f in BOX))]

    t.check(
        where,
        "shape_lines",
        boxes(page.shape_lines()),
        [list(b) for b in old.get_shape_lines()],
    )
    t.check(
        where,
        "connected_shape_bounds",
        boxes(page.connected_shape_bounds()),
        [list(b) for b in old.get_connected_shape_bounding_boxes()],
    )


def _editor_text(editor: PdfEditor, n: int, mode: PdfExtractionMode) -> str:
    return editor.extract_text(page_no=n, extraction_mode=mode)


def test_native_matches_legacy_on_the_corpus() -> None:
    pdfs = sorted(glob.glob(REGRESSION_FOLDER))
    assert pdfs, "no regression corpus"
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=4, max_pending_results=32)
    legacy = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=4)
    )
    t = Tally()
    start = time.monotonic()
    for path in pdfs:
        name = os.path.basename(path)
        selection = PARSER_PAGE_RESTRICTIONS.get(name)
        try:
            key = legacy.load(path, page_numbers=selection)
        except (
            Exception
        ) as error:  # the legacy load error; the native load must fail too
            with pytest.raises(dp.Error):
                native.load(dp.Source.from_file(path))
            t.counts["documents that fail to load in both"] += 1
            print(f"{name}: no load ({error})")
            continue
        old = {r.page_number: r for r in legacy.iterate_results()}
        legacy.unload(key)

        doc = native.load(dp.Source.from_file(path))
        request = (
            dp.PageRequest.all(doc)
            if selection is None
            else dp.PageRequest.pages(doc, selection)
        )
        new = {r.page_number: r for r in native.run([request])}
        native.unload(doc)

        t.counts["documents"] += 1
        t.check(name, "pages", sorted(new), sorted(old))
        t.check(
            name,
            "failed pages",
            sorted(n for n, r in new.items() if not r),
            sorted(n for n, r in old.items() if not r.success),
        )
        editor = PdfEditor(source=path)
        for n in sorted(set(new) & set(old)):
            if not (new[n] and old[n].success):
                continue
            t.counts["pages"] += 1
            where = f"{name} p{n}"
            page = new[n].page
            _compare_page(
                t,
                where,
                page,
                old[n]._require_page_decoder(),
                old[n],
                editor.get_page(page_no=n),
            )
            for mode, editor_mode in (
                (dp.TextMode.plain, PdfExtractionMode.PLAIN),
                (dp.TextMode.layout, PdfExtractionMode.LAYOUT),
            ):
                t.check(
                    where,
                    f"text.{mode.name}",
                    [page.text(mode)],
                    [_editor_text(editor, n, editor_mode)],
                )
    native.close()

    print(
        f"\nparity: {time.monotonic() - start:.0f} s, {sum(t.values.values())} values compared"
    )
    for key_, count in sorted(t.counts.items()):
        print(f"  {key_}: {count}")
    for key_, count in sorted(t.values.items()):
        print(f"  {key_}: {count} values")
    for m in t.mismatches:
        print(f"  MISMATCH {m}")
    assert not t.mismatches, f"{len(t.mismatches)} mismatches"
