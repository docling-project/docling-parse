"""PdfEditor: the docling-pdf editor, the native editor plus Python conveniences.

```python
from docling_pdf import PdfEditor

with PdfEditor("document.pdf") as editor:
    print(editor.page(1).text())
    editor.rotate_page(1, angle=90)
    editor.append("appendix.pdf")
    editor.write("out.pdf")
```

Everything but the source forms, `write` and the Pillow image import is the
native editor's method as it is (`docs/api/spec.md` §11): pages are numbered
from 1, reads are typed tables (`info()`), errors are the `docling_pdf.Error`
family. pypdf-shaped dictionaries live in `docling_pdf.compat.pypdf`.
"""

from __future__ import annotations

import os
from collections.abc import Iterable, Sequence
from typing import Any, BinaryIO, Self, Union

from docling_pdf import _native, _pdf_images

__all__ = ["PdfEditor", "PdfSource"]

PdfSource = Union[
    str, "os.PathLike[str]", bytes, bytearray, memoryview, BinaryIO, _native.Source
]


def _source(source: Any, password: str | bytes | None) -> _native.Source:
    """A native source from a path, bytes, a binary stream (read, never
    closed), a `Source` (its own password) or another editor (as it is now)."""
    if isinstance(source, (_native.Source, _native.PdfEditor)):
        if password is not None:
            raise ValueError("a Source or an editor carries its own password")
        return source if isinstance(source, _native.Source) else source.source()
    if isinstance(source, (str, os.PathLike)):
        return _native.Source.from_file(source, password)
    if isinstance(source, (bytes, bytearray, memoryview)):
        return _native.Source.from_bytes(bytes(source), password)
    if hasattr(source, "read"):
        if getattr(source, "seekable", lambda: False)():
            source.seek(0)
        return _native.Source.from_bytes(bytes(source.read()), password)
    raise TypeError(
        f"cannot open a PDF from {type(source).__name__}: expected a path, "
        "bytes, a binary stream, a Source or a PdfEditor"
    )


def write_all(stream: BinaryIO, data: bytes) -> None:
    """Write all of `data` to a binary stream that may write less per call."""
    remaining: bytes | memoryview = data
    while remaining:
        count = stream.write(remaining)
        if type(count) is not int or not 0 < count <= len(remaining):
            raise _native.WriteError(
                "binary stream did not report a valid, positive write count"
            )
        remaining = memoryview(remaining)[count:]


class PdfEditor(_native.PdfEditor):
    """A PDF document that can be inspected, changed and written.

    `PdfEditor(source)` opens a path, bytes, a binary stream, a
    `docling_pdf.Source` or another editor's current state; `PdfEditor()`
    starts empty. `password` opens an encrypted path, bytes or stream (a
    `Source` carries its own). The other options are the native editor's.

    Writing creates a complete PDF and invalidates existing signatures.
    One editor may be shared between threads: calls are serialized.
    """

    def __init__(
        self,
        source: PdfSource | _native.PdfEditor | None = None,
        *,
        password: str | bytes | None = None,
        strict: bool = False,
        read_only: bool = False,
        preserve_page_labels: bool = True,
    ):
        super().__init__(
            source=None if source is None else _source(source, password),
            strict=strict,
            read_only=read_only,
            preserve_page_labels=preserve_page_labels,
        )

    def __enter__(self) -> Self:
        super().__enter__()
        return self

    def append(
        self,
        source: PdfSource | _native.PdfEditor,
        page_nos: Iterable[int] | None = None,
        *,
        password: str | bytes | None = None,
        before_page_no: int | None = None,
        import_outline: bool = True,
        outline_item: str | None = None,
    ) -> None:
        """Copy pages (1-based `page_nos` of the source, all by default) of
        any source form `PdfEditor` opens, before `before_page_no` or at the
        end."""
        super().append(
            source=_source(source, password),
            page_nos=None if page_nos is None else list(page_nos),
            before_page_no=before_page_no,
            import_outline=import_outline,
            outline_item=outline_item,
        )

    def write(self, target: str | os.PathLike[str] | BinaryIO) -> None:
        """Write the document to a path (through a temporary sibling file
        that replaces it once complete) or to a binary stream, left open."""
        if isinstance(target, (str, os.PathLike)):
            self.write_to_path(path=target)
        elif hasattr(target, "write"):
            write_all(target, bytes(self.to_bytes()))
        else:
            raise TypeError(
                f"cannot write a PDF to {type(target).__name__}: "
                "expected a path or a binary stream"
            )

    def add_image(
        self,
        image: _pdf_images.ImageSource,
        *,
        before_page_no: int | None = None,
        page_size: str | Sequence[float] | None = None,
        margin: float = 0,
        dpi: float | None = None,
    ) -> list[_native.PdfEditorPage]:
        """Add pages showing an image (one per frame of a multi-page TIFF or
        animated GIF) and return their views. `image` is a path, bytes, a
        binary stream or a PIL image in any format Pillow reads; JPEG files
        are stored as they are, others losslessly. Without `page_size` a page
        is the image's size at its resolution (`dpi`, the file's, or 72) plus
        `margin`; with it ("A4", "Letter", ... or (width, height) points) the
        image is centered and scaled to fit inside the margin."""
        if page_size is not None and not isinstance(page_size, str):
            width, height = (float(number) for number in page_size)
            page_size = (width, height)
        # A bad size is refused before the image is decoded.
        self.add_images(pictures=[], page_size=page_size)
        pictures = [
            _native.Picture(**picture._asdict())
            for picture in _pdf_images.pictures(image)
        ]
        if not pictures:
            return []
        return self.add_images(
            pictures=pictures,
            before_page_no=before_page_no,
            page_size=page_size,
            margin=float(margin),
            dpi=dpi,
        )

    @classmethod
    def from_images(
        cls,
        images: Iterable[_pdf_images.ImageSource],
        *,
        page_size: str | Sequence[float] | None = None,
        margin: float = 0,
        dpi: float | None = None,
    ) -> PdfEditor:
        """A new document with one page per image, in order; the options are
        `add_image`'s."""
        document = cls()
        for image in images:
            document.add_image(image, page_size=page_size, margin=margin, dpi=dpi)
        return document
