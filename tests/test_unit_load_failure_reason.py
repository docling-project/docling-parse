#!/usr/bin/env python
"""A failed load must say why, so a caller can tell a password from a broken file.

qpdf reports why it refused a document: an invalid password, a file it could
not repair, an unsupported feature. The loaders discarded that and every
failure surfaced as the same `RuntimeError("Failed to load document with key
...")`, so docling's default backend could not distinguish an encrypted PDF
from a corrupt one (docling#4829).

The parser now keeps qpdf's error code and message when a load fails and
raises a typed error, PasswordError for an encrypted document. Both are
subclasses of RuntimeError, so handlers written for the old error keep
working.
"""

from io import BytesIO

import pytest

import docling_pdf as dp
from tests.pdf_builder import simple_page_pdf

GARBAGE = b"%PDF-1.4\nthis is not a valid pdf at all"


@pytest.fixture(autouse=True)
def quiet_logging():
    """Silence the qpdf/loguru error stream of the deliberately broken fixtures."""
    dp.set_log_level(dp.LogLevel.fatal)


def _plain_pdf() -> bytes:
    return simple_page_pdf(
        "BT /F1 12 Tf 20 100 Td (ok) Tj ET",
        resources="/Font << /F1 5 0 R >>",
        extra_objects=["<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"],
    )


def _encrypted_pdf(password: str, algorithm: str | None = None) -> bytes:
    pypdf = pytest.importorskip("pypdf", reason="pypdf writes the encrypted fixture")

    writer = pypdf.PdfWriter(clone_from=BytesIO(_plain_pdf()))
    writer.encrypt(password, algorithm=algorithm)

    out = BytesIO()
    writer.write(out)
    return out.getvalue()


# one native parser stands in for both legacy parser kinds (5b.2 report);
# the messages are the native wording (L173 D4)
def test_encrypted_document_without_password():
    parser = dp.Parser(threads=1)

    with pytest.raises(dp.PasswordError) as exc_info:
        parser.load(dp.Source.from_bytes(_encrypted_pdf("secret")))

    exc = exc_info.value
    assert exc.category is dp.ErrorCategory.password
    assert exc.password_supplied is False
    assert (
        str(exc) == "invalid password"
    )  # B128: no internal document number or source kind


@pytest.mark.parametrize("password", ["not-it", "wröng"])
def test_encrypted_document_with_wrong_password(password):
    parser = dp.Parser(threads=1)

    with pytest.raises(dp.PasswordError) as exc_info:
        parser.load(dp.Source.from_bytes(_encrypted_pdf("secret"), password))

    exc = exc_info.value
    assert exc.password_supplied is True
    assert (
        str(exc) == "invalid password"
    )  # B128: no internal document number or source kind


def test_encrypted_document_with_the_right_password_loads():
    # one native load for both legacy parser kinds (5b.2 report)
    parser = dp.Parser(threads=1)

    loaded = parser.load(dp.Source.from_bytes(_encrypted_pdf("secret"), "secret"))

    assert parser.page_count(loaded) == 1


@pytest.mark.parametrize("algorithm", ["RC4-128", "AES-128", "AES-256"])
def test_non_ascii_password_loads(algorithm):
    # RC4 and AES-128 expect the Latin-1 bytes, AES-256 the SASLprep UTF-8; the
    # source tries the prepared alternatives in order (L110)
    parser = dp.Parser(threads=1)

    loaded = parser.load(
        dp.Source.from_bytes(_encrypted_pdf("pässwörd", algorithm), "pässwörd")
    )

    assert parser.page_count(loaded) == 1


@pytest.mark.parametrize("password", [None, "pässwörd"])
def test_damaged_document_is_not_mistaken_for_a_password_problem(password):
    parser = dp.Parser(threads=1)

    with pytest.raises(dp.Error) as exc_info:
        parser.load(dp.Source.from_bytes(GARBAGE, password))

    exc = exc_info.value
    assert not isinstance(exc, dp.PasswordError)
    assert exc.category is dp.ErrorCategory.damaged
    # qpdf's own wording is kept for diagnostics
    assert "unable to find trailer dictionary" in str(exc)
    # the old type survives for existing handlers
    assert isinstance(exc, RuntimeError)


def test_missing_file_is_an_io_failure(tmp_path):
    # one native load for both legacy parser kinds (5b.2 report)
    parser = dp.Parser(threads=1)
    missing = tmp_path / "missing.pdf"

    with pytest.raises(dp.Error) as exc_info:
        parser.load(dp.Source.from_file(str(missing)))

    exc = exc_info.value
    assert exc.category is dp.ErrorCategory.io
    assert "missing.pdf" in str(exc)


def test_a_failure_does_not_taint_the_next_load_of_the_same_bytes():
    # one native load for both legacy parser kinds (5b.2 report)
    parser = dp.Parser(threads=1)
    pdf = _encrypted_pdf("secret")

    with pytest.raises(dp.PasswordError):
        parser.load(dp.Source.from_bytes(pdf))

    loaded = parser.load(dp.Source.from_bytes(pdf, "secret"))

    assert parser.page_count(loaded) == 1
