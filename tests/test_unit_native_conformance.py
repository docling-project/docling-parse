"""docling_pdf._native (steps 3c, 4a.3, 4d.3, 4e.3, 4f.4): the conformance rows and the lifetime rules.

Every row of tests/conformance/slice.tsv, docinfo.tsv, editor.tsv and editor4f.tsv runs through the nanobind
binding, as tests/c/c_consumer.c and tests/cpp/test_sdk_conformance.cpp run them
through C and C++ (docs/api/spec.md §10). test_view_after_release is plan §14 3c's exit
proof: a column read after its page is closed and every other wrapper is gone.
"""

import copy
import gc
import hashlib
import json
import math
import os
import pickle
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from collections.abc import Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, NoReturn, Union

import pytest

from docling_pdf import _native as dp
from tests.pdf_builder import build_pdf, content_stream

CONFORMANCE = Path(__file__).parent / "conformance"
ASSETS = Path(dp.__file__).parent / "pdf_resources"

dp.set_log_level(dp.LogLevel.fatal)  # first (L53)


@dataclass
class Row:
    tsv: str  # slice, docinfo (4d.3), editor (4e.3) or editor4f (4f.4)
    line: int
    file: str
    verb: str
    args: list[str]
    exp: list[str]
    exp_raw: str
    tol: float
    opts: dict[str, str]  # the decode options: the name=value args (4b.2)
    dos: list[str] = field(
        default_factory=list
    )  # editor.tsv's do= edits, in order (4e.2)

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
    for tsv in ("slice", "docinfo", "editor", "editor4f"):  # each its own file (L91 D1)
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
        [a[3:] for a in args if a.startswith("do=")],
    )


# The class each category raises (scoping b9; the edit categories from 4e.3).
ERROR_TYPES = {
    dp.ErrorCategory.password: dp.PasswordError,
    dp.ErrorCategory.damaged: dp.DamagedError,
    dp.ErrorCategory.unsupported: dp.UnsupportedError,
    dp.ErrorCategory.io: dp.IoError,
    dp.ErrorCategory.unknown: dp.UnknownError,
    dp.ErrorCategory.over_limit: dp.OverLimitError,
    dp.ErrorCategory.invalid_edit: dp.InvalidEditError,
    dp.ErrorCategory.stale_handle: dp.StaleHandleError,
    dp.ErrorCategory.write: dp.WriteError,
    dp.ErrorCategory.invalid_argument: dp.InvalidArgumentError,
    dp.ErrorCategory.missing_content: dp.MissingContentError,
    dp.ErrorCategory.closed: dp.ClosedError,
    dp.ErrorCategory.fatal: dp.FatalError,
    dp.ErrorCategory.internal: dp.InternalError,
}


class _BindingRefused(Exception):
    """A row's input that Python cannot pass (4f.4): a str that is not UTF-8, an algorithm outside the
    enum, JSON that is not a dict. The binding refuses it with TypeError before the library; the row's
    invalid_argument stands for that, as for log_level."""


def _refused(call: Any, *args: Any, **kwargs: Any) -> NoReturn:
    with pytest.raises(TypeError):
        call(*args, **kwargs)
    raise _BindingRefused


# The editor's value sets (Q84): a row names a member by the engine's name, in C order (c_consumer.c's tables).
_VALUE_SETS: dict[Any, tuple[str, ...]] = {
    dp.PageBox: ("media", "crop", "bleed", "trim", "art"),
    dp.PageLayout: (
        "/SinglePage",
        "/OneColumn",
        "/TwoColumnLeft",
        "/TwoColumnRight",
        "/TwoPageLeft",
        "/TwoPageRight",
    ),
    dp.PageMode: (
        "/UseNone",
        "/UseOutlines",
        "/UseThumbs",
        "/FullScreen",
        "/UseOC",
        "/UseAttachments",
    ),
    dp.PageLabelStyle: ("/D", "/R", "/r", "/A", "/a"),
    dp.ObjectStreams: ("preserve", "generate", "disable"),
    dp.PageSizeName: ("a3", "a4", "a5", "letter", "legal"),  # any case
    dp.Colorspace: ("gray", "rgb", "cmyk"),
    dp.StandardFont: (
        "Helvetica",
        "Helvetica-Bold",
        "Helvetica-Oblique",
        "Helvetica-BoldOblique",
        "Times-Roman",
        "Times-Bold",
        "Times-Italic",
        "Times-BoldItalic",
        "Courier",
        "Courier-Bold",
        "Courier-Oblique",
        "Courier-BoldOblique",
    ),
}


class _Outside(str):
    """A value-set token that names no member: a name outside the set, or "#n" (a number outside it). An
    enum cannot hold it, so such a row runs in the C and C++ runners only (L247 (1)): here the binding
    must refuse the token (TypeError), and the row is skipped."""


def _value(enum: Any, token: str | None) -> Any:
    """A row's value-set name as the member of `enum`; None for None."""
    if token is None:
        return None
    members = dict(zip(_VALUE_SETS[enum], enum))
    member = members.get(token.lower() if enum is dp.PageSizeName else token)
    return _Outside(token) if member is None else member


def _typed(call: Any, *args: Any, **kwargs: Any) -> Any:
    """call(...), or, for a value-set argument that names no member, its refusal and a skip."""
    if any(isinstance(v, _Outside) for v in (*args, *kwargs.values())):
        with pytest.raises(TypeError):
            call(*args, **kwargs)
        pytest.skip("a value-set token outside the enum: C and C++ only (L247 (1))")
    return call(*args, **kwargs)


def _utf8(value: Any) -> bool:
    try:
        value.encode("utf-8")
    except UnicodeEncodeError:
        return False
    return True


def _passing(call: Any, *args: Any, **kwargs: Any) -> Any:
    """call(...), or a str argument that is not UTF-8 (lone surrogates) refused by the binding."""
    if not all(_utf8(v) for v in (*args, *kwargs.values()) if isinstance(v, str)):
        _refused(call, *args, **kwargs)
    return call(*args, **kwargs)


def _status(call: Any, password_supplied: bool | None = None) -> str:
    """Runs `call`; "ok" or the error's category name.

    Every error must be its category's class; a PasswordError must say whether
    the source carried a password.
    """
    try:
        call()
    except _BindingRefused:
        return "invalid_argument"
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
    "glyph_bbox_cache_capacity",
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
        elif name in ("canvas_width", "canvas_height", "glyph_bbox_cache_capacity"):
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


def _timing_sum_row(row: Row) -> None:
    """timing_sum (5c part 3, L231; the C runner's timing_sum_row says what it checks)."""
    eager = None if row.args[1] == "-" else dp.RenderConfig(scale=row.argn[1])
    doc = _doc(CONFORMANCE / row.file, 1, True, row.opts, eager)
    seconds = {t.step: t.seconds for t in doc.pages[int(row.args[0])].timings()}
    top = ["make_page_decoder", "decode_page", "create_word_cells"]
    top += ["create_line_cells", "render_page"]
    assert "page_total" in seconds and "make_page_decoder" in seconds
    assert all(value >= 0 for value in seconds.values())
    assert seconds["page_total"] + 1e-9 >= sum(seconds.get(k, 0.0) for k in top)


def _render_row(row: Row) -> None:
    """eager and render_after_eager (4c.1; the C runner's render_row says what they check);
    timing_sum."""
    if row.verb == "timing_sum":
        _timing_sum_row(row)
        return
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
        assert "render_page" in pa.timings().step()
        assert "render_page" not in pb.timings().step()
        return

    def form(arg: str) -> dp.RenderConfig:  # a scale, or WxH: the canvas form (L242)
        if "x" not in arg:
            return dp.RenderConfig(scale=float(arg))
        w, h = arg.split("x")
        return dp.RenderConfig(canvas_width=int(w), canvas_height=int(h))

    coarse, fine = form(row.args[1]), form(row.args[2])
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

    def info(self) -> dp.DocumentInfo:
        return self.parser.document_info(self.id)

    def release(self) -> None:
        for handle in (self.run, self.parser, self.source):
            handle.close()


@dataclass
class EditorDoc:
    """One document read through a PdfEditor (editor.tsv): every page by page(n)."""

    source: dp.Source | None
    editor: dp.PdfEditor
    total: int
    order: list[int] = field(default_factory=list)
    pages: dict[int, dp.Page] = field(default_factory=dict)

    def info(self) -> dp.DocumentInfo:
        return self.editor.info()

    def release(self) -> None:
        self.editor.close()
        if self.source is not None:
            self.source.close()


AnyDoc = Union[Doc, EditorDoc]


# The parser option of a run row (5c part 1): it goes to dp.Parser, not to the request.
RELEASE_OPTION = "release_native_memory_every_n_pages"


def _options(opts: dict[str, str], renderable: bool = False) -> dict[str, Any]:
    """The PageRequest keyword arguments of a row's name=value args, over `renderable`."""
    kw: dict[str, Any] = {"renderable": renderable}
    for name, value in opts.items():
        if name in RENDER_OPTIONS or name in EDITOR_OPTIONS or name == RELEASE_OPTION:
            continue  # a RenderConfig's (_render_config), an editor's (_open_editor), the parser's (_doc)
        if name == "page_boundary":
            kw[name] = getattr(
                dp.PageBoundary, value, value
            )  # a box outside the enum stays a str
        elif name == "min_visible_clip_extent":
            kw[name] = float(value)
        elif name in ("max_num_lines", "max_num_bitmaps"):
            kw[name] = int(value)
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
    parser = dp.Parser(
        threads=threads,
        max_pending_results=4,
        release_native_memory_every_n_pages=int((opts or {}).get(RELEASE_OPTION, 0)),
    )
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


def _table_of(row: Row, d: AnyDoc, page: dp.Page | None) -> Any:
    """The row's table: a page's, or with "doc" the loaded document's DocumentInfo table."""
    if row.args[0] == "doc":
        return getattr(d.info(), row.args[1])()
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


def _skip_what_qpdf11_cannot(row: Row) -> None:
    """L338: what the system qpdf 11 cannot process is not tested against it (the C and C++ runners'
    qpdf11_cannot): no recovery without a trailer (damaged_page.pdf, as B30), no page-tree /Resources
    repair warning (so a strict open of docinfo_damaged.pdf passes)."""
    strict = _flag(row, "strict", False)
    if os.getenv("DOCLING_PDF_TEST_SYSTEM_QPDF") == "11" and (
        (row.file == "damaged_page.pdf" and not strict)
        or (row.file == "docinfo_damaged.pdf" and strict)
    ):
        pytest.skip("qpdf 11 cannot process it (L338)")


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
        # the failing (last) page's request first; pages 1..n-1 must all arrive (L67 (3)); both with
        # the row's options, page 1 alone
        n = int(row.args[0])
        errors, healthy = 0, []
        kw = _options(row.opts)
        requests = [dp.PageRequest.pages(doc, [n], **kw)]
        if n > 1:
            requests.append(dp.PageRequest.range(doc, 1, n - 1, **kw))
        for result in parser.run(requests):
            if result:
                healthy.append(result.page_number)
                continue
            errors += 1
            assert result.page_number == int(row.args[0])
            assert result.error is not None
            assert result.error.page_number == result.page_number
            assert f"page {row.args[0]}" in str(result.error)
            # raised as the category's class
            assert _status(lambda: result.page) == want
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
    "user_space",
    "annotations",
    "f64",
    "i32",
    "u8",
    "i64",
    "column",
    "axis_box",
    "points",
    "intersects",
    "page_text",
    "shape_lines",
    "connected_bounds",
}


def _annotations_row(row: Row, d: AnyDoc, page: dp.Page | None) -> None:
    """page -> index:subtype per row (5c part 2, L195 (4), L199); the editor view's rows are the same by index
    with the same raw rect; the page-frame rect is from_user_space of the raw rect (NaN with a NaN in it);
    each widget and link row's `annotation` names a row of that subtype with its box."""
    assert page is not None
    table = page.annotations()
    editor = d.editor if isinstance(d, EditorDoc) else _open_editor(row)
    view = editor.get_page(int(row.args[0])).annotation_table()
    assert not hasattr(view, "x0")  # the editor's rows have no page frame
    raw = ("rect_x0", "rect_y0", "rect_x1", "rect_y1")
    rows = list(table)
    assert [(r.index, r.subtype) for r in view] == [(r.index, r.subtype) for r in rows]
    for r, e in zip(rows, view):
        rect = [getattr(r, f) for f in raw]
        assert [getattr(e, f) for f in raw] == pytest.approx(rect, abs=0, nan_ok=True)
        frame = [r.x0, r.y0, r.x1, r.y1]
        if any(math.isnan(x) for x in rect):
            assert all(math.isnan(x) for x in frame)
        else:
            want_box = page.from_user_space(dp.Rect(*rect))
            assert frame == [want_box.x0, want_box.y0, want_box.x1, want_box.y1]
    by_index = {r.index: r for r in rows}
    for part, kind in ((page.widgets(), "/Widget"), (page.hyperlinks(), "/Link")):
        for p in part:
            if p.annotation < 0:  # the page's /Annot key, not its /Annots
                continue
            a = by_index[p.annotation]
            assert a.subtype == kind
            assert [p.x0, p.y0, p.x1, p.y1] == [a.x0, a.y0, a.x1, a.y1]
    got = " ".join(f"{r.index}:{r.subtype}" for r in rows)
    assert got == ("" if row.exp_raw == "-" else row.exp_raw)


def _eager_of(row: Row) -> dp.RenderConfig | None:
    """The eager render of the verbs that read a fully parsed document: view_after_release's at scale 1, crop's
    at its args[1] scale ("-": none)."""
    if row.verb == "view_after_release":
        return dp.RenderConfig(scale=1.0)
    if row.verb == "crop" and row.args[1] != "-":
        return dp.RenderConfig(scale=float(row.args[1]))
    return None


def _crop_row(row: Row, page: dp.Page) -> None:
    """page eager|- scale x0 y0 x1 y1 (5c part 2, L194): crop(rect, scale) twice, each byte-equal to
    render(scale, crop=rect) -> width height stride."""
    scale, rect = float(row.args[2]), dp.Rect(*(float(a) for a in row.args[3:7]))
    if not row.exp[0].isdigit():
        assert _status(lambda: page.crop(rect, scale)) == row.exp[0]
        return
    a, b = page.crop(rect, scale), page.crop(rect, scale)
    c = page.render(dp.RenderConfig(scale=scale, crop=rect))
    assert bytes(a.pixels) == bytes(c.pixels) and bytes(b.pixels) == bytes(c.pixels)
    assert [a.width, a.height, a.stride] == [int(e) for e in row.exp]


def _content_row(row: Row, d: AnyDoc, page: dp.Page | None) -> None:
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
    elif v == "user_space":
        # page rect|point from|to|round values (5c part 2); round is from(to(v))
        assert page is not None
        how, vals = row.args[2], [float(a) for a in row.args[3:]]
        if row.args[1] == "point":
            pt = (vals[0], vals[1])
            if how != "from":
                pt = page.to_user_space(*pt)
            if how != "to":
                pt = page.from_user_space(*pt)
            got = list(pt)
        else:
            rect = dp.Rect(*vals)
            if how != "from":
                rect = page.to_user_space(rect)
            if how != "to":
                rect = page.from_user_space(rect)
            got = [rect.x0, rect.y0, rect.x1, rect.y1]
        assert got == pytest.approx(row.expn, abs=row.tol)
    elif v == "annotations":
        _annotations_row(row, d, page)
    elif v in ("f64", "i32", "u8", "i64"):
        table = _table_of(row, d, page)
        i, name = int(row.args[2]), row.args[3]
        got = table.column(name)[i]
        assert table.column(name).format == {"f64": "d", "i32": "i", "u8": "B"}.get(
            v, "q"
        )
        # an expected nan matches a NaN (the annotation table's raw /Rect, 5c part 2)
        same = pytest.approx(got, abs=0, nan_ok=True)
        assert got == pytest.approx(
            row.expn[0], abs=row.tol if v == "f64" else 0, nan_ok=True
        )
        assert getattr(table, name)[i] == same  # the typed property
        assert getattr(table[i], name) == same  # the row view reads the same value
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
    elif v == "axis_box":
        # every row's box is ordered; a cell's box is the bounds of its four corners (5c part 1, B74)
        table = _table_of(row, d, page)
        box = [getattr(table, f).tolist() for f in ("x0", "y0", "x1", "y1")]
        for i, (x0, y0, x1, y1) in enumerate(zip(*box)):
            assert x0 <= x1 and y0 <= y1, f"row {i}: an inverted box"
            if row.args[1] in KINDS:
                xs = [getattr(table, f"r_x{k}")[i] for k in range(4)]
                ys = [getattr(table, f"r_y{k}")[i] for k in range(4)]
                assert (x0, y0, x1, y1) == (min(xs), min(ys), max(xs), max(ys)), (
                    f"row {i}"
                )
        assert len(table) == int(row.exp[0])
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
        d.release()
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
    if v == "crop":
        _crop_row(row, page)
        return
    if v == "decoded_image":
        # page index (5c part 2, L195 (5)) -> width height and the FNV-1a 64 of the pixels ("-": not compared)
        if not want.isdigit():
            assert _status(lambda: page.decoded_image(int(row.args[1]))) == want
            return
        image = page.decoded_image(int(row.args[1]))
        assert [image.width, image.height, image.stride] == [
            int(e) for e in row.exp[:2]
        ] + [4 * image.width]
        assert row.exp[2] == "-" or row.exp[2] == _fnv1a64(bytes(image.pixels))
        return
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


def _info_row(row: Row, d: AnyDoc) -> None:
    """A DocumentInfo scalar (4d.1, 4d.2; the C runner says what the expected tokens are)."""
    what, want = row.args[0], row.exp[0]
    if what == "unknown_doc":
        assert isinstance(d, Doc)
        assert _status(lambda: d.parser.document_info(d.id + 1)) == want
        return
    if what == "call":  # L97: a failing section fails the call
        assert _status(d.info) == want
        return
    info = d.info()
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
    elif what in ("xmp_text", "structure_tree"):
        # 4f.1: the UTF-8 byte count, then the first 48 bytes; 5b.1: structure_tree the same
        text = getattr(info, what)
        if text is not None:
            data = text.encode()
            got = f"{len(data)} {data[:48].decode()}"
    elif what == "xmp":
        xmp = info.xmp
        if xmp is not None:
            assert xmp.readonly and xmp.format == "B" and xmp.c_contiguous
            got = f"{len(xmp)} {xmp.tobytes()[:4].hex()}"
    else:
        pytest.fail(f"unknown info {what}")
    assert (got if got is not None else "absent") == row.exp_raw


# ---- editor.tsv (4e.3; tests/cpp/test_sdk_conformance.cpp editor_row says what the tokens are) ----

# name=value args of editor.tsv for the editor, not the decode options; do= is repeatable (Row.dos)
EDITOR_OPTIONS = {
    "strict",
    "read_only",
    "preserve_page_labels",
    "edited",
    "password",
    "do",
    "then",
}


def _flag(row: Row, name: str, default: bool) -> bool:
    return row.opts.get(name, "1" if default else "0") != "0"


def _token(token: str) -> str | bytes:
    """A password or text token (4f.1): plain text (_ a space), t+HEX (text by its UTF-8 bytes; bytes
    that are not UTF-8 become lone surrogates, which the binding refuses) or x+HEX (bytes)."""
    if token.startswith("x+"):
        return bytes.fromhex(token[2:])
    if token.startswith("t+"):
        return bytes.fromhex(token[2:]).decode("utf-8", "surrogateescape")
    return token.replace("_", " ")


def _text_token(token: str) -> str:
    """A token as text: an x+HEX one is its bytes read as UTF-8 (lone surrogates where they are not)."""
    t = _token(token)
    return t.decode("utf-8", "surrogateescape") if isinstance(t, bytes) else t


def _editor_source(row: Row) -> dp.Source | None:
    """The row's file ("-": an empty editor); `info encryption <password>` or password= opens it."""
    if row.file == "-":
        return None
    password = row.opts.get("password")
    if row.verb == "info" and row.args[:1] == ["encryption"] and row.args[1] != "-":
        password = row.args[1]
    token = None if password is None else _token(password)
    return _passing(dp.Source.from_file, CONFORMANCE / row.file, token)


def _open_editor(row: Row, source: dp.Source | None = None) -> dp.PdfEditor:
    """The row's editor with its options; edited=1 puts it in edit mode, then each do= edit, in order."""
    source = source if source is not None else _editor_source(row)
    editor = dp.PdfEditor(
        source=source,
        strict=_flag(row, "strict", False),
        read_only=_flag(row, "read_only", False),
        preserve_page_labels=_flag(row, "preserve_page_labels", True),
    )
    if _flag(row, "edited", False):
        editor.set_output_options()
    for edit in row.dos:
        _apply_edit(editor, edit.split(":"))
    return editor


@dataclass
class Edit:
    """An edit's tokens (op:arg:...): "-" is None, _ is a space."""

    e: list[str]

    @property
    def op(self) -> str:
        return self.e[0]

    @property
    def a(self) -> list[float]:
        return [_number(x) for x in self.e]

    def n(self, i: int) -> int:
        return int(self.a[i])

    def at(self, i: int) -> int | None:
        return None if self.e[i] == "-" else int(self.a[i])

    def text(self, i: int) -> str | None:
        return (
            None
            if i >= len(self.e) or self.e[i] == "-"
            else self.e[i].replace("_", " ")
        )


def _apply_edit(ed: dp.PdfEditor, e: list[str]) -> int:
    """The edit tokens `e`, as the C++ runner's apply_edit; returns the number the edit
    returns (a page number, a count, remove_attachment 1 or 0), else 0."""
    t = Edit(e)
    number = _page_edit(ed, t)
    if number is None:
        number = _edit_4f(ed, t)
    if number is None:
        number = _form_edit(ed, t)
    return _document_edit(ed, t) if number is None else number


def _source_view(ed: dp.PdfEditor, t: Edit, f: int, p: int) -> dp.PdfEditorPage:
    # a source page view (4e.2c): "self", another editor (closed at once: the view keeps it),
    # "!file" made stale by a blank page before page 1
    if t.e[f] == "self":
        return ed.get_page(page_no=t.n(p))
    other = dp.PdfEditor(source=dp.Source.from_file(CONFORMANCE / t.e[f].lstrip("!")))
    v = other.get_page(page_no=t.n(p))
    if t.e[f].startswith("!"):
        other.insert_blank_page(before_page_no=1, width=10, height=10)
    other.close()
    return v


def _page_edit(ed: dp.PdfEditor, t: Edit) -> int | None:
    """A page edit (4e.2a, 4e.2c), or None for another op."""
    if t.op == "remove_page":
        ed.remove_page(page_no=t.n(1), clean=t.a[2] != 0, detach_references=t.a[3] != 0)
    elif t.op == "move_page":
        ed.move_page(page_no=t.n(1), to_page_no=t.n(2))
    elif t.op in ("rotate_page", "set_page_rotation"):
        getattr(ed, t.op)(page_no=t.n(1), angle=t.n(2))
    elif t.op == "set_page_box":
        _typed(
            ed.set_page_box,
            page_no=t.n(1),
            box=_value(dp.PageBox, t.e[2]),
            bounds=t.a[3:7],
        )
    elif t.op == "scale_page":
        ed.scale_page(page_no=t.n(1), sx=t.a[2], sy=t.a[3])
    elif t.op == "scale_page_to":
        ed.scale_page_to(page_no=t.n(1), width=t.a[2], height=t.a[3])
    elif t.op == "transform_page":
        ed.transform_page(page_no=t.n(1), ctm=t.a[2:8])
    elif t.op == "transfer_page_rotation_to_content":
        ed.transfer_page_rotation_to_content(page_no=t.n(1))
    elif t.op == "duplicate_page":
        return ed.duplicate_page(page_no=t.n(1), before_page_no=t.at(2)).page_no
    elif t.op == "insert_blank_page":
        before = t.at(1) or ed.page_count() + 1
        return ed.insert_blank_page(
            before_page_no=before, width=t.a[2], height=t.a[3]
        ).page_no
    elif t.op == "insert_page":
        page = _source_view(ed, t, 1, 2)
        if t.at(3) is None:
            return ed.add_page(page=page).page_no
        return ed.insert_page(page=page, before_page_no=t.n(3)).page_no
    elif t.op == "draw_text":
        _typed(
            ed.draw_text,
            page_no=t.n(1),
            text=t.e[2].replace("_", " "),
            x=t.a[3],
            y=t.a[4],
            size=t.a[5],
            font=_value(dp.StandardFont, t.e[6]),
            color=t.a[7:10],
        )
    elif t.op == "append":
        page_nos = None
        if len(t.e) > 5:
            page_nos = [] if t.e[5] == "none" else [int(x) for x in t.a[5:]]
        ed.append(
            source=dp.Source.from_file(CONFORMANCE / t.e[1]),
            page_nos=page_nos,
            before_page_no=t.at(2),
            import_outline=t.a[3] != 0,
            outline_item=t.text(4),
        )
    elif t.op == "overlay_page":
        ed.overlay_page(
            page_no=t.n(1),
            source_page=_source_view(ed, t, 2, 3),
            over=t.a[4] != 0,
            fit=t.a[5] != 0,
            crop=t.a[6] != 0,
            expand=t.a[7] != 0,
            ctm=t.a[8:14] if len(t.e) > 8 else None,
        )
    elif t.op == "set_output_options":
        _typed(
            ed.set_output_options,
            compress_streams=t.a[1] != 0,
            object_streams=_value(dp.ObjectStreams, t.e[2]),
            linearize=t.a[3] != 0,
        )
    else:
        return None
    return 0


def _document_edit(ed: dp.PdfEditor, t: Edit) -> int:
    """A document, form, annotation, attachment or script edit (4e.2b)."""
    if t.op == "add_metadata":
        ed.add_metadata(
            infos={
                t.e[i].replace("_", " "): t.text(i + 1)
                for i in range(1, len(t.e) - 1, 2)
            }
        )
    elif t.op == "update_form_field_values":
        fields: dict[str, str | bool] = {
            t.e[i].replace("_", " "): t.e[i + 1].replace("_", " ")
            for i in range(2, len(t.e) - 1, 2)
        }
        return ed.update_form_field_values(fields=fields, flatten=t.a[1] != 0)
    elif t.op == "set_xmp_metadata":
        packet = t.text(1)
        ed.set_xmp_metadata(packet=None if packet is None else packet.encode())
    elif t.op == "set_page_layout":
        _typed(ed.set_page_layout, layout=_value(dp.PageLayout, t.text(1)))
    elif t.op == "set_page_mode":
        _typed(ed.set_page_mode, mode=_value(dp.PageMode, t.text(1)))
    elif t.op == "set_open_destination":
        ed.set_open_destination(page_no=t.at(1))
    elif t.op == "set_page_label":
        _typed(
            ed.set_page_label,
            first_page_no=t.n(1),
            last_page_no=t.n(2),
            style=_value(dp.PageLabelStyle, t.text(3)),
            prefix=t.text(4),
            start=t.at(5),
        )
    elif t.op == "add_named_destination":
        ed.add_named_destination(title=t.e[1].replace("_", " "), page_no=t.n(2))
    elif t.op == "remove_outline_item":
        ed.remove_outline_item(item_id=t.n(1))
    elif t.op == "move_outline_item":
        ed.move_outline_item(item_id=t.n(1), parent=t.at(2), index=t.at(3))
    elif t.op == "clear_outline":
        ed.clear_outline()
    elif t.op == "set_need_appearances_writer":
        ed.set_need_appearances_writer(state=t.a[1] != 0)
    elif t.op == "flatten_annotations":
        ed.flatten_annotations()
    elif t.op == "remove_form_field":
        ed.remove_form_field(name=t.e[1].replace("_", " "))
    elif t.op == "add_link":
        ed.add_link(page_no=t.n(1), rect=t.a[2:6], target_page_no=t.n(6))
    elif t.op == "remove_annotations":
        return ed.remove_annotations(subtypes=t.e[1:] or None)
    elif t.op == "add_attachment":
        ed.add_attachment(
            filename=t.e[1].replace("_", " "),
            data=(t.text(2) or "").encode(),
            description=t.text(3),
            mime_type=t.text(4),
        )
    elif t.op == "remove_attachment":
        return int(ed.remove_attachment(name=t.e[1].replace("_", " ")))
    elif t.op == "add_js":
        ed.add_js(javascript=t.e[1].replace("_", " "), name=t.text(2))
    elif t.op == "remove_javascript":
        return ed.remove_javascript()
    else:
        pytest.fail(f"unknown edit {t.op}")
    return 0


# ---- editor4f.tsv's ops (4f.4; tests/cpp/test_sdk_conformance.cpp apply_edit says what they are) ----

ALGORITHMS = {
    "RC4-40": dp.EncryptionAlgorithm.rc4_40,
    "RC4-128": dp.EncryptionAlgorithm.rc4_128,
    "AES-128": dp.EncryptionAlgorithm.aes_128,
    "AES-256-R5": dp.EncryptionAlgorithm.aes_256_r5,
    "AES-256": dp.EncryptionAlgorithm.aes_256,
}


def _given(t: Edit, i: int) -> bool:
    return i < len(t.e) and t.e[i] != "-"


def _on(t: Edit, i: int) -> bool:
    """A flag token: given and not 0 (the C++ runner's flag_at)."""
    return _given(t, i) and t.a[i] != 0


def _list(t: Edit, i: int) -> list[str]:
    """A /-separated token; _ is a space."""
    return t.e[i].replace("_", " ").split("/")


def _numbers(t: Edit, i: int) -> list[float]:
    return [_number(x) for x in _list(t, i)]


def _json(call: Any, token: str, **kwargs: Any) -> Any:
    """A JSON token (4f.2): ; a comma, ~ a colon, _ a space, given to `call` as a dict. JSON that is
    not an object, or no JSON at all, is passed as it is, and the binding refuses it."""
    text = token.replace(";", ",").replace("~", ":").replace("_", " ")
    try:
        value = json.loads(text)
    except ValueError:
        value = text
    if not isinstance(value, dict):
        _refused(call, value, **kwargs)
    return call(value, **kwargs)


def _page_size(t: Edit, i: int) -> Any:
    if not _given(t, i):
        return None
    return _numbers(t, i) if "/" in t.e[i] else _value(dp.PageSizeName, t.e[i])


def _picture(token: str) -> dp.Picture:
    """w/h/colorspace/fill/jpeg/invert/alpha/dpix/dpiy/rotate: each sample one repeated byte, a "JPEG"
    16 such bytes."""
    f = token.split("/")
    w, h, fill = int(f[0]), int(f[1]), int(f[3])
    components = {"gray": 1, "cmyk": 4}.get(f[2], 3)
    jpeg = f[4] == "1"
    return _typed(
        dp.Picture,
        width=w,
        height=h,
        colorspace=_value(dp.Colorspace, f[2]),
        data=bytes([fill]) * (16 if jpeg else max(w, 0) * max(h, 0) * components),
        is_jpeg=jpeg,
        invert=f[5] == "1",
        alpha=None if f[6] == "-" else bytes([int(f[6])]) * (max(w, 0) * max(h, 0)),
        dpi=None if f[7] == "-" else (float(f[7]), float(f[8])),
        rotate=int(f[9]),
    )


def _without_id(data: bytes) -> bytes:
    """Written bytes without the trailer's /ID array (the last "/ID [" to its "]")."""
    at = data.rfind(b"/ID [")
    if at < 0:
        return data
    end = data.find(b"]", at)
    return data[:at] if end < 0 else data[:at] + data[end + 1 :]


def _first_page(pages: list[dp.PdfEditorPage]) -> int:
    return pages[0].page_no if pages else 0


def _edit_4f(ed: dp.PdfEditor, t: Edit) -> int | None:
    """Encryption, XMP text, JSON dictionaries, outline items, contents pages and images (4f.1, 4f.2), or
    None for another op."""
    if t.op == "encrypt":
        algorithm = ALGORITHMS.get(t.e[1])
        kw: dict[str, Any] = {
            "user_password": _token(t.e[2]),
            "owner_password": None if t.e[3] == "-" else _token(t.e[3]),
        }
        if t.e[4] != "-":
            kw["permissions"] = t.n(4)
        if algorithm is None:  # a value outside the enum
            _refused(ed.encrypt, algorithm=99, **kw)
        _passing(ed.encrypt, algorithm=algorithm, **kw)
    elif t.op == "remove_encryption":
        ed.remove_encryption()
    elif t.op == "set_xmp_metadata" and t.e[1].startswith("x+"):
        ed.set_xmp_metadata(packet=_token(t.e[1]))
    elif t.op == "set_xmp_metadata_text":
        _passing(ed.set_xmp_metadata, packet=_text_token(t.e[1]))
    elif t.op == "add_annotation":
        _json(
            lambda a, **kw: ed.add_annotation(annotation=a, **kw),
            t.e[2],
            page_no=t.n(1),
        )
    elif t.op == "set_viewer_preferences":
        if t.e[1] == "-":
            ed.set_viewer_preferences(preferences=None)
        else:
            _json(lambda p: ed.set_viewer_preferences(preferences=p), t.e[1])
    elif t.op == "add_outline_item":
        kw = {"title": t.text(1) or "", "page_no": t.n(2) if _given(t, 2) else None}
        for i, name in ((3, "url"), (4, "left"), (5, "top"), (6, "zoom"), (7, "color")):
            if _given(t, i):
                kw[name] = (
                    t.text(i)
                    if name == "url"
                    else _numbers(t, i)
                    if name == "color"
                    else t.a[i]
                )
        for i, name in ((8, "bold"), (9, "italic"), (10, "is_open"), (11, "parent")):
            if _given(t, i):
                kw[name] = t.n(i) if name == "parent" else t.a[i] != 0
        return ed.add_outline_item(**kw)
    elif t.op == "update_outline_item":
        kw = {}
        names = (
            "title",
            "page_no",
            "url",
            "left",
            "top",
            "zoom",
            "color",
            "bold",
            "italic",
            "is_open",
        )
        for i, name in enumerate(names, 2):
            if not _given(t, i):
                continue
            if t.e[i] == "none" and name in (
                "page_no",
                "url",
                "left",
                "top",
                "zoom",
                "color",
            ):
                kw[name] = None  # Python's None
            elif name in ("title", "url"):
                kw[name] = t.text(i)
            elif name == "page_no":
                kw[name] = t.n(i)
            elif name == "color":
                kw[name] = _numbers(t, i)
            else:
                kw[name] = t.a[i] != 0 if i >= 9 else t.a[i]
        ed.update_outline_item(item_id=t.n(1), **kw)
    elif t.op == "add_table_of_contents":
        kw = {"page_size": _page_size(t, 6)}
        for i, name in (
            (1, "before_page_no"),
            (2, "title"),
            (3, "font"),
            (4, "size"),
            (5, "max_depth"),
        ):
            if _given(t, i):
                kw[name] = (
                    t.text(i)
                    if name == "title"
                    else _value(dp.StandardFont, t.e[i])
                    if name == "font"
                    else t.a[i]
                    if name == "size"
                    else t.n(i)
                )
        return _first_page(_typed(ed.add_table_of_contents, **kw))
    elif t.op == "add_images":
        return _first_page(
            _typed(
                ed.add_images,
                pictures=[_picture(x) for x in t.e[5:]],
                before_page_no=t.n(1) if _given(t, 1) else None,
                page_size=_page_size(t, 2),
                margin=t.a[3] if _given(t, 3) else 0,
                dpi=t.a[4] if _given(t, 4) else None,
            )
        )
    else:
        return None
    return 0


TOOLTIP_AT = {  # the form adds, by where their tooltip token is
    "add_text_field": 12,
    "add_checkbox": 10,
    "add_choice_field": 13,
    "add_radio_group": 8,
    "add_signature_field": 8,
}


def _form_edit(ed: dp.PdfEditor, t: Edit) -> int | None:
    """The typed form fields (4f.2 (b)), or None for another op; rect: four numbers at e[3:7]."""
    if t.op not in TOOLTIP_AT and t.op != "update_form_field":
        return None
    if t.op == "update_form_field":
        kw: dict[str, Any] = {}
        if _given(t, 2):
            kw["new_name"] = t.text(2)
        if _given(t, 3):
            kw["rect"] = _numbers(t, 3)
        if _given(t, 4):
            kw["read_only"] = t.a[4] != 0
        if _given(t, 5):
            kw["required"] = t.a[5] != 0
        if _given(t, 6):
            kw["tooltip"] = None if t.e[6] == "none" else t.text(6)
        if _given(t, 7):
            kw["options"] = _list(t, 7)
        ed.update_form_field(name=t.e[1].replace("_", " "), **kw)
        return 0
    kw = {
        "page_no": t.n(1),
        "name": t.e[2].replace("_", " "),
        "tooltip": t.text(TOOLTIP_AT[t.op]),
    }
    if t.op == "add_radio_group":
        states = _list(t, 3) if _given(t, 3) else []
        rects = _numbers(t, 4) if _given(t, 4) else []
        if len(set(states)) < len(states):
            # repeated states: a dict cannot hold them (C and C++: INVALID_ARGUMENT)
            raise _BindingRefused
        buttons: dict[str, Sequence[float]] = {
            s: (rects + [0.0] * 4 * len(states))[4 * k : 4 * k + 4]
            for k, s in enumerate(states)
        }
        ed.add_radio_group(
            buttons=buttons,
            selected=t.text(5),
            read_only=_on(t, 6),
            required=_on(t, 7),
            **kw,
        )
        return 0
    kw["rect"] = t.a[3:7]
    if t.op == "add_text_field":
        ed.add_text_field(
            value=t.text(7),
            multiline=_on(t, 8),
            font_size=t.a[9] if _given(t, 9) else 12,
            read_only=_on(t, 10),
            required=_on(t, 11),
            **kw,
        )
    elif t.op == "add_checkbox":
        ed.add_checkbox(
            checked=_on(t, 7), read_only=_on(t, 8), required=_on(t, 9), **kw
        )
    elif t.op == "add_choice_field":
        ed.add_choice_field(
            options=_list(t, 7) if _given(t, 7) else [],
            value=t.text(8),
            editable=_on(t, 9),
            font_size=t.a[10] if _given(t, 10) else 12,
            read_only=_on(t, 11),
            required=_on(t, 12),
            **kw,
        )
    else:
        ed.add_signature_field(required=_on(t, 7), **kw)
    return 0


def _editor_doc(row: Row) -> EditorDoc:
    """Every page of the row's editor by page(n), renderable unless the row says otherwise."""
    source = _editor_source(row)
    editor = _open_editor(row, source)
    d = EditorDoc(source, editor, editor.page_count())
    kw = _options(row.opts, True)
    for n in range(1, d.total + 1):
        d.order.append(n)
        d.pages[n] = editor.page(n, **kw)
    return d


def _checksum(image: dp.Image) -> str:
    return hashlib.blake2b(image.pixels.tobytes(), digest_size=16).hexdigest()


EDITOR_VERBS = {
    "reopen",
    "write_path",
    "digest",
    "annotate",
    "editor_open",
    "editor_empty",
    "editor_page",
    "edit",
    "read",
    "view",
    "is_modified",
    "output",
    "raw",
    "editor_lifetime",
}

BOXES = ("media", "crop", "bleed", "trim", "art")


def _editor_row(row: Row) -> None:
    """The verbs of editor.tsv that need the editor itself."""
    v, want = row.verb, (row.exp[0] if row.exp else "")
    if v == "editor_open":
        assert _status(lambda: _open_editor(row), "password" in row.opts) == want
    elif v == "editor_empty":
        editor = dp.PdfEditor(
            preserve_page_labels=_flag(row, "preserve_page_labels", True)
        )
        written = editor.to_bytes()
        got = [editor.page_count(), int(editor.is_modified)]
        got.append(dp.page_count(dp.Source.from_bytes(written.tobytes())))
        assert got == [int(e) for e in row.exp]
        assert _status(lambda: dp.PdfEditor(strict=True)) == "invalid_argument"
    elif v == "editor_page":
        editor = _open_editor(row)
        kw = _options(row.opts)
        if row.args[1:2] == ["eager"]:
            kw["eager"] = dp.RenderConfig(scale=1.0)
        assert _status(lambda: editor.page(int(row.args[0]), **kw)) == want
    elif v == "edit":
        # the status, is_modified, then `unchanged` (scoping §3.6 (a)) or the returned number
        editor = _open_editor(row)
        number: list[int] = []
        assert _status(lambda: number.append(_apply_edit(editor, row.args))) == want
        assert int(editor.is_modified) == int(row.exp[1])
        if row.exp[2:] == ["unchanged"]:
            fresh = _open_editor(row)
            # without the trailer's /ID, which qpdf seeds with the current second (4f.5 F1)
            assert _without_id(editor.to_bytes().tobytes()) == _without_id(
                fresh.to_bytes().tobytes()
            )
            assert editor.page_count() == fresh.page_count()
        elif len(row.exp) > 2:
            assert number == [int(row.exp[2])]
    elif v in ("read", "view"):
        _editor_read_row(row)
    elif v == "is_modified":
        assert int(_open_editor(row).is_modified) == int(row.exp[0])
    elif v in ("output", "raw"):
        _editor_output_row(row)
    elif v in ("reopen", "write_path", "digest", "annotate"):
        _editor_4f_row(row)
    elif v == "editor_lifetime":
        # the page, its table, a render, info() and source() outlive the editor and everything else (b5)
        d = _editor_doc(row)
        page = d.pages[int(row.args[0])]
        table = page.cells(KINDS[row.args[1]])
        col = getattr(table, row.args[2])
        text = table.text()
        reference = _checksum(page.render(1.0))
        info = d.editor.info()
        version = info.pdf_version
        data = d.editor.source().bytes
        before = data.tobytes()
        d.release()
        del d, table
        gc.collect()
        assert col[0] == pytest.approx(row.expn[0], abs=row.tol)
        assert text[0] == row.exp[1]
        assert _checksum(page.render(1.0)) == reference
        assert info.pdf_version == version
        assert data.tobytes() == before
    else:
        pytest.fail(f"unknown verb {v}")


def _editor_read_row(row: Row) -> None:
    """read (the editor reads) and view (a page view's reads)."""
    v, want = row.verb, row.exp[0]
    if v == "read":
        # a substring of the text, 0 or 1, the pages' numbers, or a status
        editor = _open_editor(row)
        what = row.args[0]

        def read() -> str:
            if what == "get_fields":
                return editor.get_fields()
            if what == "get_attachment":
                return editor.get_attachment(name=row.args[1]).decode()
            if what == "get_pages_showing_field":
                pages = editor.get_pages_showing_field(name=row.args[1])
                editor.close()  # the views keep it
                return " ".join(str(p.page_no) for p in pages)
            if what in ("has_form", "has_xfa"):
                return str(int(getattr(editor, what)()))
            return str(int(editor.has_form_on_page(page_no=int(row.args[1]))))

        if want in STATUS_NAMES:
            assert _status(read) == want
        elif what.startswith("has_") or what == "get_pages_showing_field":
            assert read() == row.exp_raw
        else:
            assert row.exp_raw in read()
    elif v == "view":
        # get_page(p), then the then= edit, then (except for get_page_no) the editor goes
        editor = _open_editor(row)
        what = row.args[1]
        try:
            view = editor.get_page(page_no=int(row.args[0]))
        except dp.Error:
            assert _status(lambda: editor.get_page(page_no=int(row.args[0]))) == want
            return
        if "then" in row.opts:
            _apply_edit(editor, row.opts["then"].split(":"))
        if what not in ("get_page_no", "get_page_no_other"):
            editor.close()  # the view retains it
            del editor
            gc.collect()
        if what == "box" and row.args[2] not in BOXES:
            assert want == "invalid_argument"  # a box kind no property names (as C++)
            return

        def read_view() -> Any:
            if what == "get_page_no":
                return [editor.get_page_no(page=view)]
            if what == "get_page_no_other":
                return [_open_editor(row).get_page_no(page=view)]
            if what == "box":
                b = getattr(view, f"{row.args[2]}box")
                return [b.x0, b.y0, b.x1, b.y1]
            return getattr(
                view, what
            )  # annotations (JSON text), page_no, rotation, user_unit

        if want in STATUS_NAMES:
            assert _status(read_view) == want
        elif what == "annotations":
            assert row.exp_raw in read_view()
        else:
            got = read_view()
            assert (got if isinstance(got, list) else [got]) == pytest.approx(
                row.expn, abs=row.tol
            )


def _editor_output_row(row: Row) -> None:
    """output (source() and to_bytes()) and raw (the raw objects)."""
    v, want = row.verb, row.exp[0]
    if v == "output":
        # pages, has_password, file | rewritten; source() shares the bytes (the input's, or to_bytes's)
        np = pytest.importorskip("numpy")
        source = _editor_source(row)
        editor = _open_editor(row, source)
        file = b"" if source is None else (CONFORMANCE / row.file).read_bytes()
        if row.args[0] == "to_bytes":
            # 4f.1: encrypted bytes need the output password, which source() carries
            data = editor.to_bytes().tobytes()
            try:
                got = f"{dp.page_count(dp.Source.from_bytes(data))} 0"
            except dp.PasswordError:
                got = f"{dp.page_count(editor.source())} 1"
        else:
            out = editor.source()
            data = out.bytes.tobytes()
            locked = (
                _status(lambda: dp.page_count(dp.Source.from_bytes(data))) == "password"
            )
            got = f"{dp.page_count(out)} {int(locked)}"
            assert source is not None
            shared = editor.to_bytes() if editor.is_modified else source.bytes

            def address(view: memoryview) -> int:
                return int(np.asarray(view).__array_interface__["data"][0])

            assert address(shared) == address(out.bytes) and len(shared) == len(data), (
                "source() copies the bytes"
            )
        got += " file" if data == file else " rewritten"
        assert got == row.exp_raw
    elif v == "raw":
        # trailer and root_object are properties at today's depths (2, 3): a row's depth is a
        # lower bound for its substring
        editor = _open_editor(row)

        def raw() -> str:
            if row.args[0] == "get_object":
                return editor.get_object(
                    object_id=int(row.args[1]), depth=int(row.args[2])
                )
            assert int(row.args[-1]) <= (2 if row.args[0] == "trailer" else 3)
            return getattr(editor, row.args[0])

        if want in STATUS_NAMES:
            assert _status(raw) == want
        else:
            assert row.exp_raw in raw()


def _fnv1a64(data: bytes) -> str:
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return f"{h:016x}"


def _editor_4f_row(row: Row) -> None:
    """reopen, write_path, digest and annotate (4f.1-4f.3; the C++ runner says what the tokens are)."""
    v = row.verb
    if v == "reopen":
        # to_bytes() as a new source with the password token ("-": none), opened by an editor (ok, pages,
        # /R, /P) or appended to an empty editor (ok, pages)
        data = _open_editor(row).to_bytes().tobytes()
        token = None if row.args[1] == "-" else _token(row.args[1])
        got: list[str] = []

        def reopen() -> None:
            again = _passing(dp.Source.from_bytes, data, token)
            if row.args[0] == "parse":  # 5c: the page count and a parser load
                pages = dp.page_count(again)
                dp.Parser(threads=1, max_pending_results=1).load(again)
                got.append(str(pages))
            elif row.args[0] == "open":
                other = dp.PdfEditor(source=again)
                e = other.info().encryption
                got.extend(
                    str(x) for x in (other.page_count(), e.revision, e.permissions)
                )
            else:
                other = dp.PdfEditor()
                other.append(source=again)
                got.append(str(other.page_count()))

        assert " ".join([_status(reopen), *got]) == row.exp_raw
    elif v == "write_path":
        # write_to_path to a target (new, replace: over a file; dir, missing, empty: refused), then the file
        # read back with the password token: ok and its pages, or the status. An os.PathLike target.
        folder = Path(tempfile.mkdtemp(prefix="dpdf-write-row-"))
        file = folder / "out.pdf"
        targets: dict[str, str | Path] = {
            "dir": folder,
            "missing": folder / "no-such-dir" / "out.pdf",
            "empty": "",
        }
        target = targets.get(row.args[0], file)
        if row.args[0] == "replace":
            file.write_bytes(b"original")
        token = None if row.args[1] == "-" else _token(row.args[1])
        pages: list[int] = []

        def write() -> None:
            _open_editor(row).write_to_path(path=target)
            pages.append(dp.page_count(dp.Source.from_file(target, token)))

        got_status = _status(write)
        assert " ".join([got_status, *map(str, pages)]) == row.exp_raw
        assert all(p.name == "out.pdf" for p in folder.iterdir()), (
            "a temporary file was left"
        )
        shutil.rmtree(folder)
    elif v == "digest":
        # the page count and FNV-1a 64 of to_bytes, uncompressed (W2), without the trailer's /ID array
        editor = _open_editor(row)
        editor.set_output_options(
            compress_streams=False, object_streams=dp.ObjectStreams.disable
        )
        data = editor.to_bytes().tobytes()
        at = data.rfind(b"/ID [")
        if at >= 0:
            data = data[:at] + data[data.index(b"]", at) + 1 :]
        assert (
            f"{dp.page_count(dp.Source.from_bytes(data))} {_fnv1a64(data)}"
            == row.exp_raw
        )
    else:
        # annotate: add_annotation's created annotation (JSON text), a substring, or a status
        editor = _open_editor(row)
        created: list[str] = []
        status = _status(
            lambda: created.append(
                _json(
                    lambda a, **kw: editor.add_annotation(annotation=a, **kw),
                    row.args[1],
                    page_no=int(row.args[0]),
                )
            )
        )
        if row.exp_raw in STATUS_NAMES:
            assert status == row.exp_raw
        else:
            assert status == "ok" and row.exp_raw in created[0]


@pytest.mark.parametrize(
    "row",
    _rows(),
    ids=lambda r: f"{'' if r.tsv == 'slice' else r.tsv}{r.line}-{r.verb}",
)
def test_conformance_row(row: Row) -> None:
    v, want = row.verb, (row.exp[0] if row.exp else "")
    _skip_what_qpdf11_cannot(row)
    path = CONFORMANCE / row.file
    if v in ("rows", "bad_field") and _other_owner(row):
        # the typed calls cannot ask for a table kind of the other owner (as C++, spec §10)
        assert want == "invalid_argument"
        return
    if v in CONTRACT_VERBS:
        _contract_row(row)
        return
    if row.tsv.startswith("editor") and v in EDITOR_VERBS:
        _editor_row(row)
        return

    if v == "abi_version":
        assert dp.abi_version() == int(row.exp[0])
        return
    if v == "version":
        assert dp.version() == want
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
        t, m, n = (int(a) for a in row.args)
        assert (
            _status(
                lambda: dp.Parser(
                    threads=t,
                    max_pending_results=m,
                    release_native_memory_every_n_pages=n,
                )
            )
            == want
        )
        return
    if v == "load_error":
        source = dp.Source.from_file(
            str(path), _token(row.args[0]) if row.args else None
        )
        parser = dp.Parser(threads=1, max_pending_results=1)
        assert _status(lambda: parser.load(source), bool(row.args)) == want
        return
    if v == "page_count_source":
        password = _token(row.args[0]) if row.args else None
        if want.isdigit():
            assert dp.page_count(dp.Source.from_file(path, password)) == int(want)
        else:
            assert (
                _status(
                    lambda: dp.page_count(
                        _passing(dp.Source.from_file, path, password)
                    ),
                    bool(row.args),
                )
                == want
            )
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
    if v in ("eager", "render_after_eager", "timing_sum"):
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
    d: AnyDoc = (
        _editor_doc(row)
        if row.tsv.startswith("editor")
        else _doc(
            path,
            int(row.args[0]) if v == "run_order" else 2,
            v != "render_unrenderable",
            row.opts,
            _eager_of(row),
            None if password == "-" else password,
        )
    )
    on_page = v != "run_order" and row.args and row.args[0].isdigit()
    page = d.pages.get(int(row.args[0])) if on_page else None

    if v == "run_total":
        assert isinstance(d, Doc)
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
    elif v == "encoded_name":  # 4f.1: page, IMAGES row -> the resource name
        assert page is not None
        assert page.encoded_image(int(row.args[1])).name == row.exp_raw
    elif v in ("render", "pixel", "encoded", "crop", "decoded_image"):
        assert page is not None
        _image_row(row, page)
    elif v == "render_unrenderable":
        assert page is not None
        assert not page.is_renderable
        assert _status(lambda: page.render(row.argn[1])) == want
    elif v == "view_after_release":
        # the column and text, the eager image, a crop of it and (with keep_image_bytes)
        # an encoded image's bytes, read after page, run, parser and source are gone
        assert page is not None and isinstance(d, Doc)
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


def test_crop_on_two_threads(rounds: int = 20) -> None:
    """5c part 2 (L194): two threads crop one page at two scales, each replacing the other's slot; every crop
    equals the single-thread one at its scale; release_render_cache, then a crop renders again."""
    page = _doc(CONFORMANCE / "slice.pdf").pages[1]
    rect, scales = (
        dp.Rect(100, 500, 300, 600),
        (0.5, 0.75),
    )  # small: the race window is wider against the render
    want = [bytes(page.crop(rect, s).pixels) for s in scales]
    wrong: list[int] = []

    def loop(k: int) -> None:
        for _ in range(rounds):
            if bytes(page.crop(rect, scales[k]).pixels) != want[k]:
                wrong.append(k)

    threads = [threading.Thread(target=loop, args=(k,)) for k in (0, 1)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    assert wrong == []
    page.release_render_cache()
    assert bytes(page.crop(rect, scales[0]).pixels) == want[0]


def test_image_to_pil() -> None:
    """5c part 2 (L195 (5)): Image.to_pil() is an RGBA PIL image over the pixels; it keeps the native image alive."""
    d = _doc(CONFORMANCE / "decoded.pdf")
    # red opaque, green with the /SMask's alpha 0
    pil: Any = d.pages[1].decoded_image(0).to_pil()
    gc.collect()
    assert (pil.mode, pil.size) == ("RGBA", (2, 1))
    assert [pil.getpixel((0, 0)), pil.getpixel((1, 0))] == [
        (255, 0, 0, 255),
        (0, 255, 0, 0),
    ]
    page: Any = d.pages[1].render(1.0).to_pil()
    assert (page.mode, page.size) == ("RGBA", (200, 200))


def test_a_newer_output_value_keeps_its_number() -> None:
    """Q94: an output enum value newer than the module (the getters convert through the enum) is a member that
    carries the number, the same member each time, not a ValueError."""
    for enum in (
        dp.PixelFormat,
        dp.ImageFormat,
        dp.ColorModel,
        dp.EncryptionMethod,
        dp.LogLevel,
        dp.TextVisibility,
    ):
        newer = enum(99)
        assert isinstance(newer, enum) and newer.value == 99 and enum(99) is newer
        assert newer.name == "unrecognized_99" and newer not in list(enum)
    assert dp.ImageFormat(dp.ImageFormat.jpx.value) is dp.ImageFormat.jpx
    assert dp.TextVisibility(99) == 99  # an IntEnum: it also reads as the plain int


def test_a_newer_visibility_in_a_row_keeps_its_number() -> None:
    """Q94 for a column of an output value set: a cell row's `visibility` converts through the enum, so a value
    newer than the module reads as its number, not a ValueError. The table's column is patched in memory."""
    import ctypes

    np = pytest.importorskip("numpy")
    cells = _doc(CONFORMANCE / "slice.pdf").pages[1].cells(dp.CellKind.char_cells)
    slot = ctypes.c_int32.from_address(np.asarray(cells.visibility).ctypes.data)
    assert slot.value == cells[0].visibility == dp.TextVisibility.painted
    slot.value = 99
    try:
        assert cells.visibility[0] == 99
        newer = cells[0].visibility
        assert newer is dp.TextVisibility(99) and newer == 99
    finally:
        slot.value = int(dp.TextVisibility.painted)


def test_a_newer_status_code_keeps_its_error() -> None:
    """Q98 (F3, L255): a status code newer than the module is an ErrorCategory member that carries the number, and
    the error that carries it (the base Error, with the library's message) reads it back through `category`."""
    newer = dp.ErrorCategory(99)
    assert (
        newer.value == 99
        and newer.name == "unrecognized_99"
        and newer not in list(dp.ErrorCategory)
    )
    error = dp.Error("the library's message")
    # what the conversion of a status 99 sets (native.cpp make_error)
    setattr(error, "_category", newer)
    assert error.category is newer and str(error) == "the library's message"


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


def test_version_is_the_package_version() -> None:
    import importlib.metadata

    import docling_pdf

    assert docling_pdf.__version__ == importlib.metadata.version("docling-pdf")


def test_range_to_sys_maxsize_gives_every_page() -> None:
    d = _doc(CONFORMANCE / "pages.pdf")
    run = d.parser.run([dp.PageRequest.range(d.id, 1, sys.maxsize)])
    assert sorted(r.page_number for r in run) == list(range(1, d.total + 1))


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
    assert cells[1].left_to_right is True and cells[1].rendering_mode == 0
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
    assert "decode_page" in [t.step for t in timing_rows]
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
