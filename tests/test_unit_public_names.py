"""`docling_pdf.__all__` (Q158): every name resolves and the Python reference lists
exactly these names."""

import re
from pathlib import Path

import docling_pdf

REFERENCE = Path(__file__).resolve().parents[1] / "docs" / "reference" / "python.md"


def test_all_names_resolve():
    assert len(docling_pdf.__all__) == len(set(docling_pdf.__all__))
    for name in docling_pdf.__all__:
        assert getattr(docling_pdf, name) is not None, name


def test_all_matches_the_python_reference():
    documented = re.findall(r"^::: docling_pdf\.(\w+)$", REFERENCE.read_text(), re.M)
    assert sorted(documented) == sorted(docling_pdf.__all__)
