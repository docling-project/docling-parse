# Step 4d.3 implementation report: DocumentInfo in Python, and the corpus parity run

Base `9ba564d` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1–U9, L40, L42, L60, L62, L63, L70, L87–L93),
`review/step4d-scoping.md` §3.4, §5, §6 row 4d.3, §7 (b) b2, b13–b15, b18 (amended by L88–L93),
`review/step4d1-implementation-report.md`, `review/step4d2-implementation-report.md`, the 4b.3 and 4c.3 reports,
`docs/api/spec.md`. Route: macOS arm64, Apple clang, CPython 3.15 (`.venv`), nanobind 3.1. No VM, no container, no
sanitizer run (brief). **MSVC: not verified. Linux: not verified.**

**Verdict: done.** `docling_pdf._native` binds everything 4d.1 and 4d.2 added: `Parser.document_info(doc)`,
`DocumentInfo` with its scalars, `page_label(n)` and six tables with row views, the `Encryption` value, the enums
`DestinationKind` and `EncryptionMethod`, and the I64 dtype. The Python conformance runner reads `docinfo.tsv` after
`slice.tsv` (L91 D1, no fold): all 407 rows pass (281 + 126). The stub is regenerated and has no drift; the names are
re-exported from `docling_pdf`. The one corpus parity run compared 89,964 DocumentInfo values on 466
documents against the legacy parser and editor readers with **0 mismatches**, its bite (a page offset in the C
builder) gave 1,890; the 4b page parity, now with `document_info` called before each run (b15), stayed at **0
mismatches** over 99,718,260 values. No C ABI, C++ SDK, engine, legacy-path or Rust change. No user decision is
open.

## 1. Commits (`9ba564d..`, this report last)

| Commit | Subject |
|---|---|
| `20c66f8` | feat(4d.3): _native binds Parser.document_info, DocumentInfo, its six tables and row views, Encryption, DestinationKind, EncryptionMethod and the I64 dtype |
| `d772950` | test(4d.3): corpus parity of DocumentInfo against the legacy parser and editor readers (opt-in); spec Python column |
| (last) | docs(4d.3): implementation report |

All committed as the configured user with `-s` and the `Co-Authored-By` trailer. `git diff --numstat 9ba564d d772950`:
6 files, +1227/−107 (`native.cpp` +105/−2, the stub +502, `__init__.py` +32, the conformance runner +194/−47, the
parity test +324/−1, `spec.md` +70/−57). Files: `src/python/native.cpp`,
`docling_pdf/_native.pyi`, `docling_pdf/__init__.py`, `tests/test_unit_native_conformance.py`,
`tests/test_regression_native_parity.py`, `docs/api/spec.md`, this file. Not touched (scoping §4, b14, L60):
`include/`, `src/capi/`, `src/parse/`, `src/edit/`, `src/engine/`, `app/`, `src/pybind/`, `docling_pdf/pdf_parser.py`,
`pdf_editor.py`, `_pdf_document.py`, the compat module, Rust, `tests/conformance/*` (no row, fixture or generator
change), `native_memory.h`, `release_native_memory_every_n_pages`, `do_thread_safe`, the renderer and the
parser/renderer split. Nothing deleted.

## 2. The API added (Python, `docling_pdf._native`)

- `Parser.document_info(doc: int) -> DocumentInfo`: through the parser's call mutex with the GIL released, as
  `page_count` (§3 D1).
- `DocumentInfo` (`close()`, `is_closed`, `with`, copies over the same handle, no pickling):
  properties `language: str | None`, `xmp: memoryview | None` (1-D, contiguous, read-only `B`, retains the info),
  `marked: bool`, `pdf_version: str`, `extension_level: int`, `encryption: Encryption`, `page_layout`,
  `page_mode`, `viewer_preferences: str | None`; methods `page_label(page: int) -> str` and `outline()`, `info()`,
  `named_destinations()`, `open_destination()`, `attachments()`, `scripts()`.
- `Encryption`: read-only `encrypted`, `revision`, `version`, `permissions`, `stream_method`, `string_method`,
  `file_method` (the last three `EncryptionMethod`).
- Tables and row views: `OutlineTable`/`OutlineItem`, `InfoTable`/`InfoEntry`,
  `NamedDestinationTable`/`NamedDestination`, `OpenDestinationTable`/`OpenDestination`,
  `AttachmentTable`/`Attachment`, `ScriptTable`/`Script`, by the 4b.3 field rules (a scalar is a `memoryview`
  property of the table and a `float`/`int`/`bool` of the row view; text is a method giving `list[str]` and a `str`
  of the row view; `arguments` is a method giving one `memoryview` per row). The destination record is bound once
  (`field_binder::destination()`) for the three tables that have it.
- Enums `DestinationKind` (`none` … `unknown`) and `EncryptionMethod` (`none`, `rc4`, `aes`, `aesv3`, `unknown`),
  the C++ names. The `kind` column and `OutlineItem.kind` hold the integer values, as the C++ column does.
- I64: `scalar_kind::i64`; `file_size` is a `q` memoryview, `Table.column("file_size")` works.

Re-exported from `docling_pdf` (the lazy list and the `TYPE_CHECKING` imports): the 16 new public names; checked
that the public `_native` names (without the iterator classes) equal `_NATIVE_EXPORTS` and that
`docling_pdf.DocumentInfo is _native.DocumentInfo`. Stub: `python -m nanobind.stubgen -q -m docling_pdf._native -o
docling_pdf/_native.pyi`, run twice, byte-identical. Spec (`docs/api/spec.md`): header, §1.9 (names, views, row
views, wrappers, GIL), the Python cells of §5, §5.1, §8.7–§8.12, §10 (Python runs `docinfo.tsv`; the lifetime test;
the parity), §11.

## 3. Choices and deviations

| # | Scoping / brief | Done | Why |
|---|---|---|---|
| D1 | b2: `document_info` "during runs and from any thread" | through the shared call mutex (L67 (2)), GIL released | every Python parser call takes it so that `close()` from another thread cannot free the parser under a running call. So a `document_info` from a second thread waits while another thread is blocked in `next()`; between `next()` calls, and on the consuming thread, it runs at once (the conformance row `info_after_unload` calls it during a run). Bypassing the mutex would need a second parser handle that `close()` cannot free; nothing measured asks for it (L70). Spec §1.9 says so |
| D2 | scoping §3.4 names | row views `OutlineItem`, `InfoEntry`, `NamedDestination`, `OpenDestination`, `Attachment`, `Script` | C++ has no row views; names as 4b.3's (`Cell`, `Link`, …): the singular of the row. A reviewer may prefer others; cheap until 5c |
| D3 | U1 names | scalars are properties, `page_label(n)` and the tables are methods | spec §1.9's rule (O(1), no side effect → property; tables are methods, as `Page.shapes()`); `info.info()` keeps the host's D2 of L93 |
| D4 | — | the runner checks a table kind of the other owner only as "the row expects `invalid_argument`" | as C++ (spec §10): the typed calls cannot ask for a page table on a `DocumentInfo` or the reverse |
| D5 | scoping §5: "a view-lifetime test for DocumentInfo columns" | `test_info_views_keep_their_owner_alive`: the XMP bytes, `page`, `arguments` and `file_size` views and two row views, read with `tobytes()` after the info is closed (a closed info raises `ClosedError`), its copy, the tables, the unload and the parser are gone; `info_after_unload` does the same through a run | the 4c.3 pattern; no bite for the lifetime test (it rests on the `column_view` owner capsule that the existing lifetime tests cover; no sanitizer run, brief) |
| D6 | b15: `document_info` before each page parity run | one line in the 4b function (`native.document_info(doc)` after the load, before the run); the 4c render function unchanged | the 4b function compares every page field exactly, which is what risk 2 needs; the render function would cost a second corpus render run for the same claim |
| D7 | parity "field by field" | not compared, because no legacy reader has them: the outline `arguments` (neither legacy outline reader gives them), the named/open destinations' `x`, `y`, `page_width`, `page_height` (the editor gives none). Their values come from `pdf_outline::read_destination`, whose output for the outline is compared against the parser (`point`, `page_size`) | stated, not hidden; the conformance rows check them on `docinfo.pdf` |

## 4. What was run (L40)

| Check | Result |
|---|---|
| `cmake --build /tmp/step3b1/build-py --target _native`, the module and `libdocling_pdf.dylib` copied into `docling_pdf/` (checkpoint iterations, `DOCLING_PDF_RESOURCES` set) | builds |
| `pytest tests/test_unit_native_conformance.py` at the checkpoint | **429 passed** (407 rows + 22 tests; 4c.3: 301 = 280 rows + 21 tests) |
| Row bite (seven `docinfo.tsv` expectations changed in place, restored from a copy: the XMP size, outline 0 page, a NaN argument, `/P`, `page_label 2`, `file_size`, `info_after_unload`'s page) | **7 failures**, each on its row; restored, `git status` clean |
| `ruff format`, `ruff check`, `mypy` on the changed Python files | clean |
| Stub regenerated twice | **no drift** |
| `uv sync --reinstall-package docling-pdf` (5 min 59 s), freshness (B29) | exit 0; `_native` 18:00:02 and `libdocling_pdf.dylib` 17:59:45, newer than `native.cpp` 17:44:48 and `src/capi/docling_pdf.cpp` 17:53:24 (its restore after the bite); `pdf_parsers` rebuilt at 18:00:02 |
| `pytest tests/test_unit_native_conformance.py` on the reinstalled package | **429 passed**, without `DOCLING_PDF_RESOURCES` |
| ctest `/tmp/step3b1/build-py` (rebuilt: every target, after the bite build) | **20/20** |
| ctest `/tmp/step3b1/build-native` | not run: not rebuilt (no C or C++ change) |
| `uv run --no-sync pre-commit run --files <changed files>` | every hook passed |

### 4.1 The parity run (once)

`DOCLING_PDF_TEST_NATIVE_PARITY=1 uv run --no-sync pytest tests/test_regression_native_parity.py -k
"document_info or native_matches_legacy" -s -q` on the reinstalled package: **2 passed in 89.88 s**. Log:
`/tmp/step4d3/parity-final.log`.

**DocumentInfo** (`test_native_document_info_matches_legacy_on_the_corpus`): per document, `Parser.document_info`
(load, build, unload) against the legacy parser's raw `get_annotations()` JSON (the pybind11 dict, not the pydantic
model) and the legacy editor's pybind11 reads on the same file (`PdfEditor(source=…)._native`), editor pages + 1.

| Comparison (legacy side) | Values |
|---|---:|
| named destinations: the record `has_page`, `page`, `kind`, `arguments` (editor `named_destinations()`) | 29,904 |
| outline: `has_page`, `page`, kind name, `page_width`, `page_height`, `has_point`, `x`/`y` (parser `table_of_contents`) | 15,567 |
| outline: title, URL, open, object (editor `outline_tree()`) | 10,408 |
| named destinations: the names, sorted | 7,476 |
| outline: `has_page`, `page` (editor, + 1) | 5,204 |
| `page_label(n)` for every page (editor `page_labels()[n-1]`) | 4,686 |
| encryption: encrypted, R, V, `/P`, the three methods (editor `document_info()`) | 3,262 |
| `/Info` key and value rows (editor) | 3,154 |
| outline: title, level (parser) | 5,204 |
| version and extension level; page layout and mode (editor) | 1,864 |
| outline items with no legacy destination: `has_page` 0 | 651 |
| language, `marked` (parser); viewer preferences as parsed JSON (editor) | 1,398 |
| XMP: raw bytes (editor), normalized (parser `meta_xml`) | 932 |
| open destination (editor `document_settings()`) | 128 |
| attachments (editor `attachments()`, `size` = `file_size`) | 126 |
| scripts (editor `javascript()`) | 0 (no corpus document has one; `docinfo.pdf`'s rows cover them) |
| **total** | **89,964** |

Corpus coverage: 466 documents (0 fail to load), 55 with an outline (2,602 items), 21 with named destinations
(7,476), 32 with an open destination, 18 with an attachment, 9 encrypted (owner password only), 156 with XMP, 0 with a
document-level script. 4 s for the 466 documents (native build, legacy parser annotations, legacy editor).

**By design, counted, not compared as equal:**
- **XMP (L87, B41):** the raw packet differs from `meta_xml` on 156 documents (every document with XMP). Compared
  exactly instead: the raw bytes against the editor's `document_info()["xmp"]`, and the raw bytes after the parser's
  normalization (CR/LF runs deleted, then runs of two or more ASCII whitespace made one space, `annots.h:93-97`)
  against `meta_xml`.
- **Integer page in a destination (b5, B42):** 0 rows on the corpus (the scoping found 0 of 2,602 outline
  items; none in the named or open destinations either). The test counts such a row and compares the rest of its
  record.
- **Outline items without a page:** 651 items have no legacy parser destination (it emits one only with a page,
  4d.1 F3); for them the native `has_page` is checked to be 0 and the editor's `page` to be null.

**Bite:** `copy_destination` in `src/capi/docling_pdf.cpp` set `page = page_number + 1` for pages above 1 (the
builder's one page-copy point for the outline, named and open destinations); `libdocling_pdf` rebuilt in build-py,
copied in, the source restored after. **1,890 mismatches**: 1,833 in the outline against the parser, 39 in the
outline against the editor, 18 in the named destinations (log `/tmp/step4d3/parity-bite.log`).

**Pages (b15):** `test_native_matches_legacy_on_the_corpus` (4b.3's) with `document_info` before each document's run:
466 documents, 1,021 pages, **99,718,260 values, 0 mismatches**, 86 s (4b.3: the same 99,718,260 values, 0 mismatches, 83 s), so building the snapshot before a run changes no page (risk 2).

## 5. Findings

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | A `libdocling_pdf` built in `/tmp/step3b1/build-py` and copied into `docling_pdf/` looks for its assets in the build tree (`IoError: asset folder not found: /tmp/step3b1/build-py/pdf_resources`) unless `DOCLING_PDF_RESOURCES` is set; the installed package finds them | pre-existing build tooling, harmless (only the copy shortcut of the checkpoints) | none |

No mismatch on the corpus, so no corpus finding; 4d.2's F3 (a failing page-label reader) did not occur: `page_label`
equals the editor's list on every page of every document. No bug fixed outside the step (L42). Nothing critical.

## 6. Not verified

- Linux/libstdc++, MSVC, CPython other than 3.15; the split (limited-API) build of `_native` (the new code adds no
  CPython API call).
- Python under a sanitizer; the lifetime claims rest on the tests of §3 D5.
- `document_info` from several Python threads at once: no Python test; the C calls are 4d.2's TSan case, and the
  binding keeps no state of its own on a `DocumentInfo` (its tables' row-column caches are used with the GIL held).
- The 4c render parity was not rerun (D6). The whole pytest suite and Rust are 4d.4's.

## 7. Open decisions

None for the user. For the host: D1 (the call mutex makes a cross-thread `document_info` wait for a blocked
`next()`), D2 (row view names).
