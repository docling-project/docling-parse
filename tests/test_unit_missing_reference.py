"""The missing-reference rule of the two reference writers (L62 (f), step 5a.3): a page
whose reference is missing fails unless --update-groundtruth is given, on a temporary
parser and render reference folder."""

import pytest

import tests.rendering_regression as rr
from tests.groundtruth_io import (
    groundtruth_exists,
    must_write_reference,
    write_groundtruth_text,
)


def test_missing_reference_fails_unless_update(tmp_path, monkeypatch):
    for name in (
        "RENDER_GROUNDTRUTH_PAGES_DIR",
        "RENDER_GROUNDTRUTH_INSTRUCTIONS_DIR",
        "RENDER_GROUNDTRUTH_BITMAPS_DIR",
        "RENDER_GROUNDTRUTH_BITMAP_DATA_DIR",
    ):
        monkeypatch.setattr(rr, name, tmp_path / "render" / name)
    parser_ref = tmp_path / "parser" / "doc.pdf.page_no_1.page.json"

    for exists, what in (
        (lambda: groundtruth_exists(parser_ref), parser_ref),
        (lambda: rr.renderer_groundtruth_exists("doc.pdf", 1), "doc.pdf@1"),
    ):
        with pytest.raises(AssertionError, match="--update-groundtruth"):
            must_write_reference(exists(), False, what)
        assert must_write_reference(exists(), True, what) is True

    write_groundtruth_text(parser_ref, "{}")
    assert (
        must_write_reference(groundtruth_exists(parser_ref), False, parser_ref) is False
    )
    assert (
        must_write_reference(groundtruth_exists(parser_ref), True, parser_ref) is True
    )
