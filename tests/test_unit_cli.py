"""The docling-pdf command-line tool against the Python API (docs/plans/review/cli-scoping.md §5).

The binary is not in the wheel yet (Q147): set DOCLING_PDF_CLI to it (the CMake target `docling-pdf`) or put it on
PATH; otherwise the module is skipped.
"""

import json
import math
import os
import shutil
import subprocess
from pathlib import Path

import pytest

import docling_pdf as dp

HERE = Path(__file__).parent / "conformance"
CLI = os.environ.get("DOCLING_PDF_CLI") or shutil.which("docling-pdf")

pytestmark = pytest.mark.skipif(
    not CLI, reason="no docling-pdf binary (set DOCLING_PDF_CLI)"
)

NOT_FIELDS = {"close", "column", "is_closed"}
PAGE_TABLES = [
    "char_cells",
    "word_cells",
    "line_cells",
    "shapes",
    "images",
    "widgets",
    "hyperlinks",
    "annotations",
]


def cli(*args: object, check: int | None = 0) -> subprocess.CompletedProcess:
    assert CLI
    out = subprocess.run([CLI, *map(str, args)], capture_output=True, timeout=120)
    if check is not None:
        assert out.returncode == check, out.stderr.decode()
    return out


def pages_of(
    path: Path, pages: list[int] | None = None, password: str | None = None, **decode
):
    parser = dp.Parser()
    doc = parser.load(dp.Source.from_file(path, password))
    request = (
        dp.PageRequest.all(doc, **decode)
        if pages is None
        else dp.PageRequest.pages(doc, pages, **decode)
    )
    return sorted(
        ((r.page_number, r.page) for r in parser.run([request])), key=lambda x: x[0]
    )


def page_table(page, kind: str):
    if kind.endswith("_cells"):
        return page.cells(getattr(dp.CellKind, kind))
    return getattr(page, kind)()


def columns(table) -> dict[str, list]:
    """Every field of a Python table by name: memoryviews, text lists and span lists as plain values."""
    out = {}
    for name in dir(table):
        if name.startswith("_") or name in NOT_FIELDS:
            continue
        value = getattr(table, name)
        value = value() if callable(value) else value
        if isinstance(value, memoryview):
            out[name] = [bool(v) for v in value] if value.format == "B" else list(value)
        else:
            out[name] = [list(v) if isinstance(v, memoryview) else v for v in value]
    return out


def json_value(v):
    if isinstance(v, float):
        return v if math.isfinite(v) else None
    if isinstance(v, list):
        return [json_value(x) for x in v]
    return v


def same(a, b) -> bool:
    if (
        isinstance(a, float)
        and isinstance(b, float)
        and math.isnan(a)
        and math.isnan(b)
    ):
        return True
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    return a == b


def tsv_unescape(cell: str) -> str:
    out, i = [], 0
    while i < len(cell):
        if cell[i] == "\\":
            out.append({"t": "\t", "n": "\n", "r": "\r", "\\": "\\"}[cell[i + 1]])
            i += 2
        else:
            out.append(cell[i])
            i += 1
    return "".join(out)


def tsv_value(cell: str, like):
    if isinstance(like, bool):
        return bool(int(cell))
    if isinstance(like, int):
        return int(cell)
    if isinstance(like, float):
        return float(cell)
    if isinstance(like, list):
        return [float(x) for x in cell.split(",")] if cell else []
    return tsv_unescape(cell)


def test_version() -> None:
    assert (
        cli("--version").stdout.decode()
        == f"docling-pdf {dp.__version__} (ABI {dp.abi_version()})\n"
    )
    help_text = cli("text", "--help").stdout.decode()
    assert (
        "Experimental" in help_text
        and "--no-keep-shapes" in help_text
        and "--keep-shapes " not in help_text
    )


@pytest.mark.parametrize(
    "name", ["pages.pdf", "content.pdf", "rotated.pdf", "offset_crop.pdf"]
)
@pytest.mark.parametrize("mode", ["plain", "layout"])
def test_text(name: str, mode: str) -> None:
    expected = "\f".join(
        page.text(getattr(dp.TextMode, mode)) for _, page in pages_of(HERE / name)
    )
    assert cli("text", HERE / name, "--mode", mode).stdout == expected.encode()


def test_text_selection_and_output_file(tmp_path: Path) -> None:
    expected = "\f".join(
        page.text() for _, page in pages_of(HERE / "pages.pdf", [2, 4, 5])
    )
    assert (
        cli("text", HERE / "pages.pdf", "--pages", "4-,2,2").stdout == expected.encode()
    )
    out = tmp_path / "out.txt"
    out.write_text("old")
    assert cli("text", HERE / "pages.pdf", "--pages", "2,4-", "-o", out).stdout == b""
    assert out.read_bytes() == expected.encode()
    assert sorted(p.name for p in tmp_path.iterdir()) == [
        "out.txt"
    ]  # no temporary file left


@pytest.mark.parametrize(
    "name", ["content.pdf", "rotated.pdf", "annotations.pdf", "shape_lines.pdf"]
)
@pytest.mark.parametrize("kind", PAGE_TABLES)
@pytest.mark.parametrize("file_type", ["tsv", "jsonl"])
def test_table(name: str, kind: str, file_type: str) -> None:
    lines = (
        cli("table", HERE / name, "--kind", kind, "--file-type", file_type)
        .stdout.decode()
        .splitlines()
    )
    if file_type == "tsv":
        header = lines.pop(0).split("\t")
        assert header[0] == "page_number"
        raw = [dict(zip(header, line.split("\t"))) for line in lines]
    else:
        raw = [json.loads(line) for line in lines]
    expected_rows = []
    for page_number, page in pages_of(HERE / name):
        cols = columns(page_table(page, kind))
        for i in range(len(next(iter(cols.values())))):
            expected_rows.append(
                {"page_number": page_number, **{f: c[i] for f, c in cols.items()}}
            )
    assert len(raw) == len(expected_rows)
    for got, want in zip(raw, expected_rows):
        assert set(got) == set(want)  # every field, named as the API
        for field, value in want.items():
            if file_type == "tsv":
                assert same(tsv_value(got[field], value), value), (
                    field,
                    got[field],
                    value,
                )
            else:
                assert same(got[field], json_value(value)), (field, got[field], value)


def test_table_nan_and_fields() -> None:
    out = cli(
        "table",
        HERE / "annotations.pdf",
        "--kind",
        "annotations",
        "--fields",
        "rect_x0,index",
    ).stdout.decode()
    lines = out.splitlines()
    assert lines[0] == "page_number\trect_x0\tindex"
    assert any(line.split("\t")[1] == "nan" for line in lines[1:])
    out = cli(
        "table",
        HERE / "annotations.pdf",
        "--kind",
        "annotations",
        "--file-type",
        "jsonl",
    ).stdout.decode()
    assert any(json.loads(line)["rect_x0"] is None for line in out.splitlines())


def test_table_timings_rows() -> None:
    # The durations are measured, so only the steps are compared (Q148).
    out = cli(
        "table", HERE / "pages.pdf", "--kind", "timings", "--file-type", "jsonl"
    ).stdout.decode()
    got = [(r["page_number"], r["step"]) for r in map(json.loads, out.splitlines())]
    want = [
        (n, s)
        for n, page in pages_of(HERE / "pages.pdf")
        for s in page.timings().step()
    ]
    assert sorted(set(got)) == sorted(set(want))


@pytest.mark.parametrize("name", ["rotated.pdf", "offset_crop.pdf"])
@pytest.mark.parametrize("boundary", ["crop", "media"])
def test_geometry(name: str, boundary: str) -> None:
    out = cli(
        "geometry", HERE / name, "--page-boundary", boundary, "--file-type", "jsonl"
    ).stdout.decode()
    got = [json.loads(line) for line in out.splitlines()]
    want = []
    for n, page in pages_of(
        HERE / name, page_boundary=getattr(dp.PageBoundary, boundary)
    ):
        g = page.geometry
        row = {
            "page_number": n,
            "width": g.width,
            "height": g.height,
            "rotation": g.rotation,
            "user_unit": g.user_unit,
        }
        for box in ("media", "crop", "bleed", "trim", "art"):
            r = getattr(g, box)
            row.update(
                {
                    f"{box}.x0": r.x0,
                    f"{box}.y0": r.y0,
                    f"{box}.x1": r.x1,
                    f"{box}.y1": r.y1,
                }
            )
        want.append(row)
    assert got == want
    tsv = (
        cli("geometry", HERE / name, "--page-boundary", boundary)
        .stdout.decode()
        .splitlines()
    )
    header = tsv[0].split("\t")
    assert [
        {k: tsv_value(v, w[k]) for k, v in zip(header, line.split("\t"))}
        for line, w in zip(tsv[1:], want)
    ] == want


@pytest.mark.parametrize("name", ["docinfo.pdf", "destinations.pdf", "content.pdf"])
def test_info(name: str) -> None:
    got = json.loads(cli("info", HERE / name).stdout)
    parser = dp.Parser()
    doc = parser.load(dp.Source.from_file(HERE / name))
    info = parser.document_info(doc)
    count = parser.page_count(doc)
    e = info.encryption
    want = {
        "page_count": count,
        "pdf_version": info.pdf_version,
        "extension_level": info.extension_level,
        "encryption": {
            "encrypted": e.encrypted,
            "revision": e.revision,
            "version": e.version,
            "permissions": e.permissions,
            **{
                m: getattr(e, m).name.lower()
                for m in ("stream_method", "string_method", "file_method")
            },
        },
        "language": info.language,
        "marked": info.marked,
        "page_layout": info.page_layout,
        "page_mode": info.page_mode,
        "viewer_preferences": json.loads(info.viewer_preferences)
        if info.viewer_preferences
        else None,
        "page_label": [info.page_label(p) for p in range(1, count + 1)],
    }
    for table in (
        "outline",
        "info",
        "named_destinations",
        "open_destination",
        "attachments",
        "scripts",
    ):
        cols = columns(getattr(info, table)())
        n = len(getattr(info, table)())
        want[table] = [{f: json_value(c[i]) for f, c in cols.items()} for i in range(n)]
    assert got == want
    named = json.loads(
        cli("info", HERE / name, "--fields", "structure_tree,xmp_text").stdout
    )
    assert list(named) == ["structure_tree", "xmp_text"]
    assert named["xmp_text"] == info.xmp_text
    assert named["structure_tree"] == (
        json.loads(info.structure_tree) if info.structure_tree else None
    )


# ---- refusals (§1.8) -----------------------------------------------------------


def test_passwords(tmp_path: Path) -> None:
    assert cli("text", HERE / "encrypted.pdf", check=1).stdout == b""
    assert (
        b"docling-pdf: password: "
        in cli("text", HERE / "encrypted.pdf", "--password", "wrong", check=1).stderr
    )
    expected = "\f".join(
        p.text() for _, p in pages_of(HERE / "encrypted.pdf", password="secret")
    ).encode()
    assert (
        cli("text", HERE / "encrypted.pdf", "--password", "secret").stdout == expected
    )
    for content in (b"secret\n", b"secret\r\n", b"secret"):
        (tmp_path / "pw").write_bytes(content)
        assert (
            cli(
                "text", HERE / "encrypted.pdf", "--password-file", tmp_path / "pw"
            ).stdout
            == expected
        )
    (tmp_path / "pw").write_bytes(b"secret\n\n")  # only one newline is removed
    err = cli(
        "text", HERE / "encrypted.pdf", "--password-file", tmp_path / "pw", check=1
    ).stderr
    assert b"secret" not in err  # no message echoes a password
    cli(
        "text",
        HERE / "encrypted.pdf",
        "--password",
        "x",
        "--password-file",
        tmp_path / "pw",
        check=20,
    )


def test_damaged() -> None:
    out = cli("text", HERE / "not_a_pdf.bin", check=2)
    assert out.stdout == b"" and b"docling-pdf: damaged: " in out.stderr


@pytest.mark.parametrize(
    "selection", ["0", "3-1", "1,,2", "", "x", "-2", "1-2-3", " 1", "9", "6-"]
)
def test_bad_selection(selection: str) -> None:
    out = cli("text", HERE / "pages.pdf", "--pages", selection, check=20)
    assert out.stdout == b"" and out.stderr.startswith(
        b"docling-pdf: invalid_argument: "
    )


def test_output_is_input(tmp_path: Path) -> None:
    pdf = tmp_path / "in.pdf"
    shutil.copy(HERE / "pages.pdf", pdf)
    before = pdf.read_bytes()
    (tmp_path / "link.pdf").symlink_to(pdf)
    os.link(pdf, tmp_path / "hard.pdf")
    for out in (
        pdf,
        tmp_path / "link.pdf",
        tmp_path / "hard.pdf",
        tmp_path / "." / "in.pdf",
    ):
        for command in (
            ["text"],
            ["table", "--kind", "char_cells"],
            ["geometry"],
            ["info"],
        ):
            assert cli(command[0], pdf, *command[1:], "-o", out, check=20).stdout == b""
    cli("text", tmp_path / "link.pdf", "-o", pdf, check=20)  # the input through a link
    assert pdf.read_bytes() == before
    assert sorted(p.name for p in tmp_path.iterdir()) == [
        "hard.pdf",
        "in.pdf",
        "link.pdf",
    ]


def test_unwritable_output(tmp_path: Path) -> None:
    assert (
        b"docling-pdf: write: "
        in cli("text", HERE / "pages.pdf", "-o", tmp_path, check=12).stderr
    )
    cli("text", HERE / "pages.pdf", "-o", tmp_path / "missing" / "out.txt", check=12)


def test_page_failure_leaves_the_other_pages(tmp_path: Path) -> None:
    out = tmp_path / "out.tsv"
    run = cli(
        "table",
        HERE / "damaged_page.pdf",
        "--kind",
        "char_cells",
        "--fields",
        "text",
        "-o",
        out,
        check=2,
    )
    assert run.stderr.decode().strip().splitlines()[-1].endswith("(page 2)")
    rows = out.read_text().splitlines()
    assert (
        rows[0] == "page_number\ttext"
        and len(rows) > 1
        and all(r.startswith("1\t") for r in rows[1:])
    )
    assert sorted(p.name for p in tmp_path.iterdir()) == ["out.tsv"]
    # a delivered page that fails (missing_content) is left out the same way, the exit status its category
    run = cli("text", HERE / "pages.pdf", "--no-create-line-cells", check=21)
    assert (
        run.stdout == b"" and run.stderr.count(b"docling-pdf: missing_content: ") == 5
    )


def test_syntax_errors() -> None:
    for args in (
        ["nope"],
        ["text", HERE / "pages.pdf", "--bogus"],
        ["text", HERE / "pages.pdf", HERE / "pages.pdf"],
        ["text", HERE / "pages.pdf", "--keep-shapes", "--no-keep-shapes"],
        ["text", HERE / "pages.pdf", "--mode", "fancy"],
        ["text", HERE / "pages.pdf", "--threads", "two"],
        ["table", HERE / "pages.pdf"],
        ["table", HERE / "pages.pdf", "--kind", "char_cells", "--fields", "text,nope"],
        ["info", HERE / "pages.pdf", "--fields", "nope"],
    ):
        assert cli(*args, check=20).stdout == b""
