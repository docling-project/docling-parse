"""Complete binary stream writes of PDF output."""

from __future__ import annotations

from typing import BinaryIO

from docling_pdf.compat.pypdf._errors import PdfEditErrorCategory, PdfWriteError


def write_all(stream: BinaryIO, data: bytes) -> None:
    remaining: bytes | memoryview = data
    while remaining:
        count = stream.write(remaining)
        if type(count) is not int or not 0 < count <= len(remaining):
            raise PdfWriteError(
                PdfEditErrorCategory.WRITE,
                "binary stream did not report a valid, positive write count",
            )
        remaining = memoryview(remaining)[count:]
