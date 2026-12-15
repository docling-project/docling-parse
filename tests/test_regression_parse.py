#!/usr/bin/env python
import glob
import os
from typing import List, Union

import pytest

import docling_pdf
import tests.groundtruth_page as gp
import tests.pdf_builder as builder
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.data_utils import DATASET_REGRESSION_DIR, PARSER_GROUNDTRUTH_DIR
from tests.groundtruth_io import (
    groundtruth_exists,
    must_write_reference,
    read_groundtruth_text,
    write_groundtruth_text,
)
from tests.outline_fixtures import (
    build_destination_kinds,
    build_destination_references,
    build_malformed_outline,
    build_rotated_pages,
)

GROUNDTRUTH_FOLDER = os.fspath(PARSER_GROUNDTRUTH_DIR)
REGRESSION_FOLDER = os.fspath(DATASET_REGRESSION_DIR / "*.pdf")

# the textline export of each cell kind, as the file names spell it
TEXTLINE_UNITS = dict(zip(gp.CELL_KINDS, ("char", "word", "line")))


def page_failures(true: dict, pred: dict, filename: str) -> list[tuple[str, str]]:
    """verify_page's failures as (cell unit, message) rows of the results tables: a
    "tables" failure (bitmaps, shapes, widgets, links) under every unit, as the old
    comparator reported it (it compared those tables once per unit)."""
    rows = []
    for part, msg in gp.verify_page(true, pred, filename):
        units = TEXTLINE_UNITS.values() if part == "tables" else [TEXTLINE_UNITS[part]]
        rows += [(unit, msg) for unit in units]
    return rows


def test_reference_documents_from_filenames(update_groundtruth: bool):

    pdf_docs = sorted(glob.glob(REGRESSION_FOLDER))

    assert len(pdf_docs) > 0, "len(pdf_docs)==0 -> nothing to test"

    # the public parser, decoding as the references were written: keep_glyphs, the crop
    # box (the default boundary); sanitisation on and qpdf warnings off are its defaults
    parser = docling_pdf.Parser(threads=4)

    # Each entry: (doc_name, page_no_str, mode, success, error_msg)
    results: List[tuple] = []

    for pdf_doc_path in pdf_docs:
        rname = os.path.basename(pdf_doc_path)
        print(f"parsing {pdf_doc_path}")

        try:
            doc = parser.load(docling_pdf.Source.from_file(pdf_doc_path))
        except Exception as exc:
            results.append((rname, "N/A", "parser", False, str(exc)))
            continue

        n_pages = parser.page_count(doc)

        # don't do all pages of big pdf's: only the pages verified below are decoded
        requested = PARSER_PAGE_RESTRICTIONS.get(rname)
        if requested is None:
            page_numbers = list(range(1, n_pages + 1))
            request = docling_pdf.PageRequest.all(doc, keep_glyphs=True)
        else:
            page_numbers = sorted(p for p in requested if 1 <= p <= n_pages)
            request = docling_pdf.PageRequest.pages(doc, page_numbers, keep_glyphs=True)
            for page_no in sorted(set(requested) - set(page_numbers)):
                results.append(
                    (
                        rname,
                        str(page_no),
                        "page",
                        False,
                        f"restricted page {page_no} does not exist, "
                        f"the document has {n_pages} page(s)",
                    )
                )

        page_results = {result.page_number: result for result in parser.run([request])}

        for page_no in page_numbers:
            stem = os.path.join(GROUNDTRUTH_FOLDER, f"{rname}.page_no_{page_no}")
            fname = stem + gp.RECORD_SUFFIX

            page_failed = False

            try:
                if page_no not in page_results:
                    raise AssertionError(f"no result for page {page_no}")
                # raises with the error message when the page failed to decode
                record = gp.record_from_page(page_results[page_no].page)
                print(
                    f" -> Page {page_no} has {len(record['line_cells']['text'])} cells."
                )

                if must_write_reference(
                    groundtruth_exists(fname), update_groundtruth, fname
                ):
                    gp.write_page_record(fname, record)
                    for kind, unit in TEXTLINE_UNITS.items():
                        write_groundtruth_text(
                            f"{stem}.py.json.{unit}.txt",
                            gp.export_textlines(record[kind]),
                        )
                else:
                    for kind, unit in TEXTLINE_UNITS.items():
                        _fname = f"{stem}.py.json.{unit}.txt"
                        delta_fname = gp._delta_path(stem + ".py.json", unit)

                        pred_content = gp.export_textlines(record[kind])
                        content = read_groundtruth_text(_fname)
                        sep = gp.TEXTLINE_SEPARATOR
                        len_true_lines = len(content.split(sep) if content else [])
                        # one per cell, as the old export's list: a separator
                        # inside a cell's text must not count as a cell (L153)
                        len_pred_lines = len(record[kind]["text"])

                        try:
                            assert len_true_lines == len_pred_lines, (
                                f"len(true_lines) == len(pred_lines) => {len_true_lines} == {len_pred_lines} in {unit} from {os.path.basename(_fname)} for {os.path.basename(pdf_doc_path)}"
                            )
                        except AssertionError as exc:
                            with open(delta_fname, "w", encoding="utf-8") as fw:
                                fw.write(pred_content)
                            results.append((rname, str(page_no), unit, False, str(exc)))
                            page_failed = True
                        else:
                            if os.path.exists(delta_fname):
                                os.remove(delta_fname)

                    true = gp.load_page_record(fname)
                    for unit, msg in page_failures(true, record, fname):
                        results.append((rname, str(page_no), unit, False, msg))
                        page_failed = True

                if not page_failed:
                    results.append((rname, str(page_no), "all", True, ""))
            except Exception as exc:
                results.append((rname, str(page_no), "page", False, str(exc)))

        parser.unload(doc)

    # --- results table ---
    from tabulate import tabulate

    def _trunc(v, n=128):
        s = str(v)
        return s if len(s) <= n else s[: n - 3] + "..."

    table = [
        (_trunc(doc), page, mode, "PASS" if ok else "FAIL", _trunc(err))
        for doc, page, mode, ok, err in results
    ]
    print(
        "\n"
        + tabulate(
            table,
            headers=["document", "page", "mode", "status", "error"],
            tablefmt="grid",
        )
        + "\n"
    )

    failed = [(doc, page, mode, err) for doc, page, mode, ok, err in results if not ok]
    # the failures are already printed in the table above, so assert on the count:
    # `assert not failed` would repeat every error message in the pytest report
    num_failed = len(failed)
    assert num_failed == 0, f"{num_failed} page(s) failed: " + ", ".join(
        f"{doc}@{page}[{mode}]" for doc, page, mode, _ in failed
    )


def _pypdf_outline(items: list, level: int = 0) -> list[tuple[int, str]]:
    """pypdf's nested outline, flattened depth first to (level, title)."""
    rows = []
    for item in items:
        if isinstance(item, list):
            rows += _pypdf_outline(item, level + 1)
        else:
            rows.append((level, item.title))
    return rows


@pytest.mark.parametrize(
    "name",
    [
        "1019970077588-3.pdf",  # nested outline, Korean titles, no XMP
        "1020000079773-1.pdf",  # outline and an XMP packet
        "10003567098752154021-14.pdf",  # info dictionary only
    ],
)
def test_document_info_matches_pypdf(name: str):
    """The outline, the info dictionary and the XMP packet equal what pypdf
    reads from the same file."""
    import pypdf

    path = DATASET_REGRESSION_DIR / name
    reader = pypdf.PdfReader(path)
    parser = docling_pdf.Parser(threads=1)
    doc = parser.load(docling_pdf.Source.from_file(os.fspath(path)))
    info = parser.document_info(doc)

    assert [(item.level, item.title) for item in info.outline()] == _pypdf_outline(
        reader.outline
    )
    metadata = reader.metadata
    assert metadata, f"{name}: every chosen document has an info dictionary"
    expected_info = {key[1:]: str(value) for key, value in metadata.items()}
    assert {entry.key: entry.value for entry in info.info()} == expected_info
    xmp = reader.xmp_metadata
    expected_xmp = None if xmp is None else xmp.stream.get_data()
    assert (None if info.xmp is None else bytes(info.xmp)) == expected_xmp


def test_fillable_form_widget_field_identity():
    page = builder.parse_results(
        "tests/data/regression/fillable_form.pdf", page_numbers=[1]
    )[1].page
    widgets = {widget.field_name: widget for widget in page.widgets()}

    assert widgets["Invoice date.0"].field_flags == 8388608
    assert widgets["Ult Consignee Type"].field_flags == 131072
    # every reported box is ordered, also the one whose /Rect stores y0 > y1 (L211)
    assert all(w.x0 <= w.x1 and w.y0 <= w.y1 for w in page.widgets())


TOC_PDF = "tests/data/regression/table_of_contents_01.pdf"


def _native_outline(source: Union[str, bytes]) -> List[docling_pdf.OutlineItem]:
    """The document's (non-empty) outline, depth first, from `document_info()`.

    An item's destination is its page (`has_page`, `page`), `kind`, point
    (`has_point`, `x`, `y`) and page size; docling-core's tree held it as
    `destination`, None where the page did not resolve.
    """
    parser = docling_pdf.Parser(threads=1)
    doc = parser.load(builder.as_source(source))
    items = list(parser.document_info(doc).outline())
    assert items, "the document should have an outline"
    return items


def _native_by_title(items: List[docling_pdf.OutlineItem]) -> dict:
    return {item.title: item for item in items}


def _kind(item: docling_pdf.OutlineItem) -> docling_pdf.DestinationKind:
    return docling_pdf.DestinationKind(item.kind)


def _children(items: List[docling_pdf.OutlineItem], title: str) -> List[str]:
    """The titles one level below `title` in the depth-first list."""
    start = next(i for i, item in enumerate(items) if item.title == title)
    level = items[start].level
    children = []
    for item in items[start + 1 :]:
        if item.level <= level:
            break
        if item.level == level + 1:
            children.append(item.title)
    return children


# a flat list: no "<root>" node and no cached tree to compare (L173 D7)
def test_table_of_contents():
    """Test table of contents extraction from PDF documents."""
    items = _native_outline(TOC_PDF)

    # Verify expected top-level entries exist
    top_level_titles = [item.title for item in items if item.level == 0]
    assert len(top_level_titles) > 0, "Root TOC should have at least one child"
    assert "Introduction" in top_level_titles, "TOC should contain 'Introduction'"
    assert "Model Architecture" in top_level_titles, (
        "TOC should contain 'Model Architecture'"
    )
    assert "Conclusion" in top_level_titles, "TOC should contain 'Conclusion'"

    # Verify nested structure exists
    nested_titles = _children(items, "Model Architecture")
    assert len(nested_titles) >= 2, (
        "'Model Architecture' should have at least 2 children"
    )
    assert "Dense Models" in nested_titles, "Should contain 'Dense Models' nested entry"
    assert "Mixture-of-Expert models" in nested_titles, (
        "Should contain 'Mixture-of-Expert models' nested entry"
    )

    levels = {item.title: item.level for item in items}
    assert levels["Introduction"] == 0, "Top-level entries should be at level 0"
    assert levels["Dense Models"] == 1, "Nested entries should be at level 1"


# the outline item has no coord_origin: points are in PDF page space (L173 D7)
def test_table_of_contents_resolves_named_goto_destinations():
    """The outline of table_of_contents_01.pdf reaches its pages via /A /GoTo names."""
    items = _native_outline(TOC_PDF)

    number_of_pages = builder.loaded_page_count(TOC_PDF)
    entries = _native_by_title(items)

    # 'Introduction' is /A << /S /GoTo /D (section.1) >>, resolved through the
    # /Names /Dests name tree to [<page 2> /XYZ 108 490.534 null]
    introduction = entries["Introduction"]
    assert introduction.has_page, "'Introduction' should resolve to a destination"
    assert introduction.page == 2
    assert _kind(introduction) == docling_pdf.DestinationKind.xyz
    assert introduction.has_point
    assert abs(introduction.x - 108.0) < 1e-3
    assert abs(introduction.y - 490.534) < 1e-3
    assert abs(introduction.page_width - 612.0) < 1e-3
    assert abs(introduction.page_height - 792.0) < 1e-3

    assert entries["Model Architecture"].has_page
    assert entries["Model Architecture"].page == 3

    # Every resolved destination lands on a real page, at a position on that page.
    resolved = 0
    for dest in items:
        if not dest.has_page:
            # this fixture is a 4-page excerpt, so later sections target pages that
            # were cut away and are no longer part of the page tree
            continue
        resolved += 1
        assert 1 <= dest.page <= number_of_pages
        assert dest.has_point
        assert 0.0 <= dest.y <= dest.page_height

    assert resolved > 0, "at least some destinations should resolve"


def test_outline_destination_kinds():
    """Every explicit-destination syntax of ISO 32000-1, table 151, is understood."""
    entries = _native_by_title(_native_outline(build_destination_kinds()))
    K = docling_pdf.DestinationKind

    expected_kinds = {
        "XYZ": K.xyz,
        "XYZ null top": K.xyz,
        "XYZ all null": K.xyz,
        "Fit": K.fit,
        "FitH": K.fit_h,
        "FitV": K.fit_v,
        "FitR": K.fit_r,
        "FitB": K.fit_b,
        "FitBH": K.fit_bh,
        "FitBV": K.fit_bv,
        "no kind": K.unknown,
    }
    for title, kind in expected_kinds.items():
        dest = entries[title]
        assert dest.has_page, f"'{title}' should resolve to a destination"
        assert _kind(dest) == kind, f"'{title}' should have kind {kind}"
        assert dest.page == 1, f"'{title}' should target the first page"

    # only the syntaxes that carry a vertical position produce a point
    with_point = {"XYZ", "FitH", "FitR", "FitBH"}
    for title in expected_kinds:
        dest = entries[title]
        assert dest.has_page
        assert dest.has_point == (title in with_point), (
            f"'{title}' should {'' if title in with_point else 'not '}carry a point"
        )

    xyz = entries["XYZ"]
    assert xyz.has_page and xyz.has_point
    assert abs(xyz.x - 108.0) < 1e-3
    assert abs(xyz.y - 702.0) < 1e-3

    # a null coordinate means "retain the current value", so it is not a position
    assert not entries["XYZ null top"].has_point
    assert not entries["XYZ all null"].has_point

    # an item without /Dest and without /A has nowhere to go
    assert not entries["no destination"].has_page


def test_outline_destination_references():
    """Explicit, named and action destinations all reach the same page."""
    entries = _native_by_title(_native_outline(build_destination_references()))

    for title in [
        "explicit",
        "named string",
        "named object",
        "goto action",
        "goto action named",
    ]:
        dest = entries[title]
        assert dest.has_page, f"'{title}' should resolve to a destination"
        assert dest.page == 2, f"'{title}' should target page 2"
        assert dest.has_point
        assert abs(dest.y - 702.0) < 1e-3

    # /GoToR points into another document, so it has no page in this one
    assert not entries["remote action"].has_page, (
        "a remote destination should not resolve to a page of this document"
    )


# no coord_origin to compare: outline points and cells share PDF page space (L173 D7)
def test_outline_destinations_follow_page_rotation():
    """A destination lands on its heading whatever the page's /Rotate angle."""
    entries = _native_by_title(_native_outline(build_rotated_pages()))
    pages = builder.parse_results(build_rotated_pages())

    for page_no, title in enumerate(
        ["Rotate0", "Rotate90", "Rotate180", "Rotate270"], start=1
    ):
        dest = entries[title]
        assert dest.has_page, f"'{title}' should resolve to a destination"
        assert dest.page == page_no
        assert dest.has_point

        page = pages[page_no].page
        cells = [
            c
            for c in page.cells(docling_pdf.CellKind.word_cells)
            if c.text.strip() == title
        ]
        assert len(cells) == 1, f"page {page_no} should hold exactly one '{title}'"

        bbox = builder.cell_box(cells[0])

        # The destination points at the top-left of the heading, so it sits within a
        # line's height of the decoded cell. Without the /Rotate transform it would
        # be most of a page away on three of these four pages.
        eps = 20.0
        assert bbox.l - eps <= dest.x <= bbox.r + eps, (
            f"'{title}' destination x={dest.x} is not near the cell {bbox}"
        )
        assert bbox.b - eps <= dest.y <= bbox.t + eps, (
            f"'{title}' destination y={dest.y} is not near the cell {bbox}"
        )

        # the rotated page is reported upright, so the size follows the rotation.
        # The 90/270 rotation matrix goes through the media box corners, so the
        # dimensions come back with a floating-point residue instead of exactly.
        width, height = (792.0, 612.0) if page_no in (2, 4) else (612.0, 792.0)
        assert abs(dest.page_width - width) < 1e-3
        assert abs(dest.page_height - height) < 1e-3


def test_outline_survives_malformed_entries():
    """Cycles, missing titles and dangling pages degrade instead of throwing."""
    entries = _native_outline(build_malformed_outline())
    assert 0 < len(entries) < 100, "a cyclic outline must not walk forever"

    titles = [entry.title for entry in entries]
    assert "looping next" in titles
    assert "looping child" in titles
    assert "dangling page" in titles
    assert "" in titles, "an item without /Title should keep an empty title"

    by_title = _native_by_title(entries)

    # a /FitH destination on a real page still resolves
    untitled = by_title[""]
    assert untitled.has_page
    assert untitled.page == 2
    assert _kind(untitled) == docling_pdf.DestinationKind.fit_h

    # a destination page that is not in the page tree cannot be numbered
    assert not by_title["dangling page"].has_page


def test_table_of_contents_none_for_pdf_without_toc():
    """Test that TOC is None for PDFs without table of contents."""
    # font_01.pdf is a simple PDF without TOC
    parser = docling_pdf.Parser(threads=1)
    doc = parser.load(docling_pdf.Source.from_file("tests/data/regression/font_01.pdf"))
    info = parser.document_info(doc)
    assert info is not None, "Annotations should not be None even without TOC"
    # docling-core's None outline is an empty table
    assert len(info.outline()) == 0, (
        "table_of_contents should be None for PDF without TOC"
    )
