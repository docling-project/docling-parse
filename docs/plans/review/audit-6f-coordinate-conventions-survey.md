# Audit 6f: how other PDF libraries settle coordinates (input to D13)

Read-only survey, 2026-12-08. It compares our three frames (audit-6a §2.1: **P** page frame = turned by
`/Rotate`, moved to the boundary box, y up; **S** = turned, not moved; **U** = raw user space) and options
(a)–(e) (audit-6d §1.4) with what other libraries do. Sources are the libraries' own docs and source code
(URLs below each row group). **[D]** = stated in docs, **[S]** = read in source, **[C]** = community answer or
issue, not checked in code. "Box offset" = the crop/media box does not start at (0, 0).

## 1. The table

| Library | Origin, y | `/Rotate` applied to what it reports | Box offset removed | Read frame = edit frame | Helpers | Known pitfalls |
|---|---|---|---|---|---|---|
| **PyMuPDF** (MuPDF) | top-left, y down [D] | No, except `Page.rect`/`bound()`: "all coordinates returned … pertain to the unrotated page" [D] | Yes, crop box top-left is (0, 0) (`set_cropbox` example: `page.rect` becomes `0 0 300 300`) [D]; `cropbox` stays in unrotated PDF terms | Yes: inputs "must always be provided relative to the unrotated page" [D] | `rotation_matrix`, `derotation_matrix` (rotated ↔ unrotated), `transformation_matrix` (PDF ↔ MuPDF) [D] | Text from OCR or a viewer (rotated view) inserted at the wrong spot; fix is `point * derotation_matrix` [C #3366, #4378, #496]; link positions wrong after copying rotated pages [C #4958] |
| **PDFium / pypdfium2** | bottom-left, y up [D] | No: char boxes, char origin, page objects "in PDF user space" [D]. But `FPDF_GetPageWidthF` is turned [D] | No (raw user space); `get_bbox()` = media ∩ crop box [D] | Yes, both user space (page objects, `set_mediabox`) [D] | `FPDF_PageToDevice` / `FPDF_DeviceToPage` with a `rotate` argument [D] | Page size is turned but coordinates are not; pypdfium2 `render(crop=…)` "applies … after rotation", unlike every other box [D]. Docling's own pypdfium2 backend carries a shift-and-turn helper to fix this [S] |
| **pypdf** | bottom-left, y up (raw PDF) | No; `/Rotate` is a page attribute; visitor matrices are raw CTM/text matrix [D] | No; boxes are `RectangleObject` as stored | Yes, all user space | `Transformation`, `transfer_rotation_to_content()` (bakes `/Rotate` into content and boxes) [D/S] | Positions hard to compute through forms [D]; cropping examples assume a (0, 0) box [D] |
| **pdfminer.six** | bottom-left, y up | Yes: page CTM turns by `/Rotate` [S] | Yes, but the **media** box origin, not the crop box [S] | Read only | none | Crop-box offset stays in the numbers |
| **pdfplumber** | both: `x0,x1` + `top,bottom` (top-left) and `y0,y1` (bottom-left) per object [D] | Yes (via pdfminer) [S] | Media box only [S]; `crop()` takes `(x0, top, x1, bottom)` [D] | Read only | `crop(relative=True)` [D] | Crop on an offset page empties or double-shifts [C #1181, #1199]; `Page.cropbox` wrong on `/Rotate 90/180` [C #1426] |
| **Poppler `pdftotext -bbox`** | top-left, y down [S] | Yes (text device works on the displayed page) [S] | Media box by default; `-cropbox` switches [S] | Read only | none | — |
| **poppler-glib** | **mixed**: `get_text_layout` top-left; `find_text`, link and annot mappings flipped to bottom-left (`height − y`) [S] | Yes [S] | Yes, crop box subtracted [S] | Yes: `add_annot` takes the same turned, crop-relative rect and converts it back to user space [S] | internal `_page_rotate_xy` / `_page_unrotate_xy` [S] | Two origins in one API (text vs search/links) [S] |
| **poppler-qt6** | top-left; annotations in **normalized** 0–1, "(0,0) is top-left, (1,1) is bottom-right" [D] | Yes [D] | Yes (page size = crop box) [D] | Yes, normalized both ways; Poppler "transparently transforms" [D] | none needed | Must set boundary before other geometry or the transform breaks [D] |
| **pdf.js** | text `transform` and annotation `rect` in PDF user space (bottom-left); viewport is top-left, y down [S] | Not in data; the viewport applies it [S] | Viewport moves `page.view` (crop box) to 0 [S] | Yes, user space; editors serialize back to it | `viewport.transform`, `convertToViewportPoint`, `convertToPdfPoint` [S] | Users must multiply each text item by `viewport.transform` themselves [C] |
| **Apple PDFKit** | page space = PDF user space, bottom-left [D] | No; `rotation` is separate [C, not checked] | No (box origin as stored) [C] | Yes, annotation `bounds` "in page space" [D] | `PDFView.convert(_:from:)` / `convert(_:to:)` [D] | Drawing top-left needs a manual flip [C] |
| **Nutrient (PSPDFKit) iOS** | "normalized" space: origin "bottom-left corner of the visible area" [D] | Yes [D] | Yes [D] | Yes: annotation `boundingBox` is normalized [D] | `PSPDFPageInfo.transform` (raw → normalized) and inverse; view converters [D] | Raw rects may land off-screen when a crop box is offset [D] |
| **Acrobat JavaScript** (Adobe) | bottom-left, y up [D] | **Split**: fields, `getPageBox`, `addLink` in "rotated user space" (crop box, turned); annotations and word quads in "default user space" (media box, not turned) [D] | Rotated space only [D] | **No**: two frames by object type | `Matrix2D.fromRotated(doc, page)` and its inverse [D] | Conversion "partially documented"; coordinates break after cropping [C] |
| **docling-core** | `CoordOrigin.TOPLEFT` / `BOTTOMLEFT` flag on every box; `BoundingBox` defaults top-left [S] | n/a (the producer decides) | n/a | n/a | `to_top_left_origin(h)`, `to_bottom_left_origin(h)` [S] | Flip is right only in a 0-based frame (our §0.1 outline bug). Docling works top-left inside, then writes provenance bottom-left (`readingorder_model.py`) [S] |

Sources:
PyMuPDF <https://pymupdf.readthedocs.io/en/latest/page.html>, <https://pymupdf.readthedocs.io/en/latest/app3.html>,
<https://github.com/pymupdf/PyMuPDF/discussions/3366>, <https://github.com/pymupdf/PyMuPDF/issues/4378>,
<https://github.com/pymupdf/PyMuPDF/issues/496>, <https://github.com/pymupdf/PyMuPDF/issues/4958>.
PDFium <https://pdfium.googlesource.com/pdfium/+/refs/heads/main/public/fpdf_text.h>,
<https://pdfium.googlesource.com/pdfium/+/refs/heads/main/public/fpdfview.h>; pypdfium2
<https://pypdfium2.readthedocs.io/en/stable/python_api.html>.
pypdf <https://pypdf.readthedocs.io/en/stable/user/extract-text.html>,
<https://pypdf.readthedocs.io/en/stable/user/cropping-and-transforming.html>,
<https://github.com/py-pdf/pypdf/blob/main/pypdf/_page.py> (`transfer_rotation_to_content`).
pdfminer.six <https://github.com/pdfminer/pdfminer.six/blob/master/pdfminer/pdfinterp.py> (`process_page`).
pdfplumber <https://github.com/jsvine/pdfplumber/blob/stable/README.md>,
<https://github.com/jsvine/pdfplumber/blob/stable/pdfplumber/page.py>, <https://github.com/jsvine/pdfplumber/issues/1181>,
<https://github.com/jsvine/pdfplumber/issues/1199>, <https://github.com/jsvine/pdfplumber/issues/1426>.
Poppler <https://gitlab.freedesktop.org/poppler/poppler/-/blob/master/utils/pdftotext.cc>,
<https://gitlab.freedesktop.org/poppler/poppler/-/blob/master/glib/poppler-page.cc>,
<https://gitlab.freedesktop.org/poppler/poppler/-/blob/master/qt6/src/poppler-annotation.h>,
<https://gitlab.freedesktop.org/poppler/poppler/-/blob/master/qt6/src/poppler-qt6.h>.
pdf.js <https://github.com/mozilla/pdf.js/blob/master/src/display/page_viewport.js>,
<https://github.com/mozilla/pdf.js/blob/master/src/display/api.js> (`PDFPageProxy.view`).
PDFKit <https://developer.apple.com/documentation/pdfkit/pdfannotation>,
<https://developer.apple.com/documentation/pdfkit/pdfpage>.
Nutrient <https://www.nutrient.io/guides/ios/faq/coordinate-spaces>.
Acrobat <https://www.pdfscripting.com/public/PDF-Page-Coordinates.cfm>, <https://www.pdfill.com/download/AcroJS.pdf>
(Acrobat JS Scripting Reference), <https://acrobatusers.com/tutorials/print/auto_placement_annotations>.
docling-core <https://github.com/docling-project/docling-core/blob/main/docling_core/types/doc/base.py>.
Not covered: the Adobe PDF Library (C) SDK docs were not quickly findable; Acrobat JS stands in for Adobe.

## 2. Patterns

1. **Engines and editors keep raw user space.** PDFium, pypdf, pdf.js, PDFKit and Acrobat's annotations report
   and accept unrotated, unshifted, bottom-left numbers. PyMuPDF is the same idea, top-left and crop-shifted.
2. **Extraction and viewer layers report the page as seen.** pdfminer/pdfplumber, Poppler, Nutrient and
   Acrobat's form fields turn by `/Rotate` and (mostly) shift to the visible box. That is our P.
3. **Every library that has two frames ships a converter**, as a matrix pair or point/rect calls: PyMuPDF
   `rotation_matrix`/`derotation_matrix`, pdf.js `convertTo…Point`, PDFium `PageToDevice`, Acrobat `Matrix2D`,
   Nutrient `PageInfo.transform`. None ships a per-call origin flag; docling-core's flag is the only one found.
4. **Top-left comes with screens**: PyMuPDF, Poppler, pdfplumber's `top`, pdf.js's viewport. pdfplumber gives
   both y values on every object, so nobody has to flip.
5. **Recurring pitfalls**: (i) numbers read in the rotated view, written into an unrotated API (PyMuPDF
   #3366/#4378, Acrobat fields vs annots); (ii) a box offset ignored (pdfplumber #1181/#1426, Acrobat after
   cropping, pdfminer using the media box, our outline bug §0.1); (iii) two origins or frames in one API with no
   marker (poppler-glib, Acrobat JS, pypdfium2's crop); (iv) a page size that is turned when the coordinates
   are not (PDFium).

## 3. Our options against the field

| Option | Closest library | Fit with the patterns |
|---|---|---|
| (a) one bottom-left P for parser and editor | Nutrient (normalized space everywhere), poppler-qt | Removes pitfall (i). But it is the minority for editing APIs; the pypdf shim and every PDF-native editing user need a per-page conversion; `set_page_box` cannot be defined in P |
| (b) three frames, documented | Acrobat JS (two frames by object type) | Keeps pitfalls (ii)–(iii) alive: S boxes and outline points are what pdfplumber #1426 and our §0.1 show. Docs alone did not save Acrobat users |
| (c) top-left everywhere | PyMuPDF, Poppler | Matches screens and Docling inside, but the editor stops being PDF-native, and PyMuPDF still needs `transformation_matrix` for every PDF value |
| (d) per-request origin flag | docling-core only | No engine does this. It doubles the conformance surface and still needs P first; it is the poppler-glib "which origin is this?" risk made a setting |
| (e) P for every parser value, editor in U, two converters | pdfminer/pdfplumber (read side) + PDFium/pypdf/pdf.js (write side) + PyMuPDF/pdf.js/Acrobat-style converters | The majority shape: one read frame, raw user space for writes, one bridge. Fixes pitfall (ii) for boxes and outline points. Pitfall (i) remains possible but has a named, one-call fix, as in PyMuPDF |

## 4. Recommendation

**Option (e).** It is what most libraries already do: report the page as seen in one frame, keep editing in
PDF user space, and give one converter between them. It removes the frames that cause real bugs elsewhere
(S boxes, outline points not shifted) without breaking PDF-native editing or the pypdf shim, and it is the
smallest change of the options that fix §0.1. Two refinements from the survey: (1) let the converters take
points as well as rects (outline points, quads), or expose the 6-number matrix and its inverse as PyMuPDF and
pdf.js do; (2) name the frames in every docstring ("page frame" vs "PDF user space"), since the unmarked mix
is the pitfall seen in poppler-glib and Acrobat. Top-left stays a one-line flip (`H − y`) for Docling, as
pdfplumber's `top` shows it is cheap; a flag like (d) can be added later if Docling asks.
