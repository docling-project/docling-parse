# Step 4f.6a implementation report: the public Python editor on `docling_pdf._native`

## Progress note (for a successor)

- **Status: complete.** Base `2171951`; commits `85a8568` (the switch) and the commit of this file. Tree clean.
- Nothing is left for 4f.6a. What 4f.6b and 4f.7 inherit is in §8.

Inputs: `LEDGER.md` L126 (scope), L99 (Q22), L104, L105, L110–L125, L42, L60, L70; `review/step4f-scoping.md` §1,
§2, §3.9, §7 (b) b13–b18, b20–b24, §9; `review/step4f4-implementation-report.md` §3, §8, §9.

**Verdict.** The public `PdfEditor`, the shared layer `_pdf_document.py` (`_PdfDocument`, `_PdfEditing`, the page
classes) and, riding along, the pypdf compat module now run on `docling_pdf._native.PdfEditor`/`PdfEditorPage`, with
today's names, keyword parameters, return types and `pdf_errors` exceptions. Only `PdfEditor.annotations` still uses
the pybind11 engine (L113). The editor, compat, output and form tests pass, apart from 8 test cases that pin pybind11
internals. These are marked `xfail(strict=True)` for 4f.6b (§5). A corpus comparison of every document and page
read, the rebased public API against the pybind11 editor, found **0 differences in 466 documents and 4,686 pages**
(§4).

No ledger conflict found. No C, C++ or Rust code touched. No C ABI defect found. No user decision is *needed* to
continue, but §6 lists the behaviour changes that are not ledger-backed, for the host or user to accept or reject.

---

## 1. Commits

| Commit | What |
|---|---|
| `85a8568` | The switch, one seam commit: `docling_pdf/_pdf_document.py`, `docling_pdf/pdf_editor.py`, `docling_pdf/compat/pypdf/{_compat,_reader,_writer}.py`, `tests/test_regression_native_parity.py` (b17), `tests/test_unit_pdf_editor.py` (2 new tests, 3 xfail markers), `tests/test_unit_pdf_editor_safety.py` and `tests/test_unit_pdf_output.py` (xfail markers) |
| (last) | this report |

**Why one commit.** The shared base classes serve the editor and the compat reader/writer, and documents cross
between them: `PdfEditor(source=reader)`, `append(source=writer)`, `insert_page`/`overlay_page` with another
document's view. Two engines cannot share a document, and the pybind11 reader has no bytes to hand over (scoping
§3.9). A checkpoint of "adapters first, unused" would have needed throwaway tests of private helpers that the
switch's tests cover anyway. So the adapters went in with the switch, and their new logic is covered by the
existing tests plus the corpus comparison.

## 2. What moved, and every return-type and error mapping

Page views now hold a `_native.PdfEditorPage` plus the native editor they came from. A view is stale when the
native view says so, or (b15) when its document was reopened. Reopen is Python-only: it replaces the inner editor,
closes the old one, and the identity check comes before the closed check. A view of a *closed* document raises
`PdfEditError` (UNKNOWN), as before. An edit through a view resolves `view.page_no` and then edits that page number.
That is two locked calls, and the gap between them is documented on `_PageView` (b20). `PdfPages` slices use
per-index views (b23).

| Today's call (pybind11) | Now (`_native`) | Return mapping |
|---|---|---|
| `open_file/open_bytes(primary, alternatives)` + `take_open_error` | `Source.from_file/from_bytes(password)` + `PdfEditor(source, strict, read_only, preserve_page_labels)` | native load errors → `PdfLoadError(key, category)` / `PdfPasswordError(password_supplied=password is not None)`; a refused argument (NUL password) → `ValueError` |
| `open_source(other)` | `other._native.source()` | — |
| `create_empty` | `_native.PdfEditor()` placeholder in `__init__` | — |
| compat `validate_strict()` | the `strict` open option | `PdfLoadError(DAMAGED)` |
| `document_info`, `document_settings`, `outline_tree`, `named_destinations`, `page_labels`, `attachments`, `javascript` | one `info()` snapshot per property | dicts in today's shapes: outline tree rebuilt from levels (`id` = object number, `url` `""` → `None`, page 0-based); destinations `{page, kind name, arguments}` with NaN → `None`; encryption method enum `.name`; `file_size` → `size`; `viewer_preferences` `json.loads`; `xmp_metadata` = `xmp_text` |
| `form()`, `form_flags`, `field_pages` | `get_fields()` JSON, `has_form/has_xfa`, `get_pages_showing_field` | `json.loads`; compat pages − 1; missing field → `KeyError(name)` |
| `page_info`, `page_annotations`, `page_images`, `extract_text` | view properties, view `annotations` JSON, `page(n, keep_shapes=False, keep_image_bytes=True).encoded_images()`, `page(n, keep_shapes=False, keep_bitmaps=False, create_word_cells=layout).text(mode)` | `PdfBox` from `Rect`; annotations `json.loads`, compat "page" − 1; `PdfImage` with `EncodedImage.name` and b8's format/mode strings (CCITT → "raw", other → "RGB") |
| `render_page` | `page(n, renderable=True).render(scale)` | PIL `RGBA` from `pixels` |
| `object_json` | `get_object`, `trailer`, `root_object` | `json.loads` |
| `append_pages` | `append(source=Source, page_nos, before_page_no, import_outline, outline_item)`, `add_page`, `insert_page(view)` | a source's password/damage/I/O error → `PdfLoadError`, as from the old temporary reader |
| `insert_image_pages` + Python layout | `_pdf_images.pictures` (Pillow) → `_native.Picture` → `add_images` | refused argument → `ValueError` (as the Python layout raised) |
| `insert_contents_pages` + Python layout | `add_table_of_contents` | refused argument → `ValueError` |
| `add_outline_entry(spec)` incl. `before` | typed `add_outline_item`, then `move_outline_item` to `before`'s position (checked first: "before must be a bookmark with the same parent") | wrong value type (binding `TypeError`) → `PdfEditError(INVALID_EDIT)`, as the JSON spec was refused |
| `update_outline_item(changes)`, form adds/`update_form_field` | typed calls; `_UNSET` → keyword left out | same `TypeError` mapping |
| `set_encryption(prepared passwords, print levels, names)` | `encrypt(user_password, owner_password, EncryptionAlgorithm, permissions=/P bits)` | names → bits via `_PERMISSION_BITS` (b7); `"low"` print = bit 3 only; unknown algorithm → `PdfEditError(INVALID_EDIT)`; NUL → `ValueError` |
| `set_viewer_preferences(_pdf_syntax)`, `add_annotation(_pdf_syntax)` | dicts (L111) | refused value → `ValueError`; `add_annotation` result `json.loads` |
| `write_to_bytes` | `bytes(to_bytes())` | — |
| `_pdf_output.write_path` | `write_to_path` | empty path → `PdfWriteError` (L122 (1)); compat `write()` keeps returning a closed `FileIO` named after the target |
| `annotations()` (document dump) | pybind11 `pdf_editor.annotations()` over the current state written unencrypted through a second native editor on `source()` (L113) | unchanged shape |

Native errors (`_edit_error`): `stale_handle` → `PdfStaleHandleError`, `write` → `PdfWriteError`, `unsupported` →
`PdfUnsupportedError`, `invalid_edit` and `invalid_argument` → `PdfEditError(INVALID_EDIT)`, `password`, `damaged`
and `io` keep their category, anything else → `PdfEditError(UNKNOWN)`. Python range checks (`IndexError`,
`ValueError`, `TypeError`) stay in front of the native calls (b14).

**Plan additions on `PdfEditor`** (keyword-only, Q22): `page(page_no, renderable, …decode options)`, `info()`,
`source()`, `strict`/`read_only`/`preserve_page_labels` (also kept by `open()`), `remove_page(detach_references)`,
`append(outline_item)`, `overlay_page(crop, expand)`, and `add_annotation` returning the annotation (1-based link
target). `loglevel` is accepted and ignored (b22). Compat: `PdfReader` is `read_only`, `PdfWriter` is
`preserve_page_labels=False` (today's facades).

**Removed, because the native API replaces them (L60):** `_ImportReader` (→ `Source`), `_load_error`,
`_document_info`, `_settings`, `_form`, `_ANY_GENERATION`, the `_pdf_password`/`write_path` imports. **Left in place,
unused, for 4f.6b (L115, L125):** `_pdf_password.py`, `_pdf_syntax`/`_pdf_name`/`_PDF_TEXT_KEYS`, `_XML_ENCODING`/
`_declared_xml_encoding`/`_decode_xmp`, `_win_ansi`, `_outline_entries`, `_pdf_images.layout`/`PAGE_SIZES`,
`_pdf_output.write_path`. **Still used:** `_pdf_images.page_size_of`, as the size check that runs before decoding
(§8).

## 3. Test results per file

`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest …` on the build-py modules (rebuilt,
up to date at `2171951`).

| File | Before (`2171951`) | After |
|---|---|---|
| `test_unit_pdf_editor.py` | 97 passed | 96 passed, 3 xfailed (+2 new tests) |
| `test_unit_pdf_editor_navigation.py` | 10 | 10 |
| `test_unit_pdf_editor_render.py` | 10 | 10 |
| `test_unit_pdf_editor_safety.py` | 33 | 30 passed, 3 xfailed |
| `test_unit_pdf_compat.py` | 33 | 33 |
| `test_unit_pdf_output.py` | 51 passed, 2 skipped | 49 passed, 2 skipped, 2 xfailed |
| `test_unit_pdf_form_appearances.py` | 12 | 12 |
| `test_unit_native_editor.py` | 22 | 22 |
| `test_unit_native_*.py` | — | 1063 passed |
| `test_regression_locale_safety.py::TestEditorUnderCommaLocale` | — | 1 passed |
| `test_regression_native_parity.py -k document_info` (opt-in, corpus, b17 adapter) | — | 1 passed, 466 documents |
| `test_regression_native_parity.py -k test_native_matches_legacy_on_the_corpus` (opt-in, b17 adapter for text and page geometry) | — | 1 passed (§3.1) |
| `pre-commit run --files <changed>` | — | all hooks pass |

New tests: `test_editor_plan_additions` (each addition, the open options, `strict` → DAMAGED) and
`test_editor_write_refuses_an_empty_path`. Bite: dropping `outline_item` from `append` and the empty-path
`PdfWriteError` failed both.

Not run (L40): the whole suite and the corpus-wide locale test `test_all_regression_pdfs_parse_without_error`. That
test exercises the parser, not the editor, and runs for minutes. A run of it started before the Mac slept was
killed. The host saw it at PIDs 41251/41255 and it was mine.

### 3.1 Page parity with the b17 adapter

1 passed in 88 s: 466 documents, 1,021 pages (the test's page restrictions), about 99.7 M values compared. Every page compared `text.plain`, `text.layout`, `geometry.rotation (editor)` and `geometry.user_unit (editor)` against the pybind11 editor (`extract_text`, `page_info`) through `_legacy_editor`, with no mismatch. So the legacy side really is the pybind11 engine again (F1/b17), not `_native` compared with itself.

## 4. Corpus comparison of the reads (throwaway, not committed)

`/tmp/step4f6a/corpus_reads.py` opened every regression PDF in the rebased `PdfEditor` and in the pybind11
`pdf_editor`, and compared the public reads. Integral floats were normalised to ints before comparing (§6, C1).

| Read | Compared | Differ |
|---|---|---|
| pdf_version, metadata, encryption, xmp, outline, named and open destinations, layout/mode, viewer preferences, page labels, attachments, javascript, form flags, fields | 466 each | 0 |
| page annotations | 4,685 | 0 |
| page geometry (5 boxes, rotation, user unit) | 4,686 | 0 |
| load success/failure | 466 | 0 |

On one page (`8313873609013042575-4.pdf` p1), the pybind11 `page_annotations` raises `UnicodeDecodeError` (a name
that is not UTF-8). The native read returns the annotations (§7, P1).

## 5. Tests that pin pybind11 internals (4f.6b's rewrite list, b18)

Marked `xfail(strict=True, reason=… 4f.6b (b18))`, so they fail loudly if they start passing:

- `test_unit_pdf_editor.py::test_reader_has_no_editing_surface`, `::test_reader_has_no_document_level_editing`,
  `::test_reader_cannot_create_content`: `hasattr(reader._native, <pybind11 name>)`. The native editor has
  `remove_page`, `add_annotation`, `add_attachment`, `draw_text` and `clear_outline`. The behaviour to pin instead:
  a reader's edits are refused (`read_only`).
- `test_unit_pdf_editor_safety.py::test_insert_handle_is_stale_when_page_moves_before_python_receives_it`: a proxy
  for `editor._native` with the positional pybind11 signature.
- `test_unit_pdf_editor_safety.py::test_blocked_editor_getter_releases_the_gil[is_open|is_editing]`: pybind11
  getters. Note: a FIFO source now blocks in `Source.from_file`, before any editor lock.
- `test_unit_pdf_output.py::test_failed_path_write_preserves_existing_file_and_cleans_up[fsync|replace]`:
  monkeypatches `_pdf_output.os`, which goes with L125 (1).

These still pass but pin internals:

- `test_unit_pdf_editor.py` `writer._native` lacking `annotations` (`:2395` area). It passes only because the
  native class also lacks that name.
- `test_unit_pdf_editor_safety.py` monkeypatch of `_pdf_images.pictures` (`:211`).
- `test_unit_pdf_compat.py:11` imports `PdfEditablePage, PdfPage` from `_pdf_document`.

## 6. Behaviour changes

Ledger-backed:

- L114 destinations: integer pages are now read as 0-based pages by the engine. 0 corpus items are affected.
- b6/F4: `set_xmp_metadata` with a str declaring an encoding docling-pdf cannot write raises `PdfEditError`. It was a
  bare `LookupError`.
- F5/Q22: `add_annotation` returns the annotation. It returned `None`.
- b20: an edit through a page view is two locked calls, not one generation-checked call.
- b22: `loglevel` is ignored, so native ERROR records (for example "could not process buffer by qpdf" on a damaged
  input) now reach stderr where `"fatal"` silenced them.
- b23: slices are per-index views.

**Not ledger-backed, for the host or user to accept or reject** (I did not decide them; each is the closest to
today's behaviour that the native surface allows):

- **C1.** Destination `arguments` are floats (`110.0`), where the pybind11 editor kept the PDF's integers (`110`).
  They compare equal; only `type()` differs.
- **C2.** A destination kind that is not one of the eight standard names (for example `/Foo`), or a missing kind,
  is `"kind": None`. The pybind11 editor reported the name. A non-numeric argument is `None`, where it was the JSON
  value. `DocumentInfo` only has the `unknown` code and float arguments. Neither occurs in the corpus.
- **C3.** Error *messages* are the native ones (for example `"page_no 9 out of range; expected 1..2"`). Every
  exception *type* and category the tests pin is unchanged.
- **C4.** A strict-load failure's `PdfLoadError.key` is the source's description (path, `<bytes>`, stream name). It
  was `"<source>"`.
- **C5.** `PdfEditor(read_only=True)` or `PdfEditor(strict=True)` without a source raises `ValueError`. These options
  are new, so nothing changes for existing calls.

## 7. Bugs and findings

Introduced by 4f.6a and fixed before the commit:

- **I1.** `PdfEditorPage.__repr__` read the removed `_index` slot. mypy found it in pre-commit, and it now reads
  `page_no` ("stale" once stale).
- **I2.** A placeholder empty editor with `read_only` was refused natively ("an empty document is neither strict nor
  read-only"). The placeholder is now a plain empty editor.
- **I3.** A view of a closed reader was accepted by native `overlay_page`, because the view keeps the engine alive.
  `_live()` now refuses a closed document, as before.
- **I4.** The reopen identity check ran after the closed check, so reopened views said "closed" and not stale. The
  order is fixed.

Pre-existing, not critical (L42), proposed for the backlog:

- **P1 → B52.** The pybind11 editor's `page_annotations` raises `UnicodeDecodeError` on a non-UTF-8 name
  (`8313873609013042575-4.pdf` p1). The public API no longer goes through it, so this only remains in the legacy
  engine (5b).

Upstream: none.

## 8. Notes for 4f.6b and 4f.7

- 4f.6b deletions: everything listed as "left in place" in §2 is now unreferenced except `page_size_of`. It is the
  only check that refuses a bad `page_size` *before* the image is decoded
  (`test_unit_pdf_editor_safety.py:558`: `add_image(image=b"", page_size=(100, inf))` → `ValueError("finite")`).
  Deleting it needs a replacement check, or the native refusal moved before decoding.
- 4f.6b: the xfail list in §5; the parity test's B42 counter (L118 (2)); docs (`docs/editing.md`, README) for the
  new keywords (b25); `scripts/benchmarking/*` call `pdf_parsers.set_loglevel("fatal")`, which no longer quiets
  the editor; the native log level is the `_native` one.
- 4f.7 (compat by composition): `_compat.py` still uses `_source_of`, `_source_page_count`, `_page_handle` and
  `self._native.append` (private). The stale check of an appended source's views is now "re-check every view after
  reading the selection" (b20). `before` in `add_outline_item` is "check the sibling, add, then
  `move_outline_item`" in the shared layer. The compat half of L114 is still open.
- `annotations` (L113) now costs a second parse and write of the document per call.
