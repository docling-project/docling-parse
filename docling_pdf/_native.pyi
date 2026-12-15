"""docling-pdf native API (unfrozen; docs/api/spec.md)"""

from collections.abc import Callable, Iterator, Mapping, Sequence
import enum
import os
from typing import Annotated, overload

import PIL.Image


class ErrorCategory(enum.Enum):
    password = 1

    damaged = 2

    unsupported = 3

    io = 4

    unknown = 5

    over_limit = 6

    invalid_edit = 10

    stale_handle = 11

    write = 12

    invalid_argument = 20

    missing_content = 21

    closed = 22

    fatal = 24

    internal = 25

class LogLevel(enum.Enum):
    info = 0

    warning = 1

    error = 2

    fatal = 3

class CellKind(enum.Enum):
    char_cells = 1

    word_cells = 2

    line_cells = 3

class ContentMask(enum.Flag):
    chars = 1

    shapes = 2

    bitmaps = 4

class PixelFormat(enum.Enum):
    rgba8 = 1

class TextMode(enum.Enum):
    plain = 1

    layout = 2

class TextVisibility(enum.IntEnum):
    """
    Cell.visibility: whether a cell's glyphs leave ink on the page, and if not, why (spec §8.1).
    """

    painted = 0

    invisible = 1

    clip_only = 2

    clipped_out = 3

    transparent = 4

    occluded = 5

class PageBoundary(enum.Enum):
    crop = 2

    media = 1

class ImageFormat(enum.Enum):
    jpeg = 1

    jpx = 2

    jbig2 = 3

    ccitt = 4

    raw = 5

class ColorModel(enum.Enum):
    gray = 1

    rgb = 2

    cmyk = 3

    bilevel = 4

    other = 5

class DestinationKind(enum.Enum):
    none = 0

    xyz = 1

    fit = 2

    fit_h = 3

    fit_v = 4

    fit_r = 5

    fit_b = 6

    fit_bh = 7

    fit_bv = 8

    unknown = 9

class EncryptionMethod(enum.Enum):
    none = 0

    rc4 = 1

    aes = 2

    aesv3 = 3

    unknown = 4

class EncryptionAlgorithm(enum.Enum):
    rc4_40 = 1

    rc4_128 = 2

    aes_128 = 3

    aes_256_r5 = 4

    aes_256 = 5

class PageBox(enum.Enum):
    media = 1

    crop = 2

    bleed = 3

    trim = 4

    art = 5

class PageLayout(enum.Enum):
    single_page = 1

    one_column = 2

    two_column_left = 3

    two_column_right = 4

    two_page_left = 5

    two_page_right = 6

class PageMode(enum.Enum):
    """Provisional: may change after the ABI freeze (spec §1.6)."""

    use_none = 1

    use_outlines = 2

    use_thumbs = 3

    full_screen = 4

    use_oc = 5

    use_attachments = 6

class PageLabelStyle(enum.Enum):
    decimal = 1

    roman_upper = 2

    roman_lower = 3

    alpha_upper = 4

    alpha_lower = 5

class ObjectStreams(enum.Enum):
    """Provisional: may change after the ABI freeze (spec §1.6)."""

    preserve = 1

    generate = 2

    disable = 3

class PageSizeName(enum.Enum):
    """Provisional: may change after the ABI freeze (spec §1.6)."""

    a3 = 1

    a4 = 2

    a5 = 3

    letter = 4

    legal = 5

class Colorspace(enum.Enum):
    """Provisional: may change after the ABI freeze (spec §1.6)."""

    gray = 1

    rgb = 2

    cmyk = 3

class StandardFont(enum.Enum):
    """Provisional: may change after the ABI freeze (spec §1.6)."""

    helvetica = 1

    helvetica_bold = 2

    helvetica_oblique = 3

    helvetica_bold_oblique = 4

    times_roman = 5

    times_bold = 6

    times_italic = 7

    times_bold_italic = 8

    courier = 9

    courier_bold = 10

    courier_oblique = 11

    courier_bold_oblique = 12

class Error(RuntimeError):
    """A docling-pdf error: str(e) is the message."""

    @property
    def category(self) -> ErrorCategory: ...

    @property
    def page_number(self) -> int | None: ...

class PasswordError(Error):
    """A docling-pdf error of this category."""

    @property
    def password_supplied(self) -> bool: ...

class DamagedError(Error):
    """A docling-pdf error of this category."""

class UnsupportedError(Error):
    """A docling-pdf error of this category."""

class IoError(Error):
    """A docling-pdf error of this category."""

class UnknownError(Error):
    """A docling-pdf error of this category."""

class OverLimitError(Error):
    """A docling-pdf error of this category."""

class InvalidEditError(Error):
    """A docling-pdf error of this category."""

class StaleHandleError(Error):
    """A docling-pdf error of this category."""

class WriteError(Error):
    """A docling-pdf error of this category."""

class InvalidArgumentError(Error):
    """A docling-pdf error of this category."""

class MissingContentError(Error):
    """A docling-pdf error of this category."""

class ClosedError(Error):
    """A docling-pdf error of this category."""

class FatalError(Error):
    """A docling-pdf error of this category."""

class InternalError(Error):
    """A docling-pdf error of this category."""

def abi_version() -> int: ...

def version() -> str:
    """The library version, e.g. "0.1.0"."""

def set_log_level(level: LogLevel) -> None:
    """Process-global, startup only (spec §1.7)."""

def set_resources_dir(utf8_path: str) -> None:
    """Process-global, before the first parser (spec §1.7)."""

def set_log_callback(callback: Callable[[LogLevel, str], None] | None) -> None:
    """
    Process-global. Records at or above the log level are queued and delivered on the calling thread
    when a docling-pdf call that released the GIL returns, and in this call (spec §1.9). None restores stderr.
    """

class Rect:
    """
    A box: x0, y0 (left, bottom), x1, y1 (right, top). Each use names its frame: the page frame (a
    parsed page: after /Rotate, origin at the page_boundary box's bottom-left corner) or PDF user
    space (the editor; spec §7).
    """

    @overload
    def __init__(self) -> None: ...

    @overload
    def __init__(self, x0: float, y0: float, x1: float, y1: float) -> None: ...

    @property
    def x0(self) -> float: ...

    @x0.setter
    def x0(self, arg: float, /) -> None: ...

    @property
    def y0(self) -> float: ...

    @y0.setter
    def y0(self, arg: float, /) -> None: ...

    @property
    def x1(self) -> float: ...

    @x1.setter
    def x1(self, arg: float, /) -> None: ...

    @property
    def y1(self) -> float: ...

    @y1.setter
    def y1(self, arg: float, /) -> None: ...

    def __repr__(self) -> str: ...

class Table:
    def __len__(self) -> int: ...

    def column(self, field: str) -> memoryview:
        """A scalar column by field name (spec §8)."""

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Table: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> Table: ...

    def __deepcopy__(self, memo: object) -> Table: ...

class CellTable(Table):
    def __copy__(self) -> CellTable: ...

    def __deepcopy__(self, memo: object) -> CellTable: ...

    def __getitem__(self, i: int) -> Cell: ...

    def __iter__(self) -> Iterator[Cell]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def r_x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_x2(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_y2(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_x3(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def r_y3(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rendering_mode(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def left_to_right(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    def text(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def space_width(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def font_name(self) -> list[str]:
        """Every row's value, copied into str."""

    def font_key(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def widget(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_clip_bbox(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def clip_x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def clip_y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def clip_x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def clip_y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def mcid(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    def artifact_type(self) -> list[str]:
        """Every row's value, copied into str."""

    def artifact_subtype(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def visibility(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

class Cell:
    def __copy__(self) -> Cell: ...

    def __deepcopy__(self, memo: object) -> Cell: ...

    @property
    def r_x0(self) -> float: ...

    @property
    def r_y0(self) -> float: ...

    @property
    def r_x1(self) -> float: ...

    @property
    def r_y1(self) -> float: ...

    @property
    def r_x2(self) -> float: ...

    @property
    def r_y2(self) -> float: ...

    @property
    def r_x3(self) -> float: ...

    @property
    def r_y3(self) -> float: ...

    @property
    def rendering_mode(self) -> int: ...

    @property
    def left_to_right(self) -> bool: ...

    @property
    def text(self) -> str: ...

    @property
    def x0(self) -> float: ...

    @property
    def y0(self) -> float: ...

    @property
    def x1(self) -> float: ...

    @property
    def y1(self) -> float: ...

    @property
    def space_width(self) -> float: ...

    @property
    def font_name(self) -> str: ...

    @property
    def font_key(self) -> str: ...

    @property
    def widget(self) -> bool: ...

    @property
    def has_clip_bbox(self) -> bool: ...

    @property
    def clip_x0(self) -> float: ...

    @property
    def clip_y0(self) -> float: ...

    @property
    def clip_x1(self) -> float: ...

    @property
    def clip_y1(self) -> float: ...

    @property
    def mcid(self) -> int: ...

    @property
    def artifact_type(self) -> str: ...

    @property
    def artifact_subtype(self) -> str: ...

    @property
    def visibility(self) -> TextVisibility: ...

class ShapeTable(Table):
    def __copy__(self) -> ShapeTable: ...

    def __deepcopy__(self, memo: object) -> ShapeTable: ...

    def __getitem__(self, i: int) -> Shape: ...

    def __iter__(self) -> Iterator[Shape]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def x(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """One read-only memoryview per row, sharing one owner."""

    def y(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """One read-only memoryview per row, sharing one owner."""

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_graphics_state(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def line_width(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def miter_limit(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def line_cap(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def line_join(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def dash_phase(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def dash_array(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """One read-only memoryview per row, sharing one owner."""

    @property
    def flatness(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rgb_stroking_r(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rgb_stroking_g(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rgb_stroking_b(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rgb_filling_r(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rgb_filling_g(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rgb_filling_b(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

class Shape:
    def __copy__(self) -> Shape: ...

    def __deepcopy__(self, memo: object) -> Shape: ...

    @property
    def x(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x0(self) -> float: ...

    @property
    def y0(self) -> float: ...

    @property
    def x1(self) -> float: ...

    @property
    def y1(self) -> float: ...

    @property
    def has_graphics_state(self) -> bool: ...

    @property
    def line_width(self) -> float: ...

    @property
    def miter_limit(self) -> float: ...

    @property
    def line_cap(self) -> int: ...

    @property
    def line_join(self) -> int: ...

    @property
    def dash_phase(self) -> float: ...

    @property
    def dash_array(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def flatness(self) -> float: ...

    @property
    def rgb_stroking_r(self) -> int: ...

    @property
    def rgb_stroking_g(self) -> int: ...

    @property
    def rgb_stroking_b(self) -> int: ...

    @property
    def rgb_filling_r(self) -> int: ...

    @property
    def rgb_filling_g(self) -> int: ...

    @property
    def rgb_filling_b(self) -> int: ...

class ImageTable(Table):
    def __copy__(self) -> ImageTable: ...

    def __deepcopy__(self, memo: object) -> ImageTable: ...

    def __getitem__(self, i: int) -> ImagePlacement: ...

    def __iter__(self) -> Iterator[ImagePlacement]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def is_visible(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_visible_bbox(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def visible_x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def visible_y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def visible_x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def visible_y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def image_width(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def image_height(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

class ImagePlacement:
    def __copy__(self) -> ImagePlacement: ...

    def __deepcopy__(self, memo: object) -> ImagePlacement: ...

    @property
    def x0(self) -> float: ...

    @property
    def y0(self) -> float: ...

    @property
    def x1(self) -> float: ...

    @property
    def y1(self) -> float: ...

    @property
    def is_visible(self) -> bool: ...

    @property
    def has_visible_bbox(self) -> bool: ...

    @property
    def visible_x0(self) -> float: ...

    @property
    def visible_y0(self) -> float: ...

    @property
    def visible_x1(self) -> float: ...

    @property
    def visible_y1(self) -> float: ...

    @property
    def image_width(self) -> int: ...

    @property
    def image_height(self) -> int: ...

class WidgetTable(Table):
    def __copy__(self) -> WidgetTable: ...

    def __deepcopy__(self, memo: object) -> WidgetTable: ...

    def __getitem__(self, i: int) -> Widget: ...

    def __iter__(self) -> Iterator[Widget]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def text(self) -> list[str]:
        """Every row's value, copied into str."""

    def description(self) -> list[str]:
        """Every row's value, copied into str."""

    def field_name(self) -> list[str]:
        """Every row's value, copied into str."""

    def field_type(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def field_flags(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    def appearance_state(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def annotation(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

class Widget:
    def __copy__(self) -> Widget: ...

    def __deepcopy__(self, memo: object) -> Widget: ...

    @property
    def x0(self) -> float: ...

    @property
    def y0(self) -> float: ...

    @property
    def x1(self) -> float: ...

    @property
    def y1(self) -> float: ...

    @property
    def text(self) -> str: ...

    @property
    def description(self) -> str: ...

    @property
    def field_name(self) -> str: ...

    @property
    def field_type(self) -> str: ...

    @property
    def field_flags(self) -> int: ...

    @property
    def appearance_state(self) -> str: ...

    @property
    def annotation(self) -> int: ...

class LinkTable(Table):
    def __copy__(self) -> LinkTable: ...

    def __deepcopy__(self, memo: object) -> LinkTable: ...

    def __getitem__(self, i: int) -> Link: ...

    def __iter__(self) -> Iterator[Link]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def uri(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def annotation(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

class Link:
    def __copy__(self) -> Link: ...

    def __deepcopy__(self, memo: object) -> Link: ...

    @property
    def x0(self) -> float: ...

    @property
    def y0(self) -> float: ...

    @property
    def x1(self) -> float: ...

    @property
    def y1(self) -> float: ...

    @property
    def uri(self) -> str: ...

    @property
    def annotation(self) -> int: ...

class AnnotationTable(Table):
    def __copy__(self) -> AnnotationTable: ...

    def __deepcopy__(self, memo: object) -> AnnotationTable: ...

    def __getitem__(self, i: int) -> Annotation: ...

    def __iter__(self) -> Iterator[Annotation]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def index(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    def subtype(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def rect_x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rect_y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rect_x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rect_y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class Annotation:
    def __copy__(self) -> Annotation: ...

    def __deepcopy__(self, memo: object) -> Annotation: ...

    @property
    def index(self) -> int: ...

    @property
    def subtype(self) -> str: ...

    @property
    def rect_x0(self) -> float: ...

    @property
    def rect_y0(self) -> float: ...

    @property
    def rect_x1(self) -> float: ...

    @property
    def rect_y1(self) -> float: ...

    @property
    def x0(self) -> float: ...

    @property
    def y0(self) -> float: ...

    @property
    def x1(self) -> float: ...

    @property
    def y1(self) -> float: ...

class PdfEditorAnnotationTable(Table):
    def __copy__(self) -> PdfEditorAnnotationTable: ...

    def __deepcopy__(self, memo: object) -> PdfEditorAnnotationTable: ...

    def __getitem__(self, i: int) -> PdfEditorAnnotation: ...

    def __iter__(self) -> Iterator[PdfEditorAnnotation]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def index(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    def subtype(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def rect_x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rect_y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rect_x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def rect_y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class PdfEditorAnnotation:
    def __copy__(self) -> PdfEditorAnnotation: ...

    def __deepcopy__(self, memo: object) -> PdfEditorAnnotation: ...

    @property
    def index(self) -> int: ...

    @property
    def subtype(self) -> str: ...

    @property
    def rect_x0(self) -> float: ...

    @property
    def rect_y0(self) -> float: ...

    @property
    def rect_x1(self) -> float: ...

    @property
    def rect_y1(self) -> float: ...

class TimingTable(Table):
    def __copy__(self) -> TimingTable: ...

    def __deepcopy__(self, memo: object) -> TimingTable: ...

    def __getitem__(self, i: int) -> Timing: ...

    def __iter__(self) -> Iterator[Timing]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def step(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def seconds(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class Timing:
    def __copy__(self) -> Timing: ...

    def __deepcopy__(self, memo: object) -> Timing: ...

    @property
    def step(self) -> str: ...

    @property
    def seconds(self) -> float: ...

class BoxTable(Table):
    def __copy__(self) -> BoxTable: ...

    def __deepcopy__(self, memo: object) -> BoxTable: ...

    @property
    def x0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y0(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y1(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class OutlineTable(Table):
    def __copy__(self) -> OutlineTable: ...

    def __deepcopy__(self, memo: object) -> OutlineTable: ...

    def __getitem__(self, i: int) -> OutlineItem: ...

    def __iter__(self) -> Iterator[OutlineItem]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def title(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def level(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_page(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def kind(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_point(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page_width(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page_height(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def arguments(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """One read-only memoryview per row, sharing one owner."""

    def url(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def open(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def object(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

class OutlineItem:
    def __copy__(self) -> OutlineItem: ...

    def __deepcopy__(self, memo: object) -> OutlineItem: ...

    @property
    def title(self) -> str: ...

    @property
    def level(self) -> int: ...

    @property
    def has_page(self) -> bool: ...

    @property
    def page(self) -> int: ...

    @property
    def kind(self) -> int: ...

    @property
    def has_point(self) -> bool: ...

    @property
    def x(self) -> float: ...

    @property
    def y(self) -> float: ...

    @property
    def page_width(self) -> float: ...

    @property
    def page_height(self) -> float: ...

    @property
    def arguments(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def url(self) -> str: ...

    @property
    def open(self) -> bool: ...

    @property
    def object(self) -> int: ...

class InfoTable(Table):
    def __copy__(self) -> InfoTable: ...

    def __deepcopy__(self, memo: object) -> InfoTable: ...

    def __getitem__(self, i: int) -> InfoEntry: ...

    def __iter__(self) -> Iterator[InfoEntry]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def key(self) -> list[str]:
        """Every row's value, copied into str."""

    def value(self) -> list[str]:
        """Every row's value, copied into str."""

class InfoEntry:
    def __copy__(self) -> InfoEntry: ...

    def __deepcopy__(self, memo: object) -> InfoEntry: ...

    @property
    def key(self) -> str: ...

    @property
    def value(self) -> str: ...

class NamedDestinationTable(Table):
    def __copy__(self) -> NamedDestinationTable: ...

    def __deepcopy__(self, memo: object) -> NamedDestinationTable: ...

    def __getitem__(self, i: int) -> NamedDestination: ...

    def __iter__(self) -> Iterator[NamedDestination]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def name(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def has_page(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def kind(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_point(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page_width(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page_height(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def arguments(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """One read-only memoryview per row, sharing one owner."""

class NamedDestination:
    def __copy__(self) -> NamedDestination: ...

    def __deepcopy__(self, memo: object) -> NamedDestination: ...

    @property
    def name(self) -> str: ...

    @property
    def has_page(self) -> bool: ...

    @property
    def page(self) -> int: ...

    @property
    def kind(self) -> int: ...

    @property
    def has_point(self) -> bool: ...

    @property
    def x(self) -> float: ...

    @property
    def y(self) -> float: ...

    @property
    def page_width(self) -> float: ...

    @property
    def page_height(self) -> float: ...

    @property
    def arguments(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class OpenDestinationTable(Table):
    def __copy__(self) -> OpenDestinationTable: ...

    def __deepcopy__(self, memo: object) -> OpenDestinationTable: ...

    def __getitem__(self, i: int) -> OpenDestination: ...

    def __iter__(self) -> Iterator[OpenDestination]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    @property
    def has_page(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def kind(self) -> Annotated[memoryview, dict(dtype='int32', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def has_point(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def x(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def y(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page_width(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    @property
    def page_height(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

    def arguments(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """One read-only memoryview per row, sharing one owner."""

class OpenDestination:
    def __copy__(self) -> OpenDestination: ...

    def __deepcopy__(self, memo: object) -> OpenDestination: ...

    @property
    def has_page(self) -> bool: ...

    @property
    def page(self) -> int: ...

    @property
    def kind(self) -> int: ...

    @property
    def has_point(self) -> bool: ...

    @property
    def x(self) -> float: ...

    @property
    def y(self) -> float: ...

    @property
    def page_width(self) -> float: ...

    @property
    def page_height(self) -> float: ...

    @property
    def arguments(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class AttachmentTable(Table):
    def __copy__(self) -> AttachmentTable: ...

    def __deepcopy__(self, memo: object) -> AttachmentTable: ...

    def __getitem__(self, i: int) -> Attachment: ...

    def __iter__(self) -> Iterator[Attachment]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def name(self) -> list[str]:
        """Every row's value, copied into str."""

    def filename(self) -> list[str]:
        """Every row's value, copied into str."""

    def description(self) -> list[str]:
        """Every row's value, copied into str."""

    def mime_type(self) -> list[str]:
        """Every row's value, copied into str."""

    def creation_date(self) -> list[str]:
        """Every row's value, copied into str."""

    def modification_date(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def file_size(self) -> Annotated[memoryview, dict(dtype='int64', shape=(None,), device='cpu', writable=False)]: ...

class Attachment:
    def __copy__(self) -> Attachment: ...

    def __deepcopy__(self, memo: object) -> Attachment: ...

    @property
    def name(self) -> str: ...

    @property
    def filename(self) -> str: ...

    @property
    def description(self) -> str: ...

    @property
    def mime_type(self) -> str: ...

    @property
    def creation_date(self) -> str: ...

    @property
    def modification_date(self) -> str: ...

    @property
    def file_size(self) -> int: ...

class ScriptTable(Table):
    def __copy__(self) -> ScriptTable: ...

    def __deepcopy__(self, memo: object) -> ScriptTable: ...

    def __getitem__(self, i: int) -> Script: ...

    def __iter__(self) -> Iterator[Script]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def name(self) -> list[str]:
        """Every row's value, copied into str."""

    def script(self) -> list[str]:
        """Every row's value, copied into str."""

class Script:
    def __copy__(self) -> Script: ...

    def __deepcopy__(self, memo: object) -> Script: ...

    @property
    def name(self) -> str: ...

    @property
    def script(self) -> str: ...

class Image:
    @property
    def width(self) -> int: ...

    @property
    def height(self) -> int: ...

    @property
    def stride(self) -> int: ...

    @property
    def format(self) -> PixelFormat: ...

    @property
    def pixels(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None, None, 4), device='cpu', writable=False)]:
        """Read-only (height, width, 4) RGBA view; it retains the image."""

    def to_pil(self) -> PIL.Image.Image:
        """
        A PIL.Image in mode RGBA over the pixels, no copy; it retains the image.
        """

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Image: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> Image: ...

    def __deepcopy__(self, memo: object) -> Image: ...

class RenderConfig:
    def __init__(self, *, scale: float | None = None, canvas_width: int = 0, canvas_height: int = 0, crop: Rect | None = None, format: PixelFormat = PixelFormat.rgba8, render_text: bool = True, render_shapes: bool = True, render_shadings: bool = True, render_non_rect_clip_masks: bool = True, render_soft_masks: bool = True, min_stroke_width: float = 1.0, resolve_fonts: bool = True, use_embedded_fonts: bool = True, font_similarity_cutoff: float = 0.75, fit_glyph_bbox_to_target: bool = False, draw_text_bbox: bool = False, draw_text_basepoint: bool = False, display_widgets: bool = False, color_widgets: Sequence[int] = [0, 153, 255], glyph_bbox_cache_capacity: int = 65536) -> None:
        """
        A scale or a canvas size (not both; neither: scale 1), an optional crop in the page frame, and the options of
        spec §7. The values are checked when the config is used.
        """

    @property
    def scale(self) -> float | None: ...

    @scale.setter
    def scale(self, arg: float | None, /) -> None: ...

    @property
    def canvas_width(self) -> int: ...

    @canvas_width.setter
    def canvas_width(self, arg: int, /) -> None: ...

    @property
    def canvas_height(self) -> int: ...

    @canvas_height.setter
    def canvas_height(self, arg: int, /) -> None: ...

    @property
    def format(self) -> PixelFormat: ...

    @format.setter
    def format(self, arg: PixelFormat, /) -> None: ...

    @property
    def render_text(self) -> bool: ...

    @render_text.setter
    def render_text(self, arg: bool, /) -> None: ...

    @property
    def render_shapes(self) -> bool: ...

    @render_shapes.setter
    def render_shapes(self, arg: bool, /) -> None: ...

    @property
    def render_shadings(self) -> bool: ...

    @render_shadings.setter
    def render_shadings(self, arg: bool, /) -> None: ...

    @property
    def render_non_rect_clip_masks(self) -> bool: ...

    @render_non_rect_clip_masks.setter
    def render_non_rect_clip_masks(self, arg: bool, /) -> None: ...

    @property
    def render_soft_masks(self) -> bool: ...

    @render_soft_masks.setter
    def render_soft_masks(self, arg: bool, /) -> None: ...

    @property
    def min_stroke_width(self) -> float: ...

    @min_stroke_width.setter
    def min_stroke_width(self, arg: float, /) -> None: ...

    @property
    def resolve_fonts(self) -> bool: ...

    @resolve_fonts.setter
    def resolve_fonts(self, arg: bool, /) -> None: ...

    @property
    def use_embedded_fonts(self) -> bool: ...

    @use_embedded_fonts.setter
    def use_embedded_fonts(self, arg: bool, /) -> None: ...

    @property
    def font_similarity_cutoff(self) -> float: ...

    @font_similarity_cutoff.setter
    def font_similarity_cutoff(self, arg: float, /) -> None: ...

    @property
    def fit_glyph_bbox_to_target(self) -> bool: ...

    @fit_glyph_bbox_to_target.setter
    def fit_glyph_bbox_to_target(self, arg: bool, /) -> None: ...

    @property
    def draw_text_bbox(self) -> bool: ...

    @draw_text_bbox.setter
    def draw_text_bbox(self, arg: bool, /) -> None: ...

    @property
    def draw_text_basepoint(self) -> bool: ...

    @draw_text_basepoint.setter
    def draw_text_basepoint(self, arg: bool, /) -> None: ...

    @property
    def display_widgets(self) -> bool: ...

    @display_widgets.setter
    def display_widgets(self, arg: bool, /) -> None: ...

    @property
    def color_widgets(self) -> list[int]: ...

    @color_widgets.setter
    def color_widgets(self, arg: Sequence[int], /) -> None: ...

    @property
    def glyph_bbox_cache_capacity(self) -> int: ...

    @glyph_bbox_cache_capacity.setter
    def glyph_bbox_cache_capacity(self, arg: int, /) -> None: ...

    @property
    def crop(self) -> Rect | None: ...

    @crop.setter
    def crop(self, crop: Rect | None) -> None: ...

class EncodedImage:
    @property
    def format(self) -> ImageFormat: ...

    @property
    def color_model(self) -> ColorModel: ...

    @property
    def width(self) -> int: ...

    @property
    def height(self) -> int: ...

    @property
    def bits_per_component(self) -> int: ...

    @property
    def box(self) -> Rect:
        """The placement, as the IMAGES row's x0 ... y1."""

    @property
    def bytes(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]:
        """
        Read-only, contiguous memoryview of the bytes; it retains the encoded image.
        """

    @property
    def name(self) -> str:
        """The resource name the page draws the image under (/Im1; 4f.1)."""

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> EncodedImage: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> EncodedImage: ...

    def __deepcopy__(self, memo: object) -> EncodedImage: ...

class Geometry:
    """
    The page boxes in the page frame (the crop box reads 0 0 width height on a crop-box
    decode; a larger media box can go negative), the page frame's size, the applied /Rotate
    and /UserUnit (spec §7).
    """

    @property
    def media(self) -> Rect: ...

    @property
    def crop(self) -> Rect: ...

    @property
    def bleed(self) -> Rect: ...

    @property
    def trim(self) -> Rect: ...

    @property
    def art(self) -> Rect: ...

    @property
    def width(self) -> float: ...

    @property
    def height(self) -> float: ...

    @property
    def rotation(self) -> int: ...

    @property
    def user_unit(self) -> float: ...

class Page:
    @property
    def number(self) -> int: ...

    @property
    def is_renderable(self) -> bool: ...

    @property
    def geometry(self) -> Geometry:
        """
        The page boxes in the page frame, the page frame's size, the applied /Rotate and /UserUnit.
        """

    def cells(self, kind: CellKind) -> CellTable: ...

    def shapes(self) -> ShapeTable: ...

    def images(self) -> ImageTable: ...

    def widgets(self) -> WidgetTable: ...

    def hyperlinks(self) -> LinkTable: ...

    def annotations(self) -> AnnotationTable:
        """
        Every dictionary of the page's /Annots, by position; rect_* the /Rect in PDF user space as stored, x0 ... y1
        the same rect in the page frame, ordered; widgets() and hyperlinks() are subsets (`annotation`).
        """

    def timings(self) -> TimingTable:
        """
        Seconds summed per step (spec §8.6). A parser page also has make_page_decoder and page_total, the worker's
        whole time on the page (at least the sum of make_page_decoder, decode_page, create_word_cells,
        create_line_cells and render_page).
        """

    @overload
    def render(self, scale: float) -> Image: ...

    @overload
    def render(self, config: RenderConfig) -> Image:
        """
        The eager image when its canvas size and every option match `config`, else a render.
        """

    def crop(self, rect: Rect, scale: float) -> Image:
        """
        render(RenderConfig(scale=scale, crop=rect)) with the page's eager options, `rect` in the page frame; at a
        scale other than the eager one the page is rendered once into the page's one slot, which later crops at
        that scale reuse.
        """

    def release_render_cache(self) -> None:
        """Frees crop()'s slot; images already cut stay."""

    def decoded_image(self, index: int) -> Image:
        """
        IMAGES row `index` decoded now at its stored resolution, RGBA with straight alpha (its soft mask or /Mask;
        a stencil in its fill colour); nothing is cached. Needs renderable or keep_image_bytes.
        """

    def encoded_images(self) -> list[EncodedImage]:
        """
        One per IMAGES row, the bytes built on the call; needs keep_image_bytes.
        """

    def encoded_image(self, index: int) -> EncodedImage:
        """The encoded image of IMAGES row `index`."""

    def intersects(self, box: Rect, mask: ContentMask) -> bool:
        """Whether content hits `box` (page frame)."""

    @overload
    def from_user_space(self, rect: Rect) -> Rect:
        """
        A rect of PDF user space in this page's page frame (the frame it was decoded with), ordered.
        """

    @overload
    def from_user_space(self, x: float, y: float) -> tuple[float, float]:
        """A point of PDF user space in this page's page frame."""

    @overload
    def to_user_space(self, rect: Rect) -> Rect:
        """A page frame rect back in PDF user space, ordered."""

    @overload
    def to_user_space(self, x: float, y: float) -> tuple[float, float]:
        """A page frame point back in PDF user space."""

    def text(self, mode: TextMode = TextMode.plain) -> str:
        """A copy of the page's text."""

    def shape_lines(self, horizontal: bool = True, vertical: bool = True, tolerance: float = 0.001) -> BoxTable:
        """
        The visible stroked segments within `tolerance` of horizontal or vertical, as boxes.
        """

    def connected_shape_bounds(self, tolerance: float = 0.0) -> BoxTable:
        """
        The bounds of each group of visible shapes whose boxes touch within `tolerance`.
        """

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Page: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> Page: ...

    def __deepcopy__(self, memo: object) -> Page: ...

class Encryption:
    @property
    def encrypted(self) -> bool: ...

    @property
    def revision(self) -> int: ...

    @property
    def version(self) -> int: ...

    @property
    def permissions(self) -> int:
        """/P, the raw signed flag word."""

    @property
    def stream_method(self) -> EncryptionMethod: ...

    @property
    def string_method(self) -> EncryptionMethod: ...

    @property
    def file_method(self) -> EncryptionMethod: ...

class DocumentInfo:
    @property
    def language(self) -> str | None:
        """The catalog's /Lang, or None."""

    @property
    def xmp(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)] | None:
        """
        The raw XMP packet as a read-only, contiguous memoryview (B) that retains the info, or None.
        """

    @property
    def xmp_text(self) -> str | None:
        """
        The XMP packet as text (4f.1: by its BOM or XML declaration, else UTF-8; invalid bytes U+FFFD), or None.
        """

    @property
    def marked(self) -> bool: ...

    @property
    def pdf_version(self) -> str: ...

    @property
    def extension_level(self) -> int: ...

    @property
    def encryption(self) -> Encryption: ...

    def page_label(self, page: int) -> str:
        """
        The label of the 1-based page; InvalidArgumentError outside 1..page count.
        """

    @property
    def page_layout(self) -> str | None: ...

    @property
    def page_mode(self) -> str | None: ...

    @property
    def viewer_preferences(self) -> str | None:
        """/ViewerPreferences as JSON text, or None."""

    @property
    def structure_tree(self) -> str | None:
        """
        The structure tree as JSON text (json.loads; the legacy get_structure shape), or None.
        """

    def outline(self) -> OutlineTable:
        """
        The outline, depth-first; x, y in the page frame on the target page's crop box, arguments in PDF user space.
        """

    def info(self) -> InfoTable: ...

    def named_destinations(self) -> NamedDestinationTable:
        """
        The named destinations by name; x, y in the page frame on the crop box, arguments in PDF user space.
        """

    def open_destination(self) -> OpenDestinationTable:
        """
        The open destination (no row or one); x, y in the page frame on the crop box, arguments in PDF user space.
        """

    def attachments(self) -> AttachmentTable: ...

    def scripts(self) -> ScriptTable: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> DocumentInfo: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> DocumentInfo: ...

    def __deepcopy__(self, memo: object) -> DocumentInfo: ...

class Source:
    @staticmethod
    def from_file(utf8_path: str | os.PathLike, password: bytes | str | None = None) -> Source:
        """
        The file is read once, now. password: str (text, prepared now: SASLprep, then Latin-1, then the raw
        UTF-8, each tried by the parser, page_count and an editor only after a wrong password) or bytes (used as
        given, 4f.4).
        """

    @staticmethod
    def from_bytes(data: bytes, password: bytes | str | None = None) -> Source:
        """The bytes are copied once, now. password: as from_file's."""

    @property
    def bytes(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]:
        """
        The source's bytes: a read-only, contiguous memoryview (B) that retains the source.
        """

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Source: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> Source: ...

    def __deepcopy__(self, memo: object) -> Source: ...

def page_count(source: Source) -> int:
    """
    The page count without loading the source into a parser; load errors as Parser.load.
    """

class PageResult:
    def __bool__(self) -> bool: ...

    @property
    def document(self) -> int: ...

    @property
    def page_number(self) -> int: ...

    @property
    def page(self) -> Page:
        """The page; raises the page's Error."""

    @property
    def error(self) -> Error | None: ...

class Run:
    @property
    def total(self) -> int: ...

    def next(self) -> PageResult | None:
        """
        Blocks for the next result; None once the run is done or cancelled. A fatal run raises FatalError.
        """

    def cancel(self) -> None:
        """
        From any thread, also while another thread is in next(): undelivered pages are dropped, next() returns None.
        """

    def cancel_document(self, doc: int) -> None:
        """As cancel(), for one document; the run goes on with the others."""

    def __iter__(self) -> Run: ...

    def __next__(self) -> PageResult: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Run: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> None: ...

    def __deepcopy__(self, memo: object) -> None: ...

class PageRequest:
    @staticmethod
    def all(doc: int, renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, detect_occluded_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001, keep_image_bytes: bool = False, max_num_lines: int | None = None, max_num_bitmaps: int | None = None, eager: RenderConfig | None = None) -> PageRequest:
        """Every page of the document."""

    @staticmethod
    def pages(doc: int, pages: Sequence[int], renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, detect_occluded_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001, keep_image_bytes: bool = False, max_num_lines: int | None = None, max_num_bitmaps: int | None = None, eager: RenderConfig | None = None) -> PageRequest:
        """These pages (1-based), sorted and de-duplicated."""

    @staticmethod
    def range(doc: int, first: int, last: int, renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, detect_occluded_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001, keep_image_bytes: bool = False, max_num_lines: int | None = None, max_num_bitmaps: int | None = None, eager: RenderConfig | None = None) -> PageRequest:
        """
        Pages first..last inclusive (1-based); a last beyond the document is clipped.
        """

    @property
    def document(self) -> int: ...

class Parser:
    def __init__(self, threads: int = 4, max_pending_results: int = 32, release_native_memory_every_n_pages: int = 0) -> None: ...

    def load(self, source: Source) -> int: ...

    def unload(self, doc: int) -> None:
        """
        Refused while a run's pages are outstanding; pages already returned stay valid.
        """

    def page_count(self, doc: int) -> int: ...

    def document_info(self, doc: int) -> DocumentInfo:
        """
        A snapshot of the document's document-level data, built now; it outlives unload and the parser.
        """

    def run(self, requests: Sequence[PageRequest]) -> Run:
        """
        Starts the workers over the requests; one running run per parser, a new run detaches a finished one.
        """

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Parser: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> None: ...

    def __deepcopy__(self, memo: object) -> None: ...

class PdfEditorPage:
    @property
    def page_no(self) -> int:
        """
        The 1-based page number; StaleHandleError once the editor's page list changed.
        """

    @property
    def mediabox(self) -> Rect: ...

    @property
    def cropbox(self) -> Rect: ...

    @property
    def bleedbox(self) -> Rect: ...

    @property
    def trimbox(self) -> Rect: ...

    @property
    def artbox(self) -> Rect: ...

    @property
    def rotation(self) -> int:
        """/Rotate: 0, 90, 180 or 270."""

    @property
    def user_unit(self) -> float: ...

    @property
    def annotations(self) -> str:
        """
        JSON text: one object per annotation; "index" is its position in /Annots; a link into the document has "page" (1-based).
        """

    def annotation_table(self) -> PdfEditorAnnotationTable:
        """
        The page's annotation table, read now: index, subtype, the raw /Rect (PDF user space), as Page.annotations().
        """

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> PdfEditorPage: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> PdfEditorPage: ...

    def __deepcopy__(self, memo: object) -> PdfEditorPage: ...

class Picture:
    """Provisional: may change after the ABI freeze (spec §1.6)."""

    def __init__(self, *, width: int, height: int, colorspace: Colorspace = Colorspace.rgb, data: bytes, is_jpeg: bool = False, invert: bool = False, alpha: bytes | None = None, dpi: Sequence[float] | None = None, rotate: int = 0) -> None:
        """
        data: a JPEG file (is_jpeg) or width x height x components samples of colorspace (1, 3 or 4
        components); alpha: width x height opacity samples; dpi: (x, y); rotate: clockwise, to show it upright.
        """

class PdfEditor:
    def __init__(self, *, source: Source | None = None, strict: bool = False, read_only: bool = False, preserve_page_labels: bool = True) -> None:
        """
        Opens `source`, or an empty document. strict: a file that needed repairs is DamagedError; read_only:
        every edit is InvalidEditError; preserve_page_labels: page edits keep /PageLabels.
        """

    @property
    def is_modified(self) -> bool:
        """
        True once the editor works on its own copy (also after a refused first edit, B43).
        """

    def page_count(self) -> int: ...

    def page(self, page_no: int, renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, detect_occluded_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001, keep_image_bytes: bool = False, max_num_lines: int | None = None, max_num_bitmaps: int | None = None, eager: RenderConfig | None = None) -> Page:
        """
        Page `page_no` decoded now under the editor's lock, as a Parser page; no eager render.
        """

    def info(self) -> DocumentInfo:
        """
        A DocumentInfo snapshot of the current document. Its destination points are in the page frame on the crop
        box (L202, Q73); the editor's other rects and points are in PDF user space.
        """

    def source(self) -> Source:
        """
        The opened source while unmodified, else the written current state, with the password that opens it
        (the output user password): it loads as it is.
        """

    def to_bytes(self) -> Annotated[memoryview, dict(dtype='uint8', shape=(None,), device='cpu', writable=False)]:
        """
        The document as a complete PDF: a read-only, contiguous memoryview (B), bytes only (an encrypted one
        needs its password, or source()).
        """

    def set_output_options(self, *, compress_streams: bool = True, object_streams: ObjectStreams = ObjectStreams.preserve, linearize: bool = False) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def get_object(self, object_id: int, *, depth: int = 3) -> str:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        JSON text of object `object_id` (>= 1), `depth` levels (1 ... 32).
        """

    @property
    def trailer(self) -> str:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        JSON text of the trailer, 2 levels.
        """

    @property
    def root_object(self) -> str:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        JSON text of the catalog, 3 levels.
        """

    def remove_page(self, page_no: int, *, clean: bool = False, detach_references: bool = True) -> None: ...

    def move_page(self, page_no: int, to_page_no: int) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def rotate_page(self, page_no: int, angle: int) -> None: ...

    def set_page_rotation(self, page_no: int, angle: int) -> None: ...

    def set_page_box(self, page_no: int, *, box: PageBox, bounds: Rect | Sequence[float]) -> None:
        """bounds: left, bottom, right, top."""

    def scale_page(self, page_no: int, *, sx: float, sy: float) -> None: ...

    def scale_page_to(self, page_no: int, *, width: float, height: float) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def transform_page(self, page_no: int, *, ctm: Sequence[float]) -> None: ...

    def transfer_page_rotation_to_content(self, page_no: int) -> None: ...

    def duplicate_page(self, page_no: int, *, before_page_no: int | None = None) -> PdfEditorPage:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        A copy before before_page_no (None: after the last page); returns its view.
        """

    def insert_blank_page(self, before_page_no: int, *, width: float, height: float) -> PdfEditorPage: ...

    def insert_page(self, *, page: PdfEditorPage, before_page_no: int = 1) -> PdfEditorPage:
        """
        A copy of a view's page (this or another editor) before before_page_no; returns its view.
        """

    def add_page(self, page: PdfEditorPage) -> PdfEditorPage: ...

    def draw_text(self, page_no: int, *, text: str, x: float, y: float, size: float = 12.0, font: StandardFont = StandardFont.helvetica, color: Sequence[float] = [0.0, 0.0, 0.0]) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Latin text in a standard font, baseline at (x, y); color r, g, b in 0 ... 1.
        """

    def append(self, *, source: Source, page_nos: Sequence[int] | None = None, before_page_no: int | None = None, import_outline: bool = True, outline_item: str | None = None) -> None:
        """
        Copies pages (1-based in the source; None: every page) before before_page_no (None: after the last).
        """

    def overlay_page(self, page_no: int, *, source_page: PdfEditorPage, over: bool = True, fit: bool = False, ctm: Sequence[float] | None = None, crop: bool = False, expand: bool = False) -> None:
        """
        Draws a view's page on page page_no as vector content; fit or ctm places it.
        """

    def add_metadata(self, infos: Mapping[str, str | None]) -> None:
        """/Info entries; None removes one."""

    def set_xmp_metadata(self, packet: bytes | str | None) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        The XMP packet: bytes as given; a str (4f.1) encoded as its XML declaration says (UTF-8/16/32, Latin-1,
        ASCII; a leading U+FEFF dropped), else UTF-8; None removes it.
        """

    def set_page_layout(self, layout: PageLayout | None) -> None:
        """None removes the entry."""

    def set_page_mode(self, mode: PageMode | None) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        None removes the entry.
        """

    def set_open_destination(self, page_no: int | None) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        None removes the open action.
        """

    def set_page_label(self, first_page_no: int, last_page_no: int, *, style: PageLabelStyle | None = None, prefix: str | None = None, start: int | None = None) -> None: ...

    def add_named_destination(self, *, title: str, page_no: int) -> None: ...

    def remove_outline_item(self, item_id: int) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def move_outline_item(self, *, item_id: int, parent: int | None = None, index: int | None = None) -> None:
        """
        Under parent (None: the top level) at the 0-based index among its new siblings (None: last).
        """

    def clear_outline(self) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def update_form_field_values(self, fields: Mapping[str, bool | str], *, flatten: bool = False) -> int:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Returns the number of fields set.
        """

    def set_need_appearances_writer(self, *, state: bool = True) -> None: ...

    def flatten_annotations(self) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def remove_form_field(self, name: str) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def add_link(self, page_no: int, *, rect: Rect | Sequence[float], target_page_no: int) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def remove_annotations(self, subtypes: str | Sequence[str] | None = None) -> int:
        """
        From every page; None: all but form widgets. Returns the number removed.
        """

    def add_attachment(self, filename: str, data: bytes, *, description: str | None = None, mime_type: str | None = None) -> None: ...

    def remove_attachment(self, name: str) -> bool:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        False when there was none.
        """

    def get_attachment(self, name: str) -> bytes: ...

    def add_js(self, javascript: str, *, name: str | None = None) -> None: ...

    def remove_javascript(self) -> int:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Returns the number of scripts and scripted actions removed.
        """

    def encrypt(self, user_password: bytes | str, owner_password: bytes | str | None = None, *, algorithm: EncryptionAlgorithm = EncryptionAlgorithm.aes_256, permissions: int = 3900) -> None:
        """
        Everything written from now on is encrypted. A str password is prepared for the algorithm, bytes are
        written as given; no owner password: the user password. permissions: /P bits (0xF3C: all).
        """

    def remove_encryption(self) -> None:
        """The output is written unencrypted again."""

    def write_to_path(self, path: str | os.PathLike) -> None:
        """
        to_bytes()'s document written atomically to the file (4f.3): WriteError leaves the target unchanged; an
        empty path is InvalidArgumentError.
        """

    def set_viewer_preferences(self, preferences: dict | None) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Replaces /ViewerPreferences; None removes it.
        """

    def add_annotation(self, page_no: int, annotation: dict) -> str:
        """
        Adds the annotation ("/Subtype" and "/Rect" required); returns it as JSON text, as a view's annotations.
        """

    def add_outline_item(self, *, title: str, page_no: int | None, parent: int | None = None, url: str | None = None, left: float | None = None, top: float | None = None, zoom: float | None = None, color: Sequence[float] | None = None, bold: bool = False, italic: bool = False, is_open: bool = True) -> int:
        """
        Returns the new item's id, the last child of parent (None: the top level); color: r, g, b in 0 ... 1.
        """

    def update_outline_item(self, *, item_id: int, title: str = ..., page_no: int | None = ..., url: str | None = ..., left: float | None = ..., top: float | None = ..., zoom: float | None = ..., color: Sequence[float] | None = ..., bold: bool = ..., italic: bool = ..., is_open: bool = ...) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Only the arguments given change (... is not given); a page_no or url replaces the target, None for it
        removes it.
        """

    def add_text_field(self, page_no: int, *, name: str, rect: Rect | Sequence[float], value: str | None = None, multiline: bool = False, font_size: float = 12.0, read_only: bool = False, required: bool = False, tooltip: str | None = None) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        rect: left, bottom, right, top.
        """

    def add_checkbox(self, page_no: int, *, name: str, rect: Rect | Sequence[float], checked: bool = False, read_only: bool = False, required: bool = False, tooltip: str | None = None) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def add_choice_field(self, page_no: int, *, name: str, rect: Rect | Sequence[float], options: Sequence[str], value: str | None = None, editable: bool = False, font_size: float = 12.0, read_only: bool = False, required: bool = False, tooltip: str | None = None) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def add_radio_group(self, page_no: int, *, name: str, buttons: Mapping[str, Rect | Sequence[float]], selected: str | None = None, read_only: bool = False, required: bool = False, tooltip: str | None = None) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        buttons: each state's rect, in order.
        """

    def add_signature_field(self, page_no: int, *, name: str, rect: Rect | Sequence[float], required: bool = False, tooltip: str | None = None) -> None:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def update_form_field(self, *, name: str, new_name: str = ..., rect: Rect | Sequence[float] = ..., read_only: bool = ..., required: bool = ..., tooltip: str | None = ..., options: Sequence[str] = ...) -> None:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Only the arguments given change (... is not given); tooltip=None removes the tooltip.
        """

    def add_table_of_contents(self, before_page_no: int = 1, *, title: str = 'Contents', font: StandardFont = StandardFont.helvetica, size: float = 11.0, max_depth: int | None = None, page_size: PageSizeName | Sequence[float] | None = None) -> list[PdfEditorPage]:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        Linked contents pages made from the outline; none without one.
        """

    def add_images(self, *, pictures: Sequence[Picture], before_page_no: int | None = None, page_size: PageSizeName | Sequence[float] | None = None, margin: float = 0.0, dpi: float | None = None) -> list[PdfEditorPage]:
        """
        Provisional: may change after the ABI freeze (spec §1.6).
        One page per picture, in one edit (a refused picture adds none), before before_page_no (None: after the last).
        """

    def get_fields(self) -> str:
        """JSON text: the form fields by fully qualified name, "pages" 1-based."""

    def has_form(self) -> bool: ...

    def has_xfa(self) -> bool: ...

    def has_form_on_page(self, page_no: int) -> bool:
        """Provisional: may change after the ABI freeze (spec §1.6)."""

    def get_page(self, page_no: int) -> PdfEditorPage:
        """A view of page page_no as it is now."""

    def get_page_no(self, *, page: PdfEditorPage) -> int:
        """The page number of a view of this editor."""

    def get_pages_showing_field(self, *, name: str) -> list[PdfEditorPage]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> PdfEditor: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> None: ...

    def __deepcopy__(self, memo: object) -> None: ...
