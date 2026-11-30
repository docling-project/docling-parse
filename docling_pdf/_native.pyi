"""docling-pdf native API (unfrozen; docs/api/spec.md)"""

from collections.abc import Callable, Iterator, Sequence
import enum
import os
from typing import Annotated, overload


class ErrorCategory(enum.Enum):
    password = 1

    damaged = 2

    unsupported = 3

    io = 4

    unknown = 5

    invalid_edit = 10

    stale_handle = 11

    write = 12

    invalid_argument = 20

    missing_content = 21

    closed = 22

    cancelled = 23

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

class PageBoundary(enum.Enum):
    crop = 2

    media = 1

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

class InvalidArgumentError(Error):
    """A docling-pdf error of this category."""

class MissingContentError(Error):
    """A docling-pdf error of this category."""

class ClosedError(Error):
    """A docling-pdf error of this category."""

class CancelledError(Error):
    """A docling-pdf error of this category."""

class FatalError(Error):
    """A docling-pdf error of this category."""

class InternalError(Error):
    """A docling-pdf error of this category."""

def abi_version() -> int: ...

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

class TimingTable(Table):
    def __copy__(self) -> TimingTable: ...

    def __deepcopy__(self, memo: object) -> TimingTable: ...

    def __getitem__(self, i: int) -> Timing: ...

    def __iter__(self) -> Iterator[Timing]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def key(self) -> list[str]:
        """Every row's value, copied into str."""

    @property
    def seconds(self) -> Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]: ...

class Timing:
    def __copy__(self) -> Timing: ...

    def __deepcopy__(self, memo: object) -> Timing: ...

    @property
    def key(self) -> str: ...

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

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    @property
    def is_closed(self) -> bool: ...

    def __enter__(self) -> Image: ...

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> Image: ...

    def __deepcopy__(self, memo: object) -> Image: ...

class Geometry:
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
        The page boxes in the stored (rotated) frame, the cell frame's size, the applied /Rotate and /UserUnit.
        """

    def cells(self, kind: CellKind) -> CellTable: ...

    def shapes(self) -> ShapeTable: ...

    def images(self) -> ImageTable: ...

    def widgets(self) -> WidgetTable: ...

    def hyperlinks(self) -> LinkTable: ...

    def timings(self) -> TimingTable: ...

    def render(self, scale: float) -> Image: ...

    def intersects(self, box: Rect, mask: ContentMask) -> bool: ...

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

class Source:
    @staticmethod
    def from_file(utf8_path: str | os.PathLike, password: str | None = None) -> Source:
        """The file is read once, now."""

    @staticmethod
    def from_bytes(data: bytes, password: str | None = None) -> Source:
        """The bytes are copied once, now."""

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
    def all(doc: int, renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001) -> PageRequest:
        """Every page of the document."""

    @staticmethod
    def pages(doc: int, pages: Sequence[int], renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001) -> PageRequest:
        """These pages (1-based), sorted and de-duplicated."""

    @staticmethod
    def range(doc: int, first: int, last: int, renderable: bool = False, *, keep_shapes: bool = True, keep_bitmaps: bool = True, keep_clips: bool = True, keep_char_cells: bool = True, create_word_cells: bool = True, create_line_cells: bool = True, keep_glyphs: bool = False, char_normalization: bool = True, apply_actual_text: bool = True, remove_duplicate_cells: bool = True, page_boundary: PageBoundary = PageBoundary.crop, min_visible_clip_extent: float = 0.001) -> PageRequest:
        """
        Pages first..last inclusive (1-based); a last beyond the document is clipped.
        """

    @property
    def document(self) -> int: ...

class Parser:
    def __init__(self, threads: int = 4, max_pending_results: int = 32) -> None: ...

    def load(self, source: Source) -> int: ...

    def unload(self, doc: int) -> None:
        """
        Refused while a run's pages are outstanding; pages already returned stay valid.
        """

    def page_count(self, doc: int) -> int: ...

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
