# Python reference

This reference is generated from the package's type stubs (`docling_pdf/_native.pyi`) and docstrings. Every name
below is imported from `docling_pdf`, for example `docling_pdf.Parser`. The full description of each call, its
errors and its threading rules is in [the API specification](../api/spec.md); its Python rules are in
[§1.9](../api/spec.md#19-python).

!!! note "To be completed"
    Many entries have no description of their own yet; the specification has them.

## Parsing

::: docling_pdf.Source

::: docling_pdf.Parser

::: docling_pdf.PageRequest

::: docling_pdf.RenderConfig

::: docling_pdf.Run

::: docling_pdf.PageResult

::: docling_pdf.Page

::: docling_pdf.Geometry

::: docling_pdf.DocumentInfo

::: docling_pdf.page_count

## Editing

::: docling_pdf.PdfEditor

::: docling_pdf.PdfEditorPage

::: docling_pdf.PdfEditorAnnotation

::: docling_pdf.PdfEditorAnnotationTable

::: docling_pdf.Picture

::: docling_pdf.Encryption

## Tables

::: docling_pdf.Table

::: docling_pdf.Cell

::: docling_pdf.CellTable

::: docling_pdf.Shape

::: docling_pdf.ShapeTable

::: docling_pdf.ImagePlacement

::: docling_pdf.ImageTable

::: docling_pdf.Widget

::: docling_pdf.WidgetTable

::: docling_pdf.Link

::: docling_pdf.LinkTable

::: docling_pdf.Annotation

::: docling_pdf.AnnotationTable

::: docling_pdf.Timing

::: docling_pdf.TimingTable

::: docling_pdf.BoxTable

::: docling_pdf.OutlineItem

::: docling_pdf.OutlineTable

::: docling_pdf.InfoEntry

::: docling_pdf.InfoTable

::: docling_pdf.NamedDestination

::: docling_pdf.NamedDestinationTable

::: docling_pdf.OpenDestination

::: docling_pdf.OpenDestinationTable

::: docling_pdf.Attachment

::: docling_pdf.AttachmentTable

::: docling_pdf.Script

::: docling_pdf.ScriptTable

## Images and boxes

::: docling_pdf.Image

::: docling_pdf.EncodedImage

::: docling_pdf.Rect

## Value sets

::: docling_pdf.CellKind

::: docling_pdf.ContentMask

::: docling_pdf.TextMode

::: docling_pdf.TextVisibility

::: docling_pdf.PageBoundary

::: docling_pdf.PixelFormat

::: docling_pdf.ImageFormat

::: docling_pdf.ColorModel

::: docling_pdf.DestinationKind

::: docling_pdf.EncryptionMethod

::: docling_pdf.EncryptionAlgorithm

::: docling_pdf.PageBox

::: docling_pdf.PageLayout

::: docling_pdf.PageMode

::: docling_pdf.PageLabelStyle

::: docling_pdf.ObjectStreams

::: docling_pdf.PageSizeName

::: docling_pdf.Colorspace

::: docling_pdf.StandardFont

::: docling_pdf.LogLevel

::: docling_pdf.ErrorCategory

## Errors

::: docling_pdf.Error

::: docling_pdf.PasswordError

::: docling_pdf.DamagedError

::: docling_pdf.UnsupportedError

::: docling_pdf.IoError

::: docling_pdf.UnknownError

::: docling_pdf.OverLimitError

::: docling_pdf.InvalidEditError

::: docling_pdf.StaleHandleError

::: docling_pdf.WriteError

::: docling_pdf.InvalidArgumentError

::: docling_pdf.MissingContentError

::: docling_pdf.ClosedError

::: docling_pdf.FatalError

::: docling_pdf.InternalError

## Process state

::: docling_pdf.abi_version

::: docling_pdf.set_log_level

::: docling_pdf.set_log_callback

::: docling_pdf.set_resources_dir

## pypdf compatibility

`docling_pdf.compat.pypdf` supports a subset of pypdf workflows; see the [editing guide](../editing.md#migrate-from-pypdf).

::: docling_pdf.compat.pypdf.PdfReader

::: docling_pdf.compat.pypdf.PdfWriter
