"""The docling-pdf command-line tool against the Python API (docs/plans/review/cli-scoping.md §5).

Set DOCLING_PDF_CLI to the binary (the CMake target `docling-pdf`), or have `docling-pdf` on PATH (the wheel's
console script); otherwise the module is skipped.
"""

import json
import math
import os
import shutil
import subprocess
from collections.abc import Sequence
from pathlib import Path
from typing import Any

import pytest
from PIL import Image as PILImage

import docling_pdf as dp

HERE = Path(__file__).parent / "conformance"
CLI = os.environ.get("DOCLING_PDF_CLI") or shutil.which("docling-pdf")

pytestmark = pytest.mark.skipif(
    not CLI, reason="no docling-pdf binary (set DOCLING_PDF_CLI)"
)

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


CELL_FIELDS = (
    "artifact_subtype", "artifact_type", "clip_x0", "clip_x1", "clip_y0", "clip_y1",
    "font_key", "font_name", "has_clip_bbox", "left_to_right", "mcid",
    "r_x0", "r_x1", "r_x2", "r_x3", "r_y0", "r_y1", "r_y2", "r_y3",
    "rendering_mode", "space_width", "text", "visibility", "widget",
    "x0", "x1", "y0", "y1",
)  # fmt: skip
DESTINATION_FIELDS = (
    "arguments", "has_page", "has_point", "kind", "page", "page_height", "page_width",
    "x", "y",
)  # fmt: skip

# The fields of each table the CLI writes, named as the Python API names them
FIELDS = {
    "char_cells": CELL_FIELDS,
    "word_cells": CELL_FIELDS,
    "line_cells": CELL_FIELDS,
    "shapes": (
        "dash_array", "dash_phase", "flatness", "has_graphics_state", "line_cap",
        "line_join", "line_width", "miter_limit", "rgb_filling_b", "rgb_filling_g",
        "rgb_filling_r", "rgb_stroking_b", "rgb_stroking_g", "rgb_stroking_r",
        "x", "x0", "x1", "y", "y0", "y1",
    ),
    "images": (
        "has_visible_bbox", "image_height", "image_width", "is_visible",
        "visible_x0", "visible_x1", "visible_y0", "visible_y1", "x0", "x1", "y0", "y1",
    ),
    "widgets": (
        "annotation", "appearance_state", "description", "field_flags", "field_name",
        "field_type", "text", "x0", "x1", "y0", "y1",
    ),
    "hyperlinks": ("annotation", "uri", "x0", "x1", "y0", "y1"),
    "annotations": (
        "index", "rect_x0", "rect_x1", "rect_y0", "rect_y1", "subtype",
        "x0", "x1", "y0", "y1",
    ),
    "outline": (*DESTINATION_FIELDS, "level", "object", "open", "title", "url"),
    "info": ("key", "value"),
    "named_destinations": (*DESTINATION_FIELDS, "name"),
    "open_destination": DESTINATION_FIELDS,
    "attachments": (
        "creation_date", "description", "file_size", "filename", "mime_type",
        "modification_date", "name",
    ),
    "scripts": ("name", "script"),
}  # fmt: skip


def columns(table, kind: str) -> dict[str, list]:
    """The fields of a Python table by name: memoryviews, text lists and span lists as plain values."""
    out = {}
    for name in FIELDS[kind]:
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
        cols = columns(page_table(page, kind), kind)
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


def test_table_nan_and_fields(tmp_path: Path) -> None:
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
    # page_number may be named: it stays the first column (README finding (d))
    args = ["table", HERE / "pages.pdf", "--kind", "word_cells", "--fields"]
    want = cli(*args, "text").stdout
    assert cli(*args, "page_number,text").stdout == want
    assert cli(*args, "text,page_number").stdout == want
    # page_number alone: one column in every row, valid JSON lines, single file and batch (fix-up check finding 2)
    tsv = cli(*args, "page_number").stdout.decode().splitlines()
    assert tsv[0] == "page_number" and len(tsv) > 1
    assert all(len(row.split("\t")) == 1 for row in tsv)
    jsonl = cli(*args, "page_number", "--file-type", "jsonl").stdout.decode()
    assert {tuple(json.loads(line)) for line in jsonl.splitlines()} == {
        ("page_number",)
    }
    for kind, more in [("tsv", []), ("jsonl", ["--file-type", "jsonl"])]:
        cli(*args, "page_number", *more, HERE / "rotated.pdf", "-o", tmp_path / kind)
        assert len(list((tmp_path / kind).iterdir())) == 2
        for f in (tmp_path / kind).iterdir():
            rows = f.read_text().splitlines()
            if kind == "tsv":
                assert all(len(row.split("\t")) == 1 for row in rows)
            else:
                assert all(tuple(json.loads(row)) == ("page_number",) for row in rows)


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
        cols = columns(getattr(info, table)(), table)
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


def test_no_page_fails_alike(tmp_path: Path) -> None:
    # a selection of no page (a PDF without pages) is invalid_argument in both routes (§2.6, L287)
    empty = tmp_path / "empty.pdf"
    dp.PdfEditor().write_to_path(empty)
    for command in (["text"], ["geometry"], ["page"], ["table", "--kind", "shapes"]):
        out = cli(command[0], empty, *command[1:], "-o", tmp_path / "one", check=20)
        assert b"no page is selected" in out.stderr
        assert not (tmp_path / "one").exists()
        out = cli(
            command[0],
            empty,
            HERE / "pages.pdf",
            *command[1:],
            "-o",
            tmp_path / "batch",
            check=20,
        )
        assert b"no page is selected" in out.stderr
        assert [p.stem for p in (tmp_path / "batch").iterdir()] == ["pages"]
        shutil.rmtree(tmp_path / "batch")
    cli("render", empty, "-o", tmp_path / "png", check=20)
    cli("images", empty, "-o", tmp_path / "png", check=20)
    assert not (tmp_path / "png").exists()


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
            ["page"],
            ["render"],
            ["images"],
            ["images", "--list"],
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
        ["page", HERE / "pages.pdf", "--kind", "char_cells,nope"],
        ["render", HERE / "pages.pdf"],  # no -o DIR
        ["render", HERE / "pages.pdf", "-o", "-"],
        ["render", HERE / "pages.pdf", "-o", "x", "--crop", "1,2,3"],
        ["render", HERE / "pages.pdf", "-o", "x", "--crop", "1,2,3,4,"],
        ["render", HERE / "pages.pdf", "-o", "x", "--color-widgets", "1,2,3.5"],
        ["render", HERE / "pages.pdf", "-o", "x", "--file-type", "tsv"],
        [
            "render",
            HERE / "pages.pdf",
            "-o",
            "x",
            "--display-widgets",
            "--no-display-widgets",
        ],
        ["images", HERE / "images.pdf"],  # no -o DIR
        ["images", HERE / "images.pdf", "--list", "--encoded"],
        ["images", HERE / "images.pdf", "--list", "--file-type", "png"],
        # a number is read whole (review finding 6)
        ["text", HERE / "pages.pdf", "--min-visible-clip-extent", "0.1oops"],
        ["render", HERE / "pages.pdf", "-o", "x", "--scale", "1,5"],
        ["render", HERE / "pages.pdf", "-o", "x", "--min-stroke-width", "1x"],
        ["render", HERE / "pages.pdf", "-o", "x", "--font-similarity-cutoff", ".5."],
        # no leading space or '+', and no exponent without digits (the from_chars syntax kept)
        ["render", HERE / "pages.pdf", "-o", "x", "--scale", " 1"],
        ["render", HERE / "pages.pdf", "-o", "x", "--scale", "+1"],
        ["render", HERE / "pages.pdf", "-o", "x", "--scale", "1e"],
        ["render", HERE / "pages.pdf", "-o", "x", "--crop", "1,2,.,4"],
        # an edit's Output options are checked before its input is opened (review finding 7)
        [
            "remove-encryption",
            "missing.pdf",
            "--object-streams",
            "bogus",
            "-o",
            "x.pdf",
        ],
        [
            "remove-encryption",
            HERE / "encrypted.pdf",
            "--object-streams",
            "bogus",
            "-o",
            "x.pdf",
        ],
        [
            "remove-page",
            "missing.pdf",
            "--pages",
            "1",
            "--linearize",
            "--no-linearize",
            "-o",
            "x.pdf",
        ],
        [
            "append",
            "missing.pdf",
            HERE / "pages.pdf",
            "--object-streams",
            "bogus",
            "-o",
            "x.pdf",
        ],
    ):
        assert cli(*args, check=20).stdout == b""
    assert not Path("x").exists() and not Path("x.pdf").exists()


def test_message_is_one_line() -> None:
    # control characters in a value or a file name are escaped (§1.8, review finding 8)
    run = cli("text", HERE / "pages.pdf", "--mode", "x\nFORGED: y", check=20)
    assert (
        run.stderr
        == b"docling-pdf: invalid_argument: --mode x\\nFORGED: y: not one of layout|plain\n"
    )
    run = cli("text", "no\nsuch\x1b.pdf", check=4)
    assert run.stderr.count(b"\n") == 1 and b"no\\nsuch\\x1b.pdf" in run.stderr


def geometry_json(g) -> dict:
    out = {
        "width": g.width,
        "height": g.height,
        "rotation": g.rotation,
        "user_unit": g.user_unit,
    }
    for box in ("media", "crop", "bleed", "trim", "art"):
        r = getattr(g, box)
        out[box] = {"x0": r.x0, "y0": r.y0, "x1": r.x1, "y1": r.y1}
    return out


def rows_json(table, kind: str) -> list[dict]:
    cols = columns(table, kind)
    n = len(next(iter(cols.values())))
    return [{f: json_value(c[i]) for f, c in cols.items()} for i in range(n)]


@pytest.mark.parametrize(
    "name", ["content.pdf", "annotations.pdf", "images.pdf", "offset_crop.pdf"]
)
@pytest.mark.parametrize("boundary", ["crop", "media"])
def test_page(name: str, boundary: str) -> None:
    out = cli("page", HERE / name, "--page-boundary", boundary).stdout.decode()
    got = [json.loads(line) for line in out.splitlines()]
    want = [
        {
            "page_number": n,
            "page_boundary": boundary,
            "geometry": geometry_json(page.geometry),
            **{kind: rows_json(page_table(page, kind), kind) for kind in PAGE_TABLES},
        }
        for n, page in pages_of(
            HERE / name, page_boundary=getattr(dp.PageBoundary, boundary)
        )
    ]
    assert got == want
    # the sections and the row keys in the spec's order, the same as `table --kind K`'s columns
    assert list(got[0]) == ["page_number", "page_boundary", "geometry", *PAGE_TABLES]
    for kind in PAGE_TABLES:
        rows = [r for p in got for r in p[kind]]
        if rows:
            header = cli("table", HERE / name, "--kind", kind).stdout.decode()
            assert list(rows[0]) == header.splitlines()[0].split("\t")[1:]


def test_page_kinds() -> None:
    def sections(*args: object) -> list[str]:
        out = cli("page", HERE / "content.pdf", "--pages", "1", *args).stdout
        return list(json.loads(out))[3:]

    assert sections("--kind", "timings,char_cells") == ["char_cells", "timings"]
    assert sections("--no-keep-shapes", "--no-create-word-cells") == [
        k for k in PAGE_TABLES if k not in ("shapes", "word_cells")
    ]
    # a kind named and switched off is the API's missing_content, on every page
    run = cli(
        "page", HERE / "pages.pdf", "--kind", "shapes", "--no-keep-shapes", check=21
    )
    assert (
        run.stdout == b"" and run.stderr.count(b"docling-pdf: missing_content: ") == 5
    )


def png_pixels(path: Path) -> tuple[int, int, bytes]:
    with PILImage.open(path) as im:
        assert im.format == "PNG" and im.mode == "RGBA"
        return im.width, im.height, im.tobytes()


def image_pixels(image) -> tuple[int, int, bytes]:
    return image.width, image.height, image.pixels.tobytes()


RENDERS: dict[str, tuple[list[str], dict[str, Any]]] = {
    "default": ([], {}),
    "scale": (["--scale", "1.5"], {"scale": 1.5}),
    "canvas": (["--canvas-width", "300"], {"canvas_width": 300}),
    "crop": (["--crop", "10,20,150,180"], {"crop": dp.Rect(10, 20, 150, 180)}),
    "options": (
        ["--no-render-text", "--draw-text-bbox", "--display-widgets"],
        {"render_text": False, "draw_text_bbox": True, "display_widgets": True},
    ),
}


@pytest.mark.parametrize(
    "name", ["pages.pdf", "content.pdf", "rotated.pdf", "images.pdf", "annotations.pdf"]
)
@pytest.mark.parametrize("how", list(RENDERS))
def test_render(tmp_path: Path, name: str, how: str) -> None:
    args, config = RENDERS[how]
    cli("render", HERE / name, *args, "-o", tmp_path / "out")
    pages = pages_of(HERE / name, renderable=True)
    width = len(str(len(pages)))
    stem = Path(name).stem
    files = {n: tmp_path / "out" / f"{stem}-{n:0{width}d}.png" for n, _ in pages}
    assert sorted((tmp_path / "out").iterdir()) == sorted(files.values())
    for n, page in pages:
        # the Python API's render after the page arrives; the CLI's is eager unless --crop (the same pixels, L236)
        assert png_pixels(files[n]) == image_pixels(
            page.render(dp.RenderConfig(**config))
        ), n


def test_render_refusals(tmp_path: Path) -> None:
    pdf = tmp_path / "in.pdf"
    shutil.copy(HERE / "pages.pdf", pdf)
    before = pdf.read_bytes()
    out = tmp_path / "out"
    out.mkdir()
    (out / "in-2.png").symlink_to(pdf)  # a file render would replace is the input
    assert cli("render", pdf, "-o", out, check=20).stderr.startswith(
        b"docling-pdf: invalid_argument: "
    )
    (out / "in-2.png").unlink()
    os.link(pdf, out / "in-3-0.png")  # an images name, through a hard link
    cli("images", pdf, "-o", out, check=20)
    assert pdf.read_bytes() == before
    assert [p.name for p in out.iterdir()] == ["in-3-0.png"]
    # what render needs is the API's to refuse, for the whole command, before any folder is made
    cli("render", pdf, "-o", tmp_path / "r", "--no-keep-shapes", check=20)
    assert not (tmp_path / "r").exists()
    # a link in another letter case or Unicode form is the file render writes where the file system folds them
    # (review finding 1): never the input replaced
    for stem, link in [("case", "CASE-2.png"), ("\u00e4", "\u00c4-2.png")]:
        src = tmp_path / f"{stem}.pdf"
        shutil.copy(HERE / "pages.pdf", src)
        dest = tmp_path / f"o-{stem}"
        dest.mkdir()
        (dest / link).symlink_to(src)
        folds = (dest / f"{stem}-2.png").exists()
        cli("render", src, "--pages", "2", "-o", dest, check=20 if folds else 0)
        assert src.read_bytes() == before
        batch = tmp_path / f"b-{stem}"
        batch.mkdir()
        shutil.copy(src, batch / src.name)
        shutil.copy(HERE / "pages.pdf", batch / "other.pdf")
        (tmp_path / "bo" / batch.name).mkdir(parents=True)
        (tmp_path / "bo" / batch.name / link).symlink_to(batch / src.name)
        cli(
            "render",
            batch,
            "--pages",
            "2",
            "-o",
            tmp_path / "bo",
            check=20 if folds else 0,
        )
        assert (batch / src.name).read_bytes() == before
        # a link to another input of the batch (fix-up check finding 1): both inputs stay
        d1, d2, bout = (
            tmp_path / f"d1-{stem}",
            tmp_path / f"d2-{stem}",
            tmp_path / f"bout-{stem}",
        )
        for d in (d1, d2, bout):
            d.mkdir()
        shutil.copy(src, d1 / src.name)
        shutil.copy(HERE / "rotated.pdf", d2 / "victim.pdf")
        victim = (d2 / "victim.pdf").read_bytes()
        (bout / link.replace("-2", "-1")).symlink_to(d2 / "victim.pdf")
        folds = (bout / f"{stem}-1.png").exists()
        cli(
            "render",
            d1 / src.name,
            d2 / "victim.pdf",
            "--pages",
            "1",
            "-o",
            bout,
            check=20 if folds else 0,
        )
        assert (d1 / src.name).read_bytes() == before
        assert (d2 / "victim.pdf").read_bytes() == victim
    # an output folder that is a file
    (tmp_path / "file").write_text("x")
    run = cli("render", pdf, "-o", tmp_path / "file", check=12)
    assert run.stderr.startswith(b"docling-pdf: write: ")


def test_render_page_failure_leaves_the_other_pages(tmp_path: Path) -> None:
    run = cli("render", HERE / "damaged_page.pdf", "-o", tmp_path, check=2)
    lines = run.stderr.decode().splitlines()
    assert len(lines) == 1 and lines[0].endswith("(page 2)")
    assert [p.name for p in tmp_path.iterdir()] == ["damaged_page-1.png"]


def images_of(path: Path):
    return pages_of(path, keep_image_bytes=True)


@pytest.mark.parametrize(
    "name", ["images.pdf", "decoded.pdf", "jpx.pdf", "image_name.pdf"]
)
def test_images(tmp_path: Path, name: str) -> None:
    stem = Path(name).stem
    run = cli("images", HERE / name, "-o", tmp_path / "decoded", check=None)
    cli("images", HERE / name, "--encoded", "-o", tmp_path / "encoded")
    pages = images_of(HERE / name)
    width = len(str(len(pages)))
    decoded, encoded, failed = [], [], []
    for n, page in pages:
        for i in range(len(page.images())):
            base = f"{stem}-{n:0{width}d}-{i}"
            e = page.encoded_image(i)
            path = tmp_path / "encoded" / f"{base}.{e.format.name}"
            assert path.read_bytes() == bytes(e.bytes)
            encoded.append(path.name)
            try:
                want = image_pixels(page.decoded_image(i))
            except dp.Error as err:
                failed.append((n, i, err.category))
                continue
            assert png_pixels(tmp_path / "decoded" / f"{base}.png") == want
            decoded.append(f"{base}.png")
    assert decoded
    assert sorted(p.name for p in (tmp_path / "encoded").iterdir()) == sorted(encoded)
    assert sorted(p.name for p in (tmp_path / "decoded").iterdir()) == sorted(decoded)
    # a failed image is reported on its own, ranked by page then index; the others are written
    lines = run.stderr.decode().splitlines()
    assert [line.split(": ")[1] for line in lines] == [c.name for _, _, c in failed]
    assert all(
        line.endswith(f"(page {n}, image {i})")
        for line, (n, i, _) in zip(lines, failed)
    )
    assert run.returncode == (failed[0][2].value if failed else 0)


@pytest.mark.parametrize("file_type", ["tsv", "jsonl"])
def test_images_list(file_type: str) -> None:
    lines = (
        cli("images", HERE / "images.pdf", "--list", "--file-type", file_type)
        .stdout.decode()
        .splitlines()
    )
    if file_type == "tsv":
        header = lines.pop(0).split("\t")
        got = [dict(zip(header, line.split("\t"))) for line in lines]
    else:
        got = [json.loads(line) for line in lines]
    want = []
    for n, page in images_of(HERE / "images.pdf"):
        for i, e in enumerate(page.encoded_images()):
            b = e.box
            want.append(
                {
                    "page_number": n,
                    "index": i,
                    "name": e.name,
                    "format": e.format.name,
                    "color_model": e.color_model.name,
                    "width": e.width,
                    "height": e.height,
                    "bits_per_component": e.bits_per_component,
                    "box.x0": b.x0,
                    "box.y0": b.y0,
                    "box.x1": b.x1,
                    "box.y1": b.y1,
                    "size": len(e.bytes),
                }
            )
    assert len(want) > 1
    if file_type == "tsv":
        got = [{k: tsv_value(v, w[k]) for k, v in g.items()} for g, w in zip(got, want)]
    assert got == want and list(got[0]) == list(want[0])


def test_log_level_default_fatal() -> None:
    # Q149: by default only the CLI's one line reaches stderr; --log-level brings the library's lines back
    quiet = cli("text", HERE / "damaged_page.pdf", check=2).stderr.decode()
    assert len(quiet.splitlines()) == 1 and quiet.startswith("docling-pdf: damaged: ")
    loud = cli("text", HERE / "damaged_page.pdf", "--log-level", "error", check=2)
    assert b"ERR|" in loud.stderr


# ---- the batch mode (§2.6) ----------------------------------------------------

BATCH_FILES = [
    "pages.pdf",
    "content.pdf",
    "rotated.pdf",
    "annotations.pdf",
    "images.pdf",
]
BATCH_COMMANDS = {
    "text": (["text", "--mode", "layout"], ".txt"),
    "table": (["table", "--kind", "word_cells"], ".tsv"),
    "table_jsonl": (["table", "--kind", "shapes", "--file-type", "jsonl"], ".jsonl"),
    "page": (["page"], ".jsonl"),
    "geometry": (["geometry", "--file-type", "jsonl"], ".jsonl"),
}


def folder_of(tmp_path: Path, name: str, files: Sequence[Path | str]) -> Path:
    folder = tmp_path / name
    folder.mkdir(parents=True)
    for f in files:
        f = HERE / f if isinstance(f, str) else f
        shutil.copyfile(f, folder / f.name)
    return folder


def long_pdf(tmp_path: Path, name: str = "long.pdf") -> Path:
    """70 pages: more than one group (64 pages at --threads 1), so it runs in two slices."""
    from pypdf import PdfWriter

    writer = PdfWriter()
    for _ in range(14):
        writer.append(HERE / "pages.pdf")
    path = tmp_path / name
    writer.write(path)
    return path


def no_temporary_files(root: Path) -> bool:
    return not [p for p in root.rglob("*") if p.name.endswith(".tmp")]


def single(tmp_path: Path, args: list, path: Path, ext: str, *more: object) -> bytes:
    out = tmp_path / "single" / (path.stem + ext)
    out.parent.mkdir(exist_ok=True)
    cli(*args, path, *more, "-o", out, check=None)
    return out.read_bytes()


@pytest.mark.parametrize("command", list(BATCH_COMMANDS))
def test_batch_equals_single(tmp_path: Path, command: str) -> None:
    # Q146 (d): each file's batch output is its single-file output, byte for byte
    args, ext = BATCH_COMMANDS[command]
    files = [HERE / n for n in BATCH_FILES]
    cli(*args, *files, "-o", tmp_path / "out")
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == sorted(
        f.stem + ext for f in files
    )
    for f in files:
        assert (tmp_path / "out" / (f.stem + ext)).read_bytes() == single(
            tmp_path, args, f, ext
        ), f.name


def test_batch_render_equals_single(tmp_path: Path) -> None:
    folder = folder_of(tmp_path, "docs", BATCH_FILES)
    cli("render", folder, "--scale", "0.5", "-o", tmp_path / "out")
    for f in BATCH_FILES:
        stem = Path(f).stem
        cli("render", HERE / f, "--scale", "0.5", "-o", tmp_path / "single" / stem)
        want = sorted((tmp_path / "single" / stem).iterdir())
        got = sorted((tmp_path / "out" / "docs").glob(stem + "-*.png"))
        assert [p.name for p in got] == [p.name for p in want]
        assert [p.read_bytes() for p in got] == [p.read_bytes() for p in want], f


def test_batch_groups_and_slices(tmp_path: Path) -> None:
    # --threads 1: groups of 64 pages; the 70-page file closes its group and runs in two slices, the files after it
    # form the next group, and the bytes stay the single-file command's
    files = [
        HERE / "pages.pdf",
        HERE / "content.pdf",
        long_pdf(tmp_path),
        HERE / "rotated.pdf",
    ]
    for args, ext in (BATCH_COMMANDS["text"], BATCH_COMMANDS["table"]):
        out = tmp_path / ("out" + ext)
        cli(*args, *files, "--threads", "1", "-o", out)
        for f in files:
            assert (out / (f.stem + ext)).read_bytes() == single(
                tmp_path, args, f, ext, "--threads", "1"
            ), f.name


def test_batch_files_and_folders_refused(tmp_path: Path) -> None:
    folder = folder_of(tmp_path, "docs", ["pages.pdf"])
    err = cli("text", HERE / "pages.pdf", folder, "-o", tmp_path / "out", check=20)
    assert b"not both" in err.stderr
    assert not (tmp_path / "out").exists()
    cli("text", HERE / "pages.pdf", HERE / "rotated.pdf", check=20)  # no -o DIR
    cli("images", HERE / "pages.pdf", HERE / "rotated.pdf", "-o", tmp_path, check=20)


def test_batch_one_output_path_refused(tmp_path: Path) -> None:
    a = folder_of(tmp_path, "a", ["pages.pdf"])
    b = folder_of(tmp_path, "b", ["pages.pdf"])
    out = tmp_path / "out"
    err = cli("text", a / "pages.pdf", b / "pages.pdf", "-o", out, check=20).stderr
    assert b"would write the same output" in err
    upper = folder_of(tmp_path, "c", [])
    shutil.copyfile(
        HERE / "pages.pdf", upper / "PAGES.pdf"
    )  # one file on a case-insensitive file system
    cli("text", a / "pages.pdf", upper / "PAGES.pdf", "-o", out, check=20)
    folder_of(tmp_path / "c", "a", ["rotated.pdf"])  # two folders named a
    assert (
        b"one name" in cli("text", a, tmp_path / "c" / "a", "-o", out, check=20).stderr
    )
    cli("render", a / "pages.pdf", b / "pages.pdf", "-o", out, check=20)
    assert not out.exists()
    # two outputs the file system makes one file (review finding 2): links planted in -o, and one name in two Unicode
    # forms (NFC and NFD), which a normalization-insensitive file system stores as one
    links = tmp_path / "links"
    links.mkdir()
    (tmp_path / "shared.txt").write_text("")
    for n in ["pages", "b"]:
        (links / f"{n}.txt").symlink_to(tmp_path / "shared.txt")
    shutil.copyfile(HERE / "rotated.pdf", b / "b.pdf")
    run = cli("text", a / "pages.pdf", b / "b.pdf", "-o", links, check=20)
    assert b"are one file" in run.stderr
    nfc, nfd = folder_of(tmp_path, "nfc", []), folder_of(tmp_path, "nfd", [])
    shutil.copyfile(HERE / "pages.pdf", nfc / "\u00e4.pdf")
    shutil.copyfile(HERE / "rotated.pdf", nfd / "a\u0308.pdf")
    (tmp_path / "probe-\u00e4").touch()
    one = (tmp_path / "probe-a\u0308").exists()
    run = cli(
        "text",
        nfc / "\u00e4.pdf",
        nfd / "a\u0308.pdf",
        "-o",
        tmp_path / "u",
        check=20 if one else 0,
    )
    assert len(list((tmp_path / "u").iterdir())) == (1 if one else 2)


def test_output_not_a_regular_file(tmp_path: Path) -> None:
    # a FIFO or a device is refused, not replaced by the rename (review, README finding (a));
    # on Windows the device NUL in any case (L299)
    devices = [os.devnull, os.devnull.upper()] if os.name == "nt" else [os.devnull]
    for device in devices:
        cli("info", HERE / "pages.pdf", "-o", device, check=20)
        cli("text", HERE / "pages.pdf", "-o", device, check=20)
    targets: list[Any] = list(devices)
    if hasattr(os, "mkfifo"):
        fifo = tmp_path / "fifo"
        os.mkfifo(fifo)
        run = cli("text", HERE / "pages.pdf", "-o", fifo, check=20)
        assert b"not a regular file (-o - writes to stdout)" in run.stderr
        assert fifo.is_fifo()
        targets.append(fifo)
    # the edits too: 20, not the library's write refusal 12, and no -o - offered (fix-up check finding 3)
    pdf = HERE / "pages.pdf"
    for edit in [
        ["append", pdf, pdf],
        ["remove-page", pdf, "--pages", "1"],
        ["remove-encryption", pdf],
    ]:
        for target in targets:
            run = cli(*edit, "-o", target, check=20)
            assert run.stderr.decode().endswith(
                f"the output {target} is not a regular file\n"
            )
    assert all(Path(t).is_fifo() for t in targets[len(devices) :])


def test_batch_failed_files_skipped(tmp_path: Path) -> None:
    names = ["pages.pdf", "damaged_page.pdf", "encrypted.pdf", "rotated.pdf"]
    files = [HERE / n for n in names] + [HERE / "not_a_pdf.bin"]
    out = cli(
        "text", *files, "-o", tmp_path / "out", check=2
    )  # the first failure in input order
    lines = out.stderr.decode().splitlines()
    assert lines[0].startswith("docling-pdf: damaged: ") and lines[0].endswith(
        "damaged_page.pdf, page 2)"
    )
    assert (
        lines[1].startswith("docling-pdf: password: ") and "encrypted.pdf" in lines[1]
    )
    assert "not_a_pdf.bin" in lines[2] and len(lines) == 3
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == [
        "damaged_page.txt",
        "pages.txt",
        "rotated.txt",
    ]
    for n in ["pages.pdf", "damaged_page.pdf", "rotated.pdf"]:
        assert (tmp_path / "out" / n.replace(".pdf", ".txt")).read_bytes() == single(
            tmp_path, ["text"], HERE / n, ".txt"
        )
    assert no_temporary_files(tmp_path)


def test_batch_recursive(tmp_path: Path) -> None:
    docs = folder_of(tmp_path, "docs", ["pages.pdf"])
    folder_of(docs, "sub", ["rotated.pdf"])
    (docs / "notes.txt").write_text("not a pdf")
    out = tmp_path / "out"
    cli("text", docs, "-o", out)
    assert sorted(p.relative_to(out).as_posix() for p in out.rglob("*.txt")) == [
        "docs/pages.txt"
    ]
    shutil.rmtree(out)
    cli("text", str(docs) + "/", "--recursive", "-o", out)
    assert sorted(p.relative_to(out).as_posix() for p in out.rglob("*.txt")) == [
        "docs/pages.txt",
        "docs/sub/rotated.txt",
    ]
    assert (out / "docs" / "sub" / "rotated.txt").read_bytes() == single(
        tmp_path, ["text"], HERE / "rotated.pdf", ".txt"
    )


@pytest.mark.skipif(
    os.name != "posix" or os.geteuid() == 0, reason="needs an unreadable folder"
)
def test_batch_unreadable_sub_folder_skipped(tmp_path: Path) -> None:
    # B125: an unreadable sub-folder is reported and skipped like a file; an unreadable folder argument stops
    docs = folder_of(tmp_path, "docs", ["pages.pdf"])
    locked = folder_of(docs, "locked", ["rotated.pdf"])
    out = tmp_path / "out"
    locked.chmod(0)
    try:
        run = cli("text", docs, "--recursive", "-o", out, check=4)
        stopped = cli("text", locked, "-o", tmp_path / "out2", check=4)
    finally:
        locked.chmod(0o755)
    (line,) = run.stderr.decode().splitlines()
    assert line.startswith("docling-pdf: io: cannot read the folder: ")
    assert line.endswith(f"({locked})")
    assert sorted(p.relative_to(out).as_posix() for p in out.rglob("*.txt")) == [
        "docs/pages.txt"
    ]
    assert stopped.stderr.decode().startswith(
        "docling-pdf: io: cannot read the folder "
    )
    assert not (tmp_path / "out2").exists()


def test_batch_pages_per_file(tmp_path: Path) -> None:
    # one --pages for files of different lengths: a file it names a page beyond fails 20 and is skipped
    files = [HERE / "annotations.pdf", HERE / "content.pdf", HERE / "pages.pdf"]
    counts = [len(pages_of(f)) for f in files]
    assert counts[0] < 3 <= counts[1]
    out = cli("text", *files, "--pages", "2-3", "-o", tmp_path / "out", check=20)
    assert b"is beyond the document" in out.stderr and b"annotations.pdf" in out.stderr
    assert not (tmp_path / "out" / "annotations.txt").exists()
    for f in files[1:]:
        assert (tmp_path / "out" / (f.stem + ".txt")).read_bytes() == single(
            tmp_path, ["text", "--pages", "2-3"], f, ".txt"
        )


def test_batch_password_opens_some(tmp_path: Path) -> None:
    files = [HERE / "encrypted.pdf", HERE / "password_raw.pdf", HERE / "pages.pdf"]
    out = cli("text", *files, "--password", "secret", "-o", tmp_path / "out", check=1)
    assert b"password_raw.pdf" in out.stderr
    assert sorted(p.name for p in (tmp_path / "out").iterdir()) == [
        "encrypted.txt",
        "pages.txt",
    ]
    assert (tmp_path / "out" / "encrypted.txt").read_bytes() == single(
        tmp_path, ["text", "--password", "secret"], HERE / "encrypted.pdf", ".txt"
    )


def test_batch_links(tmp_path: Path) -> None:
    docs = folder_of(tmp_path, "docs", ["pages.pdf"])
    other = folder_of(tmp_path, "other", ["rotated.pdf"])
    (docs / "linked").symlink_to(other, target_is_directory=True)  # not followed
    (docs / "file_link.pdf").symlink_to(HERE / "content.pdf")  # a file: followed
    out = tmp_path / "out"
    cli("text", docs, "--recursive", "-o", out)
    assert sorted(p.relative_to(out).as_posix() for p in out.rglob("*.txt")) == [
        "docs/file_link.txt",
        "docs/pages.txt",
    ]
    # the same file reached twice: two arguments, a link, a hard link, overlapping folders
    cli("text", HERE / "pages.pdf", HERE / "./pages.pdf", "-o", out, check=20)
    (other / "content_link.pdf").symlink_to(HERE / "content.pdf")
    assert b"are the same file" in cli("text", docs, other, "-o", out, check=20).stderr
    (other / "content_link.pdf").unlink()
    os.link(other / "rotated.pdf", docs / "hard.pdf")
    cli("text", docs, other, "-o", out, check=20)
    (docs / "hard.pdf").unlink()
    folder_of(docs, "sub", ["annotations.pdf"])
    cli("text", docs, docs / "sub", "--recursive", "-o", out, check=20)


def test_batch_output_inside_input(tmp_path: Path) -> None:
    docs = folder_of(tmp_path, "docs", ["pages.pdf"])
    err = cli("text", docs, "-o", docs / "out", check=20).stderr
    assert b"is inside the input folder" in err
    cli("text", docs, "-o", docs, check=20)
    assert not (docs / "out").exists()
    # an existing output that is an input (a hard link) is refused, also for render's page files
    out = tmp_path / "out" / "docs"
    out.mkdir(parents=True)
    os.link(docs / "pages.pdf", out / "pages.txt")
    cli("text", docs, "-o", tmp_path / "out", check=20)
    os.link(docs / "pages.pdf", out / "pages-1.png")
    cli("render", docs, "-o", tmp_path / "out", check=20)
    assert (docs / "pages.pdf").read_bytes() == (HERE / "pages.pdf").read_bytes()


@pytest.mark.skipif(
    os.name != "posix" or os.geteuid() == 0, reason="needs a read-only folder"
)
def test_batch_unwritable_output_stops(tmp_path: Path) -> None:
    # --threads 1: a's 70 pages (runs 0-1) finish before z's first run (4, after b's runs 2-3) may start, so a's file
    # stays; z's folder cannot be written: the batch stops with 12 and leaves no temporary file
    a = folder_of(tmp_path, "a", [long_pdf(tmp_path)])
    long_pdf(folder_of(tmp_path, "b", []))
    z = folder_of(tmp_path, "z", ["pages.pdf", "rotated.pdf"])
    out = tmp_path / "out"
    (out / "z").mkdir(parents=True)
    (out / "z").chmod(0o555)
    try:
        err = cli("text", a, tmp_path / "b", z, "--threads", "1", "-o", out, check=12)
    finally:
        (out / "z").chmod(0o755)
    assert err.stderr.decode().startswith("docling-pdf: write: ")
    assert list((out / "z").iterdir()) == []
    assert (out / "a" / "long.txt").read_bytes() == single(
        tmp_path, ["text"], a / "long.pdf", ".txt"
    )
    assert no_temporary_files(out)
    assert sorted(p.name for p in a.iterdir()) == ["long.pdf"]
    (tmp_path / "file").write_text("x")  # -o a file: the folder cannot be made
    cli("text", a, z, "-o", tmp_path / "file", check=12)


def jsonl_rows(data: bytes) -> list[dict]:
    return [json.loads(line) for line in data.splitlines()]


def test_batch_timings_rows(tmp_path: Path) -> None:
    # Q148: the measured durations may differ; the rows and steps are the single-file command's
    args = ["table", "--kind", "timings", "--file-type", "jsonl"]
    files = [HERE / "pages.pdf", HERE / "content.pdf"]
    cli(*args, *files, "-o", tmp_path / "out")
    for f in files:
        got = jsonl_rows((tmp_path / "out" / (f.stem + ".jsonl")).read_bytes())
        want = jsonl_rows(single(tmp_path, args, f, ".jsonl"))
        assert [(r["page_number"], r["step"]) for r in got] == [
            (r["page_number"], r["step"]) for r in want
        ]
    page_args = ["page", "--kind", "timings,word_cells"]
    cli(*page_args, *files, "-o", tmp_path / "pages")
    for f in files:
        got = jsonl_rows((tmp_path / "pages" / (f.stem + ".jsonl")).read_bytes())
        want = jsonl_rows(single(tmp_path, page_args, f, ".jsonl"))
        assert len(got) == len(want)
        for g, w in zip(got, want):
            assert [r["step"] for r in g.pop("timings")] == [
                r["step"] for r in w.pop("timings")
            ]
            assert g == w


# ---- edits (§2.2) ------------------------------------------------------------------

UNCOMPRESSED = ["--no-compress-streams", "--object-streams", "disable"]


def digest(data: bytes) -> str:
    """The page count and FNV-1a 64 of the bytes without the trailer's /ID, as the conformance digest rows."""
    at = data.rfind(b"/ID [")
    if at >= 0:
        data = data[:at] + data[data.index(b"]", at) + 1 :]
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return f"{dp.page_count(dp.Source.from_bytes(data))} {h:016x}"


def python_edit(name: str, edit, password: str | None = None, **options) -> str:
    editor = dp.PdfEditor(dp.Source.from_file(HERE / name, password), **options)
    edit(editor)
    editor.set_output_options(
        compress_streams=False, object_streams=dp.ObjectStreams.disable
    )
    return digest(editor.to_bytes().tobytes())


def source(name: str, password: str | None = None):
    return dp.Source.from_file(HERE / name, password)


EDITS: dict[str, tuple[list, str, Any, dict[str, Any]]] = {
    "append": (
        ["append", HERE / "pages.pdf", HERE / "rotated.pdf"],
        "pages.pdf",
        lambda e: e.append(source("rotated.pdf")),
        {},
    ),
    "append_sources": (
        [
            "append",
            HERE / "pages.pdf",
            HERE / "rotated.pdf",
            "--pages",
            "2,1,1",
            "--outline-item",
            "Rotated €",
            HERE / "destinations.pdf",
            "--before-page-no",
            "2",
            "--pages",
            "2-",
            HERE / "destinations.pdf",
            "--no-import-outline",
        ],
        "pages.pdf",
        lambda e: (
            e.append(source("rotated.pdf"), [2, 1, 1], outline_item="Rotated €"),
            e.append(source("destinations.pdf"), [2, 3], before_page_no=2),
            e.append(source("destinations.pdf"), import_outline=False),
        ),
        {},
    ),
    "append_encrypted_source": (
        [
            "append",
            HERE / "docinfo.pdf",
            HERE / "encrypted.pdf",
            "--password",
            "secret",
            "--no-preserve-page-labels",
        ],
        "docinfo.pdf",
        lambda e: e.append(source("encrypted.pdf", "secret")),
        {"preserve_page_labels": False},
    ),
    "remove_pages": (
        ["remove-page", HERE / "pages.pdf", "--pages", "4,2,4"],
        "pages.pdf",
        lambda e: (e.remove_page(4), e.remove_page(2)),
        {},
    ),
    "remove_keep": (
        ["remove-page", HERE / "pages.pdf", "--keep", "2-3", "--clean"],
        "pages.pdf",
        lambda e: [e.remove_page(p, clean=True) for p in (5, 4, 1)],
        {},
    ),
    "remove_attached": (
        [
            "remove-page",
            HERE / "destinations.pdf",
            "--pages",
            "1",
            "--no-detach-references",
        ],
        "destinations.pdf",
        lambda e: e.remove_page(1, detach_references=False),
        {},
    ),
    "remove_encryption": (
        ["remove-encryption", HERE / "encrypted.pdf", "--password", "secret"],
        "encrypted.pdf",
        lambda e: e.remove_encryption(),
        {"password": "secret"},
    ),
    "remove_encryption_aes256": (
        ["remove-encryption", HERE / "password_aes256.pdf", "--password", "ﬁx"],
        "password_aes256.pdf",
        lambda e: e.remove_encryption(),
        {"password": "ﬁx"},
    ),
}


@pytest.mark.parametrize("case", list(EDITS))
def test_edit(tmp_path: Path, case: str) -> None:
    # each edit by page count and digest against the Python editor on the same input (§5)
    args, name, edit, options = EDITS[case]
    options = dict(options)
    out = tmp_path / "out.pdf"
    cli(*args, *UNCOMPRESSED, "-o", out)
    password = options.pop("password", None)
    assert digest(out.read_bytes()) == python_edit(name, edit, password, **options)
    assert sorted(p.name for p in tmp_path.iterdir()) == ["out.pdf"]
    if case.startswith("remove_encryption"):
        assert not dp.PdfEditor(dp.Source.from_file(out)).info().encryption.encrypted


def test_edit_output_options(tmp_path: Path) -> None:
    # without the Output options the API's defaults stay; given, they are the API's
    out = tmp_path / "out.pdf"
    cli("remove-page", HERE / "pages.pdf", "--pages", "1", "-o", out)
    editor = dp.PdfEditor(source("pages.pdf"))
    editor.remove_page(1)
    assert digest(out.read_bytes()) == digest(editor.to_bytes().tobytes())
    cli("remove-page", HERE / "pages.pdf", "--pages", "1", "--linearize", "-o", out)
    assert b"/Linearized" in out.read_bytes()[:1024]


def test_edit_refusals(tmp_path: Path) -> None:
    pages, out = HERE / "pages.pdf", tmp_path / "out.pdf"
    for args in (
        ["remove-page", pages],  # no selection
        ["remove-page", pages, "--pages", "1", "--keep", "2"],
        ["remove-page", pages, "--pages", "1-"],  # every page
        ["remove-page", pages, "--pages", "5,1-4"],
        ["remove-page", pages, "--keep", "6"],
        ["remove-page", pages, "--pages", "0"],
        ["remove-page", pages, "--pages", "9"],  # the API's refusal
        ["append", pages],  # no source
        ["append", pages, "--pages", "1", HERE / "rotated.pdf"],  # misplaced
        ["append", pages, "--before-page-no", "1", HERE / "rotated.pdf"],
        ["append", pages, "--no-import-outline", HERE / "rotated.pdf"],
        ["append", pages, HERE / "rotated.pdf", "--pages", "1", "--pages", "2"],
        ["append", pages, HERE / "rotated.pdf", "--pages", "1-x"],
        [
            "append",
            pages,
            HERE / "rotated.pdf",
            "--import-outline",
            "--no-import-outline",
        ],
        ["append", pages, HERE / "rotated.pdf", "--object-streams", "some"],
        [
            "remove-encryption",
            HERE / "encrypted.pdf",
            "--password",
            "secret",
            "--strict",
            "--no-strict",
        ],
    ):
        run = cli(*args, "-o", out, check=None)
        assert run.returncode == 20 and run.stderr.startswith(
            b"docling-pdf: invalid_argument: "
        ), args
    # an output is needed: -o OUT or --in-place, exactly one; an edit writes no stdout
    cli("remove-encryption", pages, check=20)
    cli("remove-encryption", pages, "-o", "-", check=20)
    cli("remove-encryption", pages, "-o", out, "--in-place", check=20)
    # a page past a source is the API's refusal, in its category (§1.8)
    cli("append", pages, HERE / "rotated.pdf", "--pages", "9", "-o", out, check=10)
    # a wrong password, for IN or a source
    cli(
        "remove-encryption",
        HERE / "encrypted.pdf",
        "--password",
        "wrong",
        "-o",
        out,
        check=1,
    )
    cli("remove-encryption", HERE / "encrypted.pdf", "-o", out, check=1)
    cli(
        "append",
        pages,
        HERE / "encrypted.pdf",
        "--password",
        "wrong",
        "-o",
        out,
        check=1,
    )
    assert not out.exists() and no_temporary_files(tmp_path)


def test_edit_encrypted_input_refused(tmp_path: Path) -> None:
    # Q144: append and remove-page refuse an encrypted IN, also opened by its password or with an empty user
    # password; remove-encryption is the way through
    owner_only = tmp_path / "owner.pdf"
    editor = dp.PdfEditor(source("pages.pdf"))
    editor.encrypt("", "owner")
    editor.write_to_path(owner_only)
    out = tmp_path / "out.pdf"
    for pdf, password in (
        (HERE / "encrypted.pdf", ["--password", "secret"]),
        (owner_only, []),
    ):
        for args in (
            ["append", pdf, *password, HERE / "pages.pdf"],
            ["remove-page", pdf, *password, "--pages", "1"],
        ):
            err = cli(*args, "-o", out, check=20).stderr
            assert b"remove-encryption" in err and b"secret" not in err
        cli("remove-encryption", pdf, *password, "-o", out)
        cli("append", out, HERE / "pages.pdf", "--in-place")
        assert dp.page_count(dp.Source.from_file(out)) == dp.page_count(
            source("pages.pdf")
        ) + dp.page_count(dp.Source.from_file(pdf, *password[1:]))


def test_edit_output_is_input(tmp_path: Path) -> None:
    pdf, other = tmp_path / "in.pdf", tmp_path / "other.pdf"
    shutil.copy(HERE / "pages.pdf", pdf)
    shutil.copy(HERE / "rotated.pdf", other)
    (tmp_path / "link.pdf").symlink_to(pdf)
    (tmp_path / "other-link.pdf").symlink_to(other)
    os.link(pdf, tmp_path / "hard.pdf")
    files = {p.name: p.read_bytes() for p in (pdf, other)}
    for out in (
        pdf,
        tmp_path / "link.pdf",
        tmp_path / "hard.pdf",
        tmp_path / "." / "in.pdf",
    ):
        cli("remove-page", pdf, "--pages", "1", "-o", out, check=20)
        cli("remove-encryption", pdf, "-o", out, check=20)
        cli("append", pdf, other, "-o", out, check=20)
    for out in (
        other,
        tmp_path / "other-link.pdf",
    ):  # an append source, also through a link
        cli("append", pdf, other, "-o", out, check=20)
    cli("remove-page", tmp_path / "link.pdf", "--pages", "1", "-o", pdf, check=20)
    assert {p.name: p.read_bytes() for p in (pdf, other)} == files
    assert sorted(p.name for p in tmp_path.iterdir()) == [
        "hard.pdf",
        "in.pdf",
        "link.pdf",
        "other-link.pdf",
        "other.pdf",
    ]


def test_edit_in_place(tmp_path: Path) -> None:
    # Q142: no input is modified unless --in-place; --in-place replaces it (through a link: the file it names)
    pdf, other = tmp_path / "in.pdf", tmp_path / "other.pdf"
    shutil.copy(HERE / "pages.pdf", pdf)
    shutil.copy(HERE / "rotated.pdf", other)
    (tmp_path / "link.pdf").symlink_to(pdf)
    files = {p.name: p.read_bytes() for p in (pdf, other)}
    cli("append", pdf, other, "-o", tmp_path / "out.pdf")
    cli("remove-page", pdf, "--pages", "1", "-o", tmp_path / "out.pdf")
    assert {p.name: p.read_bytes() for p in (pdf, other)} == files
    out = tmp_path / "out.pdf"
    out.write_bytes(b"old")  # an existing output is replaced
    cli("append", pdf, other, "-o", out)
    count = dp.page_count(dp.Source.from_file(out))
    cli("append", pdf, other, "--in-place")
    # digest() drops the trailer /ID: qpdf seeds it with the time in seconds
    assert (
        digest(pdf.read_bytes()) == digest(out.read_bytes())
        and other.read_bytes() == files["other.pdf"]
    )
    cli("remove-page", tmp_path / "link.pdf", "--pages", "1", "--in-place")
    assert (tmp_path / "link.pdf").is_symlink() and dp.page_count(
        dp.Source.from_file(pdf)
    ) == count - 1
    cli(
        "remove-page", pdf, "--pages", "9", "--in-place", check=20
    )  # a failed edit leaves the input
    # -- ends the options, for a source named like one
    shutil.copy(HERE / "rotated.pdf", tmp_path / "-x.pdf")
    run = subprocess.run(
        [str(CLI), "append", "in.pdf", "-o", "dash.pdf", "--", "-x.pdf"],
        cwd=tmp_path,
        timeout=120,
    )
    assert (
        run.returncode == 0
        and dp.page_count(dp.Source.from_file(tmp_path / "dash.pdf")) == count + 2
    )
    assert dp.page_count(dp.Source.from_file(pdf)) == count - 1 and no_temporary_files(
        tmp_path
    )


def test_edit_help() -> None:
    usage = cli("--help").stdout.decode()
    for command in ("append", "remove-page", "remove-encryption"):
        assert command in usage
        assert cli(command, "--help").stdout
