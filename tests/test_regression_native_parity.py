"""Corpus parity of docling_pdf._native against the legacy pipeline (steps 4b.3, 4c.3, 4d.3) and of
the native editor's pages against the native parser's (4e.3).

Opt-in: set DOCLING_PDF_TEST_NATIVE_PARITY=1. The corpus runs once per slice through the
common engine (L62 (3)), so the whole suite does not repeat it.

Every regression PDF is decoded twice, both with the default decode config: through _native
(C ABI -> engine) and through the legacy DoclingThreadedPdfParser (pybind11 -> the same
engine), over the pages the parse regression verifies (REGRESSION_PAGE_SELECTION; a document
it does not list, whole, as test_regression_parse.py does). Every 4b field is compared
exactly, value by value, against the legacy PdfPageDecoder (_require_page_decoder()): the
char, word and line cells, the shapes and their bounds, images, widgets, hyperlinks, the
timing keys, the geometry, shape_lines and connected_shape_bounds against the legacy queries,
and text(PLAIN/LAYOUT) against the pybind11 editor's extract_text (b17).

Known difference (spec §7, scoping b11): Geometry.rotation is the /Rotate the decoder applied;
the legacy PdfPageDimension.get_angle() is the residual after normalisation (0 for a /Rotate 90
page). They are not meant to be equal: rotation and user_unit are compared with the editor's
page (the pybind11 editor's page_info), which reads the page dictionary, and the pages
where the legacy angle differs from rotation are only counted.

4c.3 (step4c-scoping.md §5): every regression PDF is also run with an eager render at scale 1
on both sides (_native: renderable, keep_image_bytes, eager=RenderConfig(scale=1); legacy:
DoclingThreadedPdfParser with render_config scale 1, the renderer engine). Per page, exactly:
the eager image against legacy get_image(); render(2) after it against get_image(scale=2) (the
reduced-resolution contract on the corpus); a crop against get_image(cropbox=...), with the
default page boundary (the legacy crop is wrong with the media box, B37); and every
EncodedImage against the legacy PdfImage of its IMAGES row: bytes, size, box, and the format
and colour model against the mapped legacy strings. Two labels differ by design (L82 D4/D5)
and are counted, not compared: CCITT codec bytes (legacy "raw", or "jpeg" behind Flate) and
OTHER colour spaces (legacy falls back to "RGB").

4d.3 (step4d-scoping.md §5, b15): every regression PDF's Parser.document_info() against the
legacy parser's get_annotations() JSON (language, marked, the XMP after the parser's
normalization, the outline's title, level, page, kind, point and page size) and the legacy
editor's reads on the same file, with its 0-based pages + 1 (version, info, the raw XMP
bytes, encryption, page labels, layout, mode, viewer preferences, the open and named
destinations, attachments, scripts, the outline's title, URL, open state and object). By
design and counted, not hidden: the raw XMP differs from meta_xml (L87, B41), and an integer
page in a destination has a page here and none in the editor (b5, B42). The 4b function calls
document_info before each document's run, so its page comparison also shows that building the
snapshot changes no page.

4e.3 (step4e-scoping.md §5, b13): every page of every regression PDF from PdfEditor.page(n) on an
unedited editor against the Parser's page n, both renderable with the image bytes kept: every
public value of §8 (the same fields as 4b), the text in both modes, the encoded images (format,
colour model, size, box, a hash of the bytes) and a hash of render(1). No legacy side. Counted,
not hidden: a link's reversed /Rect, which the parser's one-page copy normalizes, and the AcroForm
/DR font timing keys, which only the editor's page has on a page without its own fonts.
"""

import codecs
import glob
import hashlib
import json
import math
import os
import re
import time
from collections import Counter
from dataclasses import dataclass, field
from types import SimpleNamespace
from typing import Any

import pytest
from docling_core.types.doc.base import BoundingBox, CoordOrigin

from docling_pdf import (
    _native as dp,
    pdf_parsers,  # type: ignore[attr-defined]
)
from docling_pdf.pdf_parser import (
    DoclingThreadedPdfParser,
    RenderConfig,
    ThreadedPdfParserConfig,
)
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
    if isinstance(a, list) and isinstance(b, list):  # nested lists with NaN (4d.3)
        return len(a) == len(b) and all(map(_same, a, b))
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


def _legacy_editor(path: str) -> Any:
    """The pybind11 editor, the legacy side (b17): the public PdfEditor runs
    on docling_pdf._native since 4f.6a."""
    editor = pdf_parsers.pdf_editor("fatal")
    assert editor.open_file(path, None, []), path
    return editor


def _editor_text(editor: Any, n: int, layout: bool) -> str:
    return editor.extract_text(n - 1, -1, layout=layout)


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
        native.document_info(doc)  # b15: building it must not change the pages below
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
        editor = _legacy_editor(path)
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
                SimpleNamespace(**editor.page_info(n - 1, -1)),
            )
            for mode in (dp.TextMode.plain, dp.TextMode.layout):
                t.check(
                    where,
                    f"text.{mode.name}",
                    [page.text(mode)],
                    [_editor_text(editor, n, mode is dp.TextMode.layout)],
                )
        editor.close()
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


# ---- 4c: render and encoded images -------------------------------------------

# A box in the cell frame, as fractions of the page size: fractional edges round both ways.
CROP = (0.13, 0.21, 0.77, 0.64)
FORMATS = {  # legacy get_image_format() -> ImageFormat
    "jpeg": dp.ImageFormat.jpeg,
    "jp2": dp.ImageFormat.jpx,
    "jbig2": dp.ImageFormat.jbig2,
    "raw": dp.ImageFormat.raw,
}
COLOR_MODELS = {  # legacy get_pil_mode() -> ColorModel
    "L": dp.ColorModel.gray,
    "RGB": dp.ColorModel.rgb,
    "CMYK": dp.ColorModel.cmyk,
    "1": dp.ColorModel.bilevel,
}


def _attempt(call: Any) -> Any:
    """The call's value, or the name of the exception it raised."""
    try:
        return call()
    except Exception as e:
        return f"raises {type(e).__name__}"


def _check_pixels(t: Tally, where: str, name: str, new: Any, old: Any) -> None:
    """A native Image against a legacy PIL image, byte for byte."""
    if isinstance(new, str) or isinstance(old, str):
        t.counts[f"{name}: both raise"] += isinstance(new, str) and isinstance(old, str)
        if not (isinstance(new, str) and isinstance(old, str)):
            t.mismatches.append(f"{where} {name}: {new!r}, legacy {old!r}")
        return
    a, b = bytes(new.pixels), old.tobytes()
    t.values[f"{name} (bytes)"] += len(b)
    if (new.width, new.height) != old.size or old.mode != "RGBA":
        t.mismatches.append(
            f"{where} {name}: {new.width}x{new.height}, legacy {old.size} {old.mode}"
        )
    elif a != b:
        diff = [abs(x - y) for x, y in zip(a, b) if x != y]
        t.mismatches.append(
            f"{where} {name}: {len(diff)} bytes differ, max {max(diff)}"
        )


def _check_encoded(t: Tally, where: str, page: dp.Page, decoder: Any) -> None:
    """Every EncodedImage against the legacy PdfImage of its IMAGES row."""
    new, old = page.encoded_images(), list(decoder.get_page_images())
    t.check(where, "encoded.count", [len(new)], [len(old)])
    for e, o in zip(new, old):
        t.values["encoded.bytes (bytes)"] += len(e.bytes)
        if e.bytes.tobytes() != o.get_image_as_bytes():
            t.mismatches.append(f"{where} encoded bytes: {len(e.bytes)} bytes differ")
        b = e.box
        t.check(
            where,
            "encoded.size, box",
            [e.width, e.height, b.x0, b.y0, b.x1, b.y1],
            [o.image_width, o.image_height, o.x0, o.y0, o.x1, o.y1],
        )
        fmt, mode = o.get_image_format(), o.get_pil_mode()
        t.counts[f"encoded format {e.format.name} (legacy {fmt!r})"] += 1
        t.counts[f"encoded colour model {e.color_model.name} (legacy {mode!r})"] += 1
        t.counts["encoded images without bytes"] += len(e.bytes) == 0
        if e.format != dp.ImageFormat.ccitt:  # by design (L82 D5): legacy says raw/jpeg
            t.check(where, "encoded.format", [e.format], [FORMATS.get(fmt)])
        if e.color_model != dp.ColorModel.other:  # by design (L82 D5): legacy says RGB
            t.check(
                where, "encoded.color_model", [e.color_model], [COLOR_MODELS.get(mode)]
            )


def _compare_render(t: Tally, where: str, page: dp.Page, old: Any) -> None:
    eager = dp.RenderConfig(scale=1.0)
    _check_pixels(
        t, where, "eager", _attempt(lambda: page.render(eager)), _attempt(old.get_image)
    )
    _check_pixels(
        t,
        where,
        "render(2) after eager 1",
        _attempt(lambda: page.render(2.0)),
        _attempt(lambda: old.get_image(scale=2.0)),
    )
    g = page.geometry
    x0, y0, x1, y1 = (f * s for f, s in zip(CROP, (g.width, g.height) * 2))
    crop = dp.RenderConfig(scale=1.0, crop=dp.Rect(x0, y0, x1, y1))
    box = BoundingBox(l=x0, b=y0, r=x1, t=y1, coord_origin=CoordOrigin.BOTTOMLEFT)
    _check_pixels(
        t,
        where,
        "crop",
        _attempt(lambda: page.render(crop)),
        _attempt(lambda: old.get_image(cropbox=box)),
    )
    _check_encoded(t, where, page, old._require_page_decoder())


def test_native_render_and_images_match_legacy_on_the_corpus() -> None:
    pdfs = sorted(glob.glob(REGRESSION_FOLDER))
    assert pdfs, "no regression corpus"
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=4, max_pending_results=32)
    legacy_render = RenderConfig()  # the defaults are the native ones (spec §7)
    legacy_render.scale = 1.0
    legacy = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(
            loglevel="fatal", threads=4, render_config=legacy_render
        )
    )
    t = Tally()
    start = time.monotonic()
    for path in pdfs:
        name = os.path.basename(path)
        selection = PARSER_PAGE_RESTRICTIONS.get(name)
        try:
            key = legacy.load(path, page_numbers=selection)
        except Exception:  # the legacy load error; the native load must fail too
            with pytest.raises(dp.Error):
                native.load(dp.Source.from_file(path))
            t.counts["documents that fail to load in both"] += 1
            continue
        old = {r.page_number: r for r in legacy.iterate_results()}
        legacy.unload(key)

        doc = native.load(dp.Source.from_file(path))
        options: dict[str, Any] = {
            "renderable": True,
            "keep_image_bytes": True,
            "eager": dp.RenderConfig(scale=1.0),
        }
        request = (
            dp.PageRequest.all(doc, **options)
            if selection is None
            else dp.PageRequest.pages(doc, selection, **options)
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
        for n in sorted(set(new) & set(old)):
            if new[n] and old[n].success:
                t.counts["pages"] += 1
                _compare_render(t, f"{name} p{n}", new[n].page, old[n])
        del new, old
    native.close()

    print(
        f"\nrender parity: {time.monotonic() - start:.0f} s, "
        f"{sum(t.values.values())} values compared"
    )
    for key_, count in sorted(t.counts.items()):
        print(f"  {key_}: {count}")
    for key_, count in sorted(t.values.items()):
        print(f"  {key_}: {count} values")
    for m in t.mismatches:
        print(f"  MISMATCH {m}")
    assert not t.mismatches, f"{len(t.mismatches)} mismatches"


# ---- 4d: DocumentInfo ----------------------------------------------------------

EDITOR_KINDS = {  # the legacy editor's destination kind names -> DestinationKind
    "/XYZ": dp.DestinationKind.xyz,
    "/Fit": dp.DestinationKind.fit,
    "/FitH": dp.DestinationKind.fit_h,
    "/FitV": dp.DestinationKind.fit_v,
    "/FitR": dp.DestinationKind.fit_r,
    "/FitB": dp.DestinationKind.fit_b,
    "/FitBH": dp.DestinationKind.fit_bh,
    "/FitBV": dp.DestinationKind.fit_bv,
}
METHODS = {m.name: m for m in dp.EncryptionMethod}  # the editor's method names


def _flatten(items: list[dict], key: str = "children") -> list[dict]:
    """A legacy outline tree, depth-first, as the OUTLINE rows."""
    out: list[dict] = []
    for item in items or []:
        out.append(item)
        out += _flatten(item.get(key) or [], key)
    return out


def _meta_xml(raw: bytes) -> str:
    """The legacy parser's meta_xml of the raw packet (annots.h:93-97, B41): every CR/LF
    run deleted, then every run of two or more ASCII spaces made one space."""
    text = re.sub(rb"\s{2,}", b" ", re.sub(rb"[\r\n]+", b"", raw))
    return text.decode("utf-8", errors="replace")


def _rows(table: Any, fields: list[str]) -> list[list]:
    """A DocumentInfo table as rows of the fields (a text field is a method)."""
    columns = [
        getattr(table, f)() if callable(getattr(table, f)) else getattr(table, f)
        for f in fields
    ]
    return [
        [v.tolist() if isinstance(v, memoryview) else v for v in row]
        for row in zip(*columns)
    ]


def _editor_destination(d: dict | None) -> list:
    """The legacy editor's {page (0-based), kind, arguments} as has_page, page, kind, arguments."""
    if d is None:
        return []
    page = d.get("page")
    return [
        page is not None,
        0 if page is None else page + 1,
        EDITOR_KINDS.get(d.get("kind") or "", dp.DestinationKind.unknown).value,
        [math.nan if a is None else float(a) for a in d.get("arguments") or []],
    ]


DESTINATION = ["has_page", "page", "kind", "arguments"]


def _compare_destinations(
    t: Tally, where: str, name: str, new: list, old: list
) -> None:
    """Destination records; an integer page (b5) has a page here and none in the editor
    (B42): counted, and the rest of the record compared."""
    for n, o in zip(new, old):
        if not o[0] and n[0]:
            t.counts[f"{name}: integer page, no editor page (B42, counted)"] += 1
            n[:2] = o[:2]
    t.check(where, name, new, old)


def _compare_info(
    t: Tally, name: str, info: dp.DocumentInfo, annots: dict, editor: Any
) -> None:
    """One document's DocumentInfo against the legacy parser's get_annotations() and the
    legacy editor's reads (0-based pages + 1)."""
    # the parser's sections
    t.check(name, "language", [info.language], [annots.get("language")])
    structure = annots.get("structure")
    marked = bool(structure.get("marked")) if isinstance(structure, dict) else False
    t.check(name, "marked", [info.marked], [marked])
    xmp = None if info.xmp is None else info.xmp.tobytes()
    meta_xml = annots.get("meta_xml")
    t.check(
        name, "xmp (normalized)", [None if xmp is None else _meta_xml(xmp)], [meta_xml]
    )
    if xmp is not None and xmp.decode("utf-8", errors="replace") != meta_xml:
        t.counts["xmp: raw packet != legacy meta_xml (L87, B41, counted)"] += 1

    outline = info.outline()
    parser_items = _flatten(annots.get("table_of_contents") or [])
    t.check(name, "outline.title", outline.title(), [i["title"] for i in parser_items])
    t.check(
        name,
        "outline.level",
        outline.level.tolist(),
        [i["level"] for i in parser_items],
    )
    for row, item in zip(outline, parser_items):
        d = item.get("destination")
        if d is None:  # the legacy JSON has a destination only with a page (4d.1 F3)
            t.check(
                name,
                "outline.has_page (no legacy destination)",
                [row.has_page],
                [False],
            )
            t.counts["outline items without a page"] += 1
            continue
        size = d["page_size"]
        point = d.get("point")
        t.check(
            name,
            "outline destination (parser)",
            [
                row.has_page,
                row.page,
                dp.DestinationKind(row.kind).name.upper(),
                row.page_width,
                row.page_height,
                row.has_point,
                [row.x, row.y] if row.has_point else None,
            ],
            [
                True,
                d["page_no"],
                d["kind"],
                size["width"],
                size["height"],
                point is not None,
                None if point is None else list(point),
            ],
        )
    editor_items = _flatten(editor.outline_tree())
    t.check(
        name,
        "outline title, url, open, object (editor)",
        [[r.title, r.url, r.open, r.object] for r in outline],
        [[i["title"], i["url"] or "", i["open"], i["id"]] for i in editor_items],
    )
    _compare_destinations(
        t,
        name,
        "outline page (editor)",
        [[r.has_page, r.page] for r in outline],
        [
            [i["page"] is not None, 0 if i["page"] is None else i["page"] + 1]
            for i in editor_items
        ],
    )

    # the editor's sections
    doc = editor.document_info()
    t.check(
        name,
        "version",
        [info.pdf_version, info.extension_level],
        [doc["pdf_version"], doc["extension_level"]],
    )
    t.check(name, "xmp (editor bytes)", [xmp], [doc["xmp"]])
    t.check(
        name,
        "info",
        _rows(info.info(), ["key", "value"]),
        sorted(map(list, doc["info"].items())),
    )
    e, old = info.encryption, doc["encryption"]
    t.check(
        name,
        "encryption",
        [
            e.encrypted,
            e.revision,
            e.version,
            e.permissions,
            e.stream_method,
            e.string_method,
            e.file_method,
        ],
        [False, 0, 0, 0, *[dp.EncryptionMethod.none] * 3]
        if old is None
        else [
            True,
            old["revision"],
            old["version"],
            old["permissions"],
            *(METHODS[old[f"{m}_method"]] for m in ("stream", "string", "file")),
        ],
    )
    t.counts["encrypted documents"] += old is not None
    labels = editor.page_labels()
    t.check(
        name,
        "page_label",
        [info.page_label(n) for n in range(1, len(labels) + 1)],
        labels,
    )
    settings = editor.document_settings()
    t.check(
        name,
        "page_layout, page_mode",
        [info.page_layout, info.page_mode],
        [settings["page_layout"], settings["page_mode"]],
    )
    prefs = info.viewer_preferences
    t.check(
        name,
        "viewer_preferences",
        [None if prefs is None else json.loads(prefs)],
        [settings["viewer_preferences"]],
    )
    _compare_destinations(
        t,
        name,
        "open_destination",
        _rows(info.open_destination(), DESTINATION),
        []
        if settings["open_destination"] is None
        else [_editor_destination(settings["open_destination"])],
    )
    named = info.named_destinations()
    old_named = editor.named_destinations()
    t.check(name, "named_destinations.name", named.name(), sorted(old_named))
    _compare_destinations(
        t,
        name,
        "named_destinations",
        _rows(named, DESTINATION),
        [_editor_destination(old_named[k]) for k in sorted(old_named)],
    )
    text_fields = [
        "name",
        "filename",
        "description",
        "mime_type",
        "creation_date",
        "modification_date",
    ]
    t.check(
        name,
        "attachments",
        _rows(info.attachments(), [*text_fields, "file_size"]),
        [
            [a[f] or "" for f in text_fields] + [a["size"] or 0]
            for a in editor.attachments()
        ],
    )
    scripts = editor.javascript()
    t.check(
        name,
        "scripts",
        _rows(info.scripts(), ["name", "script"]),
        sorted(map(list, scripts.items())),
    )
    for section, rows in (
        ("outline", len(outline)),
        ("named destinations", len(named)),
        ("attachments", len(editor.attachments())),
        ("scripts", len(scripts)),
    ):
        t.counts[f"documents with {section}"] += rows > 0
        t.counts[f"{section} rows"] += rows


def test_native_document_info_matches_legacy_on_the_corpus() -> None:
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
        try:
            key = legacy.load(path)
        except Exception:  # the legacy load error; the native load must fail too
            with pytest.raises(dp.Error):
                native.load(dp.Source.from_file(path))
            t.counts["documents that fail to load in both"] += 1
            continue
        annots = legacy._parser.get_annotations(
            key=key
        )  # the raw JSON, not the pydantic model
        legacy.unload(key)
        doc = native.load(dp.Source.from_file(path))
        info = native.document_info(doc)
        native.unload(doc)
        t.counts["documents"] += 1
        _compare_info(t, name, info, annots or {}, _legacy_editor(path))
    native.close()

    print(
        f"\ndocument info parity: {time.monotonic() - start:.0f} s, "
        f"{sum(t.values.values())} values compared"
    )
    for key_, count in sorted(t.counts.items()):
        print(f"  {key_}: {count}")
    for key_, count in sorted(t.values.items()):
        print(f"  {key_}: {count} values")
    for m in t.mismatches:
        print(f"  MISMATCH {m}")
    assert not t.mismatches, f"{len(t.mismatches)} mismatches"


# ---- 4f.4: the XMP text against today's _decode_xmp ----------------------------

# b6: the codecs the native decoder knows (codecs.lookup names); another declared codec reads as UTF-8
XMP_CODECS = {
    "utf-8",
    "utf-16",
    "utf-16-le",
    "utf-16-be",
    "utf-32",
    "utf-32-le",
    "utf-32-be",
    "iso8859-1",
    "ascii",
}


def test_native_xmp_text_matches_python_on_the_corpus() -> None:
    """4f.4 (step4f-scoping.md §5, b19): DocumentInfo.xmp_text of every regression PDF with an XMP
    packet equals today's docling_pdf._pdf_document._decode_xmp of the raw packet (DocumentInfo.xmp),
    document-level, no page decoded. A packet declaring a codec outside b6's nine would differ by
    design (native reads it as UTF-8) and is counted, not compared."""
    from docling_pdf._pdf_document import _declared_xml_encoding, _decode_xmp

    pdfs = sorted(glob.glob(REGRESSION_FOLDER))
    assert pdfs, "no regression corpus"
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=1, max_pending_results=1)
    t = Tally()
    start = time.monotonic()
    for path in pdfs:
        try:
            doc = native.load(dp.Source.from_file(path))
        except dp.Error:
            t.counts["documents that fail to load"] += 1
            continue
        info = native.document_info(doc)
        native.unload(doc)
        t.counts["documents"] += 1
        if info.xmp is None:
            assert info.xmp_text is None
            continue
        raw = info.xmp.tobytes()
        t.counts["documents with XMP"] += 1
        try:
            raw.decode("utf-8")
        except UnicodeDecodeError:
            t.counts["packets that are not valid UTF-8"] += 1
        declared = _declared_xml_encoding(raw[:256].decode("ascii", errors="replace"))
        try:
            known = codecs.lookup(declared).name in XMP_CODECS
        except LookupError:
            known = False
        if not known:
            t.counts[f"packets declaring {declared} (outside b6, counted)"] += 1
            continue
        t.check(os.path.basename(path), "xmp_text", [info.xmp_text], [_decode_xmp(raw)])
    native.close()

    print(
        f"\nXMP text parity: {time.monotonic() - start:.0f} s, "
        f"{sum(t.values.values())} values compared"
    )
    for key_, count in sorted(t.counts.items()):
        print(f"  {key_}: {count}")
    for m in t.mismatches:
        print(f"  MISMATCH {m[:300]}")
    assert not t.mismatches, f"{len(t.mismatches)} mismatches"


# ---- 4e.3: the editor's page(n) against the parser's page --------------------


def _page_values(page: dp.Page) -> dict[str, list]:
    """Every public value of a renderable page with image bytes, by table.field."""
    v: dict[str, list] = {}
    for kind_name, (kind, _) in KINDS.items():
        cells = page.cells(kind)
        for f in CELL_SCALARS:
            v[f"{kind_name}.{f}"] = cells.column(f).tolist()
        for f in CELL_TEXT:
            v[f"{kind_name}.{f}"] = getattr(cells, f)()
    shapes = page.shapes()
    for f in ("x", "y", "dash_array"):
        v[f"shapes.{f}"] = [a.tolist() for a in getattr(shapes, f)()]
    rgb = [f"rgb_{s}_{c}" for s in ("stroking", "filling") for c in "rgb"]
    for f in [*BOX, *SHAPE_SCALARS, *rgb]:
        v[f"shapes.{f}"] = shapes.column(f).tolist()
    images = page.images()
    for f in IMAGE_SCALARS:
        v[f"images.{f}"] = images.column(f).tolist()
    widgets = page.widgets()
    for f in [*BOX, "field_flags"]:
        v[f"widgets.{f}"] = widgets.column(f).tolist()
    for f in WIDGET_TEXT:
        v[f"widgets.{f}"] = getattr(widgets, f)()
    links = page.hyperlinks()
    for f in BOX:
        v[f"hyperlinks.{f}"] = links.column(f).tolist()
    v["hyperlinks.uri"] = links.uri()
    v["timings.key"] = sorted(page.timings().key())  # the values are times
    g = page.geometry
    for name in ("media", "crop", "bleed", "trim", "art"):
        r = getattr(g, name)
        v[f"geometry.{name}"] = [r.x0, r.y0, r.x1, r.y1]
    v["geometry.size"] = [g.width, g.height, g.rotation, g.user_unit]
    for table in ("shape_lines", "connected_shape_bounds"):
        t = getattr(page, table)()
        v[table] = [list(b) for b in zip(*(t.column(f).tolist() for f in BOX))]
    v["text"] = [page.text(dp.TextMode.plain), page.text(dp.TextMode.layout)]
    v["encoded_images"] = [
        [e.format.name, e.color_model.name, e.width, e.height, e.bits_per_component]
        for e in page.encoded_images()
    ]
    v["encoded_images.box, bytes"] = [
        [
            *(e.box.x0, e.box.y0, e.box.x1, e.box.y1),
            hashlib.blake2b(e.bytes).hexdigest(),
        ]
        for e in page.encoded_images()
    ]
    image = page.render(1.0)
    v["render(1)"] = [
        image.width,
        image.height,
        hashlib.blake2b(image.pixels).hexdigest(),
    ]
    return v


# The AcroForm /DR fonts, which the decoder loads from the document root (page.h
# load_acroform_dr_fonts); the parser's one-page copy has no /AcroForm on a page without
# annotations (document.h: fixCopiedAnnotations runs only when /Annots is non-empty).
DR_FONT_KEYS = {
    "decode_fonts_total",
    *("font: font-chars", "font: font-cmap", "font: font-cmap-resources"),
    *("font: init-copy", "font: init-metrics"),
}


def _known_route_differences(t: Tally, new: dict, old: dict) -> None:
    """The editor decodes the document's own page, the parser a one-page copy: two counted
    differences, compared after this (4e.3 report §5)."""
    # 1. qpdf's fixCopiedAnnotations writes a copied link's /Rect normalized; the editor keeps
    #    the file's order, so a reversed /Rect gives y0 > y1 (or x0 > x1) on the editor's side
    for lo, hi in (("x0", "x1"), ("y0", "y1")):
        a, b = new[f"hyperlinks.{lo}"], new[f"hyperlinks.{hi}"]
        reversed_ = sum(x > y for x, y in zip(a, b))
        if reversed_:
            t.counts[f"links with a reversed /Rect, {lo} > {hi} (editor: raw)"] += (
                reversed_
            )
            new[f"hyperlinks.{lo}"] = list(map(min, a, b))
            new[f"hyperlinks.{hi}"] = list(map(max, a, b))
    # 2. the /DR fonts' timing keys on a page that decodes no font of its own
    extra = set(new["timings.key"]) - set(old["timings.key"])
    if (
        extra
        and extra <= DR_FONT_KEYS
        and set(old["timings.key"]) <= set(new["timings.key"])
    ):
        t.counts["pages with the AcroForm /DR font timings (editor only)"] += 1
        new["timings.key"] = old["timings.key"]


def test_editor_page_matches_parser_page_on_the_corpus() -> None:
    """4e.3 (step4e-scoping.md §5, b13; spec §11): for an unedited document, PdfEditor.page(n)
    equals the Parser's page n, every public value on every page of the corpus, including a
    render at scale 1 and the encoded images, except two differences of the two routes that
    _known_route_differences counts by name. The non-public colour-space description that names
    object numbers (scoping F2, probe 3) is not part of a page's public tables. DOCLING_PDF_TEST_NATIVE_PARITY_LIMIT=n takes the first n documents (the bite's
    sample)."""
    pdfs = sorted(glob.glob(REGRESSION_FOLDER))
    assert pdfs, "no regression corpus"
    limit = os.getenv("DOCLING_PDF_TEST_NATIVE_PARITY_LIMIT")
    pdfs = pdfs[: int(limit)] if limit else pdfs
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=4, max_pending_results=32)
    t = Tally()
    start = time.monotonic()
    for path in pdfs:
        name = os.path.basename(path)
        source = dp.Source.from_file(path)
        try:
            doc = native.load(source)
        except dp.Error:  # the editor must refuse the file too
            with pytest.raises(dp.Error):
                dp.PdfEditor(source=source)
            t.counts["documents that fail to open in both"] += 1
            continue
        parsed = {
            r.page_number: r
            for r in native.run([dp.PageRequest.all(doc, True, keep_image_bytes=True)])
        }
        native.unload(doc)
        editor = dp.PdfEditor(source=source)
        t.counts["documents"] += 1
        t.check(name, "page_count", [editor.page_count()], [len(parsed)])
        for n, result in sorted(parsed.items()):
            where = f"{name} p{n}"
            try:
                page = editor.page(n, True, keep_image_bytes=True)
            except dp.Error as error:
                t.check(
                    where,
                    "page error",
                    [type(error).__name__],
                    [type(result.error).__name__],
                )
                t.counts["pages that fail in both"] += 1
                continue
            if not result:
                t.mismatches.append(
                    f"{where}: the parser fails ({result.error}), the editor not"
                )
                continue
            t.counts["pages"] += 1
            new, old = _page_values(page), _page_values(result.page)
            _known_route_differences(t, new, old)
            for key_ in old:
                t.check(where, key_, new[key_], old[key_])
        assert editor.is_modified is False
        editor.close()
    native.close()

    print(
        f"\neditor page parity: {time.monotonic() - start:.0f} s, "
        f"{sum(t.values.values())} values compared"
    )
    for key_, count in sorted(t.counts.items()):
        print(f"  {key_}: {count}")
    for key_, count in sorted(t.values.items()):
        print(f"  {key_}: {count} values")
    for m in t.mismatches:
        print(f"  MISMATCH {m}")
    assert not t.mismatches, f"{len(t.mismatches)} mismatches"
