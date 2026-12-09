from __future__ import annotations

import json
from pathlib import Path

import pytest
from huggingface_hub import snapshot_download

from tests.constants import HF_DATASET_REPO_ID, HF_DATASET_REVISION

TESTS_DIR = Path(__file__).resolve().parent
TEST_DATA_DIR = TESTS_DIR / "data"
# The docling-pdf dataset (L138, L142): the parse references in format 2, with copies of
# the PDFs and the render references, built locally from TEST_DATA_DIR by
# scripts/tools/build_docling_pdf_dataset.py until the user publishes it and the pin
# moves. The reference tests read their PDFs and references here; the other tests still
# read the PDFs from TEST_DATA_DIR.
DOCLING_PDF_DATASET_DIR = TESTS_DIR.parent / ".references" / "docling-pdf-dataset"
DATASET_REGRESSION_DIR = DOCLING_PDF_DATASET_DIR / "regression"
TEST_DATA_GROUNDTRUTH_DIR = DOCLING_PDF_DATASET_DIR / "groundtruth"
PARSER_GROUNDTRUTH_DELTA_DIR = TEST_DATA_DIR / "groundtruth_delta" / "parser"
PARSER_GROUNDTRUTH_DIR = TEST_DATA_GROUNDTRUTH_DIR / "parser"
RENDER_GROUNDTRUTH_DIR = TEST_DATA_GROUNDTRUTH_DIR / "render"
# One metadata file per page, describing every bitmap the page painted. The
# per-artifact files it replaces ran to tens of thousands, and the dataset is
# stored in Git LFS, which does not cope with more than ~10k entries per
# directory.
RENDER_GROUNDTRUTH_BITMAPS_DIR = RENDER_GROUNDTRUTH_DIR / "bitmaps"
# The bitmap bytes themselves, for the subset that `select_retained_bitmaps()`
# keeps. Every artifact is still verified by hash through the metadata above;
# these files exist so a mismatch can be looked at.
RENDER_GROUNDTRUTH_BITMAP_DATA_DIR = RENDER_GROUNDTRUTH_DIR / "bitmap_data"
RENDER_GROUNDTRUTH_INSTRUCTIONS_DIR = RENDER_GROUNDTRUTH_DIR / "instructions"
RENDER_GROUNDTRUTH_PAGES_DIR = RENDER_GROUNDTRUTH_DIR / "pages"


def ensure_test_data_downloaded(force: bool = False) -> Path:
    TEST_DATA_DIR.mkdir(parents=True, exist_ok=True)

    # A non-empty data dir is only current if it was synced at the pinned
    # revision; otherwise a checkout that predates a HF_DATASET_REVISION bump
    # would keep testing against stale groundtruth.
    revision_marker = TEST_DATA_DIR / ".hf_revision"

    if not force and any(TEST_DATA_DIR.iterdir()):
        cached_revision = (
            revision_marker.read_text().strip() if revision_marker.exists() else None
        )
        if cached_revision == HF_DATASET_REVISION:
            return TEST_DATA_DIR

    snapshot_download(
        repo_id=HF_DATASET_REPO_ID,
        repo_type="dataset",
        revision=HF_DATASET_REVISION,
        local_dir=str(TEST_DATA_DIR),
        force_download=force,
    )
    revision_marker.write_text(HF_DATASET_REVISION + "\n")
    return TEST_DATA_DIR


def ensure_docling_pdf_dataset() -> Path:
    """The local docling-pdf dataset folder; a usage error naming its build when absent."""
    if not (DOCLING_PDF_DATASET_DIR / "manifest.json").is_file():
        raise pytest.UsageError(
            f"{DOCLING_PDF_DATASET_DIR} is missing or incomplete (no manifest.json). "
            "Build it from the downloaded tests/data with: uv run --no-sync python "
            "scripts/tools/build_docling_pdf_dataset.py"
        )
    manifest = json.loads((DOCLING_PDF_DATASET_DIR / "manifest.json").read_text())
    errors = {
        k: len(manifest[k]) for k in ("refused", "not_at_revision") if manifest[k]
    }
    if errors:
        raise pytest.UsageError(
            f"{DOCLING_PDF_DATASET_DIR} was built with errors {errors} (listed in its "
            "manifest.json); delete the folder and rebuild it from a complete, pinned "
            "tests/data"
        )
    return DOCLING_PDF_DATASET_DIR
