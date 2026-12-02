# Step 4e.2c implementation report: page views as results and edit arguments in C and C++

Inputs: `LEDGER.md` L103 (the host's decisions on the 4e.2b report's §6), L99 Q22 (today's Python is the spec),
`docling_pdf/pdf_editor.py` (`:243` `get_pages_showing_field`, `:332` `overlay_page`, `:419` `add_page`, `:423`
`insert_page`, `:439` `insert_blank_page`, `:495` `duplicate_page`), `docling_pdf/_pdf_document.py` (`_PageView`,
`_overlay`, `_insert_page`, `_get_pages_showing_field`, `images`), `src/pybind/edit_bindings.h` (how the legacy
binding resolves another document's page: `other.get_source(other_generation)`).
Base: `32d187e` (branch `main`). Commits: `0134fea`, `53aa361` and the commit of this file. Range `32d187e..HEAD`.

**Verdict.** L103 items (1)–(3) are in. Item (4) is left to 4f (§4), and (5) was already accepted. The changes:
- New: `get_pages_showing_field`, which returns a list of views.
- New: `insert_page` and `add_page`, which take a view.
- Changed: `overlay_page` now takes a source page view instead of a source and a page number.
- Changed: `duplicate_page` and `insert_blank_page` now return views.

The C ABI has four new functions (173 → 177 `DPDF_API` declarations), and three changed signatures. 26 new
`editor.tsv` rows pass in C and C++ (750 in all); an eight-value bite fails on exactly those eight rows in each
runner. One existing row changes its expected value (§3). `docling_editor.h` is not touched. No user decision is
open, and no API choice was left unsettled by Python (§5).

---

## 1. Commits and files

| Commit | What |
|---|---|
| `0134fea` | C ABI and C++ SDK; the C and C++ runners (source-page views, returned views, the `get_pages_showing_field` read); 26 rows; the one changed overlay row and its comments |
| `53aa361` | spec §1.3, §10 (source-page tokens, the new read), §11 (tables, how a view is resolved as a source, the B43 note), §12 |
| (last) | this report |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `tests/c/c_consumer.c`,
`tests/cpp/test_sdk_conformance.cpp`, `tests/conformance/editor.tsv`, `docs/api/spec.md`. No new fixture.

## 2. API

| C | C++ (`PdfEditor`) |
|---|---|
| new `dpdf_editor_get_pages_showing_field(const ed, name, dpdf_page_view_t*** views, size_t* count, err)`, new `dpdf_page_views_release(views, count)` | `std::vector<PdfEditorPage> get_pages_showing_field(const std::string&) const` |
| new `dpdf_editor_insert_page(ed, const dpdf_page_view_t* page, before_page_no, dpdf_page_view_t** out, err)` | `PdfEditorPage insert_page(const PdfEditorPage&, int before_page_no = 1)` |
| new `dpdf_editor_add_page(ed, const dpdf_page_view_t* page, dpdf_page_view_t** out, err)` | `PdfEditorPage add_page(const PdfEditorPage&)` |
| changed `dpdf_editor_overlay_page(ed, page_no, const dpdf_page_view_t* source_page, over, fit, ctm_or_null, crop, expand, err)` | `void overlay_page(int, const PdfEditorPage& source_page, const OverlayOptions& = {})` |
| changed `dpdf_editor_duplicate_page(…, dpdf_page_view_t** out, err)`, `dpdf_editor_insert_blank_page(…, dpdf_page_view_t** out, err)` | `PdfEditorPage duplicate_page(…)`, `PdfEditorPage insert_blank_page(…)` |

**How a view is resolved, as in Python.** A view used as a source page may come from this editor or from another
one. It works like the legacy binding, which reads the source document's bytes and checks the view's generation:
1. The view's own editor gives the bytes it holds now, and checks the view's generation under its own lock. A view
   whose editor's page list has changed is `STALE_HANDLE`, as Python's `PdfStaleHandleError`. In that case
   `is_modified` stays false, which I checked against today's Python.
2. The edit then runs under this editor's lock. The two locks are never held at once.

The view is retained by its caller, not by the edit. Each new page's view is built from the index and generation
the engine returns under the edit's lock.

`get_pages_showing_field` reads the pages and the generation under one lock. A name that does not exist, or a
document with no form, gives `INVALID_ARGUMENT`; that is Python's `KeyError`, handled the same way as
`get_attachment`.

`insert_page` takes `before_page_no` in `1 … page_count + 1`. An explicit 0 is refused, as in Python.
`add_page` puts the copy after the last page, resolved under the lock. Neither imports outline items; the legacy
binding's default is `import_outline=false`.

## 3. What was run

| Run | Result |
|---|---|
| `c_consumer` | 750 rows, 0 failures (724 + 26) |
| `sdk_conformance` | 750 rows + closed, 0 failures |
| Row bite, in a scratch copy, eight expected values changed. The rows involved: two `get_pages_showing_field` rows (one after `remove_page`), a copy of this editor's page that lands at page 4, a copy of a page rotated just before, the `insert_page` returned number, a stale view treated as valid, the changed overlay row, the view `duplicate_page` returns | C: 8 failures, C++: 8 failures, exactly those rows |
| Memory checks, once, both runners, all 750 rows. Address and undefined-behaviour checks via `/tmp/step4e1/san/build.sh`, with `detect_container_overflow=0` as in 4a.2 D10 | no use of freed memory, no undefined behaviour; 750/750 in both |
| Bite for views that cross editors: in a copy of the source, a view no longer retains its editor. Run on one cross-editor row (`insert_page slice.pdf 1 1`); the runner releases the other editor as soon as it has the view | both runners: use of freed memory on that row |
| ctest `build-native` / `build-py` (rebuilt) | 12/12, 20/20 |
| `cargo test --locked` (1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | all suites ok |
| `uv run pre-commit run --files <changed files>` | passed |

**The existing rows.** Rows that read through `do=overlay_page:…` keep their arguments and values: the runner
now takes a view of the named file's page in another editor. Only one row changes:
- `slice.pdf edit overlay_page 1 pages.pdf 6 …` was `invalid_edit 1 unchanged` and is now
  `invalid_argument 0 unchanged`.
- Before, the engine refused a source page past the last after it had already copied the document (B43). Now
  `get_page` on the source editor refuses that page before any edit, which is how Python behaves (an `IndexError`
  from `get_page`).
- The rows for `duplicate_page` and `insert_blank_page` keep their numbers: the `edit` verb reads `page_no` from
  the returned view. A wrong generation in that view would read as `stale_handle`.

The expected values were checked against today's Python on the same files:
- `get_pages_showing_field(name='name')` gives `[1, 2]`.
- Overlaying `slice.pdf` page 2 onto its own page 1 gives the text `Hello world\nRotated`.
- A stale source view raises `PdfStaleHandleError` with `is_modified` false.

Not run (L40): no data-race check. A source view is read under its own editor's lock, then the edit runs under
this one's; there is no new shared state. No full pytest, no Python conformance, no corpus.

## 4. Deviations and choices

- `overlay_page` keeps `crop` and `expand` (F3). Python's public `overlay_page` has no such parameters, but its
  `_overlay` does, and plan §7.1 item 3 names them. Only the source argument changed to match Python.
- Item (4), a view's `images`, goes to 4f. Python's `images` is not a plain read: it decodes the page (its
  docstring says "Decodes the page") and exports each image's bytes as `PdfImage` (jpeg, jp2, jbig2 or raw
  samples). That is the image export of 4f (L99 Q24), and `dpdf_editor_page` already decodes a page with its
  images.
- In Python, `insert_page`, `add_page` and `overlay_page` also accept views from a pypdf reader or writer. C and
  C++ have no such document, so a view always belongs to an editor. The spec says so.
- C's `get_pages_showing_field` returns an array the caller owns, freed with `dpdf_page_views_release`. This is
  the C form of Python's list. The C++ method moves each view into a `std::vector` and frees only the array.

## 5. Findings and open decisions

- **Introduced:** none found.
- **Pre-existing:** B43 for `overlay_page` (a source page past the last) can no longer be reached, because that
  page is now refused before the edit; `draw_text` still has it. The spec's note is updated.
- **Upstream:** none.
- **Open:** none for the user, and none for the host. Python settled every choice; the C array shape is the only
  ABI form added.
