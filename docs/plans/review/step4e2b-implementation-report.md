# Step 4e.2b implementation report: document edits, forms, annotations, attachments, scripts, editor reads and page views in C and C++

Inputs: `LEDGER.md` (L40, L42, L60, L70, L99 Q22 Q24 Q26, L101, L102 D9), `review/step4e-scoping.md` §3.6,
`review/step4e2a-implementation-report.md`, `docling_pdf/pdf_editor.py` (names, parameters, result shapes),
`src/engine/docling_editor.h` (generation, `page_info`, `page_annotations`, `form`, `form_flags`).
Base: `8df2f77` (branch `main`). Commits: `b2f273a`, `6aa5687`, `6a3e7e7`, `f15fdd6` and the commit of this file. Range `8df2f77..HEAD`.

**Verdict.** 4e.2b's scope is in. The C ABI (36 new functions, 138 → 174) and the C++ SDK gain the document edits
with plain values, the form edits, `add_link` and `remove_annotations`, attachments, scripts, the editor reads
(`get_fields`, `has_form`, `has_xfa`, `has_form_on_page`, `get_attachment`) and page views (`get_page` →
`dpdf_page_view_t` / `PdfEditorPage`) with live box, rotation, user unit and annotation reads. `STALE_HANDLE` is now
produced. L102 D9 is in: C `before_page_no` 0 (append, duplicate_page) is after the last page, resolved by the
engine under the lock; C++ `nullopt` maps to it. 124 new `editor.tsv` rows pass in C and C++ (724 in all); an
eight-value bite fails on exactly those eight rows in each runner. The 600 existing rows are unchanged.
`docling_editor.h` is not touched. No user decision; five host choices are listed in §6.

---

## 1. Commits and files

| Commit | What |
|---|---|
| `b2f273a` | C ABI and C++ SDK: the edits, reads, page views, `dpdf_bytes_release`; D9 in `append` and `duplicate_page` |
| `6aa5687` | fix: `dpdf_editor_get_fields` read each field's name after moving the field (introduced in `b2f273a`, found by the rows) |
| `6a3e7e7` | `editor.pdf` fixture (`make_fixtures.py`: a text field on pages 1 and 2, a checkbox, two links, one with a legacy integer destination); 124 `editor.tsv` rows; the runners' new ops, `read` and `view` verbs and `then=` |
| `f15fdd6` | spec §1.3, §10, §11 (tables, page views, D9 wording, B43 list), §12; the two header comments on what makes a view stale |
| (last) | this report |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `tests/c/c_consumer.c`,
`tests/cpp/test_sdk_conformance.cpp`, `tests/conformance/make_fixtures.py`, `tests/conformance/editor.pdf` (new),
`tests/conformance/editor.tsv`, `docs/api/spec.md`. The other fixtures regenerate byte-identical.

## 2. API added

Spec §11 has the full tables. In short (C `dpdf_editor_…` / C++ `PdfEditor::…`, today's Python names):

- Document: `add_metadata`, `set_xmp_metadata` (bytes; NULL removes), `set_page_layout`, `set_page_mode`,
  `set_open_destination` (C 0 / `nullopt` removes), `set_page_label`, `add_named_destination`,
  `remove_outline_item`, `move_outline_item`, `clear_outline`.
- Forms: `update_form_field_values` (returns the count; `flatten`), `set_need_appearances_writer`,
  `flatten_annotations`, `remove_form_field`.
- Annotations: `add_link`, `remove_annotations` (returns the count; one page per lock, as Python; `Link` and `/Link`).
- Attachments: `add_attachment`, `remove_attachment` (bool), `get_attachment` (caller-owned bytes, new
  `dpdf_bytes_release`). Scripts: `add_js`, `remove_javascript` (count).
- Reads: `get_fields` (JSON by fully qualified name, `pages` 1-based), `has_form`, `has_xfa`, `has_form_on_page`.
- Page views: `dpdf_editor_get_page`, `dpdf_editor_get_page_no` (another editor's view: `INVALID_ARGUMENT`),
  `dpdf_page_view_page_no`, `_box` (`DPDF_BOX_*`), `_rotation`, `_user_unit`, `_annotations` (JSON, link `page`
  1-based, b15 legacy integer destination has none, B42), `_retain`/`_release`. C++ `PdfEditorPage` (retaining
  handle) with `mediabox()` … `artbox()`, `rotation()`, `user_unit()`, `annotations()`, `page_no()`.

## 3. What was run

| Run | Result |
|---|---|
| `c_consumer` (slice + docinfo + editor) | 724 rows, 0 failures (600 + 124) |
| `sdk_conformance` | 724 rows + closed, 0 failures |
| Row bite: eight expectations changed in a scratch copy (a named destination's name, a checkbox value, a stale view read as valid, a valid view after an append at the end read as stale, a crop box, a link's 1-based `page`, `remove_annotations`' count, D9's appended page text) | C: 8 failures, C++: 8 failures, exactly those rows |
| Memory checks, once, C and C++ runners over all 724 rows (`/tmp/step4e1/san/build.sh`, address + undefined behaviour, `detect_container_overflow=0` as in 4a.2 D10: the known false positive with the uninstrumented bundled qpdf, seen again in `qpdf::impl::Writer::enqueue`) | no use of freed memory, no undefined behaviour; 724/724 in both |
| Bite for the new owner: the view does not retain its editor | both runners stop at the first view row that releases the editor before reading: use of freed memory |
| ctest `build-native` | 12/12 |
| ctest `build-py` (rebuilt) | 20/20 |
| `cargo test --locked` (1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | all suites ok (20 tests) |
| `uv run pre-commit run --files <changed files>` | passed (ruff reformatted `make_fixtures.py` once; fixtures regenerated identical) |

Expected values came from exploratory rows in `/tmp/step4e2b/conf` (outside the repo) and from today's Python
`PdfEditor` on the same files (named destination order, page texts after the two flattens, page 2's annotations
before and after `flatten_annotations`, `get_fields`).

Not run (L40): no data-race check. A view holds only its editor pointer, an immutable index and generation; every
read goes through the engine's existing lock (`check_generation` under it), and the only state shared across
threads is the existing atomic refcount, so the detached-pages race case was not extended. No full pytest, no
Python conformance (Python does not read `editor.tsv`; the ABI change is additive), no corpus.

## 4. Deviations and choices

- `dpdf_editor_get_fields`' JSON has no `bboxes`: Python's `bboxes` is a typed `PdfBox` copy of `rects`; `rects`
  carries the same numbers.
- Pages appended after the last page keep views valid (the engine's `touch(not at_end)`); the draft rows expected
  `stale_handle` and were corrected; a row proves `duplicate_page … before 1` makes them stale. Header comments and
  spec say so.
- The C++ runner treats a box kind the typed calls cannot name as `invalid_argument`, the convention of the `doc`
  tables (§10).
- Skipped Python conveniences (built on other calls or 4f): `remove_links`, `get_form_text_fields`, `add_uri`
  (`add_annotation`, 4f), the XMP `str` form, `"#rrggbb"`.

## 5. Findings

- **Introduced:** one, fixed in the step (`6aa5687`): `get_fields` moved each field into the result before reading
  its name (C++17 evaluates the right side of `=` first), so the read failed with "cannot use at() with null".
- **Pre-existing:** B43 widened through the new API: most refused document edits (`add_metadata`, page layout and
  mode, page labels, the outline, `set_need_appearances_writer`, `remove_form_field`, `add_link`) turn `is_modified`
  true; bytes and page count unchanged (rows marked); a refused `update_form_field_values` does not. Documented in
  spec §11, not fixed.
- **Upstream:** none.

## 6. Open decisions

None for the user. For the host (not implemented, each needs an API choice):

1. `get_pages_showing_field`: returns a list of views, a new ABI pattern (an array of handles); the pages are in
   `get_fields`' `"pages"` today.
2. Views as edit arguments: Python's `insert_page`, `add_page`, an overlay with a source page view.
3. Whether `duplicate_page` and `insert_blank_page` should return views, as Python does (D11 returns numbers).
4. A view's `images`.
5. Whether to keep C's `0` sentinel for `set_open_destination` (removes) and `before_page_no` (D9, after the last),
   with C++ refusing an explicit 0 in their place.

Nothing else is left from the brief.
