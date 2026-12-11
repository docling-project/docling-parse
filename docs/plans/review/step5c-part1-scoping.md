# Step 5c part 1 — engine fixes and small API: scoping

**Status:** scoping report for the implementation agents. Read-only work: no code changed, no build in the repo.
**Scope:** the plan's "Part 1 — engine fixes and small API" (`docs/plans/standalone-multilanguage-bindings.md`,
"Post-audit sequence: steps 5c and 5d"), nothing more. Ledger rows used: L42, L70, L139, L143, L184 (3), L188 (1)
and (3), L189, L190, L195 (1), (3), (6); backlog B32, B57, B74. The ledger wins over this report.
**Baseline (after 5b):** pytest 2,377 passed / 2 failed (the environment-dependent launcher-cache cases) /
13 skipped; ctest 14/14; C and C++ conformance 0 failures (1,021 rows); `cargo test` 27; 198 public `dpdf_*`
functions plus 1 private (`dpdf_private_page_render_export`).

Open points are questions for the owner in §9 (Q-1 … Q-11; the host numbers them Q57 onward). Where this report
proposes a shape, it is a proposal until the owner or the plan settles it.

---

## 0. Summary

- Part 1 has 7 plan rows; the D5 row splits into 10 items (§3.6). Each is listed below with its files per layer,
  its tests, its ABI effect and its output effect.
- Probes run for this scoping (in-tree module, small samples; §10) found three facts the plan does not state:
  1. **`/Rotate 180` cell boxes are inverted too** (both axes), not only 90 and 270. The same fix covers them. Q-4.
  2. **The engine's page-boundary filter reads the inverted box** (`src/parse/page_item_sanitators/page_dimension.h:140-181`
     runs after `rotate_contents()`). Sorting inside `rotate()` would change which cells straddling the page edge
     are kept on rotated pages. Sorting after the filter changes only the box columns. §3.2 recommends the second.
  3. **Image, widget and link boxes are already in order** on `/Rotate 90`, `180` and `270` (probe on
     `tests/conformance/content.pdf` turned by the editor). Only cells need the fix; the others get a check.
- Password probes confirm the D7 defect and give the external-writer fixtures: pypdf 6.21.1 (a dev dependency)
  writes AES-256 with SASLprep ("ﬁx" → "fix"), RC4/AES-128 with Latin-1 ("é" → `E9`), and, given bytes, raw
  UTF-8. The parser today fails the first two with the text password; the editor opens them.
- Form nesting in a sample of the corpus (117 regression and 20 bo767 documents, static walk of `/XObject`
  resources): at most 2 levels, no cycle. A depth cap far above that changes no corpus page.
- Proposed split: 2 serial agents, 13 checkpoint commits (§7). Error categories come before the caps.

---

## 1. Where the code is (shared by several rows)

| Layer | Files |
|---|---|
| Engine | `src/engine/docling_threaded_parser.h` (worker loop, page-error catch at `:141-147`), `src/engine/docling_threaded_results.h` (`page_task_result`), `src/engine/docling_threaded_base.h` (load `:431`, memory release `:887-900`), `src/engine/docling_editor.h` (`guarded` `:482-507`, `load_buffer` `:886-913`, `decode_finalized_page` `:1172`), `src/parse/config.h`, `src/parse/pdf_decoders/page.h` (`decode_page` `:287`, `rotate_contents` `:1384`), `src/parse/pdf_decoders/stream.h` (`do_form` `:2006`, `Do` dispatch `:2846-2870`), `src/parse/page_items/page_cell.h` (`rotate` `:245`), `src/parse/qpdf/load_error.h`, `src/parse/qpdf/page_integrity.h` |
| C ABI | `include/docling_pdf.h`; `src/capi/docling_pdf.cpp` (status maps `:92-110`, `editor_call` `:114`, structs `:139-265`, `guarded` `:586`, sources `:1199-1330`, parser `:1334-1435`, requests `:1441-1575`, `dpdf_run_next` `:1770-1831`, timings table `:698`, `:1966`, editor `:2508-2640`); `src/capi/pdf_password.h` (`input_passwords` `:135`). The export lists `src/capi/docling_pdf.exp`/`.map` use the `dpdf_*` wildcard: no edit needed |
| C++ SDK | `include/docling_pdf.hpp`: `ErrorCategory` and error types `:40-130`, `Source` `:1226-1290`, `Run::next` `:1371-1392`, `DecodeOptions` `:1449`, `Parser::set_options` `:~1577`, `Parser::create` `:1597`, `ParserOptions` `:1499`, `TimingTable` `:543`, `EditorOptions` `:1609`, `PdfEditor::source`/`to_bytes` `:1742-1757` |
| Python | `src/python/native.cpp` (`ErrorCategory` `:717`, error classes `:813`, `Source` `:1144`, `page_count` `:1173`, decode-option macros `:1215-1236`, `PageRequest` `:1238-1258`, `Parser` `:1262`, editor `:1340-1370`, timings `:906`); `docling_pdf/__init__.py` (exports); `docling_pdf/_native.pyi` (regenerate: `uv run python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi` with CPython 3.15, as `checks.yml:75-80` checks) |
| Rust | `rust/docling-pdf-sys/src/bindings.rs` (regenerate with `rust/docling-pdf-sys/bindgen.sh`: bindgen 0.66.1 of Ubuntu 24.04, in an arm64 `ubuntu:noble` container, then `git diff` as the drift check); `rust/docling-pdf/src/error.rs`, `run.rs` (`Source` `:13-100`, `ParserOptions` `:147`, `Parser::new` `:181`, `DecodeOptions` `:275`, `PageRequest::to_c` `:393`), `editor.rs` (`EditorOptions` `:14`, `open` `:426`, `source`/`to_bytes` `:485-503`), `page.rs` (`TimingTable` `:625`), `lib.rs` (`abi_version` `:103`). MSRV 1.75 (CI runs `cargo +1.75 test`) |
| Conformance | `tests/conformance/slice.tsv`, `editor.tsv`, `editor4f.tsv`, `make_fixtures.py`; runners `tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`, `tests/test_unit_native_conformance.py`, `rust/docling-pdf/tests/conformance.rs` |
| Spec | `docs/api/spec.md` §1.3 (errors), §2 (library), §4 (source), §5 (parser), §6.1 (decode options, the "not exposed" list at `:559-561`), §6.2 (run states `:583`), §8.1, §8.6 (timings), §10 (verbs), §11 (editor) |
| Parity | `docs/plans/review/bench/audit-runtime/parity.py`, `parity_summary.py`, `parity_selfcheck.py`, `run_all.sh` |
| CI | `.github/workflows/checks.yml:99` lists every native ctest target by name: a new test executable must be added there |

Build and test commands (from the 5b reports and `checks.yml`; every build in a fresh directory under `/tmp`):
- Native: `cmake -S . -B /tmp/<dir>/build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_C_API=ON -DCMAKE_DISABLE_FIND_PACKAGE_Python=ON -DCMAKE_DISABLE_FIND_PACKAGE_Python3=ON`,
  then `cmake --build … --target threaded_cancellation worker_containment resource_lookup locale_numeric page_finalization docling_pdf c_consumer sdk_conformance run_lifecycle font_init_concurrency` and `ctest --test-dir … --output-on-failure`.
- Rust: `PATH="$HOME/.rustup/toolchains/1.100.1-aarch64-apple-darwin/bin:$PATH" DOCLING_PDF_LIB_DIR=<build-native> DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources cargo test --manifest-path rust/Cargo.toml --locked`.
- Python: rebuild the in-tree module (`uv sync --frozen`, or the 5b way), then
  `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest <files> -p no:cacheprovider`.
- Hooks before each commit: `UV_NO_SYNC=1 uv run --no-sync pre-commit run --all-files`.

---

## 2. The page-error categories first (master 3.3; the D5 item "page-error categories instead of unknown")

This item is the base for the caps and the form guard, so it is described first.

**Today.** A page error is always `UNKNOWN`: the worker catches `std::exception` and keeps only the message
(`docling_threaded_parser.h:141-147`); `dpdf_run_next` sets `DPDF_ERR_UNKNOWN` (`docling_pdf.cpp:1810`). The
editor's page path already classifies (`docling_editor.h:482-507`): `QPDFExc` by its qpdf code,
`missing_page_object_error` as `DAMAGED`, anything else (including `std::bad_alloc`) as `UNKNOWN`. Probe:
`tests/conformance/damaged_page.pdf` page 2 fails with `missing_page_object_error` ("… which is not in the
file …"), reported today as `UnknownError`.

**Change.**
- Engine: one classifier, shared by the worker and the editor's `guarded`, for example
  `pdflib::page_error_category(std::exception_ptr)` next to `load_error.h`: `QPDFExc` → `load_error::category_of`;
  `missing_page_object_error` → `DAMAGED`; `std::bad_alloc` → `INTERNAL` (spec: "including out of memory"); the
  new over-cap error (§3.3) → the new category (Q-1); the new form-recursion error (§3.1) → Q-2; anything else →
  `UNKNOWN`. `page_task_result` gains `std::string error_category`. `UNKNOWN` stays for causes nobody classifies.
- C ABI: `dpdf_run_next` maps `result.error_category` with `status_of_load_category` (extended for the new
  category); the page number stays. `editor_call` gets the same categories through `guarded`.
- C++, Python, Rust: no mapping code changes (they map by code); the spec text "a stored page error is an
  `UnknownError`" (§1.3, §6.2 `:583`, §10 `page_error` row) changes.
- Also in this commit: `dpdf_run_next`'s OK-with-error (D5 item 4, Q-6), since it is the same function.

**Tests.** "One page per error category" (plan): `damaged` from `damaged_page.pdf` page 2 (the existing
`page_error` row changes from `unknown` to `damaged`, all four runners); `over_limit` from the caps (§3.3); the
form-cycle category from §3.1. Categories with no natural fixture (`internal` from out of memory, `unsupported`
from a qpdf "unsupported" error on a content stream, if one can be made) get one native white-box case of the
classifier (a `docling_pdf_core` test, or a case in an existing white-box test such as `worker_containment`).
The implementer should first try to make a real `unsupported` page (a content stream with a filter qpdf does not
implement); if qpdf only warns, the classifier case is enough.

**ABI.** No new function. The category values a page error can carry widen (additive in meaning). With Q-1, one
new code.

**Output.** Allowed: "error categories in place of unknown" (L190). The parity corpus has no page errors (audit-1
§2.2), so parity is unaffected.

---

## 3. The plan rows

### 3.1 Form XObject recursion guard: self, cycle, depth (L188 (1); L42 critical)

**Today.** `do_form` (`stream.h:2006-2140`) has no depth counter and no "forms being drawn" set. A form that
draws itself (the 640-byte F0 file, `review/audit-5-decisions-hardening-agents-md.md` §3.4 P11), two forms that
draw each other (P12, 797 bytes) and a chain of 200 or more nested forms (P13) kill the process with a stack
overflow on macOS worker threads (512 KiB stacks; 100 levels pass, 200 fail). 7.28.0 crashes the same way (P14).

**Change (engine only).**
- In `do_form`, before the nested decode: a `thread_local` stack of the object identities (`QPDFObjGen` of
  `xobj.get_stream()`) of the forms being drawn on this thread, pushed and popped by an RAII scope (the
  `nesting_scope` pattern, `stream.h:71-90`). `thread_local` covers every path that ends in `do_form`: page
  content, forms inside Type 3 glyph procedures (`:2195`), soft-mask groups (`:2440-2460`) and tiling cells,
  and the editor's page decode on the caller's thread.
- A form already on the stack (self or cycle) throws a new `pdflib::form_recursion_error` (or two error types,
  per Q-2). A stack deeper than the cap throws too. The page fails with an error; the process lives (plan).
- Note for the owner: the Type 3 and tiling guards skip quietly (they draw nothing and log a warning); the form
  guard fails the whole page, as the plan and L188 (1) say. This is the plan's choice, not reopened here.

**Depth cap: Q-2.** Facts: the macOS worker stack runs out between 100 and 200 levels (≈ 2.6 KiB per level);
Linux's 8 MiB default stack moves that limit to some thousands, so 7.28.0 on Linux parses chains that a cap
would now fail; the corpus sample has at most 2 levels. Proposal: 32, with the frame size measured once (the
implementer runs the deep-chain fixture at the cap on a macOS worker and on Linux).

**Tests (plan: C++ tests and once through Python).**
- Fixtures: `form_self.pdf` (F0: one page, `/Fm0 Do`, the form `/Fm0` draws `/Fm0`), `form_cycle.pdf` (A draws B,
  B draws A), and a deep chain of cap + 1 forms. Make them with `tests/pdf_builder.py` in `make_fixtures.py`
  (committed, a few hundred bytes each) or build them in the test; the deep chain is best built in the test from
  the cap so it follows the value. The original generator was a scratch script of audit 5; its PDFs are
  described there (§3.4) and are not in the repo.
- C++: one case per fixture through the public SDK (`Parser`, a run, `PageResult::page()` throws the category's
  type; the process lives; the page after it still arrives). Put the cases in `test_sdk_conformance.cpp`'s extra
  checks, or in a new `tests/cpp/test_form_recursion.cpp` (then add it to `CMakeLists.txt` and to
  `checks.yml:99`). Without the guard, self and cycle crash the test; the deep chain at cap + 1 decodes and the
  assertion fails; so each case fails without the guard (plan).
- Python: one test that runs the three cases in a child process (`subprocess`), so a regression kills the child,
  not pytest, and checks the page error class and that the child exits 0. Also the editor's `page(1)` of
  `form_self.pdf` raises the category's error.

**ABI.** None (the category: Q-2).

**Output.** Allowed: "pages that crashed on form recursion now fail with an error" (L188 (1), L42). Expected
parity effect: none (no corpus page nests forms beyond 2 in the sample; the parity run checks all).

### 3.2 Axis box on rotated pages (L195 (6); B74)

**Today.** `page_item<PAGE_CELL>::rotate` (`page_cell.h:245-279`) turns the two box corners without re-sorting
them; the clip box is re-sorted (`:268-279`), widgets and links are re-sorted in their `rotate`
(`page_widget.h:77-78`, `page_hyperlink.h:63`). Probe on five rotated regression documents (18 `/Rotate 90`
pages): 39,613 of 39,613 char boxes, 3,284 of 9,850 word and 552 of 5,036 line boxes are inverted, and every
inverted box differs from the bounds of its four corners; every ordered one equals them. Probe on
`content.pdf` turned to 90, 180 and 270 by the editor: the char boxes are inverted at all three angles (at 180 on
both axes); image boxes (placement and visible), widget and link boxes are in order at all three.

**The page-boundary filter.** `decode_page` calls `rotate_contents()` and then
`sanitize(page_cells, page_boundary)` (`page.h:~343-355`). The filter
(`page_item_sanitators/page_dimension.h:140-181`) keeps a cell when `x0 ≥ left`, `y0 ≥ bottom`, `x1 ≤ right`,
`y1 ≤ top`. With an inverted axis this tests "overlaps the page" instead of "inside the page" on that axis. So:
- **Sorting inside `rotate()`** (audit-6c option A as written) can drop cells that straddle the page edge on
  rotated pages, cells 7.28.0 kept. That is a change in the cell rows, not in the allowed box columns. Probe: 0
  straddling chars in 24,015 chars on the rotated pages of the sample.
- **Sorting after the filter** (recommended): one loop over `page_cells` right after the boundary sanitize in
  `decode_page`, swapping `x0`/`x1` and `y0`/`y1` where inverted. Words and lines are built after
  `decode_page` and take their box from the corners (`cells.h:1436-1442`) or from the sorted char box, so every
  public `x0…y1` is in order. The cell sets cannot change. The filter's "overlap" reading on rotated pages is a
  pre-existing quirk: backlog candidate 1 (§8).
- Nothing else in the engine reads the cell box after the rotation: `text(LAYOUT)` re-sorts
  (`src/edit/text_layout.h:218-219`), `intersects` recomputes from the corners (`page_storage.h:345-350`), word
  and line merging uses the corners.

**Tests.**
- A new verb `axis_box` (page, table) in all four runners: every row has `x0 ≤ x1`, `y0 ≤ y1`, and the box equals
  the min and max of its four corners (exact; the probe shows exact equality). Rows: `slice.pdf` page 2
  (`/Rotate 90`) for `char`, `word`, `line` (the plan's check row). The verb also checks `images`, `widgets`
  and `hyperlinks` for order (they have no corner columns), on a page that has them.
- A `/Rotate 270` case in C++ (plan). Simplest: a new fixture `rotated.pdf` from `make_fixtures.py`: content.pdf's
  page 1 (text, an image, a widget, a link) three times at `/Rotate 90`, `180`, `270`, so the 270 case and the
  image, widget and link checks have one source. With Q-4 = yes, the 180 page gets a row too.
- The check fails without the fix (the slice.pdf page 2 chars are inverted today).

**ABI.** None. Spec §8.1: "the axis-aligned box … in the page frame" becomes "the min and max of the four
corners". The full §8.1 text on corner order and baseline edge is part 3's.

**Output.** Allowed: "the axis-box columns on `/Rotate 90` and `270` pages" (L195 (6)). `/Rotate 180`: Q-4.

### 3.3 `max_num_lines` and `max_num_bitmaps` (L188 (3), D17; closes B32)

**Today.** `decode_config::max_num_lines`/`max_num_bitmaps` (`config.h:29-30`, `-1` = no cap) are read by no
decoder and exposed nowhere (spec `:561`).

**Change.**
- Engine: at the end of `pdf_decoder<PAGE>::decode_page`, after the sanitize steps, so the counts are the table
  row counts the caller would see: if `max_num_lines >= 0` and the shape rows exceed it, or `max_num_bitmaps >= 0`
  and the image rows exceed it, throw a new `pdflib::page_limit_error` naming the cap and the count. One check
  point covers the parser and the editor's `page(n)`. With `keep_shapes` (or `keep_bitmaps`) off there are no
  rows, so the cap never trips; the spec says so. A check at the end costs the full decode of an over-cap page;
  that is fine for a cap that only has to fail the page (L188 forbids turning it into a work limit).
- What a "line" is: Q-3. Proposal: one SHAPES row (one subpath), the row the old `lines` resource became.
- C ABI: `dpdf_request_set_max_num_lines(dpdf_request_t*, int32_t max, dpdf_error_t**)` and
  `dpdf_request_set_max_num_bitmaps(…)`: `-1` no cap (the default), `≥ 0` the cap, below `-1` `INVALID_ARGUMENT`.
  They write `dpdf_request::config` (`docling_pdf.cpp:203`); `decode_config_of` copies them.
- C++: `DecodeOptions::max_num_lines`, `max_num_bitmaps` as `std::optional<int>` (default `nullopt`), applied in
  `Parser::set_options`.
- Python: keyword-only `max_num_lines: int | None = None`, `max_num_bitmaps: int | None = None` in the three
  `PageRequest` factories and the editor's `page()` options (the macros at `native.cpp:1215-1236`; the
  aggregate initialiser is positional, so keep the field order).
- Rust: `DecodeOptions { max_num_lines: Option<u32>, max_num_bitmaps: Option<u32> }` (`None` default), in
  `PageRequest::to_c`.
- The over-cap category: Q-1.

**Tests (plan: per language; the check removed must fail them).** Rows in `slice.tsv`, all four runners:
`content.pdf` page 1 has one shape row and two image rows (§10 of `slice.tsv`): `rows 1 shapes max_num_lines=1`
→ 1 (at the cap, passes); a page-error row with `max_num_lines=0` → the new category; `rows 1 images
max_num_bitmaps=2` → 2; `max_num_bitmaps=1` → the new category; `select_error … max_num_lines=-2` →
`invalid_argument`. The `page_error` verb assumes the failing page is the last one requested
(spec §10); request page 1 alone. Default output unchanged: the parity run.

**ABI.** Additive: 2 functions. **Output.** None by default.

### 3.4 `release_native_memory_every_n_pages` as a parser option (L184 (3), L195 (1), D14)

**Today.** `decode_config::release_native_memory_every_n_pages` (`config.h:78`) is read only by
`maybe_release_native_memory` (`docling_threaded_base.h:887-900`) from the **engine's** config, the one given at
construction; `dpdf_parser` passes `decode_config{}` (`docling_pdf.cpp:180-184`), so it is 0 for every user. The
count is per engine and runs across runs: after each page, `processed % n == 0` releases (glibc `malloc_trim(0)`,
macOS `malloc_zone_pressure_relief`, Windows `HeapCompact`; process-wide, `native_memory.h`).

**Change.**
- C ABI: the value reaches `dpdf_parser`'s engine config. Shape: Q-5. Proposal: a third parameter of
  `dpdf_parser_create(int32_t threads, int32_t max_pending_results, int32_t release_native_memory_every_n_pages,
  dpdf_parser_t**, dpdf_error_t**)`, `< 0` `INVALID_ARGUMENT`, 0 off (L195 (1): "next to threads").
- C++: `ParserOptions::release_native_memory_every_n_pages = 0`. Python:
  `Parser(threads=4, max_pending_results=32, release_native_memory_every_n_pages=0)`. Rust: `ParserOptions`
  field, `Default` 0.
- Spec §5 row; §1.4 (it is process-wide, what each platform does); remove it from §6.1's "not exposed" list
  (`:560`). After B57 (§3.7), one sentence on what it gains.

**Tests.**
- Per language (conformance rows): `parser_create 1 1 -1` → `invalid_argument`; `parser_create 1 1 0` and
  `1 1 2` → `ok`; a run row with the option set (a new verb, or `run_order` with a third argument) gives the same
  pages as with 0.
- One native test through the public API that counts the release calls: none at 0, `floor(pages / n)` at `n`.
  Proposal: `maybe_release_native_memory` logs one INFO record ("released native memory after N pages"); the
  test sets `dpdf_set_log_level(DPDF_LOG_INFO)` and a log callback, runs `pages.pdf` (5 pages) on a fresh parser
  at 0, 1, 2 and 5, and counts those records. A value that is validated but not passed on gives 0 records and
  fails. No new export is needed. The message is not a contract; the test matches its prefix.

**ABI.** With the proposal: one signature change (not additive; allowed while `DPDF_ABI_VERSION` is 0).
**Output.** None (default 0).

### 3.5 `key` → `step` in the timings API (L195 (3), D16)

**Change.** The TIMINGS column name `"key"` → `"step"` (`docling_pdf.cpp:698`; rename the internal `timing_row`
field too, so a search is clean); C++ `TimingTable::step()` (`hpp:547`); Python `TimingTable.step()`,
`Timing.step` (`native.cpp:906`, the stub); Rust `TimingTable { step, seconds }` (`page.rs:625`); spec §8.6
(`key` row and "summed per key"); `slice.tsv:175` (`timings * key` → `timings * step`); the runners' `has_timing`
helpers (`c_consumer.c:1753`, `test_sdk_conformance.cpp:1011`, `conformance.rs:2279`), the Python runner and
tests (`test_unit_native_conformance.py:251-252, 1995`, `test_regression_editor_parity.py:125`), and the live
scripts `scripts/benchmarking/run_performance_benchmarking.py:522` and `run_performance_analysis.py:443`. The
`/Info` table's `key` stays (`docling_pdf.cpp:727`). The engine's internal `pdf_timings::KEY_*` names stay (not
public). The audit probes under `docs/plans/review/bench/` are evidence of past runs and stay as they are.

**Tests.** The conformance rows use `step`; a search of the four bindings (header, `docling_pdf.cpp`, `hpp`,
`native.cpp`, the stub, `rust/docling-pdf/src`) finds no timings `key`.

**ABI.** A column name (not a symbol). **Output.** Allowed: "the timings name `step`" (L195 (3)).

### 3.6 The D5 fix list (L190), item by item

**(1) One password preparation in `Source`.** Today the parser and `dpdf_page_count` pass the password
unchanged (`docling_pdf.cpp:1148-1164`, `:1351-1379`); the editor prepares it (`password_candidates` `:1236-1257`,
`input_passwords` in `pdf_password.h:135`) and tries the candidates on a wrong-password error
(`docling_editor.h:886-913`). Probes (§10): with pypdf-written fixtures, the parser fails AES-256 "ﬁx" (pypdf
wrote SASLprep "fix") and RC4-128 "é" (pypdf wrote Latin-1), which the editor opens.
- Change: compute the candidates once when the source is made (`set_password`), keep them in `dpdf_source`; text
  that is not UTF-8 becomes `INVALID_ARGUMENT` there (today: only at an editor open). `dpdf_parser_load`,
  `dpdf_page_count`, `dpdf_editor_open` and `dpdf_editor_append` try them in order, the next only after a
  `PASSWORD` error, as the editor does. The engine's `load_document_from_buffer` gets the editor's `alternatives`
  parameter and loop. Bytes passwords and editor-returned sources stay one exact candidate.
- ASCII passwords: one candidate, the same bytes as today (SASLprep leaves printable ASCII unchanged; text it
  refuses is used unprepared). Non-ASCII text: SASLprep first, then Latin-1, then the raw UTF-8 that the parser
  used so far. So every file the parser opened still opens; more open now.
- Spec §4's last paragraph (`:462-468`) becomes one rule for every consumer.
- Tests: a round trip in Python, C++ and Rust: `encrypt(user_password="ﬁx")` (AES-256) → `to_bytes` → parser load
  and `page_count` with the text password, and with `b"fix"`. External-writer fixtures, committed via
  `make_fixtures.py` with pypdf 6.21.1 (it needs `cryptography` for AES, present in the dev environment):
  `password_aes256.pdf` (text "ﬁx", pypdf applies SASLprep), `password_rc4.pdf` (text "é", pypdf writes Latin-1),
  `password_raw.pdf` (AES-256, pypdf given the UTF-8 bytes of "ﬁx": the raw fallback). Rows
  `page_count_source` and `load_error` with the text password → 1 and `ok`, all four runners. The qpdf command
  line can cross-check the raw case (it writes AES-256 passwords without SASLprep), but it is the same library as
  our own writer, so pypdf is the external writer.

**(2) Page-error categories.** §2.

**(3) A library version accessor.** Proposal: `DPDF_API const char* dpdf_version(void)` (a static UTF-8 string,
the CMake `PROJECT_VERSION`, `CMakeLists.txt:4`, passed as a compile definition to `docling_pdf.cpp`); like
`dpdf_abi_version`, it cannot fail, so spec §1.3's list of status-less functions grows. C++
`docling_pdf::version()` (`std::string_view`); Python `docling_pdf.__version__` (lazy, from the native
`version()`), Rust `docling_pdf::version() -> &'static str`. Tests: a `version` verb in all four runners
(expected `8.0.0`, the value in `CMakeLists.txt`, `pyproject.toml:3` and `rust/Cargo.toml:6`), and one Python
check that `__version__` equals `importlib.metadata.version("docling-pdf")`. Note: a release bump then edits four
places (backlog candidate 2).

**(4) `dpdf_run_next`'s OK-with-error.** Q-6. Proposal: document it in the header comment of `dpdf_run_next`
(and keep spec §1.3/§6.2 consistent): on `DPDF_RUN_PAGE_ERROR` the status is `OK` and `*err` is a new error the
caller releases. The C++ and Rust SDKs already handle it.

**(5) The `sys.maxsize` range end.** `PageRequest.range(doc, first, last)` takes `int` (int32) in the binding
(`native.cpp:1251-1257`), so `sys.maxsize` raises `TypeError`. Change: take `last` as `std::int64_t` and clamp it to
`INT32_MAX` before the C++ call ("a last beyond the document is clipped"); `first` stays int32. Test: Python
`PageRequest.range(doc, 1, sys.maxsize)` gives every page. C++ and Rust keep `int`/`i32`.

**(6) C++ `Source::from_file` and an embedded NUL.** `from_file` passes `utf8_path.c_str()`
(`hpp:1238`, `:1260`), so `"a.pdf\0x"` opens `a.pdf`. Change: refuse a path with a NUL (`InvalidArgumentError`),
as `write_to_path` does (`hpp:1763`). Test: C++, a NUL path is refused (the existing fixture path plus `"\0x"`).
Rust (`lib.rs:122-134`) and Python already refuse.

**(7) One source constructor per form.** Today C has four (`dpdf_source_from_file`/`_from_bytes` with a C-string
password, and the `_with_password` pair with a typed one); C++ and Rust mirror the pair; Python folds them.
Proposal (Q-7): C keeps `dpdf_source_from_file(const char* utf8_path, int32_t password_kind, const uint8_t*
password_or_null, size_t password_size, dpdf_source_t**, dpdf_error_t**)` and the bytes form, the kind and size
ignored when the password is NULL; the C-string pair goes. C++ `Source::from_file(path, std::optional<Password> =
{})` and `from_bytes(bytes, std::optional<Password> = {})`. Rust `Source::from_file(path, Option<Password<'_>>)`
and `from_bytes(data, Option<Password<'_>>)`; the `_with_password` names go. Python unchanged. Every caller in the
runners, tests and SDKs moves (`hpp:1232-1275`, `run.rs:42-100`, `c_consumer.c`, `conformance.rs`, the spec §4
table). This commit also carries item (6), since both edit the same C++ constructors.

**(8) The never-produced `CANCELLED` and Rust `Closed`.** `DPDF_ERR_CANCELLED` (23) is "reserved: a cancelled run
ends quietly" (spec §1.3), yet has a class in C++, Python and Rust; Rust `ErrorKind::Closed` is never produced
(ownership; the C ABI never returns 22). Proposal (Q-8): remove `DPDF_ERR_CANCELLED` from the header (leave 23
unused), C++ `ErrorCategory::cancelled`/`CancelledError` (`hpp:50, 87, 127`), Python `ErrorCategory.cancelled`
and `CancelledError` (`native.cpp:717, 813`, `__init__.py:10, 108`, the stub), Rust `ErrorKind::Cancelled` and
`ErrorKind::Closed` (`error.rs:32-34, 54-55`); the runners' name maps (`c_consumer.c:211-212`,
`test_sdk_conformance.cpp:165, 185`, `conformance.rs:170-171`); spec §1.3 table. C++ and Python `ClosedError`
stay (they are produced by closed wrappers). `ErrorKind` is `#[non_exhaustive]`, so a code 22 or 23 maps to
`Internal`. Test: the build; a search finds no `CANCELLED`/`CancelledError`/`ErrorKind::Closed` outside the
run-state names.

**(9) `dpdf_editor_open`'s three bare booleans.** `dpdf_editor_open(src, strict, read_only,
preserve_page_labels, …)` (`h:527`). Proposal (Q-9): a flags word,
`dpdf_editor_open(const dpdf_source_t*, uint32_t flags, dpdf_editor_t**, dpdf_error_t**)` with
`DPDF_EDITOR_STRICT 0x1u`, `DPDF_EDITOR_READ_ONLY 0x2u`, `DPDF_EDITOR_PRESERVE_PAGE_LABELS 0x4u` (the default set
is `DPDF_EDITOR_PRESERVE_PAGE_LABELS`, so `flags` reads as what it does) and an unknown bit
`INVALID_ARGUMENT`; `dpdf_editor_create_empty(uint32_t flags, …)` the same (only the page-label bit applies).
C++ `EditorOptions`, Rust `EditorOptions` and Python keywords stay as they are; only their C calls change. The
other bare booleans of the editor (`remove_page`, `overlay_page`, `set_output_options`) stay (L190: the other
idiom findings stay). Test: the `editor_open` rows (`editor.tsv:15-17`) in four runners, plus one row with an
unknown bit → `invalid_argument`.

**(10) `source()` / `to_bytes()` with the output password.** Today C and Rust `to_bytes` return a `Source`
(bytes plus the output user password); C++ returns a byte column, Python a memoryview, both without the password;
`source()` returns a `Source` with the password in all four. Proposal (Q-10): `source()` is the interchange value
(bytes and the output password) in all four; `to_bytes()` is the serialization (bytes only): Rust's `to_bytes`
returns bytes (a byte type that borrows the written buffer, or `Vec<u8>`); C keeps returning a source handle, its
only owned-bytes type, documented as "use `dpdf_source_bytes`"; C++ and Python stay. Spec §11 and the Rust
docs say which carries the password. Test: in C++, Python and Rust, an encrypted editor's `source()` loads in a
`Parser` without a password given, and `to_bytes()` needs the password.

**(11) Positional page numbers on Python editor calls.** Not in part 1: it lands with the one Python editor in
part 2 (plan).

### 3.7 B57: memory release measured on Linux (L184 (3); B57)

A measurement, no test. It runs through the public option (§3.4), not `run_scaling`'s flag.

- **Where:** the arm64 Linux container `docker run --platform linux/arm64 quay.io/centos/centos:stream10`,
  glibc's allocator. Build the wheel inside it from a `git archive` copy of the part-1 tip (repo mounted read-only
  or copied): the CI recipe `checks.yml:121-141` (`dnf` packages, CRB and EPEL, `pip wheel --no-build-isolation`)
  works there with `USE_SYSTEM_DEPS=ON`; the bundled externals are closer to the PyPI wheel. Either measures
  glibc's trim; the report names which one was used.
- **Documents:** the longest bo767 documents (page counts from the audit-1 environment): `1593260.pdf` (2,227
  pages), `1781090.pdf` (1,537), `2216123.pdf` (1,120), `2048697.pdf` (1,026). Mount the dataset read-only
  (`~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/…/pdf`).
- **Runs:** one fresh child process per (document, n, mode, repetition); n ∈ {0, 128 (Docling's value), 16};
  modes: parse-only with Docling's content options, and Docling's default path (renderable, eager
  `RenderConfig(scale=1)`); threads 4; 3 repetitions. One parser per document, `PageRequest.all`, each page
  dropped after its cells are read.
- **Metrics:** peak resident (`ru_maxrss`), resident size every 64 pages from `/proc/self/status` (`VmRSS`), the
  resident size at the end and after `unload`, wall time (the cost of the trims).
- **Output:** a short report `review/step5c-part1-b57-memory.md` with the table and a one-line reading; the
  driver script under `review/bench/step5c-b57/` (no local paths). Then the spec sentence of §3.4 says what the
  option gains on Linux. The default stays 0 (L195 (1)); a gain does not change it without the owner.

---

## 4. The parity run (the gate of the part)

**What `parity.py` gains (the axis-box check, plan).** In `new_page_record`, for the char, word and line tables:
count the rows whose `(x0, y0, x1, y1)` is not exactly `(min(r_x*), min(r_y*), max(r_x*), max(r_y*))`, and the
rows with `x0 > x1` or `y0 > y1`; store them as `rec["axis_box"]`. `compare_page` writes `out["axis_box"]` only
when a count is not 0 (7.28.0 has no such columns, so this checks the new side only). `parity_summary.py` prints
one line: pages and rows with an axis-box defect, per table. `parity_selfcheck.py` gains one perturbation (swap
`x0` and `x1` of one row) that the check must catch. Optional and cheap: the same order check on image, widget
and link boxes. Every existing comparison stays.

**How to run it.** As audit-1 §1 and `run_all.sh` step `parity`:
1. A venv (CPython 3.15) with `docling-parse==7.28.0` (the PyPI wheel), `docling-core==2.110.0`, numpy, Pillow,
   and the new wheel built from the part-1 tip out of tree (`git archive <tip> | tar -x -C /tmp/<dir>`, then the
   wheel build of audit-1 §1(b)), installed with `--no-deps`. The audit-1 environment under `/tmp` may still exist;
   do not rely on it.
2. The three runs: regression corpus `--mode render --threads 8`, regression `--mode defaults --threads 4`, the
   bo767 sample (`bo767-parity.txt`) `--mode render --threads 4`; then `parity_summary.py` on each; the two pages
   docling-core's 20 MB guard refuses, again with `DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`; `link_check.py`
   for the link class. About 15 minutes in all.
3. Pass: only audit-1's classes 1, 2, 4 and 5 (XMP text, link URIs through the URL type, the docling-core guard
   pages, `geometry.rotation`), and 0 axis-box defects. Before the fix the check reports about 106,774 char rows
   on the corpus's `/Rotate 90`/`270` pages (audit-6c §2.4); run it once on the pre-fix tip on the rotated
   documents to show it fires.

**Expected changes in what parity compares:** none. It compares quad corners, image placement boxes, widget and
link boxes (all unchanged), the page errors (none on the corpus), and no timings.

---

## 5. ABI summary

| Change | Functions | Other | Additive? |
|---|---|---|---|
| Page-error categories | — | page errors carry `DAMAGED`, `UNSUPPORTED`, `IO`, `INTERNAL`, the new category, `UNKNOWN` | yes (meaning) |
| New category (Q-1) | — | `DPDF_ERR_OVER_LIMIT 6` (proposal); C++ `over_limit`/`OverLimitError`, Python `ErrorCategory.over_limit`/`OverLimitError`, Rust `ErrorKind::OverLimit` | yes |
| Caps | `+dpdf_request_set_max_num_lines`, `+dpdf_request_set_max_num_bitmaps` | `DecodeOptions` fields in C++, Python, Rust | yes |
| Memory option (Q-5) | `dpdf_parser_create` gains a parameter | `ParserOptions` fields | no (signature) |
| `step` | — | TIMINGS column `key` → `step` | no (name) |
| Version | `+dpdf_version` | — | yes |
| Source constructors (Q-7) | `dpdf_source_from_file`, `_from_bytes` take the typed password; `−dpdf_source_from_file_with_password`, `−dpdf_source_from_bytes_with_password` | C++ and Rust constructors fold | no |
| `CANCELLED`, `Closed` (Q-8) | — | `−DPDF_ERR_CANCELLED`; C++, Python, Rust names go | no |
| Editor open (Q-9) | `dpdf_editor_open`, `dpdf_editor_create_empty` take `uint32_t flags` | `+DPDF_EDITOR_*` | no |
| `source()`/`to_bytes()` (Q-10) | none in C | Rust `to_bytes` return type | no (Rust) |
| `dpdf_run_next` (Q-6) | none with the proposal | header comment | yes |

Count with the proposals: 198 − 2 + 3 = **199 public `dpdf_*` functions plus 1 private**. `DPDF_ABI_VERSION`
stays 0 (unfrozen); the removals and signature changes are allowed until the ABI 1 freeze. No public struct
changes.

---

## 6. Output changes

**Allowed (plan list):** the axis-box columns on `/Rotate 90` and `270` pages; pages that crashed on form
recursion now fail with an error; error categories in place of "unknown" (the `page_error` row reads `damaged`);
the timings name `step`.

**Behaviour changes approved by L190 but not page output:** the parser and `page_count` open files whose text
password needs SASLprep or Latin-1 (more files open; none that opened stops opening); `CancelledError` and Rust
`Closed` go; the editor-open and source-constructor signatures change.

**Differences for the owner** (L139/L143: no agent accepts these):
1. **`/Rotate 180` cell boxes** are inverted too and the fix turns them (Q-4). The corpus has one 180 page, with no
   text.
2. **Form chains deeper than the cap** that 7.28.0 parsed on Linux (8 MiB stacks) now fail with an error (Q-2).
   None in the sample (max 2 levels).
3. **A text password that is not UTF-8** (C and C++ only; Python and Rust cannot make one) is refused when the
   `Source` is made; the parser used to pass it on unchanged.
4. **An out-of-memory page error from the editor's `page(n)`** reads `INTERNAL`, not `UNKNOWN` (the shared
   classifier). This is inside "categories instead of unknown"; listed because it changes a category the editor
   already reported.
5. If the implementer sorts the box inside `rotate()` instead of after the boundary filter (§3.2), cells that
   straddle the page edge on rotated pages would be dropped. Not expected with the recommended placement; any
   such row the parity run shows goes to the owner.

---

## 7. Commit split and agents

Serial commits on `docling-pdf`, each green on its own checks (build, the touched ctest, C and C++ conformance,
`cargo test`, the touched Python files; bindings and stubs regenerated in the commit that changes the header or
the binding). Error categories before the caps (plan).

**Agent 1 — engine and options (commits 1–7).**
1. `fix(engine)`: page-error categories (§2), the shared classifier, `dpdf_run_next`'s documentation (Q-6); the
   `damaged` row; the classifier white-box case.
2. `refactor(api)`: drop `CANCELLED` and Rust `Closed` (§3.6 (8)).
3. `fix(engine)`: the form XObject recursion guard (§3.1), its fixtures, the C++ cases and the Python child-process
   test.
4. `feat(api)`: `max_num_lines` and `max_num_bitmaps` with the new category (§3.3, Q-1, Q-3), four languages; closes
   B32.
5. `fix(engine)`: the axis box (§3.2), the `rotated.pdf` fixture, the `axis_box` verb in four runners, the 270 case;
   closes B74.
6. `feat(api)`: `release_native_memory_every_n_pages` (§3.4), four languages, the counting test.
7. `test(parity)`: the axis-box check in `parity.py`, its summary line and self-check; one run on the rotated
   documents (before and after commit 5) to show the check works.

**Agent 2 — API clean-ups, measurement, gate (commits 8–13).**
8. `fix(api)`: one password preparation in `Source` (§3.6 (1)), the pypdf fixtures, the round trip.
9. `refactor(api)`: one source constructor per form and the C++ NUL path (§3.6 (6), (7)).
10. `refactor(api)`: the editor-open flags (§3.6 (9)) and `source()`/`to_bytes()` (§3.6 (10)).
11. `feat(api)`: `dpdf_version` and `__version__` (§3.6 (3)); the `sys.maxsize` range end (§3.6 (5)).
12. `refactor(api)`: `key` → `step` (§3.5).
13. `docs`: the B57 measurement (§3.7) and the option's spec sentence; the full parity run on the tip (§4); the
    bindgen drift check; ctest, C and C++ conformance, `cargo test`, the touched Python tests; the part report
    `review/step5c-part1-implementation-report.md`; the ledger closures (B32, B57, B74) as the host directs.

**Why two agents.** Every commit but 3, 5 and 7 touches all four bindings, the four runners and the spec; the
files are large (`docling_pdf.cpp` 4,102 lines, `docling_pdf.hpp` 2,396, `native.cpp` 1,848, the runners
2,000–3,250 each, `spec.md` 1,303). One agent with targeted reads could do it, but 13 commits with builds, a
container session and a 15-minute parity run would likely exhaust one context. The seam above splits at the
engine boundary: agent 1 owns everything that can change page output, so its tip is the one parity must clear;
agent 2's changes are API shapes that do not touch the decoder. The full parity run sits at the end of agent 2,
on the part's tip (the exit rule); agent 1 runs the rotated-documents subset only. If the owner wants fewer
stops, agent 2 can start as soon as agent 1's commit 7 is in; no question in §9 blocks agent 1's commits 2, 3
(apart from its category), 5 (apart from 180) and 7.

**Size.** The plan's "about 2 weeks" fits: commits 1, 4, 8 and 9 are the largest (four languages each); 2, 5, 6,
11 and 12 are mechanical; B57 is one container session plus a page of writing.

---

## 8. Backlog candidates (not in scope, L42)

1. **Rotated-page boundary filter** (pre-existing, upstream): `page_dimension.h:140-181` tests the unsorted box,
   so on `/Rotate 90`/`180`/`270` pages a cell that straddles the page edge on an inverted axis is kept, where an
   unrotated page drops it. 0 such chars in the sample.
2. **The version in four places** (introduced with the Rust crate; pre-existing for CMake and pyproject):
   `CMakeLists.txt:4`, `pyproject.toml:3`, `rust/Cargo.toml:6`, and with §3.6 (3) a conformance row; semantic
   release runs with `version_source = "tag_only"`, so none moves on its own. The Python metadata check catches a
   drift between two of them.
3. **The Type 3 and tiling guards skip quietly while the form guard fails the page** (introduced by this part, by
   the plan's choice): a later owner decision may want one rule.
4. Seen in probes, already in part 2's scope (no new entry): the public `docling_pdf.PdfEditor` refuses a
   `dp.Source` (`TypeError`); the native editor's page numbers are keyword-only.

---

## 9. Questions for the owner (the host numbers them Q57 onward)

**Q-1. The over-cap category: name and code.** Facts: L188 (3) wants a page-error category of its own; codes 6–9
are free in the load/page group (1–5). Options: (a) `DPDF_ERR_OVER_LIMIT 6` (`over_limit`, `OverLimitError`,
`ErrorKind::OverLimit`), also for the post-v1 limits B88–B93; (b) a cap-specific name (`DPDF_ERR_CAP_EXCEEDED`).
**Recommendation: (a).**

**Q-2. The form recursion guard: depth cap and categories.** Facts: §3.1; the macOS worker stack fails between
100 and 200 levels; Linux's default stack allows thousands, so 7.28.0 on Linux parses chains a cap would fail;
the corpus sample has at most 2 levels. Options for the cap: (a) 32; (b) 64; (c) measure the frame and take half
the macOS limit. Options for the category: (i) self and cycle `DAMAGED` (the file is malformed), depth over the
cap `OVER_LIMIT` (Q-1); (ii) all `DAMAGED`; (iii) all `OVER_LIMIT`. **Recommendation: (a) 32 and (i).**

**Q-3. What `max_num_lines` counts.** Facts: L188 says "shape lines, the vector segments"; the old `lines` resource
became today's SHAPES table, one row per subpath; `shape_lines()` is a different query. Options: (a) SHAPES rows;
(b) segments (sum of points − 1 over the rows); (c) `shape_lines()` rows. **Recommendation: (a)**, documented as
"shape rows (subpaths)".

**Q-4. `/Rotate 180` boxes.** Facts: §3.2; inverted on both axes; the fix is angle-independent; the plan and its
allowed list name 90 and 270 only, because the corpus's one 180 page has no text. Options: (a) fix all three
angles, widen the allowed change to 180, add a 180 row; (b) fix 90 and 270 only (extra code to skip 180).
**Recommendation: (a).**

**Q-5. The C shape of the memory option.** Facts: L195 (1) says "next to `threads`"; ABI 0 is unfrozen; D9's
direction is one constructor per form. Options: (a) a third parameter of `dpdf_parser_create`; (b) a new
`dpdf_parser_create_with_options(const dpdf_parser_options_t*, …)` (a struct, so it needs the size contract part 3
discusses); (c) a setter allowed before the first load. **Recommendation: (a).**

**Q-6. `dpdf_run_next`'s OK-with-error.** Facts: L190 says "changed or documented in the header"; a page error is
`OK` with `state == DPDF_RUN_PAGE_ERROR` and `*err` set; both SDKs rely on it. Options: (a) document it in the
header; (b) return the page error's category with `state == DPDF_RUN_PAGE_ERROR` (a C caller that stops on any
non-OK status then stops at the first bad page). **Recommendation: (a).**

**Q-7. Source constructors.** Facts: §3.6 (7). Options: (a) C keeps the typed pair under the plain names, C++ and
Rust take an optional typed password; (b) the same, but C++ also keeps a `std::optional<std::string>` overload
for text (two per form in C++). **Recommendation: (a).**

**Q-8. `CANCELLED` and Rust `Closed`.** Facts: L190 names them without saying the fix. Options: (a) remove them in
all four, code 23 stays unused; (b) keep them, documented as reserved. **Recommendation: (a).**

**Q-9. `dpdf_editor_open`'s booleans.** Options: (a) a `uint32_t flags` word with `DPDF_EDITOR_*` bits (also for
`dpdf_editor_create_empty`); (b) an options handle like `dpdf_request_t` with setters; (c) an options struct
(needs part 3's size contract). **Recommendation: (a).**

**Q-10. `source()` and `to_bytes()`.** Facts: §3.6 (10). Options: (a) `source()` = bytes and the output password,
`to_bytes()` = bytes only, in all four (Rust's `to_bytes` changes type; C keeps its source handle as the bytes
container); (b) `to_bytes()` returns a `Source` in all four. **Recommendation: (a).**

**Q-11. Are the differences for the owner in §6 accepted?** Items 1 (with Q-4), 2 (with Q-2), 3 and 4.
**Recommendation: accept 3 and 4 as part of L190; decide 1 and 2 with Q-4 and Q-2.**

---

## 10. Probes run for this scoping

All against the in-tree module (`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, `.venv` CPython 3.15),
scripts in `/tmp`, removed afterwards; no build, no repo write.

| Probe | Input | Result |
|---|---|---|
| Passwords | pypdf 6.21.1 writes one page encrypted with "ﬁx", "é", "Ä€" under AES-256, AES-256-R5, RC4-128, AES-128 | parser/`page_count` fail AES "ﬁx" (pypdf: SASLprep) and RC4/AES-128 "é" (pypdf: Latin-1) with the text password; open with the prepared bytes. pypdf given bytes writes them unprepared. qpdf 12.4.2's command line writes AES-256 "ﬁx" as raw UTF-8 (opens with the text today) |
| Axis box, corpus | 6 regression documents with rotated pages (18 `/Rotate 90` pages) | chars 39,613/39,613 inverted, words 3,284/9,850, lines 552/5,036; every inverted box ≠ corner bounds, every ordered one = corner bounds; 5 images, 39,307 shapes in order |
| Axis box, angles | `content.pdf` page 1 turned to 90/180/270 by the editor | chars inverted at all three (180: both axes); images (placement and visible), widgets, links in order |
| Straddling cells | 5 rotated documents | 0 of 24,015 chars on rotated pages extend outside the page |
| Form depth | static `/XObject` walk, every 4th regression document (117) and 20 bo767 documents | max depth 2; no cycle |
| Damaged page | `tests/conformance/damaged_page.pdf` | page 2: `missing_page_object_error`, reported as `UnknownError` |

Not checked: Linux and Windows behaviour of the guard and the trim (agent work and B57); the frame size per form
level (Q-2, measured by the implementer); whether qpdf can raise an "unsupported" error on a page (§2).
