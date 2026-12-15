"""O8 boundary benchmark (step 3c.3, scoping §6, L46): columns against per-row access.

A design measurement through docling_pdf._native only: no threshold, no comparison with
the 3a.1 Python replay. Best of 5 per case; ns per cell (or per subpath for F).

    python bench.py [--real PDF PAGE]

Run from anywhere with docling_pdf._native importable (an installed wheel, or PYTHONPATH);
the synthetic pages are built with tests/pdf_builder.py from this checkout. Run it once on
the linked and once on the split build for case G.
"""

import argparse
import random
import sys
import time
from pathlib import Path

import numpy as np

sys.path.append(str(Path(__file__).resolve().parents[5]))  # the checkout, for tests/ (last: an installed docling_pdf wins)
from tests.pdf_builder import build_pdf, content_stream  # noqa: E402

from docling_pdf import _native as dp  # noqa: E402

FIELDS = ["r_x0", "r_y0", "r_x1", "r_y1", "r_x2", "r_y2", "r_x3", "r_y3"]
FONT = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"


def page_pdf(content: str, resources: str = "/Font << /F1 5 0 R >>") -> bytes:
    return build_pdf(
        [
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
            f"/Resources << {resources} >> /Contents 4 0 R >>",
            content_stream(content),
            FONT,
        ]
    )


def dense_text() -> bytes:
    """80 lines of 50 five-letter words: 4,000 words, 20,000 letters (D §3.6's scale)."""
    rnd = random.Random(3)
    lines = [
        " ".join("".join(rnd.choice("abcdefghijklmnopqrstuvwxyz") for _ in range(5)) for _ in range(50))
        for _ in range(80)
    ]
    body = " T* ".join(f"({line}) Tj" for line in lines)
    return page_pdf(f"BT /F1 4 Tf 9 TL 6 780 Td {body} ET")


def dense_shapes() -> bytes:
    """2,000 rectangles and 2,000 two-segment paths: 4,000 subpaths, no text."""
    ops = [f"{(i % 50) * 12} {(i // 50) * 9} 10 7 re" for i in range(2000)]
    ops += [f"{(i % 50) * 12} {(i // 50) * 9 + 400} m {(i % 50) * 12 + 5} {(i // 50) * 9 + 404} l "
            f"{(i % 50) * 12 + 10} {(i // 50) * 9 + 400} l" for i in range(2000)]
    return page_pdf(" ".join(ops) + " S", resources="")


def first_page(source: dp.Source, page: int = 1) -> tuple[dp.Parser, dp.Page]:
    parser = dp.Parser(threads=1, max_pending_results=4, renderable=False)
    parser.load(source)
    for result in parser.run():
        if result.page_number == page:
            return parser, result.page
    raise SystemExit(f"no page {page}")


def best(fn, reps: int = 5) -> float:
    times = []
    for _ in range(reps):
        start = time.perf_counter()
        fn()
        times.append(time.perf_counter() - start)
    return min(times)


def line(label: str, seconds: float, n: int, unit: str = "cell") -> None:
    print(f"  {label:58s} {seconds * 1e3:9.3f} ms {seconds / n * 1e9:9.1f} ns/{unit}")


def cells_cases(page: dp.Page, kind: dp.CellKind, name: str) -> None:
    n = len(page.cells(kind))
    print(f" {name}: {n} cells")
    line("0 table handle: page.cells(kind)", best(lambda: page.cells(kind)), n)

    def a_columns():
        t = page.cells(kind)
        c = [np.asarray(getattr(t, f)) for f in FIELDS]
        return float((c[0] + c[1] + c[4] + c[5]).sum())

    def b_rows():
        s = 0.0
        for c in page.cells(kind):
            s += c.r_x0 + c.r_y0 + c.r_x2 + c.r_y2
            _ = c.text
        return s

    line("A columns: 8 x np.asarray, sum of 4", best(a_columns), n)
    line("B row views: 4 coords + text per cell", best(b_rows), n)
    line("C row-view creation: list(cells)", best(lambda: list(page.cells(kind))), n)

    t = page.cells(kind)
    strided = [np.asarray(getattr(t, f)) for f in ("r_x0", "r_y0", "r_x2", "r_y2")]
    contiguous = [np.ascontiguousarray(a) for a in strided]
    print(f"   stride {strided[0].strides[0]} B; contiguous copy {contiguous[0].strides[0]} B")
    line("D strided: sum of 4 columns", best(lambda: (strided[0] + strided[1] + strided[2] + strided[3]).sum()), n)
    line("D contiguous: same op on copies", best(lambda: (contiguous[0] + contiguous[1] + contiguous[2] + contiguous[3]).sum()), n)
    line("D copy cost: 4 x np.ascontiguousarray", best(lambda: [np.ascontiguousarray(a) for a in strided]), n)
    line("E text(): list[str]", best(lambda: page.cells(kind).text()), n)
    line("E row-view .text per cell", best(lambda: [c.text for c in page.cells(kind)]), n)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--real", nargs=2, metavar=("PDF", "PAGE"), help="one real page, as context")
    args = ap.parse_args()
    dp.set_log_level(dp.LogLevel.fatal)
    print(f"module {dp.__file__}\npython {sys.version.split()[0]}, numpy {np.__version__}")

    text_pdf = dense_text()
    parser, page = first_page(dp.Source.from_bytes(text_pdf))
    decode = best(lambda: first_page(dp.Source.from_bytes(text_pdf)))
    print(f"synthetic dense text page: parse (load + run + page, 1 thread) {decode * 1e3:.2f} ms")
    cells_cases(page, dp.CellKind.char_cells, "char cells")
    cells_cases(page, dp.CellKind.word_cells, "word cells")

    shape_pdf = dense_shapes()
    sparser, spage = first_page(dp.Source.from_bytes(shape_pdf))
    n = len(spage.shapes())
    print(f"synthetic shape page: {n} subpaths")
    line("F x() and y(): one view per subpath", best(lambda: (spage.shapes().x(), spage.shapes().y())), n, "subpath")
    line("F x(), y() + np.concatenate each", best(lambda: [np.concatenate(v) for v in (spage.shapes().x(), spage.shapes().y())]), n, "subpath")

    if args.real:
        path, number = args.real[0], int(args.real[1])
        rparser, rpage = first_page(dp.Source.from_file(path), number)
        decode = best(lambda: first_page(dp.Source.from_file(path), number), 3)
        print(f"real page (context) {Path(path).name} p{number}: parse {decode * 1e3:.2f} ms")
        cells_cases(rpage, dp.CellKind.char_cells, "char cells")
        cells_cases(rpage, dp.CellKind.word_cells, "word cells")


if __name__ == "__main__":
    main()
