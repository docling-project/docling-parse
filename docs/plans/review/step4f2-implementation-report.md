# Step 4f.2 implementation report: JSON dictionaries, typed outline and form specs, one destination rule, contents pages and images in C and C++

Inputs: `LEDGER.md` L111 (JSON dictionaries, typed specs), L114 (one destination rule, closes B42), L116 (4f split,
4f.2's scope), L117 (host decisions after 4f.1), L40, L42, L60, L70; `review/step4f-scoping.md` b9–b12, F5, F6;
`docling_pdf/_pdf_document.py` (`_pdf_syntax`, `_pdf_name`, `_PDF_TEXT_KEYS`, `_color`, `_rect`, `_win_ansi`,
`_add_outline_item`, `_outline_target`, `_update_outline_item`, `_add_field` and the five adds,
`_update_form_field`, `_add_table_of_contents`, `_outline_entries`, `_add_image`), `docling_pdf/_pdf_images.py`
(`PAGE_SIZES`, `page_size_of`, `layout`, `_dpi_of`), `docling_pdf/pdf_editor.py` (the public wrappers).
Base: `507ffee` (branch `main`). Commits: `f4804f5`, `5b3d323`, `a1cfb49`, `c4197d0` and the commit of this file.
Range `507ffee..HEAD`.

**Verdict.** All of 4f.2 is in, in C and C++, as four checkpoint commits. Each builds and passes its own tests.

- (0) the C++ `std::string`-password overloads refuse an embedded NUL (L117 (1));
- (a) JSON dictionaries as PDF syntax (`set_viewer_preferences`, `add_annotation` returning the annotation, F5);
- (b) typed outline items and form fields, and L114's destination rule in the engine;
- (c) contents pages and images, laid out natively.

Counts:

- `DPDF_API` functions: 184 → 196 (+2 (a), +8 (b), +2 (c)).
- `editor4f.tsv` rows: 111 → 253 (+23 (a), +12 L114, +39 outline, +26 forms, +22 contents, +20 images).
  `editor.tsv` 342 (one expectation changed by L114). Both runners: C 1003 rows, C++ 1003 rows + closed, up from 861.
- New ctest `pdf_syntax` (29 cases, C and comma locale). ctest 13/13 (native) and 21/21 (Python build).
- Final runs all green (§4). Memory checks: no use of freed memory, no undefined behaviour.
- Every bite failed the rows written for it (§5).

No bug was introduced in library code. Three faults in the C runner were found and fixed in-step (§6). One finding
is a test-design limit, covered by the unit test (§6). No user decision is needed; three host notes are in §7.

---

## 1. Commits and files

| Commit | What |
|---|---|
| `f4804f5` (0) | `Source::from_file`/`from_bytes` with a `std::string` password throw `InvalidArgumentError` on an embedded NUL; C++ `nul_password_case`; spec §4 |
| `5b3d323` (a) | `src/capi/pdf_syntax.h` (the port); `dpdf_editor_set_viewer_preferences`, `dpdf_editor_add_annotation`; C++ `set_viewer_preferences`, `add_annotation`; `docs/api/schemas/pdf-dictionary.v1.schema.json` (`.gitignore` admits `docs/api/schemas/*.json`); `tests/cpp/test_pdf_syntax.cpp` (ctest `pdf_syntax`); runners: JSON tokens, `add_annotation`/`set_viewer_preferences` ops, `annotate` verb; 23 rows; spec §11 |
| `a1cfb49` (b) | `object_json.h` `destination_page(…, integer_index = true)` (L114), `outline_ops.h` import passes `false`; `dpdf_outline_item_t`, `DPDF_OUTLINE_*`, `dpdf_editor_add_outline_item`, `dpdf_editor_update_outline_item`; `dpdf_editor_add_text_field`, `_add_checkbox`, `_add_choice_field`, `_add_radio_group`, `_add_signature_field`; `dpdf_field_changes_t`, `DPDF_FIELD_*`, `dpdf_editor_update_form_field`; C++ `OutlineItem`, `OutlineChanges`, `FieldChanges` and the methods; fixture `destinations.pdf` (`make_fixtures.py`); runner ops, `typed_spec_case`, `c_number`, the 511-byte expected field; 77 rows; spec §8.7, §8.9, §11, §12 |
| `c4197d0` (c) | `dpdf_editor_add_table_of_contents`, `dpdf_picture_t`, `dpdf_editor_add_images`; C++ `PageSize`, `Picture`, `add_table_of_contents`, `add_images`; runner ops, `digest` verb; 42 rows; spec §11 |
| (last) | this report, and the §12 line for a view's `images` (L117 (4): 4f.6) |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/capi/pdf_syntax.h` (new),
`src/edit/object_json.h`, `src/edit/outline_ops.h`, `CMakeLists.txt`, `.gitignore`,
`docs/api/schemas/pdf-dictionary.v1.schema.json` (new), `docs/api/spec.md`, `tests/c/c_consumer.c`,
`tests/cpp/test_sdk_conformance.cpp`, `tests/cpp/test_pdf_syntax.cpp` (new), `tests/conformance/editor4f.tsv`,
`tests/conformance/editor.tsv`, `tests/conformance/docinfo.tsv` (a comment), `tests/conformance/make_fixtures.py`,
`tests/conformance/destinations.pdf` (new). 18 files, +2211/−28 before this report.

Nothing on the do-not-touch list was touched: `release_native_memory_every_n_pages`, `native_memory.h`,
`do_thread_safe`, the renderer, the parser/renderer split, `pdf_outline_ops::read` (its code; its result changes
through the shared resolver, as L114 asks), the legacy Python modules. Nothing was deleted. The engine changes are the
resolver (L114) and nothing else; (a)'s converter leaves the engine unchanged (L116 (2)).

## 2. What was built

### (0) NUL in a C++ text password (L117 (1))

The two `std::string`-password `Source` overloads now refuse a password with an embedded NUL, as the `Password`
overloads and b3 do. Before, the password was cut at the NUL (`c_str()`). One C++ case checks `from_file` and
`from_bytes` on `encrypted.pdf`.

### (a) JSON dictionaries (L111, b9, b10)

- `pdf_syntax.h` ports `_pdf_syntax`, `_pdf_name` and `_PDF_TEXT_KEYS` rule for rule, on the value `json.loads`
  gives. Numbers are written with `std::to_chars` (no locale); an integer past 64 bits keeps its digits (Python's
  `int`); a repeated key keeps its first place and its last value (Python's `dict`).
- nlohmann's SAX interface only (no `detail::` class), so system nlohmann 3.11 and the vendored 3.12 both build.
- Differences from Python, all refusals: the top level must be a JSON object (Python's `dict()` also takes a list of
  pairs), and nesting past 499 containers (qpdf's parser limit) is refused before the engine.
- `add_annotation` returns the created annotation (F5) in the shape of a view's `annotations`.
- The schema has a versioned `$id`; the converter is its validator (no validator library, b10).
- `test_pdf_syntax.cpp` pins 29 outputs against today's Python, in the C locale and a comma-decimal one.

### (b) Typed outline items and form fields (L111); one destination rule (L114)

- **Outline.** `dpdf_outline_item_t` carries every member and a `fields` bit set (`DPDF_OUTLINE_*`). For an update a
  set bit is "given" and a NULL pointer or page 0 is Python's `None`, which makes the three states of
  `_update_outline_item` (not given, `None`, a value). For an add, members not given take Python's defaults. The JSON
  spec is built as `_outline_target` builds it: a page and a URL are refused; a position needs a page; on update any
  of `left`/`top`/`zoom` given (even `None`) needs a page or URL given; `color` is three numbers in 0..1. C++:
  `OutlineItem` (Python's defaults) and `OutlineChanges` (`std::optional<std::optional<T>>`).
- **Forms.** The five adds take Python's arguments and defaults and build `_add_field`'s spec. `update_form_field`
  takes `dpdf_field_changes_t` with `DPDF_FIELD_*` bits; C++ `FieldChanges` (tooltip tri-state).
- **L114.** `pdf_object_json::destination_page` reads a bare integer in the page slot as a 0-based index into the
  document's pages; past the end or negative is no page. This is the parser's `DocumentInfo` rule (b5). It now applies
  to the editor's outline tree, named and open destinations, link annotations (views and `add_annotation`'s result)
  and the contents pages (c). The outline import on `append` keeps the old reading (its map holds only the copied
  pages; see §7).
- `destinations.pdf` (3 pages) has integer destinations in each place: an open action, three outline items (one
  negative), two named destinations (one past the end), and three links (one past the end).

### (c) Contents pages and images (b11, b12)

- **Contents.** `dpdf_editor_add_table_of_contents` ports `_add_table_of_contents` line for line:
  - `page_list_state` first, the outline from `outline_tree()`, the `max_depth` filter;
  - no entries returns no pages before the size and page size are checked (F6);
  - then the size, the page size (given, else the media box of the page it precedes, else A4);
  - margins, line and title heights, lines per page with Python's float floor division (`1 // 0.1` is 9, not 10);
  - `_win_ansi` (the 27 cp1252 code points above U+00FF, and U+0080–U+009F as `?`);
  - code-point truncation with `…`;
  - one generation-checked `insert_contents_pages` call.

  Views of the new pages are returned.
- **Images.** `dpdf_picture_t` is Python's `Picture`. `dpdf_editor_add_images` ports `page_size_of`,
  `PAGE_SIZES` and `layout` (margin, dpi, quarter turns, centring), with `_dpi_of`'s rule for a picture's own
  resolution. All pictures go into one `insert_image_pages` call, so a refused picture adds no page. There is no
  decoding and no JPX; Python keeps Pillow until 4f.6.
- C uses `before_page_no` 0 as "after the last page", as the other C insertions do. C++ follows Python's defaults
  (contents before page 1, images after the last page).

## 3. Rows

| Group | Rows | What they check |
|---|---|---|
| (a) | 23 | viewer preferences read back by `info()`; `annotate` (the returned annotation); views; refusals, each `unchanged` |
| L114 | 12 | `destinations.pdf`: outline, named, open (parser rule) and the editor's link pages; an integer past the end has no page; `editor.tsv`'s `[0 /Fit]` link now has page 1 |
| outline | 39 | add (ids, item dictionaries via `get_object`, `/XYZ`, URL, `/C`, `/F`, closed, parent); update (title, page, URL, `None` targets, position, color `None`, open); refusals, each `unchanged` |
| forms | 26 | each add's `get_fields` entry; updates (rename, rect, flags, tooltip set and removed, options); refusals from the C layer and the form |
| contents | 22 | digests for the default, every option, several pages, truncation (also indented), an empty document (A4), the L114 targets; F6 (no outline: no pages for a bad size or page size); refusals |
| images | 20 | digests for natural size, own and given dpi, fit with margin, quarter turns, CMYK with inversion and alpha, two pictures, JPEG pass-through; no pictures; refusals, including a bad second picture (nothing added) |

The expectations came from today's Python on the same files, with the rebuilt in-tree library. Outline and form
values come from `PdfEditor.get_object`, `outline` and `_get_fields`. Statuses: `ValueError` and `IndexError` map to
`invalid_argument`, `PdfEditError` to `invalid_edit`, and `is_modified` was compared too (a refused form add leaves it
true, B43, as Python).

For (c), each `digest` row is the page count plus an FNV-1a 64 hash of `to_bytes` with the trailer's `/ID` array left
out (it is random per write). The hash equals the one today's `PdfEditor.add_table_of_contents` / `add_image` gives
for the same arguments and `Picture` values. Every line, position, label, link and image placement is therefore
byte-identical to Python's.

`c_consumer.c` `typed_spec_case` checks what the C++ types cannot express:

- no `DPDF_OUTLINE_TITLE`;
- a NULL item;
- unknown `DPDF_OUTLINE_*` and `DPDF_FIELD_*` bits.

Each is `INVALID_ARGUMENT`, and the document stays unchanged.

Runner changes:

- JSON tokens and the `annotate` verb (a).
- Ops for (b) and (c): `-` is not given, `none` is `None`, lists are `/`-separated, and a picture token is
  `w/h/colorspace/fill/jpeg/invert/alpha/dpix/dpiy/rotate`.
- The `digest` verb.
- C: `c_number` parses decimals without the locale.
- C: the unsplit expected field grows to 511 bytes, and a longer one is now a fixture error instead of a silent cut.
  `MAX_ROWS` is now 1280.

## 4. Commands and results

| Command | Result |
|---|---|
| per checkpoint: `cmake --build /tmp/step3b1/build-native --target docling_pdf c_consumer sdk_conformance`, both runners | (0) 861 rows and the new C++ case; (a) 884; (b) 961; (c) 1003 rows; 0 failures each |
| per checkpoint: `ctest` in `build-native` | 13/13 each time |
| `uv run pre-commit run` (staged), per commit | passed |
| Python probes (`/tmp/step4f2/py/{outline,forms,toc,images}_probe.py`, `uv run python`, rebuilt in-tree modules) | the expectations of §3 |
| final: `ctest` in `/tmp/step3b1/build-native` | **13/13** |
| final: `cmake --build /tmp/step3b1/build-py && ctest` | **21/21** |
| final: `c_consumer tests/conformance docling_pdf/pdf_resources` | **1003 rows, 0 failures** |
| final: `LC_ALL=de_DE.UTF-8 c_consumer … locale` | **1003 rows, 0 failures (comma-decimal locale)** |
| final: `sdk_conformance tests/conformance docling_pdf/pdf_resources` | **1003 rows + closed, 0 failures** |
| final: memory checks, once: `/tmp/step4f2/san/build.sh` (4e.1's script with utf8proc added), address + undefined behaviour, `detect_container_overflow=0` as in 4a.2 D10 (the known false positive in the uninstrumented bundled qpdf, `qpdf::impl::Writer::enqueue`, seen again), then C runner (C and comma locale), C++ runner, `run_lifecycle`, and `test_pdf_syntax.cpp` built with the same flags | C 1003/1003 twice, C++ 1003/1003 + closed, lifecycle 20 iterations 0 failures, pdf_syntax 29/29: **no use of freed memory, no undefined behaviour** |
| final: `cargo test` in `rust/` (toolchain 1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES`) | all `test result: ok` (0+1+1+6+2+13+0) |
| final: `uv run pytest tests/test_unit_native_*.py` | **786 passed** |
| `uv run pytest tests/test_unit_pdf_editor*.py` (L114 changes the legacy editor's reads) | 150 passed |
| final: `uv run pre-commit run --all-files` | exit 0 |

pytest ran against the fresh `build-py` modules (`_native`, `pdf_parsers`, `libdocling_pdf.dylib`), copied into
`docling_pdf/` as in 4f.1. They are gitignored, and the old ones are in `/tmp/step4f2/intree-backup/`.

Not run, as the brief says: no data-race run, no corpus run, no load loop, the full pytest suite, the RHEL replay.

## 5. Bites

Each bite was one deliberate change to library code, then a rebuild and the C runner (and the unit test for (a)).
Every bite was restored, and `cmp` against a backup confirmed it.

| Bite | Failed |
|---|---|
| (0) the NUL check off | 2 (the C++ case: `from_file`, `from_bytes`) |
| (a) `snprintf("%f")` instead of `to_chars` | 2 unit cases under de_DE |
| (a) text keys ignored | 4 unit cases, 0 rows (see U4) |
| (a) the created annotation not read | 4 `annotate` rows |
| L114 the integer branch off | 3 (`editor.tsv`'s link, two `destinations.pdf` link rows) |
| (b) a position without a page accepted | 9 failure lines (the add and update rows for that rule: status, `is_modified`, `unchanged` each) |
| (b) `read_only` not passed to a new field | 1 (the text field's `get_fields` row; it checks the whole entry since U1) |
| (b) unknown bits accepted | `typed_spec_case`, 3 failures |
| (c) truncation at `room` instead of `room - 1` | 2 (the two truncation digests) |
| (c) quarter turn not swapped | 2 (the two rotated image digests) |
| (c) the size checked before the emptiness check (F6 broken) | 1 (the no-outline row) |

## 6. Findings

Introduced and fixed in-step (in tests; no library code):

- **U1.** `c_consumer.c` cut the expected field at 127 bytes without a word, so a row checked only a prefix. The new
  `get_fields` rows are longer, and before the fix they passed on a prefix. The field now holds 511 bytes, and a longer
  one fails the fixture read. No existing row was longer than 127 bytes, so no older row had been weakened.
- **U2.** The C runner parsed list numbers (`1.5/0/0`) with `strtod` while the rows ran, under the comma locale; one
  outline row passed in C and failed under the locale. It now uses `c_number`, as the rule "numbers parsed before any
  `setlocale`" asks.
- **U3.** The C runner took a `0/10` page size for "not given" (a zero test on the first number); it now keeps a flag.
- **U4 (a test-design limit, not a fault).** A row cannot tell a PDF name from a string with the same text (the JSON
  readers show both as `"/Note"`), so the text-key bite failed no row. The unit test covers it byte for byte.

Pre-existing, not fixed (L42), proposed for the backlog:

- **B49 (proposed).** After an outline edit with `is_open` false, `get_object`/`root_object` show the engine's staging
  key `"/%is_open%": false` in the item until the document is written. Today's Python `PdfEditor.get_object` shows the
  same. It is harmless to the written file, but it leaks an internal key into a read.
- **B50 (proposed).** A refused `dpdf_editor_add_*` form field leaves `is_modified` true: the page edit takes the
  copy before the form refuses. This is an instance of B43, and Python does the same; the rows pin it. Fold it into
  B43 rather than a new entry if the host prefers.

By design (documented in the spec):

- **Typed inputs.** The C/C++ outline color is three numbers only; Python's `"#rrggbb"` form is not in the typed
  API. The private `before` of `_add_outline_item` is not exposed (the public Python has none).
- **Radio states.** A repeated state in `add_radio_group` is `INVALID_ARGUMENT`, because a Python `dict` cannot hold
  one.
- **Zero-sized pictures.** A zero-sized picture is refused by the engine (`INVALID_EDIT`), where Python's layout
  raises `ZeroDivisionError`. A picture's own unusable dpi counts as none (`_dpi_of`). Python's decoder produces
  neither case.
- **C `before_page_no` 0** means "after the last page" for the contents pages too, as for every C insertion.

Upstream: none.

## 7. Notes for the host

- **L114 and `append`'s outline import.** The import still drops an imported bookmark whose destination is a bare
  integer, as before. Its page map holds only the copied pages, and L114 names outline, named, open, links and the
  contents pages, not the import. If the host wants the rule there too, it is a small change: map the integer through
  the source document's page list. It would get a row with `destinations.pdf` as the appended source.
- **L114 changes the legacy Python editor now.** The engine is shared, so today's `PdfEditor.outline`,
  `named_destinations`, `open_destination`, link `page` and `add_table_of_contents` give a page for an integer
  destination. L114 tolerates this ("behaviour changes could be tolerated"). `tests/test_regression_native_parity.py`
  counts "integer page, no editor page (B42, counted)"; that branch no longer fires, so the count reads 0 (corpus: 0
  of 2,602 outline items). That leftover counter is 4f.6's to remove (L60: not deleted here). B42 can be closed in
  the ledger.
- **The pypdf compat part of L114** (report the page 0-based, drop pypdf's object-number reading) is compat work:
  4f.7.

## 8. Items for later sub-steps (checked against L116, L117)

- **4f.4** (Python `_native` bindings, L116):
  - bindings for the 12 new functions;
  - the Python runner must read `editor4f.tsv`, with the JSON tokens, the `annotate` and `digest` verbs and the ops
    of (b) and (c);
  - Python keeps passing dicts to the converter, via `json.dumps` (spec §11).
  - The `digest` rows let the Python runner prove its native contents pages and images equal today's.
- **4f.5** (Rust): the same functions and runner support; Rust has no JSON-token or `digest` verb yet.
- **4f.6** (L115, L117 (4)):
  - Python's `_pdf_syntax`, `_add_table_of_contents`, `_win_ansi` and `_pdf_images.layout` can go once Python runs
    on the native code; Pillow decoding stays and feeds `dpdf_picture_t`;
  - a view's `images` (L117 (4));
  - the B42 counter in the parity test (§7).
- **4f.3:** writing to a path (L112).
- **4f.7:** the pypdf compat part of L114.
