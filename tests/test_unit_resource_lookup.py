"""The native module locates its assets without a Python import (ledger L24)."""

import os
import subprocess
import sys
from pathlib import Path

from docling_pdf import pdf_parsers

PROBE = (
    "from docling_pdf.pdf_parsers import _threaded_pdf_parser; "
    "_threaded_pdf_parser('warning')"
)


def _construct(**env: str) -> subprocess.CompletedProcess:
    # The lookup runs once per process, so each case needs its own.
    environ = {k: v for k, v in os.environ.items() if k != "DOCLING_PDF_RESOURCES"}
    return subprocess.run(
        [sys.executable, "-c", PROBE],
        env={**environ, **env},
        capture_output=True,
        text=True,
        timeout=120,
    )


def test_assets_beside_the_native_module():
    result = _construct()
    assert result.returncode == 0, result.stderr
    expected = Path(pdf_parsers.__file__).parent / "pdf_resources"
    assert (expected / "glyphs").is_dir()
    assert f"pdf_resources_dir: {expected}" in result.stderr


def test_environment_variable_overrides_the_lookup(tmp_path: Path):
    missing = tmp_path / "no-assets"
    result = _construct(DOCLING_PDF_RESOURCES=str(missing))
    assert result.returncode != 0
    assert f"no existing pdf_resources_dir: {missing}" in result.stderr
