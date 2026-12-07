"""One-time corpus proof for 5b.1 (L158, L159): the native additions are byte-equal to the pybind11 output.

Opt-in: set DOCLING_PDF_TEST_NATIVE_EXPORT_EQUALITY=1. Run once while the pybind11 module exists; 5b.6 deletes
this file with it.

- Structure tree (L159): every regression PDF's Parser.document_info().structure_tree against the legacy
  parser's get_structure() (the raw JSON, not the pydantic model).
- Render export (L158): every page the render regression verifies (REGRESSION_PAGE_SELECTION), on the route its
  references were written on (legacy: DoclingThreadedPdfParser with the regression's decode config and scale 2;
  native: a renderable keep_glyphs request with an eager render at scale 2, which sets the same image decode
  resolution), _native._page_render_export against _export_render_instructions_json and _export_bitmap_artifacts.

"Byte-equal": both sides are serialised by one serialiser, json.dumps (float repr round-trips, 1 and 1.0 and
True differ, NaN is not null, key order is kept), and the texts must be equal; every bitmap's raw and encoded
bytes must be equal. Nothing is normalised or tolerated: every difference fails the test.
"""

import glob
import json
import os
import time
from collections import Counter
from typing import Any

import pytest

from docling_pdf import _native as dp
from docling_pdf.pdf_parser import (
    DecodeConfig,
    DoclingThreadedPdfParser,
    RenderConfig,
    ThreadedPdfParserConfig,
)
from tests.constants import PARSER_PAGE_RESTRICTIONS
from tests.test_regression_parse import REGRESSION_FOLDER

pytestmark = pytest.mark.skipif(
    os.getenv("DOCLING_PDF_TEST_NATIVE_EXPORT_EQUALITY") != "1",
    reason="opt-in corpus run: DOCLING_PDF_TEST_NATIVE_EXPORT_EQUALITY=1",
)


def render_export(page: dp.Page) -> tuple[dict[str, Any], list[dict[str, Any]]]:
    """The private export in the legacy shapes: the instructions and the artifacts with their bytes."""
    instructions, bitmaps, buffers = dp._page_render_export(page)  # type: ignore[attr-defined]
    artifacts = json.loads(bitmaps)
    assert len(buffers) == 2 * len(artifacts)
    for i, row in enumerate(artifacts):  # the null placeholders keep the keys in place
        row["raw_data"], row["encoded_data"] = buffers[2 * i], buffers[2 * i + 1]
    return json.loads(instructions), artifacts


def _text(value: Any) -> str:
    return json.dumps(value)


class Tally:
    def __init__(self) -> None:
        self.pages: Counter = Counter()  # per family
        self.bytes: Counter = Counter()
        self.differences: list[str] = []
        self.differing: Counter = Counter()  # per family
        self.notes: Counter = Counter()

    def same(self, where: str, family: str, new: str | bytes, old: str | bytes) -> None:
        self.pages[family] += 1
        self.bytes[family] += max(len(new), len(old))
        if new != old:
            self.differing[family] += 1
            at = next(
                (i for i, (a, b) in enumerate(zip(new, old, strict=False)) if a != b),
                min(len(new), len(old)),
            )
            self.differences.append(
                f"{where} {family}: {len(new)} vs legacy {len(old)} bytes, first difference at {at}: "
                f"{new[max(0, at - 40) : at + 40]!r} vs {old[max(0, at - 40) : at + 40]!r}"
            )

    def report(self, title: str, start: float) -> None:
        print(f"\n{title}: {time.monotonic() - start:.0f} s")
        for key, count in sorted(self.notes.items()):
            print(f"  {key}: {count}")
        for family in sorted(self.pages):
            print(
                f"  {family}: {self.pages[family]} compared, {self.bytes[family]} bytes, "
                f"{self.differing[family]} differences"
            )
        for d in self.differences[:200]:
            print(f"  DIFFERENCE {d}")
        assert not self.differences, f"{len(self.differences)} differences"


def _bitmaps_text(artifacts: list[dict[str, Any]]) -> str:
    """The artifact rows with each byte field as its length, for the metadata comparison."""
    return _text(
        [
            {k: (len(v) if isinstance(v, bytes) else v) for k, v in row.items()}
            for row in artifacts
        ]
    )


def _compare_page(t: Tally, where: str, page: dp.Page, old: Any) -> None:
    new_instructions, new_artifacts = render_export(page)
    t.same(
        where,
        "instructions",
        _text(new_instructions),
        _text(old._export_render_instructions_json()),
    )
    old_artifacts = old._export_bitmap_artifacts()
    t.same(where, "bitmaps", _bitmaps_text(new_artifacts), _bitmaps_text(old_artifacts))
    for n, (a, b) in enumerate(zip(new_artifacts, old_artifacts, strict=False)):
        for key, family in (
            ("raw_data", "bitmap raw"),
            ("encoded_data", "bitmap encoded"),
        ):
            assert isinstance(a[key], bytes) and isinstance(b[key], bytes)
            t.same(f"{where} bitmap {n + 1}", family, a[key], b[key])


def test_structure_tree_matches_legacy_on_the_corpus() -> None:
    pdfs = sorted(glob.glob(REGRESSION_FOLDER))
    assert pdfs, "no regression corpus"
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=1)
    legacy = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(loglevel="fatal", threads=1)
    )
    t = Tally()
    start = time.monotonic()
    for path in pdfs:
        name = os.path.basename(path)
        try:
            key = legacy.load(path)
        except Exception:  # the legacy load error; the native load must fail too
            with pytest.raises(dp.Error):
                native.load(dp.Source.from_file(path))
            t.notes["documents that fail to load in both"] += 1
            continue
        old = legacy._parser.get_structure(
            key=key
        )  # the raw JSON, not the pydantic model
        legacy.unload(key)
        doc = native.load(dp.Source.from_file(path))
        new = native.document_info(doc).structure_tree
        native.unload(doc)
        t.notes["documents"] += 1
        if old is None and new is None:
            t.notes["documents without a structure tree (both)"] += 1
            continue
        t.notes["documents with a structure tree"] += 1
        t.same(
            name,
            "structure",
            "null" if new is None else _text(json.loads(new)),
            _text(old),
        )
    native.close()
    t.report("structure tree equality", start)


def test_render_export_matches_legacy_on_the_corpus() -> None:
    pdfs = sorted(glob.glob(REGRESSION_FOLDER))
    assert pdfs, "no regression corpus"
    dp.set_log_level(dp.LogLevel.fatal)
    native = dp.Parser(threads=4, max_pending_results=8)
    legacy_render = RenderConfig()
    legacy_render.scale = (
        2.0  # the render references' scale (test_regression_threaded_render.py)
    )
    legacy = DoclingThreadedPdfParser(
        parser_config=ThreadedPdfParserConfig(
            loglevel="fatal", threads=4, render_config=legacy_render
        ),
        decode_config=DecodeConfig(
            do_sanitization=True, keep_glyphs=True, keep_qpdf_warnings=False
        ),
    )
    t = Tally()
    start = time.monotonic()
    for path in pdfs:
        name = os.path.basename(path)
        selection = PARSER_PAGE_RESTRICTIONS.get(name)
        try:
            key = legacy.load(path, page_numbers=selection)
        except Exception:
            with pytest.raises(dp.Error):
                native.load(dp.Source.from_file(path))
            t.notes["documents that fail to load in both"] += 1
            continue
        old = {r.page_number: r for r in legacy.iterate_results()}

        doc = native.load(dp.Source.from_file(path))
        options: dict[str, Any] = {
            "renderable": True,
            "keep_glyphs": True,
            "eager": dp.RenderConfig(scale=2.0),
        }
        request = (
            dp.PageRequest.all(doc, **options)
            if selection is None
            else dp.PageRequest.pages(doc, selection, **options)
        )
        t.notes["documents"] += 1
        seen = set()
        for result in native.run([request]):
            n = result.page_number
            seen.add(n)
            legacy_ok = n in old and old[n].success
            if not result or not legacy_ok:
                if bool(result) != legacy_ok:
                    t.differences.append(
                        f"{name} p{n}: native ok {bool(result)}, legacy ok {legacy_ok}"
                    )
                else:
                    t.notes["pages that fail in both"] += 1
                old.pop(n, None)
                continue
            _compare_page(t, f"{name} p{n}", result.page, old.pop(n))
            del result
        native.unload(doc)
        legacy.unload(key)
        if set(old) - seen:
            t.differences.append(f"{name} pages: legacy only {sorted(set(old) - seen)}")
        del old
    native.close()
    t.report("render export equality", start)
