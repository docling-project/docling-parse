# Step 5c part 1 — implementation report

Plan: `review/step5c-part1-scoping.md` §7, with the owner's answers L204 and L205 (they win over the scoping).

## Part 1 summary

**Range** `c1ed750..115dfeb` (plus this report's commit). Part 1 commits:

| Commit | What it does |
|---|---|
| `bd21652` (1) | page errors carry their category (`DAMAGED`, `IO`, `INTERNAL`, …), one classifier for parser and editor |
| `f7b9c24` (2) | the never-produced `CANCELLED` and Rust `Closed` removed |
| `459e6d0` (3) | form XObject guard (self, cycle → `DAMAGED`; deeper than 32 → new `DPDF_ERR_OVER_LIMIT` = 6) |
| `d7c8d2c` (4) | `max_num_lines` / `max_num_bitmaps` per-request caps (over → `OVER_LIMIT`); closes B32 |
| `eaf4a99` (5) | the cell axis box on `/Rotate` 90/180/270 pages is the bounds of its corners; closes B74 |
| `29c8cd0` (6) | `release_native_memory_every_n_pages` as a public parser option (default 0) |
| `d24d1bf` (7) | parity: the axis-box check |
| `8d41028` (8) | one password preparation in `Source` (SASLprep, Latin-1, raw UTF-8 candidates) |
| `801cc81` (9) | one source constructor per form (the `_with_password` pair gone) |
| `2f0ba93` (10) | editor-open flags word; `to_bytes()` bytes only |
| `a02fb15` (11) | `dpdf_version` / `__version__`; the `sys.maxsize` range end |
| `72bf8b6` (12) | timings `key` → `step` |
| `9b2fe6d` | B57 memory measurement on Linux |
| `68f7f2c`, `115dfeb` | the spec sentence on the memory option; the README's page-error comment (L209) |

The report commits `60ef95e`, `cf7e571`, `2f779e3`, `e7daf05` and the host's plan commits sit in the same range.

**ABI:** 198 public `dpdf_*` + 1 private before, **199 + 1 now** (+2 caps, −2 `_with_password`, +1 `dpdf_version`;
four signatures changed); status `+DPDF_ERR_OVER_LIMIT 6`, `−DPDF_ERR_CANCELLED`; `DPDF_ABI_VERSION` stays 0.

**B57:** on Linux (glibc) the option lowered the peak by 7–16 % and the memory held at the end of the run by a
third to four fifths (after `unload` by up to nine tenths) on the one heavy document (n = 128 to 16), under 10 %
peak change on the other three, at most a few percent of wall time, same pages.

**Gate:** parity on 6,465 pages shows only audit-1's classes 1–5 with audit-1's counts; bindgen byte-identical;
pytest 2,451 / 2 / 4 of 2,457 (the 2 known launcher-cache failures), ctest 14/14, C and C++ 1,080 rows 0 failures,
`cargo test` 27 (1.100.1 and 1.75), pre-commit clean.

**All backlog candidates (L42):**
1. Rotated-page boundary filter reads the turned box (pre-existing, upstream; agent 1).
2. Legacy `pdf_errors` categories lack `internal` / `over_limit` (introduced; part 2's editor work; agent 1).
3. Type 3 and tiling guards skip quietly while the form guard fails the page (introduced by the plan's choice; agent 1).
4. No `UNSUPPORTED` page error can come from a content stream: qpdf only warns (upstream, informational; agent 1).
5. The legacy `pdf_compat` path passes passwords to the engine directly, outside `Source`, so it gets no
   candidates (pre-existing, not checked; agent 2a).
6. The two launcher-cache tests in `test_unit_performance_report.py` fail locally (pre-existing, environment;
   agent 2b, gate).
7. CentOS Stream 10's `libutf8proc.pc` says 2.5.0 for package 2.7.0, so the system-library build fails at configure
   (pre-existing, packaging; B57).
8. A widget whose `/Rect` is stored inverted keeps the inverted box, as in 7.28.0 (pre-existing, upstream; gate;
   normalising it is an output change, the owner's call).

## Agent 1 (commits 1–5; 6 and 7 handed over)

The host capped each agent's context, so agent 1 stopped after commit 5. Commits 6 and 7 are for the next agent
(see "Hand-over" below). Builds and scratch under `/tmp/step5c1/`; macOS arm64, Apple clang, the in-tree `.venv`
(CPython 3.15), Rust 1.100.1 (and 1.75 once, the MSRV).

### Commits

| # | Hash | What it does |
|---|---|---|
| 1 | `bd21652` | `fix(engine)`: page errors carry their category. One classifier, `pdflib::page_error_category` (new `src/parse/qpdf/page_error.h`), for the parser's workers and the editor's `guarded()`: a qpdf error by its code, a missing page object `DAMAGED`, `std::bad_alloc` `INTERNAL` (new `load_error::INTERNAL`), anything else `UNKNOWN`. `page_task_result` gains `error_category`; `dpdf_run_next` maps it. Header comment on `dpdf_run_next` documents the OK-with-error of `DPDF_RUN_PAGE_ERROR` (L204 (1)). Spec §1.3, §6.2, §10 text |
| 2 | `f7b9c24` | `refactor(api)`: `DPDF_ERR_CANCELLED` removed (code 23 stays unused, a comment in the header says so); C++ `ErrorCategory::cancelled`/`CancelledError`, Python `ErrorCategory.cancelled`/`CancelledError` (and its export), Rust `ErrorKind::Cancelled` and `ErrorKind::Closed` removed; C++ and Python `ClosedError` stay (L204 (3)). Bindings and stub regenerated; runners' name maps; spec table |
| 3 | `459e6d0` | `fix(engine)`: the form XObject guard. `do_form` keeps a `thread_local` stack of the forms being drawn (`QPDFObjGen`): a form already on it fails the page `DAMAGED`, a 33rd nested form `OVER_LIMIT` (cap 32, L205 (2)). The error is a new `pdflib::page_error` (a `std::exception`, not a `runtime_error`, so the per-operator recovery in `execute_operator` does not swallow it); the tiling-cell and soft-mask catches rethrow it, so the page fails wherever the form is drawn. **The new category `DPDF_ERR_OVER_LIMIT` = 6 lands here**, with its first producer, in all four languages (L205 (1)) |
| 4 | `d7c8d2c` | `feat(api)`: `max_num_lines` (SHAPES rows, "shape rows (subpaths)", L205 (3)) and `max_num_bitmaps` (IMAGES rows). Check at the end of `decode_page` (so parser and editor), a page over a cap is a page error `OVER_LIMIT`. C `dpdf_request_set_max_num_lines`/`_max_num_bitmaps` (-1 no cap, below -1 `INVALID_ARGUMENT`); C++ `std::optional<int>`, Python `int \| None` keyword-only (factories and editor `page()`), Rust `Option<u32>`. Closes B32 (ledger closure is the host's) |
| 5 | `eaf4a99` | `fix(engine)`: the cell axis box on `/Rotate` 90, 180, 270 pages. After the page-boundary filter (scoping §3.2 risk), on a rotated page each cell's `x0…y1` becomes the bounds of its four corners. New verb `axis_box`, fixture `rotated.pdf`. Closes B74 (host) |

Every commit: build, ctest 14/14, C and C++ conformance 0 failures, `cargo test` 27 passed, the touched Python
files, `pre-commit run --files <changed>` clean, privacy scan of the staged diff clean, signed off as the configured
user with the Co-Authored-By trailer.

### What ran (final state, `eaf4a99`)

- ctest 14/14 (no new ctest target; `checks.yml` needs no edit).
- C runner (`c_consumer`, also the comma-locale run) and C++ runner (`sdk_conformance`): **1,059 rows, 0 failures**
  (baseline 1,021: +3 form rows and +4 editor form rows in commit 3, +7 slice and +2 editor cap rows in commit 4, +22
  axis-box/geometry rows in commit 5).
- `cargo test` (1.100.1): 27 passed; `cargo +1.75 test`: 27 passed.
- Python (touched files only, no full suite): `test_unit_native_conformance.py` (1,043 cases at commit 1, more with each commit's rows), all pass; the new
  `test_unit_form_recursion.py` 3 passed; also run and green: `test_unit_page_count.py`, `test_unit_load_failure_reason.py`,
  `test_unit_native_editor.py`, `test_unit_damaged_content_streams.py`, `test_unit_form_streaming.py`,
  `test_unit_patterns.py`, `test_unit_pattern_replay.py`, the soft-mask, transparency and Type 3 tests,
  `test_unit_rotated_cell_contraction.py`, `test_unit_page_geometry_boxes.py`.
- Bindings regenerated with bindgen 0.66.1 in an arm64 `ubuntu:noble` container (`--memory 2g`, removed); commit 1's
  header change (a comment) left `bindings.rs` byte-identical (drift check). Stubs regenerated with nanobind stubgen
  (CPython 3.15); each stub diff was only the intended names.

### Each new test fails without its change (shown in the build dir, then restored)

| Commit | Revert | Result |
|---|---|---|
| 1 | `dpdf_run_next` back to `DPDF_ERR_UNKNOWN`; classifier without the `bad_alloc` case | C and C++ runners 1 failure each (the `damaged_page.pdf page_error` row); `worker_containment` fails ("out of memory") |
| 3 | both guard checks disabled | `c_consumer`, its locale run and `sdk_conformance` die of a bus error (stack overflow); `test_unit_form_recursion.py` 3 failed (children exit with signal -10, the deep chain exits 1: page 2 has no error) |
| 4 | the cap check returns false | C and C++ runners 5 failures each; `cargo test` conformance fails |
| 5 | the rotated-page loop disabled | C runner 4 failures, C++ runner 212 (per-row checks) |

Commit 2 has no test of its own (a removal): the build of all four bindings and a search find no `CANCELLED`,
`CancelledError`, `ErrorKind::Cancelled` or `ErrorKind::Closed` outside the run-state names.

An `unsupported` page error has no natural producer: a content stream with an unknown filter (`/FooDecode`,
`/JBIG2Decode`, `/DCTDecode`) only makes qpdf log "errors while decoding content stream", and the page decodes empty.
So `unsupported` (and `io`, `internal`) are covered by the classifier case in `worker_containment` (scoping §2 allows it).

### Parity subset (the rotated documents only)

The axis-box check for commit 7 (`parity.py` `axis_box_defects`, a summary line, a self-check perturbation; see
hand-over) was run on the 23 regression documents with a `/Rotate` page (223 pages, 38 rotated: 29 at 90, 8 at
270, 1 at 180), `--mode render --threads 4`, docling-parse 7.28.0 (PyPI) against docling-pdf in one CPython 3.15 venv.
The self-check passes with 11 perturbations caught (8 before; +3 axis-box swaps).

| docling-pdf | axis box (new side) | every compared table (char, word, line, shapes, images, image px, widgets, links, shape lines, connected bounds, marked, intersects, geometry, render, crop, render ×2) |
|---|---|---|
| `d7c8d2c` (before commit 5) | **30 pages**; char 106,774 inverted and 106,774 not the corner bounds; word 4,048; line 785 (= audit-6c §2.4: 103,473 + 3,301 chars, 4,031 + 17 words, 782 + 3 lines) | equal, except audit-1 classes 1 (XMP, 8 documents), 2 (link URIs, 8 rows on 3 pages of 1 document) and 5 (rotation) |
| `eaf4a99` (commit 5) | **0 pages** | the same: equal except classes 1, 2, 5 |

So the box change touches only the box columns, and no cell, word or line row (corners, text, fonts, flags) moves.

### ABI changes

- Public `dpdf_*` functions: 198 → **200** (+`dpdf_request_set_max_num_lines`, +`dpdf_request_set_max_num_bitmaps`),
  plus 1 private (`dpdf_private_page_render_export`): 201 exported `_dpdf_` symbols. `check_exports` passes.
- Status codes: `+DPDF_ERR_OVER_LIMIT 6`; `−DPDF_ERR_CANCELLED` (23 unused). Page errors now carry `DAMAGED`,
  `UNSUPPORTED`, `IO`, `OVER_LIMIT`, `INTERNAL` or `UNKNOWN`.
- C++ `ErrorCategory::over_limit`/`OverLimitError`, `DecodeOptions::max_num_lines`/`max_num_bitmaps` (between
  `keep_image_bytes` and `eager`; the Python aggregate initialiser follows that order); `cancelled`/`CancelledError` gone.
- Python `ErrorCategory.over_limit`/`OverLimitError` (exported from `docling_pdf`); `cancelled`/`CancelledError` gone.
- Rust `ErrorKind::OverLimit`, `DecodeOptions::max_num_lines`/`max_num_bitmaps: Option<u32>` (a value above
  `i32::MAX` is passed as `i32::MAX`); `ErrorKind::Cancelled` and `ErrorKind::Closed` gone (22 and 23 map to `Internal`).
- `DPDF_ABI_VERSION` stays 0. No public struct changed.

### Output differences

All within the accepted list (plan allowed changes, L205 (6)):
- `damaged_page.pdf` page 2 reads `damaged`, not `unknown` (categories instead of unknown).
- Form self, cycle and deeper-than-32 chains fail their page (`DAMAGED`, `DAMAGED`, `OVER_LIMIT`) instead of crashing.
- The cell axis box on rotated pages (90, 180, 270) is now in order. **For the host to confirm:** the fix is
  "the box becomes the bounds of the four corners", not a plain swap. A swap alone leaves 180 and 270 boxes one ulp
  (1e-13) off the corners (12 of 33 chars on `rotated.pdf`'s 270 page, 2 at 180), which fails the plan's own check
  ("the box equals the corner bounds", exact) and would show as parity axis-box defects. On 90 pages the two give
  the same values. Only the box columns of rotated pages change; it is the value 7.28.0's Python showed
  (`to_bounding_box` from the corners). Unrotated pages are untouched (the loop runs only when `/Rotate` is not 0).
- **For the host to confirm:** the editor's `guarded()` now classifies with the shared classifier on every editor
  call, not only `page(n)`: an out-of-memory failure of any editor call reads `INTERNAL` (was `UNKNOWN`). The owner
  accepted it for the page error (L205 (6) item 4); the other calls follow from the scoping's "one classifier".
- No other difference was seen.

### Notes and small deviations

- `OVER_LIMIT` came in commit 3, not 4: the form guard's depth case is its first producer, and the caps commit reuses it.
- The `page_error` verb (four runners, spec §10) now applies the row's decode options to both requests and requests page
  1 alone when page 1 is the failing page; the existing row is unchanged.
- The Rust runner treats a cap below 0 as unrepresentable (`Option<u32>`), so the two `-2` rows do not apply to Rust,
  as for `page_boundary=trim`.
- The legacy Python `pdf_errors.PdfEditErrorCategory` has no `internal` or `over_limit`; `docling_pdf.PdfEditor` maps
  them to `UNKNOWN` (its existing fallback). Left for part 2's one Python editor.
- The guard's cap (32) was not re-measured on Linux; audit 5 measured 100 levels passing on a macOS worker (512 KiB
  stack), and the macOS worker runs the 32-level page of `form_deep.pdf` in every runner.

### Backlog candidates (L42)

1. Rotated-page boundary filter reads the turned box (pre-existing, upstream; scoping §8 item 1): on a rotated page a
   cell straddling the page edge on an inverted axis is kept where an unrotated page drops it. Unchanged here (the box
   is re-derived after the filter on purpose).
2. The legacy `pdf_errors` categories lack `internal`/`over_limit` (introduced by this part; part 2's editor work).
3. The Type 3 and tiling guards skip quietly while the form guard fails the page (introduced by the plan's choice;
   scoping §8 item 3).
4. No `UNSUPPORTED` page error can be produced through a content stream: qpdf only warns on a filter it does not
   implement (upstream; informational).

## Hand-over (for the agent doing commits 6 and 7)

**State.** Branch `docling-pdf` at `eaf4a99`, tree clean apart from this report's commit. Nothing pushed.
The in-tree `docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals**
(built 2026-12-07, before 5c), so they are stale against the source: swap fresh ones in before any Python test, and
restore the originals at the end (copies in `/tmp/step5c1/orig/`).

**Build dir, reusable.** `/tmp/step5c1/build`: one tree with the Python module, the C API and the threaded tests
(`cmake -S . -B /tmp/step5c1/build -DCMAKE_BUILD_TYPE=Release -DPython_EXECUTABLE=$PWD/.venv/bin/python
-Dnanobind_DIR=<nanobind cmake dir> -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_C_API=ON`; the first
build took 5 minutes, incremental ones under a minute). `/tmp/step5c1/check.sh build|ctest|rows|cargo|swap|py <files>`
does: incremental build; ctest (serially: `c_consumer` and its locale run write the same file, so `ctest -j` fails
`write_path`); the C/C++ row counts; `cargo test` (target `/tmp/step5c1/cargo-target`); swap (copies the two binaries
into `docling_pdf/`, rewrites the rpath to `@loader_path`, re-signs ad hoc); pytest. Stubs:
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi`
after a swap. Bindgen: `/tmp/step5c1/bindgen.sh` pipes the header and `bindgen.sh` into a container named
`step5c1-bindgen` (removed; recreate with `docker run -d --name step5c1-bindgen --memory 2g --platform linux/arm64
ubuntu:noble sleep infinity` and `apt-get install bindgen rustc rustfmt libclang-dev libc6-dev`, which gives 0.66.1).
No pre-commit hook is installed: run `UV_NO_SYNC=1 uv run --no-sync pre-commit run --files …` by hand; rustfmt is not a
hook, but the Rust files were rustfmt-clean at HEAD and should stay so.

**Commit 7 is half done.** The `parity.py`/`parity_summary.py`/`parity_selfcheck.py` change is saved as
`/tmp/step5c1/commit7-parity.patch` (apply with `git apply`). Its before/after runs on the rotated documents are done
and recorded above (inputs: `/tmp/step5c1/rotated-docs.txt`; venv `/tmp/step5c1/venv-parity` with docling-parse 7.28.0,
docling-core 2.110.0, numpy, Pillow; packages `/tmp/step5c1/pkg-pre5` and `pkg-post5` holding the module of `d7c8d2c`
and `eaf4a99`; outputs `parity-pre5.*`, `parity-post5.*`). Run it from `/tmp/step5c1` with `PYTHONPATH=<pkg dir>` and
without `-I` (so the package dir is used; `-I` drops `PYTHONPATH`). What is left: apply, re-run the self-check, commit.

**Commit 6 pointers** (not started). `maybe_release_native_memory` (`src/engine/docling_threaded_base.h` ~`:887`) reads
the engine's construction config; `dpdf_parser` passes `decode_config{}` (`src/capi/docling_pdf.cpp`, the parser
struct near `:180`). The `parser_create` rows in `slice.tsv` take two arguments today (`threads max_pending`), parsed
by all four runners. L205 (5): the value is a third parameter of `dpdf_parser_create`; default 0, negative refused.

**Numbers to carry.** 200 public `dpdf_*` + 1 private; conformance 1,059 rows; `cargo test` 27; ctest 14.

## Agent 1b (commits 6–7)

Same build dir and scripts as agent 1 (`/tmp/step5c1/`), macOS arm64, the in-tree `.venv` (CPython 3.15), Rust 1.100.1.

### Commits

| # | Hash | What it does |
|---|---|---|
| 6 | `29c8cd0` | `feat(api)`: `release_native_memory_every_n_pages` as a parser option (L184 (3), L195 (1), L205 (5)). C: a third parameter of `dpdf_parser_create(threads, max_pending_results, release_native_memory_every_n_pages, out, err)`, below 0 `INVALID_ARGUMENT`; `dpdf_parser` puts it into the engine's construction config. C++ `ParserOptions::release_native_memory_every_n_pages = 0`; Python `Parser(..., release_native_memory_every_n_pages=0)`; Rust `ParserOptions` field, `Default` 0. `maybe_release_native_memory` logs one INFO record per release ("released native memory after N pages"). Bindings regenerated (bindgen 0.66.1, container, equal to the hand edit), stub regenerated (one line). Spec §1.4 (what it does per platform, process-wide), §5 row, §6.1 (out of the "not exposed" list), §10 |
| 7 | `d24d1bf` | `test(parity)`: agent 1's `commit7-parity.patch` applied unchanged to `parity.py`, `parity_summary.py`, `parity_selfcheck.py` |

### What ran (at `29c8cd0`; commit 7 touches only the bench scripts)

- ctest 14/14 (no new target).
- C runner (and its comma-locale run) and C++ runner: **1,064 rows, 0 failures** (1,059 + 5: two `parser_create`
  rows, `1 1 -1` refused and `1 1 2` accepted, the three existing ones now take the third argument; three
  `pages.pdf` run rows: `run_order` and `text` with `release_native_memory_every_n_pages=2` / `=1`, and the same
  `text` row without it). The option is a `name=value` arg of a run row that the four runners give to the parser.
- `c_consumer`'s new `release_case` (the counting test, through the public API): a fresh parser over `pages.pdf`
  (5 pages, 2 threads) at 0, 1, 2 and 5, the log callback at INFO counting records with the prefix
  "released native memory"; expects 0, 5, 2 and 1 records, counted after the last release joins the workers.
- `cargo test`: 27 passed; rustfmt clean on the changed files. MSRV not rerun (only a struct field and
  `..ParserOptions::default()`).
- Python: `test_unit_native_conformance.py` 1,086 passed (fresh binaries swapped in). No other Python test touched.
- `pre-commit run --files` clean for both commits; privacy scan of both staged diffs clean.
- Commit 7: `parity_selfcheck.py` on `tests/conformance/slice.pdf` with the `pkg-post5` module: passed,
  **11 perturbations caught**. The before/after runs on the rotated documents are agent 1's (above).

### The counting test fails without the change

With `dpdf_parser`'s config line replaced by `(void)release_every_n;` (the value checked, then dropped), in the
build dir and restored: `c_consumer` 3 failures, "pages.pdf release count 1/2/5: 0 release records"
(1,064 rows, 3 failures). The validation rows still pass then, so only this test catches a dropped value.

### ABI

- Public `dpdf_*` functions: **200** (unchanged; one signature changed, allowed while `DPDF_ABI_VERSION` is 0),
  plus 1 private: 201 exported `_dpdf_` symbols. `check_exports` passes.
- C++ `ParserOptions`, Rust `ParserOptions` gain the field (Rust struct literals need it or `..Default::default()`;
  the two in `tests/threads.rs` and one in `tests/conformance.rs` were updated).

### Output differences

None. The option defaults to 0; the rows with it set read the same pages and text as without.

### Notes

- The engine logs the INFO record on every release, also through `app/run_scaling.cpp` (which sets 128); it shows
  only at INFO level.
- README not updated (the spec is the reference); one line could be added in the docs step.

### Backlog candidates (L42)

None new.

## Hand-over (for the agent doing commits 8–10)

**State.** Branch `docling-pdf` at the commit of this report, tree clean. Nothing pushed. The in-tree
`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals** (stale
against the source; copies in `/tmp/step5c1/orig/`): `check.sh swap` before any Python test, copy the originals back
at the end. `/tmp/step5c1/build` is current at commit 6. The bindgen container was removed again (recreate as in
agent 1's hand-over; about two minutes).

**Rows.** `parser_create` rows now take three args in all four runners; a run row may carry
`release_native_memory_every_n_pages=n`. **Numbers to carry.** 200 public `dpdf_*` + 1 private; conformance 1,064
rows; `cargo test` 27; ctest 14; Python conformance 1,086.

## Agent 2a (commits 8–10)

Same build dir and scripts (`/tmp/step5c1/`), macOS arm64, the in-tree `.venv` (CPython 3.15), Rust 1.100.1,
bindgen 0.66.1 in the recreated container (removed again at the end).

### Commits

| # | Hash | What it does |
|---|---|---|
| 8 | `8d41028` | `fix(api)`: one password preparation in `Source` (§3.6 (1), L190, L205 (6)). `set_password` computes the candidates once (`input_passwords`: SASLprep, Latin-1, raw UTF-8; ASCII one candidate; bytes and editor-returned sources one exact candidate) and keeps them in `dpdf_source` (`password` + `alternatives`, the `text_password` flag gone); text that is not UTF-8 is `INVALID_ARGUMENT` when the source is made (also through the C-string pair until commit 9). `dpdf_parser_load` (the engine's `load_document_from_buffer` takes `alternatives` and loops, as `docling_editor::open_buffer`), `dpdf_page_count`, `dpdf_editor_open` and `append` try them in order, the next only after a `PASSWORD` error. Fixtures by pypdf 6.21.1 via `make_fixtures.py` (`pypdf_encrypted`): `password_aes256.pdf` ("ﬁx", AES-256, SASLprep), `password_rc4.pdf` ("é", RC4-128, Latin-1), `password_raw.pdf` (the UTF-8 bytes of "ﬁx", AES-256); `encrypted.pdf` regenerates byte-identical. Docs: header, C++/Rust/Python password comments, spec §4 |
| 9 | `801cc81` | `refactor(api)`: one source constructor per form (§3.6 (6), (7), L204 (2)). C `dpdf_source_from_file(path, kind, password_or_null, size, …)` and `_from_bytes(data, size, kind, password_or_null, size, …)` (kind and size ignored for NULL); the C-string pair goes, the `_with_password` pair takes the names. C++ `from_file`/`from_bytes(…, const std::optional<Password>& = {})`, the `std::string` overloads and `refuse_nul` go; `from_file` refuses a path with a NUL. Rust `from_file`/`from_bytes(…, Option<Password<'_>>)`, the `_with_password` names go. Python unchanged (its binding passes the optional through). Every caller moved: `c_consumer.c` (`token_source` now one call; plain text as `DPDF_PASSWORD_TEXT`), the C++ runner (`token_password`), `conformance.rs` (`token_file`/`token_bytes`), spec §4 |
| 10 | `2f0ba93` | `refactor(api)`: editor flags and `source()`/`to_bytes()` (§3.6 (9), (10), L204 (4), (5)). `DPDF_EDITOR_STRICT 0x1u`, `_READ_ONLY 0x2u`, `_PRESERVE_PAGE_LABELS 0x4u`; `dpdf_editor_open(src, uint32_t flags, out, err)`, `dpdf_editor_create_empty(uint32_t flags, out, err)`; an unknown bit `INVALID_ARGUMENT` (create_empty: any bit but the page-label one, as the C++ and Rust SDKs already refuse `strict`/`read_only` there). C `dpdf_editor_to_bytes` returns a source handle without a password (bytes only); Rust `to_bytes() -> Result<Bytes>` (new `docling_pdf::Bytes`: retains the written source, `Deref<Target = [u8]>`, `AsRef<[u8]>`, no copy, so the runners' shared-bytes checks stay); C++ and Python were already bytes-only, docs only. Bindings and stub regenerated; spec §11 rows, the `output` and `reopen` verb rows |

### What ran

- Each commit: incremental build, ctest **14/14**, C runner (and its comma-locale run) and C++ runner, `cargo test`
  **27 passed** (2 + 1 + 6 + 5 unit/integration, 13 doctests; rustfmt clean), the touched Python tests with fresh
  binaries swapped in, `pre-commit run --files` clean (the first run of commit 8 reformatted two Python files and
  then failed mypy on a moved `type: ignore`; fixed and re-run clean before committing), privacy scan of each staged
  diff clean.
- Conformance rows: **1,079, 0 failures** in C and C++ from commit 8 on (1,064 + 15: `slice.tsv` 11 —
  `page_count_source` and `load_error` on the three pypdf files with `t+`/`x+` tokens, a bytes "ﬁx" row that must
  fail, and a non-UTF-8 text password → `invalid_argument` at the source; `editor4f.tsv` 4 — `reopen parse` (our
  own writer's AES-256 "ﬁx" and RC4 "é" output, counted by `page_count` and loaded by a parser, with the text, with
  `b"fix"`, and the raw UTF-8 bytes refused). The `reopen parse` mode and the token passwords on `load_error` and
  `page_count_source` were added to all four runners. Python conformance **1,101 passed** (1,086 + 15).
- Other Python files (the touched API): commit 8 `test_unit_load_failure_reason`, `_native_editor`, `_page_count`,
  `_pdf_compat`, `_pdf_editor`, `_pdf_output` 251 passed, 1 skipped; commit 9 conformance + `_page_count` +
  `_load_failure_reason` 1,125 passed; commit 10 conformance + `_native_editor` + `_pdf_editor` + `_pdf_output`
  1,293 passed, 1 skipped.
- The round trip is a conformance row in all four languages (`reopen parse`), not a separate test per language.

### Each new test fails without its change (build dir, then restored)

- Commit 8: `docling_pdf.cpp` and `docling_threaded_base.h` at `cf7e571`, the new rows kept: C 7 failures, C++ 5
  (C++ ran before the `reopen parse` rows existed): `password_aes256.pdf`/`password_rc4.pdf` `page_count_source` and
  `load_error` "invalid password", the non-UTF-8 row "status password, expected invalid_argument", and the two
  `reopen parse` text rows "status password, expected ok". The bytes and raw rows pass either way, as they should.
- Commit 9: the C++ NUL-path check removed from `Source::from_file`: `sdk_conformance` 1 failure, "nul password:
  status ok, expected invalid_argument".
- Commit 10: `editor_flags` made a no-op and `to_bytes` given its password back: `c_consumer` 5 failures ("to_bytes
  carries a password", its row then "2 0 rewritten", the unknown bit and STRICT-for-empty "status ok, expected
  invalid_argument", "a refused editor flags word gave an editor").

### ABI

- Public `dpdf_*` functions: **198** (200 before: commit 9 removes the two `_with_password` functions; the two
  remaining source constructors and `dpdf_editor_open`/`_create_empty` change signature, allowed while
  `DPDF_ABI_VERSION` is 0), plus 1 private: 199 exported `_dpdf_` symbols. `check_exports` passes.
- New macros `DPDF_EDITOR_*` (bindgen gives them as `i32`, as every other bit macro; Rust casts to `u32`).
- Rust: `Source::from_file`/`from_bytes` take `Option<Password>` (a `&str` caller writes `Some(Password::Text(s))`);
  `PdfEditor::to_bytes` returns `Bytes`; new public `docling_pdf::Bytes`. C++: `Source::from_file`/`from_bytes` take
  `std::optional<Password>` (a string caller writes `Password::text(s)`).

### Output differences

None. No page output changed; every row that held before holds (the only behaviour changes are the accepted ones:
more passwords open, a non-UTF-8 text password is refused at the source, to_bytes carries no password).

### Notes and small deviations

- The scoping's "one row with an unknown bit" is a C case (`typed_spec_case`), not a TSV row: the C++, Rust and
  Python options cannot express an unknown bit, so a row would apply to C only.
- The scoping's round-trip test per language is the `reopen parse` row in four runners (it covers the C path too).
- The `output` row's middle column for `to_bytes` is now "do the bytes need a password" in C too (it was
  `has_password` of the returned handle); the expected values did not change.
- `set_password` keeps its `require_out(password, …)`, now unreachable (callers pass NULL only for "none").
- The docs plans and old bench probe (`docs/plans/review/bench/audit-6e/probe_pages.c`) still call the old
  constructors; they are history, not built, and were left as they are.

### Backlog candidates (L42)

None new. Not checked: the legacy docling-parse-compatible Python path (`pdf_compat`) passes passwords to the engine
directly, outside `Source`, so it does not get the candidates (pre-existing; only its tests were run, they pass).

## Hand-over (for the agent doing commits 11–13)

**State.** Branch `docling-pdf` at the commit of this report, tree clean, nothing pushed. The in-tree
`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals** (sha1
`da3f5aba…` and `8cfd01fb…`, copies in `/tmp/step5c1/orig/`; stale against the source): `check.sh swap` before any
Python test, copy the originals back at the end. `/tmp/step5c1/build` is current at commit 10. The bindgen container
was removed; recreate as in agent 1's hand-over (`/tmp/step5c1/bindgen.sh` then regenerates and diffs).

**Your commits** (scoping §7): 11 `dpdf_version` / `__version__` (§3.6 (3)) and the `sys.maxsize` range end (§3.6
(5)); 12 `key` → `step` (§3.5); 13 the B57 measurement (§3.7), the full parity run on the tip (§4), the bindgen
drift check, the full checks, this report's final section and the ledger closures as the host directs.

**Things to know.** Source constructors now take a typed password only (C: kind + bytes + size; C++:
`std::optional<Password>`; Rust: `Option<Password>`); a runner's plain-text password goes as text. Editor opens take a
`DPDF_EDITOR_*` flags word. Rust `to_bytes()` is `Bytes` (deref to `[u8]`), not a `Source`.

**Numbers to carry.** 198 public `dpdf_*` + 1 private; conformance 1,079 rows (C, C++); Python conformance 1,101;
`cargo test` 27; ctest 14.

## Agent 2b (commits 11–12)

Same build dir and scripts (`/tmp/step5c1/`), macOS arm64, the in-tree `.venv` (CPython 3.15), Rust 1.100.1,
bindgen 0.66.1 in a recreated `step5c1-bindgen` container (removed again at the end). Commit 13 is not mine.

### Commits

| # | Hash | What it does |
|---|---|---|
| 11 | `a02fb15` | `feat(api)`: `DPDF_API const char* dpdf_version(void)` (§3.6 (3)): a static UTF-8 string, the CMake `PROJECT_VERSION` as a `DPDF_VERSION` compile definition of the `docling_pdf` target; status-less like `dpdf_abi_version` (spec §1.3 list). C++ `docling_pdf::version()` (`std::string_view`), Python `docling_pdf.__version__` (lazy in `__getattr__`, from the new native `_native.version()`), Rust `docling_pdf::version() -> &'static str`. A `version` verb in the four runners and one `slice.tsv` row (`8.0.0`); a Python check `__version__ == importlib.metadata.version("docling-pdf")`. The `sys.maxsize` range end (§3.6 (5)): the Python binding takes `last` as `int64_t` and clamps it to int32 before the C++ call; a Python test `PageRequest.range(doc, 1, sys.maxsize)` gives every page of `pages.pdf`. Bindings regenerated (equal to the hand edit, 3 lines), stub regenerated (`version()` only; `range` stays `last: int`). Spec §1.3, §2 row, the `range` row, §10 verb row |
| 12 | `72bf8b6` | `refactor(api)`: `key` → `step` in the timings API (§3.5, L195 (3)): the C column name and the `timing_row` field, C++ `TimingTable::step()`, Python `TimingTable.step()`/`Timing.step`, Rust `TimingTable { step, seconds }`; spec §8.6 (the row, "summed per step, sorted by step", "`key` before 5c") and the §11 parity note; `slice.tsv` and `editor.tsv` `timings * step`; the four runners' `has_timing` and the C++ table-touch line; the Python tests, `test_regression_editor_parity.py` (`timings.step`), `run_performance_benchmarking.py` and `run_performance_analysis.py`. `/Info`'s `key` and the engine's `pdf_timings` names stay. Stub regenerated (two lines); header and `bindings.rs` unchanged |

### What ran

- Each commit: incremental build, ctest **14/14**, C and C++ conformance **1,080 rows, 0 failures** (1,079 + the
  `version` row), `cargo test` **27 passed** (rustfmt clean), `pre-commit run --files` on the changed files clean
  (exit 0, first run), privacy scan of each staged diff clean.
- Python, fresh binaries swapped in: `test_unit_native_conformance.py` **1,104 passed** at both commits (1,101 + the
  `version` row + the two new tests).
- Commit 12 also: the opt-in `DOCLING_PDF_TEST_NATIVE_PARITY=1 tests/test_regression_editor_parity.py` (it reads
  `timings.step`) **1 passed** in 5 min; the tests of the two benchmarking scripts
  (`test_unit_performance_memory`, `_report`, `_runtime`) 157 passed, 2 failed — the same 2 fail with the scripts
  at HEAD (see the backlog candidate below).
- Search (§3.5): `grep -w key` over the timings lines of the header, `docling_pdf.cpp`, `hpp`, `native.cpp`, the
  stub and `rust/docling-pdf/src` finds nothing.

### Each new test fails without its change (build dir, then restored)

- Commit 11: `dpdf_version` returning `"0.0.0"`, the `range` binding back to `int last`, `__init__.py` at HEAD: C
  1 failure ("line 6 (- version): 0.0.0"), C++ 1, Rust 1 (`slice.tsv:6 … version 0.0.0`), Python 3
  (`test_conformance_row[6-version]`; `test_version_is_the_package_version` `AttributeError: … no attribute
  '__version__'`; `test_range_to_sys_maxsize_gives_every_page` `TypeError: range(): incompatible function
  arguments`).
- Commit 12 renames, it adds no test; with the library's column name back to `"key"` the renamed rows fail: C 10
  failures ("unknown field 'step' for this table", the `timings * step` rows and the four `eager` rows'
  `render_page` checks), C++ 7, Rust 5.

### ABI

- Public `dpdf_*` functions: **199** (198 + `dpdf_version`), plus 1 private: 200 exported `_dpdf_` symbols;
  `check_exports` passes. `DPDF_ABI_VERSION` stays 0.
- Commit 12 changes a column name, not a symbol: C callers looking up `"key"` on `TIMINGS` now get
  `INVALID_ARGUMENT`; C++/Python/Rust `key()` is `step()`.

### Output differences

None in page output. The only visible change is the accepted timings name `step` (L195 (3)).

### Notes and small deviations

- The `range` clamp is to `[INT32_MIN, INT32_MAX]` (a very negative `last` stays an `INVALID_ARGUMENT`, not a wrap).
- `__version__` is not added to `_NATIVE_EXPORTS`; `docling_pdf.version` is not exported (the scoping names only
  `__version__`; `_native.version()` exists for the runner).
- A release bump now edits four places: `CMakeLists.txt`, `pyproject.toml`, `rust/Cargo.toml` and the `version`
  row (scoping backlog candidate 2); the Python metadata check catches a CMake/pyproject mismatch.

### Backlog candidates (L42)

- Pre-existing (not introduced): `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`
  `[compatible…]` and `[after-sync…]` fail locally with the scripts at HEAD too ("Incompatible CMake cache:
  Python_EXECUTABLE is …" where the test expects the compatible path). Likely the local `.venv` interpreter path; not
  checked further.

## Hand-over (for the final gate agent, commit 13)

**State.** Branch `docling-pdf` at the commit of this report, tree clean, nothing pushed. In-tree
`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals** (sha1
`da3f5aba…`, `8cfd01fb…`; copies in `/tmp/step5c1/orig/`; stale against the source): `check.sh swap` before any
Python test, copy the originals back at the end. `/tmp/step5c1/build` is current at commit 12. The bindgen container
was removed (recreate as in agent 1's hand-over). The parallel B57 agent's container `step5c1-b57` is its own.

**Left for you.** The full parity run on the tip (§4; the timings name `step` is the only accepted API change since
commit 10; `docs/plans/review/bench/audit-runtime/parity.py` reads no timings, checked); the bindgen drift check (the
header changed in commit 11; my regeneration equalled the hand edit); the full suite once; the spec sentence on
`release_native_memory_every_n_pages` from the B57 measurement; this report's final section and the ledger closures
as the host directs.

**Numbers to carry.** 199 public `dpdf_*` + 1 private; conformance 1,080 rows (C, C++); Python conformance 1,104;
`cargo test` 27; ctest 14.

## Gate (the exit of part 1)

macOS arm64, Apple clang, the in-tree `.venv` (CPython 3.15), Rust 1.100.1 and 1.75, `/tmp/step5c1/build` built at
the tip (no source change after commit 12). Scratch under `/tmp/step5c1/gate/`.

### Commits

| Hash | What it does |
|---|---|
| `68f7f2c` | `docs(spec)`: spec §1.4 says what `release_native_memory_every_n_pages` gains, from the B57 report (Linux, glibc: on a long, heavy document the peak 7–16 % lower and the memory held at the end of the run a third to four fifths lower, after `unload` up to nine tenths, n = 128 to 16; corrected in the fix-up, L214 (3); on the other documents the peak changes by less than 10 %; a few percent of wall time; the default stays 0). The README's parser paragraph already lists `threads` and `max_pending_results`, so it names the option in one sentence |
| `115dfeb` | `docs(readme)` (L209): the README example's comment said a failed page's error is `dp.UnknownError`; since commit 1 it carries its category (now "e.g. a `dp.DamagedError`"). The README was searched for every other part 1 change (timings `key`, `CancelledError`/cancelled, the editor-open booleans, `to_bytes()`/`source()`, the `_with_password` constructors, the memory option, the version): nothing else there is wrong. The Python `PdfEditor(..., strict=, read_only=, preserve_page_labels=)` keywords and its `source()` did not change |

Both: `pre-commit run --files` clean, privacy scan of the staged diff clean.

### Parity with 7.28.0 (audit-1 §2.1, on the tip)

`parity.py` with docling-parse 7.28.0 (PyPI) and the tip's module (`/tmp/step5c1/pkg-tip`: the tracked
`docling_pdf/` plus the fresh binaries) in one CPython 3.15 venv. The self-check first: passed, **11 perturbations
caught**. Then audit-1's runs: (A) render, regression corpus `--threads 8`; (B) defaults, regression `--threads 4`;
(A) render, the bo767 sample (`bo767-parity.txt`) `--threads 4`; the two class-4 pages again with
`DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`; `link_check.py` on the documents with a link difference.

| | Regression render (A) | Regression defaults (B) | bo767 sample (A) |
|---|---|---|---|
| documents / pages | 466 / 4,686 | 466 / 4,686 | 39 / 1,779 |
| load failures, page errors (new), page counts | none, none, equal | none, none, equal | none, none, equal |
| char / word / line rows | 8,988,360 / 1,604,971 / 305,404: identical | the same: identical | 2,252,957 / 370,612 / 99,228: identical |
| shapes, images, widgets | 596,313 / 18,740 / 316: identical | identical | 59,774 / 3,440 / 1: identical |
| shape lines, connected bounds, marked, intersects, geometry, outline (2,602 / 118 entries), language, structure | identical | identical | identical |
| render scale 1, crop, scale-2 every 7th | 4,685 pages identical (the 4,686th: class 4) | not run (parse only) | 1,778 identical (+1: class 4) |
| axis box (new side) | 1 page, 1 widget (below) | the same page | 0 |

Every difference, each with its decision (the same counts as audit-1):

1. **Class 1, raw XMP** (L87): 156 regression documents, 32 bo767.
2. **Class 2, raw link URIs** (L141): 38 rows in 11 regression documents, 70 in 4 bo767 documents.
   `link_check.py`: **1,650 of 1,650** and **165 of 165** equal after the old model's URL type.
3. **Class 3, image pixels, no data difference** (audit-1 §2.2): 4 regression pages, 99 placements the old model left
   as placeholders (`old_none_new_px`); render mode only, as in audit-1.
4. **Class 4** (L3): `ga-drivers-manual-2023-2024.pdf` p. 4 and bo767 `1165395.pdf` p. 178, refused by docling-core's
   20 MB limit; with the limit raised both documents are identical in every table and pixel (16 and 326 pages; the
   only differences there are classes 1 and 2).
5. **Class 5, `geometry.rotation`** (L195 (2)): 43 regression pages (29 at 90, 8 at 270, 1 at 180, 5 at 360 → 0).

None of part 1's allowed changes shows against 7.28.0 on these corpora: no page fails (no form recursion, no cap set,
so no category), the axis-box columns have no 7.28.0 counterpart, and parity reads no timings. The axis-box check
(commit 7) finds **0 cell defects** on all 6,465 pages (the rotated pages' boxes are the corner bounds, L195 (6),
L205 (6)).

**One new-side finding, not a difference against 7.28.0:** the axis-box check flags one widget on
`fillable_form.pdf` p. 1 (`/Rotate 0`) as inverted (`y0 > y1`). The file's own `/Rect` for that field is
`[449.441 77.0959 559.899 63.058]` (pypdf), and the widget is passed through as stored; 7.28.0 gives the same box
(the widgets table is identical). Not caused by part 1 (unrotated page; commit 5 touches cells on rotated pages only).
Listed as a backlog candidate; the owner decides whether widget and link boxes should be normalised.

### Bindgen drift

bindgen 0.66.1 in an arm64 `ubuntu:noble` container (`--memory 2g`), on the tip's header: the output is
**byte-identical** to `rust/docling-pdf-sys/src/bindings.rs` (2,148 lines). Container removed.

### Full results (once, at the tip, fresh binaries swapped in)

| Check | Result | Against the baseline |
|---|---|---|
| `uv run --no-sync pytest tests -p no:cacheprovider -rfE` | **2,451 passed / 2 failed / 4 skipped of 2,457**, 8 min 31 s | 5b expected 2,386 / 2 / 4 of 2,392 (after `cb5b2b6`). +65: 64 from part 1 (59 conformance rows: `slice.tsv` 281 → 330, `editor.tsv` 342 → 348, `editor4f.tsv` 269 → 273; the 2 version/range tests; the 3 form-recursion tests) and 1 from the 5b review fix-up between `76e4736` and `c1ed750` (`test_analysis_replay_raises_refused_options_and_keeps_load_failures`) |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]` and `[after-sync-…]` | **the same two** as the 5b baseline and agent 2b ("Incompatible CMake cache: Python_EXECUTABLE is …"); pre-existing, environment |
| ctest | **14/14** | 14 |
| C runner (and comma-locale run), C++ runner | **1,080 rows, 0 failures** each | 1,021 at the start of part 1 |
| `cargo test` 1.100.1 / 1.75 | **27 passed** / **27 passed** | 27 |
| `pre-commit run --all-files` (`UV_NO_SYNC=1`) | all hooks pass, no file changed | — |
| exported `_dpdf_` symbols | **200** (199 public + 1 private) | 198 + 1 at the start |

`uv run pytest` without `--no-sync` would rebuild and reinstall the package (`uv sync --dry-run` lists
docling-pdf), overwriting the swapped binaries, so every run here used `--no-sync`; the same holds for the
pre-commit hooks, whose entries are `uv run …` (hence `UV_NO_SYNC=1`).

### Binaries restored, the in-tree `build/`

- `docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are back to the originals (sha1
  `da3f5aba…`, `8cfd01fb…`, equal to `/tmp/step5c1/orig/`); `_native.pyi` is unchanged; the tree is clean.
- The git-ignored `build/`: its libraries and its install manifest are from 2026-12-07 (the originals). The stray
  run on 2026-12-08 (a pre-commit hook's `uv run` sync) re-ran CMake (`CMakeCache.txt`, `Makefile`) and compiled part
  of the externals, then stopped inside qpdf (`make -n` lists 638 compile/link steps left, qpdf first). It is
  incomplete, not broken: `make` would continue from there. No test reads it (the suite above ran with it as is,
  and the launcher tests use their own temp folders), so it affects no result. A later `uv sync` will finish it and
  install fresh binaries into `docling_pdf/`; deleting `build/` only costs a full rebuild.

### Backlog candidates (L42)

- **Widget box as stored** (pre-existing, upstream: 7.28.0 the same): a widget whose `/Rect` is stored with
  `y0 > y1` keeps the inverted box (`fillable_form.pdf` p. 1). Normalising it would be an output change against
  7.28.0, so it is the owner's call.
- The system-library build fails on current CentOS Stream 10 because `utf8proc-devel` 2.7.0 ships a `libutf8proc.pc`
  saying 2.5.0 (pre-existing, packaging; from the B57 report).

## Fix-up (L214)

From `review/step5c-part1-external-review-validation.md` with the owner's answers L213 and the host's decisions
L214. macOS arm64, the same build dir and venvs as the gate (`/tmp/step5c1/build`, `/tmp/step5c1/venv-parity`).

### Commits

| Hash | What it does |
|---|---|
| `591feb4` | `fix(engine)` (finding 1): the form depth stack moves out of `do_form` into a shared scope `form_level` (`stream.h`); `do_form` keeps its cycle check and uses it, and the annotation appearance (`page.h`) and the soft-mask group (`stream.h`) enter it for their root form, depth only (no cycle check, as the validation scopes). Fixtures `form_appearance_deep.pdf` and `form_smask_deep.pdf` (page 1: 32 forms, page 2: 33; `make_fixtures.py form_entry_pdf`); one `page_error 2 over_limit` row each in `slice.tsv`, `editor_page` 1 `ok` / 2 `over_limit` each in `editor.tsv` |
| `e502c7d` | `docs` (finding 2, L213 (1)): the spec and the C header say the count is "within each run (the count restarts with every run)"; `c_consumer.c release_case` gets the two-run case (one parser, two runs over `pages.pdf`, n = 3 → 2 records) |
| `28595de` | `docs(review)` (finding 3): "a third to four fifths" at run end, "up to nine tenths" after `unload`, in the spec, the B57 report's spec sentence, this report's summary and the gate's `68f7f2c` row. The README has no numbers; L210 stays as history |
| `d55793b` | `fix(engine)` (L211, L212): `add_page_hyperlink_from_annot` and `add_page_widget_from_annot` report the bounds of the two `/Rect` corners; the raw `bbox` that feeds drawing is untouched (L213 (2)). Fixture `inverted_rect.pdf` (a link `[200 520 72 500]`, a widget `[272 420 72 400]`, `/Rotate 0`): `axis_box` and eight `f64` rows in `slice.tsv`, `axis_box` and two `f64` rows in `editor.tsv`; `test_fillable_form_widget_field_identity` asserts ordered boxes; spec (§8 widget and link `x0…y1`, §11 route differences: the reversed-link one is gone); `test_regression_editor_parity.py` drops the dead normalising branch; `parity.py` orders 7.28.0's box before comparing (`ordered()`, naming L211/L212) |

Each: incremental build, ctest, C and C++ rows, `cargo test` (1.100.1), the touched Python tests,
`pre-commit run --files` clean, privacy scan of the staged diff clean.

Deviation: the validation asked for one four-page fixture; the `page_error` verb checks one failing page with all
earlier pages healthy, so a file with two failing pages cannot be one row. Two two-page files, one per entry, in
the pattern of `form_deep.pdf`. `test_unit_form_recursion.py` is not extended (optional in the validation).

### Each new test fails without its fix

- **Form entries:** the source change reverted in the build dir, rebuilt: C and C++ 1,086 rows, **6 failures**
  each (both `page_error` rows: "expected one page error", "a healthy page is missing"; both page 2 `editor_page`
  rows: "status ok, expected over_limit"); Python 4 rows fail (`[102-page_error]`, `[103-page_error]`,
  `[editor44-editor_page]`, `[editor46-editor_page]`); Rust `conformance_rows` fails on the same 4. Fix restored,
  rebuilt: 0.
- **Per-run count:** a text fix, nothing fails without it. The new case pins the engine: with its expectation set to
  3 (counting across runs) it fails with "2 release records"; with 2 it passes.
- **Boxes:** the 14 new rows on the build without the fix: C and C++ **14 failures** each (2 + 2 `axis_box` "an
  inverted box", 10 `f64` with the stored order), Python 14 failed, Rust the same 14. With the fix: 0. Before the
  refresh, the stored reference of `fillable_form.pdf` p. 1 holds widget 58 as `y0 = 77.096 > y1 = 63.058`, the
  output the new assertion refuses.

### The reference changed (L213 (3))

`tests/update_groundtruth.py tests/test_regression_parse.py::test_reference_documents_from_filenames`, with the
fixed binaries, over the local dataset; a copy of the parser references was taken first and every file compared
after (bytes, then JSON). **One file changed:**
`.references/docling-pdf-dataset/groundtruth/parser/fillable_form.pdf.page_no_1.page.json.gz`, one record, two fields:
`widgets.y0[58]` 77.096 → 63.058 and `widgets.y1[58]` 63.058 → 77.096. No other of the 4,084 files changed, not even in
bytes (the `.txt` exports of that page included). Then `test_regression_parse.py`: 9 passed.

### What ran at the end (fresh binaries swapped in)

| Check | Result |
|---|---|
| `uv run --no-sync pytest tests -p no:cacheprovider -q -rfE` | **2,471 passed / 2 failed / 4 skipped of 2,477**, 8 min 21 s; +20 against the gate: the 20 new conformance rows (6 form, 14 box). The 2 failures are the known launcher-cache tests |
| ctest | 14/14 |
| C runner, C++ runner | **1,100 rows, 0 failures** each (1,080 at the gate) |
| Python conformance | 1,124 rows (1,104) |
| `cargo test` 1.100.1 | 27 passed |
| `DOCLING_PDF_TEST_NATIVE_PARITY=1 test_regression_editor_parity.py` | passed, 466 documents / 4,686 pages; the one counted difference left is the 8 `/DR` timing pages; the 78 reversed links now read ordered on both routes |

Not rerun: bindgen (the header change is a plain `/* */` comment, which `bindings.rs` does not carry), `cargo test`
1.75 (no Rust change), the bo767 parity sample (no inverted box there, gate: 0).

### Parity with 7.28.0 (regression corpus, render mode, `--threads 8`)

Self-check passed, 11 perturbations caught. 466 documents / 4,686 pages; against the gate's run the summary differs
in one line only: **axis box (new side) 1 page → 0**. Widgets 316 rows: no difference (7.28.0's box ordered before
the compare, L211; the `fillable_form.pdf` p. 1 row is the one whose raw 7.28.0 order differs). Links 3,197 rows: only
class 2 (38 rows in 11 documents, L141), as at the gate. Render: 4,685 pages identical, crop and scale 2 identical
(the 4,686th: class 4). Classes 1, 3, 4, 5 with the gate's counts. Nothing outside L205, L207, L211, L212.

### Binaries restored

`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` back to the originals (sha1 `da3f5aba…`,
`8cfd01fb…`); `_native.pyi` unchanged; the tree clean apart from this report.

### Backlog candidates (L42)

None new. The ones the validation names are filed (B99–B103, L214).
