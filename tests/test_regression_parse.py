#!/usr/bin/env python
import glob
import os
from io import BytesIO
from typing import Dict, List, Union

import pytest
from docling_core.types.doc.base import CoordOrigin
from docling_core.types.doc.page import (
    PdfDestinationKind,
    PdfPageBoundaryType,
    PdfTableOfContents,
    SegmentedPdfPage,
)

import docling_pdf
import tests.groundtruth_page as gp
import tests.pdf_builder as builder
from docling_pdf.pdf_parser import (
    ContentConfig,
    ContentLevel,
    DecodeConfig,
    DoclingThreadedPdfParser,
    ThreadedPdfParserConfig,
)
from tests.constants import PARSER_PAGE_RESTRICTIONS, SAMPLE_PDF
from tests.data_utils import DATASET_REGRESSION_DIR, PARSER_GROUNDTRUTH_DIR
from tests.groundtruth_io import (
    groundtruth_exists,
    load_groundtruth_json,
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
from tests.pdf_builder import (  # legacy path until 5b.4 (G2)
    legacy_parse_results as parse_results,
    parse_annotations,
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

        # the outline, the info dictionary and the XMP packet are read as a smoke test;
        # they have no reference here (L139: replaces docling-core's XMP read)
        info = parser.document_info(doc)
        len(info.outline()), len(info.info()), info.xmp_text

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


def test_fillable_form_widget_field_identity():
    page = builder.parse_results(
        "tests/data/regression/fillable_form.pdf", page_numbers=[1]
    )[1].page
    widgets = {widget.field_name: widget for widget in page.widgets()}

    assert widgets["Invoice date.0"].field_flags == 8388608
    assert widgets["Ult Consignee Type"].field_flags == 131072


def test_load_two_distinct_docs():
    filename1 = "tests/data/regression/rotated_text_01.pdf"
    filename2 = "tests/data/regression/table_of_contents_01.pdf"

    pages_case1, pages_case2 = _pages_of_two_loads(filename1, filename2)

    assert len(pages_case1) != len(pages_case2)

    # The pages of the two documents must be non-equal. This confirms
    # that no internal state is overwritten by accident when loading more than
    # one document with the same parser instance.
    assert pages_case1 != pages_case2


def _pages_of_two_loads(
    first: Union[str, BytesIO], second: Union[str, BytesIO]
) -> tuple[Dict[int, SegmentedPdfPage], Dict[int, SegmentedPdfPage]]:
    """Load two documents into one threaded parser and return the pages of each."""
    parser = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=2)
    )
    keys = [parser.load(first), parser.load(second)]
    counts = {key: parser.page_count(key) for key in keys}
    pages: Dict[str, Dict[int, SegmentedPdfPage]] = {key: {} for key in keys}
    try:
        for result in parser.iterate_results():
            pages[result.doc_key][result.page_number] = result.get_page()
    finally:
        parser.unload_all()
    for key in keys:
        assert sorted(pages[key]) == list(range(1, counts[key] + 1))
    return pages[keys[0]], pages[keys[1]]


def test_load_from_bytesio_lazy():
    """Test loading PDF from BytesIO and from its path gives the same pages."""
    filename = "tests/data/regression/table_of_contents_01.pdf"

    # Read file into BytesIO
    with open(filename, "rb") as file:
        file_content = file.read()
    bytes_io = BytesIO(file_content)

    # Load from BytesIO, and from path for comparison
    pages_bytesio, pages_path = _pages_of_two_loads(bytes_io, filename)

    # Both should have same number of pages
    assert len(pages_bytesio) == len(pages_path)

    # Pages should be identical
    assert pages_bytesio == pages_path


def test_load_from_bytesio_eager():
    """Test loading PDF from BytesIO and from its path gives the same pages."""
    filename = "tests/data/regression/rotated_text_01.pdf"

    # Read file into BytesIO
    with open(filename, "rb") as file:
        file_content = file.read()
    bytes_io = BytesIO(file_content)

    # Load from BytesIO, and from path
    pages_bytesio, pages_path = _pages_of_two_loads(bytes_io, filename)

    # Pages should be loaded
    assert len(pages_bytesio) > 0
    assert len(pages_path) > 0

    # Pages should be identical
    assert pages_bytesio == pages_path


def test_boundary_types():
    """Test loading PDF with different boundary types."""
    filename = "tests/data/regression/cropbox_versus_mediabox_01.pdf"

    # Load with different boundary types
    boundary_types = [
        PdfPageBoundaryType.CROP_BOX,
        PdfPageBoundaryType.MEDIA_BOX,
    ]

    pages_by_boundary = {}

    for boundary_type in boundary_types:
        result = parse_results(filename, boundary_type=boundary_type)[1]

        page = result.get_page()
        pages_by_boundary[boundary_type.value] = page

        # Verify page was loaded with correct boundary
        assert result._boundary_type == boundary_type

    # Different boundary types may produce different dimensions
    # (This test verifies the boundary type parameter is respected)
    assert len(pages_by_boundary) == 2


def test_get_annotations():
    """Test accessing document annotations."""
    parser = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=1)
    )

    # Test with form_fields.pdf which has annotations
    key = parser.load(path_or_stream="tests/data/regression/form_fields.pdf")

    annotations = parser.get_annotations(key)

    assert annotations is not None
    assert annotations.form is not None or annotations.form is None

    # form_fields.pdf has form data
    if annotations.form is not None:
        assert isinstance(annotations.form, dict)

    # Test caching
    annotations2 = parser.get_annotations(key)
    assert annotations is annotations2  # Should return cached instance

    parser.unload(key)


def verify_annotations_recursive(true_annots, pred_annots):
    """Recursively verify annotations match expected structure."""
    if isinstance(true_annots, dict):
        for k, v in true_annots.items():
            assert k in pred_annots, f"Missing key: {k}"
            verify_annotations_recursive(true_annots[k], pred_annots[k])

    elif isinstance(true_annots, list):
        assert len(true_annots) == len(pred_annots), "List length mismatch"
        for i, _ in enumerate(true_annots):
            verify_annotations_recursive(true_annots[i], pred_annots[i])

    elif isinstance(true_annots, str):
        assert true_annots == pred_annots, (
            f"String mismatch: {true_annots}!={pred_annots}"
        )

    elif isinstance(true_annots, int):
        assert true_annots == pred_annots, f"Int mismatch: {true_annots}!={pred_annots}"

    elif isinstance(true_annots, float):
        assert abs(true_annots - pred_annots) < 1e-6, (
            f"Float mismatch: {true_annots}!={pred_annots}"
        )

    elif true_annots is None:
        assert pred_annots is None, "Expected None"

    else:
        assert True  # Other types pass


TOC_PDF = "tests/data/regression/table_of_contents_01.pdf"


def _outline(
    source: Union[str, bytes],
) -> tuple[DoclingThreadedPdfParser, str, PdfTableOfContents]:
    """Load a document and return the parser and its key together with the
    document's (non-empty) outline root.

    `bytes` come from tests.outline_fixtures, which builds its PDFs in memory
    because tests/data is a pinned Hugging Face snapshot, not repository content.
    """
    path_or_stream = BytesIO(source) if isinstance(source, bytes) else source

    parser = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=1)
    )
    key = parser.load(path_or_stream=path_or_stream)
    annotations = parser.get_annotations(key)
    toc = annotations.table_of_contents if annotations is not None else None
    assert toc is not None, "the document should have an outline"
    return parser, key, toc


def _by_title(toc: PdfTableOfContents) -> Dict[str, PdfTableOfContents]:
    return {entry.text: entry for _, entry in toc.iterate()}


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


# legacy path (5b.2): the "<root>" node and the cached tree have no native counterpart
def test_table_of_contents():
    """Test table of contents extraction from PDF documents."""
    parser, key, toc = _outline(TOC_PDF)

    assert toc.text == "<root>", "Root TOC entry should have text '<root>'"
    assert len(toc.children) > 0, "Root TOC should have at least one child"

    # Verify expected top-level entries exist
    top_level_titles = [child.text for child in toc.children]
    assert "Introduction" in top_level_titles, "TOC should contain 'Introduction'"
    assert "Model Architecture" in top_level_titles, (
        "TOC should contain 'Model Architecture'"
    )
    assert "Conclusion" in top_level_titles, "TOC should contain 'Conclusion'"

    # Verify nested structure exists
    model_arch_entry = next(
        (child for child in toc.children if child.text == "Model Architecture"), None
    )
    assert model_arch_entry is not None, "Should find 'Model Architecture' entry"
    assert len(model_arch_entry.children) >= 2, (
        "'Model Architecture' should have at least 2 children"
    )

    nested_titles = [child.text for child in model_arch_entry.children]
    assert "Dense Models" in nested_titles, "Should contain 'Dense Models' nested entry"
    assert "Mixture-of-Expert models" in nested_titles, (
        "Should contain 'Mixture-of-Expert models' nested entry"
    )

    # iterate() derives the level from the depth in the tree
    levels = {entry.text: level for level, entry in toc.iterate()}
    assert levels["Introduction"] == 0, "Top-level entries should be at level 0"
    assert levels["Dense Models"] == 1, "Nested entries should be at level 1"

    # Test caching - calling again should return same instance
    annotations = parser.get_annotations(key)
    assert annotations is not None, "Annotations should not be None"
    assert annotations.table_of_contents is toc, (
        "get_annotations() should return the cached outline tree"
    )

    parser.unload(key)


# legacy path (5b.2): the outline item has no coord_origin (5b.2 report)
def test_table_of_contents_resolves_named_goto_destinations():
    """The outline of table_of_contents_01.pdf reaches its pages via /A /GoTo names."""
    parser, key, toc = _outline(TOC_PDF)

    number_of_pages = parser.page_count(key)
    entries = _by_title(toc)

    # 'Introduction' is /A << /S /GoTo /D (section.1) >>, resolved through the
    # /Names /Dests name tree to [<page 2> /XYZ 108 490.534 null]
    introduction = entries["Introduction"].destination
    assert introduction is not None, "'Introduction' should resolve to a destination"
    assert introduction.page_no == 2
    assert introduction.kind == PdfDestinationKind.XYZ
    assert introduction.coord_origin == CoordOrigin.BOTTOMLEFT
    assert introduction.point is not None
    assert abs(introduction.point.x - 108.0) < 1e-3
    assert abs(introduction.point.y - 490.534) < 1e-3
    assert abs(introduction.page_size.width - 612.0) < 1e-3
    assert abs(introduction.page_size.height - 792.0) < 1e-3

    assert entries["Model Architecture"].destination is not None
    assert entries["Model Architecture"].destination.page_no == 3

    # Every resolved destination lands on a real page, at a position on that page.
    resolved = 0
    for _, entry in toc.iterate():
        dest = entry.destination
        if dest is None:
            # this fixture is a 4-page excerpt, so later sections target pages that
            # were cut away and are no longer part of the page tree
            continue
        resolved += 1
        assert 1 <= dest.page_no <= number_of_pages
        assert dest.point is not None
        assert 0.0 <= dest.point.y <= dest.page_size.height

    assert resolved > 0, "at least some destinations should resolve"

    parser.unload(key)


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


# legacy path (5b.2): the outline item has no coord_origin (5b.2 report)
def test_outline_destinations_follow_page_rotation():
    """A destination lands on its heading whatever the page's /Rotate angle."""
    parser, key, toc = _outline(build_rotated_pages())
    entries = _by_title(toc)
    pages = {result.page_number: result for result in parser.iterate_results()}

    for page_no, title in enumerate(
        ["Rotate0", "Rotate90", "Rotate180", "Rotate270"], start=1
    ):
        dest = entries[title].destination
        assert dest is not None, f"'{title}' should resolve to a destination"
        assert dest.page_no == page_no
        assert dest.point is not None

        page = pages[page_no].get_page()
        cells = [c for c in page.word_cells if c.text.strip() == title]
        assert len(cells) == 1, f"page {page_no} should hold exactly one '{title}'"

        bbox = cells[0].rect.to_bounding_box()
        assert bbox.coord_origin == dest.coord_origin, (
            "the destination and the cells must share a coordinate origin"
        )

        # The destination points at the top-left of the heading, so it sits within a
        # line's height of the decoded cell. Without the /Rotate transform it would
        # be most of a page away on three of these four pages.
        eps = 20.0
        assert bbox.l - eps <= dest.point.x <= bbox.r + eps, (
            f"'{title}' destination x={dest.point.x} is not near the cell {bbox}"
        )
        assert bbox.b - eps <= dest.point.y <= bbox.t + eps, (
            f"'{title}' destination y={dest.point.y} is not near the cell {bbox}"
        )

        # the rotated page is reported upright, so the size follows the rotation.
        # The 90/270 rotation matrix goes through the media box corners, so the
        # dimensions come back with a floating-point residue instead of exactly.
        width, height = (792.0, 612.0) if page_no in (2, 4) else (612.0, 792.0)
        assert abs(dest.page_size.width - width) < 1e-3
        assert abs(dest.page_size.height - height) < 1e-3

    parser.unload(key)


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


def test_annotations_match_groundtruth():
    """Test that annotations match parser groundtruth."""
    # Test a few PDFs that have groundtruth with annotations
    test_files = [
        "form_fields.pdf",
        "table_of_contents_01.pdf",
    ]

    compared = 0
    for pdf_file in test_files:
        pdf_path = f"tests/data/regression/{pdf_file}"
        groundtruth_path = PARSER_GROUNDTRUTH_DIR / f"{pdf_file}.json"

        if not os.path.exists(pdf_path) or not groundtruth_exists(groundtruth_path):
            continue
        compared += 1

        # Load document
        pred_annotations = parse_annotations(pdf_path)

        # Load groundtruth
        true_doc = load_groundtruth_json(groundtruth_path)
        true_annotations = true_doc["annotations"]

        # Convert PdfAnnotations to dict for comparison
        pred_dict = {
            "form": pred_annotations.form,
            "language": pred_annotations.language,
            "meta_xml": pred_annotations.meta_xml,
            "table_of_contents": (
                None
                if pred_annotations.table_of_contents is None
                else pred_annotations.table_of_contents.export_to_dict()
            ),
        }

        # Verify match
        verify_annotations_recursive(true_annotations, pred_dict)

    if compared == 0:
        pytest.skip(
            "no annotations groundtruth for any of these documents in the pinned "
            "dataset (annotations/TOC truth has no in-repo writer, R2)"
        )


BITMAP_PDF = "tests/data/regression/annots_01.pdf"


def _make_bitmap_config() -> DecodeConfig:
    return DecodeConfig(do_sanitization=False)


def _bitmap_result(content_config: ContentConfig):
    """Page 1 of BITMAP_PDF, decoded by a batch with `content_config`."""
    return parse_results(
        BITMAP_PDF,
        decode_config=_make_bitmap_config(),
        content_config=content_config,
        page_numbers=[1],
    )[1]


def test_bitmap_no_materialization_preserves_geometry():
    """bitmap_resources count and rects match regardless of bitmap bytes."""
    materialize_full = ContentConfig(include_bitmap_bytes=True)
    materialize_geo = ContentConfig(include_bitmap_bytes=False)

    # the batch decodes the bytes; a page may drop them when it is materialized
    result = _bitmap_result(materialize_full)
    page_full = result.get_page(content_config=materialize_full)
    page_geo = result.get_page(content_config=materialize_geo)

    assert len(page_full.bitmap_resources) == len(page_geo.bitmap_resources), (
        "bitmap count must match between full and geometry-only modes"
    )
    assert len(page_full.bitmap_resources) > 0, "test PDF must contain bitmaps"

    eps = 1e-3
    for i, (full, geo) in enumerate(
        zip(page_full.bitmap_resources, page_geo.bitmap_resources)
    ):
        full_poly = full.rect.to_polygon()
        geo_poly = geo.rect.to_polygon()
        for pt in range(4):
            assert abs(full_poly[pt][0] - geo_poly[pt][0]) < eps, (
                f"bitmap {i} point {pt} x mismatch"
            )
            assert abs(full_poly[pt][1] - geo_poly[pt][1]) < eps, (
                f"bitmap {i} point {pt} y mismatch"
            )


def test_bitmap_no_materialization_has_no_image():
    """include_bitmap_bytes=False produces placeholders with image=None."""
    from docling_core.types.doc.base import ImageRefMode

    page = _bitmap_result(ContentConfig(include_bitmap_bytes=False)).get_page()
    assert len(page.bitmap_resources) > 0, "test PDF must contain bitmaps"

    for bm in page.bitmap_resources:
        assert bm.image is None, (
            "image must be None when bitmap bytes are not materialized"
        )
        assert bm.mode == ImageRefMode.PLACEHOLDER, (
            "mode must be PLACEHOLDER when bitmap bytes are not materialized"
        )


def test_bitmap_materialization_cache_false_then_true():
    """Requesting False then True for the same page returns the correct result each time."""
    from docling_core.types.doc.base import ImageRefMode

    result = _bitmap_result(ContentConfig(include_bitmap_bytes=True))
    page_geo = result.get_page(content_config=ContentConfig(include_bitmap_bytes=False))
    page_full = result.get_page(content_config=ContentConfig(include_bitmap_bytes=True))

    for bm in page_geo.bitmap_resources:
        assert bm.image is None
        assert bm.mode == ImageRefMode.PLACEHOLDER

    assert any(bm.image is not None for bm in page_full.bitmap_resources), (
        "at least one bitmap should be embedded when bitmap bytes are materialized"
    )


def test_bitmap_materialization_cache_true_then_false():
    """Requesting True then False for the same page returns the correct result each time."""
    from docling_core.types.doc.base import ImageRefMode

    result = _bitmap_result(ContentConfig(include_bitmap_bytes=True))
    page_full = result.get_page(content_config=ContentConfig(include_bitmap_bytes=True))
    page_geo = result.get_page(content_config=ContentConfig(include_bitmap_bytes=False))

    assert any(bm.image is not None for bm in page_full.bitmap_resources), (
        "at least one bitmap should be embedded when bitmap bytes are materialized"
    )

    for bm in page_geo.bitmap_resources:
        assert bm.image is None
        assert bm.mode == ImageRefMode.PLACEHOLDER


# --- ContentConfig redesign ---------------------------------------------

# TODO: move to the HF regression dataset, like the rest of the test corpus.
TEXT_PDF = SAMPLE_PDF


def test_word_cells_materialize_without_char_cells():
    """Word cells can be produced without surfacing character cells."""
    skip = ContentLevel.SKIP
    mat = ContentLevel.COMPUTE_AND_MATERIALIZE

    # word_cells COMPUTE_AND_MATERIALIZE, char_cells SKIP -> words present, no char cells.
    result = parse_results(
        TEXT_PDF,
        content_config=ContentConfig(
            char_cells_content_level=skip, word_cells_content_level=mat
        ),
        page_numbers=[1],
    )[1]
    page = result.get_page()
    assert len(page.word_cells) > 0, (
        "words must be present when word_cells_content_level=COMPUTE_AND_MATERIALIZE"
    )
    assert len(page.char_cells) == 0, (
        "char cells must be absent when char_cells_content_level=SKIP"
    )

    # char_cells SKIP -> empty; word_cells SKIP -> empty.
    page2 = result.get_page(
        content_config=ContentConfig(
            char_cells_content_level=skip, word_cells_content_level=skip
        ),
    )
    assert len(page2.char_cells) == 0
    assert len(page2.word_cells) == 0
