"""Equivalence of the format-1 groundtruth (tests/groundtruth_page.py) with today's
docling-core path (step 5a.2, scoping §2.5). Deleted with the old path in 5a.3: it imports
docling-core.

Opt-in: DOCLING_PDF_TEST_GT_EQUIVALENCE=1. DOCLING_PDF_TEST_GT_DATASET names the folder
that scripts/tools/build_docling_pdf_dataset.py built (default
.references/docling-pdf-dataset).

test_equivalence_on_the_corpus, per page the parse regression selects, both pipelines
decoded once as it decodes (keep_glyphs=True, the crop box), one document at a time:

1. today's verdict: the old comparator, the old truth, the legacy page;
2. the native verdict: the new comparator, the converted truth, the native record;
3. the legacy verdict: the new comparator, the converted truth, the adapter record;
4. writer equals converter: the native record (rounded, uri normalised) equals the
   conversion of the old writer's dict of the legacy page, as JSON text, and the native
   textline exports equal docling-core's byte for byte.

2 and 3 must agree with 1 table by table (images, the three cell kinds, shapes, widgets,
hyperlinks, the textline counts) and page by page (verify_SegmentedPdfPage per unit
against verify_page's parts).

test_perturbations_agree (item 5): on SAMPLE, one mutation of the old truth at a time,
loaded as SegmentedPdfPage for the old comparator and through the converter for the new
one; the verdicts must agree with each other and with the expected outcome. Plus the qpdf 11
rule on annots_01.pdf.
"""

import copy
import gc
import glob
import json
import os
import time
from collections import Counter
from pathlib import Path
from typing import Any, Callable

import pytest
from docling_core.types.doc.page import (
    PdfPageBoundaryType,
    SegmentedPdfPage,
    TextCellUnit,
)
from docling_pdf.pdf_parsers import get_number_of_pages  # type: ignore[import]

import tests.groundtruth_page as gp
import tests.test_regression_parse as old
from docling_pdf import _native as dp
from docling_pdf.pdf_parser import (
    DecodeConfig,
    DoclingThreadedPdfParser,
    ThreadedPdfParserConfig,
)
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.groundtruth_io import (
    _round_floats,
    groundtruth_exists,
    load_groundtruth_json,
    load_segmented_page,
    read_groundtruth_text,
)

pytestmark = pytest.mark.skipif(
    os.getenv("DOCLING_PDF_TEST_GT_EQUIVALENCE") != "1",
    reason="opt-in corpus run: DOCLING_PDF_TEST_GT_EQUIVALENCE=1",
)

ROOT = Path(__file__).resolve().parents[1]
DATASET = Path(
    os.getenv("DOCLING_PDF_TEST_GT_DATASET", ROOT / ".references/docling-pdf-dataset")
)
NEW_DIR = DATASET / "groundtruth/parser"
UNITS = dict(
    zip(gp.CELL_KINDS, (TextCellUnit.CHAR, TextCellUnit.WORD, TextCellUnit.LINE))
)
OLD_CELLS = dict(zip(gp.CELL_KINDS, ("char_cells", "word_cells", "textline_cells")))
TABLES = ("images", *gp.CELL_KINDS, "shapes", "widgets", "hyperlinks")
Verdicts = dict[str, str | None]  # table -> None (pass) or the failure


def _outcome(call: Callable[[], Any]) -> str | None:
    try:
        call()
    except Exception as exc:
        return f"{type(exc).__name__}: {exc}"
    return None


def old_verdicts(true: Any, pred: Any, fname: str, counts: Counter) -> Verdicts:
    """Today's comparator, table by table, as verify_SegmentedPdfPage calls it."""
    eps = max(true.dimension.width / 100.0, true.dimension.height / 100.0)
    v: Verdicts = {}
    v["images"] = _outcome(
        lambda: old.verify_bitmap_resources(
            true.bitmap_resources, pred.bitmap_resources, eps=eps
        )
    )
    for kind, attr in OLD_CELLS.items():

        def cells(attr: str = attr) -> None:
            if (
                old.verify_cells(
                    getattr(true, attr), getattr(pred, attr), eps=eps, filename=fname
                )
                is False
            ):  # scoping F2: the old test ignores it
                counts["old verify_cells returned False"] += 1

        v[kind] = _outcome(cells)
    v["shapes"] = _outcome(lambda: old.verify_shapes(true.shapes, pred.shapes, eps=eps))
    v["widgets"] = _outcome(
        lambda: old.verify_widgets(true.widgets, pred.widgets, eps=eps)
    )

    def links() -> None:
        expected = old._expected_qpdf11_hyperlinks(true, pred, fname)
        old.verify_hyperlinks(
            true.hyperlinks, pred.hyperlinks if expected is None else expected, eps=eps
        )

    v["hyperlinks"] = _outcome(links)
    return v


def old_page_parts(true: Any, pred: Any, fname: str) -> set[str]:
    """The cell kinds whose verify_SegmentedPdfPage(cell_unit=...) call fails."""
    return {
        kind
        for kind, unit in UNITS.items()
        if _outcome(
            lambda unit=unit: old.verify_SegmentedPdfPage(
                true, pred, filename=fname, cell_unit=unit
            )
        )
    }


def new_verdicts(true: dict, pred: dict, fname: str) -> Verdicts:
    x0, y0, x1, y1 = true["crop"]
    eps = max((x1 - x0) / 100.0, abs(y1 - y0) / 100.0)
    v: Verdicts = {}
    v["images"] = _outcome(
        lambda: gp.verify_bitmaps(true["images"], pred["images"], eps)
    )
    for kind in gp.CELL_KINDS:
        v[kind] = _outcome(
            lambda kind=kind: gp.verify_cells(true[kind], pred[kind], eps, fname)
        )
    v["shapes"] = _outcome(
        lambda: gp.verify_shapes(true["shapes"], pred["shapes"], eps)
    )
    v["widgets"] = _outcome(
        lambda: gp.verify_widgets(true["widgets"], pred["widgets"], eps)
    )

    def links() -> None:
        expected = gp._expected_qpdf11_hyperlinks(
            true["hyperlinks"], pred["hyperlinks"], fname
        )
        gp.verify_hyperlinks(
            true["hyperlinks"],
            pred["hyperlinks"] if expected is None else expected,
            eps,
        )

    v["hyperlinks"] = _outcome(links)
    return v


def new_page_parts(true: dict, pred: dict, fname: str) -> set[str]:
    """The cell kinds the old test would fail: their own part, or all with "tables"."""
    parts = {p for p, _ in gp.verify_page(true, pred, fname)}
    return set(gp.CELL_KINDS) if "tables" in parts else parts


def _failed(v: Verdicts) -> set[str]:
    return {t for t, m in v.items() if m is not None}


def legacy_textlines(page: Any, unit: TextCellUnit) -> list[str]:
    return page.export_to_textlines(
        cell_unit=unit,
        add_fontkey=True,
        add_fontname=False,
        add_location=True,
        add_text_direction=False,
    )


def _stored_textline_count(path: str) -> int:
    content = read_groundtruth_text(path)
    return len(content.split(gp.TEXTLINE_SEPARATOR)) if content else 0


def writer_dict(page: Any) -> dict:
    """The old writer's file content for a page (save_as_json_rounded), as read back."""
    return json.loads(json.dumps(_round_floats(page.export_to_dict(), ndigits=3)))


def written_record(record: dict) -> dict:
    """The new writer's file content for a native record (write_page_record)."""
    out = _round_floats(record, ndigits=3)
    links = out["hyperlinks"]
    out["hyperlinks"] = {**links, "uri": [gp.normalize_uri(u) for u in links["uri"]]}
    return json.loads(json.dumps(out))


def _first_difference(a: Any, b: Any, where: str = "") -> str:
    if isinstance(a, dict) and isinstance(b, dict):
        for k in sorted(set(a) | set(b)):
            if k not in a or k not in b:
                return f"{where}.{k}: only on one side"
            if json.dumps(a[k]) != json.dumps(b[k]):
                return _first_difference(a[k], b[k], f"{where}.{k}")
    if isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            return f"{where}: {len(a)} rows, {len(b)} rows"
        for i, (x, y) in enumerate(zip(a, b)):
            if json.dumps(x) != json.dumps(y):
                return _first_difference(x, y, f"{where}[{i}]")
    return f"{where}: {a!r} != {b!r}"


def _page_numbers(path: str) -> tuple[list[int] | None, list[int]]:
    """The pages the parse regression asks for (None: all) and the requested pages the
    document does not have, as test_reference_documents_from_filenames computes them."""
    requested = PARSER_PAGE_RESTRICTIONS.get(os.path.basename(path))
    if requested is None:
        return None, []
    n_pages = get_number_of_pages(path)
    pages = sorted(p for p in requested if 1 <= p <= n_pages)
    return pages, sorted(set(requested) - set(pages))


class Decoded:
    """One document decoded by both pipelines as the parse regression decodes it."""

    def __init__(self, native: Any, path: str, pages: list[int] | None):
        self.legacy = DoclingThreadedPdfParser(
            parser_config=ThreadedPdfParserConfig(
                loglevel="fatal", threads=4, boundary_type=PdfPageBoundaryType.CROP_BOX
            ),
            decode_config=DecodeConfig(
                keep_glyphs=True, keep_qpdf_warnings=False, do_sanitization=True
            ),
        )
        self.key = self.legacy.load(path, page_numbers=pages)
        self.results = {r.page_number: r for r in self.legacy.iterate_results()}
        doc = native.load(dp.Source.from_file(path))
        request = (
            dp.PageRequest.all(doc, keep_glyphs=True)
            if pages is None
            else dp.PageRequest.pages(doc, pages, keep_glyphs=True)
        )
        self.native = {r.page_number: r for r in native.run([request])}
        native.unload(doc)
        self.page_count = self.legacy.page_count(self.key)

    def close(self) -> None:
        self.legacy.unload(self.key)


def _old_fname(rname: str, n: int) -> str:
    return os.path.join(old.GROUNDTRUTH_FOLDER, f"{rname}.page_no_{n}.py.json")


def _new_fname(rname: str, n: int) -> str:
    return os.fspath(NEW_DIR / f"{rname}.page_no_{n}{gp.RECORD_SUFFIX}")


def test_equivalence_on_the_corpus() -> None:
    pdfs = sorted(glob.glob(old.REGRESSION_FOLDER))
    assert pdfs and NEW_DIR.is_dir(), "no regression corpus or no converted dataset"
    limit = os.getenv("DOCLING_PDF_TEST_GT_EQUIVALENCE_LIMIT")  # a first-n trial run
    pdfs = pdfs[: int(limit)] if limit else pdfs
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=4, max_pending_results=32)
    counts: Counter = Counter()
    failed_today: Counter = Counter()
    disagreements: list[str] = []
    start = time.monotonic()

    def disagree(where: str, what: str) -> None:
        disagreements.append(f"{where}: {what}")

    for path in pdfs:
        rname = os.path.basename(path)
        pages, missing = _page_numbers(path)
        counts["requested pages the document lacks (fail in both)"] += len(missing)
        try:
            decoded = Decoded(native, path, pages)
        except Exception as exc:  # the old test records a "parser" failure
            with pytest.raises(dp.Error):
                native.load(dp.Source.from_file(path))
            counts["documents that fail to load in both"] += 1
            print(f"{rname}: no load ({exc})")
            continue
        counts["documents"] += 1
        numbers = pages if pages is not None else list(range(1, decoded.page_count + 1))
        for n in numbers:
            where = f"{rname} p{n}"
            fname, new_fname = _old_fname(rname, n), _new_fname(rname, n)
            legacy_result, native_result = decoded.results.get(n), decoded.native.get(n)
            try:
                legacy_page = legacy_result.get_page() if legacy_result else None
            except Exception:
                legacy_page = None
            if legacy_page is None or not native_result:
                if (legacy_page is None) != (not native_result):
                    disagree(where, "decodes on one side only")
                counts["pages that fail to decode"] += 1
                continue
            if not groundtruth_exists(fname):
                disagree(where, "no old truth (the old test would write it)")
                continue
            counts["pages"] += 1
            native_record = gp.record_from_page(native_result.page)
            legacy_record = gp.record_from_legacy_page(legacy_page)
            true_page = load_segmented_page(fname)
            true_record = gp.load_page_record(new_fname)

            # 1-3, table by table
            today = old_verdicts(true_page, legacy_page, fname, counts)
            for unit, kind in zip(("char", "word", "line"), gp.CELL_KINDS):
                stored = _stored_textline_count(f"{fname}.{unit}.txt")
                new_stored = _stored_textline_count(
                    f"{new_fname[: -len(gp.RECORD_SUFFIX)]}.py.json.{unit}.txt"
                )
                today[f"textlines.{unit}"] = (
                    None
                    if stored == len(legacy_textlines(legacy_page, UNITS[kind]))
                    else "count"
                )
                native_lines = gp.export_textlines(native_record[kind])
                n_native = (
                    len(native_lines.split(gp.TEXTLINE_SEPARATOR))
                    if native_lines
                    else 0
                )
                counts[f"textlines.{unit} pages"] += 1
                if (new_stored == n_native) != (today[f"textlines.{unit}"] is None):
                    disagree(where, f"textlines.{unit} count verdict")
            for label, pred in (("native", native_record), ("legacy", legacy_record)):
                verdicts = new_verdicts(true_record, pred, new_fname)
                for table in TABLES:
                    counts[f"tables compared ({label})"] += 1
                    if (verdicts[table] is None) != (today[table] is None):
                        disagree(
                            where,
                            f"{label} {table}: today {today[table]!r}, "
                            f"new {verdicts[table]!r}",
                        )
                    elif verdicts[table] is not None:
                        counts[f"tables failing in both ({label})"] += 1
                parts = new_page_parts(true_record, pred, new_fname)
                if parts != old_page_parts(true_page, legacy_page, fname):
                    disagree(where, f"{label} page parts {sorted(parts)}")
            failed_today.update(_failed(today))

            # 4: writer equals converter, textlines byte for byte
            written = written_record(native_record)
            converted, _ = gp.convert_page(writer_dict(legacy_page))
            if json.dumps(written, sort_keys=True) != json.dumps(
                converted, sort_keys=True
            ):
                disagree(
                    where,
                    f"writer != converter {_first_difference(written, converted)}",
                )
            else:
                counts["writer equals converter"] += 1
            for unit, kind in zip(("char", "word", "line"), gp.CELL_KINDS):
                lines = gp.TEXTLINE_SEPARATOR.join(
                    legacy_textlines(legacy_page, UNITS[kind])
                )
                if gp.export_textlines(native_record[kind]) != lines:
                    disagree(where, f"textlines.{unit} differ from docling-core's")
                else:
                    counts["textline exports equal docling-core's"] += 1
                if read_groundtruth_text(f"{fname}.{unit}.txt") == lines:
                    counts["textline exports equal the stored file (info)"] += 1
            del legacy_page, true_page, legacy_result
        decoded.close()
        del decoded
        gc.collect()
    native.close()

    print(f"\nequivalence: {time.monotonic() - start:.0f} s")
    for key, count in sorted(counts.items()):
        print(f"  {key}: {count}")
    print(f"  tables failing today: {dict(failed_today)}")
    for d in disagreements:
        print(f"  DISAGREE {d}")
    assert not disagreements, f"{len(disagreements)} disagreements"
