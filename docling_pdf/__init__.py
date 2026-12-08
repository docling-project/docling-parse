"""docling-pdf: Extract text with coordinates from programmatic PDFs."""

from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from docling_pdf._native import (
        Attachment as Attachment,
        AttachmentTable as AttachmentTable,
        BoxTable as BoxTable,
        Cell as Cell,
        CellKind as CellKind,
        CellTable as CellTable,
        ClosedError as ClosedError,
        ColorModel as ColorModel,
        ContentMask as ContentMask,
        DamagedError as DamagedError,
        DestinationKind as DestinationKind,
        DocumentInfo as DocumentInfo,
        EncodedImage as EncodedImage,
        Encryption as Encryption,
        EncryptionAlgorithm as EncryptionAlgorithm,
        EncryptionMethod as EncryptionMethod,
        Error as Error,
        ErrorCategory as ErrorCategory,
        FatalError as FatalError,
        Geometry as Geometry,
        Image as Image,
        ImageFormat as ImageFormat,
        ImagePlacement as ImagePlacement,
        ImageTable as ImageTable,
        InfoEntry as InfoEntry,
        InfoTable as InfoTable,
        InternalError as InternalError,
        InvalidArgumentError as InvalidArgumentError,
        InvalidEditError as InvalidEditError,
        IoError as IoError,
        Link as Link,
        LinkTable as LinkTable,
        LogLevel as LogLevel,
        MissingContentError as MissingContentError,
        NamedDestination as NamedDestination,
        NamedDestinationTable as NamedDestinationTable,
        OpenDestination as OpenDestination,
        OpenDestinationTable as OpenDestinationTable,
        OutlineItem as OutlineItem,
        OutlineTable as OutlineTable,
        OverLimitError as OverLimitError,
        Page as Page,
        PageBoundary as PageBoundary,
        PageRequest as PageRequest,
        PageResult as PageResult,
        Parser as Parser,
        PasswordError as PasswordError,
        PdfEditorPage as PdfEditorPage,
        Picture as Picture,
        PixelFormat as PixelFormat,
        Rect as Rect,
        RenderConfig as RenderConfig,
        Run as Run,
        Script as Script,
        ScriptTable as ScriptTable,
        Shape as Shape,
        ShapeTable as ShapeTable,
        Source as Source,
        StaleHandleError as StaleHandleError,
        Table as Table,
        TextMode as TextMode,
        Timing as Timing,
        TimingTable as TimingTable,
        UnknownError as UnknownError,
        UnsupportedError as UnsupportedError,
        Widget as Widget,
        WidgetTable as WidgetTable,
        WriteError as WriteError,
        abi_version as abi_version,
        page_count as page_count,
        set_log_callback as set_log_callback,
        set_log_level as set_log_level,
        set_resources_dir as set_resources_dir,
    )
    from docling_pdf.pdf_editor import PdfEditor as PdfEditor

    __version__: str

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
    "DestinationKind",
    "EncryptionMethod",
    "EncryptionAlgorithm",
    "Error",
    "PasswordError",
    "DamagedError",
    "UnsupportedError",
    "IoError",
    "UnknownError",
    "OverLimitError",
    "InvalidEditError",
    "StaleHandleError",
    "WriteError",
    "InvalidArgumentError",
    "MissingContentError",
    "ClosedError",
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
    "OutlineItem",
    "OutlineTable",
    "InfoEntry",
    "InfoTable",
    "NamedDestination",
    "NamedDestinationTable",
    "OpenDestination",
    "OpenDestinationTable",
    "Attachment",
    "AttachmentTable",
    "Script",
    "ScriptTable",
    "Image",
    "RenderConfig",
    "EncodedImage",
    "Geometry",
    "Page",
    "Encryption",
    "DocumentInfo",
    "Source",
    "PageRequest",
    "PageResult",
    "Run",
    "Parser",
    # The editor's own types (the editor is docling_pdf.pdf_editor.PdfEditor).
    "PdfEditorPage",
    "Picture",
)

# Load each API only when it is first used.
_LAZY_EXPORTS = {
    "PdfEditor": "docling_pdf.pdf_editor",
    **dict.fromkeys(_NATIVE_EXPORTS, "docling_pdf._native"),
}


def __getattr__(name: str):
    if name == "__version__":
        from docling_pdf._native import version

        globals()[name] = version()
        return globals()[name]
    module_name = _LAZY_EXPORTS.get(name)
    if module_name is None:
        raise AttributeError(f"module {__name__!r} has no attribute {name!r}")

    import importlib

    value = getattr(importlib.import_module(module_name), name)
    globals()[name] = value
    return value
