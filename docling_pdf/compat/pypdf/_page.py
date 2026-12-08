"""pypdf-shaped pages over the page views of the public `PdfEditor`.

A page wraps a `PdfEditorPage` (`_pdf_editor_page`, the name the editor
accepts a wrapped page by) and the reader or writer it belongs to. The view
refuses a stale use (pages inserted, removed or moved since it was taken, or
the document closed) with `PdfStaleHandleError`. A call that needs the page
number reads it from the view and then calls the editor with it: two locked
calls, so a page-list change by another thread between them is not detected
(the spec's time-of-check gap, b20).
"""

from __future__ import annotations

import math
from collections.abc import Callable, Sequence
from typing import Any, overload

from docling_pdf.compat.pypdf._editor import (
    PdfBox,
    PdfEditorPage,
    PdfExtractionMode,
    PdfImage,
)
from docling_pdf.compat.pypdf._errors import (
    PdfEditError,
    PdfEditErrorCategory,
    PdfUnsupportedError,
)

_IDENTITY = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)


def zero_based_target(target: dict[str, Any]) -> dict[str, Any]:
    """The editor's one-based "page" of a target as pypdf's zero-based index."""
    page = target.get("page")
    return {**target, "page": page - 1} if page is not None else target


class PdfPage:
    """A read-only page on the pypdf migration API."""

    __slots__ = ("_compat_owner", "_pdf_editor_page")

    def __init__(self, owner: Any, view: PdfEditorPage):
        self._compat_owner = owner
        self._pdf_editor_page = view

    def __repr__(self) -> str:
        try:
            return f"{type(self).__name__}(index={self.index})"
        except PdfEditError:
            return f"{type(self).__name__}(stale)"

    @property
    def index(self) -> int:
        """Zero-based position of the page in its document."""
        return self._pdf_editor_page.page_no - 1

    @property
    def page_number(self) -> int:
        """Same as `index`: the zero-based position, under pypdf's name."""
        return self.index

    @property
    def mediabox(self) -> PdfBox:
        return self._pdf_editor_page.mediabox

    @property
    def cropbox(self) -> PdfBox:
        return self._pdf_editor_page.cropbox

    @property
    def bleedbox(self) -> PdfBox:
        return self._pdf_editor_page.bleedbox

    @property
    def trimbox(self) -> PdfBox:
        return self._pdf_editor_page.trimbox

    @property
    def artbox(self) -> PdfBox:
        return self._pdf_editor_page.artbox

    @property
    def rotation(self) -> int:
        """Clockwise display rotation in degrees: 0, 90, 180 or 270."""
        return self._pdf_editor_page.rotation

    @property
    def user_unit(self) -> float:
        """Size of one user space unit in 1/72 inch; 1.0 unless the page says otherwise."""
        return self._pdf_editor_page.user_unit

    @property
    def annotations(self) -> list[dict[str, Any]]:
        """The page's annotations, one dictionary each, keyed by PDF name
        ("/Subtype", "/Rect", "/Contents", ...). A link into the document
        also has "page", the zero-based index of its target."""
        return [zero_based_target(item) for item in self._pdf_editor_page.annotations]

    @property
    def images(self) -> list[PdfImage]:
        """The images the page draws, in drawing order. Decodes the page."""
        return self._pdf_editor_page.images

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
        return self._compat_owner._pdf_editor.extract_text(
            page_no=self._pdf_editor_page.page_no,
            extraction_mode=PdfExtractionMode(extraction_mode),
        )


class PdfEditablePage(PdfPage):
    """A page of a writer that supports pypdf-style in-place changes."""

    __slots__ = ()

    def _compat_edit(self, operation: str, **arguments: Any) -> None:
        """Call the editor's page operation on this page's current number."""
        editor = self._compat_owner._pdf_editor
        getattr(editor, operation)(page_no=self._pdf_editor_page.page_no, **arguments)

    def rotate(self, angle: int) -> PdfEditablePage:
        """Rotate clockwise by `angle` degrees (a multiple of 90), on top of
        the page's current rotation."""
        self._compat_edit("rotate_page", angle=angle)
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
        self._compat_edit(
            "overlay_page",
            source_page=page2,
            over=over,
            ctm=ctm,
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
        self._compat_edit("transfer_page_rotation_to_content")

    def add_transformation(self, ctm: Sequence[float], expand: bool = False) -> None:
        """Apply the matrix `(a, b, c, d, e, f)` to the page's content and
        annotations. The page boundaries are not changed."""
        if expand:
            raise PdfUnsupportedError(
                PdfEditErrorCategory.UNSUPPORTED, "expanding the page is unsupported"
            )
        self._compat_edit("transform_page", ctm=ctm)

    def scale(self, sx: float, sy: float) -> None:
        """Scale the page by `sx` horizontally and `sy` vertically: its
        content, its annotations and all of its boundaries."""
        self._compat_edit("scale_page", sx=sx, sy=sy)

    def scale_by(self, factor: float) -> None:
        """Scale the page by the same factor in both directions."""
        self.scale(factor, factor)

    def scale_to(self, width: float, height: float) -> None:
        """Scale the page so that its media box gets the given size."""
        self._compat_edit("scale_page_to", width=width, height=height)

    # The setters repeat the getters because a property is one object: a
    # subclass cannot add only the setter to an inherited read-only property.

    @property
    def rotation(self) -> int:
        return self._pdf_editor_page.rotation

    @rotation.setter
    def rotation(self, angle: int) -> None:
        self._compat_edit("set_page_rotation", angle=angle)

    @property
    def mediabox(self) -> PdfBox:
        return self._pdf_editor_page.mediabox

    @mediabox.setter
    def mediabox(self, box: Sequence[float]) -> None:
        self._compat_edit("set_page_box", box="media", bounds=box)

    @property
    def cropbox(self) -> PdfBox:
        return self._pdf_editor_page.cropbox

    @cropbox.setter
    def cropbox(self, box: Sequence[float]) -> None:
        self._compat_edit("set_page_box", box="crop", bounds=box)

    @property
    def bleedbox(self) -> PdfBox:
        return self._pdf_editor_page.bleedbox

    @bleedbox.setter
    def bleedbox(self, box: Sequence[float]) -> None:
        self._compat_edit("set_page_box", box="bleed", bounds=box)

    @property
    def trimbox(self) -> PdfBox:
        return self._pdf_editor_page.trimbox

    @trimbox.setter
    def trimbox(self, box: Sequence[float]) -> None:
        self._compat_edit("set_page_box", box="trim", bounds=box)

    @property
    def artbox(self) -> PdfBox:
        return self._pdf_editor_page.artbox

    @artbox.setter
    def artbox(self, box: Sequence[float]) -> None:
        self._compat_edit("set_page_box", box="art", bounds=box)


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
