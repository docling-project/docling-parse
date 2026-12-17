# FAQ and troubleshooting

## Rendered text shows as boxes

The PDF names a font but does not embed it, and the machine has no font to put in its place. Install the system
fonts listed in [Installation: system fonts](getting_started/installation.md#system-fonts), or point
`DOCLING_PDF_FALLBACK_FONT` at a font file.

## A scanned PDF gives no text

docling-pdf reads the text that a PDF contains. It does no text recognition (OCR). A scanned page holds only an
image, so it gives no text. You still get the image, and you can render the page and pass it to an OCR engine.

## The same PDF renders differently on two machines

The fonts that stand in for missing ones come from the machine. The renderer first looks a font's name up among
the installed fonts, then takes a fallback font. Give both machines the same installed fonts, or set the same
font files with `DOCLING_PDF_FALLBACK_FONT`, `DOCLING_PDF_CJK_FALLBACK_FONT` and
`DOCLING_PDF_ARABIC_FALLBACK_FONT` and render with `resolve_fonts` off
([system fonts](getting_started/installation.md#system-fonts)).

## An encrypted PDF fails to open

<!-- not-final: cli | the command line's --password option; recheck when the command line is declared stable (1.0) -->

Pass the password when you open it: `Source.from_file(path, password="...")` in Python, `PdfEditor(path,
password="...")` for the editor, or `--password` on the command line. Without the right password the call fails
with a password error.

## Page 0 does not exist

<!-- not-final: cli | the command line's page numbers; recheck when the command line is declared stable (1.0) -->

Pages are numbered from 1 in every language and on the command line. Page 0 is an invalid-argument error.

## The pages of a run come back out of order

A run decodes pages on several threads and returns each page as soon as it is done. No order is promised. Every
result names its document and its page number.
