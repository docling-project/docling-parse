"""The native module locates its assets without a Python import (ledger L24)."""

import os
import subprocess
import sys
from pathlib import Path

from docling_pdf import _native

PROBE = "import docling_pdf as dp; dp.set_log_level(dp.LogLevel.warning); dp.Parser()"
# legacy path (5b.2): the native error names the folder in other words (5b.2 report)
LEGACY_PROBE = (
    "from docling_pdf.pdf_parsers import _threaded_pdf_parser; "
    "_threaded_pdf_parser('warning')"
)


def _construct(probe: str = PROBE, **env: str) -> subprocess.CompletedProcess:
    # The lookup runs once per process, so each case needs its own.
    environ = {k: v for k, v in os.environ.items() if k != "DOCLING_PDF_RESOURCES"}
    return subprocess.run(
        [sys.executable, "-c", probe],
        env={**environ, **env},
        capture_output=True,
        text=True,
        timeout=120,
    )


def test_assets_beside_the_native_module():
    result = _construct()
    assert result.returncode == 0, result.stderr
    expected = Path(_native.__file__).parent / "pdf_resources"
    assert (expected / "glyphs").is_dir()
    assert f"pdf_resources_dir: {expected}" in result.stderr


def test_environment_variable_overrides_the_lookup(tmp_path: Path):
    missing = tmp_path / "no-assets"
    result = _construct(LEGACY_PROBE, DOCLING_PDF_RESOURCES=str(missing))
    assert result.returncode != 0
    assert f"no existing pdf_resources_dir: {missing}" in result.stderr
