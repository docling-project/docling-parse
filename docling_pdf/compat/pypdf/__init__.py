"""pypdf-compatible `PdfReader` and `PdfWriter`, a frozen subset of pypdf 6.21.1.

This is the one zero-based API in docling-pdf: `reader.pages[0]` is the first
page, as in pypdf. New code should use `docling_pdf.PdfEditor`, which numbers
pages from 1.

```python
from docling_pdf.compat.pypdf import PdfReader, PdfWriter
```
"""

from docling_pdf.compat.pypdf._reader import PdfReader
from docling_pdf.compat.pypdf._writer import PdfWriter

__all__ = ["PdfReader", "PdfWriter"]
