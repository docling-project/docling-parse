"""docling_pdf._native (steps 3c, 4a.3, 4d.3): the conformance rows and the lifetime rules.

Every row of tests/conformance/slice.tsv and docinfo.tsv runs through the nanobind
binding, as tests/c/c_consumer.c and tests/cpp/test_sdk_conformance.cpp run them
through C and C++ (docs/api/spec.md §10). test_view_after_release is plan §14 3c's exit
proof: a column read after its page is closed and every other wrapper is gone.
"""

import copy
import gc
import os
import pickle
import subprocess
import sys
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import pytest

from docling_pdf import _native as dp
from tests.pdf_builder import build_pdf, content_stream

CONFORMANCE = Path(__file__).parent / "conformance"
ASSETS = Path(dp.__file__).parent / "pdf_resources"

dp.set_log_level(dp.LogLevel.fatal)  # first (L53)


@dataclass
class Row:
    tsv: str  # slice or docinfo (4d.3)
    line: int
    file: str
    verb: str
    args: list[str]
    exp: list[str]
    exp_raw: str
    tol: float
    opts: dict[str, str]  # the decode options: the name=value args (4b.2)

    @property
    def argn(self) -> list[float]:
        return [_number(a) for a in self.args]

    @property
    def expn(self) -> list[float]:
        return [_number(e) for e in self.exp]


def _number(s: str) -> float:
    try:
        return float(s)
    except ValueError:
        return float("nan")  # a name among numbers (as from_chars leaves it)


def _split(f: str) -> list[str]:
    return [] if f == "-" else f.replace(",", " ").split()


def _rows() -> list[Row]:
    rows: list[Row | None] = []
    for tsv in ("slice", "docinfo"):  # docinfo.tsv stays its own file (L91 D1)
        lines = (CONFORMANCE / f"{tsv}.tsv").read_text(encoding="utf-8").splitlines()
        rows += [_row(tsv, lineno, line) for lineno, line in enumerate(lines, 1)]
    return [r for r in rows if r is not None]


def _row(tsv: str, lineno: int, line: str) -> Row | None:
    if not line or line.startswith("#"):
        return None
    f = line.split("\t")
    assert len(f) == 5, f"{tsv}.tsv:{lineno}: expected 5 tab-separated fields"
    tol = _split(f[4])
    args = _split(f[2])
    return Row(
        tsv,
        lineno,
        f[0],
        f[1],
        [a for a in args if "=" not in a],
        _split(f[3]),
        f[3],
        float(tol[0]) if tol else 0.0,
        dict(a.split("=", 1) for a in args if "=" in a),
    )


# The class each category raises (scoping b9); the edit categories raise Error until 4e.
ERROR_TYPES = {
    dp.ErrorCategory.password: dp.PasswordError,
    dp.ErrorCategory.damaged: dp.DamagedError,
    dp.ErrorCategory.unsupported: dp.UnsupportedError,
    dp.ErrorCategory.io: dp.IoError,
    dp.ErrorCategory.unknown: dp.UnknownError,
    dp.ErrorCategory.invalid_argument: dp.InvalidArgumentError,
    dp.ErrorCategory.missing_content: dp.MissingContentError,
    dp.ErrorCategory.closed: dp.ClosedError,
    dp.ErrorCategory.cancelled: dp.CancelledError,
    dp.ErrorCategory.fatal: dp.FatalError,
    dp.ErrorCategory.internal: dp.InternalError,
}


def _status(call: Any, password_supplied: bool | None = None) -> str:
    """Runs `call`; "ok" or the error's category name.

    Every error must be its category's class; a PasswordError must say whether
    the source carried a password.
    """
    try:
        call()
    except dp.Error as e:
        assert str(e), "an error without a message"
        assert type(e) is ERROR_TYPES.get(e.category, dp.Error), type(e)
        if isinstance(e, dp.PasswordError) and password_supplied is not None:
            assert e.password_supplied is password_supplied
        return e.category.name
    return "ok"


# The render options of the rows (4c.1, spec §10): name=value args that go to a
# RenderConfig, not to the request; crop and color_widgets take a:b:c:d.
RENDER_OPTIONS = {
    "canvas_width",
    "canvas_height",
    "crop",
    "format",
    "render_text",
    "render_shapes",
    "render_shadings",
    "render_non_rect_clip_masks",
    "render_soft_masks",
    "min_stroke_width",
    "resolve_fonts",
    "use_embedded_fonts",
    "font_similarity_cutoff",
    "fit_glyph_bbox_to_target",
    "draw_text_bbox",
    "draw_text_basepoint",
    "display_widgets",
    "color_widgets",
}


def _render_config(row: Row) -> dp.RenderConfig:
    """The row's render options; the scale is args[1] unless it is "-"."""
    kw: dict[str, Any] = {} if row.args[1] == "-" else {"scale": row.argn[1]}
    for name, value in row.opts.items():
        if name not in RENDER_OPTIONS:
            continue
        v = [float(x) for x in value.split(":")]
        if name == "crop":
            kw[name] = dp.Rect(*v)
        elif name == "color_widgets":
            kw[name] = [int(x) for x in v]
        elif name == "format":
            kw[name] = dp.PixelFormat(int(v[0]))
        elif name in ("canvas_width", "canvas_height"):
            kw[name] = int(v[0])
        elif name in ("min_stroke_width", "font_similarity_cutoff"):
            kw[name] = v[0]
        else:
            kw[name] = v[0] != 0
    return dp.RenderConfig(**kw)


def _unbindable_format(row: Row) -> bool:
    """A format outside PixelFormat: the binding refuses it before the library."""
    value = row.opts.get("format")
    return value is not None and int(value) not in {f.value for f in dp.PixelFormat}


def _address(image: dp.Image) -> int:
    """Where the image's pixels are: the eager image is one shared buffer."""
    np = pytest.importorskip("numpy")
    return int(np.asarray(image.pixels).__array_interface__["data"][0])


def _render_row(row: Row) -> None:
    """eager and render_after_eager (4c.1; the C runner's render_row says what they check)."""
    path, number = CONFORMANCE / row.file, int(row.args[0])

    def page(eager: dp.RenderConfig | None) -> dp.Page:
        return _doc(path, 2, True, row.opts, eager).pages[number]

    if row.verb == "eager" and not row.exp[0].isdigit():
        assert (
            _status(lambda: _doc(path, 1, True, row.opts, _render_config(row)))
            == (row.exp[0])
        )
        return
    if row.verb == "eager":
        config, other, cropped = (_render_config(row) for _ in range(3))
        other.min_stroke_width = 7
        pa, pb = page(config), page(None)
        g = pa.geometry
        cropped.crop = dp.Rect(
            g.width / 4, g.height / 4, 3 * g.width / 4, 3 * g.height / 4
        )
        first, second, plain = pa.render(config), pa.render(config), pb.render(config)
        assert [first.width, first.height, first.stride] == [int(e) for e in row.exp]
        assert _address(first) == _address(second), "render(cfg) is not the eager image"
        assert bytes(first.pixels) == bytes(plain.pixels)
        assert _address(pa.render(other)) != _address(first)
        assert bytes(pa.render(cropped).pixels) == bytes(pb.render(cropped).pixels)
        assert "render_page" in pa.timings().key()
        assert "render_page" not in pb.timings().key()
        return
    coarse, fine = (
        dp.RenderConfig(scale=row.argn[1]),
        dp.RenderConfig(scale=row.argn[2]),
    )
    reference = bytes(page(fine).render(fine).pixels)
    got = [bytes(page(e).render(fine).pixels) == reference for e in (coarse, None)]
    assert ["equal" if same else "unequal" for same in got] == row.exp


@dataclass
class Doc:
    """One document, run to the end."""

    source: dp.Source
    parser: dp.Parser
    run: dp.Run
    id: int
    total: int
    order: list[int] = field(default_factory=list)
    pages: dict[int, dp.Page] = field(default_factory=dict)


def _options(opts: dict[str, str], renderable: bool = False) -> dict[str, Any]:
    """The PageRequest keyword arguments of a row's name=value args, over `renderable`."""
    kw: dict[str, Any] = {"renderable": renderable}
    for name, value in opts.items():
        if name in RENDER_OPTIONS:
            continue  # a RenderConfig's (_render_config)
        if name == "page_boundary":
            kw[name] = getattr(
                dp.PageBoundary, value, value
            )  # a box outside the enum stays a str
        elif name == "min_visible_clip_extent":
            kw[name] = float(value)
        else:
            kw[name] = value != "0"
    return kw


def _doc(
    path: Path,
    threads: int = 2,
    renderable: bool = True,
    opts: dict[str, str] | None = None,
    eager: dp.RenderConfig | None = None,
    password: str | None = None,
) -> Doc:
    source = dp.Source.from_file(path, password)  # os.PathLike (L62 (d))
    parser = dp.Parser(threads=threads, max_pending_results=4)
    doc_id = parser.load(source)
    kw = _options(opts or {}, renderable)
    run = parser.run([dp.PageRequest.all(doc_id, eager=eager, **kw)])
    d = Doc(source, parser, run, doc_id, run.total)
    for result in run:
        assert result and result.document == doc_id
        assert result.page.number == result.page_number
        d.order.append(result.page_number)
        d.pages[result.page_number] = result.page
    return d


KINDS = {
    "char": dp.CellKind.char_cells,
    "word": dp.CellKind.word_cells,
    "line": dp.CellKind.line_cells,
}


def _table(page: dp.Page, name: str) -> Any:
    if name in KINDS:
        return page.cells(KINDS[name])
    return getattr(page, name)()  # shapes, images, widgets, hyperlinks, timings


# The DocumentInfo tables: "doc" in the page column (4d.1, 4d.2).
INFO_TABLES = {
    "outline",
    "info",
    "named_destinations",
    "open_destination",
    "attachments",
    "scripts",
}


def _other_owner(row: Row) -> bool:
    """A page table kind with "doc", or a DocumentInfo kind with a page number."""
    return (row.args[0] == "doc") != (row.args[1] in INFO_TABLES)


def _table_of(row: Row, d: "Doc", page: dp.Page | None) -> Any:
    """The row's table: a page's, or with "doc" the loaded document's DocumentInfo table."""
    if row.args[0] == "doc":
        return getattr(d.parser.document_info(d.id), row.args[1])()
    assert page is not None
    return _table(page, row.args[1])


def _request(
    args: list[str], doc: int, opts: dict[str, str] | None = None
) -> dp.PageRequest:
    """A request from selection tokens: all | range a b | pages a b ..."""
    kw = _options(opts or {})
    if args and args[0] == "range":
        return dp.PageRequest.range(doc, int(args[1]), int(args[2]), **kw)
    if args and args[0] == "pages":
        return dp.PageRequest.pages(doc, [int(a) for a in args[1:]], **kw)
    return dp.PageRequest.all(doc, **kw)


def _requests(
    args: list[str], doc: int, opts: dict[str, str] | None = None
) -> list[dp.PageRequest]:
    """The requests of the args, split at "/"."""
    text = " ".join(args).split("/")
    return [_request(part.split(), doc, opts) for part in text]


def _unbindable_boundary(row: Row) -> bool:
    """A page_boundary outside PageBoundary (trim): the binding refuses it before the library."""
    value = row.opts.get("page_boundary")
    return value is not None and not hasattr(dp.PageBoundary, value)


def _drain(run: dp.Run, doc: int | None = None) -> list[int]:
    """Reads a run to its end: the pages' numbers, sorted (L62: no order is promised)."""
    pages = []
    for result in run:
        assert result and (doc is None or result.document == doc)
        assert result.page.number == result.page_number
        pages.append(result.page_number)
    return sorted(pages)


def _contract_row(row: Row) -> None:
    """The request/run contract (4a.2). One worker and one pending result keep a run
    running until the row consumes it."""
    v, want = row.verb, (row.exp[0] if row.exp else "")
    pages = [int(e) for e in row.exp if e.isdigit()]
    source = dp.Source.from_file(CONFORMANCE / row.file)
    parser = dp.Parser(threads=1, max_pending_results=1)
    try:
        doc = parser.load(source)
    except dp.DamagedError as error:
        # As tests/test_unit_damaged_pages.py: only the system-qpdf build sets the variable (L38).
        if os.getenv(
            "DOCLING_PDF_TEST_SYSTEM_QPDF"
        ) == "11" and "unable to find trailer dictionary" in str(error):
            pytest.skip("qpdf < 12 does not recover a file without a trailer")
        raise

    if v == "select":
        run = parser.run(_requests(row.args, doc))
        assert run.total == len(pages)
        assert _drain(run, doc) == pages
    elif v in ("select_error", "overlap") and _unbindable_boundary(row):
        # as log_level 9: a box outside the enum cannot reach the library (TypeError)
        assert want == "invalid_argument"
        with pytest.raises(TypeError):
            _requests(row.args, doc, row.opts)
    elif v in ("select_error", "overlap"):
        assert _status(lambda: parser.run(_requests(row.args, doc, row.opts))) == want
    elif v == "request_renderable":
        first, second = int(row.args[0]), int(row.args[1])
        run = parser.run(
            [
                dp.PageRequest.pages(doc, [first], renderable=True),
                dp.PageRequest.pages(doc, [second]),
            ]
        )
        seen = 0
        for result in run:
            which = 0 if result.page_number == first else 1
            assert result.page.is_renderable == (which == 0)
            assert _status(lambda: result.page.render(1.0)) == row.exp[which]
            seen += 1
        assert seen == 2
    elif v == "second_run":
        run = parser.run([dp.PageRequest.all(doc)])
        if row.args[0] == "running":
            assert _status(lambda: parser.run([dp.PageRequest.all(doc)])) == want
        else:
            _drain(run, doc)
            doc2 = parser.load(source)  # between runs
            retry = parser.run([dp.PageRequest.all(doc), dp.PageRequest.all(doc2)])
            assert _drain(retry) == pages
    elif v == "load_during_run":
        run = parser.run([dp.PageRequest.all(doc)])
        assert _status(lambda: parser.load(source)) == want
    elif v == "detached":
        old = parser.run([dp.PageRequest.all(doc)])
        cancelled = row.args[0] == "next"
        if cancelled:
            old.cancel()
        _drain(old, doc)
        run = parser.run([dp.PageRequest.all(doc)])
        if cancelled:
            assert old.next() is None  # its stored state: cancelled
        elif row.args[0] == "cancel":
            old.cancel()
            old.cancel_document(doc)
        else:
            old.close()
        assert _drain(run, doc) == pages
    elif v == "cancel_document":
        doc2 = parser.load(source)
        run = parser.run([dp.PageRequest.all(doc), dp.PageRequest.all(doc2)])
        run.cancel_document(doc)
        run.cancel_document(doc)
        run.cancel_document(999)
        assert _drain(run, doc2) == pages
    elif v == "cancel_run":
        run = parser.run([dp.PageRequest.all(doc)])
        run.cancel()
        run.cancel()
        assert list(run) == []  # A4: iteration simply stops
        assert run.next() is None and run.next() is None
        run.cancel()
    elif v == "unload":
        run = parser.run([dp.PageRequest.all(doc)])
        if row.args[0] == "done":
            _drain(run, doc)
            assert _status(lambda: parser.unload(doc)) == want
            assert _status(lambda: parser.page_count(doc)) == "invalid_argument"
        else:
            assert _status(lambda: parser.unload(doc)) == want
            run.cancel()
            parser.unload(doc)  # cancel, then unload
    elif v == "view_after_unload":
        run = parser.run([dp.PageRequest.pages(doc, [int(row.args[0])])])
        taken = run.next()
        assert taken
        page = taken.page
        _drain(run, doc)
        parser.unload(doc)
        table = page.cells(KINDS[row.args[1]])
        assert table.column(row.args[2])[0] == pytest.approx(row.expn[0], abs=row.tol)
        assert table.text()[0] == row.exp[1]
    elif v == "info_after_unload":
        # document_info while a run is running (b2); its columns and row views outlive the
        # info, the unload, the run, parser and source (4d.1)
        run = parser.run([dp.PageRequest.all(doc)])
        info = parser.document_info(doc)
        assert info.language == row.exp[2]
        outline = info.outline()
        item, page_column = outline[0], outline.page
        info.close()
        outline.close()
        _drain(run, doc)
        parser.unload(doc)
        assert _status(lambda: parser.document_info(doc)) == "invalid_argument"
        for handle in (run, parser, source):
            handle.close()
        del info, outline, run, parser, source
        gc.collect()
        assert item.title == row.exp[0]
        assert memoryview(page_column.tobytes()).cast("i")[0] == int(row.exp[1])
    elif v == "page_error":
        # the failing (last) page's request first; pages 1..n-1 must all arrive (L67 (3))
        n = int(row.args[0])
        errors, healthy = 0, []
        for result in parser.run(
            [dp.PageRequest.pages(doc, [n]), dp.PageRequest.range(doc, 1, n - 1)]
        ):
            if result:
                healthy.append(result.page_number)
                continue
            errors += 1
            assert result.page_number == int(row.args[0])
            assert result.error is not None
            assert result.error.page_number == result.page_number
            assert f"page {row.args[0]}" in str(result.error)
            assert _status(lambda: result.page) == want  # raised as UnknownError
        assert errors == 1
        assert sorted(healthy) == list(range(1, n))
    else:
        pytest.fail(f"unknown verb {v}")


CONTRACT_VERBS = {
    "select",
    "select_error",
    "overlap",
    "request_renderable",
    "second_run",
    "load_during_run",
    "detached",
    "cancel_document",
    "cancel_run",
    "unload",
    "view_after_unload",
    "page_error",
    "info_after_unload",
}


CONTENT_VERBS = {
    "text",
    "geometry",
    "f64",
    "i32",
    "u8",
    "i64",
    "column",
    "points",
    "intersects",
    "page_text",
    "shape_lines",
    "connected_bounds",
}


def _content_row(row: Row, d: Doc, page: dp.Page | None) -> None:
    """The verbs that read one page's content (3b, 4b.1, 4b.2), or with "doc" a
    DocumentInfo table (4d.1, 4d.2)."""
    v, want = row.verb, (row.exp[0] if row.exp else "")
    if v == "text":
        # field `text` unless args[3] names one; row `*` is any row; `-` expects ""
        table = _table_of(row, d, page)
        name = row.args[3] if len(row.args) > 3 else "text"
        texts = getattr(table, name)()
        expected = "" if row.exp_raw == "-" else row.exp_raw
        if row.args[2] == "*":
            assert expected in texts
            assert expected in [getattr(r, name) for r in table]
        else:
            i = int(row.args[2])
            assert texts[i] == expected
            assert getattr(table[i], name) == expected  # the row view
    elif v == "geometry":
        assert page is not None
        g = page.geometry
        what = row.args[1]
        if what in ("media", "crop", "bleed", "trim", "art"):
            box = getattr(g, what)
            got = [box.x0, box.y0, box.x1, box.y1]
        elif what == "size":
            got = [g.width, g.height]
        else:
            got = [getattr(g, what)]  # rotation, user_unit
        assert got == pytest.approx(row.expn, abs=row.tol)
    elif v in ("f64", "i32", "u8", "i64"):
        table = _table_of(row, d, page)
        i, name = int(row.args[2]), row.args[3]
        got = table.column(name)[i]
        assert table.column(name).format == {"f64": "d", "i32": "i", "u8": "B"}.get(
            v, "q"
        )
        assert got == pytest.approx(row.expn[0], abs=row.tol if v == "f64" else 0)
        assert getattr(table, name)[i] == got  # the typed property
        assert getattr(table[i], name) == got  # the row view reads the same value
    elif v == "column":
        # a multi-row, non-unit-stride column: zero-copy, strided, read-only
        assert page is not None
        cells = page.cells(KINDS[row.args[1]])
        col = getattr(cells, row.args[2])
        assert len(col) == len(row.exp) >= 2
        assert col.readonly and col.ndim == 1 and col.format == "d"
        assert col.strides[0] > 8 and col.strides[0] % 8 == 0
        assert not col.c_contiguous
        assert col.tolist() == pytest.approx(row.expn, abs=row.tol)
        assert [getattr(c, row.args[2]) for c in cells] == pytest.approx(
            row.expn, abs=row.tol
        )
    elif v == "points":
        # a SPAN_F64 field of one row: the table's per-row views and the row view's;
        # an expected nan matches a NaN (4d.1)
        table = _table_of(row, d, page)
        i, name = int(row.args[2]), row.args[3]
        want_points = pytest.approx(row.expn, abs=row.tol, nan_ok=True)
        assert getattr(table, name)()[i].tolist() == want_points
        assert getattr(table[i], name).tolist() == want_points
    elif v == "intersects":
        assert page is not None
        mask = getattr(dp.ContentMask, row.args[1])
        box = dp.Rect(*row.argn[2:6])
        if want.isdigit():
            assert page.intersects(box, mask) == bool(int(row.exp[0]))
        else:
            assert _status(lambda: page.intersects(box, mask)) == want
    elif v == "page_text":
        # read after the run, parser and source are released: the text is the page's
        assert page is not None
        for handle in (d.run, d.parser, d.source):
            handle.close()
        d.pages.clear()
        gc.collect()
        mode = getattr(dp.TextMode, row.args[1], None)
        if mode is None:
            # as log_level 9: a mode outside the enum cannot reach the library (TypeError)
            assert want == "invalid_argument"
            with pytest.raises(TypeError):
                page.text(row.args[1])  # type: ignore[arg-type]
        elif want in ("missing_content", "invalid_argument"):
            assert _status(lambda: page.text(mode)) == want
        else:
            assert page.text(mode) == row.exp_raw.replace("\\n", "\n")
    elif v in ("shape_lines", "connected_bounds"):

        def query() -> dp.BoxTable:
            assert page is not None
            if v == "shape_lines":
                return page.shape_lines(
                    horizontal=row.argn[1] != 0,
                    vertical=row.argn[2] != 0,
                    tolerance=row.argn[3],
                )
            return page.connected_shape_bounds(tolerance=row.argn[1])

        if want in ("missing_content", "invalid_argument"):
            assert _status(query) == want
        else:
            boxes = query()
            columns = [boxes.x0, boxes.y0, boxes.x1, boxes.y1]
            assert all(c.c_contiguous and c.format == "d" for c in columns)
            got = [x for i in range(len(boxes)) for x in (c[i] for c in columns)]
            assert got == pytest.approx(row.expn, abs=row.tol)
    else:
        pytest.fail(f"unknown verb {v}")


def _image_row(row: Row, page: dp.Page) -> None:
    """The verbs that render a page or read its encoded images (3b, 4c.1, 4c.2)."""
    v, want = row.verb, (row.exp[0] if row.exp else "")
    if v in ("render", "pixel") and _unbindable_format(row):
        # as log_level 9: a format outside the enum cannot reach the library
        assert want == "invalid_argument"
        with pytest.raises(TypeError):
            dp.RenderConfig(format=int(row.opts["format"]))  # type: ignore[arg-type]
    elif v in ("render", "pixel"):

        def render() -> dp.Image:
            # with render options through a RenderConfig (4c.1), else render(scale)
            if RENDER_OPTIONS & row.opts.keys():
                return page.render(_render_config(row))
            return page.render(row.argn[1])

        if not want.isdigit():
            assert _status(render) == want
            return
        image = render()
        px = image.pixels
        assert image.format == dp.PixelFormat.rgba8
        assert px.shape == (image.height, image.width, 4)
        assert (
            px.strides == (image.stride, 4, 1)
            and px.readonly
            and px.nbytes == image.stride * image.height
        )
        if v == "render":
            assert [image.width, image.height, image.stride] == [
                int(e) for e in row.exp
            ]
        else:
            x, y = int(row.args[2]), int(row.args[3])
            assert [px[y, x, c] for c in range(4)] == [int(e) for e in row.exp]
    elif v == "encoded" and want in ("missing_content", "invalid_argument"):
        i = int(row.args[1])
        assert _status(lambda: (page.encoded_images(), page.encoded_image(i))) == want
    elif v == "encoded":
        # the C runner says what the expected tokens are (4c.2)
        i = int(row.args[1])
        every, enc, images = (
            page.encoded_images(),
            page.encoded_image(i),
            page.images(),
        )
        data = enc.bytes
        assert len(every) == len(images), "count is not the IMAGES row count"
        assert [enc.format.name, enc.color_model.name] == row.exp[:2]
        assert [enc.width, enc.height, enc.bits_per_component] == [
            int(e) for e in row.exp[2:5]
        ]
        assert len(data) == pytest.approx(int(row.exp[5]), abs=row.tol)
        assert data.tobytes()[:4].hex() == row.exp[6]
        assert data.readonly and data.format == "B" and data.c_contiguous
        box = enc.box
        assert [box.x0, box.y0, box.x1, box.y1] == [
            getattr(images, f)[i] for f in ("x0", "y0", "x1", "y1")
        ], "box is not the IMAGES row's"
        assert every[i].bytes.tobytes() == data.tobytes()
    else:
        pytest.fail(f"unknown verb {v}")


STATUS_NAMES = {c.name for c in dp.ErrorCategory}


def _info_row(row: Row, d: Doc) -> None:
    """A DocumentInfo scalar (4d.1, 4d.2; the C runner says what the expected tokens are)."""
    what, want = row.args[0], row.exp[0]
    if what == "unknown_doc":
        assert _status(lambda: d.parser.document_info(d.id + 1)) == want
        return
    if what == "call":  # L97: a failing section fails the call
        assert _status(lambda: d.parser.document_info(d.id)) == want
        return
    info = d.parser.document_info(d.id)
    if what == "page_label" and want in STATUS_NAMES:
        assert _status(lambda: info.page_label(int(row.args[1]))) == want
        return
    got: Any = None
    if what in ("language", "page_layout", "page_mode", "viewer_preferences"):
        got = getattr(info, what)
    elif what == "marked":
        got = str(int(info.marked))
    elif what == "version":
        got = f"{info.pdf_version} {info.extension_level}"
    elif what == "encryption":
        e = info.encryption
        methods = (e.stream_method, e.string_method, e.file_method)
        values = [e.encrypted, e.revision, e.version, e.permissions]
        got = " ".join(str(int(x)) for x in values + [m.value for m in methods])
    elif what == "page_label":
        got = info.page_label(int(row.args[1]))
    elif what == "xmp":
        xmp = info.xmp
        if xmp is not None:
            assert xmp.readonly and xmp.format == "B" and xmp.c_contiguous
            got = f"{len(xmp)} {xmp.tobytes()[:4].hex()}"
    else:
        pytest.fail(f"unknown info {what}")
    assert (got if got is not None else "absent") == row.exp_raw


@pytest.mark.parametrize(
    "row",
    _rows(),
    ids=lambda r: f"{'' if r.tsv == 'slice' else r.tsv}{r.line}-{r.verb}",
)
def test_conformance_row(row: Row) -> None:
    v, want = row.verb, (row.exp[0] if row.exp else "")
    path = CONFORMANCE / row.file
    if v in ("rows", "bad_field") and _other_owner(row):
        # the typed calls cannot ask for a table kind of the other owner (as C++, spec §10)
        assert want == "invalid_argument"
        return
    if v in CONTRACT_VERBS:
        _contract_row(row)
        return

    if v == "abi_version":
        assert dp.abi_version() == int(row.exp[0])
        return
    if v == "log_level":
        # A level outside the enum cannot reach the library: the binding refuses it (TypeError).
        assert want == "invalid_argument"
        with pytest.raises(TypeError):
            dp.set_log_level(int(row.args[0]))  # type: ignore[arg-type]
        return
    if v == "resources_dir":
        target = str(CONFORMANCE / row.args[0])
        if row.args[0] == "late":
            # after a parser, even the right folder is refused
            dp.Parser(threads=1, max_pending_results=1)
            target = str(ASSETS)
        assert _status(lambda: dp.set_resources_dir(target)) == want
        return
    if v == "parser_create":
        t, m = (int(a) for a in row.args)
        assert _status(lambda: dp.Parser(threads=t, max_pending_results=m)) == want
        return
    if v == "load_error":
        source = dp.Source.from_file(str(path), row.args[0] if row.args else None)
        parser = dp.Parser(threads=1, max_pending_results=1)
        assert _status(lambda: parser.load(source), bool(row.args)) == want
        return
    if v == "page_count_source":
        source = dp.Source.from_file(path, row.args[0] if row.args else None)
        if want.isdigit():
            assert dp.page_count(source) == int(want)
        else:
            assert _status(lambda: dp.page_count(source), bool(row.args)) == want
        return
    if v == "log_callback":
        # deferred delivery (A3): records at the level reach the callable when the call returns
        records: list[tuple[dp.LogLevel, str]] = []

        def callback(level: dp.LogLevel, message: str) -> None:
            records.append((level, message))
            if not message:
                raise ValueError("an empty record")  # goes to sys.unraisablehook

        source = dp.Source.from_file(path)
        dp.set_log_level(dp.LogLevel.error)
        dp.set_log_callback(callback)
        try:
            assert _status(lambda: dp.page_count(source)) == "damaged"
            levels = [level for level, _ in records]
            assert levels.count(dp.LogLevel.error) >= 1
            assert all(level.value >= dp.LogLevel.error.value for level in levels)
        finally:
            dp.set_log_callback(None)
            dp.set_log_level(dp.LogLevel.fatal)
        records.clear()
        assert _status(lambda: dp.page_count(source)) == "damaged"
        assert records == [], "a record after the callback was unset"
        return
    if v == "page_count":
        parser = dp.Parser(threads=1, max_pending_results=1)
        assert parser.page_count(parser.load(dp.Source.from_file(str(path)))) == int(
            row.exp[0]
        )
        return
    if v in ("eager", "render_after_eager"):
        _render_row(row)
        return
    if v == "source_bytes":
        data = path.read_bytes()
        source = dp.Source.from_bytes(data)
        del data  # from_bytes copied it
        parser = dp.Parser(threads=1, max_pending_results=1)
        assert parser.page_count(parser.load(source)) == int(row.exp[0])
        return

    # the verbs below read a fully parsed document; view_after_release's is rendered eagerly;
    # `info encryption <password>` loads with the password (4d.2)
    password = row.args[1] if row.args[:1] == ["encryption"] else "-"
    d = _doc(
        path,
        int(row.args[0]) if v == "run_order" else 2,
        v != "render_unrenderable",
        row.opts,
        dp.RenderConfig(scale=1.0) if v == "view_after_release" else None,
        None if password == "-" else password,
    )
    on_page = v != "run_order" and row.args and row.args[0].isdigit()
    page = d.pages.get(int(row.args[0])) if on_page else None

    if v == "run_total":
        assert d.total == int(row.exp[0])
    elif v == "run_order":
        assert sorted(d.order) == [
            int(e) for e in row.exp
        ]  # no order is promised (L62)
    elif v == "info":
        _info_row(row, d)
    elif v in CONTENT_VERBS:
        assert page is not None or row.args[0] == "doc"
        _content_row(row, d, page)
    elif v == "rows" and not want.isdigit():
        # the status of opening the table (missing_content)
        assert _status(lambda: _table_of(row, d, page)) == want
    elif v == "rows":
        assert len(_table_of(row, d, page)) == int(row.exp[0])
    elif v == "bad_field":
        table = _table_of(row, d, page)
        assert _status(lambda: table.column(row.args[2])) == want
    elif v in ("render", "pixel", "encoded"):
        assert page is not None
        _image_row(row, page)
    elif v == "render_unrenderable":
        assert page is not None
        assert not page.is_renderable
        assert _status(lambda: page.render(row.argn[1])) == want
    elif v == "view_after_release":
        # the column and text, the eager image, a crop of it and (with keep_image_bytes)
        # an encoded image's bytes, read after page, run, parser and source are gone
        assert page is not None
        cells = page.cells(KINDS[row.args[1]])
        col = getattr(cells, row.args[2])
        cell0 = cells[0]
        image = page.render(1.0)
        assert _address(image) == _address(page.render(1.0)), "not the eager image"
        crop = dp.RenderConfig(scale=1.0, crop=dp.Rect(0, 0, 100, 100))
        px, cut = image.pixels, page.render(crop).pixels
        keep = row.opts.get("keep_image_bytes") == "1"
        data = page.encoded_images()[0].bytes if keep else memoryview(b"")
        before = (px.tobytes(), cut.tobytes(), data.tobytes())
        cells.close()
        del page, cells, image
        d.pages.clear()
        del d
        gc.collect()
        assert col[0] == pytest.approx(row.expn[0], abs=row.tol)
        assert cell0.text == row.exp[1]
        del col, cell0  # they co-own the page content: the images must not need it
        gc.collect()
        assert (px.tobytes(), cut.tobytes(), data.tobytes()) == before
    else:
        pytest.fail(f"unknown verb {v}")


# ---- lifetime rules (plan §3 rule 2) -----------------------------------------


def test_view_after_release() -> None:
    """Plan §14 3c exit: `a = page.cells(WORD).x0; page.close()`, then read `a`."""
    np = pytest.importorskip("numpy")
    d = _doc(CONFORMANCE / "slice.pdf")
    page = d.pages[1]
    a = page.cells(dp.CellKind.word_cells).r_x0
    text = page.cells(dp.CellKind.word_cells).text()
    px = page.render(1.0).pixels
    xs = page.shapes().x()
    # ASan sees tobytes()/bytes(): they copy through memcpy, which it intercepts; the
    # loads of tolist() and NumPy are in uninstrumented code (3c.3 bite).
    before = (
        a.tolist(),
        bytes(px),
        [x.tobytes() for x in xs],
        np.asarray(a).copy(),
        a.tobytes(),
    )

    page.close()
    with pytest.raises(dp.Error) as e:
        _ = page.number
    assert e.value.category == dp.ErrorCategory.closed
    del page, d
    gc.collect()  # every PageResult, page, run, parser and source is gone

    assert bytes(px) == before[1]
    assert [x.tobytes() for x in xs] == before[2]
    # the shape views retain the page: drop them, so only `a` holds the word cells
    del px, xs
    gc.collect()
    assert a.tobytes() == before[4]
    assert a.tolist() == before[0] == pytest.approx([72.0, 102.672], abs=0.01)
    assert np.array_equal(np.asarray(a), before[3])
    assert text == ["Hello", "world"]
    # read-only, strided, no hidden copy
    assert (
        a.readonly and not a.c_contiguous and a.strides is not None and a.strides[0] > 8
    )
    with pytest.raises(TypeError):
        a[0] = 0.0  # type: ignore[call-overload]
    assert not np.asarray(a).flags.writeable


def test_columns_are_zero_copy() -> None:
    np = pytest.importorskip("numpy")
    d = _doc(CONFORMANCE / "slice.pdf")
    cells = d.pages[1].cells(dp.CellKind.char_cells)

    def address(view: memoryview) -> int:
        return int(np.asarray(view).__array_interface__["data"][0])

    # two views of one column read the same storage; neighbouring fields of one stored cell are adjacent
    assert address(cells.r_x0) == address(cells.r_x0)
    assert address(cells.r_y0) - address(cells.r_x0) == 8
    assert np.asarray(cells.r_x0).strides == cells.r_x0.strides


def test_close_raises_closed() -> None:
    d = _doc(CONFORMANCE / "slice.pdf")
    page = d.pages[1]
    page_copy = copy.copy(page)
    words = page.cells(dp.CellKind.word_cells)
    shapes = page.shapes()
    image = page.render(1.0)

    def closed(call: Any) -> bool:
        return _status(call) == "closed"

    with page:
        pass
    assert page.is_closed and not page_copy.is_closed
    assert closed(lambda: page.number)
    assert closed(lambda: page.cells(dp.CellKind.char_cells))
    assert closed(lambda: page.shapes())
    assert closed(lambda: page.render(1.0))
    assert closed(lambda: page.intersects(dp.Rect(0, 0, 1, 1), dp.ContentMask.chars))
    assert closed(lambda: page.geometry)
    assert closed(lambda: page.text())
    assert closed(lambda: page.shape_lines())
    assert closed(lambda: page.connected_shape_bounds())
    for name in ("images", "widgets", "hyperlinks", "timings"):
        assert closed(getattr(page, name))
    assert page_copy.number == 1  # a copy stays open

    words.close()
    assert closed(lambda: len(words))
    assert closed(lambda: words.text())
    assert closed(lambda: words.r_x0)
    assert closed(lambda: words[0])
    shapes.close()
    assert closed(lambda: shapes.x())
    assert closed(lambda: shapes.x0)
    assert closed(lambda: shapes[0])
    image.close()
    assert closed(lambda: image.pixels)
    assert closed(lambda: image.width)

    d.source.close()
    assert closed(lambda: d.parser.load(d.source))
    d.run.close()
    assert d.run.is_closed
    assert closed(lambda: d.run.next())
    assert closed(lambda: d.run.total)
    with d.parser as parser:
        assert parser is d.parser
    assert closed(lambda: d.parser.page_count(d.id))
    assert closed(lambda: d.parser.run([dp.PageRequest.all(d.id)]))


def test_views_keep_their_owner_alive() -> None:
    # Each kind of view must keep the page alive on its own, so every other holder is gone
    # before it is read, and the read is tobytes(): ASan sees its memcpy, not the loads of
    # tolist() or x[i] (3c.3 bite).
    def floats(view: memoryview) -> list[Any]:
        assert view.format == "d"
        return memoryview(view.tobytes()).cast("d").tolist()

    d = _doc(CONFORMANCE / "slice.pdf")
    words = d.pages[1].cells(dp.CellKind.word_cells)
    cells = list(words)
    x0 = words.r_x0
    words.close()  # the row views and columns already taken stay valid
    del d, words
    gc.collect()
    assert [c.text for c in cells] == ["Hello", "world"]
    assert cells[0].r_x0 == pytest.approx(72.0, abs=0.01)
    assert cells[1].left_to_right is True and cells[1].rendering_mode == -1
    del cells  # the row views retain the page too
    gc.collect()
    assert floats(x0) == pytest.approx([72.0, 102.672], abs=0.01)

    shapes = _doc(CONFORMANCE / "slice.pdf").pages[1].shapes()
    ys = shapes.y()
    shapes.close()
    del shapes
    gc.collect()
    assert floats(ys[0]) == pytest.approx([500, 500, 600, 600, 500], abs=0.01)
    assert floats(ys[1]) == pytest.approx([400, 400], abs=0.01)


def test_content_views_keep_their_owner_alive() -> None:
    # 4b.3: the new views, by the pattern above. Each is read only once every other
    # holder is gone; string fields are first read through a row view after its table
    # is closed (the row view takes that column then).
    def floats(view: memoryview) -> list[Any]:
        assert view.format == "d"
        return memoryview(view.tobytes()).cast("d").tolist()

    page = _doc(CONFORMANCE / "content.pdf").pages[1]
    words, shapes, images = (
        page.cells(dp.CellKind.word_cells),
        page.shapes(),
        page.images(),
    )
    widgets, links, timings = page.widgets(), page.hyperlinks(), page.timings()
    lines = page.shape_lines()
    word0, word4, shape0, image1 = words[0], words[4], shapes[0], images[1]
    widget0, link0, timing_rows = widgets[0], links[0], list(timings)
    clip_x0, bounds, dashes = words.clip_x0, shapes.x0, shapes.dash_array()
    visible_x1, line_x0, seconds = images.visible_x1, lines.x0, timings.seconds
    for table in (words, shapes, images, widgets, links, timings, lines):
        table.close()
    del page, words, shapes, images, widgets, links, timings, lines
    gc.collect()

    assert word0.font_name == "/Helvetica" and word4.artifact_subtype == "/Footer"
    assert widget0.text == "Value" and link0.uri == "https://example.com/a"
    assert "decode_page" in [t.key for t in timing_rows]
    assert image1.is_visible is False and shape0.line_cap == 1
    del word0, word4, widget0, link0, timing_rows, image1
    gc.collect()
    assert floats(shape0.dash_array) == [4.0, 2.0]
    assert floats(shape0.x) == pytest.approx([300, 400, 400, 300, 300], abs=0.01)
    del shape0
    gc.collect()
    assert floats(clip_x0)[2] == pytest.approx(72.0, abs=0.01)
    assert floats(bounds) == pytest.approx([300.0], abs=0.01)
    assert floats(dashes[0]) == [4.0, 2.0]
    assert floats(visible_x1)[0] == pytest.approx(350.0, abs=0.01)
    assert floats(line_x0) == pytest.approx([300, 400, 300, 300], abs=0.01)
    assert len(floats(seconds)) >= 1
    assert (
        bounds.c_contiguous and line_x0.c_contiguous
    )  # owned by the table, not strided


def test_image_views_keep_their_owner_alive() -> None:
    # 4c.3: an encoded image's bytes, the eager image and a crop of it, by the pattern
    # above: read with tobytes() once the page, its tables and every handle are gone.
    d = _doc(
        CONFORMANCE / "images.pdf",
        opts={"keep_image_bytes": "1"},
        eager=dp.RenderConfig(scale=1.0),
    )
    page = d.pages[2]
    encoded = page.encoded_images()
    views = [e.bytes for e in encoded]
    ccitt = page.encoded_image(2)
    eager = page.render(1.0).pixels
    cut = page.render(dp.RenderConfig(crop=dp.Rect(0, 0, 50, 50))).pixels
    for e in encoded:
        e.close()
    with pytest.raises(dp.ClosedError):
        _ = encoded[0].bytes
    page.close()
    del page, d, encoded, e
    gc.collect()

    assert [v.tobytes()[:4].hex() for v in views] == [
        "ffd8ffe0",
        "00102030",
        "ff001001",
        "00010100",
    ]
    assert ccitt.format == dp.ImageFormat.ccitt
    assert ccitt.color_model == dp.ColorModel.bilevel
    data = ccitt.bytes
    del views, ccitt
    gc.collect()
    assert data.tobytes() == bytes.fromhex("ff001001")
    assert len(eager.tobytes()) == 200 * 200 * 4 and eager.shape == (200, 200, 4)
    assert len(cut.tobytes()) == 50 * 50 * 4 and cut.shape == (50, 50, 4)


def test_info_views_keep_their_owner_alive() -> None:
    # 4d.3: the XMP bytes, DocumentInfo columns, span views and row views, by the pattern
    # above: read with tobytes() once the info, its tables and every handle are gone.
    d = _doc(CONFORMANCE / "docinfo.pdf")
    info = d.parser.document_info(d.id)
    outline, attachments = info.outline(), info.attachments()
    xmp, pages, arguments = info.xmp, outline.page, outline.arguments()
    item, attachment, sizes = outline[4], attachments[0], attachments.file_size
    twin = copy.copy(info)
    info.close()
    assert info.is_closed and not twin.is_closed
    with pytest.raises(dp.ClosedError):
        _ = info.language
    with pytest.raises(dp.ClosedError):
        info.outline()
    twin.close()
    outline.close()
    attachments.close()
    d.parser.unload(d.id)
    del d, info, twin, outline, attachments
    gc.collect()

    assert xmp is not None and xmp.tobytes()[:5] == b"<?xpa" and len(xmp) == 342
    assert list(memoryview(pages.tobytes()).cast("i")) == [2, 1, 0, 0, 1, 2, 1, 0]
    assert list(memoryview(arguments[6].tobytes()).cast("d")) == [10, 20, 30, 40]
    assert list(memoryview(sizes.tobytes()).cast("q")) == [11]
    assert item.title == "Named" and item.kind == dp.DestinationKind.fit_h.value
    assert attachment.filename == "notes.txt" and attachment.file_size == 11
    del xmp, pages, arguments, sizes
    gc.collect()
    assert item.page == 1 and item.open is True and attachment.mime_type == "text/plain"


def _heap_in_use() -> int | None:
    """Bytes the C heap has handed out (macOS, glibc >= 2.33), else None."""
    import ctypes

    if sys.platform == "win32":
        return None
    libc = ctypes.CDLL(None)
    if hasattr(libc, "malloc_zone_statistics"):
        stats = (ctypes.c_size_t * 4)()  # blocks (padded), size_in_use, max, allocated
        libc.malloc_zone_statistics(None, stats)
        return int(stats[1])
    if hasattr(libc, "mallinfo2"):
        names = "arena ordblks smblks hblks hblkhd usmblks fsmblks uordblks fordblks keepcost"
        fields = [(n, ctypes.c_size_t) for n in names.split()]
        libc.mallinfo2.restype = type(
            "mallinfo2", (ctypes.Structure,), {"_fields_": fields}
        )
        info = libc.mallinfo2()
        return int(info.uordblks + info.hblkhd)
    return None


@pytest.mark.parametrize("how", ["close", "exit"])
def test_closed_cell_table_releases_its_page(how: str) -> None:
    # Row access caches owning columns in the table; closing must drop them (3c review P2).
    if _heap_in_use() is None:
        pytest.skip("no C heap statistics on this platform")
    pdf_bytes = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            " /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream(
                "BT /F1 1 Tf " + "1 0 0 1 10 10 Tm (ab cd) Tj " * 2000 + "ET"
            ),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        ]
    )

    def closed_table(keep_row: bool) -> tuple[dp.CellTable, Any]:
        parser = dp.Parser(threads=1, max_pending_results=1)
        doc = parser.load(dp.Source.from_bytes(pdf_bytes))
        result = parser.run([dp.PageRequest.all(doc)]).next()
        assert result
        table = result.page.cells(dp.CellKind.word_cells)
        row = table[0]
        if how == "close":
            table.close()
        else:
            with table:
                pass
        return table, row if keep_row else None  # page, run, parser and source end here

    def held(keep_row: bool) -> int:
        gc.collect()
        base = _heap_in_use()
        table, row = closed_table(keep_row)
        gc.collect()
        grown = _heap_in_use() - base  # type: ignore[operator]
        if keep_row:
            assert row.text == "ab"  # a surviving row keeps reading its page
        del table, row
        return grown

    held(False)  # warm-up: font and resource caches
    with_row, without_row = held(True), held(False)
    assert with_row > 1_000_000  # the probe sees the page
    assert without_row < with_row / 10, (without_row, with_row)


def test_copy_rules() -> None:
    d = _doc(CONFORMANCE / "slice.pdf")
    page = d.pages[1]
    words = page.cells(dp.CellKind.word_cells)
    image = page.render(1.0)
    shapes = page.shapes()
    encoded = (
        _doc(CONFORMANCE / "images.pdf", opts={"keep_image_bytes": "1"})
        .pages[1]
        .encoded_image(0)
    )
    docinfo = _doc(CONFORMANCE / "docinfo.pdf")
    info = docinfo.parser.document_info(docinfo.id)
    for obj in (
        info,
        info.outline(),
        info.outline()[0],
        d.source,
        page,
        words,
        shapes,
        image,
        words[0],
        shapes[0],
        page.images(),
        page.widgets(),
        page.hyperlinks(),
        page.timings(),
        page.timings()[0],
        page.shape_lines(),
        encoded,
    ):
        for twin in (copy.copy(obj), copy.deepcopy(obj)):
            assert type(twin) is type(obj) and twin is not obj
    twin_words = copy.copy(words)
    twin_words.close()
    assert not words.is_closed and len(words) == 2  # its own close state
    assert copy.deepcopy(words[1]).text == "world"
    for move_only in (d.parser, d.run):
        with pytest.raises(TypeError):
            copy.copy(move_only)
        with pytest.raises(TypeError):
            copy.deepcopy(move_only)
    for unpicklable in (d.source, page, words, image, encoded, info, d.parser):
        with pytest.raises(TypeError):
            pickle.dumps(unpicklable)
    with pytest.raises(TypeError):
        copy.copy(words.r_x0)  # a memoryview


def test_error() -> None:
    with pytest.raises(dp.Error) as e:
        dp.Parser(threads=0)
    assert isinstance(e.value, RuntimeError)
    assert e.value.category == dp.ErrorCategory.invalid_argument
    assert e.value.page_number is None
    assert str(e.value) == "threads must be >= 1"  # the native message survives
    assert type(e.value) is dp.InvalidArgumentError
    assert all(issubclass(t, dp.Error) for t in ERROR_TYPES.values())
    assert not issubclass(dp.IoError, OSError)  # not the builtin IOError
    with pytest.raises(TypeError):
        dp.Parser(threads="1")  # type: ignore[arg-type]


# ---- GIL (scoping b5) ---------------------------------------------------------

_GIL_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
sys.setswitchinterval(100)  # this thread hands over the GIL only when it blocks
parser = dp.Parser(threads=1, max_pending_results=1)
doc = parser.load(dp.Source.from_bytes(sys.stdin.buffer.read()))
run = parser.run([dp.PageRequest.all(doc)])
ticks, stop = [], threading.Event()
def heartbeat():
    while not stop.wait(0.001):
        ticks.append(time.monotonic())
helper = threading.Thread(target=heartbeat)
helper.start()
if sys.argv[1] == "text":
    page = run.next().page  # outside the timed window
time.sleep(0.1)  # the worker claims the slow page
start = time.monotonic()
if sys.argv[1] == "next":
    assert run.next()
elif sys.argv[1] == "text":
    for _ in range(10):  # ~4 ms to build, ~1 ms per copy of the 4.6 MB text
        assert page.text(dp.TextMode.layout)
else:
    run.close()  # the last references join the busy worker
    parser.close()
end = time.monotonic()
stop.set()
helper.join()
assert any(start < t < end for t in ticks), f"no heartbeat in {end - start:.3f} s"
"""


@pytest.mark.parametrize("mode", ["next", "close", "text"])
def test_native_work_releases_the_gil(mode: str) -> None:
    if mode == "text":
        # words on a grid (one spot would drop them as duplicates)
        text = "".join(
            f"1 0 0 1 {10 + 60 * (i % 100)} {10 + 2 * (i // 100)} Tm (abcdefghij) Tj "
            for i in range(30000)
        )
    else:
        text = "1 0 0 1 10 10 Tm (abcdefghij) Tj " * 30000
    box = "0 0 6100 700" if mode == "text" else "0 0 200 200"  # the grid on the page
    pdf_bytes = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            f"<< /Type /Page /Parent 2 0 R /MediaBox [{box}]"
            " /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
            content_stream(f"BT /F1 1 Tf {text}ET"),
            "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        ]
    )
    subprocess.run(
        [sys.executable, "-c", _GIL_CHILD, mode],
        input=pdf_bytes,
        check=True,
        timeout=60,
    )


def test_live_run_at_interpreter_exit() -> None:
    """Destruction during finalization keeps the GIL and joins the workers."""
    code = f"""
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
parser = dp.Parser(threads=2, max_pending_results=1)
doc = parser.load(dp.Source.from_file({str(CONFORMANCE / "slice.pdf")!r}))
run = parser.run([dp.PageRequest.all(doc)])
first = run.next()
"""
    subprocess.run([sys.executable, "-c", code], check=True, timeout=60)


# ---- cancel and close from another thread (scoping §3.5) ----------------------

_SLOW_TEXT = "1 0 0 1 10 10 Tm (abcdefghij) Tj " * 60000


def _slow_pdf(pages: int = 1) -> bytes:
    """Pages that each take a worker well over a second."""
    kids = " ".join(f"{3 + 2 * i} 0 R" for i in range(pages))
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        f"<< /Type /Pages /Kids [{kids}] /Count {pages} >>",
    ]
    font = 3 + 2 * pages
    for i in range(pages):
        objects.append(
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
            f" /Resources << /Font << /F1 {font} 0 R >> >> /Contents {4 + 2 * i} 0 R >>"
        )
        objects.append(content_stream(f"BT /F1 1 Tf {_SLOW_TEXT}ET"))
    objects.append("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    return build_pdf(objects)


_CANCEL_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
parser = dp.Parser(threads=1, max_pending_results=1)
doc = parser.load(dp.Source.from_bytes(sys.stdin.buffer.read()))
run = parser.run([dp.PageRequest.all(doc)])
def other():
    time.sleep(0.3)  # the owner is blocked in next(), the worker inside the slow page
    getattr(run, sys.argv[1])()
helper = threading.Thread(target=other)
helper.start()
start = time.monotonic()
assert run.next() is None  # woken by cancel (A4: quietly)
woke = time.monotonic() - start
helper.join()
if sys.argv[1] == "close":
    assert run.is_closed
    try:
        run.next()
        raise AssertionError("next() after close")
    except dp.ClosedError:
        pass
else:
    assert run.next() is None and list(run) == []
print(f"{woke:.3f}")
"""


@pytest.mark.parametrize("how", ["cancel", "close"])
def test_cancel_and_close_wake_next(how: str) -> None:
    # Bite: cancel behind the call mutex (or close without cancelling first) waits for
    # next(), which then returns the slow page instead of None.
    start = time.monotonic()
    out = subprocess.run(
        [sys.executable, "-c", _CANCEL_CHILD, how],
        input=_slow_pdf(),
        check=True,
        timeout=60,
        capture_output=True,
    ).stdout
    woke = float(out.split()[-1])
    assert woke < 0.3 + 0.5, (woke, time.monotonic() - start)


_LOAD_DURING_NEXT_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
data = sys.stdin.buffer.read()
parser = dp.Parser(threads=1, max_pending_results=1)
doc = parser.load(dp.Source.from_bytes(data))
run = parser.run([dp.PageRequest.all(doc)])
loaded = []
def other():
    time.sleep(0.3)  # the owner is blocked in next(), the worker inside the slow page
    loaded.append(parser.load(dp.Source.from_bytes(data)))  # waits for next(), then detaches the run
helper = threading.Thread(target=other)
helper.start()
assert run.next()  # the slow page
helper.join()
assert loaded and run.next() is None
"""


def test_parser_call_waits_for_run_next() -> None:
    """L67 (2): a parser and its runs share one call mutex, so an old run's next() cannot take
    a new run's results. Bite: separate mutexes let the load run during next(); it is refused."""
    subprocess.run(
        [sys.executable, "-c", _LOAD_DURING_NEXT_CHILD],
        input=_slow_pdf(),
        check=True,
        timeout=60,
    )


# ---- log callback (L60 A3, scoping §3.1) ---------------------------------------

_DEFAULT_LEVEL_CHILD = """
import sys
from docling_pdf import _native as dp
seen = []
dp.set_log_callback(lambda level, message: seen.append(level))
assert dp.page_count(dp.Source.from_file(sys.argv[1])) == 2  # the load logs INFO
assert seen == [], seen
try:
    dp.page_count(dp.Source.from_file(sys.argv[2]))
except dp.DamagedError:
    pass
assert dp.LogLevel.error in seen and set(seen) <= {dp.LogLevel.error, dp.LogLevel.fatal}, seen
"""


def test_default_log_level_is_error() -> None:
    """A2: a process that never sets a level gets ERROR, as in C."""
    subprocess.run(
        [
            sys.executable,
            "-c",
            _DEFAULT_LEVEL_CHILD,
            str(CONFORMANCE / "slice.pdf"),
            str(CONFORMANCE / "not_a_pdf.bin"),
        ],
        check=True,
        timeout=60,
    )


def test_log_callback_errors_and_reentry(monkeypatch: pytest.MonkeyPatch) -> None:
    """A raising callback goes to sys.unraisablehook; one that calls docling-pdf does not recurse."""
    unraisable: list[Any] = []
    monkeypatch.setattr(sys, "unraisablehook", unraisable.append)
    damaged = dp.Source.from_file(CONFORMANCE / "not_a_pdf.bin")
    calls = 0

    def callback(level: dp.LogLevel, message: str) -> None:
        nonlocal calls
        calls += 1
        with pytest.raises(dp.DamagedError):
            dp.page_count(damaged)  # queues more records, delivered by a later drain
        raise ValueError("from the callback")

    dp.set_log_level(dp.LogLevel.error)
    dp.set_log_callback(callback)
    try:
        with pytest.raises(dp.DamagedError):
            dp.page_count(damaged)
    finally:
        dp.set_log_callback(None)  # delivers what is still queued
        dp.set_log_level(dp.LogLevel.fatal)
    assert calls >= 2  # the records the callback caused came in a later drain
    assert len(unraisable) == calls
    assert all(isinstance(u.exc_value, ValueError) for u in unraisable)
    unraisable.clear()  # their tracebacks hold the callback, which holds a Source


def _many_pages_pdf(pages: int) -> bytes:
    kids = " ".join(f"{4 + i} 0 R" for i in range(pages))
    objects: list[str | bytes] = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        f"<< /Type /Pages /Kids [{kids}] /Count {pages} >>",
        content_stream("BT /F1 12 Tf 72 700 Td (Hello) Tj ET"),
    ]
    font = 4 + pages
    for _ in range(pages):
        objects.append(
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792]"
            f" /Resources << /Font << /F1 {font} 0 R >> >> /Contents 3 0 R >>"
        )
    objects.append("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    return build_pdf(objects)


def test_log_queue_drops_newest_and_counts() -> None:
    """The queue keeps the oldest records and delivers one "N log records dropped"."""
    pdf = _many_pages_pdf(LOG_DROP_PAGES)
    messages: list[str] = []

    def workload(wait: bool) -> int:
        # the reference keeps one page ahead, so every drain finds a few records
        ahead = LOG_DROP_PAGES if wait else 1
        parser = dp.Parser(threads=4 if wait else 1, max_pending_results=ahead)
        doc = parser.load(dp.Source.from_bytes(pdf))
        run = parser.run([dp.PageRequest.all(doc)])
        messages.clear()  # what the workers log from here on
        if wait:
            time.sleep(
                1.0
            )  # no docling-pdf call returns: the workers' records queue up
        return sum(1 for _ in run)

    dp.set_log_level(dp.LogLevel.info)
    dp.set_log_callback(lambda level, message: messages.append(message))
    try:
        workload(
            wait=False
        )  # warm-up: the first use of a base font logs it once per process
        assert workload(wait=False) == LOG_DROP_PAGES  # drained at every next()
        total = len(messages)
        assert workload(wait=True) == LOG_DROP_PAGES
    finally:
        dp.set_log_callback(None)
        dp.set_log_level(dp.LogLevel.fatal)
    assert total > LOG_QUEUE_CAPACITY, f"{total} records do not overflow the queue"
    drops = [i for i, m in enumerate(messages) if m.endswith(" log records dropped")]
    assert drops == [LOG_QUEUE_CAPACITY], drops  # the oldest kept, then one record
    dropped = int(messages[drops[0]].split()[0])
    assert len(messages) - 1 + dropped == total


LOG_QUEUE_CAPACITY = 1024  # src/python/native.cpp log_queue::capacity
LOG_DROP_PAGES = 400


_DEADLOCK_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
damaged, clean, seconds = sys.argv[1], sys.argv[2], float(sys.argv[3])
dp.set_log_level(dp.LogLevel.info)  # every load and page logs
seen = []
def callback(level, message):
    seen.append(level)
dp.set_log_callback(callback)
stop = threading.Event()
def consumer():
    parser = dp.Parser(threads=4, max_pending_results=2)
    source = dp.Source.from_file(damaged)
    while not stop.is_set():
        docs = [parser.load(source) for _ in range(4)]
        for _ in parser.run([dp.PageRequest.all(d) for d in docs]):
            pass
        for d in docs:
            parser.unload(d)
consumers = [threading.Thread(target=consumer) for _ in range(2)]
for t in consumers:
    t.start()
parser = dp.Parser(threads=1, max_pending_results=1)
doc = parser.load(dp.Source.from_file(clean))
run = parser.run([dp.PageRequest.all(doc)])
page = run.next().page
box = dp.Rect(70, 695, 135, 712)
toggles = 0
end = time.monotonic() + seconds
while time.monotonic() < end:
    # GIL-held calls while the workers log: the setter takes the logger's lock
    dp.set_log_callback(None)
    assert len(page.cells(dp.CellKind.word_cells)) == 2 and page.intersects(box, dp.ContentMask.chars)
    dp.set_log_callback(callback)
    assert run.total == 2
    toggles += 1
stop.set()
for t in consumers:
    t.join()
dp.set_log_callback(None)
assert toggles > 0 and dp.LogLevel.error in seen, (toggles, len(seen))
print(toggles, len(seen))
"""


def _deadlock_child(seconds: float, timeout: float) -> subprocess.CompletedProcess:
    return subprocess.run(
        [
            sys.executable,
            "-c",
            _DEADLOCK_CHILD,
            str(CONFORMANCE / "damaged_page.pdf"),
            str(CONFORMANCE / "slice.pdf"),
            str(seconds),
        ],
        check=True,
        timeout=timeout,
        capture_output=True,
        text=True,
    )


def test_log_callback_cannot_deadlock() -> None:
    """Workers log (damaged pages, INFO) while the main thread toggles the callback and
    calls GIL-held methods. Bite: a trampoline that takes the GIL hangs here (timeout)."""
    _deadlock_child(seconds=2.0, timeout=60)
