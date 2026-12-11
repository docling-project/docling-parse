"""PdfWriter: PDF assembly and output for pypdf migration.

```python
from docling_pdf.compat.pypdf import PdfWriter

writer = PdfWriter()
writer.append("file1.pdf")
writer.append("file2.pdf", pages=[0, 2])
writer.write("merged.pdf")

writer = PdfWriter(clone_from="document.pdf")
writer.pages[0].rotate(90)
del writer.pages[3]
writer.write("changed.pdf")
```
"""

from __future__ import annotations

from typing import Any

from docling_pdf.compat.pypdf._compat import _PdfWriterCompat
from docling_pdf.compat.pypdf._page import PdfBox, PdfEditablePage, PdfImage, PdfPages

# The fonts text can be drawn in: the standard 14 fonts that hold Latin text,
# which every PDF viewer provides without embedding.
STANDARD_FONTS = (
    "Helvetica",
    "Helvetica-Bold",
    "Helvetica-Oblique",
    "Helvetica-BoldOblique",
    "Times-Roman",
    "Times-Bold",
    "Times-Italic",
    "Times-BoldItalic",
    "Courier",
    "Courier-Bold",
    "Courier-Oblique",
    "Courier-BoldOblique",
)

__all__ = [
    "STANDARD_FONTS",
    "PdfBox",
    "PdfEditablePage",
    "PdfImage",
    "PdfPages",
    "PdfWriter",
]


class PdfWriter(_PdfWriterCompat):
    """A writable PDF document with pypdf-style assembly and output methods.

    `PdfWriter()` starts empty; pages are added with `append` and
    `add_blank_page`. `PdfWriter(clone_from=...)` starts from a complete copy
    of an existing document, including its forms, outline, structure, and
    attachments.

    Writing creates a complete PDF and invalidates existing signatures.
    Call `encrypt()` before writing to encrypt the output.

    One writer may be shared between threads: calls are serialized.
    """

    def __init__(
        self,
        fileobj: Any = "",
        clone_from: Any = None,
        incremental: bool = False,
        full: bool = False,
        strict: bool = False,
        *,
        keep_initial_header: bool = False,
        incremental_clone_object_count_limit: int | None = 500000,
        incremental_clone_object_id_limit: int | None = 1000000,
    ):
        cloned = self._compat_init_writer(
            fileobj=fileobj,
            clone_from=clone_from,
            incremental=incremental,
            full=full,
            strict=strict,
            keep_initial_header=keep_initial_header,
            incremental_clone_object_count_limit=incremental_clone_object_count_limit,
            incremental_clone_object_id_limit=incremental_clone_object_id_limit,
        )
        self._compat_context_target = None if cloned else fileobj

    def __exit__(self, *exc_info: object) -> None:
        try:
            if (
                self._compat_context_target is not None
                and self._compat_context_target != ""
            ):
                self.write(self._compat_context_target)
        finally:
            super().__exit__(*exc_info)
