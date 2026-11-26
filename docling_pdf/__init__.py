"""docling-pdf: Extract text with coordinates from programmatic PDFs."""

from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from docling_pdf.pdf_editor import (
        PdfEditor as PdfEditor,
        PdfExtractionMode as PdfExtractionMode,
    )

# Load the PDF editing API only when it is first used.
_LAZY_EXPORTS = {
    "PdfEditor": "docling_pdf.pdf_editor",
    "PdfExtractionMode": "docling_pdf.pdf_editor",
}


def __getattr__(name: str):
    module_name = _LAZY_EXPORTS.get(name)
    if module_name is None:
        raise AttributeError(f"module {__name__!r} has no attribute {name!r}")

    import importlib

    value = getattr(importlib.import_module(module_name), name)
    globals()[name] = value
    return value
