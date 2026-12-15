"""The `docling-pdf` console script of the wheel (docling_pdf._cli) runs the binary in the package.

Skipped when the package holds no binary (an in-tree build without the CLI installed into docling_pdf/).
"""

import subprocess
import sys
from pathlib import Path

import pytest

import docling_pdf

PACKAGE = Path(docling_pdf.__file__).parent
BINARY = PACKAGE / ("docling-pdf.exe" if sys.platform == "win32" else "docling-pdf")
PDF = Path(__file__).resolve().parent / "conformance" / "pages.pdf"


@pytest.mark.skipif(not BINARY.exists(), reason="no docling-pdf binary in the package")
def test_entry_point_runs_the_binary():
    run = [sys.executable, "-c", "from docling_pdf._cli import main; main()"]
    # from the package's parent folder, so `-c` imports this package and not one in the current folder
    version = subprocess.run(
        [*run, "--version"], capture_output=True, timeout=60, cwd=PACKAGE.parent
    )
    assert version.returncode == 0, version.stderr
    assert version.stdout.startswith(b"docling-pdf " + docling_pdf.__version__.encode())
    text = subprocess.run(
        [*run, "text", PDF], capture_output=True, timeout=60, cwd=PACKAGE.parent
    )
    assert text.returncode == 0, text.stderr
    assert (
        text.stdout
        == subprocess.run(
            [BINARY, "text", PDF], capture_output=True, timeout=60, check=True
        ).stdout
    )
    assert text.stdout.strip()
    # the binary's failure status passes through unchanged: two failures with different statuses
    statuses = {}
    for args in (["text", "missing.pdf"], ["text", PDF, "--mode", "none"]):
        wrapped, direct = (
            subprocess.run(
                [*command, *args], capture_output=True, timeout=60, cwd=PACKAGE.parent
            ).returncode
            for command in (run, [BINARY])
        )
        assert wrapped == direct > 0, args
        statuses[direct] = args
    assert len(statuses) == 2, statuses
