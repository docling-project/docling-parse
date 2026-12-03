"""Shared Python half of PdfReader, PdfWriter and PdfEditor.

All PDF work happens in `docling_pdf._native.PdfEditor`; the three public
classes open it with different options (a reader read-only, a writer without
page-label upkeep). This module holds the Python conveniences they share:
opening from a path, bytes or a stream, the `pages` sequence, page handles,
the return types of the public API and error translation.

Nothing here imports docling-core, pydantic or PIL, and nothing imports
`docling_pdf.pdf_parser`.
"""

from __future__ import annotations

import codecs
import json
import math
import os
import re
from collections.abc import Callable, Iterable, Iterator, Sequence
from contextlib import contextmanager
from io import FileIO
from typing import Any, BinaryIO, NamedTuple, Union, overload

from docling_pdf import _native, _pdf_images
from docling_pdf._pdf_output import write_all
from docling_pdf.pdf_errors import (
    PdfEditError,
    PdfEditErrorCategory,
    PdfLoadError,
    PdfLoadErrorCategory,
    PdfPasswordError,
    PdfStaleHandleError,
    PdfUnsupportedError,
    PdfWriteError,
)

PdfSource = Union[str, "os.PathLike[str]", bytes, bytearray, memoryview, BinaryIO]

# A sentinel for "not given", where None is a value (it removes something).
_UNSET: Any = object()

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


def _color(value: Sequence[float] | str | None) -> list[float] | None:
    """An RGB color as three numbers in 0..1, from a tuple or "#rrggbb"."""
    if value is None:
        return None
    if isinstance(value, str):
        text = value.lstrip("#")
        if len(text) != 6:
            raise ValueError(f"a color is (r, g, b) or '#rrggbb', not {value!r}")
        return [int(text[i : i + 2], 16) / 255 for i in (0, 2, 4)]
    components = [float(component) for component in value]
    if len(components) != 3 or not all(0 <= c <= 1 for c in components):
        raise ValueError("a color is three numbers between 0 and 1")
    return components


def _rect(value: Sequence[float]) -> list[float]:
    numbers = [float(v) for v in value]
    if len(numbers) != 4:
        raise ValueError("a rectangle is (left, bottom, right, top)")
    return numbers


def _win_ansi(text: str) -> str:
    """`text` with every character the standard fonts cannot show replaced
    by "?". cp1252 is WinAnsiEncoding up to five unassigned codes."""
    return "".join(
        character if character.encode("cp1252", errors="ignore") else "?"
        for character in text
    )


_ERROR_TYPES: dict[PdfEditErrorCategory, type[PdfEditError]] = {
    PdfEditErrorCategory.STALE_HANDLE: PdfStaleHandleError,
    PdfEditErrorCategory.WRITE: PdfWriteError,
    PdfEditErrorCategory.UNSUPPORTED: PdfUnsupportedError,
}


def _edit_error(exc: _native.Error) -> PdfEditError:
    """The `pdf_errors` exception for a native error. A refused argument is
    INVALID_EDIT, as the editor has always reported it."""
    name = exc.category.name
    if name == "invalid_argument":
        name = "invalid_edit"
    try:
        category = PdfEditErrorCategory(name)
    except ValueError:
        category = PdfEditErrorCategory.UNKNOWN
    return _ERROR_TYPES.get(category, PdfEditError)(category, str(exc))


@contextmanager
def _native_errors(
    argument_error: type[Exception] | None = None, *, typed_spec: bool = False
) -> Iterator[None]:
    """Turn a native error into its `pdf_errors` exception; with
    `argument_error`, a refused argument raises that type instead (where the
    Python API has always raised ValueError). With `typed_spec`, the
    binding's TypeError for a value of the wrong type is INVALID_EDIT, as the
    outline and form specs always refused it."""
    try:
        yield
    except TypeError as exc:
        if not typed_spec:
            raise
        raise PdfEditError(PdfEditErrorCategory.INVALID_EDIT, str(exc)) from None
    except _native.InvalidArgumentError as exc:
        if argument_error is not None:
            raise argument_error(str(exc)) from None
        raise _edit_error(exc) from None
    except _native.Error as exc:
        raise _edit_error(exc) from None


_LOAD_ERRORS = (_native.PasswordError, _native.DamagedError, _native.IoError)


@contextmanager
def _load_errors(
    key: str, password: str | bytes | None, *, all_categories: bool = True
) -> Iterator[None]:
    """Turn a native error while opening a document into `PdfLoadError`.
    Without `all_categories`, only password, damage and I/O errors are load
    errors (a document's import); the rest are edit errors."""
    try:
        yield
    except _native.InvalidArgumentError as exc:
        if not all_categories:
            raise _edit_error(exc) from None
        raise ValueError(str(exc)) from None
    except _native.Error as exc:
        if not all_categories and not isinstance(exc, _LOAD_ERRORS):
            raise _edit_error(exc) from None
        try:
            category = PdfLoadErrorCategory(exc.category.name)
        except ValueError:
            category = PdfLoadErrorCategory.UNKNOWN
        if category is PdfLoadErrorCategory.PASSWORD:
            raise PdfPasswordError(
                key, str(exc), password_supplied=password is not None
            ) from None
        raise PdfLoadError(key, category, str(exc)) from None


def _json(text: str) -> Any:
    return json.loads(text)


def _box(rect: _native.Rect) -> PdfBox:
    return PdfBox(rect.x0, rect.y0, rect.x1, rect.y1)


def _zero_based_target(target: dict[str, Any]) -> dict[str, Any]:
    """A native read's 1-based "page" as the shared layer's zero-based one."""
    page = target.get("page")
    return {**target, "page": page - 1} if page is not None else target


_DESTINATION_KINDS = {
    _native.DestinationKind.xyz.value: "/XYZ",
    _native.DestinationKind.fit.value: "/Fit",
    _native.DestinationKind.fit_h.value: "/FitH",
    _native.DestinationKind.fit_v.value: "/FitV",
    _native.DestinationKind.fit_r.value: "/FitR",
    _native.DestinationKind.fit_b.value: "/FitB",
    _native.DestinationKind.fit_bh.value: "/FitBH",
    _native.DestinationKind.fit_bv.value: "/FitBV",
}


def _destination(row: Any) -> dict[str, Any]:
    """A `DocumentInfo` destination row in the shape the editor has always
    returned: zero-based "page" (or None), "kind" and "arguments" (None for
    a PDF null)."""
    return {
        "page": row.page - 1 if row.has_page else None,
        "kind": _DESTINATION_KINDS.get(row.kind),
        "arguments": [None if math.isnan(value) else value for value in row.arguments],
    }


def _outline_tree(table: Iterable[Any]) -> list[dict[str, Any]]:
    """The flat `DocumentInfo` outline (depth-first, with levels) as the tree
    the editor has always returned: "title", "page" (zero-based or None),
    "url", "open", "id" (the item's object number) and "children"."""
    tree: list[dict[str, Any]] = []
    stack: list[tuple[int, list[dict[str, Any]]]] = [(-1, tree)]
    for item in table:
        node = {
            "title": item.title,
            "page": item.page - 1 if item.has_page else None,
            "url": item.url or None,
            "open": item.open,
            "id": item.object,
            "children": [],
        }
        while stack[-1][0] >= item.level:
            stack.pop()
        stack[-1][1].append(node)
        stack.append((item.level, node["children"]))
    return tree


# The algorithm names of `encrypt`.
_ALGORITHMS = {
    "RC4-40": _native.EncryptionAlgorithm.rc4_40,
    "RC4-128": _native.EncryptionAlgorithm.rc4_128,
    "AES-128": _native.EncryptionAlgorithm.aes_128,
    "AES-256-R5": _native.EncryptionAlgorithm.aes_256_r5,
    "AES-256": _native.EncryptionAlgorithm.aes_256,
}


def _permission_flags(print_level: int, allowed: dict[str, bool]) -> int:
    """The /P bits of `encrypt`'s permissions. `print_level` is 0 (full
    quality), 1 (low resolution only) or 2 (none); `allowed` maps the other
    names of `_PERMISSION_BITS` to whether they are granted."""
    granted = {
        "print": print_level < 2,
        "print_high_quality": print_level == 0,
        **allowed,
    }
    return sum(
        1 << (bit - 1) for name, bit in _PERMISSION_BITS.items() if granted[name]
    )


_PDF_TEXT_KEYS = {
    "Contents",
    "URI",
    "T",
    "TU",
    "TM",
    "Subj",
    "RC",
    "M",
    "NM",
    "DA",
    "DS",
    "JS",
    "Lang",
    "F",
    "UF",
    "Desc",
    "Reason",
    "ContactInfo",
    "Location",
}


def _pdf_syntax(value: Any, *, key: str = "") -> str:
    """Write a Python value as a PDF object, for the native calls that take a
    dictionary: annotations and viewer preferences.

    Known text entries use PDF strings. Elsewhere a leading "/" denotes a name.
    `bool`, `int`, `float`, `None`, lists/tuples and dicts map to their PDF
    counterparts; dict keys are names, with or without their slash.
    """
    if value is None:
        return "null"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, int):
        return str(value)
    if isinstance(value, float):
        if not math.isfinite(value):
            raise ValueError("a PDF number must be finite")
        return f"{value:.6f}".rstrip("0").rstrip(".") or "0"
    if isinstance(value, str):
        if value.startswith("/") and key not in _PDF_TEXT_KEYS:
            return _pdf_name(value)
        # Hexadecimal strings need no escaping. Text outside ASCII is written
        # as UTF-16BE with its byte order mark (ISO 32000-1, 7.9.2.2).
        try:
            raw = value.encode("ascii")
        except UnicodeEncodeError:
            raw = b"\xfe\xff" + value.encode("utf-16-be")
        return f"<{raw.hex()}>"
    if isinstance(value, (list, tuple)):
        return "[" + " ".join(_pdf_syntax(item) for item in value) + "]"
    if isinstance(value, dict):
        items = " ".join(
            f"{_pdf_name(str(name))} {_pdf_syntax(item, key=str(name).removeprefix('/'))}"
            for name, item in value.items()
        )
        return f"<< {items} >>"
    raise TypeError(f"cannot write {type(value).__name__} as a PDF object")


_XML_ENCODING = re.compile(r"""^<\?xml\s+[^?]*?\bencoding\s*=\s*["']([\w.-]+)["']""")


def _declared_xml_encoding(text: str) -> str:
    declaration = _XML_ENCODING.match(text.removeprefix("\ufeff"))
    return declaration[1] if declaration else "utf-8"


def _decode_xmp(data: bytes) -> str:
    for signatures, encoding in (
        ((codecs.BOM_UTF32_LE, codecs.BOM_UTF32_BE), "utf-32"),
        ((codecs.BOM_UTF16_LE, codecs.BOM_UTF16_BE), "utf-16"),
        ((codecs.BOM_UTF8,), "utf-8-sig"),
        ((b"\x00\x00\x00<",), "utf-32-be"),
        ((b"<\x00\x00\x00",), "utf-32-le"),
        ((b"\x00<",), "utf-16-be"),
        ((b"<\x00",), "utf-16-le"),
    ):
        if data.startswith(signatures):
            return data.decode(encoding, errors="replace")
    # XML declarations in ASCII-compatible encodings are ASCII.
    declared = _declared_xml_encoding(data[:256].decode("ascii", errors="replace"))
    try:
        return data.decode(declared, errors="replace")
    except LookupError:
        return data.decode("utf-8", errors="replace")


def _pdf_name(name: str) -> str:
    """A PDF name with its slash; bytes outside the regular characters are
    written as #xx (ISO 32000-1, 7.3.5)."""
    body = name[1:] if name.startswith("/") else name
    if not body:
        raise ValueError("a PDF name must not be empty")
    encoded = "".join(
        chr(byte)
        if 0x21 <= byte <= 0x7E and chr(byte) not in "#/()<>[]{}%"
        else f"#{byte:02x}"
        for byte in body.encode("utf-8")
    )
    return "/" + encoded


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


class PdfBox(NamedTuple):
    """A page boundary in default user space units, normalized so that
    `left < right` and `bottom < top`."""

    left: float
    bottom: float
    right: float
    top: float

    @property
    def width(self) -> float:
        return self.right - self.left

    @property
    def height(self) -> float:
        return self.top - self.bottom


_IMAGE_EXTENSIONS = {"jpeg": ".jpg", "jp2": ".jp2", "jbig2": ".jb2"}


class PdfImage(NamedTuple):
    """An image drawn by a page, with the bytes to save it.

    `format` says what `data` is: "jpeg" and "jp2" are complete image files,
    "jbig2" is the embedded JBIG2 stream, and "raw" is uncompressed samples in
    `mode` ("1", "L", "RGB" or "CMYK"), `width` x `height` pixels. `data` is
    empty when the image could not be decoded.
    """

    name: str
    """The resource name the page draws the image under."""
    bbox: PdfBox
    """Where the image sits on the page."""
    width: int
    height: int
    format: str
    mode: str
    data: bytes

    @property
    def extension(self) -> str:
        """A file extension for `data`, with its dot: ".jpg", ".jp2", ..."""
        return _IMAGE_EXTENSIONS.get(self.format, ".bin")

    def save(self, path: str | os.PathLike[str]) -> None:
        """Write `data` to `path` as it is."""
        with open(path, "wb") as stream:
            stream.write(self.data)

    def to_pil(self) -> Any:
        """The image as a PIL image. Needs Pillow, which is imported here and
        nowhere else in this module."""
        from io import BytesIO

        from PIL import Image

        if self.format in ("jpeg", "jp2"):
            return Image.open(BytesIO(self.data))
        if self.format == "raw":
            return Image.frombytes(self.mode, (self.width, self.height), self.data)
        raise PdfUnsupportedError(
            PdfEditErrorCategory.UNSUPPORTED,
            f"cannot build a PIL image from {self.format} data",
        )


_IMAGE_FORMATS = {
    _native.ImageFormat.jpeg: "jpeg",
    _native.ImageFormat.jpx: "jp2",
    _native.ImageFormat.jbig2: "jbig2",
    _native.ImageFormat.ccitt: "raw",  # as the editor always said (L82 D5)
    _native.ImageFormat.raw: "raw",
}
_IMAGE_MODES = {
    _native.ColorModel.gray: "L",
    _native.ColorModel.rgb: "RGB",
    _native.ColorModel.cmyk: "CMYK",
    _native.ColorModel.bilevel: "1",
    _native.ColorModel.other: "RGB",  # as the editor always said (L82 D5)
}


class _PageView:
    """A page of a document, by position. Nothing is decoded until asked for.

    The handle belongs to the page list it was taken from: once pages are
    inserted, removed or moved, or the document is reopened, using it raises
    `PdfStaleHandleError` instead of silently addressing whichever page now
    has that index.

    The native view checks its page list on each read. An edit through the
    handle resolves the page number first and then edits that page: two
    locked calls, so a concurrent page-list change between them is not
    detected (the spec's time-of-check gap, b20).
    """

    __slots__ = ("_editor", "_owner", "_view")

    def __init__(self, owner: _PdfDocument, view: _native.PdfEditorPage):
        self._owner = owner
        self._editor = owner._native
        self._view = view

    def __repr__(self) -> str:
        try:
            return f"{type(self).__name__}(index={self._checked_index()})"
        except PdfEditError:
            return f"{type(self).__name__}(stale)"

    def _live(self) -> _native.PdfEditorPage:
        """The native view, if its document was not closed or reopened since."""
        if self._editor is not self._owner._native:
            raise PdfStaleHandleError(
                PdfEditErrorCategory.STALE_HANDLE,
                "the page handle belongs to a document that was reopened",
            )
        if self._editor.is_closed:
            raise PdfEditError(PdfEditErrorCategory.UNKNOWN, "the document is closed")
        return self._view

    def _checked_index(self) -> int:
        view = self._live()
        with _native_errors():
            return view.page_no - 1

    def _read(self, name: str) -> Any:
        view = self._live()
        with _native_errors():
            return getattr(view, name)

    @property
    def mediabox(self) -> PdfBox:
        return _box(self._read("mediabox"))

    @property
    def cropbox(self) -> PdfBox:
        return _box(self._read("cropbox"))

    @property
    def bleedbox(self) -> PdfBox:
        return _box(self._read("bleedbox"))

    @property
    def trimbox(self) -> PdfBox:
        return _box(self._read("trimbox"))

    @property
    def artbox(self) -> PdfBox:
        return _box(self._read("artbox"))

    @property
    def rotation(self) -> int:
        """Clockwise display rotation in degrees: 0, 90, 180 or 270."""
        return self._read("rotation")

    @property
    def user_unit(self) -> float:
        """Size of one user space unit in 1/72 inch; 1.0 unless the page says otherwise."""
        return self._read("user_unit")

    def _decoded(self, **options: Any) -> _native.Page:
        """The page decoded now with `options` (the `page` keywords)."""
        page_no = self._checked_index() + 1
        with _native_errors():
            return self._editor.page(page_no, **options)

    def _extract_text(self, *, layout: bool) -> str:
        # Text only, as the editor has always decoded for this call.
        page = self._decoded(
            keep_shapes=False, keep_bitmaps=False, create_word_cells=layout
        )
        with page, _native_errors():
            return page.text(
                _native.TextMode.layout if layout else _native.TextMode.plain
            )

    def _annotations(self) -> list[dict[str, Any]]:
        """The page's annotations; a link into the document has a 1-based "page"."""
        return _json(self._read("annotations"))

    @property
    def annotations(self) -> list[dict[str, Any]]:
        """The page's annotations, one dictionary each, keyed by PDF name
        ("/Subtype", "/Rect", "/Contents", ...). A link into the document
        also has "page", the zero-based index of its target."""
        return [_zero_based_target(item) for item in self._annotations()]

    @property
    def images(self) -> list[PdfImage]:
        """The images the page draws, in drawing order. Decodes the page."""
        page = self._decoded(keep_shapes=False, keep_image_bytes=True)
        with page, _native_errors():
            return [
                PdfImage(
                    name=image.name,
                    bbox=_box(image.box),
                    width=image.width,
                    height=image.height,
                    format=_IMAGE_FORMATS[image.format],
                    mode=_IMAGE_MODES[image.color_model],
                    data=bytes(image.bytes),
                )
                for image in page.encoded_images()
            ]


class PdfPage(_PageView):
    """A read-only page on the pypdf migration API."""

    __slots__ = ()

    @property
    def index(self) -> int:
        """Zero-based position of the page in its document."""
        return self._checked_index()

    @property
    def page_number(self) -> int:
        """Same as `index`: the zero-based position, under pypdf's name."""
        return self._checked_index()

    def extract_text(
        self,
        *args: Any,
        orientations: int | tuple[int, ...] = (0, 90, 180, 270),
        space_width: float = 200.0,
        visitor_operand_before: Callable[..., None] | None = None,
        visitor_operand_after: Callable[..., None] | None = None,
        visitor_text: Callable[..., None] | None = None,
        extraction_mode: str = "plain",
        **kwargs: Any,
    ) -> str:
        """Return reading-order lines or fixed-width layout text."""
        if (
            args
            or orientations != (0, 90, 180, 270)
            or space_width != 200.0
            or visitor_operand_before is not None
            or visitor_operand_after is not None
            or visitor_text is not None
            or kwargs
        ):
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED,
                "only the extraction_mode option is supported for text extraction",
            )
        if extraction_mode not in ("plain", "layout"):
            raise ValueError('extraction_mode is "plain" or "layout"')
        return self._extract_text(layout=extraction_mode == "layout")


def _check_expand(expand: bool) -> None:
    if expand:
        raise PdfUnsupportedError(
            PdfEditErrorCategory.UNSUPPORTED, "expanding the page is unsupported"
        )


def _transformation_matrix(ctm: Sequence[float]) -> list[float]:
    matrix = [float(value) for value in getattr(ctm, "ctm", ctm)]
    if len(matrix) != 6:
        raise ValueError("a transformation matrix has six entries")
    return matrix


class PdfEditablePage(PdfPage):
    """A page of a writer that supports pypdf-style in-place changes."""

    __slots__ = ()

    def _edit(self, operation: str, **arguments: Any) -> None:
        """Call the editor's page operation on this page's current number."""
        page_no = self._checked_index() + 1
        with _native_errors():
            getattr(self._editor, operation)(page_no=page_no, **arguments)

    def rotate(self, angle: int) -> PdfEditablePage:
        """Rotate clockwise by `angle` degrees (a multiple of 90), on top of
        the page's current rotation."""
        self._edit("rotate_page", angle=angle)
        return self

    def merge_page(
        self, page2: _PageView, expand: bool = False, over: bool = True
    ) -> None:
        """Overlay another page, or underlay it with `over=False`."""
        self.merge_transformed_page(page2, (1.0, 0.0, 0.0, 1.0, 0.0, 0.0), over, expand)

    def _overlay(
        self,
        page: _PageView,
        over: bool,
        fit: bool,
        ctm: Sequence[float],
        *,
        crop: bool = False,
        expand: bool = False,
    ) -> None:
        matrix = _transformation_matrix(ctm)
        self._edit(
            "overlay_page",
            source_page=page._live(),
            over=over,
            fit=fit,
            ctm=None if fit else matrix,
            crop=crop,
            expand=expand,
        )

    def merge_transformed_page(
        self,
        page2: _PageView,
        ctm: Sequence[float],
        over: bool = True,
        expand: bool = False,
    ) -> None:
        """Merge a page after applying the given affine transformation."""
        self._overlay(page2, over, False, ctm, crop=True, expand=expand)

    def merge_scaled_page(
        self, page2: _PageView, scale: float, over: bool = True, expand: bool = False
    ) -> None:
        """Merge a page after scaling it about the origin."""
        self.merge_transformed_page(
            page2, (scale, 0.0, 0.0, scale, 0.0, 0.0), over, expand
        )

    def merge_translated_page(
        self,
        page2: _PageView,
        tx: float,
        ty: float,
        over: bool = True,
        expand: bool = False,
    ) -> None:
        """Merge a page after moving it by `(tx, ty)`."""
        self.merge_transformed_page(page2, (1.0, 0.0, 0.0, 1.0, tx, ty), over, expand)

    def merge_rotated_page(
        self, page2: _PageView, rotation: float, over: bool = True, expand: bool = False
    ) -> None:
        """Merge a page after turning it counter-clockwise about the origin."""
        angle = math.radians(rotation)
        cos, sin = math.cos(angle), math.sin(angle)
        self.merge_transformed_page(
            page2, (cos, sin, -sin, cos, 0.0, 0.0), over, expand
        )

    def _draw_text(
        self,
        text: str,
        x: float,
        y: float,
        *,
        size: float = 12,
        font: str = "Helvetica",
        color: Sequence[float] | str = (0, 0, 0),
    ) -> PdfEditablePage:
        """Draw `text` on the page, its first baseline starting at (x, y).

        `font` is one of `STANDARD_FONTS`, which every viewer has, so nothing
        is embedded. Those fonts hold Latin text (WinAnsiEncoding); other
        characters raise `PdfUnsupportedError`. A newline starts a new line
        1.2 x `size` lower. `color` is (r, g, b) in 0..1, or "#rrggbb".
        """
        self._edit(
            "draw_text",
            text=text,
            x=float(x),
            y=float(y),
            size=float(size),
            font=font,
            color=_color(color),
        )
        return self

    def transfer_rotation_to_content(self) -> None:
        """Turn the page's rotation into a rotation of its content, boxes and
        annotations. The page looks the same and `rotation` becomes 0."""
        self._edit("transfer_page_rotation_to_content")

    def add_transformation(self, ctm: Sequence[float], expand: bool = False) -> None:
        """Apply the matrix `(a, b, c, d, e, f)` to the page's content and
        annotations. The page boundaries are not changed."""
        _check_expand(expand)
        self._edit("transform_page", ctm=_transformation_matrix(ctm))

    def scale(self, sx: float, sy: float) -> None:
        """Scale the page by `sx` horizontally and `sy` vertically: its
        content, its annotations and all of its boundaries."""
        self._edit("scale_page", sx=float(sx), sy=float(sy))

    def scale_by(self, factor: float) -> None:
        """Scale the page by the same factor in both directions."""
        self.scale(factor, factor)

    def scale_to(self, width: float, height: float) -> None:
        """Scale the page so that its media box gets the given size."""
        box = self.mediabox
        if not (box.width > 0 and box.height > 0):
            raise PdfEditError(
                PdfEditErrorCategory.INVALID_EDIT, "the page has an empty media box"
            )
        self.scale(width / box.width, height / box.height)

    def _set_box(self, name: str, box: Sequence[float]) -> None:
        left, bottom, right, top = (float(value) for value in box)
        self._edit("set_page_box", box=name, bounds=[left, bottom, right, top])

    # The setters repeat the getters because a property is one object: a
    # subclass cannot add only the setter to an inherited read-only property.

    @property
    def rotation(self) -> int:
        return self._read("rotation")

    @rotation.setter
    def rotation(self, angle: int) -> None:
        self._edit("set_page_rotation", angle=angle)

    @property
    def mediabox(self) -> PdfBox:
        return _box(self._read("mediabox"))

    @mediabox.setter
    def mediabox(self, box: Sequence[float]) -> None:
        self._set_box("media", box)

    @property
    def cropbox(self) -> PdfBox:
        return _box(self._read("cropbox"))

    @cropbox.setter
    def cropbox(self, box: Sequence[float]) -> None:
        self._set_box("crop", box)

    @property
    def bleedbox(self) -> PdfBox:
        return _box(self._read("bleedbox"))

    @bleedbox.setter
    def bleedbox(self, box: Sequence[float]) -> None:
        self._set_box("bleed", box)

    @property
    def trimbox(self) -> PdfBox:
        return _box(self._read("trimbox"))

    @trimbox.setter
    def trimbox(self, box: Sequence[float]) -> None:
        self._set_box("trim", box)

    @property
    def artbox(self) -> PdfBox:
        return _box(self._read("artbox"))

    @artbox.setter
    def artbox(self, box: Sequence[float]) -> None:
        self._set_box("art", box)


class PdfPages(Sequence[PdfPage]):
    """The pages of a document: zero-based, with negative indices and slices.

    On a writer, `del pages[i]` removes a page.
    """

    def __init__(self, owner: _PdfDocument):
        self._owner = owner

    def __len__(self) -> int:
        with _native_errors():
            return self._owner._native.page_count()

    def _resolve(self, index: int, count: int) -> int:
        resolved = index + count if index < 0 else index
        if not 0 <= resolved < count:
            raise IndexError(f"page index {index} out of range for {count} pages")
        return resolved

    @overload
    def __getitem__(self, index: int) -> PdfPage: ...

    @overload
    def __getitem__(self, index: slice) -> list[PdfPage]: ...

    def __getitem__(self, index: int | slice) -> PdfPage | list[PdfPage]:
        count = len(self)
        if isinstance(index, slice):
            # One view per index (b23): each checks the page list itself.
            return [self._owner._view(i) for i in range(*index.indices(count))]
        return self._owner._view(self._resolve(index, count))

    def __delitem__(self, index: int) -> None:
        if not isinstance(self._owner, _PdfEditing):
            raise TypeError(f"{type(self._owner).__name__} is read-only")
        self._owner._remove_page(index, detach_references=False)


def _encryption(info: _native.DocumentInfo) -> dict[str, Any] | None:
    encryption = info.encryption
    if not encryption.encrypted:
        return None
    return {
        "revision": encryption.revision,
        "version": encryption.version,
        "permissions": encryption.permissions,
        "stream_method": encryption.stream_method.name,
        "string_method": encryption.string_method.name,
        "file_method": encryption.file_method.name,
    }


class _PdfDocument:
    """Opening, closing and inspection: common to reader, writer and editor."""

    _page_class: type[PdfPage] = PdfPage
    # The native open options of each public class.
    _read_only = False
    _preserve_page_labels = True

    def __init__(self, loglevel: str = "fatal"):
        # `loglevel` is accepted and ignored (b22): native logging is
        # configured once per process. An empty document until `_open`.
        self._native = _native.PdfEditor(
            preserve_page_labels=self._preserve_page_labels
        )

    def _new_editor(
        self, source: _native.Source, *, strict: bool = False
    ) -> _native.PdfEditor:
        return _native.PdfEditor(
            source=source,
            strict=strict,
            read_only=self._read_only,
            preserve_page_labels=self._preserve_page_labels,
        )

    @staticmethod
    def _source_of(
        source: Any, password: str | bytes | None
    ) -> tuple[_native.Source, str]:
        """A native source and the key load errors name it by."""
        if isinstance(source, _PdfDocument):
            with _native_errors():
                return source._native.source(), repr(source)
        if isinstance(source, (str, os.PathLike)):
            key = os.fspath(source)
            with _load_errors(key, password):
                return _native.Source.from_file(key, password), key
        if isinstance(source, (bytes, bytearray, memoryview)):
            with _load_errors("<bytes>", password):
                return _native.Source.from_bytes(bytes(source), password), "<bytes>"
        if hasattr(source, "read"):
            # The stream stays the caller's: it is read, never closed.
            key = str(getattr(source, "name", "<stream>"))
            if hasattr(source, "seek") and source.seekable():
                source.seek(0)
            with _load_errors(key, password):
                return _native.Source.from_bytes(bytes(source.read()), password), key
        raise TypeError(
            f"cannot open a PDF from {type(source).__name__}: expected a path, "
            "bytes, a binary stream, or a PdfReader/PdfWriter/PdfEditor"
        )

    def _open(
        self, source: Any, password: str | bytes | None, *, strict: bool = False
    ) -> None:
        """Open a document in place of the current one; views taken before
        become stale (b15). Another document is opened as it is now, its
        own password ignored."""
        native_source, key = self._source_of(source, password)
        with _load_errors(key, password):
            opened = self._new_editor(native_source, strict=strict)
        previous, self._native = self._native, opened
        previous.close()

    def close(self) -> None:
        """Release the document. The object can not be used afterwards."""
        self._native.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc_info: object) -> None:
        self.close()

    def _info(self) -> _native.DocumentInfo:
        with _native_errors():
            return self._native.info()

    def _read(self, read: Callable[[_native.DocumentInfo], Any]) -> Any:
        """`read` applied to a snapshot of the document's information."""
        with self._info() as info, _native_errors():
            return read(info)

    def _view(self, index: int) -> Any:
        """A handle of the page at a valid zero-based position."""
        with _native_errors():
            return self._page_class(self, self._native.get_page(page_no=index + 1))

    @property
    def _pages(self) -> PdfPages:
        return PdfPages(self)

    def _get_page(self, page_number: int) -> PdfPage:
        """The page at a zero-based position; same as `self._pages[page_number]`."""
        return self._pages[page_number]

    def _get_page_number(self, page: _PageView) -> int:
        """The zero-based position of a page of this document."""
        if page._owner is not self:
            raise ValueError("the page belongs to another document")
        return page._checked_index()

    def _page_handle(self, page: _PageView) -> int:
        """The zero-based position of a current page handle of this document."""
        if page._owner is not self:
            raise PdfStaleHandleError(
                PdfEditErrorCategory.STALE_HANDLE,
                "the page handle belongs to another document",
            )
        return page._checked_index()

    def _get_pages_showing_field(self, name: str) -> list[PdfPage]:
        """The pages that show the form field with this fully qualified name."""
        try:
            with _native_errors(KeyError):
                views = self._native.get_pages_showing_field(name=name)
        except KeyError:
            raise KeyError(name) from None
        return [self._page_class(self, view) for view in views]

    def _form_flags(self) -> tuple[bool, bool]:
        with _native_errors():
            return self._native.has_form(), self._native.has_xfa()

    @property
    def pdf_header(self) -> str:
        """The first line of the file, for example "%PDF-1.7"."""
        return f"%PDF-{self.pdf_version}"

    @property
    def pdf_version(self) -> str:
        """The PDF version the file declares, for example "1.7"."""
        return self._read(lambda info: info.pdf_version)

    @property
    def is_encrypted(self) -> bool:
        return self.encryption is not None

    @property
    def encryption(self) -> dict[str, Any] | None:
        """The encryption parameters, or None for an unencrypted document.

        `permissions` is the raw /P flag word. The flags are reported, not
        enforced.
        """
        return self._read(_encryption)

    @property
    def metadata(self) -> dict[str, str]:
        """The document information dictionary (/Info): Title, Author, ..."""
        return self._read(lambda info: {e.key: e.value for e in info.info()})

    @property
    def xmp_metadata(self) -> str | None:
        """The XMP metadata packet, or None when the document has none."""
        return self._read(lambda info: info.xmp_text)

    @property
    def permissions(self) -> dict[str, bool] | None:
        """What the user password allows, by name, or None for an unencrypted
        document. The flags are reported, not enforced."""
        encryption = self.encryption
        if encryption is None:
            return None
        flags = encryption["permissions"]
        return {
            name: bool(flags & (1 << (bit - 1)))
            for name, bit in _PERMISSION_BITS.items()
        }

    @property
    def outline(self) -> list[dict[str, Any]]:
        """The document outline (bookmarks) as a tree: each item has "title",
        "page" (zero-based index, or None), "children" and "id"."""
        return self._outline()

    def _outline(self) -> list[dict[str, Any]]:
        return self._read(lambda info: _outline_tree(info.outline()))

    @property
    def page_layout(self) -> str | None:
        """How pages are laid out when the document opens ("/OneColumn",
        "/TwoPageLeft", ...), or None when the document does not say."""
        return self._read(lambda info: info.page_layout)

    @property
    def page_mode(self) -> str | None:
        """What a viewer shows beside the pages ("/UseOutlines",
        "/FullScreen", ...), or None when the document does not say."""
        return self._read(lambda info: info.page_mode)

    @property
    def viewer_preferences(self) -> dict[str, Any] | None:
        """The viewer preferences dictionary, keyed by PDF name."""
        text = self._read(lambda info: info.viewer_preferences)
        return None if text is None else _json(text)

    @property
    def open_destination(self) -> dict[str, Any] | None:
        """Where the document opens: "page", "kind" and "arguments", or None
        when it has no open destination."""
        return self._read(
            lambda info: next(map(_destination, info.open_destination()), None)
        )

    @property
    def page_labels(self) -> list[str]:
        """The label of every page as a viewer shows it ("i", "ii", "1",
        "A-1", ...); "1", "2", ... when the document defines none."""
        with _native_errors():
            count = self._native.page_count()
        return self._read(
            lambda info: [info.page_label(page) for page in range(1, count + 1)]
        )

    @property
    def named_destinations(self) -> dict[str, dict[str, Any]]:
        """Named destinations: name to "page", "kind" and "arguments"."""
        return self._read(
            lambda info: {
                row.name: _destination(row) for row in info.named_destinations()
            }
        )

    def _fields(self) -> dict[str, dict[str, Any]]:
        """The form fields by fully qualified name, "pages" 1-based."""
        with _native_errors():
            return _json(self._native.get_fields())

    def _get_fields(self) -> dict[str, dict[str, Any]]:
        """The form fields by fully qualified name. Each field has "kind"
        (text, checkbox, radio, choice, pushbutton, signature), "value",
        "default_value", "choices", "states", "read_only", "pages", and the
        raw "type" and "flags"."""
        return {
            name: {**field, "pages": [page - 1 for page in field["pages"]]}
            for name, field in self._fields().items()
        }

    def _get_form_text_fields(self) -> dict[str, str]:
        """The value of every text field, by fully qualified name."""
        return {
            name: field["value"]
            for name, field in self._fields().items()
            if field["kind"] == "text"
        }

    @property
    def attachment_info(self) -> list[dict[str, Any]]:
        """The embedded files: "name", "filename", "description", "size",
        "mime_type", "creation_date" and "modification_date" of each."""
        return self._read(
            lambda info: [
                {
                    "name": item.name,
                    "filename": item.filename,
                    "description": item.description,
                    "size": item.file_size,
                    "mime_type": item.mime_type,
                    "creation_date": item.creation_date,
                    "modification_date": item.modification_date,
                }
                for item in info.attachments()
            ]
        )

    def _get_attachment(self, name: str) -> bytes:
        """The content of the embedded file registered under `name`."""
        with _native_errors():
            return self._native.get_attachment(name=name)

    @property
    def attachments(self) -> dict[str, list[bytes]]:
        """The embedded files by name; each value is a list with the file's
        content, the shape pypdf uses."""
        return {
            item["name"]: [self._get_attachment(item["name"])]
            for item in self.attachment_info
        }

    @property
    def javascript(self) -> dict[str, str]:
        """The document-level scripts by name. They are data: docling-pdf
        never runs them."""
        return self._read(
            lambda info: {item.name: item.script for item in info.scripts()}
        )


class _PdfEditing(_PdfDocument):
    """Page assembly and output: common to writer and editor."""

    _page_class = PdfEditablePage

    def _source_page_count(self, source: _native.Source, key: str) -> int:
        """The page count of a document to import from."""
        with _load_errors(key, None, all_categories=False):
            return _native.page_count(source)

    def _append(
        self,
        source: Any,
        pages: Iterable[int] | None = None,
        *,
        index: int | None = None,
        password: str | bytes | None = None,
        import_outline: bool = True,
        outline_item: str | None = None,
    ) -> None:
        """Copy pages of another PDF into this document.

        `source` is a path, bytes, a binary stream, or a PdfReader, PdfWriter
        or PdfEditor. `pages` selects zero-based pages of the source (all by
        default) and may repeat or reorder them. `index` is the position the
        first copied page gets; by default pages go at the end.

        With `import_outline`, the source's bookmarks that lead to a copied
        page are added to this document's outline, pointing at the copies.
        `outline_item` adds a bookmark with that title for the first copy.
        """
        selection = None if pages is None else list(pages)
        if selection is not None and not selection:
            return
        native_source, key = self._source_of(source, password)
        before = None if index is None else self._position(index) + 1
        with _load_errors(key, password, all_categories=False):
            self._native.append(
                source=native_source,
                page_nos=None if selection is None else [p + 1 for p in selection],
                before_page_no=before,
                import_outline=import_outline,
                outline_item=outline_item,
            )

    def _add_page(self, page: _PageView) -> PdfEditablePage:
        """Append a copy of a page of any reader, writer or editor."""
        return self._insert_page(page, None)

    def _edit_result(self, view: _native.PdfEditorPage) -> PdfEditablePage:
        return PdfEditablePage(self, view)

    def _insert_page(self, page: _PageView, index: int | None = 0) -> PdfEditablePage:
        """Insert a copy of a page of any reader, writer or editor so that it
        becomes page `index`."""
        source = page._live()
        if index is None:
            with _native_errors():
                return self._edit_result(self._native.add_page(page=source))
        before = self._position(index) + 1
        with _native_errors():
            view = self._native.insert_page(page=source, before_page_no=before)
        return self._edit_result(view)

    def _position(self, index: int) -> int:
        """An insertion position: 0..len, negative counted from the end."""
        count = len(self._pages)
        position = index + count if index < 0 else index
        if not 0 <= position <= count:
            raise IndexError(f"position {index} out of range for {count} pages")
        return position

    def _add_blank_page(self, width: float, height: float) -> PdfEditablePage:
        """Add an empty page at the end. Sizes are in points (1/72 inch)."""
        return self._insert_blank_page(None, width, height)

    def _insert_blank_page(
        self, index: int | None, width: float, height: float
    ) -> PdfEditablePage:
        """Insert an empty page so that it becomes page `index`."""
        before = len(self._pages) + 1 if index is None else self._position(index) + 1
        with _native_errors():
            view = self._native.insert_blank_page(
                before_page_no=before, width=float(width), height=float(height)
            )
        return self._edit_result(view)

    def _add_image(
        self,
        image: _pdf_images.ImageSource,
        *,
        index: int | None = None,
        page_size: str | Sequence[float] | None = None,
        margin: float = 0,
        dpi: float | None = None,
    ) -> list[PdfEditablePage]:
        """Add pages showing an image: one page, or one per frame of a
        multi-page TIFF or animated GIF. Returns the pages added.

        `image` is a path, bytes, a binary stream, or a PIL image, in any
        format Pillow reads: PNG, JPEG, TIFF, GIF, BMP, WebP, ... JPEG files
        are stored as they are, without re-encoding; other formats are
        stored losslessly, transparency included.

        Without `page_size` each page is the size of its image at the
        image's resolution (`dpi`, or the resolution the file declares, or
        72: one pixel per point), plus `margin` on every side. With
        `page_size` ("A4", "Letter", "A3", "A5", "Legal", or (width, height)
        in points) the image is centered and scaled to fill the page inside
        the margin. Pages turned by the image's EXIF orientation show it
        upright.
        """
        # Checked before decoding, as always: a bad size is refused first.
        _pdf_images.page_size_of(page_size)
        pictures = [
            _native.Picture(**picture._asdict())
            for picture in _pdf_images.pictures(image)
        ]
        if not pictures:
            return []
        before = None if index is None else self._position(index) + 1
        with _native_errors(ValueError):
            views = self._native.add_images(
                pictures=pictures,
                before_page_no=before,
                page_size=page_size,
                margin=float(margin),
                dpi=dpi,
            )
        return [self._edit_result(view) for view in views]

    @classmethod
    def _from_images(
        cls,
        images: Iterable[_pdf_images.ImageSource],
        *,
        page_size: str | Sequence[float] | None = None,
        margin: float = 0,
        dpi: float | None = None,
    ) -> Any:
        """A new document with one page per image, in order. The arguments
        are those of `add_image`."""
        document = cls()
        for image in images:
            document._add_image(image, page_size=page_size, margin=margin, dpi=dpi)
        return document

    def _duplicate_page(self, index: int, to: int | None = None) -> PdfEditablePage:
        """Add a copy of the page at `index`, at position `to` or, by
        default, at the end. The copy can be edited independently."""
        count = len(self._pages)
        resolved = index + count if index < 0 else index
        before = None if to is None else self._position(to) + 1
        with _native_errors():
            view = self._native.duplicate_page(
                page_no=resolved + 1, before_page_no=before
            )
        return self._edit_result(view)

    def _remove_page(
        self,
        index: int | _PageView,
        clean: bool = False,
        *,
        detach_references: bool = True,
    ) -> None:
        """Remove the page at `index`. Existing page handles become stale."""
        if isinstance(index, _PageView):
            resolved = self._page_handle(index)
        else:
            resolved = self._page_index(index)
        with _native_errors():
            self._native.remove_page(
                page_no=resolved + 1, clean=clean, detach_references=detach_references
            )

    def _move_page(self, from_index: int, to_index: int) -> None:
        """Move a page so that it ends up at `to_index`."""
        count = len(self._pages)
        source = from_index + count if from_index < 0 else from_index
        target = to_index + count if to_index < 0 else to_index
        with _native_errors():
            self._native.move_page(page_no=source + 1, to_page_no=target + 1)

    # ---- document information ----

    def _add_metadata(self, infos: dict[str, str | None]) -> None:
        """Set entries of the document information dictionary. Keys may be
        written "Title" or "/Title"; a value of None removes the entry."""
        with _native_errors():
            self._native.add_metadata(infos=dict(infos))

    def _set_xmp_metadata(self, packet: str | bytes | None) -> None:
        """Replace the XMP metadata packet, or remove it with None."""
        with _native_errors():
            self._native.set_xmp_metadata(
                packet=bytes(packet)
                if isinstance(packet, (bytearray, memoryview))
                else packet
            )

    def _set_page_layout(self, layout: str | None) -> None:
        """Set how pages are laid out when the document opens: "/SinglePage",
        "/OneColumn", "/TwoColumnLeft", "/TwoColumnRight", "/TwoPageLeft" or
        "/TwoPageRight". None removes the setting."""
        with _native_errors():
            self._native.set_page_layout(layout=layout or None)

    def _set_page_mode(self, mode: str | None) -> None:
        """Set what a viewer shows beside the pages: "/UseNone",
        "/UseOutlines", "/UseThumbs", "/FullScreen", "/UseOC" or
        "/UseAttachments". None removes the setting."""
        with _native_errors():
            self._native.set_page_mode(mode=mode or None)

    def _set_viewer_preferences(self, preferences: dict[str, Any] | None) -> None:
        """Replace the viewer preferences, for example
        `{"/HideToolbar": True, "/Direction": "/R2L"}`. None removes them."""
        with _native_errors(ValueError):
            self._native.set_viewer_preferences(
                preferences=None if preferences is None else dict(preferences)
            )

    def _set_open_destination(self, page_number: int | None) -> None:
        """Open the document at this page, fitted to the window. None removes
        the open action."""
        page_no = None if page_number is None else self._page_index(page_number) + 1
        with _native_errors():
            self._native.set_open_destination(page_no=page_no)

    def _page_index(self, index: int) -> int:
        """An existing page: 0..len-1, negative counted from the end."""
        count = len(self._pages)
        resolved = index + count if index < 0 else index
        if not 0 <= resolved < count:
            raise IndexError(f"page index {index} out of range for {count} pages")
        return resolved

    # ---- navigation ----

    def _set_page_label(
        self,
        page_index_from: int,
        page_index_to: int,
        style: str | None = None,
        prefix: str | None = None,
        start: int | None = None,
    ) -> None:
        """Label the pages `page_index_from` .. `page_index_to` (inclusive).

        `style` is "/D" (1, 2, 3), "/R" (I, II, III), "/r" (i, ii, iii),
        "/A" (A, B, C) or "/a" (a, b, c); None gives labels made of `prefix`
        alone. `start` is the number of the first page of the range, 1 by
        default. Pages after the range keep their labels.
        """
        first, last = self._page_index(page_index_from), self._page_index(page_index_to)
        with _native_errors():
            self._native.set_page_label(
                first_page_no=first + 1,
                last_page_no=last + 1,
                style=style or None,
                prefix=prefix or None,
                start=start or 1,
            )

    def _add_named_destination(self, title: str, page_number: int) -> None:
        """Add, or replace, a named destination that opens a page."""
        page_no = self._page_index(page_number) + 1
        with _native_errors():
            self._native.add_named_destination(title=title, page_no=page_no)

    def _add_outline_item(
        self,
        title: str,
        page_number: int | _PageView | None,
        parent: int | None = None,
        *,
        before: int | None = None,
        url: str | None = None,
        left: float | None = None,
        top: float | None = None,
        zoom: float | None = None,
        color: Sequence[float] | str | None = None,
        bold: bool = False,
        italic: bool = False,
        is_open: bool = True,
    ) -> int:
        """Add a bookmark. Returns its id, which `parent` and the other
        outline methods take.

        The bookmark opens `page_number`, fitted to the window; with `left`,
        `top` or `zoom` it opens at that position and magnification instead
        (None keeps what the viewer has). With `url` it opens a web address;
        with neither it is a heading without a target. It becomes the last
        child of `parent`, or the last top-level item.

        `color` is (r, g, b) in 0..1 or "#rrggbb"; `is_open=False` shows the
        bookmark with its children folded away.
        """
        if isinstance(page_number, _PageView):
            page_number = self._page_handle(page_number)
        position = None if before is None else self._sibling_index(parent, before)
        target = self._outline_target(page_number, url, left, top, zoom)
        with _native_errors(typed_spec=True):
            item = self._native.add_outline_item(
                title=title,
                parent=parent or None,
                color=_color(color),
                bold=bool(bold),
                italic=bool(italic),
                is_open=bool(is_open),
                **{"page_no": None, **target},
            )
            if position is not None:
                self._native.move_outline_item(
                    item_id=item, parent=parent or None, index=position
                )
        return item

    def _sibling_index(self, parent: int | None, before: int) -> int:
        """The position of bookmark `before` among the children of `parent`."""

        def children(items: list[dict[str, Any]]) -> list[dict[str, Any]] | None:
            for node in items:
                if node["id"] == parent:
                    return node["children"]
                found = children(node["children"])
                if found is not None:
                    return found
            return None

        tree = self._outline()
        siblings = tree if not parent else children(tree) or []
        for index, node in enumerate(siblings):
            if node["id"] == before:
                return index
        raise PdfEditError(
            PdfEditErrorCategory.INVALID_EDIT,
            "before must be a bookmark with the same parent",
        )

    def _outline_target(
        self,
        page_number: Any,
        url: Any,
        left: Any,
        top: Any,
        zoom: Any,
    ) -> dict[str, Any]:
        """The target keywords of the native outline calls. A page or a URL
        becomes the target; when either was given as None, the target is
        removed."""
        positioned = any(value not in (None, _UNSET) for value in (left, top, zoom))

        if url not in (None, _UNSET) and page_number not in (None, _UNSET):
            raise ValueError("a bookmark opens a page or a URL, not both")
        if positioned and page_number in (None, _UNSET):
            raise ValueError("left, top and zoom need a page_number")

        target: dict[str, Any] = {}
        if url not in (None, _UNSET):
            target["url"] = url
        elif page_number not in (None, _UNSET):
            target["page_no"] = self._page_index(page_number) + 1
            if positioned:
                for key, value in (("left", left), ("top", top), ("zoom", zoom)):
                    target[key] = None if value is _UNSET else value
        elif page_number is not _UNSET or url is not _UNSET:
            target["page_no"] = None
        return target

    def _update_outline_item(
        self,
        item_id: int,
        *,
        title: str = _UNSET,
        page_number: int | None = _UNSET,
        url: str | None = _UNSET,
        left: float | None = _UNSET,
        top: float | None = _UNSET,
        zoom: float | None = _UNSET,
        color: Sequence[float] | str | None = _UNSET,
        bold: bool = _UNSET,
        italic: bool = _UNSET,
        is_open: bool = _UNSET,
    ) -> None:
        """Change a bookmark. Only the arguments given change; `page_number`
        or `url` replaces the target, and None for both removes it. `color`
        None goes back to the viewer's default."""
        # A keyword left out is "not given" to the native call.
        changes: dict[str, Any] = {}
        if title is not _UNSET:
            changes["title"] = title
        if page_number is not _UNSET or url is not _UNSET:
            changes.update(self._outline_target(page_number, url, left, top, zoom))
        elif any(value is not _UNSET for value in (left, top, zoom)):
            raise ValueError("left, top and zoom need a page_number")
        if color is not _UNSET:
            changes["color"] = _color(color)
        if bold is not _UNSET:
            changes["bold"] = bool(bold)
        if italic is not _UNSET:
            changes["italic"] = bool(italic)
        if is_open is not _UNSET:
            changes["is_open"] = bool(is_open)

        with _native_errors(typed_spec=True):
            self._native.update_outline_item(item_id=item_id, **changes)

    def _remove_outline_item(self, item_id: int) -> None:
        """Remove a bookmark and every bookmark below it."""
        with _native_errors():
            self._native.remove_outline_item(item_id=item_id)

    def _move_outline_item(
        self, item_id: int, parent: int | None = None, index: int | None = None
    ) -> None:
        """Move a bookmark below `parent` (None: the top level), at position
        `index` among its new siblings (None: last). Its children move with
        it."""
        with _native_errors():
            self._native.move_outline_item(
                item_id=item_id, parent=parent or None, index=index
            )

    def _clear_outline(self) -> None:
        """Remove every bookmark."""
        with _native_errors():
            self._native.clear_outline()

    def _add_table_of_contents(
        self,
        index: int = 0,
        *,
        title: str = "Contents",
        font: str = "Helvetica",
        size: float = 11,
        max_depth: int | None = None,
        page_size: str | Sequence[float] | None = None,
    ) -> list[PdfEditablePage]:
        """Insert contents pages, made from the outline, at `index`.

        Every bookmark becomes a line, indented by its depth, with the label
        of the page it opens on the right; the whole line is a link to that
        page. Bookmarks deeper than `max_depth` (0: top level only) are left
        out. The pages take the size of the page they are inserted in front
        of, or `page_size` ("A4", "Letter", or (width, height) in points).
        Returns the pages added; none when the document has no outline.

        Text is drawn in a standard font; characters it cannot show become
        "?". Long titles are shortened to fit, by an estimate of the font's
        average character width.
        """
        before = self._position(index) + 1
        with _native_errors(ValueError):
            views = self._native.add_table_of_contents(
                before_page_no=before,
                title=title,
                font=font,
                size=size,
                max_depth=max_depth,
                page_size=page_size,
            )
        return [self._edit_result(view) for view in views]

    @staticmethod
    def _outline_entries(
        items: list[dict[str, Any]], depth: int
    ) -> list[tuple[int, str, int | None]]:
        result: list[tuple[int, str, int | None]] = []
        for item in items:
            result.append((depth, item["title"], item["page"]))
            result.extend(_PdfEditing._outline_entries(item["children"], depth + 1))
        return result

    # ---- forms ----

    def _update_form_field_values(
        self, fields: dict[str, str | bool], *, flatten: bool = False
    ) -> int:
        """Fill in form fields, by fully qualified name; a partial name works
        when only one field has it.

        Text and choice fields take a string. A checkbox takes True, False,
        or one of its states; a radio group takes the state to select
        ("/Choice1", or "Choice1"), or "/Off". Values the appearance font
        cannot display are stored for the viewer to render.

        With `flatten`, the widgets become page content and other annotations
        are preserved. Returns the number of fields set.
        """
        values = {
            name: value if isinstance(value, bool) else str(value)
            for name, value in fields.items()
        }
        with _native_errors():
            return self._native.update_form_field_values(fields=values, flatten=flatten)

    def _add_field(self, kind: str, page_number: int, **spec: Any) -> None:
        page_no = self._page_index(page_number) + 1
        with _native_errors(typed_spec=True):
            getattr(self._native, f"add_{kind}")(page_no=page_no, **spec)

    def _add_text_field(
        self,
        page_number: int,
        name: str,
        rect: Sequence[float],
        value: str | None = None,
        *,
        multiline: bool = False,
        font_size: float = 12,
        read_only: bool = False,
        required: bool = False,
        tooltip: str | None = None,
    ) -> None:
        """Add a text field over `rect` (left, bottom, right, top) on a page.

        `name` must be new in the form and contain no period. The field is
        drawn with a thin frame and its value in Helvetica, so it shows in
        every viewer.
        """
        self._add_field(
            "text_field",
            page_number,
            name=name,
            rect=_rect(rect),
            value=value,
            multiline=bool(multiline),
            font_size=float(font_size),
            read_only=bool(read_only),
            required=bool(required),
            tooltip=tooltip,
        )

    def _add_checkbox(
        self,
        page_number: int,
        name: str,
        rect: Sequence[float],
        checked: bool = False,
        *,
        read_only: bool = False,
        required: bool = False,
        tooltip: str | None = None,
    ) -> None:
        """Add a checkbox over `rect`. Its on state is "/Yes"."""
        self._add_field(
            "checkbox",
            page_number,
            name=name,
            rect=_rect(rect),
            checked=bool(checked),
            read_only=bool(read_only),
            required=bool(required),
            tooltip=tooltip,
        )

    def _add_choice_field(
        self,
        page_number: int,
        name: str,
        rect: Sequence[float],
        options: Sequence[str],
        value: str | None = None,
        *,
        editable: bool = False,
        font_size: float = 12,
        read_only: bool = False,
        required: bool = False,
        tooltip: str | None = None,
    ) -> None:
        """Add a drop-down list over `rect`. `value` must be one of `options`
        unless `editable` lets the user type a value of their own."""
        self._add_field(
            "choice_field",
            page_number,
            name=name,
            rect=_rect(rect),
            options=list(options),
            value=value,
            editable=bool(editable),
            font_size=float(font_size),
            read_only=bool(read_only),
            required=bool(required),
            tooltip=tooltip,
        )

    def _add_radio_group(
        self,
        page_number: int,
        name: str,
        buttons: dict[str, Sequence[float]],
        selected: str | None = None,
        *,
        read_only: bool = False,
        required: bool = False,
        tooltip: str | None = None,
    ) -> None:
        """Add a group of radio buttons: `buttons` maps each button's state
        name to its rectangle. At most one button is on; `selected` names it.
        """
        self._add_field(
            "radio_group",
            page_number,
            name=name,
            buttons={state: _rect(rect) for state, rect in buttons.items()},
            selected=selected,
            read_only=bool(read_only),
            required=bool(required),
            tooltip=tooltip,
        )

    def _add_signature_field(
        self,
        page_number: int,
        name: str,
        rect: Sequence[float],
        *,
        required: bool = False,
        tooltip: str | None = None,
    ) -> None:
        """Add an empty signature field over `rect`, for a signing
        application to fill. docling-pdf does not sign."""
        self._add_field(
            "signature_field",
            page_number,
            name=name,
            rect=_rect(rect),
            required=bool(required),
            tooltip=tooltip,
        )

    def _update_form_field(
        self,
        name: str,
        *,
        new_name: str = _UNSET,
        rect: Sequence[float] = _UNSET,
        read_only: bool = _UNSET,
        required: bool = _UNSET,
        tooltip: str | None = _UNSET,
        options: Sequence[str] = _UNSET,
    ) -> None:
        """Change a form field. Only the arguments given change.

        `new_name` renames the field (its last name part). `rect` moves or
        resizes a field that has one widget. `tooltip` None removes it.
        `options` replaces the entries of a choice field.
        """
        # A keyword left out is "not given" to the native call.
        changes: dict[str, Any] = {}
        if new_name is not _UNSET:
            changes["new_name"] = new_name
        if rect is not _UNSET:
            changes["rect"] = _rect(rect)
        if read_only is not _UNSET:
            changes["read_only"] = bool(read_only)
        if required is not _UNSET:
            changes["required"] = bool(required)
        if tooltip is not _UNSET:
            changes["tooltip"] = tooltip
        if options is not _UNSET:
            changes["options"] = list(options)
        with _native_errors(typed_spec=True):
            self._native.update_form_field(name=name, **changes)

    def _remove_form_field(self, name: str) -> None:
        """Remove a form field, and its widgets from the pages."""
        with _native_errors():
            self._native.remove_form_field(name=name)

    def _set_need_appearances_writer(self, state: bool = True) -> None:
        """Set the form's NeedAppearances flag, which asks a viewer to build
        the field appearances itself."""
        with _native_errors():
            self._native.set_need_appearances_writer(state=bool(state))

    def _flatten_annotations(self) -> None:
        """Draw every visible annotation, form fields included, into its
        page and remove the annotations. Values stay visible; the document
        is no longer interactive."""
        with _native_errors():
            self._native.flatten_annotations()

    # ---- annotations ----

    def _add_annotation(
        self,
        page_number: int | _PageView,
        annotation: dict[str, Any],
        *,
        report_annotation: bool = False,
    ) -> dict[str, Any] | None:
        """Add an annotation to a page, given as a dictionary keyed by PDF
        name, for example
        `{"/Subtype": "/Text", "/Rect": [50, 700, 70, 720], "/Contents": "Note"}`.
        "/Subtype" and "/Rect" are required."""
        if isinstance(page_number, _PageView):
            index = self._page_handle(page_number)
        else:
            index = self._page_index(page_number)
        with _native_errors(ValueError):
            text = self._native.add_annotation(
                page_no=index + 1, annotation=dict(annotation)
            )
        return _zero_based_target(_json(text)) if report_annotation else None

    def _add_uri(
        self,
        page_number: int,
        uri: str,
        rect: Sequence[float],
        border: Sequence[float] | None = None,
    ) -> None:
        """Add a link over `rect` (left, bottom, right, top) that opens a
        URL. Without `border` the link has no visible frame."""
        self._add_annotation(
            page_number,
            {
                "/Subtype": "/Link",
                "/Rect": [float(value) for value in rect],
                "/Border": list(border) if border is not None else [0, 0, 0],
                "/A": {"/Type": "/Action", "/S": "/URI", "/URI": uri},
            },
        )

    def _add_link(
        self, page_number: int, rect: Sequence[float], target_page_number: int
    ) -> None:
        """Add a link over `rect` that jumps to another page of this
        document."""
        page_no = self._page_index(page_number) + 1
        target_page_no = self._page_index(target_page_number) + 1
        with _native_errors():
            self._native.add_link(
                page_no=page_no,
                rect=[float(value) for value in rect],
                target_page_no=target_page_no,
            )

    def _remove_annotations(self, subtypes: Iterable[str] | str | None = None) -> int:
        """Remove annotations from every page: those of the given subtypes
        ("/Link", "/Highlight", ...), or with None all of them except form
        fields. Naming "/Widget" removes form fields too. Returns the number
        removed."""
        if isinstance(subtypes, str):
            subtypes = [subtypes]
        selected = {s if s.startswith("/") else "/" + s for s in subtypes or ()}

        with _native_errors():
            return self._native.remove_annotations(subtypes=sorted(selected) or None)

    def _remove_links(self) -> int:
        """Remove every link annotation. Returns the number removed."""
        return self._remove_annotations("/Link")

    # ---- attachments and scripts ----

    def _add_attachment(
        self,
        filename: str,
        data: str | bytes,
        *,
        description: str | None = None,
        mime_type: str | None = None,
    ) -> None:
        """Embed a file in the document. An attachment of the same name is
        replaced."""
        content = data.encode("utf-8") if isinstance(data, str) else bytes(data)
        with _native_errors():
            self._native.add_attachment(
                filename=filename,
                data=content,
                description=description or None,
                mime_type=mime_type or None,
            )

    def _remove_attachment(self, name: str) -> bool:
        """Remove an embedded file. Returns False if there was none."""
        with _native_errors():
            return self._native.remove_attachment(name=name)

    def _add_js(self, javascript: str, name: str | None = None) -> None:
        """Add a document-level script, which a viewer runs when it opens
        the document. docling-pdf stores the script and never runs it."""
        with _native_errors():
            self._native.add_js(javascript=javascript, name=name)

    def _remove_javascript(self) -> int:
        """Remove the document-level scripts and scripted document actions.
        Returns the number of entries removed."""
        with _native_errors():
            return self._native.remove_javascript()

    # ---- output ----

    def _encrypt(
        self,
        user_password: str | bytes,
        owner_password: str | bytes | None = None,
        *,
        algorithm: str = "AES-256",
        allow_print: bool | str = True,
        allow_modify: bool = True,
        allow_extract: bool = True,
        allow_annotate: bool = True,
        allow_fill_forms: bool = True,
        allow_accessibility: bool = True,
        allow_assemble: bool = True,
    ) -> None:
        """Protect everything written from now on with a password.

        The Editor defaults to AES-256. Earlier revisions are available for
        compatibility. Text is encoded for the selected revision. Pass
        bytes to use an already encoded password. An empty user password
        permits opening the document without credentials.

        The `allow_*` arguments say what someone who opens the document with
        the user password may do. `allow_print` is True, False, or "low" for
        low-resolution printing only. Viewers honor these flags; they are
        not access control.

        Without this call the output is unencrypted, even when the source was
        encrypted.
        """
        if allow_print == "low":
            print_level = 1
        elif isinstance(allow_print, bool):
            print_level = 0 if allow_print else 2
        else:
            raise ValueError('allow_print is True, False or "low"')

        if algorithm not in _ALGORITHMS:
            raise PdfEditError(
                PdfEditErrorCategory.INVALID_EDIT,
                f"unknown encryption algorithm {algorithm!r}; expected one of "
                + ", ".join(_ALGORITHMS),
            )
        permissions = _permission_flags(
            print_level,
            {
                "modify": allow_modify,
                "extract": allow_extract,
                "annotate": allow_annotate,
                "fill_forms": allow_fill_forms,
                "accessibility": allow_accessibility,
                "assemble": allow_assemble,
            },
        )
        with _native_errors(ValueError):
            self._native.encrypt(
                user_password=user_password,
                owner_password=owner_password,
                algorithm=_ALGORITHMS[algorithm],
                permissions=permissions,
            )

    def _set_output_options(
        self,
        *,
        compress_streams: bool = True,
        object_streams: str = "preserve",
        linearize: bool = False,
    ) -> None:
        """Choose how the file is written.

        `compress_streams` compresses streams that are stored uncompressed.
        `object_streams` is "preserve", "generate" (pack objects into
        compressed object streams: smaller files) or "disable" (larger, and
        readable by PDF 1.4 software). `linearize` orders the file so a
        viewer can show the first page before the rest has arrived.
        """
        with _native_errors():
            self._native.set_output_options(
                compress_streams=compress_streams,
                object_streams=object_streams,
                linearize=linearize,
            )

    def _remove_encryption(self) -> None:
        """Undo `encrypt`: write unencrypted output again."""
        with _native_errors():
            self._native.remove_encryption()

    def _to_bytes(self) -> bytes:
        """The document serialized as a complete PDF file."""
        with _native_errors():
            return bytes(self._native.to_bytes())

    def _write(self, target: str | os.PathLike[str] | BinaryIO) -> FileIO | None:
        """Write the document to a path or a binary stream.

        A path is written through a temporary sibling file that replaces the
        target once complete. Binary streams remain open.
        """
        if isinstance(target, (str, os.PathLike)):
            if not os.fspath(target):
                # Native refuses an empty path as an argument; the public API
                # has always reported it as a write error (L122 (1)).
                raise PdfWriteError(
                    PdfEditErrorCategory.WRITE, "the output path is empty"
                )
            with _native_errors():
                self._native.write_to_path(path=target)
            # A closed file object named after the target, as pypdf returns.
            result = FileIO(os.devnull, "wb")
            result.name = os.fspath(target)
            result.close()
            return result
        elif hasattr(target, "write"):
            write_all(target, self._to_bytes())
            return None
        else:
            raise TypeError(
                f"cannot write a PDF to {type(target).__name__}: "
                "expected a path or a binary stream"
            )
