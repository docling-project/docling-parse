"""Corpus parity of the native editor's pages against the native parser's (4e.3; moved
here from `test_regression_native_parity.py` in 5b.2 so that it needs no legacy module).

Opt-in: set DOCLING_PDF_TEST_NATIVE_PARITY=1. The corpus runs once per slice through the
common engine (L62 (3)), so the whole suite does not repeat it.

4e.3 (step4e-scoping.md §5, b13): every page of every regression PDF from PdfEditor.page(n) on an
unedited editor against the Parser's page n, both renderable with the image bytes kept: every
public value of §8 (the same fields as 4b), the text in both modes, the encoded images (format,
colour model, size, box, a hash of the bytes) and a hash of render(1). No legacy side. Counted,
not hidden: a link's reversed /Rect, which the parser's one-page copy normalizes, and the AcroForm
/DR font timing keys, which only the editor's page has on a page without its own fonts.
"""

import glob
import hashlib
import math
import os
import time
from collections import Counter
from dataclasses import dataclass, field
from typing import Any

import pytest

from docling_pdf import _native as dp
from tests.data_utils import DATASET_REGRESSION_DIR

pytestmark = pytest.mark.skipif(
    os.getenv("DOCLING_PDF_TEST_NATIVE_PARITY") != "1",
    reason="opt-in corpus run: DOCLING_PDF_TEST_NATIVE_PARITY=1",
)

REGRESSION_FOLDER = os.fspath(DATASET_REGRESSION_DIR / "*.pdf")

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
SHAPE_SCALARS = [
    *("has_graphics_state", "line_width", "miter_limit", "line_cap", "line_join"),
    *("dash_phase", "flatness"),
]
KINDS = {
    "char": dp.CellKind.char_cells,
    "word": dp.CellKind.word_cells,
    "line": dp.CellKind.line_cells,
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


def _page_values(page: dp.Page) -> dict[str, list]:
    """Every public value of a renderable page with image bytes, by table.field."""
    v: dict[str, list] = {}
    for kind_name, kind in KINDS.items():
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
    v["timings.step"] = sorted(page.timings().step())  # the values are times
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
    extra = set(new["timings.step"]) - set(old["timings.step"])
    if (
        extra
        and extra <= DR_FONT_KEYS
        and set(old["timings.step"]) <= set(new["timings.step"])
    ):
        t.counts["pages with the AcroForm /DR font timings (editor only)"] += 1
        new["timings.step"] = old["timings.step"]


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
