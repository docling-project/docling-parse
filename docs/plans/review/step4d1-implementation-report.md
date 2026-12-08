# Step 4d.1 implementation report: the DocumentInfo handle and its parser sections in C and C++

Inputs: `LEDGER.md` (U1–U9, L40, L42, L60, L62, L63, L70, L87–L90), `review/step4d-scoping.md` (amended by L88–L90:
no structure tables, no form, XMP as raw bytes), plan rev 3 §4, §6, §8, §10, §14 "4d", `docs/api/spec.md`. Base:
`7750a71` (branch `main`, tree clean). Commits: `17ea89a`, `52d0554`, `403429c` and the commit of this file; range
`7750a71..HEAD`.

**Verdict.** 4d.1's scope is in: the `DocumentInfo` handle in the C ABI (create, retain, release, a table kind after
the page kinds), the builder over `QPDF&`, the `dpdf_table` owner change, the typed outline walk with `get()` as a
byte-identical formatter over it, the destination record (b6, with b5's 0-based integer-page rule on the new surface
only), language, raw XMP bytes (L87), `marked`; the C++ SDK `DocumentInfo` and `OutlineTable`; the spec sections;
`docinfo.pdf`; conformance rows in C and C++. All exit checks pass. One deviation needs the host's eye (the rows are
in a second TSV file, §5 D1); no user decision is open from this step.

---

## 1. Commits and files

| Commit | What |
|---|---|
| `17ea89a` | refactor: `pdf_outline` walks into typed `pdf_outline_item`s (`get_items()`); `get()` formats today's JSON from them |
| `52d0554` | feat: the C ABI handle, the builder, `DPDF_TABLE_OUTLINE`, the table owner member; C++ `DocumentInfo`, `OutlineTable`, `DestinationKind`, `Parser::document_info`; `docinfo.pdf`, `docinfo.tsv`; NaN expectations in both runners |
| `403429c` | the destination record keeps `kind` and `arguments` when the page does not resolve (§4 D3), an eighth outline item for it; spec §1.2, §1.4, §1.8, §5, §5.1, §8.7, §10, §11 |
| (last) | this report |

Files: `src/parse/qpdf/outline.h`, `src/capi/docling_pdf.cpp`, `include/docling_pdf.h`, `include/docling_pdf.hpp`,
`docs/api/spec.md`, `tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`, `tests/conformance/make_fixtures.py`,
`tests/conformance/docinfo.pdf` (new), `tests/conformance/docinfo.tsv` (new). Not touched (scoping §4, L60, b14):
`structure.h`, `annots.h`, `to_json.h`, `outline_helper.h`, `src/edit/*`, `docling_editor.h`, the engine,
`edit_bindings.h`, `app/pybind_parse.cpp`, the Python package, Rust, `native_memory.h`, `do_thread_safe`, the
renderer and the parser/renderer split. Nothing deleted.

## 2. The API added

C (`include/docling_pdf.h`; 95 → 102 exported `dpdf_*` functions, `check_exports` passes):

```c
typedef struct dpdf_document_info dpdf_document_info_t;
#define DPDF_TABLE_OUTLINE 9                      /* a DocumentInfo table kind */
#define DPDF_DESTINATION_NONE 0 ... DPDF_DESTINATION_UNKNOWN 9   /* XYZ 1, FIT 2, FIT_H 3, FIT_V 4, FIT_R 5, FIT_B 6, FIT_BH 7, FIT_BV 8 */
dpdf_status dpdf_parser_document_info(const dpdf_parser_t*, uint64_t doc, dpdf_document_info_t** out, dpdf_error_t** err);
dpdf_status dpdf_document_info_language(const dpdf_document_info_t*, bool* has_language, dpdf_span_t* language);
dpdf_status dpdf_document_info_xmp(const dpdf_document_info_t*, bool* has_xmp, const uint8_t** data, size_t* size);
dpdf_status dpdf_document_info_marked(const dpdf_document_info_t*, bool* marked);
dpdf_status dpdf_document_info_table(const dpdf_document_info_t*, int32_t kind, dpdf_table_t** out, dpdf_error_t** err);
void dpdf_document_info_retain(dpdf_document_info_t*);
void dpdf_document_info_release(dpdf_document_info_t*);
```

The scalar getters have no `err` (they fail only on NULL, as `dpdf_page_size`); text is a `dpdf_span_t` (as
`dpdf_page_text`), bytes are `data`/`size` (as `dpdf_encoded_image_bytes`). `dpdf_page_table` refuses kind 9 and
`dpdf_document_info_table` refuses 1–8 (`INVALID_ARGUMENT`). Tables use the existing `dpdf_table_*` calls.

`OUTLINE` fields (spec §8.7), one row per item, depth-first: `title` (UTF8), `level` (I32), the destination record
`has_page` (U8), `page` (I32, 1-based), `kind` (I32), `has_point` (U8), `x`, `y`, `page_width`, `page_height` (F64),
`arguments` (SPAN_F64, NaN for a non-number), then `url` (UTF8, empty when none), `open` (U8), `object` (I32). The
record's names are meant for the named and open destination tables of 4d.2 too.

C++ (`include/docling_pdf.hpp`): `DocumentInfo Parser::document_info(DocumentId) const`; `DocumentInfo` (copy =
retain, `close()`) with `std::optional<std::string> language()`, `std::optional<Column<std::uint8_t>> xmp()`
(contiguous, retains the info), `bool marked()`, `OutlineTable outline()`; `OutlineTable` with one typed accessor per
field; `enum class DestinationKind`.

Semantics (b2): built eagerly at the call under the document mutex (`with_qpdf`), from any thread, also during a
run; a detached snapshot (owned strings and rows) that outlives `unload`, the run, parser and source; no cache, no
laziness. A section whose reader throws stays empty with a WARNING, as legacy `get_annotations()` leaves it.

## 3. How it is built

- **Typed walk (b4).** `pdf_outline::get_items()` collects `pdf_outline_item`s depth-first with the parser's rules
  (destination via `getDest()` and the qpdf < 12 `<< /D >>` unwrap, the integer page index, the UTF-8 fix, the
  cell-frame transform). It also reads, from the same item dictionary, the URI of a URI action, the open state (the
  editor's `is_open` rule, copied: `/Count`'s sign, else pypdf's `/%is_open%`) and the object number. `get()`
  formats the items back into the nested JSON (`format()` rebuilds the nesting from the levels; `children` only when
  not empty; `null` without `/Outlines`). The extra reads do not reach the JSON. `pdf_outline_ops::read` is untouched.
- **Builder (b3).** `build_document_info(QPDF&)` in `src/capi/docling_pdf.cpp` calls the existing readers and copies
  their output into rows: `extract_language_in_json` (annots.h), `pdf_document_info::read(qpdf).get_xmp()`
  (document_info.h, the editor's raw bytes), `pdf_structure(qpdf, pages).get()["marked"]` (structure.h),
  `pdf_outline(qpdf, pages).get_items()`. It is a plain function over `QPDF&`, so 4e can call it under the editor's
  lock. The C entry checks the document and takes the decoder (`find_document`, a `shared_ptr`) under the parser's
  bookkeeping mutex, then builds under the document mutex.
- **Owner change.** `dpdf_table` gained a second owner member, `dpdf_document_info* info` (retained, released in
  the new destructor), beside the page `storage`. No other table code changed: the outline rows are bound with the
  existing `bind_container` and field macros.

## 4. Deviations from the scoping, and refinements

| # | Scoping | Done | Why |
|---|---|---|---|
| D1 | rows in `tests/conformance/slice.tsv` | in a new `tests/conformance/docinfo.tsv`, read by `c_consumer` and `sdk_conformance` after `slice.tsv` | the Python and Rust runners fail on an unknown verb and on `doc` in the page column, and they read `slice.tsv`; a row there would break `test_unit_native_conformance.py` and `cargo test` until 4d.3/4d.4, which the brief keeps out of 4d.1. **Host:** 4d.3/4d.4 either read `docinfo.tsv` too or fold it into `slice.tsv` once all four runners run it |
| D2 | `docinfo.pdf` holds every 4d feature | it holds the 4d.1 features: `/Lang`, XMP, `/MarkInfo` with a one-element structure tree (`marked` needs one, §6 F1), the outline, both named-destination forms (the outline uses them) | no `/Info`, page labels, open action, layout/mode, viewer preferences, attachment, script (4d.2 adds them to the same function); no OBJR/`/Layout` structure (4d.S); no form (L88) |
| D3 | b6 record, unspecified for an unresolved page | `kind` and `arguments` come from the destination array whenever there is one; the page fields (`page`, the point, the page size) need a resolved page, else 0 | the record then carries what is in the file, and 4d.2's named destinations can keep the editor's `kind`/`arguments` for a destination whose page is gone (the legacy editor JSON has `{page: null, kind, arguments}`). The legacy parser JSON is unchanged (it emits a destination only with a page). `NONE 0` = no destination array (an added code); `UNKNOWN 9` = an array with an unknown or missing kind name |
| D4 | §3.4 "`marked` from the structure reader" | done as proposed | see §6 F1 for the cost |
| D5 | §5 verbs | `info` (`language`, `xmp`, `marked`, `unknown_doc`), `info_after_unload`, and `doc` in the page column of `rows`, `text`, `f64`, `i32`, `u8`, `points`, `bad_field` | as proposed. C++ cannot ask for a table kind of the other owner through its typed calls; for those two rows it checks only that the row expects `invalid_argument` (as Rust does for values its enums cannot hold). `info_after_unload` calls `document_info` while a run is running (one worker, one pending result), then reads the columns after the info and table wrappers, the unload, run, parser and source are gone, and checks that `document_info` of the unloaded document is `invalid_argument` |
| D6 | — | an expected `nan` matches a NaN in `expect_near` (C and C++) | `arguments` holds NaN for `null`; before, any NaN failed. Python and Rust need the same in 4d.3/4d.4 |

## 5. What was run (L40)

| Check | Result |
|---|---|
| Before the first change: `cmake --build` both dirs at `7750a71`, then the hash script (`/tmp/step4d1/scripts/annot_hashes.py`: per corpus document, sha256 of `json.dumps(get_annotations()["table_of_contents"], sort_keys=True)` and of the whole `get_annotations()`, through the legacy `DoclingThreadedPdfParser` with the `build-py` `pdf_parsers`, in a scratch package copy) | 466 documents, 0 load failures; 55 with an outline |
| The same hashes after the typed walk (`17ea89a`) and again after the record change (final `outline.h`) | **identical, 466/466** (both columns) |
| `pytest tests/test_unit_structure_tree.py tests/test_unit_pdf_editor_navigation.py` and `tests/test_regression_parse.py -k "outline or table_of_contents"`, with the rebuilt `pdf_parsers` copied in-tree for the run (the original was put back after) | 16 passed; 7 passed (13 deselected); both after `17ea89a` and after the final `outline.h` |
| `c_consumer` and `sdk_conformance` on `slice.tsv` + `docinfo.tsv` | **339 rows, 0 failures** in C; **339 rows + closed, 0 failures** in C++ (281 + 58 rows) |
| Bite on the new rows (a scratch copy of the conformance dir with five expectations changed: `x`, a NaN argument, the integer-index page, the XMP size, the page after unload) | 5 failures in C, 5 in C++, each on its row |
| ctest `/tmp/step3b1/build-native` (every target rebuilt) | **12/12** (incl. `check_exports`: 102 `dpdf_*`, 0 other) |
| ctest `/tmp/step3b1/build-py` (every target rebuilt, `_native` compiles against the new SDK header) | **20/20** |
| `cargo +1.100.1 test --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`), the committed bindings over the new library | 18 passed (conformance over `slice.tsv`), as 4c.4 |
| Legacy oracle for `docinfo.pdf`: legacy `get_annotations()` and the legacy editor's `outline_tree()` on the fixture | every outline title, level, page (editor + 1), kind, point, page size, URL, open state and id in `docinfo.tsv` agrees with them; the editor gives no page for the integer index (B42), as expected |
| `uv run --no-sync pre-commit run --files <changed files>` | passed (ruff reformatted one line of `make_fixtures.py`) |

Not run (brief, L40): the full pytest suite, sanitizers, load loops, the corpus parity of the new surface (4d.3),
Windows, RHEL. The concurrency claim (`document_info` from another thread while a run is consumed) is stated in spec
§1.4 and exercised single-threaded during a run by `info_after_unload`; its TSan case is 4d.2's (b16).

## 6. Findings

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | `marked` comes from the structure reader (scoping §3.4), so every `document_info` call builds the whole structure tree to read one flag: up to about 0.7 s on `PDF32000_2008.pdf` (scoping F5). 4d.S's tables will use the same build; if Q18 ends with no structure tree in `DocumentInfo`, reading `/MarkInfo` alone would be cheaper but a second reader of the flag (and differs without a `/StructTreeRoot`, where legacy has no `marked`) | introduced, by design | for the host with Q18; spec §1.4 names the cost |
| F2 | The legacy `marked` exists only with a `/StructTreeRoot`; `DocumentInfo.marked` is false there, also when `/MarkInfo /Marked` is true | pre-existing semantics, kept | spec §5.1 says so |
| F3 | An outline item whose destination array names a page past the end or outside the page tree: the legacy parser JSON has no destination at all; `DocumentInfo` keeps its `kind` and `arguments` (D3) | new surface only | none |
| F4 | `dpdf_page_table` on a DocumentInfo kind says "unknown table kind 9" | cosmetic | none |

No upstream finding. No bug fixed outside the step (L42).

## 7. Open decisions

None from the user. For the host: D1 (where the DocumentInfo rows live once Python and Rust run them), F1 (with Q18).
B41 and B42 stand as entered (L90); the new surface follows L87 and b5.

## 8. Notes for 4d.2–4d.4

- 4d.2: extend `build_document_info` with the editor reads (version, info, encryption, labels, named/open
  destinations through the same record names, viewer settings, attachments, scripts) and `docinfo_pdf()` with their
  objects; the destination record for named destinations has to come from the editor's resolver (b6) with the
  parser's frame transform, which today lives in `pdf_outline` (private `get_page_frame`).
- 4d.3/4d.4: the runners need `doc` in the page column, the `info` and `info_after_unload` verbs, `docinfo.tsv`, and
  the NaN expectation (D1, D6).
