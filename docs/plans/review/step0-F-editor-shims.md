# Step 0 / Investigation F: editor shims (`PdfReader`/`PdfWriter`, `PdfEditor`)

- Repo: `docling-pdf` (fork of docling-parse), HEAD `2c1d106` (tag `v7.28.0`). Read-only investigation, 2026-11-25.
- Question (user, via ledger L5 / Q4a): *"What would dropping the pypdf shims mean? Do we lose only a particular
  way of consuming the editor, or actual functionality?"* Also: fate of `PdfEditor`.
- Inputs: `docs/plans/LEDGER.md` (U1, L2–L5), `docs/plans/standalone-multilanguage-bindings.md` rev 2
  (C14–C17, §2 `Document`, §5, §7 Python, Phase 7, D-N3/D-N4); PR #467 as landed in `f906bc4` and released in
  `v7.28.0` (2026-11-24/25).
- Method: read `docling_parse/*.py`, `src/pybind/{docling_editor,edit_bindings,pdf_reader,pdf_writer}.h`; `grep` for
  every native flag and which Python layer passes it; AST classification of `tests/test_unit_pdf_*.py`; `rg` over
  `<dev>` (excluding venvs/site-packages and the docling-parse/docling-pdf repos) for
  consumers. Nothing was built or run.

---

## 1. Short answer

- **PdfReader/PdfWriter (the pypdf shims)** are *mostly* a way of consuming the editor (zero-based, pypdf
  signatures). But they are also the **only public route to seven native behaviours** that `PdfEditor` never
  passes. All seven already exist in native `docling_editor`; they are lost only if the native `Document` API
  does not expose them. Dropping the shims also drops the drop-in pypdf migration path. That path is a real
  feature, but it is a feature of API shape, not of PDF capability.
- **PdfEditor** is **purely an API shape**: one-based, keyword-only adapters over the shared `_PdfEditing` helpers,
  plus four editor-only native calls (`render_page`, `object_json`, `annotations`, `is_editing`). Every capability
  it offers is native or lives in shared private helpers that any Python face of `Document` would reuse.
  It is the natural Python spelling of `Document`, not a separate thing to keep.
- Recommendation: **keep PdfReader/PdfWriter** as a pinned, pure-Python compat layer over `Document`.
  **Fold PdfEditor into Document**: Document's Python binding takes PdfEditor's surface, and `PdfEditor` is at most a
  deprecated alias. Before Document's API is frozen, **list the seven knobs in Document's contract** (§6).

---

## 2. Layer map (who owns what, at HEAD)

### 2.1 Native (C++)

| Piece | Where | Notes |
|---|---|---|
| All PDF operations (open, inspect, page edits, append, overlay, forms, outline, annotations, attachments, JS, encryption, output to bytes) | `src/pybind/docling_editor.h` (2 241 lines) over `src/edit/*.h` (~6.4k lines) | One class. Generation-checked handles, document lock. |
| Three Python-visible native classes | `src/pybind/edit_bindings.h:1018-1031` | `pdf_reader`, `pdf_writer`, `pdf_editor`, all built from the same `docling_editor`. |
| `pdf_reader`: read-only face | `src/pybind/pdf_reader.h:13-55` | `protected` inheritance plus `using` declarations; editing calls are not bound (`edit_bindings.h:1000-1012`, `if constexpr(not is_same<..., pdf_reader>)`). |
| `pdf_writer`: editing face, **no page-label splicing** | `src/pybind/pdf_writer.h:102-104` → `docling_editor(loglevel, false)`; flag at `docling_editor.h:77,414`, used at `:1434,1479,1621,2073,2126` | pypdf-fidelity behaviour built into native. |
| `pdf_editor` only: `render_page`, `is_editing`, `object_json`, `annotations` | `edit_bindings.h:926-978` (`bind_editor_only`) | Not reachable from Reader/Writer at all. |
| Native options that only some Python layers pass | `append_pages(outline_item)` `edit_bindings.h:380-410`; `overlay_page(crop, expand)` `:412-449`; `remove_page(detach_references)` `:462-471`; `add_annotation(report_annotation)` `:783-797`; `validate_strict` `:226-229` | See §3.1: each of these is passed only by the compat layer. |
| pypdf-derived native semantics shared by all | `src/edit/text_layout.h:17` (pypdf-like layout text), `src/edit/outline_ops.h:266` (pypdf open-state entry) | Shared, so not a shim concern. |

### 2.2 Python, shared private helpers (used by all three public classes)

`docling_parse/_pdf_document.py` (1 905 lines):

| Helper | Lines | Python-only semantics? |
|---|---|---|
| `_PdfDocument._open` (path/bytes/stream/other doc, password candidates) | 714-741 | Stream handling; passwords via `_pdf_password` |
| `_native_errors` (error translation) | 103-113 | Binding glue |
| `_pdf_syntax`, `_pdf_name`, `_PDF_TEXT_KEYS` (Python value → PDF syntax string) | 116-220 | **Yes (C16)**, used by `_add_annotation` 1694-1715 and `_set_viewer_preferences` 1196-1201 |
| `_declared_xml_encoding`, `_decode_xmp`, `_set_xmp_metadata` | 178-203, 1172-1180 | **Yes, missing from C16**: XMP encoding detection |
| `_add_table_of_contents` (pagination, indentation, truncation, title layout) | 1388-1474 | **Yes, missing from C16**: about 85 lines of layout logic; native only draws the given lines (`insert_contents_pages`) |
| `_win_ansi`, `_color`, `_rect` | 64-92 | Small value normalisation |
| `_add_uri` (builds a Link annotation dict), `_remove_annotations` (per-page loop), `scale_to` (computes factors from the MediaBox) | 1717-1734, 1748-1761, 591-598 | Thin conveniences |
| `_encrypt` → `output_password` | 1804-1854 | Password encoding via `_pdf_password` (C16) |
| `_write` → `write_path`/`write_all` | 1884-1899 | Safe replacement via `_pdf_output` (C16) |
| `_add_image`/`_from_images` → `_pdf_images` | 1052-1122 | Pillow import (C16) |
| pypdf-shaped page classes `PdfPage`, `PdfEditablePage`, `PdfPages` | 392-703 | Used by the compat layer; `PdfEditor` also uses `PdfEditablePage` internally (`pdf_editor.py:293-296`) |

Other private modules (C16): `_pdf_password.py` (77 lines: SASLprep `:24`, legacy encoding `:43`),
`_pdf_output.py` (274: ACL, fsync and atomic rename, `write_path` `:233`), `_pdf_images.py` (266: Pillow decode,
EXIF and multi-frame handling, page layout).

### 2.3 Python, public layers

| Layer | Files | What it adds over the shared helpers |
|---|---|---|
| `PdfEditor` | `pdf_editor.py` (1 034 lines, mostly docstrings) | One-based `page_no` validation and translation (`:209-230`), keyword-only signatures, one-based outputs (`:67-77`, `:248-264`, `:280-291`), PIL conversion of `render_page` (`:153-173`), `get_object`/`trailer`/`root_object`/`annotations`/`is_modified` (`:128-201`) |
| `PdfReader` | `pdf_reader.py` (55) + `_PdfReaderCompat` in `_pdf_compat.py:40-140` | pypdf constructor, `strict`, `pages`, `get_*` methods, pypdf form-field shapes |
| `PdfWriter` | `pdf_writer.py` (88) + `_PdfWriterCompat` in `_pdf_compat.py:143-473` | pypdf constructor/clone/context-write, assembly, permission-flag mapping, `write()` tuple |
| Errors | `pdf_errors.py` (118) | Shared by all; stays with `Document` |

Today's forwarding is compat → `_PdfEditing` → native and `PdfEditor` → `_PdfEditing` → native. The plan (§7)
already describes this as "compat → `PdfEditor` → `_PdfEditing` → native" collapsing to two direct paths.

---

## 3. Per public API: features reachable *only* through it vs. duplicates

### 3.1 PdfReader / PdfWriter

**Reachable only here: true functionality.** Each item is a native capability that `PdfEditor` never passes:

| # | Behaviour | Evidence (Python) | Native |
|---|---|---|---|
| F1 | Strict structural validation on open (`strict=True` rejects repaired input) | `_pdf_compat.py:55-63`; test `test_unit_pdf_compat.py:339` | `validate_strict`, bound for all three classes (`edit_bindings.h:226`) but called only here |
| F2 | Append pages **under a new parent bookmark** (`append(fileobj, outline_item="Title")`) | `_pdf_compat.py:201-204, 243-251`; `PdfEditor.append` has no such parameter (`pdf_editor.py:374-399`) | `append_pages(outline_item)` → `docling_editor.h:1676-1678` |
| F3 | Overlay **clipped to the source CropBox**, and **MediaBox expansion** (`merge_*_page(..., expand=True)`) | `_pdf_document.py:465-533` (`crop=True`, `expand=expand`); `PdfEditor.overlay_page` passes neither (`pdf_editor.py:332-348` → `_overlay` defaults `crop=False, expand=False`, `_pdf_document.py:471-494`); tests `test_unit_pdf_compat.py:200,219` | `overlay_page(crop, expand)` |
| F4 | Remove a page **without detaching references** (pypdf semantics; `clean=False`, and `del writer.pages[i]`) | `_pdf_compat.py:337-338`, `_pdf_document.py:699-702`; `PdfEditor.remove_page` always detaches (`_pdf_document.py:1140` default); test `test_unit_pdf_compat.py:353` | `remove_page(detach_references)` |
| F5 | `add_annotation` **returns the created annotation** | `_pdf_compat.py:409-414`; `PdfEditor.add_annotation` returns `None` (`pdf_editor.py:892-897`) | `add_annotation(report_annotation)` |
| F6 | **pypdf page-label behaviour**: inserting/removing pages does not splice `/PageLabels` | `pdf_writer.h:102-104` (`preserve_page_labels=false`) | constructor flag |
| F7 | **Read-only document type** enforced natively (editing methods are absent) | `pdf_reader.h:13-55`, `edit_bindings.h:1005`; `PdfPages.__delitem__` raises on a reader (`_pdf_document.py:699-701`) | separate native class |

**Duplicates: convenience or compatibility only.** All of these are Python argument and result mapping over operations that `PdfEditor` also reaches:

- Zero-based indices, negative indices and slices (`PdfPages`, `_pdf_document.py:660-703`); `pages[i].index/page_number`.
- pypdf signatures, positional arguments and defaults. The signature-parity test against installed pypdf is `test_unit_pdf_compat.py:62-104`.
- `PdfPage.extract_text(extraction_mode="plain"|"layout")`, with the other pypdf options rejected (`_pdf_document.py:407-434`).
- `encrypt(user_password, owner_password, use_128bit, permissions_flag, algorithm)`: the `/P` bit-mask maps to the named `allow_*` flags, and the default is RC4-128 (`_pdf_compat.py:442-463`). `PdfEditor.encrypt` accepts the same algorithms by name and defaults to AES-256 (test `test_unit_pdf_compat.py:328`).
- `PdfWriter(fileobj)`: clone-if-nonempty, plus auto-write at context exit (`_pdf_compat.py:170-189`, `pdf_writer.py:83-88`). `write()` returns `(opened_by_writer, stream)` (`_pdf_compat.py:465-473`).
- `add_blank_page()` without a size copies the previous page's size (`_pdf_compat.py:266-277`).
- `get_form_text_fields(full_qualified_name=False)` returns de-duplicated partial names (`:125-137`). `get_fields(retval, fileobj)` (`:94-123`).
- `get_pages_showing_field(field_dict)` (`:79-84`). `_Fit` objects for `/Fit` and `/XYZ` (`:31-37, 362-404`). `set_page_label(start=0)` → 1 (`:346-360`).
- `merge_page`/`merge_scaled_page`/... as pypdf names for overlay (aside from F3). `add_transformation`, `scale_by`, `rotate` (relative).

**Explicitly unsupported**: they raise `PdfUnsupportedError` (`docs/editing.md:174-181`). These cover incremental writes, `excluded_*`,
custom recovery and clone limits, extraction visitors, subtree form traversal, and other fit modes.

### 3.2 PdfEditor

**Reachable only here** (Reader/Writer do not publish these at all):

| Feature | Evidence |
|---|---|
| `render_page` (PIL RGBA) | `pdf_editor.py:153-173`; native `bind_editor_only` `edit_bindings.h:929-944` |
| `get_object`, `trailer`, `root_object` (raw object views) | `pdf_editor.py:175-195`; `object_json` `edit_bindings.h:952-963` |
| `annotations` (document-level form/lang/XMP/outline/structure JSON) | `pdf_editor.py:197-201`; `edit_bindings.h:965-976` |
| `is_modified` | `pdf_editor.py:128-130` |
| Public names for operations Writer has only privately: `duplicate_page`, `move_page`, `set_xmp_metadata`, `set_page_mode`, `set_viewer_preferences`, `set_open_destination`, `update/remove/move/clear_outline_item`, `add_table_of_contents`, `update_form_field_values(flatten)`, `add_text_field`/`add_checkbox`/`add_choice_field`/`add_radio_group`/`add_signature_field`, `update_form_field`, `remove_form_field`, `flatten_annotations`, `add_link`, `remove_attachment`, `remove_javascript`, `set_output_options`, `remove_encryption`, `to_bytes`, `add_image`/`from_images`, `draw_text`, `has_form_on_page`, `set_page_rotation`, `transfer_page_rotation_to_content`, `overlay_page(fit=True)`, `open()`; `append(password=)`, `add_outline_item(url=)`, `add_attachment(description, mime_type)`, `add_js(name)` | `pdf_editor.py:298-1034`. Writer inherits the `_`-prefixed versions from `_PdfEditing` but publishes none of them (`_pdf_compat.py:143-473`; `docs/editing.md:170-172`: "Use the Editor for form authoring, TOC generation, image import, text drawing and output options"). |

**But none of this is PdfEditor-specific logic.** Each method is a one-based keyword wrapper over a shared
`_PdfEditing` helper or a native call. The Python-only semantics that make these features work (`_pdf_syntax`,
the TOC layout, XMP encoding, Pillow import, password encoding, safe output) live in the **shared** helpers (§2.2),
not in `pdf_editor.py`. Removing the `PdfEditor` class removes no capability, as long as a Python `Document`
publishes the same operations over the same helpers.

**Duplicates**: page inspection (boxes, rotation, images, annotations, `extract_text`), metadata, outline, named
destinations, page labels, attachments, JS, forms read, `append`/`merge`/`add_page`/`insert_page`/blank pages,
`rotate_page`, `set_page_box`, `scale_page`, `transform_page`, `add_metadata`, `set_page_layout`, `set_page_label`,
`add_named_destination`, `add_outline_item`, `add_annotation`, `add_uri`, `remove_annotations`, `remove_links`,
`add_attachment`, `add_js`, `encrypt`, `write`. All of these are also on Writer, in zero-based pypdf form.

---

## 4. What concretely breaks if dropped (given a native `Document` that covers `docling_editor`)

### 4.1 (a) Drop PdfReader/PdfWriter

- **Functionality lost unless Document exposes it:** F1–F7. All seven are already native options or classes. "Document covers
  the native editor" therefore keeps them **only if** the Document API deliberately carries `strict`, `outline_item`,
  `crop`/`expand`, `detach_references`, the returned annotation, a page-label-splicing option, and a read-only open
  mode. Each one looks like a pypdf-ism, so each is likely to be cut from a "clean" Document design by accident.
- **Convenience lost:** the drop-in pypdf migration path. That is everything under "Duplicates" in §3.1 (zero-based indexing, pypdf
  signatures and defaults, permission bit-mask, RC4-128 default, writer context auto-write, `write()` tuple, partial field names,
  blank-page size inference).
- **Tests:** of 176 editor-area tests in `tests/test_unit_pdf_*.py`, **38 use only Reader/Writer**, **45 use both**
  (Reader/Writer as source or target of an Editor operation, or parametrised across classes), and 90 use only Editor.
  Pypdf-the-library references were excluded from this count. All 19 tests in `test_unit_pdf_compat.py` and part of the
  45 shared tests would be deleted or rewritten. The shared tests are the only coverage of F1, F3, F4 and F5
  (`test_unit_pdf_compat.py:200,219,339,353`).
- **Docs:** `docs/editing.md:142-181` (migration section), `README.md:274-277`, and Reader/Writer mentions in
  `docs/editing/{annotations-and-attachments,navigation,output-and-encryption,pages,rendering}.md`.
- **Native simplification gained:** `pdf_reader.h` (60) and `pdf_writer.h` (107) and the three-class template in
  `edit_bindings.h:1000-1031` go away. Document needs these anyway.
- **Consumers:** no local repository imports `docling_parse.PdfReader`/`PdfWriter`. The only hits are this repo and the
  PR #467 review probes in `docling-parse-pr-467-review-probes/`. Two local **pypdf** users exist whose calls
  fall inside the covered subset, so they are plausible migration candidates:
  `docling-cvat-tools/docling_cvat_tools/fixture_builder.py:18,423-432` (`PdfReader(path)`, `len(pages)`,
  `PdfWriter().add_page(reader.pages[i])`, `write(stream)`) and `docling-serve/examples/split_processing.py:7,79-80`
  (plus the same file in `<private-repo>`). `docling-serve` and `docling-cvat-tools` declare pypdf
  dependencies (`docling-serve/pyproject.toml:83` dev group; `docling-cvat-tools/pyproject.toml:80`, `pypdf<6`).
  The shipped API was released one day ago in `v7.28.0`, so external adoption is unknown and probably near zero.

### 4.2 (b) Drop PdfEditor

- **Functionality lost:** none, provided the Python `Document` publishes the operations in §3.2 and reuses the shared
  helpers (§2.2). The four `bind_editor_only` natives become ordinary `Document` methods. Today's
  `render_page` → PIL becomes `Page.render()` → `Image.to_pil()` (plan §5, §9 table rows at plan lines 502-505).
- **Convenience lost:** whatever Document's Python face changes about PdfEditor's shape: keyword-only arguments (enforced by
  `test_unit_pdf_compat.py:107-116`), `page_no` naming, detached dicts versus `DocumentInfo` views, PIL versus `Image`.
- **Breaks:** `README.md:261-272` and `docs/editing.md` plus `docs/editing/*.md` (all examples use `PdfEditor`). 90 editor-only
  and 45 shared tests need a mechanical rename at most. Only the review probes use it locally.
- **Already breaking regardless:** U5 renames the package (`docling_parse` → `docling_pdf`), so every import
  changes anyway. Renaming the class costs users little extra at that point.

---

## 5. Cost of keeping Reader/Writer as a thin pure-Python layer over native `Document`

**Size.** Today the compat-only Python is `pdf_reader.py` 55 + `pdf_writer.py` 88 + `_pdf_compat.py` 473 = **616
lines**, plus the pypdf-shaped `PdfPage`/`PdfEditablePage`/`PdfPages` (≈310 lines, `_pdf_document.py:392-703`). Those
classes move entirely into the compat layer once `PdfEditor` stops using `PdfEditablePage`. Estimate: **≈900 lines of
Python**, about what exists today. In exchange, ~170 lines of native facade (`pdf_reader.h`, `pdf_writer.h`) and the
three-class binding template disappear. The shim only translates indices and arguments; it holds no PDF semantics.

**What must be native (or stay native) first.** For the shim to be *thin*, it must not reach into private API. So
Document's public Python binding must carry F1–F7:

1. `validate_strict()` (or `open(..., strict=True)`);
2. `append(..., outline_item=...)`;
3. `overlay(..., crop=..., expand=...)`;
4. `remove_page(..., detach_references=...)`;
5. `add_annotation(...)` returning the created annotation;
6. a page-label splicing option (per document or per call) replacing the `pdf_writer` constructor flag;
7. a read-only open mode, or the shim accepts Python-level read-only enforcement (losing F7's native guarantee).

Plus what the shim already relies on: cross-document page handles with generations (`append`/`insert_page` from
another document's page, `_pdf_compat.py:229-235`) and open-from-another-document (`_pdf_document.py:718-721`).
All exist in `docling_editor` today. The work is **not to drop them**, not to build them.

**Not prerequisites for the shim:** the C16 items. D-N3 keeps the shim Python-only, so `_pdf_password`,
`_pdf_output`, `_pdf_images` and `_pdf_syntax` can stay Python for the Python binding. D-N4/Phase 7 needs them
native only for *other* languages' Document. Note that C16 is incomplete: the TOC layout (`_pdf_document.py:1388-1474`) and
XMP encoding (`:178-203, 1172-1180`) are also Python-only semantics that a C++/Rust Document would lack. That gap
belongs to Phase 7, not to the shim.

**Tracking pypdf.** pypdf is a **dev-only** dependency pinned at `pypdf==6.21.1` (`pyproject.toml:69`). The only
mechanical coupling is the signature-parity test (`test_unit_pdf_compat.py:62-104`), which compares member sets and
parameter lists against the *installed* pypdf. Nothing breaks until someone bumps the pin. Each deliberate bump costs
one review of the covered methods' signatures. The covered surface is small: 22 reader names, 20 extra writer names,
11 page names and 11 editable-page names (`test_unit_pdf_compat.py:26-52`). Recommended policy: declare "pypdf 6.21.1
subset" as a frozen contract and bump only on user demand.

**U1 tension.** U1 asks for one aligned surface across languages. A Python-only compat module is compatible with U1
if it is clearly an adapter, for example `docling_pdf.compat.pypdf`, and not a second primary API. D-N3 already says so.
`PdfEditor` is the bigger U1 problem: kept as a separate class beside `Document`, Python would have two
first-class editing APIs with different conventions.

### Can PdfEditor and Document be the same thing?

Yes. PdfEditor is already the one-based, native-shaped surface: plan §5 says Document numbering is one-based "like the
PR's `PdfEditor`", and every PdfEditor method maps one-to-one onto a `docling_editor` call. Making PdfEditor the
Python name of Document, or Document the class with `PdfEditor` a deprecated alias, needs four decisions made once for
all languages:

1. **Page object**: `PdfEditorPage` is a lazy *handle* (`{index, generation}`) with cheap accessors (boxes, rotation,
   annotations) plus decoding ones (images). Plan §5 splits this into `PageHandle` and a decoded `Page`
   (`doc.page(n)`). Pick one model. The plan's split is fine, with `get_page()` → handle and `page()` → decoded Page.
2. **Method names**: PdfEditor inherited pypdf-isms (`add_js` vs `remove_javascript`, `set_need_appearances_writer`,
   `add_metadata`, `merge`). Clean them up once in Document; the compat layer keeps the pypdf names.
3. **Keyword-only arguments**: a Python idiom, compatible with U1 as long as names and semantics match the C++ SDK.
4. **Return types**: detached dicts and PIL versus `DocumentInfo` views, native `Image` and `to_pil()`.

---

## 6. Recommendation

1. **Keep `PdfReader`/`PdfWriter`** (confirms L5's lean) as a pure-Python adapter over `Document`, in a clearly marked
   compat module, frozen to the pypdf 6.21.1 subset, with pypdf staying dev-only. Cost is ≈900 lines of Python with no PDF
   semantics. Benefit: a drop-in migration path, two local pypdf users within the subset, and preservation of F1–F7.
2. **Make F1–F7 part of the native `Document` contract** (rev 3 §5). Write them down explicitly so a "clean" design
   does not drop them. Port `test_unit_pdf_compat.py:200,219,339,353` and the F2/F5/F6 behaviours to Document-level
   conformance tests first.
3. **Do not keep `PdfEditor` as a separate class.** Python's `Document` adopts PdfEditor's operation set and
   one-based conventions (after the naming cleanup in §5), and `PdfEditor` remains at most a deprecated alias for one
   release. This changes plan §7 ("`PdfEditor` as the documented Python editing API" in the conveniences layer) and
   Phase 4 ("Rebase `PdfEditor`") to "rename `PdfEditor` to `Document`".
4. **Amend C16** to include the TOC layout and XMP encoding (Phase 7 scope for non-Python Documents).

Not checked: behaviour (nothing was run); external PyPI usage of `v7.28.0`; pypdf's actual release cadence.
