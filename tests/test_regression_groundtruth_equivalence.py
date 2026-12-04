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
from functools import partial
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
            partial(
                old.verify_SegmentedPdfPage, true, pred, filename=fname, cell_unit=unit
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
        v[kind] = _outcome(partial(gp.verify_cells, true[kind], pred[kind], eps, fname))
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


# --- item 5: perturbations on a sample ----------------------------------------------

# 19 pages over 19 documents that together reach every table and field mutated below:
# widgets with text, flags and widget cells, links with and without a uri, dashed
# shapes, images, a /MediaBox repair; annots_01.pdf also carries the qpdf 11 case.
SAMPLE = [
    ("acroform_sample.pdf", 1),  # 4 widgets, 1 uri
    ("form_fields.pdf", 3),  # 122 widgets, widget cells, 326 shapes
    ("fillable_form.pdf", 1),  # 59 widgets, 1 image
    ("PLAW-117publ169.pdf", 1),  # 1 widget
    ("5626934442963300514-10.pdf", 11),  # 2 widgets, 1 uri
    ("1111108925592240862_007.pdf", 5),  # 1 uri, 1 image
    ("1477615772991119461-1.pdf", 1),  # 1 uri, 4 images
    ("IterMethBook_2ndEd.pdf", 1),  # 2304 shapes, 10 dashed
    ("1105900747325640799_001.pdf", 1),  # images only
    ("annots_01.pdf", 1),  # 2804 chars, the qpdf 11 document
    ("10040284511886890357_002.pdf", 1),  # 3186 chars, 1 widget
    ("dln_23cb379bc6159a37e5488b65bb08ad295ce3ff21d9ddf682064330594ad59db3.pdf", 1),
    ("dln_50e877ffe930ec0bdd5ddbad2fd9caf41d00d308a0a7aa3aed2a59edbff3c64d.pdf", 1),
    ("9190696f-d8d5-475b-9d82-70be2ea555af-2.pdf", 1),  # 18 images, 1 char
    ("broken_media_box_v01.pdf", 1),
    ("11033738705194660817-2.pdf", 5),
    ("elsevier-00.pdf", 4),
    ("ead2c552b489aac1_0004.pdf", 1),  # 2644 images
    ("2203.01017v2.pdf", 3),  # 12 links without a uri
]
OLD_TABLES = {
    "images": "bitmap_resources",
    **OLD_CELLS,
    "shapes": "shapes",
    "widgets": "widgets",
    "hyperlinks": "hyperlinks",
}
Mutate = Callable[[list, float], None]


def _drop(row: int) -> Mutate:
    def mutate(rows: list, eps: float) -> None:
        del rows[row]
        for i, r in enumerate(rows):  # index is the position (L140): keep it so
            r["index"] = i

    return mutate


def _move(row: int, keys: tuple[str, ...], factor: float) -> Mutate:
    def mutate(rows: list, eps: float) -> None:
        # an axis box edge moves both its corners (the converter checks the rectangle)
        for k in keys:
            rows[row]["rect"][k] += factor * eps

    return mutate


def _set(row: int, key: str, value: Callable[[Any], Any]) -> Mutate:
    def mutate(rows: list, eps: float) -> None:
        rows[row][key] = value(rows[row].get(key))
        if key == "text":  # orig is always text (L140)
            rows[row]["orig"] = rows[row]["text"]

    return mutate


def _scalar(row: int, key: str, factor: float) -> Mutate:
    def mutate(rows: list, eps: float) -> None:
        rows[row][key] += factor * eps

    return mutate


def _point(row: int, factor: float) -> Mutate:
    def mutate(rows: list, eps: float) -> None:
        rows[row]["points"][-1][0] += factor * eps

    return mutate


def _mutations(table: str, row: int) -> dict[str, tuple[Mutate, bool]]:
    """name -> (mutation of the old rows, whether the table must fail)."""
    ms: dict[str, tuple[Mutate, bool]] = {"drop a row": (_drop(row), True)}
    if table in gp.CELL_KINDS:
        ms |= {
            "r_x0 +0.99 eps": (_move(row, ("r_x0",), 0.99), False),
            "r_x0 +1.01 eps": (_move(row, ("r_x0",), 1.01), True),
            "r_y2 -1.01 eps": (_move(row, ("r_y2",), -1.01), True),
            "text changed": (_set(row, "text", lambda t: t + "x"), True),
            "whitespace only": (
                _set(row, "text", lambda t: " \t" + t.replace(" ", " \n ") + "  "),
                False,
            ),
            "font_key": (_set(row, "font_key", lambda v: v + "x"), True),
            "font_name": (_set(row, "font_name", lambda v: v + "x"), True),
            "widget": (_set(row, "widget", lambda v: not v), True),
        }
    elif table == "shapes":
        ms |= {
            "point x +0.99 eps": (_point(row, 0.99), False),
            "point x +1.01 eps": (_point(row, 1.01), True),
            "line_cap": (_set(row, "line_cap", lambda v: (v + 1) % 3), True),
            "line_join": (_set(row, "line_join", lambda v: (v + 1) % 3), True),
            "has_graphics_state": (
                _set(row, "has_graphics_state", lambda v: not v),
                True,
            ),
            "a dash added": (_set(row, "dash_array", lambda v: [*v, 1.0]), True),
            "rgb_filling g": (
                _set(row, "rgb_filling", lambda v: {**v, "g": (v["g"] + 1) % 256}),
                True,
            ),
            "rgb_stroking r": (
                _set(row, "rgb_stroking", lambda v: {**v, "r": (v["r"] + 1) % 256}),
                True,
            ),
        }
        for key in ("line_width", "miter_limit", "dash_phase", "flatness"):
            for factor, fails in ((0.99, False), (1.01, True)):
                ms[f"{key} +{factor} eps"] = (_scalar(row, key, factor), fails)
    else:  # images, widgets, hyperlinks: the axis box x0 (r_x0 = r_x3), y1 (r_y2 = r_y3)
        ms |= {
            "x0 +0.99 eps": (_move(row, ("r_x0", "r_x3"), 0.99), False),
            "x0 +1.01 eps": (_move(row, ("r_x0", "r_x3"), 1.01), True),
            "y1 -1.01 eps": (_move(row, ("r_y2", "r_y3"), -1.01), True),
        }
        if table == "widgets":
            for key in ("text", "description", "field_name", "appearance_state"):
                ms[f"widget_{key}"] = (
                    _set(row, f"widget_{key}", lambda v: (v or "") + "x"),
                    True,
                )
            ms["widget_field_flags"] = (
                _set(row, "widget_field_flags", lambda v: v + 1),
                True,
            )
        if table == "hyperlinks":
            ms["uri changed"] = (
                _set(row, "uri", lambda v: "https://example.org/changed"),
                True,
            )
    return ms


def _failing(
    old_dict: dict, legacy_page: Any, native_record: dict, rname: str, n: int
) -> tuple[set[str], set[str], set[str]]:
    """The failing tables for (today, native, legacy) with old_dict as the truth."""
    fname, new_fname = _old_fname(rname, n), _new_fname(rname, n)
    true_page = SegmentedPdfPage.model_validate_json(json.dumps(old_dict))
    true_record, _ = gp.convert_page(old_dict)
    return (
        _failed(old_verdicts(true_page, legacy_page, fname, Counter())),
        _failed(new_verdicts(true_record, native_record, new_fname)),
        _failed(
            new_verdicts(
                true_record, gp.record_from_legacy_page(legacy_page), new_fname
            )
        ),
    )


def _with_link(legacy_page: Any, native_record: dict, uri: str) -> tuple[Any, dict]:
    """Both predictions with one more link, as qpdf 11 decodes annots_01.pdf (L38)."""
    from docling_core.types.doc.page import PdfHyperlink

    page = legacy_page.model_copy(deep=True)
    rect = dict(
        r_x0=10.0, r_y0=10.0, r_x1=90.0, r_y1=10.0, r_x2=90.0, r_y2=20.0,
        r_x3=10.0, r_y3=20.0, coord_origin="BOTTOMLEFT",
    )  # fmt: skip
    page.hyperlinks.append(
        PdfHyperlink.model_validate(
            {"index": len(page.hyperlinks), "rect": rect, "uri": uri}
        )
    )
    record = copy.deepcopy(native_record)
    for f, v in zip([*gp.BOX, "uri"], (10.0, 10.0, 90.0, 20.0, uri)):
        record["hyperlinks"][f].append(v)
    return page, record


def test_perturbations_agree(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=4)
    matrix: dict[str, Counter] = {}
    disagreements: list[str] = []

    def check(key: str, where: str, got: tuple, expected: set[str]) -> None:
        tally = matrix.setdefault(key, Counter())
        tally["pages"] += 1
        if got[0] == got[1] == got[2] == expected:
            tally["agree"] += 1
        else:
            disagreements.append(
                f"{where} {key}: today {sorted(got[0])}, native {sorted(got[1])}, "
                f"legacy {sorted(got[2])}, expected {sorted(expected)}"
            )

    for rname, n in SAMPLE:
        decoded = Decoded(
            native, os.path.join(os.path.dirname(old.REGRESSION_FOLDER), rname), [n]
        )
        legacy_page = decoded.results[n].get_page()
        native_record = gp.record_from_page(decoded.native[n].page)
        decoded.close()
        base = load_groundtruth_json(_old_fname(rname, n))
        crop = base["dimension"]["crop_bbox"]
        eps = max((crop["r"] - crop["l"]) / 100.0, abs(crop["t"] - crop["b"]) / 100.0)
        where = f"{rname} p{n}"
        check(
            "unchanged",
            where,
            _failing(base, legacy_page, native_record, rname, n),
            set(),
        )
        for table, old_key in OLD_TABLES.items():
            if not base[old_key]:
                continue
            for name, (mutate, fails) in _mutations(
                table, len(base[old_key]) // 2
            ).items():
                mutated = {**base, old_key: copy.deepcopy(base[old_key])}
                mutate(mutated[old_key], eps)
                got = _failing(mutated, legacy_page, native_record, rname, n)
                check(f"{table}: {name}", where, got, {table} if fails else set())

        if rname == "annots_01.pdf":  # the qpdf 11 rule (scoping §2.5 item 5)
            right, wrong = "https://riverpublishers.com", "https://example.org"
            for env, uri, fails in (
                ("11", right, False),
                ("11", wrong, True),
                ("11", None, True),
                (None, right, True),
            ):
                if env:
                    monkeypatch.setenv("DOCLING_PDF_TEST_SYSTEM_QPDF", env)
                else:
                    monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)
                page, record = (
                    _with_link(legacy_page, native_record, uri)
                    if uri
                    else (legacy_page, native_record)
                )
                got = _failing(base, page, record, rname, n)
                check(
                    f"qpdf11: env {env}, extra link {uri}",
                    where,
                    got,
                    {"hyperlinks"} if fails else set(),
                )
            monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)
        del legacy_page, decoded
        gc.collect()
    native.close()

    for key, tally in matrix.items():
        print(f"  {key}: {tally['agree']}/{tally['pages']} pages agree")
    for d in disagreements:
        print(f"  DISAGREE {d}")
    assert not disagreements, f"{len(disagreements)} disagreements"
