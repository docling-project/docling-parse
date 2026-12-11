"""PdfEditor: the docling-pdf editor, the native editor plus Python conveniences.

```python
from docling_pdf import PdfEditor

with PdfEditor("document.pdf") as editor:
    print(editor.page(1).text())
    editor.rotate_page(1, 90)
    editor.append("appendix.pdf")
    editor.write("out.pdf")
```

Everything but the source forms, `open`, `write`, the Pillow image import and
the Python conveniences the spec keeps (`encrypt`'s `allow_*` names, the
"#rrggbb" colour form, `add_uri`, `remove_links`, `get_form_text_fields`) is
the native editor's method as it is (`docs/api/spec.md` §1.9, §11): pages are numbered
from 1, reads are typed tables (`info()`), errors are the `docling_pdf.Error`
family. pypdf-shaped dictionaries live in `docling_pdf.compat.pypdf`.
"""

from __future__ import annotations

import json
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


# /P of an encryption dictionary: bit positions are 1-based (ISO 32000-1,
# table 22).
_PERMISSION_BITS = {
    "print": 3,
    "modify": 4,
    "extract": 5,
    "annotate": 6,
    "fill_forms": 9,
    "accessibility": 10,
    "assemble": 11,
    "print_high_quality": 12,
}


def _color(value: Sequence[float] | str) -> list[float]:
    """An RGB color as three numbers in 0..1, from a tuple or "#rrggbb"."""
    if isinstance(value, str):
        text = value.lstrip("#")
        if len(text) != 6:
            raise ValueError(f"a color is (r, g, b) or '#rrggbb', not {value!r}")
        return [int(text[i : i + 2], 16) / 255 for i in (0, 2, 4)]
    components = [float(component) for component in value]
    if len(components) != 3 or not all(0 <= c <= 1 for c in components):
        raise ValueError("a color is three numbers between 0 and 1")
    return components


def _page_size(
    value: _native.PageSizeName | Sequence[float] | None,
) -> _native.PageSizeName | tuple[float, float] | None:
    """A (width, height) page size as two floats, as `add_image` and
    `add_table_of_contents` have always taken it: numeric strings work and a
    sequence of the wrong length raises ValueError (L129)."""
    if value is None or isinstance(value, (_native.PageSizeName, str)):
        return value  # a str: the native call refuses it (TypeError)
    width, height = (float(number) for number in value)
    return (width, height)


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
        self._options = {
            "strict": strict,
            "read_only": read_only,
            "preserve_page_labels": preserve_page_labels,
        }
        super().__init__(
            source=None if source is None else _source(source, password),
            strict=strict,
            read_only=read_only,
            preserve_page_labels=preserve_page_labels,
        )

    def __enter__(self) -> Self:
        super().__enter__()
        return self

    def open(
        self,
        source: PdfSource | _native.PdfEditor,
        *,
        password: str | bytes | None = None,
    ) -> None:
        """Open a document in place of the current one, in any source form
        `PdfEditor` opens, with the options this editor was created with.
        Earlier page views stay views of the previous document, as after
        `close()`; a source that does not load leaves the editor as it was."""
        # A private native call, so not in the stub.
        self._reopen(source=_source(source, password), **self._options)  # type: ignore[attr-defined]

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
        end. No page numbers: the source is not opened."""
        selection = None if page_nos is None else list(page_nos)
        if selection == []:
            return
        super().append(
            source=_source(source, password),
            page_nos=selection,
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

    def draw_text(
        self,
        page_no: int,
        *,
        text: str,
        x: float,
        y: float,
        size: float = 12,
        font: _native.StandardFont = _native.StandardFont.helvetica,
        color: Sequence[float] | str = (0, 0, 0),
    ) -> None:
        """Draw Latin text in a standard font, its first baseline at (x, y);
        `color` is (r, g, b) in 0..1 or "#rrggbb".

        Provisional: may change after the ABI freeze (spec §1.6).
        """
        super().draw_text(
            page_no, text=text, x=x, y=y, size=size, font=font, color=_color(color)
        )

    def add_outline_item(
        self, *, color: Sequence[float] | str | None = None, **options: Any
    ) -> int:
        """The native `add_outline_item`; `color` may also be "#rrggbb"."""
        return super().add_outline_item(
            color=None if color is None else _color(color), **options
        )

    def update_outline_item(self, *, item_id: int, **changes: Any) -> None:
        """The native `update_outline_item`; `color` may also be "#rrggbb".

        Provisional: may change after the ABI freeze (spec §1.6).
        """
        if changes.get("color") is not None:
            changes["color"] = _color(changes["color"])
        super().update_outline_item(item_id=item_id, **changes)

    def add_uri(
        self,
        page_no: int,
        *,
        uri: str,
        rect: _native.Rect | Sequence[float],
        border: Sequence[float] | None = None,
    ) -> None:
        """Add a link over `rect` (a `Rect` or left, bottom, right, top) that
        opens a URL. Without `border` the link has no visible frame."""
        if isinstance(rect, _native.Rect):
            rect = (rect.x0, rect.y0, rect.x1, rect.y1)
        self.add_annotation(
            page_no,
            annotation={
                "/Subtype": "/Link",
                "/Rect": [float(value) for value in rect],
                "/Border": list(border) if border is not None else [0, 0, 0],
                "/A": {"/Type": "/Action", "/S": "/URI", "/URI": uri},
            },
        )

    def remove_links(self) -> int:
        """Remove every link annotation and return the number removed."""
        return self.remove_annotations(subtypes="/Link")

    def get_form_text_fields(self) -> dict[str, str]:
        """The value of every text field, by fully qualified name."""
        return {
            name: field["value"]
            for name, field in json.loads(self.get_fields()).items()
            if field["kind"] == "text"
        }

    def encrypt(
        self,
        user_password: str | bytes,
        owner_password: str | bytes | None = None,
        *,
        algorithm: _native.EncryptionAlgorithm = _native.EncryptionAlgorithm.aes_256,
        permissions: int | None = None,
        allow_print: bool | str = True,
        allow_modify: bool = True,
        allow_extract: bool = True,
        allow_annotate: bool = True,
        allow_fill_forms: bool = True,
        allow_accessibility: bool = True,
        allow_assemble: bool = True,
    ) -> None:
        """Encrypt the output from now on. `permissions` are the /P bits;
        without them the `allow_*` names say what the user password may do
        (`allow_print` is True, False or "low": low-resolution only)."""
        allowed = {
            "modify": allow_modify,
            "extract": allow_extract,
            "annotate": allow_annotate,
            "fill_forms": allow_fill_forms,
            "accessibility": allow_accessibility,
            "assemble": allow_assemble,
        }
        if not (allow_print == "low" or isinstance(allow_print, bool)):
            raise ValueError('allow_print is True, False or "low"')
        if permissions is None:
            granted = {
                "print": allow_print is not False,
                "print_high_quality": allow_print is True,
                **allowed,
            }
            permissions = sum(
                1 << (bit - 1)
                for name, bit in _PERMISSION_BITS.items()
                if granted[name]
            )
        elif allow_print is not True or not all(allowed.values()):
            raise ValueError("give permissions or the allow_* names, not both")
        super().encrypt(
            user_password=user_password,
            owner_password=owner_password,
            algorithm=algorithm,
            permissions=permissions,
        )

    def add_table_of_contents(
        self,
        before_page_no: int = 1,
        *,
        page_size: _native.PageSizeName | Sequence[float] | None = None,
        max_depth: int | None = None,
        **options: Any,
    ) -> list[_native.PdfEditorPage]:
        """The native `add_table_of_contents`; `page_size` as `add_image`'s.

        Provisional: may change after the ABI freeze (spec §1.6).
        """
        try:
            size = _page_size(page_size)
        except (ValueError, TypeError):
            # As always (F6): no contents pages, and no size check, when no
            # bookmark is within max_depth (top-level bookmarks have depth 0).
            with self.info() as info:
                if not len(info.outline()) or (max_depth is not None and max_depth < 0):
                    return []
            raise
        return super().add_table_of_contents(
            before_page_no=before_page_no,
            page_size=size,
            max_depth=max_depth,
            **options,
        )

    def add_image(
        self,
        image: _pdf_images.ImageSource,
        *,
        before_page_no: int | None = None,
        page_size: _native.PageSizeName | Sequence[float] | None = None,
        margin: float = 0,
        dpi: float | None = None,
    ) -> list[_native.PdfEditorPage]:
        """Add pages showing an image (one per frame of a multi-page TIFF or
        animated GIF) and return their views. `image` is a path, bytes, a
        binary stream or a PIL image in any format Pillow reads; JPEG files
        are stored as they are, others losslessly. Without `page_size` a page
        is the image's size at its resolution (`dpi`, the file's, or 72) plus
        `margin`; with it (a `PageSizeName` or (width, height) points) the
        image is centered and scaled to fit inside the margin."""
        page_size = _page_size(page_size)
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
        page_size: _native.PageSizeName | Sequence[float] | None = None,
        margin: float = 0,
        dpi: float | None = None,
    ) -> PdfEditor:
        """A new document with one page per image, in order; the options are
        `add_image`'s."""
        document = cls()
        for image in images:
            document.add_image(image, page_size=page_size, margin=margin, dpi=dpi)
        return document
