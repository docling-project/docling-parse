# Step 4d check: does Docling read AcroForm data?

Read-only check of `review/step4d-scoping.md` §2, §7 (a) A2 (Q19) and §9, after the user's remark "check docling, it
IS using acroform data". Docling read at **`4335cd36`** (v2.155.0, 2026-11-30) in the checkout
`<dev>/docling_release` with `git show`/`git grep` (the checkout's HEAD is a local feature
branch, `e034779b`). Upstream `docling-project/docling` `main` is `d7d3c58a` (2026-12-01): one commit ahead of
`4335cd36` (`gh api .../compare/4335cd36...main`), touching only `cli/main.py`, `pipeline_options.py` (the VLM preset
default), a doc and a test, so nothing below changes there. docling-core at `cad9c48c`. docling-pdf at `84b15bc`.
Nothing was built, run or committed; this file is the only write.

## 1. Verdict

**The user is right; the scoping misstates Docling's form use.** Docling does read AcroForm data from docling-parse,
and has since `2f13b3d7` (2026-10-19, PR #4496, "feat(forms): map form fields with a geometric solver when AcroForm
widgets are available"). It reads it **per page**, as the page decode's **widget list** (`SegmentedPdfPage.widgets`,
docling-core `PdfWidget`), not at document level.

What the scoping says, line by line:

- "Docling reads neither" (A2): literally true of the two document-level readers. Docling never touches
  `get_annotations(...).form` (the raw `/AcroForm` dump) or the editor's `pdf_form_ops::read` (typed fields).
- "Docling's whole need is the outline" (§2) and "Docling reads one thing at document level" (short version): the
  second is true, the first is wrong. Docling's form need is real. It is met by page data that 4b already exposes as
  `WidgetTable` (C table kind `WIDGETS`, C++/Python/Rust `widgets()`). `review/step4b-scoping.md:123-145` recorded
  this read correctly; 4d did not carry it over.
- "the field pairs where two different readers exist are only three: outline, XMP and form" (§short version, §3.2):
  form has **three** readers, not two. The third is the page decoder's widget reader (`page.h:957-1014`), the one
  Docling uses.

## 2. What Docling reads, and from where

### (a) From docling-parse: page widgets (AcroForm field state per widget)

**Source, docling-parse side** (docling-pdf `84b15bc`):

- `src/parse/pdf_decoders/page.h:812-817`: each page `/Annots` entry with `/Subtype /Widget` and an array `/Rect`
  goes to `add_page_widget_from_annot`.
- `page.h:957-1014`: per widget, `/Rect` (raw order), `QPDFFormFieldObjectHelper`'s `getFieldType()` (inherited
  `/FT`), `getFullyQualifiedName()`, `getInheritableFieldValueAsString("/TU")`, `getFlags()` (inherited `/Ff`),
  `getValue()` (inherited `/V`: a string as UTF-8, a name with its slash, anything else empty), and the widget's own
  `/AS`. A widget whose `/FT` is not `/Tx`, `/Btn`, `/Ch` or `/Sig` is dropped (`:979-987`).
- `page.h:356` (`sanitator.translate(page_widgets, page_boundary)`) and `page.h:1414` (`page_widgets.rotate`): the box
  is moved into the page's cell frame (crop-box origin, `/Rotate`), the same frame as the text cells.
- `docling_pdf/pdf_parser.py:696-722, 868`: the legacy Python turns each row into `PdfWidget(index, rect,
  widget_text, widget_description, widget_field_name, widget_field_type, widget_field_flags,
  widget_appearance_state)` on `SegmentedPdfPage.widgets` (docling-core `docling_core/types/doc/page.py:386-400,
  708-710`).
- `field_flags` and `appearance_state` (and `/TU`) entered docling-parse in `824063d` (2026-09-26, #334, "expose
  complete AcroForm widget state"), for this Docling feature. Box, text, field name and type are older (`e7812a1`).

**Docling side** (`4335cd36`): `ThreadedDoclingParsePageBackend.get_segmented_page()` takes `PageParseResult.get_page()`
(`docling/backend/docling_parse_backend.py:163-167`); no widget filtering there. The consumer is the opt-in
`extract_form_fields` stage (`PdfPipelineOptions.extract_form_fields`, default False,
`docling/datamodel/pipeline_options.py:2419-2433`; CLI `--extract-form-fields`, `docling/cli/main.py:1318-1323`). The
option text says it "Requires the docling-parse backend, which supplies page widgets".

| Docling file:line | Widget field read | Use |
|---|---|---|
| `models/stages/form_field/form_field_model.py:425-426` | `parsed_page.widgets` (non-empty) | gate: the stage runs only on pages with widgets |
| `form_field_model.py:125-126` (`_assign`) | `parsed_page.widgets` | passes the page's widgets to the geometric solver `keying.assign` with layout clusters, table cells, page height and printed rules |
| `keying/inputs.py:106-108`, `form_field_model.py:489-492` | `rect` | `rect.to_bounding_box().to_top_left_origin(page.size.height)`: the widget box in the same frame as cells and layout clusters; used for containment in table cells, FORM regions, paragraphs, and for key search |
| `keying/types.py:24-34` (`is_skipped`) | `rect`, `widget_field_type`, `widget_field_flags` | skips zero-area widgets and push buttons (`/Btn` with bit 17, `PUSHBUTTON_FLAG = 1 << 16`, `:19`) |
| `keying/types.py:53-55` | `widget_field_type` | `/Btn` marks a checkbox/radio value |
| `form_field_model.py:373-397` (`_normalize_widget`) | `widget_text`, `widget_field_type`, `widget_field_flags`, `widget_appearance_state` | the field value: text fields take `/V`; checkboxes and radios take the widget's `/AS` (falling back to `/V`) and become `CHECKBOX_SELECTED`/`UNSELECTED` unless the state is `""`, `/Off` or `Off` |
| `keying/inputs.py:86-94`, `keying/tables.py:170-173`, `form_field_model.py:545-580` | `widget_text`, `rect` | recognizes printed text that only re-renders a filled value (inside the widget box, same text) so it is not used as a key and is suppressed |
| `keying/candidates.py:270-272` | `widget_field_name` | groups checkbox widgets that share a fully qualified name (a radio group) as key alternatives |
| `experimental/models/layout_crop_vlm_model.py:260-268` | `parsed_page.widgets` (non-empty) | the Granite Docling crop pipeline keeps native line cells for a TEXT cluster on widget pages; `experimental/pipeline/layout_crop_vlm_pipeline.py:46-49, 101-104` turns on cell extraction and the same form stage under `extract_form_fields` |

Not read by Docling logic: `widget_description` (`/TU`) and `index`. They still reach users: with
`generate_parsed_pages=True` the retained `parsed_page` keeps every `PdfWidget` field ("Raw widget metadata remains
available only on retained parsed pages", `pipeline_options.py:2428-2429`; `standard_pdf_pipeline.py:772, 1188`).
The page a widget sits on is implied by the page it was decoded with.

Results land in `page.predictions.form_fields` (`datamodel/base_models.py:455-470, 515-530, 564`), then as field items
in the `DoclingDocument` (`page_assemble_model.py:174-237`, `readingorder_model.py:534, 688-706, 963`). Wiring:
`standard_pdf_pipeline.py:679-681, 873-889` (the stage runs after table structure, only when enabled).

The text cell flag `widget` (`pdf_parser.py:641`) is not read anywhere in Docling (`git grep '\.widget\b'` finds
nothing outside `html_backend.py`).

### (b) From another library

None. The pypdfium2 backend gives no widgets (`git grep '\bwidgets\b'` under `docling/backend/` finds nothing; the
`SegmentedPdfPage.widgets` default is empty), so the stage is a no-op there. No pypdf use. The docling-parse v2/v4
backends are thin subclasses of the threaded backend (`docling_parse_v4_backend.py:9, 16`).

### (c) "Form" in the layout-model sense (not AcroForm)

The stage also uses `DocItemLabel.FORM` layout clusters (visually detected form regions) to place values
(`form_field_model.py:398-410`, `_match_form`, and `keying/types.py:14-17`, `WIDGET_COVERAGE = 0.8`), and the page's
printed rules from `get_shape_lines()` and `get_thin_shape_boxes()` (`form_field_model.py:115-123`). These are layout
and shape data, not AcroForm. `html_backend.py` has its own HTML form fields (not PDF).

### Document level (unchanged)

The only document-level docling-parse call is still `parser.get_annotations(doc_key).table_of_contents`
(`docling_parse_backend.py:446-450`). The other parser calls are `load`, `page_count`, `iterate_results`, `cancel`,
`unload` and page-level ones (`get_page`, `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`,
`get_page_shapes`, `get_image`). No `get_annotations(...).form`, `meta_xml`, structure tree, page labels, language or
`PdfEditor`.

## 3. Q19: what the evidence supports

Docling's AcroForm need is **page widgets, already delivered by 4b's `WidgetTable`** (box in the cell frame, `text`,
`description`, `field_name`, `field_type`, `field_flags`, `appearance_state`; `include/docling_pdf.hpp:505-517`,
`src/capi/docling_pdf.cpp:540-548`, `src/python/native.cpp:795-797`). It reads no document-level form, so **neither
(i) nor (ii) is needed for Docling, and Docling's use does not pick between them**. Q19 stays a user decision on its
other merits. The A2 rationale should say "Docling reads its AcroForm data through the page widgets (4b), not
through either document-level reader", not just "Docling reads neither".

Whether (i) could stand in for the page widgets (it cannot today), field by field against `pdf_form_ops::read`
(`src/edit/form_ops.h:364-428`) and the proposed `FORM_FIELDS`/`FORM_FIELD_PAGES` tables (scoping §3.3-§3.4):

| Docling reads | Typed field (i) | Covered? |
|---|---|---|
| `widget_field_name` (fully qualified) | `name` (`getFullyQualifiedName`) | yes |
| `widget_field_type` (inherited `/FT`) | `type` (`getFieldType`) | yes |
| `widget_field_flags` (inherited `/Ff`) | `flags` (`getFlags`) | yes |
| `widget_text` (`/V`) | `value` (`read_value(getValue())`; also arrays, which the page reader drops) | yes, field-level, like the page reader |
| `widget_appearance_state` (the widget's own `/AS`) | `states` lists the possible on-states of the field, not each widget's current `/AS` | **missing**; it decides checked/unchecked per widget, so a radio group's widgets cannot be told apart |
| `rect` in the page's cell frame | `rects`: raw `/Rect` in user space, one per widget | **partial**: no crop-box translation, no `/Rotate`, so not in the frame of cells and layout boxes |
| the widget's page | `pages`: the set of pages of the whole field (`FORM_FIELD_PAGES` is one row per field and page) | **missing per widget**: a field with widgets on several pages cannot pair a rect with its page |
| `widget_description` (`/TU`, not read by Docling logic, exported in parsed pages) | `alternate_name` (`getAlternativeName`) | **different**: qpdf falls back to the fully qualified name when `/TU` is absent (`QPDFFormFieldObjectHelper.cc:188-194`); the page reader gives empty |
| the widget population | fields from `/AcroForm /Fields` and their widgets | **different set**: the page reader takes every `/Widget` in page `/Annots` with a known `/FT` (orphan widgets not under `/Fields` included); the editor takes fields reachable from `/Fields` |

(ii), the raw `/AcroForm` JSON dump, holds everything reachable from `/Fields` but in no frame and with no page link;
a consumer would redo qpdf's inheritance, naming and page lookup.

So the evidence supports: **Docling uses neither (i) nor (ii); its data is 4b's `WidgetTable`, which must stay as is.**
If (i) is chosen and is also meant to serve a widget-level consumer like Docling without page decoding, it would need a
per-widget table (field row, 1-based page, box in that page's cell frame, `/AS`). That is a scope question for the
user, not something Docling needs from 4d.

## 4. Other §2 claims

- The outline call site and the fields it uses (`docling_parse_backend.py:446-450`, `utils/pdf_outline.py:146-180`):
  hold at `4335cd36` and on upstream `main`.
- "Nothing else at document level": holds (§2 above).
- "So Docling's whole need is the outline": wrong as worded (§1). The legacy-path bullets and the cost paragraph were
  not re-checked (no Docling claim in them).
- §9 F1-F5: none concerns Docling's form use; nothing to change.
- A side note for 4d.1: `pdf_decoder<PAGE>::decode_annots_from_qpdf` already reads the AcroForm `/DR` fonts
  (`page.h:703`, `load_acroform_dr_fonts`) for rendering widget text. Not a Docling read; it only shows the page
  decode already touches the form dictionary.
