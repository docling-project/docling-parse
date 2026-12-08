# Audit 2 — core engine delta, dead code, test integrity, discoveries

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - §2.1 `do_sanitization`: a line-cell cache switch, not a debug switch; output is identical either way ([6b §4](audit-6b-content-model.md#4-do_sanitization-and-orig)).
> - §2.1 B59 row: the dead chain also includes `load_annots`/`json_annots` and three `annots.h` extractors ([6b §2.1](audit-6b-content-model.md#21-why-docling_editorannotations-is-dead-b59)).
> - §2.1 and §4.2 (1) on `release_native_memory_every_n_pages` (B57): the owner made it a public option (L184 (3)). The Linux measurement now sets its default.
> - §4.1 and §4.2 on `max_num_*`: no decoder has read them since upstream #208 ([6b §1](audit-6b-content-model.md#1-the-fake-max_num_-caps)). L74 D1 is still open as D17.
>
> **Note (2026-12-08, L196).** Audit-6e adds:
> - §2.1 `page_storage::get` row: "pybind11 `get`" is wrong. That `get` returned the page object and timings; `page_storage::get` had no Python caller ([6e §3](audit-6e-d4-dead-paths-explained.md#3-nothing-in-the-product-reaches-it-what-7280-consumers-had-and-what-head-gives-them)).
> - §2 "unreached" describes the old code, not the capability. Page ranges and lists per run, render during the parse and loading are in the request API in all four languages ([6e §3](audit-6e-d4-dead-paths-explained.md#3-nothing-in-the-product-reaches-it-what-7280-consumers-had-and-what-head-gives-them)).

Auditor: independent read-only audit (2026-12-08), HEAD `80969cf`, baseline `2c1d106` (docling-parse v7.28.0).
Scope: `src/parse/`, `src/render/`, `src/edit/`, `src/engine/` (ex `src/pybind/`), `src/resources.h`,
`src/parse.h`, `src/render.h`; `tests/` and reference data; ledger backlog B1–B59.
Method: `git diff -M 2c1d106 HEAD`, `git log`, `git show`, grep. No builds, no test runs (another agent was
benchmarking). Scratch files in `/tmp/audit-core/`. Ledger and step reports were treated as claims and
checked against code and git.

Classification used: **origin** = introduced by the port / pre-existing (in docling-parse at `2c1d106`) /
upstream (qpdf etc.); **severity** = affects client output / affects robustness / cosmetic.
Core categories: (a) needed for the port goal, (b) planned legacy deletion, (c) behaviour change or bug
fix, (d) feature added/removed, (e) drift.

## Verdict in brief

- **The core engine was not bent.** 27 change groups (41 commits, +2,348/−4,532): 19 needed for the port
  goal, 7 planned deletions, 1 user-approved behaviour change (integer destination pages, L114), 1
  user-approved addition (`/UserUnit`), 0 drift. Parsing algorithms, the content interpreter and the
  renderer are untouched apart from renames, locale-safe number reads and qpdf-compat removal.
- **The memory goal holds in the core:** three full per-page copies (`char_cells`, `shapes`, `images`) and
  the shape segment tracks are gone, and the decoder, its QPDF and buffer are freed before a page is
  published; C ABI and Python numeric columns read the stored rows without copying. Left on the table
  (pre-existing): render instructions are kept on non-renderable pages that can never read them.
- **Kept legacy:** a second, test-and-benchmark-only engine API survives (`load_document(path)`, load-time
  page selection, `scheduled_run`, the whole `docling_threaded_renderer`, the inert allocator trim,
  `populate_json_objects`) plus 7 orphaned editor methods — about 650 lines. The plan's own §12.3 said
  the parser/renderer split goes in 4a. Only `annotations()` (B59) is recorded.
- **Tests and references:** no reference file was regenerated, edited or skipped; the HF pin is
  unchanged; my own field-by-field check of 65 pages (227k cells) found the conversion lossless; no
  tolerance was loosened and no `xfail` added. Two coverage claims are weaker than stated
  (`shape_lines` clip/curve semantics; MinGW worker-exit guard).
- **Fix soon:** B57 (Docling's default trim of 128 has no route), B31 (confirmed: `/Rotate -90` reports
  a crop box that does not contain the page's cells), B1 (outline memory blow-up, Docling reads every
  outline), B35, B36, B34.

---

## 1. Core engine delta

`git diff -M --stat 2c1d106 HEAD -- <core paths>`: 63 files, +2,348 / −4,532, 41 commits
(`/tmp/audit-core/core-commits.txt`, per-commit stats in `/tmp/audit-core/per-commit-stat.txt`).

### 1.1 Per-change table

| # | Change | Commit(s) | Ledger | Cat. | Client-visible? | Verdict |
|---|---|---|---|---|---|---|
| 1 | `src/parse/parser.h` (−428, `plib::parser`), `bitmap_exporter.h` (−203), `render/naive_renderer.h` (−125), CLI apps | `3420349` | plan §12.1, U3 | b | no (CLI apps gone) | justified |
| 2 | `qpdf_compat.h` (−45) and `to_shared_ptr()` call sites in 6 files | `044b0a4` | plan §12.1, L11/L12 | b | no | justified; qpdf 10 support dropped (RHEL 9 CI deleted) |
| 3 | `cells.h` legacy `sanitize_bbox` (−43), `cmap.h` `populate_range_mapping_legacy` (−130) | `033f9c7`, `6b333a4` | plan §12.1 A2/A3 | b | no; both had no caller at `2c1d106` (`git grep` shows only `pdf_timings` key strings) | justified |
| 4 | `document.h` (−213): random-access decoder cache `decode_page`/`decode_document`/`page_decoders`/`get_page_decoder`/`unload_page(s)`/`update_timings`, `get_meta_xml`/`get_table_of_contents`/`annots_field` | `a4c815f` | plan §12.2, U3 | b | no | justified (non-threaded facade). Leaves orphans, see §2 |
| 5 | `src/pybind/*` moved to `src/engine/` (rename, include guards) | `29cc304` | L23 | a | no | justified |
| 6 | Threaded loaders take a byte span; GIL release moved out of core | `e2059f3`, `5ca8be5` | L23 | a | no | justified |
| 7 | Asset lookup without Python: `resources.h` (+128), `utf8_path.h::getenv_path` (moved from `blend2d_font_resolver.h`), `ROOT_PATH` fallback deleted | `0c6d11c` | L24 (user) | a | asset folder resolution changed (env `DOCLING_PDF_RESOURCES`, then beside the loaded library) | justified |
| 8 | Env/CMake renames `DOCLING_PARSE_*` → `DOCLING_PDF_*` (incl. `DOCLING_PARSE_{FALLBACK,ARABIC_FALLBACK,CJK_FALLBACK}_FONT`) with **no fallback to the old names** | `83007d6` | U5 | a (rename) | yes: a user who set `DOCLING_PARSE_CJK_FALLBACK_FONT` silently loses the CJK fallback font | justified by U5, but a migration note is needed (cosmetic/robustness) |
| 9 | Worker containment: catch-all at worker entry, terminal fatal state, `fail_run`, test seams `on_*` | `0a344b3`, `a6e7f9d`, `f887d4a`, `776dbfb`, `79d6a4d` | L30 (user), L31, L32, L29 | a (D-R7) | robustness only (a worker failure outside a page no longer reaches `std::terminate`) | justified |
| 10 | Locale safety: `numeric.h` (+156, `strtod_l` in C locale, per-thread `c_numeric_locale_scope`), raw `getNumericValue()` replaced in ~12 files, guard in workers and editor | `67969df`, `82a71ae`, `235d4ad`, `8120a09`, `e8b3ae2` | L33, L35, L36 (plan §13.3) | a | Only under a comma-decimal `LC_NUMERIC` (then fixes corruption). Under the C locale: same values, except tokens with `x/X/n/N` inside the converted prefix (hex/inf/nan) now throw where glibc `atof` returned a value; libc++/libstdc++ disagreed before (L35). No PDF number syntax hits this | justified; tiny theoretical behaviour change, pre-existing platform disagreement |
| 11 | qpdf 11.8 (RHEL 10 system build): `outline_helper.h` (+75, cut `/Next` cycles that make qpdf 11 grow to 15 GB), named-destination `<< /D [...] >>` unwrap in `outline.h`/`object_json.h`, `form_ops.h` appearance bake (`#if QPDF_MAJOR_VERSION < 12`) | `b01ed60`, `cd4b0a0`, `43931be` | L37, L38 | a (packaging, plan §13.4) + c (upstream qpdf 11 hang) | no on the bundled qpdf 12 (the unwrap is a no-op there, guard-free but harmless; the cycle cut is `#if`-guarded) | justified; note `044b0a4` deleted the qpdf v11 CMake one step earlier and 2e re-added qpdf 11 support — churn, not harm |
| 12 | Font-table initialisation mutex + `is_initialised()` in `page_font.h` (+25) | `7d739f2` | L29, L51 (3b) | a | no | justified: with the C ABI, engines can be built concurrently without the GIL |
| 13 | Page finalization: `page_storage.h` (+617 new), `page.h` (−634): the decoder moves its content into a `page_storage` and is destroyed in the worker. Queries `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`, `to_page_frame(_point)`, `get_marked_content` moved **verbatim** (checked: `diff -w` of the moved block, only `save_pdf_page` and `get()` differ). Dropped copies: `char_cells` (full copy of `page_cells`), `shapes`/`images` (full copies kept only for the debug `get()` "sanitized" section), per-shape segment track after the shape instruction is built (`clear_segments()`, `shape.h:833`). Item containers lose empty destructors so moves stay moves (static_assert) | `b252cb4` | plan §8, O5 (a) | a | No for the typed outputs (each dropped container was an identical copy; `char_cells` == `page_cells` at publish time, nothing mutates `page_cells` after `decode_page`). The debug JSON `get()` lost `"annotations"` and `"sanitized"` (no client) | justified — this is the stated memory goal |
| 14 | `save_pdf_page()` and `create_*_cells` Python bindings dropped | `b252cb4` | O5 | b | no caller at `2c1d106` | justified |
| 15 | Typed run contract `start_run/next/cancel_run/end_run`, results name their request, `run_is_terminal`; 1-based page in error messages | `52e0fe3`, `fc772ca` | L60, 4a scoping, U8 | a | error text: "Error decoding/rendering page N" is now 1-based (U8) | justified |
| 16 | Shared-buffer load (`load_document_from_buffer`, no copy), optional log level | `7d739f2` | 3b | a | no | justified |
| 17 | `page_shape.h`: seven scalar getters return `const T&` (strided C ABI columns over stored shapes) | `641c10f` | L71 b4 | a | no | justified |
| 18 | `page_dimension.h`: const getters, `get_bbox()`, **new `/UserUnit` read** | `641c10f` | L69 A4 (user) | d (approved) | new field only | justified, user-approved |
| 19 | Text layout algorithm moved from `docling_editor.h` into `src/edit/text_layout.h` (parser + editor share it) | `8a6576c` | L71 b7 | a | no (same code; `pdf_text_layout::render` unchanged) | justified |
| 20 | Eager render in the parser worker; `eager_image` on results; per-request config | `6ec96bb` | 4c (L79–L81) | a | no | justified |
| 21 | Outline: `pdf_outline` builds typed `pdf_outline_item`s (+ reads `/URI`, `/Count`, `/%is_open%`, object id), `get()` formats them; destination record keeps kind/arguments without a page; `read_destination` public for named/open destinations | `17ea89a`, `403429c`, `7fc98b5` | 4d.1, 4d.2 | a (one `DocumentInfo` reader, plan §12.3 last row) | `get()` JSON: same keys; children grouped by level in a depth-first pass instead of recursion — equivalent for qpdf's capped tree. Not re-verified by a run (no builds allowed) | justified |
| 22 | Editor: integer destination page = 0-based index (outline/named/open/links/TOC, and append's outline import) | `383a9c2`, `2421bef` | L114 (user: "behaviour changes could be tolerated"), L118, B42 | c (pre-existing bug, user-approved) | yes, editor reads of `[3 /XYZ ...]`-style destinations; 0 of 2,602 corpus outline items | allowed (user decision) |
| 23 | Editor C ABI additions: `decode_finalized_page`, `read_current_document`, `write_source` (+50) | `e1363f3`, `a5ee519` | 4e, 4f | a | no | justified |
| 24 | `render_instructions_export.h` (+343): the two pybind11 visitors (render instructions, bitmap metadata/data) moved to `nlohmann::ordered_json` in the core, behind one private C entry `dpdf_private_page_render_export` | `aa47fdb`, `78f0841` | L158 (user, "accepted bend of L7") | a (keeps the reference families after pybind11 goes) | private, test/inspection only | justified; ships in the library as test infrastructure |
| 25 | `config.h` (−37): `do_thread_safe` and 5 deprecated contraction fields (`enforce_same_font`, `horizontal_cell_tolerance`, 3 merge factors) — verified unread by any engine code at `2c1d106` (`git grep`: only the deprecated `sanitize_bbox` parameters, `(void)`-ed) | `81049d4` | plan §12.3, L62 (g), L170 (user) | b | no | justified |
| 26 | pybind11 module, `edit_bindings.h` (−1,034), `pybind11_json.h`, `pdf_reader.h`, `pdf_writer.h`, `docling_resources.h` | `c27c51a`, `0c6d11c` | plan §12.3, U4 | b | Python API replaced | justified |
| 27 | `stream.h`, `page_pattern.h`, `page_shading.h`, `pdf_function.h`, `base_font.h`, `page_grph.h`, `form_ops.h`, `page_ops.h`, `object_json.h` small edits | various | L33 (locale), U5 (renames) | a | no | justified |

Counts (27 rows): **(a) 19, (b) 7, (c) 1 stand-alone (row 22, plus the qpdf-11 part of row 11), (d) 1 (row
18, user-approved), (e) 0.** I found **no core change that is pure drift** (a refactor not needed by the
goal). The two places closest to drift are row 21 (outline walk rewritten to feed `DocumentInfo`; needed, but
rewritten rather than wrapped) and row 11's qpdf-11 work (a packaging goal the plan added, L11/L12).

No change to the text-cell algorithms (`page_item_sanitators/cells.h` only lost the dead overload),
the content-stream interpreter (`pdf_states/*` only the `clear_segments()` line), the renderer
(`src/render/` only the env-var rename and the `getenv_path` move) or font decoding (`page_font.h`: mutex,
locale, compat removal) was found. The ledger claim "core edits only where the API needs them" (L70, L73)
holds for what I checked.

### 1.2 Did page storage remove copies? (decoder → `Page` → C ABI column)

Per page, parser path (`src/engine/docling_threaded_parser.h:76-104`, `page.h:384-411`, `:1423-1535`,
`:1539-1573`):

| Container | `2c1d106` (alive while the Python page lived) | `HEAD` |
|---|---|---|
| `page_cells` (chars) | 1 + **`char_cells` full copy** (`page.h@2c1d106:992`) | 1 (`get_char_cells()` returns `page_cells` or an empty item, `page_storage.h:43`) |
| sanitized line cells `cells` | copy of `page_cells` → `create_line_cells` (`:2041-2064`) | same, but freed with the decoder before publish |
| `line_cells` | copy of `cells` (`:2136`) | same copy (`page.h:1515`), then **moved** into storage |
| `word_cells` | copy of `page_cells` → `create_word_cells` | same, then moved |
| `page_shapes` | 1 + **`shapes` full copy** + per-shape segment arrays | 1, segments freed (`shape.h:833-835`) |
| `page_images` | 1 + **`images` full copy** | 1 |
| widgets, hyperlinks, dimension, instructions, timings | 1 each | 1 each, moved |
| QPDF one-page document, its buffer, resources, fonts | alive until Python dropped the decoder | destroyed in the worker before publish (`docling_threaded_parser.h:102-103`) |

C ABI (`src/capi/docling_pdf.cpp:270-370, 619-750, 2190-2240`): a table co-owns the `page_storage`
(`shared_ptr`); numeric columns are strided pointers into the stored items (no copy); span columns build
one `{ptr,len}` per row on first read (16 B/row, no string copy); shape bounds are computed once into
4×n doubles. Python (`src/python/native.cpp:348-391`): numeric columns are zero-copy read-only memoryviews
owned by a capsule; text becomes one Python `str` per row on read (unavoidable). So: **three retained
duplicate containers per page are gone, and the decode-time state is freed before publish.** Remaining
avoidable work (pre-existing, not introduced): `line_cells = cells` (`page.h:1515`) is a copy where a move
would do (transient, freed with the decoder), and **non-renderable pages still keep their render
instructions** (`finalize()` moves `instructions` unconditionally, `page.h:1561`; a non-renderable page
refuses every read of them with `MISSING_CONTENT`, `docling_pdf.cpp:559, 2020`). That is retained memory
with no reader on Docling's default (parse-only) path; it was the same at `2c1d106`. Not measured here.

## 2. Dead code and kept legacy paths in the engine

Method: list every C++ method the deleted pybind11 sources bound at `2c1d106` (`app/pybind_parse.cpp`,
`src/pybind/*.h`; 251 names, `/tmp/audit-core/bound_methods.txt`), then grep each against `src/capi`,
`src/python`, `include`, `rust/src`, `app`, `tests/cpp`. Then the same for every public method of
`docling_editor` (98 names) and `docling_threaded_base`, every `decode_config` field and every
`pdf_timings::KEY_*`. "No caller" below means: `grep -rnw <name> src include app tests rust/src docling_pdf
scripts` finds only the declaration and definition.

### 2.1 Orphaned by the port's own deletions (introduced by the port; cosmetic, but they are the "kept legacy" the user asked about)

| Item | Where | Bound/used at `2c1d106` by | Callers now (grep) | Ledger |
|---|---|---|---|---|
| `docling_editor::open_file`, `open_source`, `document_settings`, `extract_text`, `render_page`, `page_images`, `take_import_source` | `src/engine/docling_editor.h:81,85,144,114,119,137,165` (defs `:915,942,1773,1090,1117,1192,1276`) | `edit_bindings.h` (1–3 refs each, `/tmp/audit-core/pb_edit_bindings.h`) | **none**: each name occurs only at its declaration and definition (the C ABI calls `open_buffer`, `read_current_document`, `pdf_catalog_ops::read_settings` directly, `docling_pdf.cpp:902`, and the shared `pdf_text_layout`) | not recorded (only `annotations()` is, B59) |
| `docling_editor::annotations()` + `pdf_decoder<DOCUMENT>::get_annotations()` | `docling_editor.h:139,1231`; `document.h:58` | `edit_bindings.h`, `pybind_parse.cpp` | `get_annotations`: only `annotations()` and `tests/cpp/test_structure_concurrency.cpp:33` | **B59, user chose to leave it (L182)** |
| `docling_threaded_base::load_document(key, filename, …)` | `docling_threaded_base.h:111,342-415` | pybind11 `load` by path | **none** (C ABI: `load_document_from_buffer`, `docling_pdf.cpp:1366`) | no |
| `docling_threaded_base::get_document_decoder` | `docling_threaded_base.h:143` | `pybind_parse.cpp` (7 refs) | **none** | no |
| Load-time page selection: `page_numbers`/`page_range` parameters, `normalise_page_selection` (`:630-705`), `key2scheduled_pages`, `scheduled_run()`, `scheduled_number_of_pages()`, `load_document_from_bytesio` | `docling_threaded_base.h` | pybind11 `load(..., page_numbers, page_range)`, `has_tasks` | only `tests/cpp/*` and `app/run_scaling.cpp:801-807`. In the product every `dpdf_parser_load` still builds and stores a full `vector<int>` of page indices that nothing reads (C ABI runs pass their own requests, `docling_pdf.cpp:1749`) | 4a.1 report: "the legacy load-time selection stays" |
| `docling_threaded_renderer` (whole engine, 204 lines) and the parser/renderer split | `src/engine/docling_threaded_renderer.h` | pybind11 `_threaded_pdf_renderer` | only `app/run_scaling.cpp`, 4 C++ tests | **Plan §12.3 (rev 3, user-approved L13) lists "the `_threaded_pdf_parser`/`_threaded_pdf_renderer` split … goes in 4a"; 5b scoping §4 kept it because `run_scaling` uses it.** Not deleted; no user decision found |
| `release_native_memory_every_n_pages`, `maybe_release_native_memory`, `native_memory.h` | `config.h`, `docling_threaded_base.h`, `src/engine/native_memory.h` | pybind11 `DecodePageConfig` | set only by `app/run_scaling.cpp:296` and `tests/cpp/probe_retained_memory.cpp`; the C ABI never sets it, so it is always 0 (off) for every library user | **user kept it knowingly (L170, told it is inert), B57**. Same plan row as above said it goes in 4a |
| `decode_config::populate_json_objects` → `page.h` `json_page`/`json_annots` (`:160-162, 299-314`) | `config.h:36` | set only by the CLI apps `app/parse.cpp:198`, `app/render.cpp:517` (deleted in `3420349`) | **no setter anywhere**; and `page_storage::get()` no longer emits `"annotations"`, so even if set the result is discarded | 5b scoping §4 calls it "used in `page.h`" — it is read there, never set |
| `page_storage::get(config)` debug JSON, `get_marked_content()` (+ `has_marked_content`) | `page_storage.h:79,49-64,593-613` | pybind11 `get`, `get_marked_content` | only `tests/cpp/test_page_finalization.cpp:201-217`, `tests/cpp/test_locale.cpp:139`. Marked content reaches clients through the `mcid`/`artifact_*` cell columns (`docling_pdf.cpp:646-648`) | no |
| `pdf_decoder<DOCUMENT>::get_document_timings()`, document `get_timings()` | `document.h:60,77,250` | pybind11 (3 bindings, removed `033f9c7`) | only `tests/cpp/test_structure_concurrency.cpp:34` (an OFF-by-default harness, `CMakeLists.txt:213`) | `033f9c7` message: "stays for the test" |
| `pdf_timings::get_decode_page_keys()`; `KEY_DECODE_DOCUMENT` (no producer since the decoder cache went) | `pdf_timings.h:174,647` | `pybind_parse.cpp` | **none** | no |
| `decode_config::do_sanitization` | `config.h:15` | pybind11 | product: always `true` (not exposed, L70); read in `page.h:389`, set only by `run_scaling` | L70: "a debug switch" |
| Stale comment: "A binding holds the pointer across a GIL release" | `docling_threaded_base.h:138-140` | — | — | cosmetic |

### 2.2 Pre-existing dead code (already uncalled at `2c1d106`; not the port's doing, L60 says leave it)

- `pdf_decoder<DOCUMENT>::get_filename()`, `get_source_buffer()` (`document.h:37,43`): `git grep` at
  `2c1d106` finds no caller either.
- `decode_config::to_json/from_json/load/save` (`config.h`): no caller at `2c1d106` or now
  (`to_string` is used by `run_scaling`).
- Timing keys never produced at `2c1d106` or now: `KEY_CONTENT_DECODE_TOTAL`, `KEY_INTERPRETE_OPS_TOTAL`,
  `KEY_PARSE_STREAM_TOTAL`, `KEY_QPDF_BUILD_THREAD_SAFE_BUFFER`, `KEY_RENDER_TEXT_DRAW`,
  `KEY_PROCESS_DOCUMENT_COMPONENTS`, `KEY_CREATE_{WORD,LINE}_CELLS_REMOVE_DUPLICATE_CELLS`,
  `KEY_DECODE_FONTS/GRPHS/XOBJECTS` (the last three only in the pybind11 key list).

### 2.3 Judgement

The engine carries a second, test-and-benchmark-only API next to the product one: the load-time page
selection, `scheduled_run`, `load_document(path)`, `load_document_from_bytesio`, the renderer engine and the
allocator-trim setting. `app/run_scaling.cpp` is the only non-test user, and it is the reason given for
keeping them. This is exactly the "legacy paths kept around" pattern: the plan's own §12.3 row said the
split goes in 4a. Size: roughly 250 lines in `docling_threaded_base.h` + 204 in the renderer engine + 39 in
`native_memory.h` + ~150 in the editor's seven orphaned methods + `populate_json_objects` paths. None affects
client output; one costs memory per load (the unused page-index vector — negligible). Recommendation: ask
the user once whether `run_scaling` should move onto the product run API so the legacy half can go (L60:
give the reason per deletion; L168: in-plan deletions need no per-item approval — the §12.3 row is in-plan).

## 3. Test integrity

### 3.1 Inventory

`git diff -M --name-status 2c1d106 HEAD -- tests/`: 5 Python test files deleted, 81 modified, new files
are the conformance suite (`tests/conformance/*`, `tests/c/`, 12 new `tests/cpp/*`) and 6 new Python files.
Test functions (AST count, `/tmp/audit-core/tests/testfuncs.py`, results in `/tmp/audit-core/tests/funcs.json`):
**800 at `2c1d106` → 783 at `HEAD`; 91 removed, 72 added** (plus ~3,000 parametrized conformance rows that
are not functions). Existing C++ tests were not weakened (`tests/cpp/test_threaded_cancellation.cpp`
+118/−32, `test_memory_on_lines.cpp` +6/−4, `test_structure_concurrency.cpp` +3/−4: API ports).

### 3.2 Deleted test files and removed tests (91 functions)

| Group | Files / tests | Reason | Coverage now | User decision |
|---|---|---|---|---|
| Non-threaded facade (1b) | `test_regression_parse.py` −19 (lazy/eager, bytesio, unload pages, `get_page_individually`, `serialize_and_reload`, `boundary_types`, `get_annotations`, bitmap materialization cache ×4, annotations truth), `test_unit_damaged_pages.py` −2 `*_when_not_threaded` | U3, plan §12.2 | the facade is gone; `boundary_types` → `page_boundary` decode option rows | U3 (plan) |
| G1 legacy threaded lifecycle | `test_unit_threaded_cancellation.py` (6), `test_unit_threaded_page_range.py` (6), `test_unit_load_failure.py` (6), `test_unit_render_worker_exit.py` (1), (`test_unit_worker_containment.py`, added and deleted inside the port) | 5b | conformance rows (`slice.tsv`), `tests/cpp/test_worker_containment.cpp`, `test_threaded_cancellation.cpp`, `test_run_lifecycle.cpp` | **L164 (user)** |
| G2 old-API and old-vs-new parity | `test_regression_threaded_parse.py` (16, whole file), `test_regression_threaded_render.py` −18, `test_unit_structure_tree.py` −1, `test_regression_embedded_fonts.py` −2 (config exposure), `test_unit_pdf_editor.py` −1, `test_unit_pdf_editor_safety.py` −2 (+2 ports), `test_regression_locale_safety.py` −2 (+2 ports) | 5b | 5a reference tests and TSVs | **L164 (user)** |
| Page count sentinels | `test_unit_page_count.py` −7, +4 | `page_count` raises instead of returning −1 | the 4 new tests | **L173 D5 (user)** |
| Write path | `test_unit_pdf_output.py` −2 (`test_failed_path_write_preserves_existing_file_and_cleans_up`, `test_windows_path_write_preserves_security_descriptor`) | Python `write_path` deleted (4f.6b, `ee268d4`) | `tests/cpp/test_write_path.cpp` (`3cac497`, fault injection, ACL/DACL, owner, links) | L125 (user) |

Two coverage claims of L164 do not fully hold (my reading of the deleted tests against what replaced them):

1. **`get_shape_lines` semantics.** The deleted `test_threaded_result_get_shape_lines_returns_only_visible_straight_lines`
   (`2c1d106:tests/test_regression_threaded_parse.py:591-612`, fixture `:33-51`) asserted that a curve is
   excluded and that a stroked line is **clipped** to its clip path (the line under a `0 0 50 50 re W n`
   clip is absent; under an `80×80` clip only its visible part `(10,70)-(80,70)` is reported). The
   replacement rows `tests/conformance/slice.tsv` `content.pdf shape_lines …` contain only the four
   edges of an unclipped rectangle; no Python, C or C++ test now checks clipping or curve exclusion. The
   engine code is unchanged (moved verbatim, §1.1 row 13), so nothing is broken today; a later engine
   change would not be caught. *Severity: test gap, robustness.*
2. **`test_unit_render_worker_exit.py`** guarded docling-parse#357 (MinGW TLS: `thread_local` destructors
   on freed storage). Not ported. Low risk: the MinGW wheel is gone (2e, MSVC `/MD`) and the renderer
   keeps no `thread_local` with a destructor (`src/render/blend2d_renderer.h:311-313,1656-1671`).

### 3.3 Kept tests whose assertions changed

50 kept test functions have fewer `assert`s or changed decorators (list:
`python3 /tmp/audit-core/tests/testfuncs.py`, then the per-function diff tool
`/tmp/audit-core/tests/fdiff.py <file> <test>`). I read the diff of 24 of them, chosen for the largest
drops: `test_table_of_contents` (14→9), `test_reference_documents_from_filenames` (7→5),
`test_outline_destinations_follow_page_rotation` (9→8), `test_table_of_contents_resolves_named_goto_destinations`
(15→14), `test_class_bbox_uses_the_page_cell_coordinate_frame` (9→7), `test_matplotlib_table_repro…` (5→3),
`test_inline_image_mask…` (6→5), `test_render_reference_documents_from_filenames` (6→5),
`test_threaded_workflows_honor_duplicate_setting` (5→4), `test_repaired_resource_free_pages_are_accepted`
(3→2), `test_clips_split_words_without_shapes`, both `test_regression_embedded_fonts` tests,
`test_acroform_widget_contract_matches_threaded_parser`, the two `test_unit_load_failure_reason` tests,
both `test_unit_structure_tree` tests, `test_signature_reference_does_not_expand_the_document`, the
`test_unit_pdf_editor` reader/writer tests, `test_orig_matches_*` ×2.

Findings:
- **Every removed assertion I read is one of:** (a) a legacy-API property (`result.success`, `<root>`
  node, cache identity `toc is toc2`, `annotations.table_of_contents is toc`, `coord_origin`,
  `tag.rect is not None`, `doc_key != ""`, `get_image().mode == "RGBA"`); (b) a non-threaded-facade arm
  (`sequential == expected`, `DoclingPdfParser(...).get_page(1)`); (c) a difference the user accepted
  (L173: D1 `orig`, D2 the `do_sanitization=False` half, D3 `shapes()` raises, D4 load-error wording and
  `detail`, D5, D7 outline shape; L177 A-D1 role resolution). Expected **values** were kept where the
  data still exists: e.g. outline point `108.0/490.534`, page 3, `(85, 75, 125, 95)`
  (`tests/test_unit_structure_classmap.py:255,283`), mask widths `[509, 1992]`, render size `(612, 792)`.
  This matches the host's claim in L174.
- **No tolerance was loosened.** Every tolerance in the diff is moved, not changed: render tolerances
  (`_image_tolerance_for`, `PYPDFIUM_IMAGE_TOLERANCE`, `RENDERER_IMAGE_TOLERANCE`) are textually identical;
  the parse comparator's `eps` changed from `max(dimension.width, dimension.height)/100` to the same of the
  crop box, and I checked it is numerically identical on 204 pages (every 5th corpus page, 0 differences).
  New `pytest.approx(..., abs=row.tol)` lines belong to new conformance rows.
- **New skips:** `tests/test_unit_damaged_pages.py` and `tests/test_unit_native_conformance.py`
  `pytest.skip("qpdf < 12 does not recover a file without a trailer")` (system-qpdf build only, L38 family);
  `test_regression_editor_parity.py` is opt-in (`DOCLING_PDF_TEST_NATIVE_PARITY=1`, a new test);
  `numpy` `importorskip` in new tests; one `skipif(os.name == "nt")` and one `-6` return-code skip in the
  performance-script tests. **No `xfail` was added.** The `requires_clip_bbox` skip decorator was removed
  from 8 clip tests (they now always run: stricter).
- Parametrizations dropped with the facade: `do_sanitization` (D2, user), `PARSERS`/`threaded`/`serial`
  arms, `boundary_type` enum (now a decode option).

### 3.4 Reference data

| Check | Command / evidence | Result |
|---|---|---|
| HF dataset pin | `git diff 2c1d106 HEAD -- tests/constants.py`: only `SAMPLE_PDF`/`LARGE_SAMPLE_PDF` removed; `HF_DATASET_REVISION = "7f1cfbf1e6a91d6cbc5683e74b4d2004cbda10d0"` unchanged; `tests/data/.hf_revision` the same | **unchanged** |
| In-repo `tests/data/**` | `git ls-files tests/data` is empty: the folder is the HF download, git-ignored. `find tests/data/groundtruth tests/data/regression -newermt '2026-11-25 14:00'` → 0 files (downloaded 25 Nov 13:26–13:47, before the port's first commit) | **not regenerated or edited** |
| Local converted dataset `.references/docling-pdf-dataset/` | `manifest.json`: source `…@7f1cfbf1`, built by `751f9ff` (not dirty), 1,021 converted, 7,090 copied, 0 refused, 0 not at revision; every file on disk is in the manifest and vice versa; 0 files modified after 2026-12-04 16:00 | consistent |
| Copies (render references, textline `.txt`, PDFs) | `/tmp/audit-core/tests/check_manifest.py`: manifest `sha256 == from_sha256` for all 7,090 copies; 150 random copies re-hashed on both sides: 0 mismatches; 60 converted entries' sources re-hashed against `tests/data`: 0 mismatches; 100 converted files re-hashed: 0 mismatches | **byte-for-byte copies** |
| Converter changed after the build? | `git diff 751f9ff HEAD -- tests/groundtruth_page.py`: docstrings and the deleted legacy adapter only; `convert_page` unchanged | the stored files match today's converter |
| Lossless conversion (field by field) | `/tmp/audit-core/tests/check_conversion.py`, my own comparison (does not import the project's converter): **65 pages of 51 documents** (40 random + the annots, forms, rotated, crop/media, RTL, ligature, Type 3, TOC documents): **227,191 cells, 37,694 shapes, 189 images, 224 widgets, 109 links: 0 differences** in every compared field (8 rect corners, text, font key/name, widget flag; shape points, 7 scalars, dash array, RGB; image/widget/link boxes; widget strings and flags; link URI); the four placeholders (`index`, `rgba`, `orig`, `parent_id`) hold the placeholder value on every row; all textline `.txt` exports byte-identical | **lossless for everything the old comparator compared** |

What the conversion drops (all documented in `tests/groundtruth_page.py:1-31`, decided L140, L147):
`rendering_mode` (my sample: values −1, 0, 1, 2, 3 — real data), `text_direction` (1,359 right-to-left
cells in the sample), `confidence`, `from_ocr`, the other `dimension` boxes, colour alpha, and the
embedded bitmap data of 158 of 189 sampled images. **None of these was compared by the old regression
either** (`2c1d106:tests/test_regression_parse.py:170-591` compares exactly the kept fields plus the four
placeholders), so this is not an adjustment of the reference to new behaviour. But it means
`rendering_mode` and the text direction — both read by Docling (`base_ocr_model.py:143` per
`review/step4b-scoping.md:125`) — have **no corpus-level reference check, before or after the port**.
Pre-existing gap, worth closing post-v1 because the data is in the old files.

`None → ""` for absent widget strings and link URIs (229/75/275/437 values) is a shape mapping; the
converter refuses an explicit `""` in the old files (none seen), so nothing merges.

### 3.5 Reviewed exceptions and accepted differences

| Item | Where | Who accepted | Hides a behaviour change? |
|---|---|---|---|
| `QPDF11_EXTRA_HYPERLINK` (annots_01/02 keep one link on system qpdf 11.8) | `tests/groundtruth_page.py:554-579` | **host (L38, option d)**, carried "unchanged" by L143 | No: an upstream qpdf difference on the RHEL system build only; the check is strict (exactly that link, or fail). It is the only reviewed exception in the reference path. L143 says "no difference is host-accepted" for new entries; this one predates it and was never put to the user |
| 5b.2 D1–D7 | L173 | user | D1 (`orig`) and D7 (outline shape) are API shape; D3/D5 turn empty/−1 results into typed errors (client-visible API change, accepted); D4/D6 error wording. None changes extracted data |
| 5b Part A A-D1 … A-D7 | L177, L179 | user | A-D1 drops the role-resolution helpers of the deleted `pdf_parser.py` (a Python feature loss, accepted); A-D3/A-D5 timing gaps (B58) |
| 4f.6a C1–C4 | L128 | user | C1 destination arguments become floats; C2 `None` for odd kinds (none in corpus) |
| 4f.6a C5; 4f.7 "four minor compat behaviour changes" | L128, L130 (1) | **host** | compat/editor error messages and ordering; no data change |
| Integer destination page | L114 | user | yes, editor reads of integer destinations (0 of 2,602 corpus items) |
| NUL in editor text refused | L132 D1 | user | yes, an input now refused |
| `max_num_lines`/`max_num_bitmaps` not exposed although L70 (user) listed them | L74 D1 | **host, "the user may override"** | no (the fields are read by no decoder, B32), but it reverses a user decision |
| Benchmark parity (native driver vs replay) | L182 (4) | user | timing scripts only |

I found **no output-affecting change in the engine that lacks a user decision**, and no reference file
that was regenerated, edited or skipped.

## 4. Discoveries and fixes

### 4.1 Engine fixes made during the port, and whether L42 allowed them

| Fix | Origin | L42 basis | Output change | Verdict |
|---|---|---|---|---|
| Locale-safe number parsing + per-thread C locale (2d) | pre-existing (docling-parse#1455 class) | planned in plan §13.3 (user-approved rev 3) | only under a comma `LC_NUMERIC`; hex/inf/nan tokens now refused (host, L35) | allowed |
| qpdf 11 `/Next` cycle → 15 GB (2e) | upstream qpdf 11 | critical (memory exhaustion) on the new system build | none on bundled qpdf 12 | allowed |
| Worker failure containment (2c) | pre-existing (`std::terminate`) | critical (crash) + user L30 | none | allowed |
| Font-table init race (3b) | latent at baseline (GIL serialised it), real with the C ABI | introduced-by-port exposure | none | allowed |
| Integer destination page in the editor (4f) | pre-existing B42 | **user L114** ("behaviour changes could be tolerated") | yes, editor only, 0 corpus items | allowed by the user |
| Parse-only pages skip image samples (4b b8) | introduced by 3b | introduced-by-step | none on typed outputs | allowed |
| Five `fix(2c)`/`fix(2b)`/`fix(4a)` engine follow-ups | introduced by the same steps | introduced-by-step | none | allowed |

**No engine fix outside L42 was found, and no client-output change without a user decision.** The one
host override of a user decision in this area is L74 D1 (`max_num_lines`/`max_num_bitmaps` not exposed
although L70 listed them; justified — no decoder reads them, B32 — but it was the user's call).

### 4.2 Backlog triage (B1–B59; B56 was only reserved, `review/step5b-scoping.md:269`)

**Fix soon (they reach real Docling users):**

1. **B57 — allocator trimming has no route.** Docling defaults `release_native_memory_every_n_pages`
   to **128** and exposes it on its CLI (`docling_release/docling/datamodel/backend_options.py:431-435`,
   `cli/main.py:1656,1752`). In docling-pdf the C ABI never sets it (`src/capi/docling_pdf.cpp`, no
   reference; L170's host check), so a Docling that switches gets trimming off and higher glibc RSS on long
   documents. The user kept the field hoping it "be effecting something" (L170) and chose no route (L163,
   Q51). Worth re-asking before Docling adopts docling-pdf; the fix is ABI-additive.
2. **B31 — `/Rotate` outside 0…359 — confirmed by a probe.** `/tmp/audit-core/rotate/probe.py` (one
   12 pt word, `MediaBox [0 0 612 792]`): with `/Rotate 270` the crop box is `(0, 0, 792, 612)` and the
   word `x 83–94, y 72–99`; with **`/Rotate -90`** the word is the same but the crop box is
   **`(-792, 0, 0, 612)`**; with `/Rotate 450` the crop is `(0, -612, 792, 0)` while the word sits at
   `y 512–540`. The cells land outside the page box the same API reports. ISO 32000 allows negative
   multiples of 90. Pre-existing (`page_dimension.h:328-345` stores the raw angle; unchanged by the port).
   It affects output, so a fix changes it versus docling-parse and needs the user's decision (L139/L143).
3. **B1 — outline memory blow-up** (a 380 KB file took 2.1 GB on bundled qpdf 12). Docling reads the
   outline of every document (`docling_parse_backend.py:446-450` calls `get_annotations` →
   `table_of_contents`), and docling-pdf's `DocumentInfo` reads it the same way. This is L42's
   "memory exhaustion" class, i.e. allowed to be fixed; it sits in the post-v1 backlog.
4. **B35 — 9 % of bitmap placements give Docling no usable image** (JBIG2, CCITT, non-8-bit Flate,
   Indexed; Docling gets a placeholder). Pre-existing, upstream; the render decoder already has the codecs.
5. **B36 — FreeType system-font cache stops at 24 files without eviction**, so a render depends on what
   the process rendered before; matters in long-running services (docling-serve). Pre-existing.
6. **B34 — inline images are defiltered on parse-only pages** (106 MB for one 3000×3000 inline image;
   `extract_bitmap_pixels` covers XObjects only). Memory on Docling's default path. Pre-existing.
7. **Test gaps worth closing before v1:** no corpus check of `rendering_mode` or text direction (Docling
   drops cells with modes 3 and 7, `docling_parse_backend.py:67-79`, `base_ocr_model.py:112-143`), and the
   `shape_lines` clip/curve semantics (§3.2). Both pre-existing or lost with G2; neither changes code.

**Can wait (post-v1 as recorded):** B2 (win_arm64 blend modes), B3, B4 (no differing case found), B5–B6
(upstream sanitizer noise), B7 (getter that rounds in place, no visible effect), B8/B11/B27 (benign
startup races, documented), B9, B10 (`rendering_mode` −1 for pages without `Tr`: Docling's filter only
tests 3 and 7), B12–B21 (build tooling), B22/B24/B37/B41/B52 (legacy paths now deleted — can be closed),
B23 (latent; only `run_scaling`'s renderer engine — moot if that engine goes, §2.3), B25, B26 (dead
diagnostics, see §2), B28–B30, B32 (dead config fields — delete or implement), B33 (crafted input: 30,000
off-page words >100 s; a hang-class item, but only on crafted files), B38–B40, B42 (closed by L114),
B43–B51, B53 (must be done before publication), B54, B55, B58, B59.

---

## 5. Summary of counts

| Category | Count |
|---|---|
| Core changes reviewed (rows of §1.1) | 27 |
| (a) needed for the port goal | 19 |
| (b) planned legacy deletion | 7 |
| (c) behaviour change / bug fix | 1 user-approved (L114) + the qpdf-11 part of row 11 (upstream, critical) |
| (d) feature added/removed | 1 added, user-approved (`/UserUnit`); removed by design: cell `enc_name`/`font_enc` columns, debug JSON sections, Python role-resolution helpers (user A-D1), allocator-trim route (user, B57) |
| (e) drift | 0 |
| Dead or test-only engine items orphaned by the port (§2.1) | 13 rows (~650 lines), of which 1 recorded (B59) and 2 kept by user decision |
| Pre-existing dead code (§2.2) | 3 groups |
| Test functions removed / added | 91 / 72 (800 → 783) |
| Kept tests with fewer asserts or changed decorators | 50 (24 read: all shape ports or user-accepted) |
| Reference files regenerated, edited or skipped | 0 found |
| Conversion sample | 65 pages / 51 documents, 0 differences |
| Output changes without user approval | 0 found |

## 6. Not checked / limits

- No build or test run (benchmarks were running); the "moved verbatim" and "same JSON" claims rest on
  diffs, not on executing old and new code side by side. The byte-equality of the L158 render export
  (5b.1) was not re-run.
- 26 of the 50 kept tests with fewer asserts were not read individually.
- The C ABI, Python and Rust layers (outside the core) were read only where the copy path and the
  decode options needed it.
- `B31`'s probe ran against the in-tree `docling_pdf` binaries (read only); the same code path exists at
  `2c1d106`, but the old binary was not run to confirm the old output.
