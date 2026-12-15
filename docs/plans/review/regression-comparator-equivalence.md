# The parse regression back on the unmodified docling-parse dataset (L363)

The owner challenged L354 (the format-2 revision `26e7646` of the dataset) and asked for:
the dataset pin of upstream docling-parse 7.29.1, unmodified; docling-core as a dev-only
dependency to read its `SegmentedPdfPage` records; the comparator moved back to the upstream
original; and a reasoned answer whether the comparison is equivalent to docling-parse's.

## What changed

- `tests/constants.py`: `HF_DATASET_REVISION = "f6556eca7f357ef6057b33732c75287867bb500b"`,
  the same line as `v7.29.1:tests/constants.py`.
- `pyproject.toml` / `uv.lock`: `docling-core>=2.109.0,<3.0.0` in the `dev` group only (upstream
  has the same range as a runtime dependency). Locked: docling-core 2.110.0, pydantic 2.14.4
  (upstream's lock: 2.109.0, 2.14.1). docling-core's `types/doc/page.py` and `types/doc/base.py`
  are byte-identical in 2.109.0 and 2.110.0.
- `tests/test_regression_parse.py`: upstream's comparator back, function for function
  (`verify_bitmap_resources`, `normalize_text`, `_describe_cell_count_mismatch`, `verify_cells`,
  `verify_shapes`, `verify_widgets`, `verify_hyperlinks`, `verify_SegmentedPdfPage`, the test loop,
  `save_as_json_rounded`, `write_textline_delta`, `_delta_path`); every docling-pdf change is
  marked `# docling-pdf:`. New: `segmented_page()`, which builds the `SegmentedPdfPage` of a
  `docling_pdf` page.
- `tests/groundtruth_io.py`: upstream's `load_segmented_page` back.
- `tests/test_regression_threaded_render.py`: `verify_SegmentedPdfPage(load_segmented_page(f),
  segmented_page(page), filename=f)`, the upstream call.
- Deleted: `tests/groundtruth_page.py` (format 2: record, writer, reader, comparator, the
  hand-written WHATWG `normalize_uri`), `tests/test_unit_groundtruth_page.py`, the manifest check
  (`ensure_docling_pdf_dataset`, its unit test); the manifest exists only in the format-2 revision.
- New: `tests/test_unit_parse_comparator.py` (equal pages pass, each compared field fails, the
  reversed-box and qpdf 11 additions).

## Is the comparison equivalent to docling-parse's?

Short answer: on every field docling-parse compared, the verdict is the same or stricter, with
one deliberate, narrow exception (the corner order of annotation boxes). It is not literally
the same program, for two reasons that cannot go away: the page under test comes from
docling-pdf through an adapter, not from docling-parse's own builder; and three owner decisions
add checks or tolerate a recorded output change.

### Same as upstream (code verbatim)

| What | Upstream 7.29.1 | Now |
|---|---|---|
| Reference bytes | dataset at `f6556eca` | the same revision; every file checked against the HF tree (below) |
| Reading the truth | `SegmentedPdfPage.model_validate_json` | the same function, docling-core with an identical `page.py` |
| Tolerance | `eps = max(crop width, crop height) / 100`, every `<` strict | verbatim |
| Bitmaps | count; `index`; 4 corners `< eps` | verbatim |
| Cells (char, word, line) | count (with the delta dump); `index`; `normalize_text(text)`, `normalize_text(orig)`; 4 corners `< eps`; `font_key`, `font_name`, `widget`, `rgba` r/g/b/a | verbatim |
| Shapes | count; `index`, `parent_id`; point count and points `< eps`; `has_graphics_state`; `line_width`, `miter_limit`, `dash_phase`, each dash, `flatness` `< eps`; `line_cap`, `line_join`; stroke and fill r/g/b | verbatim |
| Widgets | count; `index`; 4 corners; the five strings and `field_flags` | verbatim but the corner order (below) |
| Hyperlinks | count; `index`; 4 corners; `str(uri)` after docling-core's `AnyUrl` validator on both sides | verbatim but the corner order and the qpdf 11 exception (below) |
| Textline exports | `len(export_to_textlines(...))` against the stored file's line count | verbatim, docling-core's own export |
| Structure | per unit (char, word, line) one `verify_SegmentedPdfPage`, each also comparing bitmaps, shapes, widgets and links, so a bitmap failure hides that unit's cells and a table failure is reported three times | verbatim |
| Decoding | `keep_glyphs=True`, sanitisation on, qpdf warnings off, crop box; every other `DecodeConfig` value at its default | `PageRequest(keep_glyphs=True)`; the crop box and the other options are docling-pdf's defaults, which match `DecodeConfig`'s |
| Page selection | `PARSER_PAGE_RESTRICTIONS` | the same table |

Against the format-2 comparator this removes three re-implementations whose equivalence had to
be argued: the URI normaliser (now pydantic itself, as upstream), the textline export (now
docling-core's), and the per-part failure bookkeeping (now upstream's loop).

### The page under test: `segmented_page()`

Upstream compared docling-parse's own `SegmentedPdfPage`. docling-pdf has columns, so the adapter
fills each compared field from one column, unchanged:

- cell `rect.r_x0..r_y3` ← `r_x0..r_y3`; `text`, `font_key`, `font_name`, `widget`,
  `rendering_mode` ← the same columns; `text_direction` ← `left_to_right` (docling-core's own
  `PdfTextCell` validator maps the flag);
- shape points ← `x`, `y`; the scalars and `dash_array` ← the same columns; colours ← `rgb_*`;
- bitmaps ← the visible rows of `images()`, at the visible box when there is one (step 5a's
  definition of what docling-parse put in `bitmap_resources`; the count check on every page
  confirms it);
- widgets and links ← `x0..y1` as the axis rectangle docling-parse wrote, the strings, `uri`;
  `""` becomes `None` (docling-parse left absent strings out).

Fields docling-pdf does not have get the value docling-parse always wrote: cell `index` = position,
`orig` = `text`, `rgba` = opaque black, shape `parent_id` = 0, each `index` = position (L140
checked every reference file holds exactly these). **Consequence:** upstream's checks of these
fields could have caught a change in docling-parse's builder; here they are constants on the
predicted side and cannot fail. Nothing is lost for docling-pdf (it has no such outputs), but those
asserts are no longer evidence of anything.

Not compared, by either: page `dimension` beyond the crop box, `has_*`, cell `confidence` and
`from_ocr`, shape `coord_origin` and colour alpha, bitmap `mode` and image data.

### Stricter than upstream

1. Cell `rendering_mode` and `text_direction` are compared exactly (owner, L231 (4)); upstream read
   them into the model and never compared them.
2. Every truth cell must load as a `PdfTextCell`. Upstream's `verify_cells` returned `False` after
   the first cell that was not one, and the caller ignored the result, so a reference read as plain
   `TextCell`s would have skipped the font, widget and colour checks silently.
3. A missing reference fails unless `--update-groundtruth` (L62 (f)); upstream wrote it and passed.

### Looser than upstream (the one deliberate case)

Widget and link boxes are compared after ordering their corners (`x0 ≤ x1`, `y0 ≤ y1`), on both
sides. docling-pdf reports annotation boxes ordered (owner, L211, L212); the PDF stores three of
them reversed, and the old references keep that: `fillable_form.pdf` p1 widget 58, `1680225.pdf`
p1 links 0 and 1 (L272). With upstream's plain corner comparison these two pages fail; with the
ordering they pass. What this gives up: it can no longer see a box whose corners docling-pdf
reports in the wrong order; `test_fillable_form_widget_field_identity` still asserts that every
widget box of that page is ordered, links have no such check. For axis rectangles, which every
widget and link is, the ordered comparison is otherwise the same four-corner check.

### Environment-specific

With `DOCLING_PDF_TEST_SYSTEM_QPDF=11` (the RHEL system-library job only), `annots_01.pdf` and
`annots_02.pdf` must show exactly one extra link, the one qpdf 11.8 keeps and qpdf 12 drops (L38).
Upstream had no such job. Everywhere else the variable is unset and the check is upstream's.

### Not carried over (not comparisons)

- `render_page_smoke`: docling-core's `render_as_image` on the predicted page. On a page built by
  the adapter it would test docling-core's visualiser and the adapter, not the parser.
- The `get_table_of_contents()` and `get_meta()` calls on every document: called and discarded,
  nothing compared. `test_document_info_matches_pypdf` and the outline tests compare docling-pdf's
  outline, info and XMP.
- `_sanitize_bitmap_resources` and the line-by-line textline comparison: both disabled upstream.

## Evidence (macOS, 2026-12-15)

- **Data unmodified.** A fresh `tests/data` downloaded at the pin (the format-2 folder moved
  aside first, git-ignored under `.references/`) against the HF tree at `f6556eca`: 8,753 remote
  files, 8,753 local, every LFS SHA-256 and git blob SHA-1 equal, 0 missing, 0 extra. After the
  regression runs, every file outside `visualizations/` is still equal; that folder is where the
  pypdfium render report writes its above-tolerance images, as upstream's does.
- `pytest tests/test_regression_parse.py::test_reference_documents_from_filenames -s`: **1,076
  pages PASS, 0 FAIL** (every reference page of the dataset).
- `pytest -n 2 --dist loadfile tests/test_regression_*.py` (the CI command): 162 passed, 1 skipped
  (the opt-in editor parity run), 396 s.
- `tests/test_unit_*.py`: 2,889 passed, 204 skipped, 2 failed; the 2 are
  `test_incremental_launcher_checks_cache_before_building`, local-environmental and pre-existing
  (L359). `tests/test_unit_parse_comparator.py`: 19 passed.
- The ordered-box change is needed: with upstream's plain `rect.to_polygon()` for widgets and links,
  `fillable_form.pdf` p1 and `1680225.pdf` p1 fail (`abs(true_rect[l][1]-pred_rect[l][1])<eps`);
  with it, they pass.
- The new `isinstance(true_cell, PdfTextCell)` assert passes on all 1,076 pages, so upstream's
  silent `return False` path was never taken on this data.
- Not run here: the RHEL system-qpdf 11 job (`DOCLING_PDF_TEST_SYSTEM_QPDF=11`); its exception is
  covered by `test_qpdf11_exception` and runs in CI.
