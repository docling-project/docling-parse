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

class Cell:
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

    def __copy__(self) -> Cell: ...

    def __deepcopy__(self, memo: object) -> Cell: ...

class CellTable(Table):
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
        """Every row's text, copied into str."""

    def __getitem__(self, i: int) -> Cell: ...

    def __iter__(self) -> Iterator[Cell]: ...

    def close(self) -> None:
        """Releases this wrapper's reference; later calls raise Error(closed)."""

    def __exit__(self, *args) -> None: ...

    def __copy__(self) -> CellTable: ...

    def __deepcopy__(self, memo: object) -> CellTable: ...

class ShapeTable(Table):
    def x(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """Each subpath's x coordinates."""

    def y(self) -> list[Annotated[memoryview, dict(dtype='float64', shape=(None,), device='cpu', writable=False)]]:
        """Each subpath's y coordinates."""

    def __copy__(self) -> ShapeTable: ...

    def __deepcopy__(self, memo: object) -> ShapeTable: ...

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

class Page:
    @property
    def number(self) -> int: ...

    @property
    def is_renderable(self) -> bool: ...

    def cells(self, kind: CellKind) -> CellTable: ...

    def shapes(self) -> ShapeTable: ...

    def render(self, scale: float) -> Image: ...

    def intersects(self, box: Rect, mask: ContentMask) -> bool: ...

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
    def all(doc: int, renderable: bool = False) -> PageRequest:
        """Every page of the document."""

    @staticmethod
    def pages(doc: int, pages: Sequence[int], renderable: bool = False) -> PageRequest:
        """These pages (1-based), sorted and de-duplicated."""

    @staticmethod
    def range(doc: int, first: int, last: int, renderable: bool = False) -> PageRequest:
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
