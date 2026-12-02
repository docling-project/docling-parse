# Step 4f scoping: editor native semantics and the legacy rebase (plan §7.2, §7.3, §9.1, §14 "4f", §16 O6/O7)

Read-only investigation at `8251b15` (branch `main`, tree clean). Inputs: `LEDGER.md` (L40, L42, L60, L62 (3), L63,
L70, L87, L88, L90, L97, L99–L109, backlog B1–B46, open questions), plan rev 3 §7, §9, §12.3, §12.4, §14 "4e"/"4f",
§16 O6/O7, rev 2 §1–§2 (`standalone-multilanguage-bindings.rev2-2026-11-20.md`), `review/step4e-scoping.md` (model),
the 4e implementation and fix-up reports, `review/step4d-scoping.md` §1.3, and the code: `docling_pdf/pdf_editor.py`,
`docling_pdf/_pdf_{document,password,output,images}.py`, `docling_pdf/compat/pypdf/`, `docling_pdf/_native.pyi`,
`src/engine/docling_editor.h`, `src/capi/docling_pdf.cpp`, `src/pybind/{pdf_reader,pdf_writer,edit_bindings}.h`,
`docs/api/spec.md`, the editor, compat, output, safety, navigation, render and form-appearance tests,
`tests/test_regression_native_parity.py`, `scripts/benchmarking/`, `docs/editing.md`. Line numbers are at `8251b15`.

Two small probes ran under `/tmp/step4f-scoping/` (nothing in the repo tree): `probe_xmp.py` (XMP packets of the 466
corpus documents through the legacy reader, document level only, seconds) and `probe_outline.py` (legacy
`pdf_outline_ops::read` against `DocumentInfo.outline()` on three outline fixtures).

**What the ledger already settles (not re-asked).** L99 (`LEDGER.md:50`): Q22 the uniform API is today's Python
`PdfEditor` names with keyword parameters, 1-based page numbers resolved at the call, page views the only handles, plus
the plan's additions; Q23 the legacy class, the compat module and their tests move **together in 4f**; Q24 4f owns
every operation that takes PDF syntax, a JSON spec, an image or TOC layout, or a password; Q25 no write sink; Q26 form
fields and page annotations are JSON text. L100 (`:49`): deleting `pdf_outline_ops::read` is 4f/5b and is asked then
(the TOC builder also uses it). L101 (`:48`): the output password is 4f (the shortcut at `src/capi/docling_pdf.cpp:2470`).
L104 (`:45`): a view's `images` is 4f. L105 (`:44`): F5 and the bookmark-build half of the ported tests wait for 4f; the
rebase maps JSON text and the memoryview `to_bytes()` to today's return types. L87 (`:62`): XMP in `DocumentInfo` is
raw bytes, "decoding to text stays the editor's §7.2 item in 4f". L88 (`:61`): no form in `DocumentInfo`. L90/B42
(`:59`, `:262`): the integer-page rule for the legacy editor and compat is decided when 4e/4f rebase them. L97 (`:52`):
a failing `DocumentInfo` section fails the whole call. L62 (3) (`:87`): no Windows VM 4b–5b (4c only if
MSVC-specific); RHEL replays only at 4a.4 and 5c. Q18 (structure tree shape, `:272`) stays open.

## 1. Gap table

### 1.1 What exists, per layer

| Capability | Engine (`docling_editor.h`) | C ABI / C++ / Rust | `_native.PdfEditor` (4e.3) | Legacy Python today |
|---|---|---|---|---|
| Open with password candidates | `open_file`/`open_buffer(password, alternatives)` (`:81-85`, `:883-930`) | Source password passed unchanged (`docling_pdf.cpp:1174-1216`; spec §4, `spec.md:434`) | `Source.from_file/from_bytes(password: str)` | `input_passwords` (`_pdf_password.py:65-77`) via `_open` (`_pdf_document.py:714-741`) |
| Output encryption | `set_encryption(user, owner, permissions, algorithm)` RC4-40 … AES-256, `clear_encryption` (`:1693-1743`) | none; `to_bytes` shortcut "no password … until set_encryption (4f)" (`docling_pdf.cpp:2470`); `info()` copies output encryption (`:2440`) | none | `_encrypt` (`_pdf_document.py:1804-1854`), `output_password` (`_pdf_password.py:61-62`) |
| Viewer preferences write | `set_viewer_preferences(PDF syntax)` (`:252`, `:1895`) | none | none (read via `info()`) | `_pdf_syntax` (`_pdf_document.py:139-175`, `:1196-1201`) |
| Add annotation | `add_annotation(page, gen, dictionary, report)` (`:1951-1960`) | none | none | `_add_annotation` (`:1694-1715`), `add_uri` (`:1717-1734`) |
| Outline add / update | `add_outline_entry(json, gen)`, `update_outline_item(id, json)` (`:2170-2187`) | none (remove/move/clear exist) | none | `_add_outline_item`, `_update_outline_item` (`:1250-1365`) |
| Form-field add / update | `add_form_field(page, gen, json)`, `update_form_field(name, json)` (`:2210-2224`) | none (values, remove, flatten, need-appearances exist) | none | five adds + update (`:1510-1672`) |
| TOC | `insert_contents_pages(at, gen, w, h, font, label_x, link_right, lines)` (`:2104`) | none | none | layout in Python (`:1388-1474`) |
| Image import | `insert_image_pages(at, image_page tuples)` (`:2087-2101`) | none | none | Pillow + `layout` (`_pdf_images.py:155-266`), `_add_image` (`_pdf_document.py:1052-1106`) |
| XMP text | raw bytes only | `DocumentInfo` XMP raw bytes (L87) | `info()` raw bytes | `_decode_xmp` / `_set_xmp_metadata` (`:178-203`, `:1172-1180`) |
| Page images | `page_images` with `xobject_key` (`:1188-1222`) | `EncodedImage` without name (`docling_pdf.cpp:2023`, `:415-445`) | `page(n).encoded_images()` | `PdfImage(name, …)` (`_pdf_document.py:256-299`, `:373-389`) |
| Write to a path | `write` to buffer | `to_bytes` only (Q25: no sink) | `to_bytes()` memoryview | `write_path` (`_pdf_output.py:229-270`) |
| Document "annotations" dump | `annotations()` (`:1230`) | none | none | `PdfEditor.annotations` (`pdf_editor.py:197-201`) |
| Reopen | n/a | n/a | n/a | `PdfEditor.open` (`pdf_editor.py:203-207`) |

### 1.2 What 4f adds

Native (C, C++, Python `_native`, Rust; every row in all four languages, U1):

1. Password preparation per O6 (Q27) on the editor's open and on `append`'s source; output passwords prepared per
   revision.
2. `encrypt(user, owner, algorithm, permissions)` and `remove_encryption()` as typed functions. `to_bytes()` and
   `source()` then carry the output user password (closes `docling_pdf.cpp:2470`).
3. XMP as text: a `DocumentInfo` text accessor next to the raw bytes, and a text form of `set_xmp_metadata`.
4. `EncodedImage.name` (the `xobject_key` the engine already has), so a view's `images` can be mapped (L104).
5. `set_viewer_preferences` and `add_annotation` (returning the created annotation, F5) from a JSON dictionary (Q28).
6. Typed `add_outline_item`/`update_outline_item`, the five form-field adds and `update_form_field` (Q28).
7. `add_table_of_contents` (layout native, over the engine's `outline_tree()` and `insert_contents_pages`).
8. `add_image` from prepared pictures (raw pixels or JPEG bytes plus size and dpi); layout and page-size names native.

Python only (binding conveniences, plan §9.3 `:274`, spec §11):

- the safe file replacement (Q29)
- Pillow decoding, EXIF orientation and multi-frame (§7.2 `:206`)
- permission names over the documented bits (4d scoping §1.3)
- `merge`, `add_blank_page`, `add_uri`, `remove_links` and `get_form_text_fields`
- reopen
- the legacy return types (L105)

### 1.3 Pushed out of 4f (each has a home)

- Structure-tree reads: Q18, 4d.S.
- Deleting the pybind11 editor bindings, the `pdf_reader.h`/`pdf_writer.h` facades and `pdf_outline_ops::read`: 5b
  (plan §7.3 `:210`; L100).
- The test-overlap audit: 5b (L63).
- Windows and RHEL checks of anything 4f adds: 5c (L62 (3)).

## 2. What the legacy class, the compat module and their tests consume

**Legacy `PdfEditor`** (`pdf_editor.py`, 1034 lines) inherits `_PdfEditing` (`_pdf_document.py:948-1899`) and
`_PdfDocument` (`:705-945`). Every operation reaches the pybind11 `pdf_parsers.pdf_editor` through `self._native`.

- Lifecycle: `__init__(source, password, loglevel)` (`:114-125`), `open` (`:203-207`), `close`, the context manager,
  `is_modified`, `page_count`.
- Reads: `extract_text(page_no, extraction_mode)` (`:137-151`), `render_page(page_no, scale)` → PIL RGBA (`:153-173`),
  `get_object`/`trailer`/`root_object` (`:175-194`), the document `annotations` (`:197-201`), and `outline`,
  `named_destinations`, `open_destination` made 1-based (`:248-264`).
- Pages and forms: `get_page`, `get_page_no`, `get_pages_showing_field`, `has_form`, `has_form_on_page`, `has_xfa`,
  `get_fields` (pages +1, `bboxes` as `PdfBox`, `:280-291`), `get_form_text_fields`, `get_attachment`.
- Page edits (`:298-364`) and assembly: `append`, `merge`, `add_page`, `insert_page`, `add_blank_page`,
  `insert_blank_page`, `add_image`, `from_images`, `duplicate_page`, `remove_page(clean)`, `move_page` (`:374-523`).
- Document edits: metadata, XMP, layout, mode, viewer preferences, open destination, page labels, named destinations
  (`:526-600`).
- Outline: add, update (tri-state `_UNSET`), remove, move, clear, TOC (`:601-717`).
- Forms and annotations: the five field adds, update, remove, need-appearances, flatten (`:719-891`);
  `add_annotation` returns `None` (`:892`); `add_uri`, `add_link`, `remove_annotations`, `remove_links` (`:899-938`).
- Attachments and scripts (`:939-966`).
- Output: `encrypt(user_password, owner_password, algorithm="AES-256", allow_*…)` (`:967-999`),
  `set_output_options` (`:1001`), `remove_encryption` (`:1020`), `to_bytes` (`:1024`), `write(target)` (`:1028-1034`).
- `PdfEditorPage` (`:79-95`): `page_no`, boxes, `rotation`, `user_unit`, `annotations` with 1-based targets, `images`.

**Shared layer** (`_pdf_document.py`, 1905 lines):

- page classes: `_PageView` (`:302-389`), `PdfPage` (`:392-434`), `PdfEditablePage` (`:451-659`) and `PdfPages`
  (`:662-702`, using `page_list_state`)
- `_PdfDocument._open` (`:714-741`) and `_load_error` (`:743`), which maps to `PdfPasswordError(password_supplied)`
- `_native_errors` (`:102-113`)
- the §7.2 helpers: `_PDF_TEXT_KEYS`, `_pdf_syntax`, `_XML_ENCODING`, `_declared_xml_encoding`, `_decode_xmp`,
  `_pdf_name` and `_PERMISSION_BITS` (`:116-232`)
- `_ImportReader` (`:1902-1905`)

**Compat module** (`compat/pypdf/`):

- `_reader.py` binds `pdf_parsers.pdf_reader` (`:39`) and `_writer.py` binds `pdf_writer` (`:56`, `__exit__` writes
  the bound target `:83-88`).
- `_compat.py` (473 lines) uses these private native calls: `validate_strict()` (`:58`), `page_list_state` (`:217`),
  `append_pages(… outline_item, transient)` (`:243-251`) and `_page_handle`.
- It translates pypdf arguments: `remove_page(page, clean)` → `detach_references=clean` (`:337-338`),
  `add_outline_item(before, fit)` (`:372-404`), `add_annotation` with `report_annotation=True` (`:409-414`),
  `encrypt(use_128bit, permissions_flag)` → RC4 (`:442-463`), and `write(stream)` → `(bool, obj)` (`:465-473`).
- The facades `src/pybind/pdf_reader.h` (reads only) and `pdf_writer.h` (`preserve_page_labels=false`, `:101-103`)
  have no counterpart on `_native` other than the `read_only` and `preserve_page_labels` open options (F6/F7, 4e).

**Tests:**

- `test_unit_pdf_editor.py` (90), `_navigation` (10), `_safety` (25), `_render` (6), `test_unit_pdf_output.py` (18),
  `test_unit_pdf_form_appearances.py` (10), `test_unit_pdf_compat.py` (19), and `test_unit_native_editor.py`, which
  imports `LegacyEditor` (`:33`, `:162`), plus `test_regression_locale_safety.py:543`.
- Tests that pin private pybind11 internals (to be rewritten against behaviour, b18):
  - the `editor._native` proxy in the insert-handle race test (safety `:92`)
  - `getattr(editor._native, "is_open"/"is_editing")` in the GIL test (safety `:366`)
  - `reader._native` lacking write methods (editor `:342`, `:350`, `:1389`, `:2164`)
  - `writer._native` lacking `annotations` (editor `:2395`)
  - the monkeypatch of `_pdf_output.os.fsync/replace` (output `:92-101`)
  - the monkeypatch of `_pdf_images.pictures` (safety `:211`)
  - the compat test's import of `PdfEditablePage, PdfPage` from `_pdf_document` (compat `:11`)
- Behaviour pins that fix the rebase's return types:
  - `test_password_interoperability_in_both_directions`: 5 algorithms × text and bytes pairs, including NFKC/SASLprep
    cases such as `"Å\N{SOFT HYPHEN}東京"`, against pypdf
  - `test_compatibility_encryption_algorithms`: R2–R6
  - `test_encryption_defaults_differ_at_the_api_boundary`: writer R3, editor R6
  - `test_writer_write_path_result`: a closed `FileIO`
  - `test_xmp_round_trip_respects_byte_order_and_xml_encoding`: UTF-16 variants and ISO-8859-1
  - `test_reader_exports_page_images`: `"Im1" in image.name`, mode `"RGB"`, format `"raw"`
  - `test_clone_keeps_document_level_content`: the document `annotations` dump
  - the navigation cycle and depth tests (`:256`, `:272`)
  - `test_editor_page_number_fails_after_reopen` (safety `:82`)
  - the stale/foreign handle tests (safety `:31-80`)

**Other users:**

- `tests/test_regression_native_parity.py` (opt-in) uses the legacy `PdfEditor.extract_text` (`:293`) and
  `PdfEditor(source=path)._native` (`:839`) as its legacy side (finding F1).
- `scripts/benchmarking/run_editing_benchmark.py` (`loglevel`, `add_blank_page`, `add_outline_item`, `add_text_field`,
  `write(target=)`, `encrypt`) and `run_text_extraction_quality.py` (`extract_text`).
- `docs/editing.md` (`:82` raw objects, `:136` `render_page`) and the README.

## 3. Design points

### 3.1 Passwords (§7.2 row 1, O6; Q27)

**Today.**

- Input: for non-ASCII text, `input_passwords` tries the revision-appropriate primary and then alternatives (the
  legacy encoding, raw UTF-8) (`_pdf_password.py:65-77`). The engine already takes alternatives
  (`docling_editor.h:81-85`).
- Output: AES-256 revisions use SASLprep (stringprep tables plus NFKC, `:24-40`) and UTF-8; RC4 and AES-128 use Latin-1
  with a UTF-8 fallback (`:50-53`); NUL is refused (`:56-57`).

**Cost of the plan's recommendation.**

- The probe counted, at Python's Unicode 17.0.0: 17,086 decompositions (11,172 of them Hangul, algorithmic, so about
  5,900 table entries), 968 code points with a combining class, and stringprep ranges of about 840 entries (A.1 396,
  D.2 360, the rest small).
- No normalization library is vendored today (utf8cpp only), and qpdf's `QUtil` has no SASLprep.
- Native preparation therefore means a committed generator (`scripts/`, from Python's `unicodedata`/`stringprep`) and a
  generated header of a few thousand entries, plus composition.

**Options.**

- (i) Native preparation with generated tables. It matches O6's recommendation (`standalone-multilanguage-bindings.md:499`)
  and gives one behaviour in four languages. It costs a generated header (~100–200 KB of source) and a generator.
- (ii) A vendored library (utf8proc: NFKC, but no stringprep tables, so half the work remains).
- (iii) Bytes-only at the C ABI, with Python keeping `_pdf_password.py`. O6 forbids this: "no Python-only path"; it
  needs an amendment.

**Recommendation: (i).** It is what the plan and rev 2 (`rev2:340`, "a small vendored NFKC and stringprep
implementation, not ICU") already chose, and the tables are data, not logic. Every SDK also accepts raw bytes, which
are never prepared (b3). Candidates apply on the editor's open and on `append`'s source only. The parser's `Source`
stays "passed unchanged" (`spec.md:434`, b2, L70).

### 3.2 Output encryption

- `encrypt` is typed, as Python's names are (Q22): two passwords (text or bytes), an algorithm enum of the five engine
  names (`docling_editor.h:1693-1728`) and a permission bit set.
- Permission names (`allow_print=True|False|"low"` and the rest) stay a Python mapping of the documented bits
  (`_pdf_document.py:223-232`; 4d scoping §1.3 "a Python mapping of documented bits"; b7). C++ and Rust get the bit
  constants.
- `remove_encryption` maps to `clear_encryption`.
- `to_bytes()` and `source()` then hand the prepared output user password to the snapshot's `Source` (closes the L101
  shortcut).
- rev 2 D-N5 lists "output and encryption options" as JSON (`rev2:458`). 4e already made output options typed; encryption
  follows (§8).

### 3.3 PDF values for annotations and viewer preferences (§7.2 row 2, O7; Q28)

**Today.** `_pdf_syntax` (`_pdf_document.py:139-175`) turns a Python dict into PDF syntax with these rules:

- a `/`-string is a name, except for the text keys in `_PDF_TEXT_KEYS` (`:116-136`), which become strings
- lists become arrays and dicts become dictionaries
- `True`/`False`/`None` and numbers keep their PDF form

The engine takes the result unchanged.

**Options.**

- (i) Typed functions for fixed-field specs (outline entry, the five form fields, form update, encryption). JSON text
  only for the two open dictionaries (annotation, viewer preferences), converted to PDF syntax in the C layer by a
  C++ port of `_pdf_syntax`'s rules, with the engine unchanged. One published schema, for that dictionary shape. C++
  and Rust take the dictionary as JSON text; Python takes a dict, as today.
- (ii) D-N5 as written: JSON at the ABI for outline, form, annotation, viewer-preference and encryption specs; five to
  six schemas; typed SDK builders that serialize JSON (plan §9.1 `:264`, "typed builders, never raw JSON").
- (iii) Like (ii), but with raw JSON in C++ and Rust.

**Recommendation: (i).** The outline and form specs have fixed fields today (`pdf_editor.py:601-880`), so they are
already "frozen" in D-N5's own terms ("typed C structs replace them only for specs that freeze", `rev2:72`). A builder
for an open PDF dictionary would be a second schema language. This deviates from §9.1 `:264` "never raw JSON" for the
two dictionaries only; name it in the spec.

Engine JSON for outline and form already exists (`docling_editor.h:2170-2224`), so the typed C functions build it in
the C layer. Tri-state outline updates (`_UNSET`, `pdf_editor.py:639-674`) become a "fields set" bit mask.

### 3.4 Safe file replacement and `write_to_path` (§7.2 row 3; Q29)

**What `_pdf_output.py` does (270 lines):**

- resolves the real path, and refuses non-regular and multiply linked targets
- writes a temporary sibling
- copies the macOS ACL via `ctypes` (`:44-75`), the Linux POSIX ACL xattr (`:78-93`), and the Windows DACL and owner
  via pywin32 (`:96-186`)
- copies owner and mode, runs `fsync`, detects changes, then `os.replace` and a directory `fsync`
- returns a closed `FileIO`, which the compat module's `write` returns (`_compat.py:465-473`; `test_writer_write_path_result`)

**Options.**

- (i) Keep it as a Python binding convenience. No native `write_to_path` in v1 (additive later). Amend §7.2 `:203` and
  §9.1 `:259`.
- (ii) Port it natively, POSIX plus macOS, Linux and Windows. The Windows half is MSVC-specific, so it needs the VM,
  which L62 (3) does not allow from 4b to 5b. The fault-injection tests (output `:92-101`) monkeypatch Python `os` and
  cannot reach native code.
- (iii) A minimal native version (temporary file, fsync, rename, mode/owner, no ACL). This loses ACL preservation for
  Python, a behaviour regression.

**Recommendation: (i)** (L70: no change is needed for the port; rev 2's "implemented once natively" adds a capability
no non-Python caller has asked for). C++ and Rust callers write `to_bytes()` themselves, as the spec already documents
for Q25.

### 3.5 TOC layout (§7.2 row 4)

The Python layout (`_pdf_document.py:1388-1474`):

- 72 pt margin; line height 1.6 × size; a title of 3 × size
- character-width ratio 0.6 for Courier, else 0.5
- truncation with "…"
- cp1252 text (`_win_ansi`, `:86`)
- the outline from `outline_tree` (`:856-858`, i.e. `pdf_outline_ops::read`)

**Recommendation:** port the layout to the C layer, line for line, over the engine's `outline_tree()` and
`insert_contents_pages`. Use `QUtil::utf8_to_win_ansi` with `?` replacement for `_win_ansi`, and check the generation
(the existing `gen` parameter). Keep the order of today's validation, including finding F6 (L70). `pdf_outline_ops::read`
stays (L100). No new options.

### 3.6 XMP encoding (§7.2 row 5)

**Today.** Reading (`_decode_xmp`, `:186-203`) detects a BOM (UTF-8/16/32) and then a declared `<?xml encoding>`, with
a UTF-8 replacement fallback. Writing (`:1172-1180`) encodes text per its declaration, and raises a bare `LookupError`
for an unknown one (F4).

**Probe.**

- 156 of 466 corpus documents have XMP.
- None starts with a BOM, and none declares an encoding.
- One packet is not valid UTF-8.

The BOM and declaration paths therefore serve zero measured documents, but the round-trip test pins UTF-16 variants and
ISO-8859-1.

**Recommendation:**

- Native decoding for UTF-8/16/32 (BOM), ISO-8859-1/Latin-1 and ASCII declarations. Anything else decodes as UTF-8
  with replacement on read and is refused on write (`invalid_argument`). Replacement must follow Python's rule: one
  U+FFFD per maximal invalid subpart. The one corpus packet checks it (b6, §5).
- `DocumentInfo` gains a text accessor next to the raw bytes (L87 keeps raw bytes).

### 3.7 Image import (§7.2 row 6)

**Plan text.** §7.2 `:206` says "JPEG/JPX pass-through and raw pixel buffers". Today there is no JPX path:
`_from_jpeg` (`_pdf_images.py:84-109`) passes 8-bit JPEG through (Adobe invert, EXIF, dpi), and everything else goes
through Pillow to raw samples (`:112-152`). The engine takes prepared tuples (`docling_editor.h:208-210`, `:2087-2101`).

**Recommendation:**

- A native `add_image` (and `from_images`) takes an array of prepared pictures, each with:
  - `kind` (raw or jpeg)
  - width and height
  - components (1/3/4)
  - bits, sample bytes and optional alpha
  - dpi
  - an orientation already applied
- Page size, margin and fit follow `layout`/`page_size_of`/`PAGE_SIZES` (`:23-29`, `:186-266`), ported to the C
  layer.
- One call per input keeps multi-frame atomic, as `test_rejected_second_image_frame_leaves_no_page` pins.
- Pillow decoding, EXIF orientation and frames stay in Python. JPEG header parsing stays in Python (the dpi and EXIF
  readers).
- C++ and Rust callers pass raw samples or JPEG bytes they already parsed.
- No JPX (L70: not a port).

### 3.8 JSON Schemas

- With Q28 (i), a single schema: `docs/api/schemas/pdf-dictionary.v1.schema.json`, with a `$id` carrying the version.
- No runtime validator library. The C layer's converter is the validator, and the schema documents it.
- No schemas for JSON outputs (raw objects, fields, page annotations: L99 Q26 made them JSON text, not specs).
- With Q28 (ii), five to six schemas plus builders.

### 3.9 Rebasing the legacy class and the shared layer (Q23, L105)

**Shape.** `docling_pdf.PdfEditor` becomes a Python class over `_native.PdfEditor`, with today's names and return types
(b13):

- JSON text → `json.loads` dicts (`get_object`, `trailer`, `get_fields`, page `annotations`)
- `to_bytes()` → `bytes(memoryview)`
- document reads from one `info()` per call: metadata, outline, named and open destinations, attachments, scripts,
  encryption and permissions, made 1-based
- `extract_text` → `page(n, keep_shapes=False, keep_bitmaps=False, create_word_cells=layout).text(mode)`: today's
  text-only decode configuration (`docling_editor.h:1086-1110`)
- `render_page` → `page(n, renderable=True).render(scale)`, then PIL

**Errors.** `_native` errors map back to `pdf_errors` (they are not subclasses, `spec.md:107-109`). Python keeps its
range checks (`IndexError`/`KeyError`), as `_page_no_index` does (`pdf_editor.py:209-216`) (b14).

**Outline equality.** The probe showed that `pdf_outline_ops::read` flattened equals `info().outline()` (level, title,
page + 1, URL, open, object) on `build_malformed_outline` (7 items), `build_deep_outline_cycle` (51) and
`build_destination_kinds` (12). So `outline` and the navigation tests can move to `DocumentInfo` without a second
reader.

**Integer pages in destinations (B42; Q31).**

- `DocumentInfo` reads an integer page in a destination as a 0-based page; the editor's readers give none.
- There are 0 of 2,602 corpus outline items with an integer page.
- Recommendation: adopt `DocumentInfo`'s rule for outline, named and open destinations. Page link annotations and the
  TOC keep the editor rule (they come from the page annotations JSON and the engine).

**The document `annotations` dump (Q30).** `PdfEditor.annotations` (`pdf_editor.py:197-201`, engine
`annotations()` `:1230`) returns the legacy `get_annotations` shape (form, language, XMP, TOC, structure tree).
`test_clone_keeps_document_level_content` uses it. Its structure half is Q18's open question. Recommendation: keep the
property, computed through the legacy pybind11 module from the editor's current `source()` bytes until 5b. Decide it
there with Q18. No new native read.

**Other mappings.**

- `open()` (reopen) is Python-only: it replaces the inner `_native.PdfEditor`. Old views fail as stale, by identity
  (b15).
- `loglevel` is accepted and ignored (as today, b22).
- The public class gains the plan's additions (Q22 "plus the plan's additions") as keyword parameters: `page(n)`,
  `info()`, `source()`, `strict`/`read_only`/`preserve_page_labels` (F1/F6/F7), `detach_references`, `outline_item`,
  `crop`/`expand`, and `add_annotation`'s result (F5).

**Seam.** The rebase changes the shared base classes in place, so the compat module keeps working during the move
(4f.5). The compat module then moves to composition over the public class, and the pypdf page classes move into
`compat/` (4f.6; plan §7.3 `:210`). A clean single-pass seam would need two engines on one document, or throwaway
bridges: the legacy reader exposes no bytes to hand over.

### 3.10 Compat onto the public `PdfEditor` (plan §7.3, §14 "4f" exit "no private API")

- `PdfReader` → `PdfEditor(source, read_only=True, strict=…)`.
- `PdfWriter(clone_from=…)` → `PdfEditor(…, preserve_page_labels=False)` (today's facade, `pdf_writer.h:101-103`).
- `validate_strict` → the `strict` open option (F1).
- `page_list_state`/generation checks → each pypdf page object holds a page view. A stale or foreign view is refused by
  `view.page_no` and an owner check before a page-number call. The time-of-check gap between the two locked calls is
  documented (spec §11 pattern, b20).
- `append_pages(outline_item, transient)` → `append(source=…, outline_item=…)`.
- `before` in `add_outline_item` → add, then `move_outline_item`.
- `encrypt(use_128bit, permissions_flag)` → the typed `encrypt` with the RC4 names.
- The grep gate: no `_native`, `pdf_parsers` or leading-underscore import from `docling_pdf` inside `compat/`.
- `PdfPages` slices use per-index views (no new all-views call).

## 4. What 4f must not touch (L60, L70)

- `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`, the renderer engine and the
  parser/renderer split (L60, `LEDGER.md:89`).
- The engine editor's semantics (`docling_editor.h`). The C layer converts inputs; it adds no engine behaviour, except
  where an existing engine call has no ABI path.
- The parser `Source` password contract (`spec.md:434`) and the parser route (b2).
- The pybind11 module, `pdf_reader.h`/`pdf_writer.h`, `edit_bindings.h` and `pdf_outline_ops::read`. They stay until
  5b (L100); the parity test and the Q30 dump still use them.
- `ed.page(n)` (L62) and the 4e editor surface. 4f only adds to it (ABI-additive; no renamed `dpdf_*` function).
- Decoder and timing behaviour behind B44/B45 (L105) and engine behaviour behind B46 (L107).
- `pypdf==6.21.1` stays dev-only and pinned. The signature-parity test (`test_unit_pdf_compat.py:62-104`) stays.
- Python conveniences that keep working unchanged are not deleted: Pillow decoding (`_pdf_images.read_source`,
  `_from_pil`, `pictures`), `_pdf_output.py` under Q29 (i), and `merge`/`add_blank_page`/`add_uri`/`remove_links`.
- Deletions are only what a native function replaces, each asked (Q32–Q35).

## 5. Verification (L40, L62 (3), L63)

Run only what proves a claim, with one full suite per sub-step at its end.

**Conformance rows (L63: only rows that check API behaviour).** Each 4f.1–4f.2 row runs in C and C++, and in Python and
Rust once 4f.3/4f.4 land.

- Encryption: R2–R6 round trips with user and owner passwords; Unicode text passwords (NFKC, SASLprep mapping, the
  soft-hyphen case); bytes passwords; a wrong password; `info()` encryption after `encrypt`; `remove_encryption`; a
  Latin-1-encoded legacy fixture opened by text.
- XMP: text read on a UTF-16 BOM fixture and on a declared ISO-8859-1 fixture; text write for both; refusal of an
  unknown declared encoding.
- Values: `EncodedImage.name`; the annotation dictionary (names versus text keys, nesting, invalid JSON →
  `invalid_argument`, the created annotation returned).
- Edits: viewer preferences written and read back; outline add/update including tri-state; each form-field kind;
  TOC pages and links; image import (gray, RGB, CMYK, alpha, JPEG pass-through, page-size names, a rejected frame
  leaving no page).
- Atomicity: one `unchanged` row per new edit.
- New fixtures, if needed, are generated in `tests/conformance/make_fixtures.py` (UTF-16 XMP, Latin-1 password, a
  small JPEG via Pillow, dev-only).

**Claims and the checks that prove them.**

- Rows pass in all four languages (exit). Native sanitizers run once at the end of 4f.2 over the C and C++ runners:
  4f adds decoders of caller text (UTF-8/16/32, SASLprep) and caller buffers (image samples), so "no use of freed
  memory and no out-of-bounds reads" is a real claim. No data-race run: 4f adds no lock or shared owner; compound
  operations reuse 4e's lock and generation check.
- The ported Python tests pass on the rebased class unchanged, except the rewrites of the private-internal pins (b18),
  each pinning the same behaviour.
- **Encrypted round trip per security revision** (plan §14 "4f" exit): the conformance rows plus
  `test_password_interoperability_in_both_directions` against pypdf.
- **Compat parity tests green; no private API**: `test_unit_pdf_compat.py` plus the grep gate (§3.10).
- XMP decoding equals Python's: a document-level opt-in parity check of native text against `_decode_xmp(raw)` over
  the 156 corpus packets (seconds, no page decoding). Run once in 4f.3.
- No corpus page run. `extract_text`, views and images on the rebased class equal the legacy ones by 4b.3 (parser
  `Page.text` = legacy `extract_text`), 4c.3 (`EncodedImage` = legacy `PdfImage`) and 4e.3 (editor `page(n)` = parser
  page, two named differences B44/B45). Only `name` is new, a direct copy of `xobject_key`.
- Opt-in parity keeps a legacy side: `test_regression_native_parity.py` switches its legacy calls to
  `pdf_parsers.pdf_editor` directly (F1, b17).

**Commands (baselines from L106/L108).**

| Check | Baseline |
|---|---|
| ctest `/tmp/step3b1/build-native`, `/tmp/step3b1/build-py` | 12/12 and 20/20 |
| C, C++, Python and Rust rows | 750 each |
| cargo on 1.100.1 and 1.75.0 (`DOCLING_PDF_LIB_DIR`) | 23 tests |
| bindgen 0.66.1 in the `ubuntu:noble` arm64 container | 177 `dpdf_*` functions |
| `uv sync --reinstall-package docling-pdf` (B29 freshness check), then `uv run --no-sync pytest tests` | 2074 passed / 2 known `test_unit_performance_report` failures / 19 skipped of 2095, plus 2 fix-up tests |
| `uv run pre-commit run --all-files` | clean |

No Windows VM and no RHEL replay (L62 (3)). Under Q29 (i) nothing MSVC-specific is added. The generated Unicode header
is plain C++ data; 5c checks it on MSVC.

## 6. Proposed split (serial, one commit per checkpoint, decided up front)

| Sub-step | Scope | Checkpoints | Exit |
|---|---|---|---|
| **4f.1** C/C++: passwords, encryption, XMP text, image name | Unicode generator and header; preparation; candidates on open and on `append`'s source; text and bytes entry points; `encrypt`/`remove_encryption`; the output password on `to_bytes`/`source`; `DocumentInfo` XMP text and the XMP text write; `EncodedImage.name`; spec §4/§5.1/§10/§11; rows | (a) tables and preparation with rows; (b) encryption and output password; (c) XMP text, image name, spec | rows pass in C and C++; ctest both builds |
| **4f.2** C/C++: values, specs, TOC, images | JSON dictionary converter (port of `_pdf_syntax`) for `add_annotation` (F5) and `set_viewer_preferences`; schema; typed outline add/update; five form adds and update; TOC layout; image import with layout and page sizes; spec; rows | (a) converter, annotation, viewer preferences, schema; (b) outline and form specs; (c) TOC and images | rows pass in C and C++; ctest; sanitizer run once |
| **4f.3** Python `_native` | Bindings and stub for 4f.1–4f.2; Python rows; ported F5 and bookmark-build tests (L105); XMP opt-in parity once | (a) bindings and stub; (b) tests | Python rows; stub drift-clean; `test_unit_native_*` |
| **4f.4** Rust | bindgen regeneration; safe wrappers; rows; fmt/clippy | one | Rust rows on 1.100.1 and 1.75.0 |
| **4f.5** Python rebase | `_pdf_document.py` bases and page classes, and `pdf_editor.py`, onto `_native.PdfEditor`; return and error mapping; pybind-pin test rewrites; parity-test legacy side; approved deletions | (a) document reads and page views; (b) page and document edits, outline, forms, annotations; (c) output, encryption, images, TOC, reopen; (d) test rewrites and deletions | full suite; pre-commit |
| **4f.6** Compat | compat by composition over the public `PdfEditor`; pypdf page classes into `compat/`; grep gate; `docs/editing.md`/README; final checks | (a) reader; (b) writer; (c) docs and final checks | full suite, pre-commit, ctest both builds, cargo both toolchains, four-language rows |

**Sizing.**

- 4f.5 is the largest sub-step: about 3,000 lines of Python under about 180 tests. It cannot be split at a native seam,
  because the shared bases serve both the legacy class and compat, and two engines cannot share one document. The four
  checkpoints are file groups with their tests.
- 4f.3 and 4f.4 are thin: about 22 functions each. The host may merge them (b1).
- One external review (Codex) after 4f.6.

## 7. Decisions

### (a) Genuine user decisions

- **Q27 (O6) Password preparation.**
  - (i) Native SASLprep and NFKC from generated tables plus a committed generator. One behaviour in every SDK, plus a
    raw-bytes entry. Cost: a few thousand table entries. **Recommended.**
  - (ii) A vendored library (utf8proc; still needs stringprep tables).
  - (iii) Bytes-only ABI, with Python keeping `_pdf_password.py`. This amends O6's "no Python-only path".
- **Q28 (O7) Spec shape.**
  - (i) Typed functions for outline, form and encryption specs. JSON only for the annotation and viewer-preference
    dictionaries, with one schema. C++/Rust take that JSON text, Python a dict. **Recommended.**
  - (ii) D-N5 as written: JSON plus schemas for every spec, with typed SDK builders.
  - (iii) Like (ii), without builders.
- **Q29 `write_to_path`.**
  - (i) Keep `_pdf_output.py` as a Python convenience; no native function in v1 (additive later); amend §7.2/§9.1.
    **Recommended.**
  - (ii) A native port including ACLs. Windows verification cannot happen before 5c (L62 (3)), and the fault-injection
    tests are lost.
  - (iii) A minimal native version without ACLs, a regression for Python.
- **Q30 The document `annotations` dump on `PdfEditor`.**
  - (i) Keep it, computed through the legacy pybind11 module from `source()` bytes until 5b; decide with Q18.
    **Recommended.**
  - (ii) A new native JSON read in today's shape. This pre-empts Q18.
  - (iii) Delete the property (an L60 deletion; its test moves to `info()`).
- **Q31 (B42) Integer page in destinations on the rebased editor and compat.**
  - (i) Adopt `DocumentInfo`'s rule (a page) for outline, named and open destinations; links and TOC unchanged; 0 corpus
    cases. **Recommended.**
  - (ii) Keep "no page" everywhere. This needs a second outline reader.
- **Q32 Delete `_pdf_password.py`** once native preparation lands (only under Q27 (i)/(ii)). **Recommended: yes.**
- **Q33 Delete `_pdf_syntax`, `_pdf_name` and `_PDF_TEXT_KEYS`** (`_pdf_document.py:116-218`), replaced by the native
  converter. **Recommended: yes.**
- **Q34 Delete `_decode_xmp`, `_declared_xml_encoding` and `_XML_ENCODING`** (`:178-203`), replaced by native XMP text.
  **Recommended: yes.**
- **Q35 Delete the Python TOC layout and `_win_ansi`** (`:86`, `:1388-1483`), and `_pdf_images.layout`/`page_size_of`/
  `PAGE_SIZES` (`:23-29`, `:186-266`), replaced natively. **Recommended: yes.** Pillow decoding stays.

Not asked in 4f: the pybind11 editor bindings and facades, and `pdf_outline_ops::read` (5b, L100).

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision |
|---|---|
| b1 | The six sub-steps of §6; 4f.3 and 4f.4 may merge; one Codex review after 4f.6. |
| b2 | Password candidates on the editor's open and on `append`'s source only; parser `Source` unchanged (L70). |
| b3 | Text passwords are prepared; raw-bytes passwords are passed unchanged (a separate entry point per language); NUL in text is refused. |
| b4 | `encrypt` is typed (algorithm enum of the five engine names, permission bits); `remove_encryption`; `to_bytes`/`source` carry the output user password. |
| b5 | Tables are generated from the generator's Python `unicodedata`, with the Unicode version recorded in the header; the generator is committed under `scripts/`. |
| b6 | XMP: native decode for UTF-8/16/32 BOM, ISO-8859-1/Latin-1 and ASCII; otherwise UTF-8 with Python's replacement rule on read and refusal on write. |
| b7 | Permission names stay a Python mapping; C++/Rust get bit constants. |
| b8 | `EncodedImage.name` is additive; the view's `images` maps formats with the parity test's string mapping (CCITT → `"raw"`, other colour models → `"RGB"`). |
| b9 | The JSON → PDF converter in the C layer ports `_pdf_syntax` rule for rule; numbers formatted independently of the locale; engine unchanged. |
| b10 | One schema file with a versioned `$id`; no validator library; no schemas for JSON outputs. |
| b11 | TOC natively in the C layer over `outline_tree()`, with the generation check; today's validation order kept. |
| b12 | Image import takes an array of plain picture structs in one call (atomic across frames); no native decoding; no JPX. |
| b13 | Public `PdfEditor` is a Python class over `_native.PdfEditor` with today's names and types plus the plan's additions as keyword parameters. |
| b14 | `_native` errors map to `pdf_errors`; range checks stay in Python. |
| b15 | Reopen is Python-only; old views fail as stale by identity. |
| b16 | 4f.5 rebases the shared layer in place (compat rides along); 4f.6 moves compat to composition and the pypdf page classes into `compat/`. |
| b17 | The parity test's legacy side calls `pdf_parsers` directly (F1). |
| b18 | Tests that pin pybind11 internals are rewritten to pin the same behaviour through the public API (the list in §2). |
| b19 | Sanitizers once at the end of 4f.2; no data-race run; no corpus page run; one document-level XMP parity in 4f.3; no Windows VM or RHEL replay. |
| b20 | Compat stale and foreign checks via `view.page_no` and an owner check; the gap between the two calls documented. |
| b21 | `extract_text` uses today's text-only decode options; `render_page` uses `renderable=True` (bitmaps decoded at full resolution, then scaled; pixel tests compare with tolerance as today). |
| b22 | `loglevel` accepted and ignored. |
| b23 | `PdfPages` slices use per-index views. |
| b24 | `bytes(memoryview)` for `to_bytes`; `json.loads` for JSON reads. |
| b25 | Docs (`docs/editing.md`, README) updated in 4f.6 for the new parameters. |

25 host decisions.

## 8. Plan text that is overclaimed, stale or superseded

- **§7.1 sketch** (`standalone-multilanguage-bindings.md:166-193`): `write_to(sink)`, `page_handle(n)` and
  generations on every call. Superseded by L99 Q22/Q25 (page views, no sink).
- **§7.2 `:203`** "`write_to_path`, implemented once" and rev 2 "implemented once natively": see Q29. Adopting (i)
  amends it.
- **§7.2 `:206`** "JPEG/JPX pass-through": JPX is a new capability, not today's behaviour (`_pdf_images.py:84-152`).
- **§7.3 `:210`**: the file names (`pdf_reader.py`, `pdf_writer.py`, `_pdf_compat.py`) and "≈900 lines" are stale. Today
  it is `compat/pypdf/{_reader,_writer,_compat}.py` (`_compat.py` alone is 473 lines) plus `_pdf_document.py:392-703`.
- **§9.1 `:259`** `write_to_sink`: superseded by Q25. **`:264`** "never raw JSON": Q28 (i) deviates for the two open
  dictionaries.
- **§12.3 `:355`** "Duplicate outline readers | 4d": `pdf_outline_ops::read` still serves the TOC (L100); its deletion
  is 4f/5b.
- **§12.4 `:373`** maps page images to `encoded_images()` and `get_page` to `page_handle(n)`. `page_handle` does not
  exist (L62, L99 Q22).
- **§14 migration rule `:435`** and **"4e" `:465`** ("Python `PdfEditor` operations rebased … as their §7.2 semantics
  allow"; "write to buffer and sink"): superseded by L99 Q23 (all of the rebase in 4f) and Q25.
- **rev 2 `:340`** "PDFDocEncoding (with today's fallbacks) for legacy revisions": today it is Latin-1 with a UTF-8
  fallback (`_pdf_password.py:50-53`, plan §7.2 `:201` correct). See F3.
- **rev 2 D-N5 `:458`** "output and encryption options" as JSON: 4e made output options typed; Q28 (i) does the same
  for encryption.
- **`spec.md` §12 `:1149`** lists "the write to a path and the reopen (4f)" as native items. Reopen is Python-only
  (b15), and the path write depends on Q29.

## 9. Findings while scoping (classification, L42)

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | After the rebase, `test_regression_native_parity.py` would compare `_native` with itself: its legacy side is `PdfEditor.extract_text` (`:293`) and `PdfEditor(source=path)._native` (`:839`) | introduced by 4f if not handled | fix in 4f.5 (b17) |
| F2 | `_saslprep` applies NFKC at Python's current Unicode (17.0), while RFC 4013 specifies Unicode 3.2; a native port at the same version keeps today's behaviour | pre-existing | **B47**: note it; no change (L42) |
| F3 | Legacy revisions encode text passwords as Latin-1 with a UTF-8 fallback, not PDFDocEncoding (`_pdf_password.py:50-53`); characters such as € differ from readers that use PDFDocEncoding | pre-existing | **B48**: keep today's rule in the port; rev 2 text corrected in §8 |
| F4 | `_set_xmp_metadata` with an unknown declared encoding raises a bare `LookupError` (`_pdf_document.py:1172-1180`), while reading falls back to UTF-8 | pre-existing | resolved by the port's refusal (b6); spec names it |
| F5 | `add_named_destination(page_no=None)` fails with a `TypeError` deep in the call | pre-existing, harmless | none |
| F6 | `_add_table_of_contents` returns `[]` for an invalid `size` when there is no outline (validation after the emptiness check) | pre-existing, harmless | port keeps the order (L70) |
| F7 | One corpus XMP packet is not valid UTF-8; the native replacement rule must match Python's (b6) | design input | the XMP parity in 4f.3 checks it |

## 10. Top risks

1. **4f.5 size and behaviour drift.** About 3,000 lines rewritten under about 180 tests. Return types, error classes,
   1-based mapping, destination shapes and encryption names can drift silently where no test pins them. Mitigations:
   the mapping tables in §3.9, checkpoints by file group, no test weakened (b18 rewrites pin the same behaviour).
2. **Unicode tables.** Generator correctness and table size (build time, source size). Mitigation: rows against pypdf
   interoperability, and the version recorded in the header.
3. **Converter byte-equality.** Number formatting and name escaping in the C++ port of `_pdf_syntax` must produce the
   same PDF syntax, or written files change. Mitigation: rows compare the written dictionary.
4. **Performance.** Each document property builds a full `info()` snapshot (L97 fails the whole call on one bad
   section, so a damaged attachment table now fails `metadata` too). `to_bytes` copies once more. The editing benchmark
   (`scripts/benchmarking/run_editing_benchmark.py`) can measure it if a claim needs it.
5. **Compat concurrency.** The stale checks become two locked calls instead of one native call (b20). Single-threaded
   tests pass; concurrent misuse can pass a check and then act on a moved page. Documented, not fixed.
6. **Open questions.** Q27 and Q28 block 4f.1/4f.2; Q29–Q31 block 4f.5; Q30 couples to Q18.
7. **Two native modules until 5b.** The pybind11 module stays for parity and Q30 (i), so the wheel carries both.

## 11. Backlog entries proposed

- **B47** (4f scoping F2): password NFKC uses the running Python's Unicode version (17.0) rather than RFC 4013's 3.2.
  The native tables record the generator's version. Pre-existing; no change.
- **B48** (4f scoping F3): text passwords for RC4/AES-128 revisions are Latin-1 with a UTF-8 fallback, not
  PDFDocEncoding. Pre-existing; the port keeps it.
