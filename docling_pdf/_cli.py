"""The `docling-pdf` console script: runs the native binary shipped beside the library in this package."""

import os
import subprocess
import sys


def main() -> None:
    exe = os.path.join(
        os.path.dirname(__file__),
        "docling-pdf.exe" if os.name == "nt" else "docling-pdf",
    )
    if (
        os.name == "nt"
    ):  # no exec on Windows: run it on this console, pass its status on
        sys.exit(subprocess.call([exe, *sys.argv[1:]]))
    os.execv(exe, [exe, *sys.argv[1:]])
