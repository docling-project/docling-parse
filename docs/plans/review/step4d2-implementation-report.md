# Step 4d.2 implementation report: the DocumentInfo editor-read sections in C and C++

Inputs: `LEDGER.md` (U1–U9, L40, L42, L60, L62, L63, L70, L87–L92), `review/step4d-scoping.md` §3.3–§3.5, §4, §5,
§6 row 4d.2, §7 (b) b5–b13, b16, b17 (amended by L88–L91), `review/step4d1-implementation-report.md`, plan rev 3 §4,
§8, §10, `docs/api/spec.md`. Base: `fd7446c` (branch `main`, tree clean). Commits: `7fc98b5`, `651a4a9`, `131080e`,
`a4132d8` and the commit of this file; the host's `03f2a58` (L92, ledger only) lies between `fd7446c` and `7fc98b5`.
Range `fd7446c..HEAD`.

**Verdict.** 4d.2's scope is in: PDF version and extension level, the `/Info` dictionary, encryption (b9), page
labels as `page_label(n)` only (b7), named and open destinations with the 4d.1 destination record (b5, b6), page
layout and mode, viewer preferences as JSON text (b10), attachment metadata with an I64 byte count (b11), scripts with
their text (b12), in the C ABI and the C++ SDK, built by the 4d.1 builder over `QPDF&` from the existing `src/edit`
readers (b3, none edited). 68 new rows in `docinfo.tsv` pass in C and C++, a six-value bite fails on exactly those
six rows, ASan/UBSan are clean over the runners and `run_lifecycle`, the new TSan case is clean over 200 iterations and
catches both bites, ctest passes in both build dirs, `cargo +1.100.1 test` passes. No user decision is open; two naming
choices need the host's eye (§4 D1, D2).

---

## 1. Commits and files

| Commit | What |
|---|---|
| `7fc98b5` | C ABI: six scalar getters, five table kinds, `DPDF_DTYPE_I64`, `DPDF_CRYPT_*`; the builder's new sections; `pdf_outline::read_destination` (extracted from `get_destination`) |
| `651a4a9` | C++ SDK (`Encryption`, `EncryptionMethod`, five table classes, `Column<std::int64_t>`); `docinfo.pdf` grows the editor sections; 68 `docinfo.tsv` rows; the C and C++ runners (verbs, table names, the password); the dangling-temporary fix in the scripts section (§6 F1) |
| `131080e` | `run_lifecycle`: `document_info_during_run` (b16) |
| `a4132d8` | spec §1.4, §1.8, §5.1, §8 (I64), §8.8–§8.12, §10, §11 |
| (last) | this report; the fixture generator's comment placement (ruff) |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/parse/qpdf/outline.h`,
`docs/api/spec.md`, `tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`, `tests/cpp/test_run_lifecycle.cpp`,
`tests/conformance/make_fixtures.py`, `tests/conformance/docinfo.pdf`, `tests/conformance/docinfo.tsv`.

Not touched (scoping §4, L60, b14): `src/edit/*` (`document_info.h`, `catalog_ops.h`, `attachment_ops.h`,
`object_json.h` are called, not edited), `structure.h`, `annots.h`, `to_json.h`, `outline_helper.h`,
`docling_editor.h`, the engine, `edit_bindings.h`, `app/pybind_parse.cpp`, the Python package, `native.cpp`, Rust,
`native_memory.h`, `release_native_memory_every_n_pages`, `do_thread_safe`, the renderer and the parser/renderer
split, `slice.tsv`, the other fixtures (only `docinfo.pdf` was rewritten; the generator was not rerun for the others,
so `encrypted.pdf` keeps its bytes). Nothing deleted.

## 2. The API added

C (`include/docling_pdf.h`; 102 → 108 exported `dpdf_*` functions):

```c
#define DPDF_TABLE_INFO 10
#define DPDF_TABLE_NAMED_DESTINATIONS 11
#define DPDF_TABLE_OPEN_DESTINATION 12
#define DPDF_TABLE_ATTACHMENTS 13
#define DPDF_TABLE_SCRIPTS 14
#define DPDF_DTYPE_I64 6
#define DPDF_CRYPT_NONE 0 ... DPDF_CRYPT_UNKNOWN 4      /* RC4 1, AES 2, AESV3 3 */
dpdf_status dpdf_document_info_version(const dpdf_document_info_t*, dpdf_span_t* pdf_version, int32_t* extension_level);
dpdf_status dpdf_document_info_encryption(const dpdf_document_info_t*, bool* encrypted, int32_t* revision,
    int32_t* version, int32_t* permissions, int32_t* stream_method, int32_t* string_method, int32_t* file_method);
dpdf_status dpdf_document_info_page_label(const dpdf_document_info_t*, int32_t page, dpdf_span_t* label, dpdf_error_t** err);
dpdf_status dpdf_document_info_page_layout(const dpdf_document_info_t*, bool* has_layout, dpdf_span_t* layout);
dpdf_status dpdf_document_info_page_mode(const dpdf_document_info_t*, bool* has_mode, dpdf_span_t* mode);
dpdf_status dpdf_document_info_viewer_preferences(const dpdf_document_info_t*, bool* has_preferences, dpdf_span_t* json);
```

The scalar getters follow 4d.1's: no `err`, they fail only on NULL; text is a span owned by the info.
`page_label` takes `err` because it validates its input (`INVALID_ARGUMENT` outside `1..page count`).

Tables (spec §8.8–§8.12), through the existing `dpdf_table_*` calls; `dpdf_page_table` refuses 10–14 and
`dpdf_document_info_table` refuses 1–8:

| Kind | Rows | Fields |
|---|---|---|
| `INFO` | `/Info` string entries, sorted by key | `key`, `value` |
| `NAMED_DESTINATIONS` | one per name, sorted (the `/Dests` dictionary, then the `/Names /Dests` tree, which wins) | `name`, the destination record |
| `OPEN_DESTINATION` | 0 or 1 | the destination record |
| `ATTACHMENTS` | one per embedded file, sorted by name | `name`, `filename`, `description`, `mime_type`, `creation_date`, `modification_date` (UTF8), `file_size` (I64) |
| `SCRIPTS` | one per document-level script, sorted by name | `name`, `script` |

C++ (`include/docling_pdf.hpp`): `DocumentInfo::pdf_version()`, `extension_level()`, `encryption()` (struct
`Encryption`, enum class `EncryptionMethod`), `page_label(int)`, `page_layout()`, `page_mode()`,
`viewer_preferences()` (each `std::optional<std::string>`), `info()`, `named_destinations()`, `open_destination()`,
`attachments()`, `scripts()`; classes `InfoTable`, `NamedDestinationTable`, `OpenDestinationTable`, `AttachmentTable`,
`ScriptTable`; `Column<std::int64_t>`.

## 3. How it is built

- **Builder (b3).** `build_document_info(QPDF&)` gained sections, each calling an existing reader and copying its
  output: `pdf_document_info::read` (already called for XMP in 4d.1; now also version, extension level, `/Info`,
  encryption, one section), `pdf_catalog_ops::page_labels`, `pdf_catalog_ops::read_settings` (layout, mode, viewer
  preferences; its `open_destination` JSON is not used), `pdf_attachment_ops::read`, `pdf_attachment_ops::javascript`.
  Viewer preferences are the reader's bounded JSON (`pdf_object_json::to_json(…, 3)`) dumped compactly, invalid UTF-8
  replaced.
- **Named and open destinations (b5, b6, §3.3).** The editor's resolver `pdf_object_json::resolve_destination`
  gives the destination array (GoTo actions, named indirection, the `<< /D >>` unwrap); `pdf_outline::read_destination`
  makes the record with the outline walk's rules (1-based page, integer page = 0-based index, cell-frame point, page
  size). `read_destination` is the second half of 4d.1's private `get_destination`, moved into a public method with
  no change to its body; `get_destination` now resolves the item's array and calls it, so the outline and its legacy
  JSON run the same code as before. The names are enumerated in the builder as `catalog_ops::named_destinations`
  does (§4 D4).
- **Rows.** `destination_record` holds the record's fields; `outline_row` and `named_destination_row` derive from it,
  `OPEN_DESTINATION` binds it directly; one macro lists its fields for all three tables. `copy_destination` copies a
  walked item into it (used by the outline too: 4d.1's inline copy became that function). `text_pair_row` serves
  `INFO` (`key`, `value`) and `SCRIPTS` (`name`, `script`).
- **UTF-8.** Text copied from the editor's readers goes through `fix_into_valid_utf8` (spec §1.5: UTF-8 throughout; a
  PDF name may hold any bytes). On valid input it is the reader's text unchanged.

## 4. Deviations from the scoping, and refinements

| # | Scoping | Done | Why |
|---|---|---|---|
| D1 | attachment field `size` (b11) | **`file_size`** in C and C++ (I64) | the C++ typed accessor `size()` would hide `Table::size()`, the row count, on `AttachmentTable`; one name in every language (U1). **Host:** a naming choice the scoping left to the agent ("the agent may refine names"); a reviewer may prefer `size` with a hand-written C++ accessor |
| D2 | table `INFO` (§3.4) | `DPDF_TABLE_INFO`, C++ `DocumentInfo::info()` -> `InfoTable` | the scoping's name; the legacy Python editor calls the same data `metadata`. **Host:** `info.info()` reads oddly; a rename is cheap until 4d.3 binds it |
| D3 | `pdf_version` (text), `extension_level` (I32) as two accessors | one C getter `dpdf_document_info_version(info, &version, &level)`; two C++ methods | the header's two values come from one reader; C++ keeps the scoping's two names |
| D4 | named destinations "the editor's resolver, then the record" | the builder repeats the editor's enumeration (`/Dests` dictionary, then the name tree; sorted, the tree wins; names without a destination array dropped) and calls `resolve_destination` per entry | `catalog_ops::named_destinations` returns JSON (0-based page, no point), not the arrays; editing it is out of bounds (b3). About 20 lines, the same loop. The 4d.3 parity run compares the two |
| D5 | open destination "a 0- or 1-row table, or a scalar accessor group" | the 0/1-row table | it reuses the record's columns and accessors |
| D6 | method enums (b9) | `DPDF_CRYPT_NONE 0`, `RC4 1`, `AES 2`, `AESV3 3`, `UNKNOWN 4` | "none" first and "unknown" last, as `DPDF_DESTINATION_*` (D3 of 4d.1) |
| D7 | — | version, `/Info`, XMP and encryption are one section | they are one reader (`pdf_document_info::read`); in 4d.1 only XMP used it. If it throws, all four are empty (spec §5.1 says so) |
| D8 | — | `info encryption <password or ->` loads the row's file with that password (C and C++ runners) | `encrypted.pdf` needs its user password; `open_doc`/`doc_t` take it only for this verb. Python and Rust need the same in 4d.3/4d.4 |
| D9 | — | C runner `MAX_ROWS` 400 → 512 | 407 rows now |
| D10 | — | text from the editor's readers fixed into valid UTF-8 (§3) | spec §1.5; identical on valid input |

## 5. What was run (L40)

| Check | Result |
|---|---|
| Legacy editor oracle (`PdfEditor` with the installed legacy binding) on `docinfo.pdf` and `encrypted.pdf` (`/tmp/step4d2/oracle.py`) | version `1.7`/0; info `{Author: Äs, Title: Document info}`; labels `[i, p-1]`; layout `/TwoColumnLeft`, mode `/UseOutlines`; preferences `{"/Direction": "/R2L", "/HideToolbar": true}`; open `{page 1, /XYZ, [10, 300, null]}`; named `chapter` p0 `/FitH [600]`, `index` page null `/Fit` (B42), `legacy` p0 `/FitR`, `wrapped` p1 `/FitH [400]`; attachment `notes.txt` 11 bytes `text/plain` with both dates; script `init` = `var x = 1;`; `encrypted.pdf` R 3, V 2, P −4, methods `none`. Every expected value in the new rows agrees (pages + 1; `index` is page 2 by b5) |
| `c_consumer`, `sdk_conformance` on `slice.tsv` + `docinfo.tsv` | **407 rows, 0 failures** in C (also under the comma locale); **407 rows + closed, 0 failures** in C++ (281 + 126 rows; 68 new) |
| Row bite (scratch copy `/tmp/step4d2/bite-rows`, six expectations changed: P, `page_label 2`, the named `index` page, the open `x`, `file_size`, the script text) | **6 failures in C, 6 in C++**, each on its row |
| ctest `/tmp/step3b1/build-native` (all targets rebuilt) | **12/12** (incl. `check_exports`: 108 `dpdf_*`, 0 other; `run_lifecycle` 20 iterations with the new case) |
| ctest `/tmp/step3b1/build-py` (all targets rebuilt; `_native` compiles against the new headers) | **20/20** |
| `cargo +1.100.1 test --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`), the committed bindings over the new library | **18 passed** (conformance over `slice.tsv`), as 4d.1 |
| ASan/UBSan, once (route of 4c.2: `/tmp/step4d2/san/build.sh`, `-fsanitize=address,undefined -fno-omit-frame-pointer -g -O1`, `ASAN_OPTIONS=halt_on_error=1:detect_container_overflow=0`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; bundled static libraries not instrumented) | `c_consumer` **407 rows, 0 failures, no report**; `sdk_conformance` **407 rows + closed, 0 failures, no report**; `run_lifecycle … 20` **0 failures, no report** |
| TSan, once (`-fsanitize=thread -g -O1`, `TSAN_OPTIONS=halt_on_error=1`) | `run_lifecycle … 200` (all eight cases, incl. `document_info_during_run`): **200 iterations, 0 failures, no report** |
| **TSan bite (snapshot)**: the page labels built in a function-static vector, then copied into the info | **caught**: rc 134, data race in `vector::clear` (`build_document_info`, the page-labels section) between two `Parser::document_info` calls |
| **TSan bite (lock)**: `pdf_decoder<DOCUMENT>::with_qpdf` without its lock | **caught**: rc 134, data race in `QPDF::Doc::Objects::resolve` (a `std::map` erase) under `build_document_info`, called from `dpdf_parser_document_info` |
| `uv run --no-sync pre-commit run --files <changed files>` | passed (ruff reformatted one line of `make_fixtures.py`; the comment was then moved above it, the fixture bytes checked identical to the committed `docinfo.pdf`) |

The new `run_lifecycle` case: a parser with two workers and `max_pending_results = 1` loads `docinfo.pdf` twice and
runs both documents; three threads (two on document a, one on b, each after a random delay up to 0.5 ms) call
`document_info` three times and check the outline (8 rows), `page_label(2)`, the named destinations (4, row 3
`wrapped`), the info table (2) and the viewer preferences, while the owner drains the run (4 pages expected).

Not run (brief, L40): the full pytest suite (4d.4), `test_unit_native_conformance.py` (it reads `slice.tsv`, which is
unchanged, through `_native`, whose source is unchanged; build-py's ctest compiles `_native` against the new headers),
the corpus parity of the new surface (4d.3), the before/after corpus hash of the legacy `get_annotations()` (the
outline change is a method extraction with an unchanged body; the outline rows pass), Windows, RHEL, an ASan bite.
The containers and the VM were not used.

## 6. Findings

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | The scripts section ranged over `javascript(qpdf).items()`: the temporary JSON died before the loop, so the table had 0 rows (use of freed memory). Committed in the checkpoint `7fc98b5`, caught by the new rows, fixed in `651a4a9` (the JSON is a named local) before any sanitizer run | introduced, fixed in this step | none |
| F2 | qpdf reports the stream, string and file methods only for `/V` 4 and 5: `encrypted.pdf` (RC4-128, R 3, V 2) gives `none` for all three, in the legacy editor as here | upstream (qpdf semantics), pre-existing | spec §5.1 says so; no backlog item (the values are as stored by the reader) |
| F3 | When the page-labels reader throws, the section is empty and `page_label(n)` is `INVALID_ARGUMENT` for every page, not only out-of-range ones | introduced, by the "failed section is empty" rule | none; qpdf's label helper warns rather than throws on damaged trees, and no corpus check has been run (4d.3 parity will show it) |
| F4 | `dpdf_page_table` on a DocumentInfo kind still says "unknown table kind" (4d.1 F4) | cosmetic | none |

No bug fixed outside the step (L42). No upstream code changed.

## 7. Open decisions

None for the user. For the host: D1 (`file_size`), D2 (`info()`); F3 if 4d.3's parity run shows a label failure.

## 8. Notes for 4d.3 and 4d.4

- The Python and Rust runners need: the `info` scalars `version`, `encryption <password>` (load with it),
  `page_label n` (value or status), `page_layout`, `page_mode`, `viewer_preferences`; the verb `i64`; the table names
  `info`, `named_destinations`, `open_destination`, `attachments`, `scripts` with `doc`; the I64 dtype (Python
  memoryview format `q`, Rust `column::<i64>`).
- bindgen regeneration (4d.4) picks up six functions, five table kinds, `DPDF_DTYPE_I64` and `DPDF_CRYPT_*`.
- 4d.3 parity against the legacy editor binding: `named_destinations` (page + 1, except integer pages: B42),
  `document_settings()["open_destination"]`, `attachments()` (`size` → `file_size`), `javascript()`, `page_labels()`
  (`page_label(n)` = `labels[n-1]`), `document_info()` (version, info, encryption), `document_settings()` (layout,
  mode, viewer preferences: compare after parsing the JSON text).
