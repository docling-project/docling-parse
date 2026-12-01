"""docling-pdf: Extract text with coordinates from programmatic PDFs."""

from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from docling_pdf._native import (
        BoxTable as BoxTable,
        CancelledError as CancelledError,
        Cell as Cell,
        CellKind as CellKind,
        CellTable as CellTable,
        ClosedError as ClosedError,
        ColorModel as ColorModel,
        ContentMask as ContentMask,
        DamagedError as DamagedError,
        EncodedImage as EncodedImage,
        Error as Error,
        ErrorCategory as ErrorCategory,
        FatalError as FatalError,
        Geometry as Geometry,
        Image as Image,
        ImageFormat as ImageFormat,
        ImagePlacement as ImagePlacement,
        ImageTable as ImageTable,
        InternalError as InternalError,
        InvalidArgumentError as InvalidArgumentError,
        IoError as IoError,
        Link as Link,
        LinkTable as LinkTable,
        LogLevel as LogLevel,
        MissingContentError as MissingContentError,
        Page as Page,
        PageBoundary as PageBoundary,
        PageRequest as PageRequest,
        PageResult as PageResult,
        Parser as Parser,
        PasswordError as PasswordError,
        PixelFormat as PixelFormat,
        Rect as Rect,
        RenderConfig as RenderConfig,
        Run as Run,
        Shape as Shape,
        ShapeTable as ShapeTable,
        Source as Source,
        Table as Table,
        TextMode as TextMode,
        Timing as Timing,
        TimingTable as TimingTable,
        UnknownError as UnknownError,
        UnsupportedError as UnsupportedError,
        Widget as Widget,
        WidgetTable as WidgetTable,
        abi_version as abi_version,
        page_count as page_count,
        set_log_callback as set_log_callback,
        set_log_level as set_log_level,
        set_resources_dir as set_resources_dir,
    )
    from docling_pdf.pdf_editor import (
        PdfEditor as PdfEditor,
        PdfExtractionMode as PdfExtractionMode,
    )

# The native API (docs/api/spec.md, docling_pdf._native); none of these names was public before.
_NATIVE_EXPORTS = (
    "ErrorCategory",
    "LogLevel",
    "CellKind",
    "ContentMask",
    "PixelFormat",
    "TextMode",
    "PageBoundary",
    "ImageFormat",
    "ColorModel",
    "Error",
    "PasswordError",
    "DamagedError",
    "UnsupportedError",
    "IoError",
    "UnknownError",
    "InvalidArgumentError",
    "MissingContentError",
    "ClosedError",
    "CancelledError",
    "FatalError",
    "InternalError",
    "abi_version",
    "set_log_level",
    "set_log_callback",
    "set_resources_dir",
    "page_count",
    "Rect",
    "Table",
    "Cell",
    "CellTable",
    "Shape",
    "ShapeTable",
    "ImagePlacement",
    "ImageTable",
    "Widget",
    "WidgetTable",
    "Link",
    "LinkTable",
    "Timing",
    "TimingTable",
    "BoxTable",
    "Image",
    "RenderConfig",
    "EncodedImage",
    "Geometry",
    "Page",
    "Source",
    "PageRequest",
    "PageResult",
    "Run",
    "Parser",
)

# Load each API only when it is first used.
_LAZY_EXPORTS = {
    "PdfEditor": "docling_pdf.pdf_editor",
    "PdfExtractionMode": "docling_pdf.pdf_editor",
    **dict.fromkeys(_NATIVE_EXPORTS, "docling_pdf._native"),
}


def __getattr__(name: str):
    module_name = _LAZY_EXPORTS.get(name)
    if module_name is None:
        raise AttributeError(f"module {__name__!r} has no attribute {name!r}")

    import importlib

    value = getattr(importlib.import_module(module_name), name)
    globals()[name] = value
    return value
