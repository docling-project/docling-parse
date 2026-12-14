from __future__ import annotations

import json
from pathlib import Path

import pytest
from huggingface_hub import snapshot_download

from tests.constants import (
    DOCLING_PDF_DATASET_REPO_ID,
    DOCLING_PDF_DATASET_REVISION,
    HF_DATASET_REPO_ID,
    HF_DATASET_REVISION,
)

TESTS_DIR = Path(__file__).resolve().parent
TEST_DATA_DIR = TESTS_DIR / "data"
# The docling-pdf dataset (L138, L142): the parse references in format 2, with copies of
# the PDFs and the render references, built from TEST_DATA_DIR by
# scripts/tools/build_docling_pdf_dataset.py and downloaded at its pin. The reference
# tests read their PDFs and references here; the other tests still read the PDFs from
# TEST_DATA_DIR.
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


def _download_at_pin(repo_id: str, revision: str, folder: Path, force: bool) -> Path:
    folder.mkdir(parents=True, exist_ok=True)

    # A non-empty data dir is only current if it was synced at the pinned
    # revision; otherwise a checkout that predates a revision bump
    # would keep testing against stale groundtruth.
    revision_marker = folder / ".hf_revision"

    if not force and any(folder.iterdir()):
        cached_revision = (
            revision_marker.read_text().strip() if revision_marker.exists() else None
        )
        if cached_revision == revision:
            return folder

    snapshot_download(
        repo_id=repo_id,
        repo_type="dataset",
        revision=revision,
        local_dir=str(folder),
        force_download=force,
    )
    revision_marker.write_text(revision + "\n")
    return folder


def ensure_test_data_downloaded(force: bool = False) -> Path:
    return _download_at_pin(
        HF_DATASET_REPO_ID, HF_DATASET_REVISION, TEST_DATA_DIR, force
    )


def ensure_docling_pdf_dataset(force: bool = False) -> Path:
    """The docling-pdf dataset folder, downloaded at its pin; a usage error when its
    manifest is missing or records build errors."""
    _download_at_pin(
        DOCLING_PDF_DATASET_REPO_ID,
        DOCLING_PDF_DATASET_REVISION,
        DOCLING_PDF_DATASET_DIR,
        force,
    )
    if not (DOCLING_PDF_DATASET_DIR / "manifest.json").is_file():
        raise pytest.UsageError(
            f"{DOCLING_PDF_DATASET_DIR} is missing or incomplete (no manifest.json). "
            "Delete the folder to download it again at the pin"
        )
    manifest = json.loads((DOCLING_PDF_DATASET_DIR / "manifest.json").read_text())
    errors = {
        k: len(manifest[k]) for k in ("refused", "not_at_revision") if manifest[k]
    }
    if errors:
        raise pytest.UsageError(
            f"{DOCLING_PDF_DATASET_DIR} was built with errors {errors} (listed in its "
            "manifest.json); delete the folder to download it again at the pin"
        )
    return DOCLING_PDF_DATASET_DIR
