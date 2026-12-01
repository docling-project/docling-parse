# Step 4d scoping: DocumentInfo (plan §4 `DocumentInfo` row, §6, §9.1, §10, §12.3, §14 "4d")

Read-only investigation at `76f5e55` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1, U2, U8, L40, L42, L60,
L62 (3)/(e), L63, L68–L86, backlog B1–B40), plan rev 3 §3, §4, §6, §7, §9.1, §10, §11, §12.3, §12.4, §14 "4c"–"4f",
§15.1, §16, `docs/api/spec.md` (§1, §6–§8, §10, §11), `review/step4b-scoping.md`, `review/step4c-scoping.md`,
`review/step4c4-implementation-report.md`, and the code: `include/docling_pdf.h`, `include/docling_pdf.hpp`,
`src/capi/docling_pdf.cpp`, `src/python/native.cpp`, `rust/docling-pdf/src/`, `src/parse/pdf_decoders/document.h`,
`src/parse/qpdf/{annots,outline,outline_helper,structure,to_json}.h`, `src/parse/enums.h`,
`src/edit/{document_info,catalog_ops,outline_ops,object_json,form_ops,attachment_ops,structure_ops}.h`,
`src/engine/docling_editor.h`, `src/engine/docling_threaded_base.h`, `app/pybind_parse.cpp`,
`src/pybind/edit_bindings.h`, `docling_pdf/pdf_parser.py`, `docling_pdf/pdf_editor.py`, `docling_pdf/_pdf_document.py`,
`tests/outline_fixtures.py`, `tests/test_regression_parse.py`. Docling: the read-only checkout
`<dev>/docling_release`, read at `4335cd36` with `git show`/`git grep` (its HEAD has since
moved to `e034779b`; the same grep there gives the same single call site). Line numbers are at `76f5e55`.

**What was run.** Three probes in `/tmp/step4d-probe/` (outside the repo), with the in-tree `pdf_parsers` and
`_native` modules (built 15:04 on 2026-12-01, after the last native source commit at 11:10):
(1) `probe_readers.py`: every document-level reader of the legacy parser and the legacy editor on all 466 files of the
regression corpus, compared field by field; (2) `probe_edges.py`: both outline readers on every fixture of
`tests/outline_fixtures.py` plus three edge cases (an integer page in a destination, a title with a lone UTF-16
surrogate, 70- and 200-deep chains); (3) `probe_cost.py`: the cost of each reader per document. Nothing was built,
installed or committed. The only write in the repo is this file.

**Short version.**

- **Most of the "one implementation" already exists.** In read mode the editor reads through the same
  `pdf_decoder<DOCUMENT>` the parser loads (`docling_editor.h:495-504`, `with_qpdf`, `document.h:174-178`), and the
  editor's document-level `annotations()` *is* the parser's reader (`docling_editor.h:1196-1210`). Probe 1: on all
  466 corpus files the editor's `annotations()` equals the parser's `get_annotations()` exactly. The field pairs where
  two different readers exist are only three: **outline**, **XMP** and **form** (§3.2). Everything else has exactly one
  reader today (language and structure: parser only; info, encryption, labels, destinations, viewer settings,
  attachments, scripts: editor only).
- **The two outline readers agree on the corpus**: 55 documents, 2,602 items, titles, depth and target page all equal
  (parser `page_no` = editor `page` + 1). On the fixtures they differ only for an **integer page in a destination**
  (parser: a 0-based page index, deliberately; editor: no page). They carry different extra fields (parser: kind,
  position in the cell frame, page size; editor: object id, URL, open state).
- **Docling reads one thing at document level**: `parser.get_annotations(doc_key).table_of_contents`, and from it
  title, depth, `destination.page_no` and the top-left `y` of `destination.point` (§2).
- **API (plan §6, smallest under U1):** `Parser.document_info(doc) -> DocumentInfo` in C, C++, Python and Rust. It is
  a detached snapshot built on the call, decodes no page, works before, between and during runs, and survives
  `unload`. No `Source`-level reader. The editor's `info()` comes in 4e over the same builder.
- **Legacy outputs stay byte-identical (L70).** One typed outline walk becomes the parser's implementation, and its
  legacy JSON is a formatter over it, proved identical on the corpus. The editor's legacy `pdf_outline_ops::read`
  stays until its only caller (`PdfEditor.outline`, via the pybind11 `outline_tree`) moves in 4e/4f (the migration
  rule). `structure.h` and the editor readers are not touched: the builder flattens their existing output.
- **Split: four serial sub-steps**, one agent each, one Codex review after 4d.4: **4d.1** the handle and the
  parser-annotation sections in C/C++ (outline, language, XMP, structure, form); **4d.2** the editor-read sections in
  C/C++ (info, encryption, version, page labels, named and open destinations, viewer settings, attachments, scripts),
  ASan/UBSan and one TSan case; **4d.3** Python and the one corpus parity run; **4d.4** Rust and the final checks.
- **Three user decisions** (§7 (a)): the structure tree's shape (tables, recommended, or one JSON text), the form
  (the editor's typed fields, recommended, or the parser's raw `/AcroForm` dump), and XMP (the raw packet bytes,
  recommended, or the parser's whitespace-collapsed text).
- **Findings:** the parser's `meta_xml` deletes every line break and collapses whitespace inside the XMP, values
  included (backlog candidate **B41**). The readers disagree on integer-page destinations (**B42** candidate, legacy
  editor path). The editor's outline depth guard (64) is unreachable because qpdf stops at 50 (no action).

---

## 1. Gap table (plan §4 `DocumentInfo` against today)

### 1.1 What exists, per reader and per language

"Parser" = `pdf_decoder<DOCUMENT>::get_annotations()` (`document.h:189-221`), reached by the pybind11
`get_annotations` (`app/pybind_parse.cpp:1110-1130`) and wrapped in pydantic by `DoclingThreadedPdfParser.get_annotations`
(`pdf_parser.py:1534-1554`, `_to_annotations` `:952-974`). "Editor" = the pybind11 `pdf_editor` reads
(`docling_editor.h:107,123-144`, bodies `:1008-1025`, `:1196-1210`, `:1728-1834`), wrapped by
`_pdf_document.py:765-945` and `pdf_editor.py:197-291`. The new surface (C, C++, Python `_native`, Rust) has **no
document-level read at all**: `git grep` finds no `document_info`, outline, XMP or label symbol in
`include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/python/native.cpp` or `rust/`,
and spec §11 lists `DocumentInfo` as not specified (`spec.md:750-755`).

| Plan §4 field | Parser reader (legacy) | Editor reader (legacy) | Page base today | C / C++ / Python / Rust | Status |
|---|---|---|---|---|---|
| form | raw `/AcroForm` as JSON (`annots.h:45-69`, `to_json` with cycle guard, `to_json.h:138-179`); up to 2.5 MB per file on the corpus | typed field list `pdf_form_ops::read` (`form_ops.h:40-49`, body `awk` at `read(QPDF&)`): name, partial and alternate name, type, kind, value, default, flags, read-only, choices, states, widget rects, pages; `form_flags` (has form, has XFA) | editor `pages` 0-based (`pdf_editor.py:287` adds 1) | none | two different things (A2) |
| language | `/Lang`, UTF-8-fixed (`annots.h:134-152`) | via `annotations()` (the parser's) | — | none | one reader |
| XMP | `meta_xml`: stream decoded with `qpdf_dl_all`, all CR/LF deleted, whitespace runs collapsed, UTF-8-fixed (`annots.h:71-131`, `:93`, `:97`) | `pdf_document_info::read`: raw packet bytes (`document_info.h:323-336`); Python decodes by BOM and declaration (`_pdf_document.py:186-203`) | — | none | two readers, different values (A3) |
| outline | `pdf_outline` (`outline.h:93-150`): title (UTF-8-fixed), level, destination {`page_no` 1-based, `kind`, `coord_origin`, `page_size`, `point` in the cell frame}; `children` only when not empty; `null` when no outline | `pdf_outline_ops::read` (`outline_ops.h:140-188`): object `id`, title, `page` 0-based or null, `url`, `open`, `children` always; `[]` when no outline | parser 1-based, editor 0-based (`pdf_editor.py:67-77` adds 1) | none | two readers (§3.2) |
| structure | `pdf_structure` (`structure.h:115`, 643 lines): marked, role map, namespaces, role map NS, elements tree with typed text entries, `page_no`, `bbox` in the cell frame, attributes, refs, kids (element, MCID, OBJR) | via `annotations()` (the parser's); `structure_ops.h` only prunes on page removal | 1-based (`structure.h:27-31`) | none | one reader (A1) |
| info dict | — | `/Info` string entries, keys without slash (`document_info.h:305-321`) | — | none | one reader |
| PDF version, extension level | — | `document_info.h:293-299` | — | none | one reader |
| encryption, permissions | — | `pdf_encryption_info::read` (`document_info.h:207-233`): revision, version, raw `/P`, stream/string/file method; the permission names are Python (`_pdf_document.py:223-232`, `:838-848`) | — | none | one reader |
| page labels | — | `pdf_catalog_ops::page_labels` (`catalog_ops.h:362-388`): a list by 0-based position | 0-based position | none | one reader |
| named destinations | — | `catalog_ops.h:553-595`: `/Dests` and the `/Names /Dests` tree → `{page, kind, arguments}` (`object_json.h:206-229`) | 0-based `page` | none | one reader |
| open destination | — | `read_settings` `open_destination` (`catalog_ops.h:180-183`) | 0-based `page` | none | one reader |
| viewer settings | — | `read_settings`: `page_layout`, `page_mode`, `viewer_preferences` (bounded JSON, depth 3) (`catalog_ops.h:164-185`) | — | none | one reader |
| attachment metadata | — | `pdf_attachment_ops::read` (`attachment_ops.h:34-36`, `:85-97`): name, filename, description, size (`size_t`), MIME type, creation and modification date | — | none | one reader |
| scripts | — | `pdf_attachment_ops::javascript`: name → script text | — | none | one reader |

### 1.2 What 4d adds (every row in all four languages)

One `DocumentInfo` handle per `document_info(doc)` call, with typed accessors for the scalar sections and table
descriptors (`dpdf_table_t`, spec §8) for the list sections. The field and table names in §3.4 are a proposal for the
implementation agent, not settled API. Page numbers are 1-based with a `has_page` flag where a page can be missing
(spec §1.1: no page-0 sentinel).

### 1.3 Pushed out of 4d (each has a home)

| Item | Home | Reason |
|---|---|---|
| `PdfEditor.info()` (plan §9.1 `editor … info`) | 4e | the editor handle family starts in 4e; 4d's builder is a function over `QPDF&` that 4e calls under the editor lock |
| §10 row "links": destinations in page link annotations (`pdf_annotation_ops::read`, `pdf_editor.py:93-95`) | 4e | page-level editor reads, not document level; L69 A4 kept `annotations()` off the parser page |
| §10 row "page-label ranges `set_page_label(from, to, …)`" | 4e | an edit |
| Editor output encryption (what `docling_editor::document_info()` reports for a document being edited, `:1016-1021`) | 4e | needs the editor's output settings |
| Attachment bytes (`attachment_data`) | 4e | plan §4 lists attachment *metadata*; the bytes are an editor read |
| XMP text decoding (BOM and declared encoding), permission names | 4f | plan §7.2 lists "XMP encoding detection" for 4f; the names are a Python mapping of documented bits |
| Deleting `pdf_outline_ops::read` (the editor's legacy outline reader) | 4e/4f, with `PdfEditor.outline` | migration rule (plan §14): its only caller is the pybind11 `outline_tree` (`docling_editor.h:1749-1754`), used by `PdfEditor.outline` and the pypdf compat module |
| Legacy `get_annotations`, `PdfAnnotations`, `PdfStructure`, `_to_annotations` | 5b | the pydantic path (plan §12.3) |

---

## 2. What Docling and the legacy path consume today

**Docling at `4335cd36`.** One call site: `ThreadedDoclingParseDocumentBackend.get_document_outline()`
(`docling/backend/docling_parse_backend.py:446-450`) takes `parser.get_annotations(doc_key).table_of_contents` and
passes it to `extract_outline_from_docling_parse` (`docling/utils/pdf_outline.py:146-180`). That function uses
`toc.iterate()` (docling-core: depth-first, the synthetic root's children at level 0), `node.text`/`node.orig`,
`destination.page_no` (1-based) and `destination.to_top_left_origin().point.y`, which needs `point`, `page_size` and
`coord_origin`. Nothing else at document level: `git grep` for `get_annotations`, `structure`, `meta_xml`,
`page_label`, `language`, `PdfEditor` under `docling/` finds only that call, at `4335cd36` and at `e034779b`.

So Docling's whole need is the outline: **title, level, 1-based page, and the destination's position in the page's
cell frame with the page height.** The parser's reader gives exactly that; the editor's gives no position.

**The legacy Python path.**
- `DoclingThreadedPdfParser.get_annotations` caches one pydantic model per document; the native side caches the JSON
  under a `once_flag` (`document.h:123-131`, `:180-187`). It may be called during a run: the build takes the document
  mutex that page extraction also takes (`document.h:189-195`).
- `test_regression_parse.py:796-811` reads the outline and the metadata per corpus document as a smoke test (no
  groundtruth; `test_annotations_match_groundtruth` skips for want of truth, `:1286-1330`, L18 H2).
- The outline is pinned by unit tests: `test_regression_parse.py:1090-1280` (named GoTo, destination kinds,
  references, rotation, malformed entries, none), `test_unit_pdf_editor_navigation.py` (41 references),
  `test_unit_pdf_editor.py` (71). The structure tree: `test_unit_structure_tree.py`, `test_*_structure_classmap.py`.

**Cost (probe 3, all 466 files, one thread):** the structure tree 1.19 s in total (median 0.00 ms, max 669 ms on
`PDF32000_2008.pdf`); the rest of `get_annotations` 0.77 s (max 210 ms there, mostly the 19 MB JSON's conversion to
Python); all editor reads together 0.08 s (max 22 ms). The legacy call already pays the structure tree whenever a
caller asks for the outline.

---

## 3. Design points

### 3.1 Where DocumentInfo comes from (U1, L62)

- **Parser, per loaded document:** `dpdf_parser_document_info(const dpdf_parser_t*, uint64_t doc,
  dpdf_document_info_t** out, err)`; C++ `DocumentInfo Parser::document_info(DocumentId)` (plan §6 already shows
  it); Python `Parser.document_info(doc) -> DocumentInfo` (GIL released for the build); Rust
  `Parser::document_info(&self, DocumentId) -> Result<DocumentInfo>`. Errors: `INVALID_ARGUMENT` (NULL, unknown
  document).
- **When:** whenever the document is loaded, also while a run is running, from any thread. The C entry checks the
  document under `p.mutex` as `dpdf_parser_page_count` does (`docling_pdf.cpp:884-897`), takes the decoder through
  `engine.find_document(key)` (a `shared_ptr`, so a concurrent `unload` cannot free it,
  `docling_threaded_base.h:532-542`) and builds under `with_qpdf` (the document mutex). It may wait for a worker that is
  copying a page out, as the legacy call does. This is not a page reader: no content stream is decoded. Destination
  targets read only page dictionaries for their geometry (`outline.h:284-323`), so L62's rule (no random-access page
  reader on the parser) holds.
- **Lifetime:** a detached snapshot (owned strings and rows, no QPDF reference). It outlives `unload`, the run, the
  parser and the source (plan §6: "returned values survive `unload()`"). Its tables retain it (spec §1.2).
- **Built eagerly at the call, no per-section laziness, no cache** (b2). Lazy sections would have to keep the
  document's QPDF and buffer alive after `unload`. A cache would add parser state for no measured need: Docling calls
  it once per document, and the worst corpus document costs about 0.9 s, the same as the legacy call.
- **Editor:** 4d cannot expose it (no editor handle before 4e). The builder is a plain function over `QPDF&`, so 4e
  calls it under `docling_editor::with_document` (`docling_editor.h:495-504`): the same function on the source decoder
  in read mode, on the destination QPDF in edit mode. That is the plan's "parser and editor readers behind one
  implementation". 4d proves the editor half by comparing against the legacy editor reads on the corpus (§5).
- **No `Source`-level reader** (`dpdf_document_info(Source)` without a load): new capability, no consumer (L42, L70).

### 3.2 The outline merge, and the other reader pairs (L70)

**How the two outline readers differ** (both walk `make_outline_helper`, `outline_helper.h:47-72`, the L41 fix):

| Aspect | Parser `pdf_outline` | Editor `pdf_outline_ops::read` |
|---|---|---|
| fields | `title`, `level`, `destination` {`page_no`, `kind` enum name, `coord_origin`, `page_size`, `point`} | `id` (object number), `title`, `page`, `url` (a `/URI` action), `open`, `children` |
| page numbering | 1-based, from its own map (`outline.h:83-86`) | 0-based, `page_indices` (`object_json.h:143-154`) |
| destination resolution | `item.getDest()` (explicit, named, GoTo) and qpdf < 12's `<< /D [...] >>` unwrap (`outline.h:155-170`) | `item_destination` → `resolve_destination` (the same cases, `object_json.h:177-204`) |
| integer page in a destination | read as a 0-based page index, with a WARNING; a documented deviation (`outline.h:229-245`) | no page (`object_json.h:166`) |
| position | the destination's top in the cell frame, after `/Rotate` (`outline.h:205-221`) | none (named and open destinations carry raw arguments) |
| title | `fix_into_valid_utf8(getTitle())` (`outline.h:152`) | `getTitle()` (`outline_ops.h:163`) |
| depth / cycles | the helper's walk (qpdf expands to depth 50 on both versions, L41) | the helper's walk, plus `MAX_DEPTH = 64` (`outline_ops.h:87`, `:181`) |
| empty | `null`; `children` omitted when empty | `[]`; `children` always present |

**Do they give different output today?** Probe 1, corpus: 55 documents with an outline in both, 2,602 items in both,
**0 differences** in title, depth or target page (parser `page_no` = editor `page` + 1); no item has a URL. Probe 2,
fixtures: equal on all five fixtures of `outline_fixtures.py` (deep cycle, destination kinds, destination references,
malformed outline, rotated pages), on a lone-surrogate title, and on 70- and 200-deep chains (51 items in both: qpdf
stops expanding at depth 50, so the editor's 64 is never reached). **One difference:** `/Dest [1 /XYZ 0 700 0]` gives
page 2 in the parser and no page in the editor.

**What "one implementation" means here.** The new surface has one outline reader, used by the parser route now and by
the editor route in 4e. It needs the union of both readers' fields, so it is a typed walk: per item, title, level,
`has_page`/page number (1-based), destination kind, `has_point`/x/y in the cell frame, the target page's width and
height, URL, open and object id. **Proposal (b4):**

1. `pdf_outline` gets a typed walk that collects these items in depth-first order with the parser's current rules
   (destination, integer index, UTF-8 fix, frame). `pdf_outline::get()` becomes a formatter over it that writes
   **exactly** today's JSON: `level`, `children` only when not empty, `null` when absent, the same keys. The legacy
   `get_annotations()` and the editor's `annotations()` stay byte-identical. 4d.1 proves this with a one-off corpus
   comparison: the hash of every document's `get_annotations()` JSON before and after (6 s), plus the existing outline
   tests.
2. `pdf_outline_ops::read` is **not touched**. Its 0-based JSON and its integer-page rule stay for their legacy callers
   (`PdfEditor.outline`, the compat module). It is deleted when `PdfEditor.outline` moves onto `DocumentInfo` (4e
   rebases the Python editor operations; 4f completes it). That is the migration rule. The plan's §12.3 row "Duplicate
   outline readers | 4d" moves with it (§8 item 2).
3. The URL, open state and id of an item are read in the typed walk from the same item dictionary the editor reads
   (`outline_ops.h:165-179`, `is_open` `:259-270`). DocumentInfo gets them, and the parser's legacy JSON does not.
4. The integer-page rule on the new surface is the parser's (b5). The page is always 1-based internally, so nothing adds
   1 twice. The C ABI copies the walk's number unchanged; the editor's legacy JSON keeps subtracting nothing (it never
   used this walk).

Why not wait: Docling's need (positions) is only in the parser's reader and the editor's extra fields are only in
the editor's, so a DocumentInfo outline built from either reader alone would lose a capability. Why not rewrite the
editor reader too: no 4d consumer needs it, and its outputs would have to stay identical anyway (L70).

**The other pairs:**
- **XMP** (parser normalized text versus editor raw bytes): different values on all 156 corpus documents with XMP.
  The parser's text equals the editor's bytes after the parser's normalization on all 156, so the raw bytes carry
  strictly more. DocumentInfo offers one of them (A3). Both legacy readers stay as they are.
- **Form** (parser raw `/AcroForm` dump versus editor typed fields): not one field in two versions. They are two
  different things (A2). Both legacy readers stay as they are.
- **Language, structure** (parser only) and **info, encryption, version, labels, named/open destinations, viewer
  settings, attachments, scripts** (editor only): one reader each. The builder calls it and copies its output into
  typed rows. `structure.h`, `catalog_ops.h`, `form_ops.h`, `attachment_ops.h` and `document_info.h` are not edited
  (b3).

### 3.3 §10 rows: which land in 4d and how

| §10 row | 4d | How |
|---|---|---|
| Editor destinations: **outline** | yes | 1-based in the typed walk (§3.2) |
| Editor destinations: **named** | yes (4d.2) | the editor's resolver (`resolve_destination`), then the destination record of b6; 1-based |
| Editor destinations: **open** | yes (4d.2) | as named; a 0- or 1-row table, or a scalar accessor group |
| Editor destinations: **links** | no → 4e | page-level (§1.3) |
| **Form widget page lists** | yes, with A2 (i) (4d.1) | `form_ops.h:330-337`'s pages + 1 in a FORM_FIELD_PAGES table (field row, page number) |
| **Page-label ranges** `set_page_label` | no → 4e | an edit |
| **`page_labels`** | yes (4d.2) | `page_label(n)` by 1-based page number (`INVALID_ARGUMENT` outside `1..page_count`); no table, because a table row would be a 0-based page position (plan §3 rule 1: collections are addressed by page number) |
| **Parser outline / structure `page_no`** | yes | copied as they are (already 1-based, `outline.h:83-86`, `structure.h:27-31`); the conversion point for the editor's 0-based numbers is the builder only, so no number is converted twice |

The legacy Python conversions (`_one_based_target`, `_one_based_outline`, the `pages` `+ 1`, `pdf_editor.py:67-77`,
`:287`) stay until their callers move in 4e/4f.

### 3.4 The model (proposal; the agent may refine names)

Scalar accessors (C `dpdf_document_info_<name>`; C++/Python/Rust as properties or getters, per spec §1.8–§1.10):
`pdf_version` (text), `extension_level` (I32), `language` (has + text), `xmp` (has + bytes, A3), `marked` (the
`/MarkInfo /Marked` flag, from the structure reader), `encryption` (encrypted, revision, version, raw `/P`, three
method enums), `page_layout` and `page_mode` (has + name), `viewer_preferences` (has + JSON text, the editor's bounded
view), form flags (`has_form`, `has_xfa`, `need_appearances`), `page_label(n)`.

Tables (C `dpdf_document_info_table(info, kind, &table, err)`; the existing `dpdf_table_*` and column calls work on
them; kinds continue after `DPDF_TABLE_TIMINGS 8`; `dpdf_page_table` refuses them, and the reverse):

| Table | Rows | Fields (dtype) |
|---|---|---|
| `INFO` | one per `/Info` string entry, sorted by key (as `std::map` today) | `key`, `value` (UTF-8) |
| `OUTLINE` | one per item, depth-first | `title` (UTF-8), `level` (I32), destination record (b6), `url` (UTF-8, empty if none), `open` (U8), `object` (I32) |
| `NAMED_DESTINATIONS` | one per name (`/Dests` dictionary first, then the name tree, as today) | `name`, destination record |
| `OPEN_DESTINATION` | 0 or 1 | destination record |
| `ATTACHMENTS` | one per embedded file, by name | `name`, `filename`, `description`, `mime_type`, `creation_date`, `modification_date` (UTF-8), `size` (b11) |
| `SCRIPTS` | one per document-level script | `name`, `script` (UTF-8) (b12) |
| `FORM_FIELDS`, `FORM_FIELD_PAGES` | with A2 (i): one per field; one per (field, page) | the editor's field entries (text and I32/U8 columns; `choices`, `states` and `rects` as JSON text or SPAN columns, agent's choice); field row, page number |
| `STRUCTURE_ELEMENTS`, `STRUCTURE_KIDS`, `ROLE_MAP`, `ROLE_MAP_NS`, `NAMESPACES` | with A1 (i): one per element in `order`; one per kid in order; one per mapping | element: `id`, `parent` (row, −1 at the top), typed text entries with absent ≠ empty, `has_page`/page, `has_bbox`/`x0`…`y1`, `attributes` and `ref` as JSON text; kid: `element` (row), `kind` (ELEMENT, MCID, OBJR), `child` (row), `has_page`/page, `mcid`, `object`, `subtype` |

The STRUCTURE_KIDS columns (page, `mcid`, element) are what the 4b `mcid` cell column joins with (plan §12.4:
`get_marked_content` → per-cell marked-content columns joined with `DocumentInfo.structure`).

### 3.5 Concurrency and lifetime

- The build runs under the document mutex, like the legacy call. The workers copy pages out under the same mutex
  (`document.h:99-106`), so no new lock and no new lock order. The only new concurrency claim: "`document_info` may
  be called from another thread while a run is consumed". One `run_lifecycle` case covers it under TSan, once (b16).
- The form reader builds a `QPDFAcroFormDocumentHelper` on the parser's shared QPDF. The parser already does that for
  page extraction (`document.h:101-106`) and the editor does it on the same decoder type in read mode. Risk 2 in §10
  covers whether it changes later page buffers, and 4d.3's parity run checks it (b15).
- New ownership: a `DocumentInfo` owns its rows; its tables co-own it. `dpdf_table` today co-owns a `page_storage`
  (`docling_pdf.cpp:213-228`). The owner becomes a type-erased `shared_ptr` (or a second member), a small C-layer
  change. ASan/UBSan once over the C and C++ runners (b16), as 4c.2 did for new owners.

---

## 4. What 4d must not touch

- `src/parse/qpdf/structure.h`, `annots.h`, `to_json.h`, `outline_helper.h` (the L41 qpdf 11 path), and the
  `pdf_outline` JSON format. `outline.h` changes only internally (the typed walk; the JSON is byte-identical).
- `src/edit/*_ops.h`, `document_info.h`, `object_json.h`; `docling_editor.h`; `src/pybind/edit_bindings.h`;
  `app/pybind_parse.cpp`; `docling_pdf/pdf_parser.py`, `pdf_editor.py`, `_pdf_document.py`, the compat module.
- The engine (`src/engine/*`): the C entry uses the public `find_document` and `with_qpdf`. No `docling_threaded_base`
  change.
- No deletions (L60): `pdf_outline_ops::read`, the editor's `MAX_DEPTH`, `get_annotations` and its cache all stay.
- No new capability (L42, L70): no `Source`-level reader, no XMP text decoding, no permission names, no attachment
  bytes, no link destinations, no lazy sections, no cache.

---

## 5. Verification (L40, L62 (3), L63)

**Conformance.** One new fixture, `docinfo.pdf`, written by `make_fixtures.py` with `tests/pdf_builder.py` (and
`outline_fixtures.py` helpers). It holds an `/Info` dictionary, an XMP stream with line breaks and runs of spaces (the
raw-versus-normalized difference), `/Lang`, an outline with an `/XYZ` destination on a `/Rotate 90` page, a `/URI`
item, a closed item and a named-GoTo item, both named-destination forms, an open action, page labels (roman then
decimal), page layout and mode, viewer preferences, one attachment, one script, a form with a field on page 2, and a
structure tree with element, MCID and OBJR kids and a `/Layout /BBox`. `encrypted.pdf` covers encryption. The existing
fixtures stay as they are.

New verbs (L63 rule 1):

| Verb | Checks |
|---|---|
| `info` | a scalar accessor → value \| status (`page_label 3`, `page_label 0` → `invalid_argument`; `language`; `xmp` byte count and first bytes; `encryption`; absent versus empty) |
| `rows`, `text`, `i32`, `f64`, `u8`, `column` (existing) with `doc` in the page column | the DocumentInfo tables through the generic column path; `bad_field` for a page-table name on a DocumentInfo table and the reverse |
| `info_after_unload` (or `view_after_unload`/`view_after_release` extended with `doc`) | a DocumentInfo and its tables stay valid after `unload`, run, parser and source are released |

**Per sub-step:**

| Sub-step | Checkpoint commits | End of sub-step, once |
|---|---|---|
| 4d.1 | build + `c_consumer`, `sdk_conformance` | **before the first change**, the hash of every corpus document's legacy `get_annotations()` JSON; after the typed walk, the same hashes (L70 proof, 6 s); the existing outline and structure unit tests (`test_regression_parse.py -k "outline or table_of_contents"`, `test_unit_structure_tree.py`, `test_unit_pdf_editor_navigation.py`); ctest both builds (`/tmp/step3b1/build-native` 12/12, `build-py` 20/20) |
| 4d.2 | build + the two runners | ctest both builds; **macOS ASan/UBSan once** over `c_consumer` and `sdk_conformance` (the new owners); **macOS TSan once**: one `run_lifecycle` case calling `document_info` from a second thread while a run is consumed, with a bite (for example the build without the document mutex) |
| 4d.3 | `uv sync --reinstall-package docling-pdf` + `test_unit_native_conformance.py` (check `_native` is newer than `native.cpp`, B29) | the new rows in Python; a view-lifetime test for DocumentInfo columns; stub regenerated and drift-clean; **the corpus parity run once** (below) |
| 4d.4 | `cargo +1.100.1 test` (bindgen output regenerated once in the `ubuntu:noble` container, as 4c.4) | `cargo +1.75.0 test`, `fmt --check`, `clippy --all-targets`; then once on macOS the **whole** `uv run --no-sync pytest tests` (4c baseline 1591 passed / 2 known failures / 17 skipped of 1610), ctest both builds, `uv run --no-sync pre-commit run --all-files` |

**The corpus once through the common engine (the 4d exit, L62 (3)).** 4d.3 extends the opt-in
`tests/test_regression_native_parity.py` (`DOCLING_PDF_TEST_NATIVE_PARITY=1`). Per document, `_native`
`Parser.document_info(doc)` is compared exactly with:
- the legacy parser's `get_annotations()` raw JSON: language; XMP (with A3 (i): normalizing the raw bytes as
  `annots.h:93-97` does equals `meta_xml`); outline title, level, page, kind, point, page size; the structure tree,
  element by element and kid by kid; the raw form only under A2 (ii)/(iii);
- the legacy editor reads (`pdf_editor` binding) on the same file: PDF version, extension level, info, encryption,
  page labels (`page_label(n)` = `labels[n-1]`), named and open destinations (page + 1), page layout and mode, viewer
  preferences, attachments, scripts, form fields and their pages (+ 1), and outline URL, open and id (page + 1).

The legacy side is the oracle. The editor's outline reader is untouched code, so it checks the typed walk
independently. In the same run, `document_info` is called before each document's 4b/4c page parity run, so the
existing exact page comparison also shows the build does not change pages (risk 2). Bite: a deliberately wrong page
offset in the builder must fail it. Python only; the other languages share the C ABI, and the TSV covers them.

**Not run in 4d** (L62 (3)): no Windows VM (no MSVC-specific code or packaging change); no RHEL replay (the qpdf 11
path in `outline_helper.h` is not touched); no four-language corpus runs; no Python sanitizer run (the new views use
3c's owner mechanism). "MSVC: not verified. Linux: not verified" except the bindgen container.

---

## 6. Proposed split

| Sub-step | Scope | Exit |
|---|---|---|
| **4d.1** handle + parser sections, C/C++ | `dpdf_document_info_t` (create via `dpdf_parser_document_info`, retain, release, table kinds), the builder (a C-layer function over `QPDF&`), the `dpdf_table` owner change; the typed outline walk with the byte-identical formatter (§3.2); destination record (b6); language, XMP (A3), `marked`, structure tables (A1), form (A2); C++ `DocumentInfo` and its tables; spec section and §1.4 ("which calls block"), §11; `docinfo.pdf`; TSV rows in C and C++ | rows pass in C and C++; legacy `get_annotations()` hashes unchanged on the corpus; ctest both builds |
| **4d.2** editor sections, C/C++ | version and extension level, info, encryption, page labels (`page_label(n)`), named and open destinations, page layout/mode, viewer preferences, attachments (b11), scripts; their rows; ASan/UBSan; the TSan case | rows pass in C and C++; sanitizers clean, the bite fails; ctest both builds |
| **4d.3** Python | `Parser.document_info`, `DocumentInfo` and its table classes and row views, enums; stub; re-export; the corpus parity run | all rows in Python; parity 0 mismatches, with its bite; stub drift-clean |
| **4d.4** Rust + final | bindgen regeneration, `DocumentInfo` and its tables (`Clone + Send + Sync`: immutable), the final checks of §5 | all rows in Rust on both toolchains; whole suite at the baseline plus the new tests; pre-commit green |

The split is sized by context, as in 4b and 4c. The parser-annotation sections carry the one real design change (the
typed walk) and the largest tables (structure), so they stay together. The editor-read sections are many small
copies, so they come next. Then Python with the parity run, then Rust. One Codex review after 4d.4 (HOST-PROMPT
rule 4).

---

## 7. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | **Shape of the structure tree** in DocumentInfo (today a nested JSON tree, 19 MB on `PDF32000_2008.pdf`) | (i) tables: elements (one row per element in logical order, parent row, typed text entries, page, layout box), kids (element, MCID, object reference), role map, role map by namespace, namespaces; the per-element attribute dictionaries and `/Ref` lists as JSON text columns (they are arbitrary PDF objects); (ii) the whole tree as one JSON text in today's shape; (iii) both | **(i)**. The plan's model is typed accessors and table descriptors (§4, T6). The kids' page and MCID columns join with the 4b `mcid` cell column without parsing JSON, which is how plan §12.4 replaces `get_marked_content`. Cost: five table kinds in four languages. (ii) is cheapest (one text accessor) but leaves every non-Python user a JSON parse and a tree walk to find an element. |
| A2 | **Form** in DocumentInfo: the parser gives the raw `/AcroForm` dictionary as JSON (up to 2.5 MB per corpus file), the editor a typed field list | (i) the editor's typed fields (name, partial and alternate name, type, kind, value, default value, flags, read-only, choices, states, widget boxes) with their 1-based widget pages, plus has-form/has-XFA/need-appearances; (ii) the parser's raw dump as JSON text; (iii) both | **(i)**. It is the reader with meaning, and it carries the §10 widget-page row. The raw dump stays in the legacy `get_annotations` until 5b. Raw object access comes back as the editor's `object_json` in 4e (plan §7.1, L12 D3). Docling reads neither. |
| A3 | **XMP** in DocumentInfo: the parser gives text with every line break deleted and whitespace runs collapsed (`annots.h:93-97`), the editor the raw packet bytes | (i) the raw packet bytes; (ii) the parser's normalized text; (iii) both | **(i)**. On the corpus the normalized text is exactly a function of the bytes (156 of 156), so nothing is lost, while the normalization changes values (F1). Decoding to text (BOM and declared encoding) is the editor's §7.2 item for 4f. |

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Four sub-steps, reviewed together (§6) | sized by context, as 4b and 4c |
| b2 | `Parser.document_info(doc)` in all four languages; a detached snapshot built on the call; allowed whenever the document is loaded, during runs and from any thread; survives `unload`; no laziness, no cache, no `Source`-level reader (§3.1) | plan §6; legacy cost profile; L42/L70 |
| b3 | One builder, a C-layer function over `QPDF&`; it calls the existing readers and copies their output into rows; `structure.h` and the `src/edit` readers are not edited; the editor route (4e) calls the same function | "one implementation" without touching code the port does not need to change (L70) |
| b4 | Outline: a typed walk in `pdf_outline`; `get()` formats today's JSON from it, proved byte-identical on the corpus; `pdf_outline_ops::read` untouched until `PdfEditor.outline` moves (4e/4f) | §3.2; migration rule; L70 |
| b5 | On the new surface an integer page in a destination is a 0-based page index (the parser's documented rule), for the outline and also for named and open destinations; the legacy editor JSON keeps its rule | one rule per surface; it is the rule Docling gets today; 0 of 2,602 corpus items; pypdf has a third rule (an object number, `pypdf/_reader.py:358-363`), so there is no common convention to follow |
| b6 | One destination record for outline, named and open destinations: `has_page`/page (1-based), kind (the `pdf_destination_kind` enum, `enums.h:389-465`), `has_point`/x/y in the cell frame (the parser's transform, `outline.h:205-221`), target page width and height, and the raw arguments as stored (SPAN_F64, NaN for null) | Docling's need (position, page height) plus the editor's (arguments, e.g. zoom); one resolver |
| b7 | Page labels as `page_label(n)` only | plan §10; rule 1 (no 0-based position table) |
| b8 | Links, label ranges, attachment bytes, editor output encryption → 4e; XMP decoding, permission names → 4f (§1.3) | each has a home; not document-level reads of a loaded document |
| b9 | Encryption as encrypted, revision, version, raw `/P` and method enums; the spec lists the permission bits | the editor's reader as is; no Python mapping moved early |
| b10 | Viewer preferences and structure attributes as JSON text (the existing bounded `pdf_object_json` view) | arbitrary PDF dictionaries; plan §9.1 already crosses such data as JSON |
| b11 | Attachment `size` as a new `DPDF_DTYPE_I64 6` (ABI-additive); 0 when unknown, as today | a byte count; no dtype today holds a `size_t` faithfully (F64 is exact only to 2^53) |
| b12 | Scripts carry their text, not only their names (plan §4 says "script names") | the editor reads the text today and `PdfEditor.javascript` returns it; 4e/4f would otherwise lose it |
| b13 | Page numbers 1-based with `has_page` flags; tables' rows 0-based; table kinds continue after 8; page and DocumentInfo table kinds refuse each other | spec §1.1 and §8 |
| b14 | The legacy path is untouched (§4): `get_annotations`, the editor bindings, the Python wrappers' 0→1 conversions, the compat module | migration rule; 4e/4f/5b |
| b15 | Corpus parity once in 4d.3, against the legacy parser and the legacy editor; `document_info` before each page parity run (§5) | L62 (3); the exit |
| b16 | ASan/UBSan once (4d.2, new owners); one TSan `run_lifecycle` case (4d.2, `document_info` during a run); no other sanitizer runs | L40: only the new lifetime and concurrency claims |
| b17 | No Windows VM, no RHEL replay; the Ubuntu container only for bindgen in 4d.4 | L62 (3); no MSVC-specific code; the qpdf 11 path unchanged |
| b18 | Docling migration note (plan §11): `get_annotations(key).table_of_contents` → `parser.document_info(doc)` OUTLINE table; `level` is the depth (`iterate()`'s level), `page`, and `y_top = page_height − y` when `has_point` | Docling owns the adapter (L3) |

---

## 8. Plan text that is overclaimed, over-cautious or misplaced

1. **§14 4d exit "`get_annotations`/editor-read equivalence on the corpus"**: for the legacy routes, equivalence holds
   by construction. The editor's `annotations()` calls the parser's reader (`docling_editor.h:1196-1210`), and in read
   mode every editor read runs on the parser's decoder type (`:495-504`). Probe 1: 466/466 identical. The meaningful
   exit is "the new `DocumentInfo` equals the legacy parser and editor readers field by field on the corpus, with the
   editor's 0-based pages + 1" (§5).
2. **§4 "the two outline readers merge" / §12.3 "Duplicate outline readers | 4d"**: the new surface needs one reader
   in 4d. Deleting the editor's legacy reader does not belong to 4d. Its only caller is the pybind11 `outline_tree`
   behind `PdfEditor.outline` and the compat module, so it goes when that caller moves (4e/4f), per the migration rule
   (b4).
3. **§4 "script names"**: understated; the scripts' text is read and used today (b12).
4. **§4 "the union of the parser's annotations (form, …)"**: the parser's `form` (a raw dictionary dump) and the
   editor's form (typed fields) are different data, not one field (A2).
5. **§10 row "Editor destinations (outline, links, named, open)"** as 4d scope (§14 "destination and label rows of
   §10"): links are page-level and go to 4e. The label-range row is an edit (4e).
6. **§14 4d "parser and editor readers behind one implementation"**: true of the builder. The editor route is wired
   in 4e (no editor handle before it); 4d proves it against the legacy editor reads.
7. **§6 `parser.document_info(doc); // lazy, no page decode`**: "lazy" is ambiguous. It is built at the call (nothing
   at load, no page decoded), not section by section (b2).
8. **§10 "`page_labels` … `DocumentInfo.page_label(n)` by page number"**: right. It should also say "no positional
   list" (b7); the legacy `page_labels` list is 0-based by position.

---

## 9. Findings while scoping (classification, L42)

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | The parser's `meta_xml` deletes every CR/LF and collapses every whitespace run of the XMP packet, inside values too (`annots.h:93-97`), and decodes the stream with `qpdf_dl_all` where the editor uses the default level. On the corpus it differs from the raw packet on all 156 documents with XMP, and is the normalized raw packet on all 156. | pre-existing, upstream | backlog candidate **B41** (legacy, goes with `get_annotations` in 5b); DocumentInfo gives raw bytes under A3 (i) |
| F2 | The readers disagree on an integer page in a destination: the parser reads it as a 0-based page index (deliberately, `outline.h:229-245`), the editor's readers give no page (outline, named, open, links, `object_json.h:166`), and pypdf reads it as an object number. 0 of 2,602 corpus outline items. | pre-existing | DocumentInfo settles it (b5); backlog candidate **B42** for the legacy editor and compat path (decide when 4e/4f rebase them on DocumentInfo) |
| F3 | The editor's outline guard `MAX_DEPTH = 64` (`outline_ops.h:87`) is never reached: qpdf's helper stops expanding at depth 50 (probe 2: 70- and 200-deep chains give 51 items in both readers) | pre-existing, harmless | none (L60: not a deletion 4d needs) |
| F4 | The parser's outline title is UTF-8-fixed and the editor's is not (`outline.h:152`, `outline_ops.h:163`); no difference on the corpus or on a lone-surrogate title (qpdf's `getUTF8Value` already yields valid UTF-8) | pre-existing, no effect seen | none; the typed walk keeps the parser's fix |
| F5 | `get_annotations` on `PDF32000_2008.pdf` builds a 19 MB JSON (structure 669 ms, rest 210 ms); the eager DocumentInfo build costs about the same (structure JSON plus flattening) | by design (legacy does the same) | spec §1.4 names the cost (4d.1) |

---

## 10. Top risks

1. **The typed walk changes the legacy JSON.** Guarded by the before/after corpus hashes in 4d.1, by the existing
   outline tests, and by the editor's untouched reader in the 4d.3 parity run.
2. **The form reader changes the parser's QPDF during a run.** A `QPDFAcroFormDocumentHelper` on the shared QPDF
   could, in principle, repair field dictionaries that later page buffers then carry. The parser already builds one
   for page extraction, so this is unlikely. 4d.3's parity calls `document_info` before each page parity run, so any
   effect on pages shows as a mismatch.
3. **Surface size.** About 15 scalar accessors and up to 13 table kinds in four languages (with A1 (i) and A2 (i)).
   The generic table and column calls and the existing TSV verbs keep the runners' growth small. A1 (ii) removes five
   table kinds.
4. **Structure flattening from JSON** costs a JSON build per call (at worst 0.7 s, as legacy). It is not on the page
   hot path (U2). If it is too slow, a typed walk inside `structure.h` is the fallback, but it touches a file 4d
   otherwise leaves alone.
5. **`docinfo.pdf`** packs many features into one fixture. The builder helpers exist (`pdf_builder.py`,
   `outline_fixtures.py`). A structure tree with an OBJR kid needs care.
6. **The new I64 dtype** (b11) touches all four runners and the column type checks. Using F64 instead avoids it, at
   the cost of a byte count typed as a double.
