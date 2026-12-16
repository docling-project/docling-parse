"""pypdf-shaped pages over the page views of the public `PdfEditor`.

A page wraps a `PdfEditorPage` (`_pdf_editor_page`, the name the editor
accepts a wrapped page by) and the reader or writer it belongs to. The view
refuses a stale use (pages inserted, removed or moved since it was taken, or
the document closed) with `StaleHandleError` (`ClosedError`). A call that needs the page
number reads it from the view and then calls the editor with it: two locked
calls, so a page-list change by another thread between them is not detected
(the spec's time-of-check gap, b20).
"""

from __future__ import annotations

import json
import math
import os
from collections.abc import Callable, Sequence
from typing import Any, NamedTuple, overload

from docling_pdf import (
    ClosedError,
    ColorModel,
    ImageFormat,
    InvalidEditError,
    PageBox,
    PdfEditorPage,
    Rect,
    TextMode,
    UnsupportedError,
)
from docling_pdf._pillow import require

_IDENTITY = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)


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


def box(rect: Rect) -> PdfBox:
    return PdfBox(rect.x0, rect.y0, rect.x1, rect.y1)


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

        require("to_pil()")
        from PIL import Image

        if self.format in ("jpeg", "jp2"):
            return Image.open(BytesIO(self.data))
        if self.format == "raw":
            return Image.frombytes(self.mode, (self.width, self.height), self.data)
        raise UnsupportedError(f"cannot build a PIL image from {self.format} data")


_IMAGE_FORMATS = {
    ImageFormat.jpeg: "jpeg",
    ImageFormat.jpx: "jp2",
    ImageFormat.jbig2: "jbig2",
    ImageFormat.ccitt: "raw",  # as the shim always said (L82 D5)
    ImageFormat.raw: "raw",
}
_IMAGE_MODES = {
    ColorModel.gray: "L",
    ColorModel.rgb: "RGB",
    ColorModel.cmyk: "CMYK",
    ColorModel.bilevel: "1",
    ColorModel.other: "RGB",  # as the shim always said (L82 D5)
}


def zero_based_target(target: dict[str, Any]) -> dict[str, Any]:
    """The editor's one-based "page" of a target as pypdf's zero-based index."""
    page = target.get("page")
    return {**target, "page": page - 1} if page is not None else target


def compat_annotation(item: dict[str, Any]) -> dict[str, Any]:
    """An editor annotation as the shim has always shown it: without the editor's "index" (5c part 2)."""
    item.pop("index", None)
    return zero_based_target(item)


def transformation_matrix(ctm: Any) -> list[float]:
    """Six numbers, from a sequence or a pypdf `Transformation` (`.ctm`)."""
    matrix = [float(value) for value in getattr(ctm, "ctm", ctm)]
    if len(matrix) != 6:
        raise ValueError("a transformation matrix has six entries")
    return matrix


class PdfPage:
    """A read-only page on the pypdf migration API."""

    __slots__ = ("_compat_owner", "_pdf_editor_page")

    def __init__(self, owner: Any, view: PdfEditorPage):
        self._compat_owner = owner
        self._pdf_editor_page = view

    def __repr__(self) -> str:
        try:
            return f"{type(self).__name__}(index={self.index})"
        except Exception:
            return f"{type(self).__name__}(stale)"

    @property
    def _compat_view(self) -> PdfEditorPage:
        """The native view, while the document is open."""
        if self._compat_owner._pdf_editor.is_closed:
            raise ClosedError("the document is closed")
        return self._pdf_editor_page

    @property
    def _compat_page_no(self) -> int:
        """The view's one-based page number: the one translation to the editor."""
        return self._compat_view.page_no

    @property
    def index(self) -> int:
        """Zero-based position of the page in its document."""
        return self._compat_page_no - 1

    @property
    def page_number(self) -> int:
        """Same as `index`: the zero-based position, under pypdf's name."""
        return self.index

    @property
    def mediabox(self) -> PdfBox:
        return box(self._compat_view.mediabox)

    @property
    def cropbox(self) -> PdfBox:
        return box(self._compat_view.cropbox)

    @property
    def bleedbox(self) -> PdfBox:
        return box(self._compat_view.bleedbox)

    @property
    def trimbox(self) -> PdfBox:
        return box(self._compat_view.trimbox)

    @property
    def artbox(self) -> PdfBox:
        return box(self._compat_view.artbox)

    @property
    def rotation(self) -> int:
        """Clockwise display rotation in degrees: 0, 90, 180 or 270."""
        return self._compat_view.rotation

    @property
    def user_unit(self) -> float:
        """Size of one user space unit in 1/72 inch; 1.0 unless the page says otherwise."""
        return self._compat_view.user_unit

    @property
    def annotations(self) -> list[dict[str, Any]]:
        """The page's annotations, one dictionary each, keyed by PDF name
        ("/Subtype", "/Rect", "/Contents", ...). A link into the document
        also has "page", the zero-based index of its target."""
        return [
            compat_annotation(item)
            for item in json.loads(self._compat_view.annotations)
        ]

    def _compat_decoded(self, **options: Any) -> Any:
        return self._compat_owner._pdf_editor.page(self._compat_page_no, **options)

    @property
    def images(self) -> list[PdfImage]:
        """The images the page draws, in drawing order. Decodes the page."""
        with self._compat_decoded(keep_shapes=False, keep_image_bytes=True) as page:
            return [
                PdfImage(
                    name=image.name,
                    bbox=box(image.box),
                    width=image.width,
                    height=image.height,
                    format=_IMAGE_FORMATS[image.format],
                    mode=_IMAGE_MODES[image.color_model],
                    data=bytes(image.bytes),
                )
                for image in page.encoded_images()
            ]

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
            raise UnsupportedError(
                "only the extraction_mode option is supported for text extraction"
            )
        if extraction_mode not in ("plain", "layout"):
            raise ValueError('extraction_mode is "plain" or "layout"')
        layout = extraction_mode == "layout"
        # Text only, as the shim has always decoded for this call.
        with self._compat_decoded(
            keep_shapes=False, keep_bitmaps=False, create_word_cells=layout
        ) as page:
            return page.text(TextMode.layout if layout else TextMode.plain)


class PdfEditablePage(PdfPage):
    """A page of a writer that supports pypdf-style in-place changes."""

    __slots__ = ()

    @property
    def _compat_editor(self) -> Any:
        return self._compat_owner._pdf_editor

    def rotate(self, angle: int) -> PdfEditablePage:
        """Rotate clockwise by `angle` degrees (a multiple of 90), on top of
        the page's current rotation."""
        self._compat_editor.rotate_page(self._compat_page_no, angle=angle)
        return self

    def merge_page(self, page2: Any, expand: bool = False, over: bool = True) -> None:
        """Overlay another page, or underlay it with `over=False`."""
        self.merge_transformed_page(page2, _IDENTITY, over, expand)

    def merge_transformed_page(
        self,
        page2: Any,
        ctm: Sequence[float],
        over: bool = True,
        expand: bool = False,
    ) -> None:
        """Merge a page after applying the given affine transformation."""
        matrix = transformation_matrix(ctm)
        self._compat_editor.overlay_page(
            self._compat_page_no,
            source_page=getattr(page2, "_compat_view", page2),
            over=over,
            ctm=matrix,
            crop=True,
            expand=expand,
        )

    def merge_scaled_page(
        self, page2: Any, scale: float, over: bool = True, expand: bool = False
    ) -> None:
        """Merge a page after scaling it about the origin."""
        self.merge_transformed_page(
            page2, (scale, 0.0, 0.0, scale, 0.0, 0.0), over, expand
        )

    def merge_translated_page(
        self,
        page2: Any,
        tx: float,
        ty: float,
        over: bool = True,
        expand: bool = False,
    ) -> None:
        """Merge a page after moving it by `(tx, ty)`."""
        self.merge_transformed_page(page2, (1.0, 0.0, 0.0, 1.0, tx, ty), over, expand)

    def merge_rotated_page(
        self, page2: Any, rotation: float, over: bool = True, expand: bool = False
    ) -> None:
        """Merge a page after turning it counter-clockwise about the origin."""
        angle = math.radians(rotation)
        cos, sin = math.cos(angle), math.sin(angle)
        self.merge_transformed_page(
            page2, (cos, sin, -sin, cos, 0.0, 0.0), over, expand
        )

    def transfer_rotation_to_content(self) -> None:
        """Turn the page's rotation into a rotation of its content, boxes and
        annotations. The page looks the same and `rotation` becomes 0."""
        self._compat_editor.transfer_page_rotation_to_content(self._compat_page_no)

    def add_transformation(self, ctm: Sequence[float], expand: bool = False) -> None:
        """Apply the matrix `(a, b, c, d, e, f)` to the page's content and
        annotations. The page boundaries are not changed."""
        if expand:
            raise UnsupportedError("expanding the page is unsupported")
        self._compat_editor.transform_page(
            self._compat_page_no, ctm=transformation_matrix(ctm)
        )

    def scale(self, sx: float, sy: float) -> None:
        """Scale the page by `sx` horizontally and `sy` vertically: its
        content, its annotations and all of its boundaries."""
        self._compat_editor.scale_page(self._compat_page_no, sx=float(sx), sy=float(sy))

    def scale_by(self, factor: float) -> None:
        """Scale the page by the same factor in both directions."""
        self.scale(factor, factor)

    def scale_to(self, width: float, height: float) -> None:
        """Scale the page so that its media box gets the given size."""
        media = self.mediabox
        if not (media.width > 0 and media.height > 0):
            raise InvalidEditError("the page has an empty media box")
        self.scale(width / media.width, height / media.height)

    def _compat_set_box(self, name: str, bounds: Sequence[float]) -> None:
        left, bottom, right, top = (float(value) for value in bounds)
        self._compat_editor.set_page_box(
            self._compat_page_no, box=PageBox[name], bounds=[left, bottom, right, top]
        )

    # The setters repeat the getters because a property is one object: a
    # subclass cannot add only the setter to an inherited read-only property.

    @property
    def rotation(self) -> int:
        return self._compat_view.rotation

    @rotation.setter
    def rotation(self, angle: int) -> None:
        self._compat_editor.set_page_rotation(self._compat_page_no, angle=angle)

    @property
    def mediabox(self) -> PdfBox:
        return box(self._compat_view.mediabox)

    @mediabox.setter
    def mediabox(self, bounds: Sequence[float]) -> None:
        self._compat_set_box("media", bounds)

    @property
    def cropbox(self) -> PdfBox:
        return box(self._compat_view.cropbox)

    @cropbox.setter
    def cropbox(self, bounds: Sequence[float]) -> None:
        self._compat_set_box("crop", bounds)

    @property
    def bleedbox(self) -> PdfBox:
        return box(self._compat_view.bleedbox)

    @bleedbox.setter
    def bleedbox(self, bounds: Sequence[float]) -> None:
        self._compat_set_box("bleed", bounds)

    @property
    def trimbox(self) -> PdfBox:
        return box(self._compat_view.trimbox)

    @trimbox.setter
    def trimbox(self, bounds: Sequence[float]) -> None:
        self._compat_set_box("trim", bounds)

    @property
    def artbox(self) -> PdfBox:
        return box(self._compat_view.artbox)

    @artbox.setter
    def artbox(self, bounds: Sequence[float]) -> None:
        self._compat_set_box("art", bounds)


class PdfPages(Sequence[PdfPage]):
    """The pages of a document: zero-based, with negative indices and slices.

    On a writer, `del pages[i]` removes a page.
    """

    def __init__(self, owner: Any):
        self._compat_owner = owner

    def __len__(self) -> int:
        return self._compat_owner._pdf_editor.page_count()

    @overload
    def __getitem__(self, index: int) -> PdfPage: ...

    @overload
    def __getitem__(self, index: slice) -> list[PdfPage]: ...

    def __getitem__(self, index: int | slice) -> PdfPage | list[PdfPage]:
        count = len(self)
        if isinstance(index, slice):
            # One view per index (b23): each checks the page list itself.
            return [
                self._compat_owner._compat_page(i) for i in range(*index.indices(count))
            ]
        resolved = index + count if index < 0 else index
        if not 0 <= resolved < count:
            raise IndexError(f"page index {index} out of range for {count} pages")
        return self._compat_owner._compat_page(resolved)

    def __delitem__(self, index: int) -> None:
        self._compat_owner._compat_remove_page(index)
