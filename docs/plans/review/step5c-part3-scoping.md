# Step 5c part 3 — cleanup and the freeze list: scoping

**Status:** scoping report for the implementation agents. Read-only work: no code changed, no build, no run; the
facts below come from reading the tree at `047c8e9` and from `git grep` (§11).
**Scope:** the plan's "Part 3 — cleanup and the freeze list" (`docs/plans/standalone-multilanguage-bindings.md`,
"Post-audit sequence: steps 5c and 5d"): D4 and D6, the test gaps, the spec items, the idiom check, the ABI 1 freeze
list. Ledger rows used: L42, L60, L70, L139, L143, L168, L184, L185, L187, L188, L189, L190, L194, L195, L197, L202,
L206, L208, L209, L217, L219, L221, L226, L229; backlog B26, B57, B58, B80, B104. The ledger wins over this report.
**Baseline (part 2 approved, L229; after the fix-up, L226):** pytest 2,601 passed / 2 failed (the known
launcher-cache tests) / 4 skipped of 2,607; ctest 14/14; C, comma-locale C and C++ conformance 1,212 rows, 0
failures; Python conformance 1,238 rows; `cargo test` 27 on 1.100.1 and 1.75; `pre-commit --all-files` clean;
bindgen byte-identical; **205 public `dpdf_*` + 1 private** (`dpdf_private_page_render_export`).

Open points for the owner are Q79–Q88 (§10). Where this report proposes a shape, it is a proposal until the owner
or the host settles it.

---

## 0. Summary

- **D4 is safe to do as listed.** Every item has no caller outside `app/run_scaling.cpp`, the C++ tests and its own
  declaration (§1.2). The C API never calls the renderer engine or the load-time selection; it already passes no
  selection on load (`src/capi/docling_pdf.cpp:1419`). So no page value can change; the parity run proves it (§7).
- **The `run_scaling` port has three gaps the plan does not mention** (Q79): the per-page `total_s` and
  `make_page_decoder_s` it writes to its CSV have no public route (B58, after v1); `--glyph-bbox-cache-capacity`
  has no public render option; its timing printout uses two helpers of the internal timing header. The benchmark
  report script reads `timing_total_s`. Two flags may go (L189 (2)); a third would need the owner.
- **Five C++ tests and one probe** use the renderer engine or the load-time selection. They are ported, not deleted
  (§1.2.1). The two `page_storage::get` tests get a test-local snapshot built from the same per-table serializers, so
  their in-process references need no change (§1.2.4).
- **Borderline deletions** (an orphaned header, a dead timing helper, the dead JSON debug path): Q80.
- **Test gaps:** `shape_lines` gets a fixture and three rows in the four runners; the #357 guard cannot fail on any
  build we ship (MSVC), so its form is Q81; `rendering_mode` and text direction need the reference converter to keep
  two columns it drops today (Q82).
- **Spec:** crop cost and memory are already written (part 2). Missing: a frames section of its own, the corner
  order and baseline edge in §8.1, the lazy-field table, the text-fold table, two stale lines (now line 600 and 804).
- **Freeze list:** 83 C editor functions; proposed 26 core, 25 shim-expected, 32 provisional (§5). The "eight string
  enums" are named in §5.2. The three proposals go to the owner at the freeze-list stop (Q84–Q88).
- **Split:** 8 agents, about 12 commits, at most two at once (§8). **Size:** about +1,100 / −1,350 lines outside
  `docs/plans` without the freeze proposals, about 0.6× part 1's added lines: **one review** (L208). If the owner
  lands the freeze proposals in part 3, about +2,500, still under 2× part 1 (3,722): still one review.
- **README:** part 3's planned changes make nothing in `README.md` untrue (§6). Two other docs describe `run_scaling`
  on the engine and go stale with the port.

---

## 1. D4 and D6 (master 3.11; L189)

### 1.1 (a) `run_scaling` onto the public C++ SDK

**Today.** `app/run_scaling.cpp` (1,227 lines) includes `engine/docling_threaded_parser.h`,
`engine/docling_threaded_renderer.h` and `parse.h`/`render.h` (`:4-8`); it builds one engine per document inside the
document timer (`:1150-1158`), loads with `load_document_from_bytesio(…, page_numbers)` and runs
`start_run(scheduled_run())` (`:801-807`); it reads `page_storage` directly (`consume_page`, `:722-748`) and the task's
own timing struct (`:828-845`). Its CMake target is unconditional and links the engine's whole dependency list
(`CMakeLists.txt:191-199`).

**Flags (27, `:946-972`) and where each goes:**

| Flag | Today | On the SDK |
|---|---|---|
| `input`, `-r/--recursive`, `--threads`, `--enable-timing`, `--timing-csv`, `--suppress-config`, `--suppress-timings` | program logic | unchanged |
| `--mode parse-without-bitmaps \| parse-with-bitmaps \| render \| default \| all` | engine choice + `effective_decode_config` (`:322-352`) | parse: `DecodeOptions{keep_shapes, keep_bitmaps=false}`; parse-with-bitmaps: `keep_bitmaps=true, keep_image_bytes=true` (the only public switch that defilters samples without a render, `docling_pdf.cpp:1064`); render: `renderable=true, eager=RenderConfig{scale}` (the SDK then sets the font-program, sample and scale hints itself, `:1061-1064,1812`) |
| `-l/--max-pages` | `make_schedule` + load-time `page_numbers` (`:404-452,792-803`) | `PageRequest::range(doc, 1, selected)` per document, `PageRequest::all` when whole |
| `--max-concurrent-results` | engine constructor | `ParserOptions::max_pending_results` |
| (fixed 128) memory release | `config.release_native_memory_every_n_pages = 128` (`:296`) | `ParserOptions::release_native_memory_every_n_pages = 128` (part 1's option) |
| `--scale` | `render_config.scale` | `RenderConfig::scale` |
| `--page-boundary crop_box\|media_box` | string | `PageBoundary::crop\|media` |
| `--do-remove-duplicate-cells`, `--keep-char-cells`, `--keep-shapes`, `--keep-bitmaps`, `--create-word-cells`, `--create-line-cells`, `--keep-glyphs` | `decode_config` fields | the `DecodeOptions` fields of the same meaning |
| `--max-num-lines`, `--max-num-bitmaps` | `decode_config` (−1 = none) | `DecodeOptions::max_num_lines/max_num_bitmaps` (part 1; −1 → `nullopt`; below −1 the SDK refuses with `InvalidArgumentError`) |
| `--do-sanitization`, `--keep-qpdf-warnings` | `decode_config` | **dropped** (L189 (2)); no script passes them (`git grep` over `scripts tests`: 0) |
| `--glyph-bbox-cache-capacity` | `render_config.glyph_bbox_cache_capacity` | **no public route** (the C render config has no such setter; the parser's eager path uses the default 65,536, `src/render/config.h:105`, `docling_threaded_parser.h:121-123`): Q79 |
| `--loglevel`; loguru's `-v LEVEL` (consumed by `loguru::init`, `:1049`) | loguru directly | `docling_pdf::set_log_level`; `-v` must stay accepted: the benchmark scripts pass `-v WARNING` (`refresh_performance_benchmarks.sh:430`, `recover_performance_benchmarks.py:295`). cxxopts would refuse it once loguru no longer strips it |

**Code paths that change.**
- `count_pages` (`:392-404`, the document decoder) → `docling_pdf::page_count(Source::from_file(p))`; a file it
  cannot open (password, damaged) is skipped as today (today: 0 pages → skipped). Catch the SDK error.
- `run_documents` (`:772-876`): one `Parser` per document inside the timer, `load(Source::from_bytes(data))`
  (the bytes are still read before the timer), `run({request})`, iterate, `unload`. The drain loop goes.
- `consume_page` (`:722-748`) reads the same values through the SDK tables: crop width + height from `geometry()`
  (the page-frame crop is `0 0 w h`; the sum is the same), the word and line cells' eight corners, `text`,
  `font_key`, `font_name`, `rendering_mode + left_to_right + widget`, the image boxes, the widget and link counts,
  `shape_lines()` and `connected_shape_bounds(0)` at their defaults. **Each read must be guarded by the request's
  switches:** the engine returned an empty table where the SDK raises `MissingContentError` (words or lines not
  created, shapes or bitmaps off). The benchmark profiles run exactly that way (`--create-word-cells=false
  --create-line-cells=false`, and parse mode has `keep_bitmaps=false`).
- `consume_image` reads the eager `Image`'s pixels.
- Timings: `decode_page_s`, `create_word_cells_s`, `create_line_cells_s` and `render_page_s` come from the page's
  `timings()` table (steps `decode_page`, `create_word_cells`, `create_line_cells`, `render_page`; the parser adds
  `render_page` for an eager render, `docling_threaded_parser.h:134-137`). **`total_s` and `make_page_decoder_s`
  have no public route** (the engine measures them in its task struct, `docling_threaded_results.h:16-23`; the C ABI
  does not pass them on, B58, after v1, L178). `run_performance_report.py:275-330` reads `timing_total_s` per page
  and checks `total − sum(stages)`. Q79.
- The detail timings filter `pdf_timings::is_static_key` and the printout `pdf_timings::format_tree_table`
  (`:516-528,583`) are helpers of the internal `src/parse/utils/pdf_timings.h`. Q79 (a) keeps that one header for
  formatting only; the engine is not reached through it.
- The "Decode config" printout (`:1162-1175`) prints the `DecodeOptions` and `RenderConfig` values the program sets.
- CMake: the target moves into the `DOCLING_PDF_BUILD_C_API` block (`CMakeLists.txt:314-351`) and links
  `docling_pdf_sdk` plus cxxopts' include dir, like `sdk_conformance` (`:382-384`, which clears
  `INCLUDE_DIRECTORIES` so only the public header is visible). **cxxopts stays as is** (L189): it stays in the
  shared `DEPENDENCIES` list and is fetched as today (`audit-6e` §1 choice 1).
- Resources: the engine found its asset folder its own way (`resource_utils::get_resources_dir(true)`,
  `docling_threaded_base.h:279`); the library looks at `dpdf_set_resources_dir`, `DOCLING_PDF_RESOURCES`, then
  `pdf_resources` beside the library (spec §1.7). The benchmark scripts run `./build/run_scaling.exe` without the
  variable. The port must check that a plain build-tree run still finds the assets (set them from the same source
  folder if not).

**The test: "runs a small corpus on the SDK and reports the same pages as before".** A one-time before/after run,
recorded in the part report (no new committed test; L40).
1. Before editing, build `run_scaling.exe` at the tip into `/tmp/step5c3/build-old/`.
2. Corpus in `/tmp/step5c3/rs-corpus/` (copies): `tests/conformance/*.pdf` (30 files: includes the hostile form
   files, a damaged page, encrypted files that are skipped, rotated and offset pages) plus five regression documents
   (`10003567098752154021-14.pdf`, `3b2181f5-2213-44d1-8ae8-a7c4cdedbe2d-51.pdf` (`/Rotate 270`),
   `14911938403731335361-1.pdf`, `71fcd26c-8105-4690-8958-cf10be9b9787-2.pdf`, `rotated_text_01.pdf`).
3. Run old and new with `--threads 1 --scale 1 --enable-timing --timing-csv <x>.csv --suppress-config`, in four
   forms: `--mode all`; `--mode all --max-pages 7`; `--mode parse-without-bitmaps --max-num-lines 3`;
   `--mode render --create-word-cells=false --create-line-cells=false` (the benchmark profile). Seconds each.
4. **Equal:** the `Benchmark: N documents, M total pages` line; the per-mode error counts; the
   `Consumed: coordinate sum …, byte sum …` line, exactly (one thread, so the summation order is the same; it covers
   every value read, including cell text sizes and the RGB copy of each canvas); the CSV's multiset of
   `(mode, render, doc_key, page_number, success)`. Error messages are listed side by side (the SDK's text may
   differ); their categories must agree with the over-cap and damaged pages.
5. Also: `run_performance_report.py`'s native-CSV reader accepts the new CSV (after Q79's choice), and the old
   flags `--do-sanitization` / `--keep-qpdf-warnings` are refused with cxxopts' "does not exist" and exit 1.

### 1.2 (b) The deletions

Grep used for "no live caller" (each result below): `git grep -nw <name> -- src include app tests rust/src
docling_pdf scripts`, read by hand; a hit inside the item's own file or in a line being deleted does not count.
Each reason is one line (L60, L168); all are in L189's list, so they need no per-item approval (L168). Nothing
outside D4 is listed; the borderline items are Q80.

#### 1.2.1 The old render engine

| Item | Where | Callers (grep) | Reason |
|---|---|---|---|
| `docling::docling_threaded_renderer` | `src/engine/docling_threaded_renderer.h` (204 lines, whole file) | `app/run_scaling.cpp:8,1156` (gone with 1.1); `tests/cpp/probe_retained_memory.cpp:13,61-69`; `test_page_finalization.cpp:25,348`; `test_worker_containment.cpp:26,197`; `test_threaded_cancellation.cpp:18` (include only) | Its job, render during the parse, is the parser's eager render in every language (4c.1; 0 mismatches over 1,021 pages, 4c.3); no product path calls it |
| `page_render_timings`, `page_render_result` | `src/engine/docling_threaded_results.h:26-29,52-62` | the renderer only (`docling_threaded_renderer.h:16,52,103`) | The renderer's result types |

Test ports (behaviour kept, route changed):
- `test_page_finalization.cpp` `engine_route` (`:340-370`): the renderer engine with an eager render → the
  threaded parser with a `run_request` carrying `eager = at_scale(eager_scale)`, reading `result.eager_image`
  (`page_decode_result`, `docling_threaded_results.h:41-49`). The check stays: the page reads equal once engine and
  document are gone. Comments at `:12-13,81,338` reworded.
- `test_worker_containment.cpp` `real_renderer_fails_constructing_worker_cache` (`:192-206`): the same failure
  through the parser's eager path, which builds the per-worker glyph cache from `request->eager->
  glyph_bbox_cache_capacity` on the first eager page (`docling_threaded_parser.h:118-124`).
- `test_threaded_cancellation.cpp:18`: drop the include.
- `probe_retained_memory.cpp` (off by default, `DOCLING_PDF_BUILD_MEMORY_PROBE`, a manual probe): the parser with
  the gate's eager config; build it once to prove it compiles.

Stale comments to reword: `docling_threaded_parser.h:39,48`, `docling_pdf.cpp:1811` ("as the renderer engine
does"), `docling_threaded_results.h:46-47` (names `run_scaling`); spec §8.6 line 804 (spec agent).

#### 1.2.2 The engine's load-time page selection

In `src/engine/docling_threaded_base.h`:

| Item | Where | Callers (grep) | Reason |
|---|---|---|---|
| `page_numbers`, `page_range` parameters of the three load functions | decls `:111-131`, defs `:344,419,434` | the C API passes `std::nullopt, std::nullopt` (`docling_pdf.cpp:1419`); `run_scaling` (gone); `test_page_finalization.cpp:350-351` | Selection moved to the request in every language (spec §6.1; `audit-6e` §2) |
| `normalise_page_selection` | decl `:177-181`, def `:641-711` | the load functions only (`:397,491`) | Only the load-time selection uses it |
| `key2scheduled_pages` | `:222`; uses `:272,397,406,475,484,491,500,556-557,572,590,600,889` | tests set it through subclasses: `test_threaded_cancellation.cpp:49,54`, `test_worker_containment.cpp:73` | Each product load stores a full page list nothing reads (`audit-2` §2.1) |
| `scheduled_number_of_pages` | decl `:134`, def `:553-563` | `test_threaded_cancellation.cpp:143` only | A load-time-selection query |
| `scheduled_run()` | decl `:162-163`, def `:884-895` | `test_locale.cpp:132`, `test_page_finalization.cpp:353`, `test_threaded_cancellation.cpp:59`, `test_worker_containment.cpp:78,203`, `probe_retained_memory.cpp:125`, `run_scaling` (gone) | Turns the stored lists into a run; the C API builds its own requests (`docling_pdf.cpp:1790-1820`) |

Two behaviour-neutral edits that go with it: `cancel_document` checks `key2doc` alone (`:600`; today it also needs
the stored list, which every product load has, so nothing changes); `unload_document` returns `removed_doc`
(`:571-580`). Tests build their `run_request` vector themselves (a helper in each test, as the C API does);
`test_threaded_cancellation.cpp:143` asserts instead that the document is still loaded while the unload joins
(`number_of_pages("cancelled")` does not throw).

#### 1.2.3 The uncalled engine and editor methods

| Item | Where | Callers (grep) | Reason |
|---|---|---|---|
| `docling_threaded_base::load_document(key, filename, …)` | decl `:111-116`, def `:344-415` | none | Loading from a path is `Source::from_file` + `Parser::load` (`audit-6e` §3) |
| `docling_threaded_base::load_document_from_bytesio` | decl `:118-123`, def `:419-430` | `test_locale.cpp:128`, `test_page_finalization.cpp:350`, `test_worker_containment.cpp:200`, `probe_retained_memory.cpp:108,123`, `run_scaling` (gone) | A copy-then-forward wrapper of `load_document_from_buffer`; tests call that one instead |
| `docling_threaded_base::get_document_decoder` | `:145-148` | none (`find_document` stays: the C API calls it) | Bound only by the deleted pybind11 module |
| `docling_editor::open_file`, `open_source` | `src/engine/docling_editor.h:82,86`; defs `:907-923,934-937` | none (the C API calls `open_buffer`) | `PdfEditor(Source)` covers both |
| `docling_editor::document_settings` | `:143`; def `:1748-1753` | none (the C API reads the settings directly, `docling_pdf.cpp:901-910`) | `info()` returns the settings |
| `docling_editor::extract_text` | `:115`; def `:1082-1106` | none (the `extract_text` hits are `compat.pypdf`'s own Python method) | `page(n).text(mode)` |
| `docling_editor::render_page` | `:120`; def `:1109-~1160` | none | `page(n, renderable).render(scale)` |
| `docling_editor::page_images` | `:138`; def `:1184-~1250` | none | `images()` / `encoded_images()` / `decoded_image()` |
| `docling_editor::take_import_source` | `:166`; def `:1252-1265` | none | `append(source=other.source())` |

Comments at `docling_editor.h:1166,1186` cite "the reason given in extract_text": move that reason to
`decode_finalized_page`. `src/edit/exported_image.h` (104 lines) is used only by `page_images` (`git grep
pdf_exported_image`: `docling_editor.h:138,1183,1203,1208` and `src/edit.h:9`): Q80.

#### 1.2.4 The `page_storage::get` serializer

| Item | Where | Callers (grep) | Reason |
|---|---|---|---|
| `page_storage::get(const decode_config&)` | `src/parse/pdf_decoders/page_storage.h:80` (decl), `:609-630` (def) | `tests/cpp/test_page_finalization.cpp:192`, `tests/cpp/test_locale.cpp:137` | A debug JSON dump; its only product user, the `parse` program, went by L10 Q8; the column tables replaced it (`audit-6e` §3) |

**The two tests and their new snapshot.** Both compare two in-process snapshots of the same page (finalization:
reference against the direct and engine routes; locale: C locale against a comma locale), never a stored file. The
replacement is a test-local `storage_json(page)` that writes the same members from the per-table serializers that
stay (`get_page_dimension().get()`, `get_char_cells().get()`, `get_page_shapes().get()`, `get_page_images().get()`,
`get_page_widgets().get()`, `get_page_hyperlinks().get()`, plus `page_number`); `test_page_finalization.cpp` already
has such a helper (`tables()`, `:236-249`), which can serve both. So no reference changes and the tests keep their
strength. Proof: each test still fails when its behaviour breaks (finalization: drop a table move in `finalize()`;
locale: switch the C-locale scope off), run once in the build dir and restored.

#### 1.2.5 B26

| Item | Where | Callers (grep) | Reason |
|---|---|---|---|
| `font_cids::decode_all` | `src/parse/pdf_resources/page_font/font_cids.h:32,185-204` | none | Only the `parse_fonts` program called it; dropped by L10 Q8 (`3420349`) |
| `base_fonts::verify_all` | `base_fonts.h:52,179-186` | none | as above |
| `font_glyphs::print_unknown_glyphs` | `glyphs.h:27,78-92` | none | as above |

**After the deletions:** a search finds none of the names of §1.2.1–§1.2.5 in `src include app tests rust/src
docling_pdf scripts` (the plan's check); build; ctest; the full suite once at the gate. No ABI change: 205 + 1.

### 1.3 (c) D6: the private render export

**Where it is.** `dpdf_private_page_render_export` (`src/capi/docling_pdf.cpp:2155-2190`), declared in
`src/capi/docling_pdf_private.h:23` (not installed, not read by bindgen); exported inside the `dpdf_*` export list;
Python `docling_pdf._native._page_render_export` (`src/python/native.cpp:1148-1170`, outside the public stub section,
L166 H2). Users: `tests/rendering_regression.py:75-81` and the seven test files that import `render_export`,
`scripts/inspect_rendering.py`, `tests/c/c_consumer.c:3602-3635`, `tests/README.md`.

**Today's text** (`docling_pdf_private.h:3-5`): "not part of the API. Not installed, not in docs/api/spec.md … For the
tree's own tests and scripts only; they may change or go at any time." That is "unsupported", but not documented
where a user looks, and it names no owner.

**What D6 (b) needs:** (1) a short spec paragraph (proposal: §1.6 "ABI evolution" or a new §12.1 "Unsupported
diagnostics") naming the C symbol and the Python name, saying it is an unsupported diagnostic with no stability
promise, outside ABI 1 and the freeze baseline, and may change or go in any release, with its purpose (the render
references) and its **named owner**; (2) the header comment and the Python docstring say the same and name the owner;
the header's "not in docs/api/spec.md" line changes; (3) a note for 5d's baseline dump (master 4.9): `dpdf_private_*`
is excluded. Docs only; no ABI change.

**Is the named owner a decision for the owner?** Yes. It names a person or a role in a public file, and L189 says
"with a named owner" without saying who. Q83.

---

## 2. Test gaps (master 3.12)

| Gap | Where the test goes | How it fails when the behaviour breaks | Windows VM? |
|---|---|---|---|
| **`shape_lines` clipping and curve exclusion** (`audit-2` §3.2 (1)) | A new fixture `tests/conformance/shape_lines.pdf` from `make_fixtures.py`, with 7.28.0's content stream (`2c1d106:tests/test_regression_threaded_parse.py:33-51`: two straight lines, a Bézier curve, a line under a `0 0 50 50 re W n` clip, a line under an `80×80` clip, three filled rects); three `shape_lines` rows in `slice.tsv` (both directions, horizontal only, vertical only), exact boxes. The verb exists in all four runners, so C, C++, Python and Rust run them with no runner change | Without clipping, the `y = 60` line appears and the `y = 70` line runs to `x = 110` instead of `80`; with curves, a row from `x = 30` to `70` appears; with the direction filter broken, the horizontal-only row lists the vertical line. Each is an exact-row mismatch. Negative control once: switch the clip step (or the curve filter) off in `page_storage::get_shape_lines` in the build dir, see the rows fail, restore. The expected rows are taken from the first run and checked against 7.28.0's assertions (`:595-611`) | no |
| **The Windows render-worker exit guard (#357)** (`audit-2` §3.2 (2)) | A new `tests/test_unit_render_worker_exit.py`: 7.28.0's subprocess loop (`2c1d106:tests/test_unit_render_worker_exit.py`) on the native API: 120 × (`Parser(threads=4)`, load a 3-page DeviceCMYK-filled PDF from `tests/pdf_builder.py`, run `PageRequest.all(doc, renderable=True, eager=RenderConfig())`, iterate, `unload`), `faulthandler` on; asserts exit 0, no "access violation", "done" | It fails when a worker's exit touches freed thread-local storage: the process dies or prints faults. **On our builds it cannot fail:** the fault needs MinGW's emulated TLS; the Windows wheel is MSVC `/MD` since 2e (`59afb33`), and the renderer keeps no `thread_local` with a destructor. No negative control is possible without a MinGW build. Q81 | **yes**, if the test stays win32-only; one run on `windows-vm` (SSH, never computer use) at the gate either way |
| **`rendering_mode` and text direction in the comparator** (`audit-2` §3.4; master §6.5 row 10) | The regression comparator compares cells against the converted references, which drop `rendering_mode` and `text_direction` (`tests/groundtruth_page.py:20-24`, L140, L147): no corpus check before or after the port (the parity run compares them live against 7.28.0, A1). Q82 (a): `groundtruth_page.py` keeps the two columns (format 2: `rendering_mode` as is, `left_to_right` from `text_direction`), `verify_cells` compares them exactly, `tests/test_unit_groundtruth_page.py` gains the cases, and `scripts/tools/build_docling_pdf_dataset.py` re-converts the local dataset | A changed `rendering_mode` or direction on any corpus cell fails the regression tests (today nothing does). Negative control: flip one cell's value in a converted record, see the test fail, restore | no |

Note for the #357 row: part 1's form recursion guard added `static thread_local std::vector<QPDFObjGen> forms`
(`src/parse/pdf_decoders/stream.h:18`), a `thread_local` with a destructor on every parse worker. Harmless with
native TLS (MSVC, clang, gcc); exactly the #357 pattern under MinGW. Not a bug today (§9).

---

## 3. Spec (master 3.13; L197, L195 (6), L194)

| Item | Where now | What is missing |
|---|---|---|
| **Frames section and the `Rect` docs** | §7 "Frames" paragraph (`docs/api/spec.md:643-649`); the `Rect` docstrings already name both frames since part 2 (`include/docling_pdf.hpp:758-760`, `rust/docling-pdf/src/page.rs:33-35`, `src/python/native.cpp:868-871`); `audit-6a` §8 asked for this | A section of its own (proposal: §1.11 "Coordinates", §7 then points to it): the page frame P and PDF user space U defined once (the turn by `/Rotate`, the shift to the `page_boundary` origin, y up, points, `/UserUnit` not applied); one list of what is in which frame (parser tables, `geometry` boxes, shape queries, render and `crop()` rects, document-level destination points on the crop box (L202); editor, shim, `set_page_box`, page-view boxes, annotation `rect_*` and the editor's JSON in U, `info()`'s destination points the exception (Q73)); the converters, their round-trip tolerance (about 1e-13, the rows use 1e-9, L221) and the float noise after 180/270 turns (part 2 backlog item 5); the `Rect` type itself (fields, which outputs are ordered `x0 ≤ x1`, `y0 ≤ y1`); `geometry.rotation` is the applied `/Rotate` (L195 (2)) |
| **§8.1 corner order, baseline edge, axis box** | `:739` (the four corners, "in the page frame"), `:743` (axis box = min/max of the corners, part 1) | The corner order (`r0→r1` the baseline in the writing direction, `r0→r3` up), the angle `atan2(r_y1 − r_y0, r_x1 − r_x0)`, the height `‖r3 − r0‖` (`audit-6c` §5 B). The agent checks the order on a `/Rotate 90` page and a right-to-left cell before writing it |
| **The lazy-field table** | prose in §1.4 (`:165-190`) | `audit-6b` §5's table (accessor, when computed, cost, view or copy) as a table in §1.4, with the part 2 rows (`crop`, `decoded_image`, `to_pil`), the Python `text()` column (a new `list[str]` per call), and "nothing below needs the document" |
| **The text folds** | §6.1 `char_normalization` row (`:590`: dashes and minus only) | The always-on `sanitize_text` folds (`audit-6b` §4; `src/parse/pdf_sanitators/constants.h:15-83`, `cells.h:2193-2222`): ligatures `ﬀ ﬁ ﬂ ﬃ ﬄ` and glyph names `f_f_i`, `/f_i` … → letters; U+2000–U+200A → space; U+200B–U+200F removed; U+2010/2011 → `-`; curly quotes → `'` `"`; U+201A → `,`; `/A_B` names → `AB`; no opt-out (old or new); `char_normalization` adds U+2012–U+2015 and U+2212 |
| **What a crop costs and holds** | done in part 2: §1.4 `:138-141` (thread safety), `:179-180` (cost), `:204-206` (memory), §7 crop row `:659` | Only its row in the lazy-field table. Review, no new text |
| **The stale `do_thread_safe` line** | was line 560; now **line 600** ("Not exposed (L70): … `do_thread_safe` (L60) …") | The field was removed in 5b.6 (L170, L181): drop the mention. Same commit: §8.6 line 804 ("as the legacy renderer engine reports them") after D4 |

Test: review of the text (plan). The agent checks each statement it writes against the code or a probe.

---

## 4. Idiom check (L206)

**What:** one read-only check per language (C, C++, Python, Rust) of the API at the tip after the spec commit: does
each binding read as natural code in its language, within plan §3 "One API spec" (allowed idioms: iterators,
context managers, operators and dunders, keyword arguments, `Result`/exceptions, array protocols, pure-binding
conveniences; a language may not add a capability, rename a member or change a default). It changes nothing.

**Inputs:** `review/audit-4-api-coherence-editor-docling-fit.md` §2 (P1–P10, C1–C6, X1–X5, R1–R7, the three
tasks of §2.5); L190's split: fixed since by parts 1 and 2 (P3 `to_pil`, P5 positional page numbers, C2
`dpdf_run_next`, C3 the editor's open flags, the version accessor), kept (P1, P2, P4, P6, P7, P8, P10, C4, C5, C6,
X2–X5, R2–R7; P1, P2, P6 are backlog B80, additive); what parts 1 and 2 added (the one Python editor and its
conveniences, `compat.pypdf`, the converters, the annotation table, `crop`, `decoded_image`, `Image.to_pil`, the
error categories, `step`); `docs/api/spec.md`, `include/docling_pdf.h`, `include/docling_pdf.hpp`,
`docling_pdf/_native.pyi`, `docling_pdf/__init__.py`, `docling_pdf/pdf_editor.py`, `rust/docling-pdf/src/`.

**Brief (one per language, two agents: C + C++, Python + Rust):**
1. Write five tasks as code against the tip and compile or run them in `/tmp/step5c3/idioms/<lang>/` (C and C++
   against the build tree's library and headers; Rust in a scratch crate depending on `rust/docling-pdf` by path;
   Python with `PYTHONPATH` set to a package copy, never a swap into `docling_pdf/`): audit-4's A (parse, word text
   and boxes), B (render page 1 at scale 2), C (open, rotate, write), plus D (map a link box to user space and back)
   and E (read the annotation table, crop a region at scale 3, decode image 0).
2. Re-check each kept audit-4 finding of that language: still true, changed, or gone, with file and line.
3. List new findings in the same form.
4. For each finding: id, language, what a reader of that language expects, what the API does, evidence (file:line,
   probe output), ABI effect (none / additive / breaking), size, and a recommendation: fix in part 3, provisional on
   the freeze list, or backlog. No fix, no edit outside `/tmp/step5c3/`.
5. Plain language; facts first; no tool jargon.

**Output:** each agent writes a draft in `/tmp/step5c3/`; one file `docs/plans/review/step5c-part3-idioms.md` with
one section per language and a closing table of all findings (the second agent merges, or the host). The owner's
answers go into the ledger before the freeze list (L206). If the owner wants an independent read, the external
reviewer could run it instead (`/external-review`), at the cost of the five-hour usage window that the part's
review gate also needs; this scoping proposes the internal agents.

---

## 5. The ABI 1 freeze list (L187 D2; master 3.2)

L187: ABI 1 freezes the parser and the core edits (open, page, rotate, insert, remove, append, write, encrypt); the
long tail stays provisional; whatever a pypdf shim user could expect works and is frozen with tests (part 2's D2
list, `review/step5c-part2-implementation-report.md` "The D2 list … final"). This is the draft; the freeze-list agent
re-checks it after the idiom answers and gives it to the owner. Classes: **core** (L187's list and the handles and
reads it needs), **shim** (a `compat.pypdf` call of the D2 list needs it: `git grep` of each name in
`docling_pdf/compat/pypdf/`), **prov.** (provisional).

### 5.1 Inventory (83 C functions in `include/docling_pdf.h`)

C++, Python and Rust use the name after the prefix unless the row says otherwise (spec §11; `include/docling_pdf.hpp`,
`docling_pdf/_native.pyi`, `rust/docling-pdf/src/editor.rs`).

| # | C (`dpdf_editor_` / `dpdf_page_view_`) | C++ / Python / Rust | Class | Why |
|---|---|---|---|---|
| 1 | `editor_open` | `PdfEditor(source, EditorOptions)` / `PdfEditor(source, …)` / `PdfEditor::open` | core | open |
| 2 | `editor_create_empty` | `PdfEditor(EditorOptions)` / `PdfEditor()` / `PdfEditor::new` | core | open; also `PdfWriter()` |
| 3 | `editor_retain` | copy semantics / — / — | core | handle |
| 4 | `editor_release` | destructor / `close()` / `Drop` | core | handle |
| 5 | `editor_page_count` | `page_count` | core | every page-numbered call needs it |
| 6 | `editor_is_modified` | `is_modified` | core | write state (Q88) |
| 7 | `editor_page` | `page` | core | page |
| 8 | `editor_info` | `info` | core | the parser's `DocumentInfo`, same builder (Q88) |
| 9 | `editor_source` | `source` | core | write |
| 10 | `editor_to_bytes` | `to_bytes` | core | write |
| 11 | `editor_write_to_path` | `write_to_path` (Python also `write`) | core | write |
| 12 | `editor_remove_page` | `remove_page` | core | remove |
| 13 | `editor_rotate_page` | `rotate_page` | core | rotate |
| 14 | `editor_set_page_rotation` | `set_page_rotation` | core | rotate |
| 15 | `editor_insert_blank_page` | `insert_blank_page` | core | insert |
| 16 | `editor_insert_page` | `insert_page` | core | insert |
| 17 | `editor_add_page` | `add_page` | core | insert |
| 18 | `editor_append` | `append` | core | append |
| 19 | `editor_encrypt` | `encrypt` (Python also `allow_*`) | core | encrypt |
| 20 | `editor_remove_encryption` | `remove_encryption` | core | encrypt (Q88) |
| 21 | `editor_get_page` | `get_page` | core | page views, taken by insert and add |
| 22 | `editor_get_page_no` | `get_page_no` | core | page views |
| 23 | `page_view_page_no` | `page_no` | core | page views |
| 24 | `page_view_retain` | copy semantics / — / `Clone` | core | handle |
| 25 | `page_view_release` | destructor / — / `Drop` | core | handle |
| 26 | `page_views_release` (array) | inside the SDK / — / — | core | handle |
| 27 | `page_view_box` | `mediabox` `cropbox` `bleedbox` `trimbox` `artbox` | shim | page boxes |
| 28 | `page_view_rotation` | `rotation` | shim | page `rotation` |
| 29 | `page_view_user_unit` | `user_unit` | shim | page `user_unit` |
| 30 | `page_view_annotations` (JSON) | `annotations` | shim | page `annotations` |
| 31 | `editor_set_page_box` | `set_page_box` | shim | page edits |
| 32 | `editor_scale_page` | `scale_page` | shim | page edits |
| 33 | `editor_transform_page` | `transform_page` | shim | page edits |
| 34 | `editor_overlay_page` | `overlay_page` | shim | `merge_page` |
| 35 | `editor_transfer_page_rotation_to_content` | same | shim | page edits |
| 36 | `editor_add_metadata` | `add_metadata` | shim | writer edits |
| 37 | `editor_set_page_layout` | `set_page_layout` | shim | writer edits |
| 38 | `editor_set_page_label` | `set_page_label` | shim | writer edits |
| 39 | `editor_add_named_destination` | `add_named_destination` | shim | writer edits |
| 40 | `editor_add_outline_item` | `add_outline_item` | shim | `add_outline_item(parent=)` |
| 41 | `editor_move_outline_item` | `move_outline_item` | shim | the shim's outline parent |
| 42 | `editor_set_need_appearances_writer` | same | shim | writer edits |
| 43 | `editor_add_annotation` | `add_annotation` | shim | annotations |
| 44 | `editor_remove_annotations` | `remove_annotations` | shim | annotations |
| 45 | `editor_add_attachment` | `add_attachment` | shim | attachments |
| 46 | `editor_get_attachment` | `get_attachment` | shim | attachments |
| 47 | `editor_add_js` | `add_js` | shim | `add_js` |
| 48 | `editor_get_fields` (JSON) | `get_fields` | shim | form reads |
| 49 | `editor_has_form` | `has_form` | shim | form reads |
| 50 | `editor_has_xfa` | `has_xfa` | shim | form reads |
| 51 | `editor_get_pages_showing_field` | same | shim | form reads |
| 52 | `editor_get_object` (JSON) | `get_object` | prov. | raw object reads (L187) |
| 53 | `editor_trailer` (JSON) | `trailer` | prov. | raw (pypdf's `trailer` is a deferred gap, B104) |
| 54 | `editor_root_object` (JSON) | `root_object` | prov. | raw |
| 55 | `editor_set_output_options` | `set_output_options` | prov. | compression is a deferred gap (B104) |
| 56 | `editor_move_page` | `move_page` | prov. | not a pypdf call (Q88) |
| 57 | `editor_scale_page_to` | `scale_page_to` | prov. | not in the D2 list |
| 58 | `editor_duplicate_page` | `duplicate_page` | prov. | not in the D2 list (Q88) |
| 59 | `editor_draw_text` | `draw_text` | prov. | long tail |
| 60 | `editor_set_xmp_metadata` | `set_xmp_metadata` | prov. | long tail |
| 61 | `editor_set_xmp_metadata_text` | C++ / Rust `set_xmp_metadata_text`; Python's `set_xmp_metadata` takes text | prov. | long tail |
| 62 | `editor_set_page_mode` | `set_page_mode` | prov. | the `page_mode` setter is a deferred gap (B104) |
| 63 | `editor_set_open_destination` | same | prov. | long tail |
| 64 | `editor_remove_outline_item` | same | prov. | rare outline setter (L187) |
| 65 | `editor_clear_outline` | same | prov. | rare outline setter |
| 66 | `editor_update_outline_item` | same | prov. | rare outline setter |
| 67 | `editor_update_form_field_values` | same | prov. | pypdf's form fill is a deferred gap (B104); Q88 |
| 68 | `editor_flatten_annotations` | same | prov. | long tail |
| 69 | `editor_remove_form_field` | same | prov. | rare form setter |
| 70 | `editor_add_text_field` | same | prov. | rare form setter |
| 71 | `editor_add_checkbox` | same | prov. | rare form setter |
| 72 | `editor_add_choice_field` | same | prov. | rare form setter |
| 73 | `editor_add_radio_group` | same | prov. | rare form setter |
| 74 | `editor_add_signature_field` | same | prov. | rare form setter |
| 75 | `editor_update_form_field` | same | prov. | rare form setter |
| 76 | `editor_add_table_of_contents` | same | prov. | TOC (L187) |
| 77 | `editor_add_images` | `add_images` (Python also `add_image`, `from_images`) | prov. | image import (L187) |
| 78 | `editor_set_viewer_preferences` | same | prov. | long tail |
| 79 | `editor_add_link` | `add_link` (Python also `add_uri`) | prov. | long tail |
| 80 | `editor_remove_attachment` | same | prov. | attachments (L187) |
| 81 | `editor_remove_javascript` | same | prov. | scripts (L187) |
| 82 | `editor_has_form_on_page` | same | prov. | not in the D2 list |
| 83 | `page_view_annotation_table` | `annotation_table` | prov. | new in part 2; the parser's twin is frozen (Q88) |

Count: 26 core, 25 shim, 32 provisional. Python-only conveniences (`open`, `write`, `add_uri`, `remove_links`,
`get_form_text_fields`, `add_image`, `from_images`, `encrypt`'s `allow_*`, `"#rrggbb"`) are not ABI; they follow the
Python package's version.

### 5.2 The master's proposals for the frozen part (facts and cost; owner decisions, nothing lands without a go)

**(1) Int enums for the eight string enums** (`audit-4` C4, `audit-5` F3; no audit names them; this is the count
that gives eight kinds, 10 parameters):

| # | Parameter | Values (header) | Function class |
|---|---|---|---|
| 1 | `set_page_box(…, box)` | `"media"`, `"crop"`, `"bleed"`, `"trim"`, `"art"` (`:633`); the parser already has `DPDF_BOX_*` ints (`dpdf_page_box`) | shim |
| 2 | `set_page_layout(layout_or_null)` | `"/SinglePage"` … `"/TwoPageRight"` (`:691`) | shim |
| 3 | `set_page_label(…, style_or_null, …)` | `"/D"`, `"/R"`, `"/r"`, `"/A"`, `"/a"` (`:698`) | shim |
| 4 | `set_page_mode(mode_or_null)` | `"/UseNone"` … `"/UseAttachments"` (`:692`) | prov. |
| 5 | `set_output_options(…, object_streams, …)` | `"preserve"`, `"generate"`, `"disable"` (`:605`) | prov. |
| 6 | `add_table_of_contents` / `add_images` `page_size_name_or_null` | `"a3"`, `"a4"`, `"a5"`, `"letter"`, `"legal"`, any case (`:806`) | prov. |
| 7 | `dpdf_picture_t.colorspace` | `"gray"`, `"rgb"`, `"cmyk"` (`:822`) | prov. |
| 8 | `draw_text(…, font, …)` / `add_table_of_contents(…, font, …)` | the 14 standard font names (`:659,814`) | prov. |

Facts: only 1–3 sit in functions that would be frozen. The values of 2–4 are PDF names, written as-is. Cost of int
enums for all eight: C defines and parsing (~150 lines), a C++ `enum class`, a Python enum and a Rust enum each
(~80–100 lines per binding), `editor.tsv` rows and the four runners, `compat.pypdf` mapping its strings, spec §11:
about +700 / −200, breaking for C callers now (fine before the freeze). Options: (a) all eight; (b) only 1–3 (box can
reuse `DPDF_BOX_*`); (c) keep strings in C, freeze each closed value set (documented, a refused value is
`INVALID_ARGUMENT`, one row each), and let the idiom check decide on typed enums in C++, Python and Rust. Q84.

**(2) A size contract for the editor input structs** (`through-5b-api-audit` "Which API should v1 promise"):
`dpdf_outline_item_t` (`:729-742`, used by `add_outline_item` (shim) and `update_outline_item` (prov.)),
`dpdf_field_changes_t` (`:793-803`, `update_form_field`, prov.), `dpdf_picture_t` (`:827-840`, `add_images`,
prov.). Two already carry a `fields` bitmask (which members are read), not a size. Options: (a) a leading
`uint32_t struct_size` the caller sets to `sizeof`, checked by the library, so later versions can append members
(~60 lines; the C++ SDK, Python and Rust fill it inside; the C runner sets it); (b) freeze the layouts as they are
and add members only through new structs and functions; (c) leave all three provisional (only the outline struct is
in a frozen function). Q85.

**(3) A schema for the JSON reads** (`audit-4` C6): `get_fields` (shim), `page_view_annotations` (shim) and
`add_annotation`'s created JSON, `get_object` / `trailer` / `root_object` (prov.), and on `DocumentInfo` (the
parser's too, so frozen with the parser) `viewer_preferences` and `structure_tree`. A precedent exists:
`docs/api/schemas/pdf-dictionary.v1.schema.json` (the input dictionaries) with a `jsonschema` test
(`tests/test_unit_pdf_editor.py:1209-1220`, `jsonschema` is a dev dependency). Options: (a) one schema file per
frozen read (four: fields, annotations, viewer preferences, structure tree), each with a test validating the
conformance fixtures' output (~+500 lines); (b) document the shapes in spec tables only; (c) leave the JSON shapes
provisional and say so. Q86.

Where the approved proposals land (part 3, after the freeze-list stop, or 5d before 4.9) is Q87.

---

## 6. README (L209)

What part 3's planned changes would make untrue in `README.md`: **nothing found.** It never names `run_scaling`,
the engine, the load-time selection or the private export; it documents page selection per request (`:36-49`,
`:192-200`), which D4 keeps; the benchmark section (`:284-297`) names scripts, not `run_scaling`. The test and spec
commits do not touch what it states. The gate re-checks it (as part 2's gate did).

Watch: if the owner takes idiom fixes into part 3 (enum member case, P7; `to_bytes` returning bytes, P8), the README
examples using `dp.CellKind.word_cells`, `dp.TextMode.layout`, `PdfEditor(...)` change too; that agent fixes them.

Outside `README.md` (L209 does not cover them, but the port makes them wrong): `scripts/benchmarking/README.md:381-387`
("`run_scaling` drives the library's threaded engine (`src/engine/`)", and "the native `Parser`, which has no
memory-release setting", stale since part 1) is fixed in the port commit; `docs/performance_benchmarks/
python-binding-gate.md:19,69` is a frozen gate record naming `docling_threaded_renderer`: a dated note, not a
rewrite (Q79).

---

## 7. Gate

**No page-output change is allowed in part 3** (plan). The audit-1 parity run (`review/bench/audit-runtime/
parity.py`, with `parity_selfcheck.py` and `parity_summary.py`) is the proof: it runs the tip's Python module against
docling-parse 7.28.0 page by page, so any change the deletions caused in the load path, the engine base or the eager
render shows as a difference.

- **Setup** (as the part 1 and 2 gates; `/tmp` may be empty): a CPython 3.15 venv in `/tmp/step5c3/venv-parity` with
  docling-parse 7.28.0, docling-core 2.110.0, numpy and Pillow; the tip's package copied to `/tmp/step5c3/pkg-tip`
  (`rsync -a --exclude __pycache__ docling_pdf …`) with fresh binaries; `PYTHONPATH` to it, without `-I`.
- **Runs:** self-checks on the four pages part 2 used; regression `--mode render --threads 8 --decoded-images`;
  regression `--mode defaults --threads 4`; the bo767 sample `--mode render --threads 4`; the two class-4 documents
  with `DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`; `link_check.py`. About 20 minutes; not beside the suite.
- **Pass:** the part 2 gate's table exactly (`step5c-part2-implementation-report.md` "Gate"): the same row counts
  (e.g. regression char/word/line 8,988,360 / 1,604,971 / 305,404), audit-1's classes 1–5 with the same counts
  (156 + 32 XMP documents, 38 + 70 link rows, 4 class-3 pages, 2 class-4 pages, 43 + 28 rotation pages), part 2's
  mapped counts (153 + 219 pages' boxes, 33 + 2 outline points, 8,817 + 129 destination points and 11,361 + 562
  annotation rows with 0 defects, `crop` equal on 552 + 240 pages), and the same decoded-image class table (2,040
  equal, 14,937 in the six classes, 1,744 no old image, 18 size, 1 refused). Anything else goes to the owner.
- If Q82 (a) re-converts the stored references, the part report lists every changed file and the owner sees the list
  before that commit (plan, "Exit of every part"); the parity run itself is not affected (it compares live).

**Other baselines** (part 2 after the fix-up): pytest 2,601 / 2 / 4 of 2,607, expected to grow by the new tests only
(+3 conformance rows in the Python runner, +1 worker-exit test, the groundtruth unit cases); ctest 14/14 (the ported
C++ tests stay in it); C and C++ conformance 1,212 rows + 3, 0 failures; Python conformance 1,238 + 3; `cargo test`
27 on 1.100.1 and 1.75 (the Rust runner reads the TSV rows inside one test); pre-commit clean; bindgen byte-identical
(no header change in D4, tests or spec); 205 public `dpdf_*` + 1 private. One `windows-vm` session at the gate (SSH,
never computer use): MSVC build including the ported `run_scaling.exe` (cxxopts and the SDK under MSVC), ctest, the
worker-exit test, the touched Python tests. 5c has had no Windows run so far.

---

## 8. Commits, agents and size

Serial commits on `docling-pdf`; each commit builds and passes its own checks (build, ctest, the C and C++ runners,
`cargo test` when the header or Rust changes, the touched Python tests, pre-commit on the touched files). Each agent
stays under about 280k tokens. Builds in `/tmp/step5c3/build-<agent>/`; Python tests on a package copy through
`PYTHONPATH`, so two agents never swap binaries into `docling_pdf/` at once.

| Agent | Commits | Content | Needs |
|---|---|---|---|
| **1 — D4 port** | 1 `refactor(app)`: `run_scaling` on the C++ SDK (§1.1), CMake move, `scripts/benchmarking/README.md`, the report script and its test per Q79; 2 `docs(plans)`: the before/after comparison in the part report | §1.1 | Q79 |
| **2 — D4 deletions** | 3 `refactor(engine)`: the renderer engine and its result types, the load-time selection, the uncalled engine methods, the five C++ test ports and the probe (§1.2.1–1.2.3); 4 `refactor`: the editor methods, `page_storage::get` with the new snapshot, B26 (§1.2.3–1.2.5), Q80's items; 5 `docs(api)`: D6 (§1.3) and the report section | after 1 (deleting the engine breaks the old `run_scaling`) | Q80, Q83 |
| **3 — tests** | 6 `test(conformance)`: `shape_lines.pdf` and its rows; 7 `test(python)`: the worker-exit test (Q81); 8 `test(regression)`: the two cell columns in the converter and comparator (Q82), with the changed-file list shown to the owner before the commit | after 2 | Q81, Q82 |
| **4 — spec** | 9 `docs(api)`: §3's items | after 2; **at the same time as 3** | — |
| **5a / 5b — idiom check** | 10 `docs(plans)`: `step5c-part3-idioms.md` (C + C++; Python + Rust) | after 9; **5a and 5b at the same time** (read-only) | — |
| (owner stop) | the idiom answers in the ledger; any fix the owner puts in part 3 gets its own agent, briefed from the answers | | |
| **6 — freeze list** | 11 `docs(plans)`: `step5c-part3-freeze-list.md`: §5 re-checked against the tip and the idiom answers, with the proposals' facts and cost | after the idiom answers | — |
| (owner stop) | Q84–Q88; if proposals land in part 3, one or two agents (two or three commits each) | | |
| **7 — gate** | 12 `docs(plans)`: parity, full suite once, ctest, conformance, `cargo test`, bindgen, `windows-vm`, README check, the part report | last | — |

**Two at once:** 3 ∥ 4 (`tests/**` and `scripts/tools/` against `docs/api/spec.md`; agent 4 builds nothing) and 5a ∥
5b (read-only, drafts in `/tmp/step5c3/`). Not 1 ∥ 2 (order) and not 2 ∥ 3 (both rebuild the engine; 3's rows need
2's tree).

**Size (outside `docs/plans`, estimates):**

| Change | Added | Removed |
|---|---|---|
| `run_scaling` port, CMake, scripts README, report script and test (Q79 (a)) | ~350 | ~330 |
| Renderer engine, load-time selection, uncalled engine methods, test ports | ~150 | ~600 |
| Editor methods (+ `exported_image.h` if Q80), `page_storage::get` + snapshot, B26, D6 docs | ~60 | ~400 |
| Test gaps (fixture and rows, worker-exit test, converter and comparator) | ~250 | ~20 |
| Spec | ~300 | ~20 |
| **Total without the freeze proposals** | **~1,100** | **~1,370** |
| Freeze proposals if all land in part 3 (Q84 (a), Q85 (a), Q86 (a)) | ~1,300 | ~200 |

Part 1 added 1,861 lines; L208 splits at about twice that (3,722). Without the proposals part 3 adds about 0.6× part
1; with them about 1.3×. **One external review for part 3**, after the gate. If idiom fixes and the proposals together
pass 3,722 added lines, split at the seam: (1) D4, tests and spec; (2) idiom fixes and freeze proposals.

---

## 9. Backlog candidates (L42: not in scope unless introduced, exit-blocking or critical)

1. `static thread_local std::vector<QPDFObjGen> forms` (`stream.h:18`, part 1): a `thread_local` with a destructor on
   every parse worker; harmless with native TLS, the #357 pattern under MinGW. Introduced (part 1), not a bug on any
   shipped toolchain; a note, or a backlog row if the owner wants MinGW kept in mind.
2. The stale comment "A binding holds the pointer across a GIL release" (`docling_threaded_base.h:138-140`):
   pre-existing, cosmetic (`audit-2` §2.1).
3. `pdf_timings::KEY_DECODE_DOCUMENT` is never produced (pre-existing).
4. If Q80 keeps them: `populate_json_objects` with `json_page` / `json_annots` (`src/parse/config.h:36`,
   `page.h:165-167,306-321`): no setter anywhere (part 2 scoping C-3); pre-existing.
5. The load error text still says "from bytesio" and "key=1" (`docling_threaded_base.h:454,476,485`, kept code):
   audit-4 P10, an idiom-check input, not D4.

---

## 10. Open points for the owner (Q79 onward)

**Q79. `run_scaling` values with no public route.** Facts: L189 drops two flags. Three more things have no SDK route:
(1) the per-page `total_s` and `make_page_decoder_s` in its CSV (schema 2): the engine measures them, the C ABI does
not pass them (B58, after v1, L178); `run_performance_report.py` reads `timing_total_s` per page and compares it with
the stage sums; (2) `--glyph-bbox-cache-capacity` (default 65,536 = the library's default, so default runs do not
change); no benchmark script passes it; (3) the timing printout uses `is_static_key` and `format_tree_table` from the
internal timing header. Also: the frozen record `docs/performance_benchmarks/python-binding-gate.md` names the
renderer engine. Options: (a) port with `total_s` = the sum of the page's top-level steps (`decode_page`,
`create_word_cells`, `create_line_cells`, `render_page`) and `make_page_decoder_s` = 0, CSV schema 3 (so old and new
bundles are not mixed) with the report script and its test reading 3; drop the glyph-cache flag (a third lost flag);
keep the one internal timing header for formatting; a dated note in the frozen gate record; (b) bring B58's two
values forward as two new `TIMINGS` steps (a page-output change, which part 3 does not allow, and against L178's
"after v1") and add a glyph-cache render option in four languages; (c) keep the renderer engine for `run_scaling`
only (`audit-6e` option B, which L189 did not take). **Recommendation: (a).** The benchmark keeps its pages, modes and
stage columns; the two lost values stay B58's.

**Q80. Items next to D4's list.** Facts: (1) `src/edit/exported_image.h` (104 lines) is used only by the deleted
`page_images`; (2) `pdf_timings::get_decode_page_keys` (`pdf_timings.h:174,647`) has no caller and sits in
`audit-6e` §3's D4 table; (3) `pdf_decoder<DOCUMENT>::get_document_timings` (`document.h:59,195`) has one caller, an
off-by-default harness (`test_structure_concurrency.cpp:33`), and is in the same table; (4) `populate_json_objects`
and the page decoder's `json_page` / `json_annots` (`config.h:36`, `page.h:165-167,306-321`) have no setter; part 2's
scoping (C-3) said part 3 removes them, L189 does not list them. Options: (a) delete (1) and (2) with D4 (an orphan
of a listed deletion; a dead helper the owner saw in D4's table), keep (3) (it has a caller) and (4) (not in D4),
record (4) as backlog; (b) delete all four, each with its reason; (c) delete only L189's list, keep all four.
**Recommendation: (a).**

**Q81. The #357 worker-exit test.** Facts: the fault needs MinGW's emulated TLS; the Windows wheel is MSVC since 2e;
no build we ship can show the test failing; part 1 added a `thread_local` with a destructor on parse workers
(`stream.h:18`), harmless on MSVC. Options: (a) port 7.28.0's loop to the native API, run it on every platform (a
worker-exit smoke test, seconds) and once on `windows-vm`; the report says no build can show it failing; (b) keep it
win32-only, as 7.28.0; (c) (a) plus a MinGW build on `windows-vm` to show it fails (a toolchain we no longer support;
hours); (d) a source check that no `thread_local` object with a destructor exists in `src/` (fails today on
`stream.h:18`). **Recommendation: (a).**

**Q82. `rendering_mode` and text direction in the comparator.** Facts: the converted references drop both
(`groundtruth_page.py:20-24`; L140, L147: "nothing compares them"); the old files hold them (values −1…3, 1,359
right-to-left cells in audit-2's sample); the parity run already compares both against 7.28.0 live; Docling reads both.
Options: (a) the converter keeps the two columns (format 2, values copied, a shape change under L139), the comparator
compares them, the 1,021 converted records are rewritten locally and their list goes to the owner before the commit
(the dataset is published in 5d, so its shape is still free); (b) fixture rows only (all `Tr` modes and a right-to-left
run, four runners); (c) both; (d) no test; rely on the parity run. **Recommendation: (a)**: it closes the corpus gap
the audit found with data that already exists.

**Q83. D6's named owner and where it is written.** Facts: L189 (b) keeps the private export shipped, "documented as
an unsupported diagnostic with a named owner"; no owner is named today; the text goes in public files (spec, private
header, Python docstring). Options: (a) a role ("the docling-pdf maintainers", with the code area: render references,
`scripts/inspect_rendering.py`); (b) a named person (the owner's own git identity is the only personal name allowed
in tracked files); (c) a GitHub team or handle the owner gives. Where: the spec paragraph proposed in §1.3, the header
and the docstring. **Recommendation:** the owner's choice; (a) if no person should be named.

The next five are for the freeze-list stop (after the idiom check; plan order), listed now so they can be batched:

**Q84. String enums** (§5.2 (1)). Options (a) int enums for all eight; (b) only the three in frozen functions
(box, page layout, page label style); (c) keep strings, freeze each value set, typed enums in the bindings left to the
idiom check. **Recommendation: (c)**: the values are PDF names, a value set can grow without breaking, and it costs
no code; (b) if the owner wants C callers to get compile-time checks on the frozen calls.

**Q85. Size contract for the editor input structs** (§5.2 (2)). Options (a) `struct_size` first member in all three;
(b) freeze the layouts as they are; (c) all three provisional. **Recommendation: (a)**: about 60 lines now, and the
provisional structs can be frozen later without a second struct.

**Q86. Schema for the JSON reads** (§5.2 (3)). Options (a) four schema files with tests; (b) spec tables only; (c)
provisional. **Recommendation: (a)** for the frozen reads (fields, page annotations, viewer preferences, structure
tree), as the existing input schema does.

**Q87. Where approved freeze proposals land.** Options (a) part 3, before its gate and review; (b) 5d, before the
freeze (4.9). **Recommendation: (a)**: they are API changes, and 5c is the API completion step; part 3's review then
covers them.

**Q88. Borderline classes in the inventory** (§5.1). Facts and proposals: `is_modified`, `info`,
`remove_encryption`, `create_empty` proposed core (needed by the core calls or the same builder as the frozen parser);
`page_view_annotation_table` proposed provisional although the parser's twin table is frozen (one table, L195 (4),
L199: freezing both is the other choice); `update_form_field_values` provisional (pypdf's form fill is a deferred gap,
B104, but form filling is a common pypdf use); `move_page` and `duplicate_page` provisional (no pypdf call). Options:
accept the draft, or move any of these. **Recommendation:** accept the draft, except freeze
`page_view_annotation_table` with the parser's table (one table, one shape).

---

## 11. Probes run for this scoping

Read-only. No build and no run (`/tmp` was empty; a build takes about five minutes and nothing here needed a value
only a run gives). Commands, from the repo root:

| Probe | Command | Result |
|---|---|---|
| Callers of each D4 item | `git grep -nw <name> -- src include app tests rust/src docling_pdf scripts` for every name in §1.2 | §1.2's "Callers" columns |
| Editor methods with no outside caller | every `docling_editor::` method name grepped outside `src/engine/docling_editor.h` | only the seven of §1.2.3 among public methods (the rest are private helpers) |
| Engine calls of the C API | `grep -o "engine\.[a-z_]*" src/capi/docling_pdf.cpp` | no renderer, no load-time selection, no `scheduled_run` |
| `run_scaling` flags used by scripts | `git grep` of each flag over `scripts tests` | none passes `--do-sanitization`, `--keep-qpdf-warnings` or `--glyph-bbox-cache-capacity`; `-v WARNING` is passed |
| Editor inventory | the `DPDF_API` declarations of `include/docling_pdf.h` with `editor` or `page_view`, matched against `_native.pyi`, `docling_pdf.hpp` and `editor.rs` | 83 functions, §5.1 |
| Shim use | each native editor method name grepped in `docling_pdf/compat/pypdf/*.py` | §5.1's "shim" rows |
| String parameters | `const char*` parameters of the editor functions and the input structs | §5.2 (1) |

Not checked: the `run_scaling` before/after run (§1.1, agent 1); the exact `shape_lines` rows (agent 3); the §8.1
corner order on a rotated and a right-to-left page (agent 4); Windows; whether the build-tree `run_scaling.exe`
finds its assets without `DOCLING_PDF_RESOURCES` (agent 1).
