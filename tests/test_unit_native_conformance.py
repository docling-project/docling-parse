"""docling_pdf._native (step 3c): the conformance rows and the lifetime rules.

Every row of tests/conformance/slice.tsv runs through the nanobind binding, as
tests/c/c_consumer.c and tests/cpp/test_sdk_conformance.cpp run them through C
and C++ (docs/api/spec.md §10). test_view_after_release is plan §14 3c's exit
proof: a column read after its page is closed and every other wrapper is gone.
"""

import copy
import gc
import pickle
import subprocess
import sys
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
    line: int
    file: str
    verb: str
    args: list[str]
    exp: list[str]
    exp_raw: str
    tol: float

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
    rows = []
    lines = (CONFORMANCE / "slice.tsv").read_text(encoding="utf-8").splitlines()
    for lineno, line in enumerate(lines, 1):
        if not line or line.startswith("#"):
            continue
        f = line.split("\t")
        assert len(f) == 5, f"slice.tsv:{lineno}: expected 5 tab-separated fields"
        tol = _split(f[4])
        rows.append(
            Row(
                lineno,
                f[0],
                f[1],
                _split(f[2]),
                _split(f[3]),
                f[3],
                float(tol[0]) if tol else 0.0,
            )
        )
    return rows


def _status(call: Any) -> str:
    """Runs `call`; "ok" or the error's category name."""
    try:
        call()
    except dp.Error as e:
        assert str(e), "an error without a message"
        return e.category.name
    return "ok"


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


def _doc(path: Path, threads: int = 2, renderable: bool = True) -> Doc:
    source = dp.Source.from_file(str(path))
    parser = dp.Parser(threads=threads, max_pending_results=4, renderable=renderable)
    doc_id = parser.load(source)
    run = parser.run()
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


def _table(page: dp.Page, name: str) -> dp.Table:
    return page.shapes() if name == "shapes" else page.cells(KINDS[name])


# The request/run contract rows of 4a.2 (C and C++); Python binds them in 4a.3.
PENDING_4A3 = {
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
    "page_count_source",
    "log_callback",
}


@pytest.mark.parametrize("row", _rows(), ids=lambda r: f"{r.line}-{r.verb}")
def test_conformance_row(row: Row) -> None:
    v, want = row.verb, (row.exp[0] if row.exp else "")
    path = CONFORMANCE / row.file
    if v in PENDING_4A3:
        pytest.skip("bound in 4a.3")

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
        assert _status(lambda: parser.load(source)) == want
        return
    if v == "page_count":
        parser = dp.Parser(threads=1, max_pending_results=1)
        assert parser.page_count(parser.load(dp.Source.from_file(str(path)))) == int(
            row.exp[0]
        )
        return
    if v == "source_bytes":
        data = path.read_bytes()
        source = dp.Source.from_bytes(data)
        del data  # from_bytes copied it
        parser = dp.Parser(threads=1, max_pending_results=1)
        assert parser.page_count(parser.load(source)) == int(row.exp[0])
        return

    # the verbs below read a fully parsed document
    d = _doc(
        path, int(row.args[0]) if v == "run_order" else 2, v != "render_unrenderable"
    )
    page = d.pages.get(int(row.args[0])) if v != "run_order" and row.args else None

    if v == "run_total":
        assert d.total == int(row.exp[0])
    elif v == "run_order":
        assert sorted(d.order) == [
            int(e) for e in row.exp
        ]  # no order is promised (L62)
    elif v == "rows":
        assert page is not None and len(_table(page, row.args[1])) == int(row.exp[0])
    elif v == "text":
        assert page is not None
        cells = page.cells(KINDS[row.args[1]])
        i = int(row.args[2])
        assert cells.text()[i] == row.exp_raw
        assert cells[i].text == row.exp_raw
    elif v in ("f64", "i32", "u8"):
        assert page is not None
        table = _table(page, row.args[1])
        i, name = int(row.args[2]), row.args[3]
        got = table.column(name)[i]
        assert got == pytest.approx(row.expn[0], abs=row.tol if v == "f64" else 0)
        if isinstance(table, dp.CellTable):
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
        assert [c.r_x0 for c in cells] == pytest.approx(row.expn, abs=row.tol)
    elif v == "points":
        assert page is not None
        shapes = page.shapes()
        xs = shapes.x() if row.args[3] == "x" else shapes.y()
        assert xs[int(row.args[2])].tolist() == pytest.approx(row.expn, abs=row.tol)
    elif v == "bad_field":
        assert page is not None
        table = _table(page, row.args[1])
        assert _status(lambda: table.column(row.args[2])) == want
    elif v == "intersects":
        assert page is not None
        mask = getattr(dp.ContentMask, row.args[1])
        box = dp.Rect(*row.argn[2:6])
        assert page.intersects(box, mask) == bool(int(row.exp[0]))
    elif v in ("render", "pixel"):
        assert page is not None
        image = page.render(row.argn[1])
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
    elif v == "render_unrenderable":
        assert page is not None
        assert not page.is_renderable
        assert _status(lambda: page.render(row.argn[1])) == want
    elif v == "view_after_release":
        assert page is not None
        cells = page.cells(KINDS[row.args[1]])
        col = getattr(cells, row.args[2])
        cell0 = cells[0]
        del page, cells
        d.pages.clear()
        del d
        gc.collect()
        assert col[0] == pytest.approx(row.expn[0], abs=row.tol)
        assert cell0.text == row.exp[1]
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
    assert page_copy.number == 1  # a copy stays open

    words.close()
    assert closed(lambda: len(words))
    assert closed(lambda: words.text())
    assert closed(lambda: words.r_x0)
    assert closed(lambda: words[0])
    shapes.close()
    assert closed(lambda: shapes.x())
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
    assert closed(lambda: d.parser.run())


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
        parser.load(dp.Source.from_bytes(pdf_bytes))
        result = parser.run().next()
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
    for obj in (d.source, page, words, page.shapes(), image, words[0]):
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
    for unpicklable in (d.source, page, words, image, d.parser):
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
    with pytest.raises(TypeError):
        dp.Parser(threads="1")  # type: ignore[arg-type]


# ---- GIL (scoping b5) ---------------------------------------------------------

_GIL_CHILD = """
import sys, threading, time
from docling_pdf import _native as dp
dp.set_log_level(dp.LogLevel.fatal)
sys.setswitchinterval(100)  # this thread hands over the GIL only when it blocks
parser = dp.Parser(threads=1, max_pending_results=1)
parser.load(dp.Source.from_bytes(sys.stdin.buffer.read()))
run = parser.run()
ticks, stop = [], threading.Event()
def heartbeat():
    while not stop.wait(0.001):
        ticks.append(time.monotonic())
helper = threading.Thread(target=heartbeat)
helper.start()
time.sleep(0.1)  # the worker claims the slow page
start = time.monotonic()
if sys.argv[1] == "next":
    assert run.next()
else:
    run.close()  # the last references join the busy worker
    parser.close()
end = time.monotonic()
stop.set()
helper.join()
assert any(start < t < end for t in ticks), f"no heartbeat in {end - start:.3f} s"
"""


@pytest.mark.parametrize("mode", ["next", "close"])
def test_native_work_releases_the_gil(mode: str) -> None:
    text = "1 0 0 1 10 10 Tm (abcdefghij) Tj " * 30000
    pdf_bytes = build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200]"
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
parser.load(dp.Source.from_file({str(CONFORMANCE / "slice.pdf")!r}))
run = parser.run()
first = run.next()
"""
    subprocess.run([sys.executable, "-c", code], check=True, timeout=60)
