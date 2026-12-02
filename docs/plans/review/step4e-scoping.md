# Step 4e scoping: PdfEditor core (plan §7.1, §8, §9.1, §10, §14 "4e", §15.1)

Read-only investigation at `0105a39` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1, U8, U9, L12 D3, L40, L42,
L54, L60, L62 (3)/(e), L63, L70, L87–L98, backlog B1–B42), plan rev 3 §3, §4, §7, §8, §9, §10, §12.3, §12.4, §14
"4d"–"5b", §15.1, Appendix T36, `docs/api/spec.md` (§1, §5, §5.1, §8, §10, §11), `review/step4d-scoping.md` (model and
its §1.3), the 4d implementation reports, and the code: `src/engine/docling_editor.h`, `src/edit/*.h`,
`src/pybind/edit_bindings.h`, `src/pybind/pdf_{reader,writer}.h`, `src/capi/docling_pdf.cpp`, `include/docling_pdf.h`,
`include/docling_pdf.hpp`, `docling_pdf/{__init__,pdf_editor,_pdf_document}.py`, `docling_pdf/compat/pypdf/`,
`src/parse/pdf_decoders/{document,page,page_storage}.h`, `src/engine/docling_threaded_parser.h`,
`tests/test_unit_pdf_editor*.py`, `tests/test_unit_pdf_compat.py`. Docling: the read-only checkout
`<dev>/docling_release` at `df8e97d0` (branch `feat/form-field-classifier`; L88 read
`e034779b`); docling-core at `cad9c48c`. Line numbers are at `0105a39`.

**What was run.** Probes in `/tmp/step4e-probe/` (outside the repo), with the in-tree modules (built 10:18 on
2026-12-02, after the last native source commit) and the `/tmp/step3b1/build-native` build flags:
(1) `probe_atomic.py`: 11 refused edits through the legacy native `pdf_editor`, each on an untouched and on an
already-edited document: output bytes, `is_editing` and generation before and after; write determinism;
(2) `probe_append.py`: appending damaged documents, looking for a failure part-way (none found);
(3) `probe_editor_page.cpp`: every page of the 466 corpus documents (4,686 pages) decoded three ways, finalized and
compared: the parser worker's route (one-page isolated copy, `make_thread_safe_page_decoder`), the editor's read
route (the live document decoder's QPDF, as `docling_editor::decode_page`, `docling_editor.h:1139-1154`) and its edit
route (a clone parse of the same bytes, as `clone_source`); compared: `page_storage::get` without timings, word and
line cells (text and box); a second run, on a 22-document sample, with object references masked and a render at
scale 1 of each document's first page. Nothing was built into
the repo, installed or committed. The only write in the repo is this file.

**Short version.**

- **Nothing of the editor is on the new surface yet**, and **no external caller uses the editor**: Docling and
  docling-core do not import `PdfEditor`, `PdfReader`, `PdfWriter` or `pdf_editor` (`git grep`). The callers are
  in this repo: the legacy Python `PdfEditor` (~70 public methods over the pybind11 `pdf_editor`) and the pypdf compat
  module. The editor C ABI is needed for the port because the pybind11 module goes in 5b, and for U1/U9.
- **The engine is ready.** `docling_editor` (2,205 lines) already has the lock, the generations, the error
  categories, the clone-on-first-edit, the snapshot and the locale guard. 4e is a C ABI over it plus two small
  additive public methods (a finalized page decode; a read hook for the 4d builder), not an engine change.
- **`page(n)` equals the parser's page** on the corpus except a non-public colour-space description string that names
  object numbers (the one-page copy renumbers them): §3.3, probe 3.
- **Atomicity per failure class** (L62 (e)): refused edits leave the output bytes unchanged (22 of 22) and the
  generation unchanged, but 6 of 11 refused *first* edits flip `is_editing` (`is_modified`) to true; an edit that
  fails after its first change is not rolled back (by design, pre-existing). §3.6; backlog **B43**.
- **Biggest open question is the API shape (A1).** Today's Python `PdfEditor` is a released keyword API with page
  numbers and pypdf-flavoured names; the plan's §7.1 sketch uses page handles and other names. U1 allows one of them.
- **Split: four serial sub-steps**, one Codex review after the last: **4e.1** C/C++ editor core (handle, open/create,
  `page(n)`, `info()`, `source()`, write, raw objects) with the editor-path finalization proof under ASan/UBSan and
  one TSan case; **4e.2** C/C++ edits and the editor-only reads; **4e.3** Python `_native.PdfEditor` and one corpus
  run; **4e.4** Rust and the final checks (§6).
- **Recommended cuts:** no legacy Python rebase in 4e (all of it in 4f, A2); no write sink (A4); operations whose
  input is PDF syntax, a JSON spec, an image, a password or TOC layout move to 4f with O6/O7 (A3).

---

## 1. Gap table

### 1.1 What exists, per layer

| Capability | Native (`docling_editor`, `src/edit`) | pybind11 / legacy Python | C / C++ / Python `_native` / Rust |
|---|---|---|---|
| open (file, bytes, source; password + candidates), open error | `open_file`/`open_buffer`/`open_source`, `take_open_error` (`docling_editor.h:900-936`) | `pdf_editor.open_*`; `_PdfDocument._open` with `_pdf_password` candidates | none |
| create empty, close, is open, is editing | `create_empty`, `close`, `is_open`, `is_editing` (`:938-972`) | `PdfEditor()`, `close`, `is_modified` (`pdf_editor.py:128-130`) | none |
| strict (F1), read-only (F7), preserve page labels (F6) | `validate_strict` (`:1028`); read-only = the `pdf_reader` class publishing no edits (`pdf_reader.h`); `preserve_page_labels` constructor flag (`:77`) | compat only (`compat/pypdf/_compat.py:45-58`, `PdfWriter(preserve_page_labels=…)`) | none |
| page count, page list state, handle check, generation | `page_count`, `page_list_state`, `validate_page_handle`, `generation` (`:974-1006`) | `PdfPages`, `_PageView` (`_pdf_document.py:302-703`) | none |
| page boxes, rotation, user unit **without decoding** | `page_info` (`:1038`) | `_PageView.mediabox` … (`_pdf_document.py:325-357`), compat `page.mediabox` | none (the parser `Page` has geometry after decode, in the cell frame, not the raw boxes) |
| page text, render, images | `extract_text`, `render_page` (1-based, no generation), `page_images` (`:1075-1188`) | `extract_text`, `render_page`, `images` | parser `Page` only |
| decoded `Page` from the editor | `decode_page` (private, no finalization, `:1139-1154`) | none | none |
| document-level reads | `document_info`, `document_settings`, `page_labels`, `named_destinations`, `outline_tree`, `attachments`, `javascript`, `annotations` (`:1008-1025`, `:1196-1210`, `:1728-1834`) | `metadata`, `encryption`, `outline`, … (`_pdf_document.py:705-947`) | parser `DocumentInfo` (4d); no editor route |
| form reads | `form` (typed list), `form_flags`, `field_pages`, `has_form_on_page` | `get_fields`, `has_form`, `has_xfa`, `get_pages_showing_field` | none (L88: no form in `DocumentInfo`; widgets on the parser page) |
| page annotations (incl. link targets, §10 row "links") | `page_annotations` → `pdf_annotation_ops::read` (JSON, 0-based `page`) | `PdfEditorPage.annotations` | none |
| attachment bytes | `attachment_data` | `get_attachment` | none (metadata in `DocumentInfo`) |
| raw objects (L12 D3) | `object_json(id, depth)` with `0`/`-1` sentinels (`:1051`) | `get_object`, `trailer`, `root_object` (`pdf_editor.py:175-194`) | none |
| page edits | `remove_page`, `move_page`, `rotate_page`, `set_page_box`, `transform_page`, `scale_page`, `flatten_page_rotation`, `duplicate_page`, `insert_blank_page`, `overlay_page`, `append_pages`, `draw_text`, `insert_image_pages`, `insert_contents_pages` | ~25 Python methods | none |
| document edits | `set_info`, `set_xmp`, `set_page_layout`/`mode`, `set_viewer_preferences` (PDF syntax), `set_open_destination`, `set_page_label` (0-based), `add_named_destination`, outline (`add_outline_entry`/`update_outline_item` take JSON specs; `remove`/`move`/`clear` take ids) | ~20 Python methods | none |
| forms, annotations, attachments, scripts | `set_form_values`, `set_need_appearances`, `flatten_annotations`, `add_form_field`/`update_form_field` (JSON specs), `remove_form_field`, `add_annotation` (PDF syntax), `add_page_link`, `remove_annotations`, `add`/`remove_attachment`, `add`/`remove_javascript` | ~20 Python methods | none |
| output | `set_encryption`/`clear_encryption` (password bytes), `set_output_options`, `write_to_memory` (shared immutable snapshot) | `encrypt` (with `_pdf_password` preparation), `to_bytes`, `write(target)` (`_pdf_output.py` safe replacement) | none |
| snapshot for the parser (D-N16) | `get_source()` (original bytes while reading, the snapshot while editing), `take_import_source` (moves a parsed QPDF) | used by `append`/`overlay` between editors | none |
| error categories | `pdf_edit_error`: load categories + `invalid_edit`, `stale_handle`, `write`, `unsupported` (`edit_error.h`) | `PdfEditError` and friends | codes 10–12 reserved (`spec.md:74-76`) |

### 1.2 What 4e adds (every row in all four languages, U1)

One `dpdf_editor_t` handle family over `docling_editor`, as plan §9.1's `editor` row, with the corrections of §8:
open/create, `page(n)` (a finalized `Page`, the same `dpdf_page_t` the parser returns), `info()` (the 4d
`DocumentInfo` over the editor's current document), `source()`, write to a buffer, raw objects, the edits and editor
reads in scope (A3), the three edit error codes live. Names follow A1.

### 1.3 Pushed out of 4e (each has a home)

| Item | Home | Reason |
|---|---|---|
| Rebasing the legacy Python `PdfEditor` and the compat module on `_native` | 4f (A2) | the migration rule; partial rebasing twice costs more than once |
| Password candidates on open, output password preparation, `set_encryption` | 4f (A3, O6) | O6 decides whether native prepares passwords; a 4e byte-level `set_encryption` would change meaning in 4f |
| `set_viewer_preferences`, `add_annotation` (F5) | 4f (A3, O7) | their input is PDF syntax (plan §7.2 row 2, D-N5) |
| `add_outline_entry`, `update_outline_item`, `add_form_field`, `update_form_field` | 4f (A3, O7) | JSON specs need the published schemas (plan §9.1, D-N5) |
| `insert_image_pages`, `insert_contents_pages` (TOC) | 4f | §7.2 image import and TOC layout |
| `write_to_path`, XMP text decoding, permission names | 4f | §7.2 (and 4d §1.3) |
| Deleting `pdf_outline_ops::read` | 4f/5b, asked then (L60) | its callers are the pybind11 `outline_tree` behind `PdfEditor.outline` **and** the TOC builder (`_pdf_document.py:1415`), both 4f |
| B42 (integer page in the legacy editor's destinations) | 4f | decided when the legacy editor rebases (4d F2) |
| `name` (XObject key) on `EncodedImage`, needed by compat `page.images[i].name` | 4f, if the compat rebase needs it | `page_images` has it; `EncodedImage` does not (spec §9); additive |
| Editor write sink | dropped or later (A4) | no consumer; the snapshot is in memory anyway |

---

## 2. What the callers consume today

**Docling and docling-core: nothing.** `git grep` for `PdfEditor`, `pdf_editor`, `PdfReader`, `PdfWriter`,
`compat.pypdf` in `docling_release` (`df8e97d0`) and `docling-core` (`cad9c48c`) finds no use; Docling's PDF
editing needs, if any, go through pypdfium2. Docling reads document-level data only through the parser (4d, L88).
So no Docling migration note is needed for 4e.

**The legacy Python `PdfEditor`** (`pdf_editor.py`, 1,034 lines, over `_pdf_document.py`, 1,905 lines): keyword-only
methods with 1-based `page_no` arguments resolved against the current page list (`_page_no_index`,
`pdf_editor.py:209-216`), so ordinary calls never see a stale handle; only `PdfEditorPage` views
(`get_page(page_no=)`) carry a generation. Names partly pypdf-flavoured (`add_metadata`, `add_js`,
`set_need_appearances_writer`, `update_form_field_values`, `to_bytes`, `write(target=)`). It adds Python-only
semantics that plan §7.2 moves native in 4f: password candidates, PDF-syntax builders, safe file replacement, TOC
layout, XMP decoding, Pillow image import. Tests: `test_unit_pdf_editor.py` (90), `_navigation` (10), `_safety` (25),
`_render` (6), `test_unit_pdf_output.py` (18), `test_unit_pdf_form_appearances.py` (10).

**The compat module** (`compat/pypdf/`, 631 lines plus the pypdf-shaped classes of `_pdf_document.py:302-703`):
0-based by contract; uses `strict` (F1), `preserve_page_labels` (F6), the read-only class (F7), raw page boxes without
decoding (`page_info`), page images with their XObject names, `take_import_source`. Tests:
`test_unit_pdf_compat.py` (19).

**What this means for 4e:** the only consumers of a 4e C ABI that exist are the two Python layers, and they move in 4f.
4e's own consumers are the conformance runners and the new `_native`/C++/Rust users U1 and U9 ask for.

---

## 3. Design points

### 3.1 Handle family and lifetime

- `dpdf_editor_t`, reference-counted like every handle (spec §1.2). Created by
  `dpdf_editor_open(const dpdf_source_t*, options, dpdf_editor_t** out, err)` and `dpdf_editor_create_empty(...)`.
  The editor shares the source's byte buffer (`open_buffer` takes a `shared_ptr`, `:918`): no copy, as the parser.
- Open options: `strict` (F1: `validate_strict` after the open, `DAMAGED` on warnings), `read_only` (F7: a flag in the
  C handle; every edit call fails with `INVALID_EDIT` before reaching the engine), `preserve_page_labels` (F6, the
  constructor flag, default true as today). Open errors map `take_open_error`'s category onto the load codes, as
  `dpdf_parser_load` does. One password: the source's (password candidates are O6, 4f).
- Everything an editor returns is detached and outlives it: `Page` (finalized storage, §3.3), `DocumentInfo` (the 4d
  snapshot), `Source` (shared immutable bytes), written bytes. The last release destroys `docling_editor`.
- C++ `PdfEditor` move-only with `close()`; Python rejects `copy`/`deepcopy` (plan §9.3); Rust not `Clone`, as
  `Parser`. Python context manager.
- No prepared sources on the new surface: `take_import_source` moves a parsed QPDF between objects
  (`docling_editor.h:1241-1253`), which plan §7.1's isolation rule ("what crosses between editors is a `Source`")
  forbids for the new API. It stays a legacy optimisation until 4f/5b.

### 3.2 Locking and concurrency

- `docling_editor` holds one recursive mutex for the whole of every public call (`:389`, the class comment `:48-55`),
  and installs the C-locale guard in `guarded()` (`:467-493`). The C layer adds no lock of its own (the `read_only`
  flag is immutable after open).
- **Claim (b3):** an editor may be called from any thread; calls are serialised by its lock; a page, info, source or
  buffer it returned may be used on any thread while the editor goes on editing (they hold nothing of the editor).
  This is what the legacy binding already allows (GIL released around each call). Release while another thread is
  inside a call on the same handle is a caller error in C (spec §1.4 pattern); C++/Rust rule it out by ownership;
  Python serialises `close()` with in-flight calls (4a.3's pattern).
- Rust `PdfEditor: Send + Sync` (methods take `&self`; the native lock serialises).
- A `page(n)` decode holds the editor lock (up to the decode time of the page; legacy `extract_text` does the same).
- **One TSan case (4e.1):** thread A edits page 1 (rotate, set box, remove) and calls `page(n)`/`info()` in a loop;
  thread B renders and reads the text of a page taken from the editor before; thread C calls `page_count`; 200
  iterations; bites: a call without the editor lock, a page that keeps a decoder reference.

### 3.3 `page(n)` with editor-path finalization (plan §7.1, §8)

- The engine decodes on the live document under the lock (`decode_page`, `:1139-1154`; read mode: the document
  decoder's QPDF after `ensure_page_content_present`; edit mode: the destination). 4e adds one public method that
  decodes with the caller's `decode_config`, creates word/line cells as the parser worker does, and returns
  `finalize()`'s `page_storage` before the lock is released (`page.h:1539`). The C layer wraps it in the same
  `dpdf_page_t` the parser returns (`docling_pdf.cpp:175-188`): every page call, table, render and text works
  unchanged.
- Options: the parser's decode options (C++/Rust `DecodeOptions`, Python keywords) including `renderable` and
  `keep_image_bytes`; the C option carrier is b4's choice; an eager render is refused (`INVALID_ARGUMENT`: the call is
  synchronous, render the page instead). The `renderable` conversion is the parser's (`dpdf_run_create`).
- **Probe 3, the plan's §15.1 claim "`PdfEditor.page(n)` equals the `Parser` page for an unedited document":** on
  4,686 pages, the editor read route and the edit route (clone) both differ from the parser route on **209 pages, all
  in one non-public string**: an image's colour-space description names object numbers (`"[/ICCBased 20 0 R
  [stream]]"` versus `"113 0 R"`), because the parser decodes a one-page copy whose objects are renumbered. With
  object references masked (`N G R`), a second run on a **sample** of 22 documents (186 pages: 15 of the documents
  that differed in the first run plus the first files of the corpus; the full-corpus second run was stopped after
  14 minutes, L40) found **0 differences** on either route, including a render at scale 1 of each document's first
  page (equal pixel hash). So the public tables, cells, text and render are equal; the full-corpus check is 4e.3's
  one corpus run (§5).
- **Closure audit for the editor path (plan §8 items (1), (3), (5)).** The decoder code is the parser's, so items (1)
  and (3) carry over from 3a.3/4b.2 (heap-owned buffers, no lazy QPDF access) except for what differs: the live
  QPDF is not destroyed after the decode. Item (5) is therefore the proof that matters: decode → finalize → edit that
  page (rotate, set box, remove it) → close and release the editor → render (scales 1 and 2, the redecoder) and every
  query equal the values taken before the edit. Under macOS ASan/UBSan once (4e.1), as 3a.3/4c.2 did for the parser;
  bite: a page that borrows from the decoder (for example skipping `finalize()` and reading through the decoder) gives
  heap-use-after-free once the editor is gone.

### 3.4 `info()`: the 4d builder on the editor route

`build_document_info(QPDF&)` (`docling_pdf.cpp:765`) is a plain function over `QPDF&` (4d.1 report §3). The editor
route calls it through the editor's `with_document` (`docling_editor.h:495-504`): read mode on the decoder's QPDF
under its document mutex, edit mode on the destination, both under the editor lock. 4e adds one public read hook on
`docling_editor` (the private `read_document` made callable from the C layer; no behaviour change). Equivalence with
the parser's `document_info` holds by construction in read mode (the same decoder type and the same builder,
4d probe 1) and for an untouched clone; 4e checks it with TSV rows, not a corpus run (L62 (3)).

Edit mode: the legacy `document_info()` reports the **output** encryption once a destination exists (`:1015-1021`;
"editor output encryption", 4d §1.3). The editor's `info()` keeps that rule (b7, L70). With A3, `set_encryption` is
4f, so in 4e an edited document reports "not encrypted", which is also what it writes.

### 3.5 `source()`, write to buffer, raw objects

- `source()`: `get_source()` (`:1213`): the opened bytes while reading, the snapshot (and the output user password)
  while editing. Zero copy (the shared snapshot).
- Write: `write_to_memory()` (`:1714`) always rewrites (an untouched encrypted source is written **unencrypted**, by
  design, `:816-820`). Recommended (b9): both calls return a `dpdf_source_t` (bytes + password), plus one new
  accessor `dpdf_source_bytes(source, &data, &size)`. No new handle type, zero copy, and the written file can be fed to
  the parser or another editor directly.
- `set_output_options(compress_streams, object_streams, linearize)` (plain values): 4e.1, with the write.
- Raw objects (L12 D3, T36): `object_json(object_number, depth)` for `object_number ≥ 1` (`INVALID_ARGUMENT` for
  `≤ 0`), `trailer(depth)`, `root_object(depth)` as named calls (plan §7.1), all JSON text (spec b10 style); defaults
  as the legacy Python (`depth` 3, trailer 2). `is_modified()` = `is_editing()`.
- Write sink: A4.

### 3.6 Atomicity per failure class (plan §7.1, L62 (e))

| Class | Examples | What happens today (code + probe 1) | 4e states and tests |
|---|---|---|---|
| (a) refused before any change | NULL, page out of range, stale handle, bad angle, unknown box name, bad label range, unknown algorithm, read-only (new) | probe 1: 22 of 22 refused edits leave the written bytes and the generation unchanged; **but 6 of 11 refused first edits flip `is_editing` to true** (`set_page_label`, `set_open_destination`, `add_named_destination`, `set_viewer_preferences`, `remove_page`, `move_page`): `edit_document` and the hand-written ops create the destination before validating (`:517-529`, `:1420-1452`, `:1454-1490`) | bytes, page count and generation unchanged: one TSV row per kind with a byte comparison (the 4e exit); the spec says `is_modified()` may turn true on a refused edit (B43; no code change, b6) |
| (b) failed while changing | a qpdf error copying a page part-way through `append_pages` (`:1522-1662`, page by page), repairs in `set_form_values`/`flatten_annotations`, out of memory | no rollback, except `stage_edit`'s reset on a failed **first** edit (`:532-575`); the generation is bumped before a page-list change (`touch(true)` first), so outstanding handles turn stale | the spec says the document may hold part of the change and stays usable and writable; no test (needs fault injection; probe 2 found no input that fails part-way); no transactional rollback (new capability, L42/L70) |
| (c) write failure | `WRITE` from `QPDFWriter` | the document is unchanged; the snapshot is not replaced (`:746-833`) | stated; no test (no input known to fail) |

Write determinism (probe 1): the same edits on two editors, and two writes of one editor, give identical bytes, so a
byte comparison is a sound test for class (a).

### 3.7 Page addressing and the §10 rows

- U8: every page argument and result is 1-based at the C ABI; the engine's 0-based indices are converted once there.
  Insertion: `before = page_count + 1` appends (plan §10); the engine's `at = -1` sentinel does not cross.
- §10 rows that land in 4e: "native editor page arguments", "insertion positions", "page-label ranges" (1-based
  `from`/`to`), "editor destinations: links" (the page annotations read, +1), "form widget page lists" (the field
  read, +1). `render_page` (1-based, no generation) is not exposed (replaced by `page(n).render`).
- Handles versus page numbers is A1. Either way the generation check stays in the engine for every call that takes a
  handle, and `ANY_GENERATION` (`:73`) does not cross the ABI as a sentinel.

### 3.8 Errors

Codes 10–12 become live (`INVALID_EDIT`, `STALE_HANDLE`, `WRITE`); C++ `InvalidEditError`, `StaleHandleError`,
`WriteError`; Python the same names; Rust `ErrorKind::InvalidEdit`, … (already reserved). `pdf_edit_error`'s category
strings map 1:1 (load categories at open and from qpdf inside edits; `unsupported` exists, `form_ops.h:478`).
`missing_page_object_error` already maps to `DAMAGED` (`:484`).

---

## 4. What 4e must not touch

- `src/edit/*_ops.h`, `document_info.h`, `object_json.h`, `import_document.h`; the engine's operations and their
  semantics. `docling_editor.h` only gains the two additive public methods of §3.3 and §3.4.
- The legacy path, entirely (L60, L70, migration rule): `src/pybind/edit_bindings.h`, `pdf_reader.h`, `pdf_writer.h`,
  `app/pybind_parse.cpp`, `docling_pdf/pdf_editor.py`, `_pdf_document.py`, `_pdf_images.py`, `_pdf_output.py`,
  `_pdf_password.py`, the compat module, and their tests. `docling_pdf/__init__.py` keeps re-exporting the legacy
  `PdfEditor` (the new class is `docling_pdf._native.PdfEditor`, not re-exported until 4f moves the name).
- No deletions: `render_page`, `ANY_GENERATION`, `take_import_source`, `pdf_outline_ops::read`, the editor's
  `MAX_DEPTH`, the unused `loglevel` constructor argument all stay (L60: none is replaced by 4e's API for its callers).
- No new capability (L42, L70): no transactional rollback, no per-widget `/AS`, cell-frame boxes or per-widget pages
  in the form read (L88's note: the parser page's `WIDGETS` table has them), no streaming writer, no prepared sources,
  no lazy or cached editor pages (plan §7.1: "no per-page cache").

---

## 5. Verification (L40, L62 (3), L63)

**Conformance.** A new `tests/conformance/editor.tsv`, read by all four runners after `docinfo.tsv`; fixtures: the
existing `pages.pdf`, `docinfo.pdf`, `encrypted.pdf`, `damaged_page.pdf`, plus one `editor.pdf` only if a case needs
it (a form with a field on two pages, a link annotation, an attachment). New verbs (L63 rule 1: each checks editor API
behaviour):

| Verb | Checks |
|---|---|
| `editor_open` (source, options) | the handle; load errors; `strict` on a repaired file; `read_only` refusing an edit |
| `edit <op> key=value…` → status | one generic verb for every edit (as 4b.2's generic option mechanism, L74 D4); the status and category |
| `unchanged` | the written bytes, page count and generation equal those before the last refused edit (§3.6 (a)) |
| existing `rows`/`text`/`i32`/`f64`/`column`/`info`/geometry verbs with `editor` in the document column | read `ed.page(n)` and `ed.info()` through the existing paths |
| `editor_lifetime` (or `view_after_release` extended) | a page, info and source from an editor stay valid after the editor's release |

**Per sub-step:**

| Sub-step | Checkpoint commits | End of sub-step, once |
|---|---|---|
| 4e.1 | build + `c_consumer`, `sdk_conformance` | ctest both builds (`build-native` 12/12, `build-py` 20/20); **macOS ASan/UBSan once** over both runners and the editor-path finalization case (§3.3); **macOS TSan once** for the §3.2 case, with its bites |
| 4e.2 | build + the two runners | ctest both builds; the §3.6 rows; no sanitizer run unless 4e.2 adds a new owner or lock (it should not) |
| 4e.3 | `uv sync --reinstall-package docling-pdf` + `test_unit_native_conformance.py` (B29 freshness check) | all rows in Python; a lifetime test (page and info from a released editor); a `close()` racing an in-flight call; stub drift-clean; F1–F7 and raw-object/`is_modified` tests on `_native.PdfEditor` (plan §14 exit; F5 with A3's 4f item); **the corpus once** (below) |
| 4e.4 | `cargo +1.100.1 test` (bindgen regenerated once in the `ubuntu:noble` container) | `cargo +1.75.0 test`, `fmt --check`, `clippy --all-targets`; then once the **whole** `uv run --no-sync pytest tests` (4d baseline 1719 / 2 known failures / 18 skipped of 1739), ctest both builds, `pre-commit run --all-files` |

**The corpus once (4e.3), only because a parity claim needs it:** if the spec keeps §15.1's "`page(n)` equals the
parser page for an unedited document", `_native` compares, per corpus document, every 4b table of `ed.page(n)` with
`parser` pages of the same document (opt-in `test_regression_native_parity.py`, as 4b.3), with b5's integer-page note
not applicable (pages, not destinations); probe 3 is the expectation. No corpus run for `info()` (equal by
construction, §3.4).

**Not run in 4e** (L62 (3)): no Windows VM (no MSVC-specific code or packaging change), no RHEL replay (no qpdf 11
specific code changes; the editor's qpdf 11 differences of 2e.1 run unchanged under the legacy tests), no
four-language corpus runs, no Python or Rust sanitizer run (they reuse 3c's/4a.4's owner mechanisms), no load loops.

---

## 6. Proposed split

| Sub-step | Scope | Exit |
|---|---|---|
| **4e.1** editor core, C/C++ | `dpdf_editor_t` (open with `strict`/`read_only`/`preserve_page_labels`, create empty, retain/release), `page_count`, `is_modified`, `page(n)` with the finalized decode (§3.3), handles if A1 keeps them, `info()` (§3.4), `source()`, write to buffer, `set_output_options`, raw objects, `dpdf_source_bytes`, the edit error codes; the two `docling_editor` additions; C++ `PdfEditor`; spec section; `editor.tsv` with its verbs in C and C++ | rows pass in C and C++; the editor-path finalization proof and the TSan case clean with their bites; ctest both builds |
| **4e.2** edits and editor reads, C/C++ | per A3: page edits (remove with `detach_references`/`clean`, move, rotate, set box, transform, scale, flatten rotation, duplicate, insert blank, draw text), `append` (pages, before, `import_outline`, `outline_item`: F2), `overlay` (`crop`, `expand`: F3), document edits with plain values (info, XMP bytes, layout, mode, open destination, label ranges, named destination, outline remove/move/clear), forms (values, need appearances, flatten, remove field), annotations (add page link, remove by subtype), attachments (add, remove, bytes), scripts (add, remove); reads: page boxes without decode, page annotations, form fields with pages, form flags, fields on a page (A5); the §3.6 rows | rows pass in C and C++; ctest both builds |
| **4e.3** Python | `_native.PdfEditor` and its options, binding all of the above (GIL released; `close()` waits for in-flight calls); stub; the ported F1–F7, raw-object and `is_modified` tests on the new class; the corpus run if kept | all rows in Python; stub drift-clean; parity 0 mismatches with a bite |
| **4e.4** Rust + final | bindgen, `PdfEditor` (`Send + Sync`, not `Clone`), the final checks of §5 | all rows in Rust on both toolchains; whole suite at baseline plus the new tests; pre-commit green |

Sized by context as 4b–4d. 4e.1 carries the design (the finalized editor page, the lifetime and concurrency proofs);
4e.2 is many thin wrappers (about 35 functions under A3's recommendation), so it gets its own agent; if it outgrows one
context, the host splits it at "page edits | document, forms, annotations, attachments, scripts". One Codex review
after 4e.4 (HOST-PROMPT rule 4).

---

## 7. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | **The shape of the uniform `PdfEditor` API** (names and page addressing in all four languages; U1 allows one, and Python's public `PdfEditor` must end up equal to it) | (i) **today's Python `PdfEditor`** is the spec: its method names and keyword parameters, 1-based page numbers resolved against the current page list (no generation on ordinary calls), page views (`get_page`) as the only handles; plus the plan's additions (`page(n)` → `Page`, `info()`, `source()`, raw objects, F1/F6/F7 open options). C, C++ and Rust use those names (`dpdf_editor_rotate_page(ed, page_no, angle)`). The 4f rebase of Python is then mechanical. (ii) **plan §7.1's model**: every page-taking call takes a `PageHandle {page, generation}` from `page_handle(n)`; names from the native engine or the plan sketch (`append(source, options)`, `write_to_buffer`); Python's `PdfEditor` changes to it in 4f (breaking for its users; D-K1 allows it). (iii) (i)'s names with (ii)'s handles as an extra overload in every language | **(i)**. It is the released v7.28.0 API and the only editor API anyone uses (L70: do not change what need not change); it keeps the migration a translation. Cost: some pypdf-flavoured names (`add_js`, `set_need_appearances_writer`) enter C and Rust, and page-number calls act on whichever page has that number at call time, as today (stale detection only through page views). (ii) is cleaner for C/Rust but changes every Python call site and the tests. (iii) doubles the surface. |
| A2 | **Rebase the legacy Python `PdfEditor` in 4e?** Plan §14 4e: "Python `PdfEditor` operations rebased on the SDK as their §7.2 semantics allow", exit "existing editor tests green for every operation switched so far" | (i) **none in 4e**: 4e adds `docling_pdf._native.PdfEditor`; the legacy class, the compat module and their tests are untouched and move together in 4f with §7.2; (ii) as the plan: switch each operation whose semantics are already native (most page edits, reads) in 4e, the rest in 4f | **(i)**. Under (ii) the Python class runs on two native modules at once (pybind11 for open with password candidates, encryption, PDF-syntax builders; nanobind for the rest), with page views and generations kept consistent across both, and every switched method is touched again in 4f. No consumer gains from an early partial switch (§2). |
| A3 | **Where 4e ends and 4f begins** | (i) **4e: every operation whose inputs are plain values** (numbers, strings, booleans, byte strings, `Source`s; §6 4e.2's list); **4f: every operation whose input is PDF syntax (`set_viewer_preferences`, `add_annotation`/F5), a JSON spec (outline add/update, form field add/update), an image or TOC layout, or a password (`set_encryption`, open candidates; O6)**; (ii) the plan's list: 4e also does forms, outline, annotations and encryption options in full, crossing specs as versioned JSON before 4f publishes their schemas | **(i)**. The plan itself puts the spec format (D-N5, O7) and password preparation (O6) in 4f; deciding them early in 4e, or crossing raw JSON and changing it in 4f, is exactly the churn L70 warns against. 4f then has a clear list. |
| A4 | **Editor write sink** (`write_to_sink`, plan §3 rule 4 and §9.1) | (i) **drop for v1**: write to a buffer only (the engine builds the whole file in memory before any byte could reach a sink, `ensure_snapshot`, `:746-833`); a sink is ABI-additive later; (ii) a sink fed from the finished buffer outside the lock; (iii) a streaming writer (new capability) | **(i)**. (ii) is a callback in the ABI with no memory or speed gain and a re-entrancy rule to specify; (iii) is new work no caller asked for. Plan §3 rule 4's "write sink" exception is then unused in v1. |
| A5 | **Shape of the editor's two dictionary reads**: the typed form-field list (L88: "gets its home when the editor moves") and a page's annotations (§10 row "links") | (i) **JSON text in today's shapes**, page numbers +1 (as spec b10 does for viewer preferences); (ii) tables: `FORM_FIELDS` (+ rects and pages as child tables), `ANNOTATIONS` (subtype, rect, destination record, the rest as JSON); (iii) defer both reads to 4f with their only callers | **(i)**. The only consumers are the legacy Python `get_fields`/`annotations` and the compat module, which build dicts from them; annotation dictionaries are arbitrary PDF objects; the parser page already has the typed per-widget data Docling uses (`WIDGETS`, L88). Tables can be added later without an ABI break. (ii) is about six table kinds in four languages; (iii) leaves the editor read surface incomplete for 4f's rebase. |

No deletion is proposed in 4e, so no L60 deletion question arises.

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Four sub-steps, reviewed together (§6) | sized by context, as 4b–4d |
| b2 | `dpdf_editor_t` refcounted; C++ move-only; Python no copy; Rust not `Clone`, `Send + Sync`; the new Python class is `docling_pdf._native.PdfEditor`, not re-exported in 4e (§3.1) | plan §9; the name `docling_pdf.PdfEditor` belongs to the legacy class until 4f |
| b3 | Every editor call from any thread, serialised by the existing lock; returned pages, infos and sources are detached; one TSan case (§3.2) | the legacy behaviour; L40: one case for the one new claim (detached editor pages) |
| b4 | `page(n, options)`: the engine's live-document decode plus `finalize()` under the lock; the parser's `dpdf_page_t`; C passes decode options in a `dpdf_request_t` used only as the option carrier (document and selection ignored and documented), so no second set of ten setters; eager render refused | §3.3; smallest C surface; one conversion of options for both front doors |
| b5 | The editor-path finalization proof (decode → finalize → edit → release the editor → render and query equal) under macOS ASan/UBSan once, with a bite | plan §8 item (5) for the editor path; the live QPDF is not destroyed after a decode, so only a destroyed editor shows a dangling reference |
| b6 | Atomicity stated per failure class (§3.6); class (a) tested by byte comparison; no rollback machinery; `is_modified()` after a refused first edit documented, not fixed (B43) | L62 (e); L42 (not critical); a fix would change the legacy editor's behaviour too |
| b7 | `info()` = the 4d builder through the editor's `with_document`; edit mode reports the output encryption, as the legacy `document_info()` | §3.4; L70 |
| b8 | `source()` = `get_source()`; no prepared sources on the new surface | §3.1, §3.5; plan §7.1 isolation |
| b9 | `source()` and write both return a `dpdf_source_t`; one new `dpdf_source_bytes` accessor | §3.5; no new handle type, zero copy |
| b10 | Raw objects as named calls with JSON text; `object_json` refuses `≤ 0`; legacy depth defaults | plan §7.1, L12 D3 |
| b11 | Edit error codes 10–12 live, exception and error types named after them | spec §1.3 |
| b12 | `editor.tsv` with the generic `edit` verb, `unchanged`, the editor document column for existing verbs, and a lifetime verb (§5) | L63 rule 1; L74 D4 precedent |
| b13 | The corpus once in 4e.3 for the `page(n)` parity claim only (§5); no corpus run for `info()` | L62 (3); by construction |
| b14 | No Windows VM, no RHEL replay; the Ubuntu container only for bindgen in 4e.4 | L62 (3) |
| b15 | Page annotations keep the legacy reader's integer-page rule (no page) with pages +1; B42 stays for 4f | L70 (the reader is untouched); 0 corpus cases in 4d |
| b16 | The legacy path is untouched (§4); `docling_editor.h` gains only two additive public methods | migration rule; L60; L70 |

---

## 8. Plan text that is overclaimed, over-cautious or not needed

1. **§7.1 "Atomic edits. A failed edit changes nothing: the whole request is validated before the first mutation."**
   True for class (a) in content and bytes (probe 1, 22/22), not for `is_modified()` (6/11 refused first edits flip
   it), and not for class (b) (L62 (e) already says so). The 4e exit "failed-edit-changes-nothing byte comparison"
   should read "a refused edit leaves the written bytes, page count and generation unchanged".
2. **§14 4e "Python `PdfEditor` operations rebased on the SDK as their §7.2 semantics allow" and the exit "existing
   editor tests green for every operation switched so far"**: a partial migration that 4f redoes (A2).
3. **§9.1 `editor … write_to_sink`, §3 rule 4's write-sink callback, §14 4e "write to buffer and sink"**: no consumer;
   the engine has the whole file in memory first (A4).
4. **§14 4e "forms, outline, annotations … encryption options"**: their add/update specs and the password handling are
   §7.2 / O6 / O7 work the plan itself schedules for 4f (A3).
5. **§9.1's editor row is incomplete for the callers 4f must move**: no page-box read without decoding (`page_info`;
   the compat module's `page.mediabox` would otherwise decode the whole page), no form-field, field-page, form-flag,
   page-annotation or attachment-bytes read. 4e adds them (§6 4e.2).
6. **§7.1 sketch (`ed.append(Source, {.pages = {1, 3}, .outline_item = "Appendix"})`, `ed.write_to(sink,
   output_options)`, `page_handle(1)`)**: a sketch, not a decided API; A1 decides the names.
7. **§7.1 "Today `render_page` and `ANY_GENERATION` bypass the check; both go."**: `render_page` goes from the new
   surface (replaced by `page(n).render`). Whether page-number calls without a generation stay is A1; today's Python
   `PdfEditor` is built on them (`_page_no_index`).
8. **§15.1 "`PdfEditor.page(n)` equals the `Parser` page for an unedited document"**: on the corpus only a non-public
   colour-space description string differs (object numbers; probe 3, first run), and with references masked a
   22-document sample is equal including the render (second run). Keep the claim, scoped to the public tables, and
   prove it once on the whole corpus in 4e.3.
9. **§8 item (5) "for the editor path, decode → finalize → edit the same page → results equal those taken before the
   edit"**: needs "and after the editor is released", or the proof cannot see a dangling reference (b5).
10. **§12.3 "Duplicate outline readers | 4d" (moved to 4e by 4d §1.3)**: the editor's reader also feeds the TOC builder
    (`_pdf_document.py:1415`), a 4f item; it goes in 4f or 5b, asked then (L60).
11. **§15.1 "TSan for … the editor lock"**: one case, for the one new claim (b3); the lock itself is unchanged.

---

## 9. Findings while scoping (classification, L42)

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | A refused **first** edit turns `is_editing()` (Python `is_modified`) true although nothing changed, for every `edit_document` operation and for `remove_page`/`move_page` (probe 1: 6 of 11 kinds; the destination is created before validation, `docling_editor.h:517-529`, `:1420-1490`); bytes and generation stay unchanged | pre-existing | backlog **B43**; the 4e spec states it (b6) |
| F2 | A page decoded on the editor's route has image colour-space descriptions with the original object numbers; the parser's one-page copy renumbers them (probe 3: 209 of 4,686 pages); not a public field | pre-existing, by design of the one-page copy | none |
| F3 | Writing an untouched encrypted document gives an unencrypted file (`:816-820`) | by design (documented in the engine) | the spec says so |
| F4 | `docling_editor`'s `loglevel` constructor argument is unused (`:435`) | pre-existing, harmless | none (L60) |
| F5 | The import cache is keyed by the byte buffer's address (`:398`, `:836-870`); the cached import keeps that buffer alive, so an address cannot be reused while cached | checked, not a bug | none |

---

## 10. Top risks

1. **A1 decides most of the surface.** About 50 functions in four languages follow from it; changing the names after
   4e.2 is expensive. A1 must be answered before 4e.1.
2. **Editor pages hold something of the live document.** The decoder code is the parser's, but the live QPDF outlives
   the decode. Guarded by b5's ASan proof after the editor's release and the TSan case.
3. **Surface size.** Even with A3 (i), 4e.2 is about 35 thin C functions plus SDK, Python and Rust wrappers. The
   generic `edit` verb keeps the runners' growth small; the host may split 4e.2.
4. **Two native editor modules side by side until 4f** (legacy pybind11 and `_native`), both loading `docling_editor`:
   they share the process-wide font resource initialisation (`:455-460`, a function-local `std::call_once` in each module's copy). The
   parser has the same arrangement since 3c (`pdf_parsers` and `libdocling_pdf`); no new risk beyond B8/B27.
5. **`page(n)` cost under the lock**: a slow page blocks every other call on that editor (as legacy `extract_text`).
   Stated in the spec's §1.4.
6. **Python `close()` racing an in-flight call** needs the 4a.3-style guard; a test in 4e.3.

---

## 11. Backlog entries proposed

| ID | Found | Item | Evidence |
|---|---|---|---|
| B43 | 4e scoping F1 | A refused first edit turns `is_editing()`/`is_modified` true without changing the document (the destination is created before validation in `edit_document`, `remove_page`, `move_page`; 6 of 11 refused kinds in the probe); bytes and generation unchanged. Pre-existing. Fix post-v1 by validating before `ensure_destination`, or by `stage_edit`'s first-edit reset. | `review/step4e-scoping.md` §3.6, §9 |
