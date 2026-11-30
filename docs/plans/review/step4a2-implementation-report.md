# Step 4a.2 implementation report: C ABI and C++ SDK request/run contract

Base `ed588ce` (tree clean). Inputs: L60, L62, L63 (they override the scoping report where they differ), L54,
L42, L40; `review/step4a-scoping.md` §1.2 (C and C++ rows), §1.3, §3.1, §3.2, §3.4, §3.6, §5 and §6 (4a.2 rows),
§7; `review/step4a1-implementation-report.md`; plan §6, §9.1–9.2. Route: macOS arm64 (Apple M3 Max), Apple clang,
CMake 3.31.1, CPython 3.15.0 (`.venv`). No Linux, Windows or container run (brief). **MSVC: not verified** (A7).

**Verdict: done.** The full `PageRequest`/`Run` contract is in the C ABI and the header-only C++ SDK, with the
L62 (a) and (c) items and A4; 31 new conformance rows pass in C and C++ (80 rows in all); `run_lifecycle` is
TSan-clean at 200 iterations and bite (b) is caught; ASan/UBSan is clean on the three C ABI tests. Python keeps
its 3c surface (minimal `_native` adaptation) and skips the new rows until 4a.3.

## 1. Commits

| Commit | Subject |
|---|---|
| `ca0d2ac` | refactor(engine): results name their request; run_is_terminal (4a.2) |
| `c75218d` | feat(capi,sdk)!: PageRequest/Run contract in C and C++ (4a.2) |
| `ed90ca3` | test(4a.2): run_lifecycle: cancel and destroy from other threads through the SDK |
| `ab15a40` | docs(4a.2): spec C and C++ columns of the request/run contract |
| (this report) | docs(4a.2): implementation report |

All as the configured user with `-s` and the `Co-Authored-By` trailer. `c75218d` is marked `!` with a
`BREAKING CHANGE:` paragraph (C and C++ signatures; ABI stays 0, L60 A1). It is one commit because the header,
the library, the SDK, `_native` and the three runners do not build separately once `dpdf_parser_create` and
`dpdf_run_create` change.

`git diff --stat ed588ce..ab15a40`:

```text
 .github/workflows/checks.yml             |   2 +-
 CMakeLists.txt                           |   8 +
 docs/api/spec.md                         | 189 ++++++++----
 include/docling_pdf.h                    |  44 ++-
 include/docling_pdf.hpp                  | 232 ++++++++++++--
 src/capi/docling_pdf.cpp                 | 376 +++++++++++++++++++++--
 src/engine/docling_threaded_base.h       |  14 +
 src/engine/docling_threaded_parser.h     |   1 +
 src/engine/docling_threaded_renderer.h   |   1 +
 src/engine/docling_threaded_results.h    |   2 +
 src/python/native.cpp                    |  25 +-
 tests/c/c_consumer.c                     | 507 ++++++++++++++++++++++++++++++-
 tests/conformance/damaged_page.pdf       |  23 ++
 tests/conformance/encrypted.pdf          |  73 +++++
 tests/conformance/make_fixtures.py       |  41 ++-
 tests/conformance/pages.pdf              |  76 +++++
 tests/conformance/slice.tsv              |  39 ++-
 tests/cpp/test_font_init_concurrency.cpp |   2 +-
 tests/cpp/test_run_lifecycle.cpp         | 182 +++++++++++
 tests/cpp/test_sdk_conformance.cpp       | 256 +++++++++++++++-
 tests/test_unit_native_conformance.py    |  27 +-
 21 files changed, 1989 insertions(+), 131 deletions(-)
```

Source (library, SDK, engine, `_native`): ≈ +560 lines; the rest is tests, fixtures and the spec. Nothing was
deleted beyond what the new API replaces (`renderable` on the parser, the zero-argument run, the one-run-per-parser
flag `run_created`, the 3b `cancelled → DONE` mapping).

## 2. Surface added

**C ABI** (36 → 48 `dpdf_*`; the export list is a wildcard, `check_exports` passes):

| Family | Added or changed |
|---|---|
| lib | `dpdf_set_log_callback(dpdf_log_fn, void*, err)` with `typedef void (*dpdf_log_fn)(void*, int32_t level, const char* message)`; `dpdf_page_count(const dpdf_source_t*, int32_t*, err)`; default level `ERROR` (A2) |
| source | `dpdf_source_has_password(const dpdf_source_t*, bool*)` |
| parser | `dpdf_parser_create(threads, max_pending_results, out, err)` **loses `renderable`**; `dpdf_parser_unload(parser, doc, err)`; load allowed between runs |
| request | `dpdf_request_t` (caller-owned builder, no retain): `dpdf_request_create(doc, out, err)` (all pages, parse-only), `_set_range(first, last)`, `_set_pages(pages, n)`, `_set_renderable(bool)`, `dpdf_request_release` |
| run | `dpdf_run_create(parser, const dpdf_request_t* const*, n, out, err)` (n ≥ 1); `dpdf_run_cancel`, `dpdf_run_cancel_document` (any thread); state `DPDF_RUN_CANCELLED 5` |

**C++ SDK:** `PasswordError` (`password_supplied()`), `DamagedError`, `UnsupportedError`, `IoError`,
`UnknownError`, `InvalidArgumentError`, `MissingContentError`, `ClosedError`, `CancelledError`, `FatalError`,
`InternalError` (`CategoryError<C>` aliases over `Error`); `detail::throw_error` dispatches by category;
`DecodeOptions{renderable}`; `PageRequest::all/pages/range` (a value type; the SDK builds and releases the C
requests inside `Parser::run`); `Parser::run(std::span<const PageRequest>)` and `(std::initializer_list)`;
`Parser::unload`; `Run::cancel`, `Run::cancel_document`; `page_count(const Source&)`;
`set_log_callback(LogCallback)`; `ParserOptions` loses `renderable`.

**TSV rows added (31; 49 → 80):** `select` ×4, `select_error` ×4, `overlap` ×2, `request_renderable`,
`second_run` ×2, `load_during_run`, `detached` ×3, `cancel_document`, `cancel_run`, `unload` ×2,
`view_after_unload`, `page_error`, `page_count_source` ×4, `load_error` ×2 (encrypted, without and with a wrong
password), `log_callback`. Fixtures (from `make_fixtures.py`): `pages.pdf` (five pages, `P1`…`P5`),
`damaged_page.pdf` (two pages, the file ends inside page 2's content stream: the `test_unit_damaged_pages.py`
construction), `encrypted.pdf` (one page, user password `secret`, RC4-128 via the dev-only pypdf).
Runner-only checks: C checks the default level before any `dpdf_set_log_level`; C++ checks every expected error's
dynamic type (and `password_supplied`) inside `expect_status`, so the non-slicing proof covers every error row
without a new verb (L63 rule 1).

**`tests/cpp/test_run_lifecycle.cpp`** (ctest `run_lifecycle`, 20 iterations; 200 under TSan), through the SDK:
cancel from another thread while the owner waits in `next()` at a random point; cancel with producers blocked on
`max_pending_results = 1`; `cancel_document` of one of two documents from another thread while the owner consumes
(the other's five pages all arrive); release of a running run with nothing consumed (wakes and joins blocked
producers), then the parser; the parser released before its run; a finished run released on another thread while
the owner loads, unloads and starts the next run (the bookkeeping mutex).

## 3. How each item is implemented, and its proof

| Item | Implementation | Proof |
|---|---|---|
| **A4** cancelled run ends quietly | engine `cancelled` → `DPDF_RUN_CANCELLED`, status OK (replaces 4a.1's interim `→ DONE`, D8 there); SDK `next()` → `nullopt` | `cancel_run` (C: `cancelled` twice, no page; C++: `nullopt` twice, no throw); `detached next` |
| **L62 (1)** no order promised | spec §6.2 "Order"; the `threads = 1` sentence removed; runners sort | `run_order` and every new row compare sorted (C, C++, and the Python `run_order` assertion) |
| **L62 (a)** detached old handle | the parser keeps `active` (the attached run, not retained). `run_create`, `load` and `unload` first call `detach_terminal_run`: if the attached run is terminal (`run_is_terminal()`: nothing left to deliver), its terminal state is read once from the engine (`next()` returns at once then) and stored in the run, `active` is cleared and `end_run()` joins and resets the engine; a running attached run refuses the call with `INVALID_ARGUMENT`. A detached run's `next` returns the stored state (FATAL with its message), its `cancel`/`cancel_document` are no-ops, its release does not touch the engine | rows `detached next` (old `next` → `cancelled` while the new run delivers 1–5), `detached cancel` (old `cancel` + `cancel_document`, new run delivers 1–5 then `DONE`), `detached release` |
| **L62 (a)** no overlapping (document, page) | `dpdf_run_create` resolves every request against the page count and marks pages per document; a second mark → `INVALID_ARGUMENT` ("two requests select page N of document D") | `overlap range 1 3 / pages 3`, `overlap all / pages 5` |
| **L62 (a)** renderable from the request | engine results carry `request` (index into the run's requests, set by both pipelines via `request_index()`); the C run keeps `renderable` per request; `dpdf_page` takes `r.renderable.at(result.request)`. Each request gets one of two shared decode configs (parse-only, or `extract_font_programs`). No public request id | `request_renderable 1 2` (page 1 from a renderable request renders, page 2 from the other gives `missing_content`; `is_renderable` follows) |
| **L62 (c)** spec | status "UNFROZEN until 5c" plus the ABI-0 note (wrappers ship with their library); zero-copy costs (§1.9: table open builds the text index, `text()` creates strings, render converts the canvas); §1.4 "Which calls block" and "When memory is released"; §6.2 `max_pending_results` (queued results by count: not source buffers, the up to `threads` pages being decoded, user-held pages or page size) and "cancel lets claimed pages finish"; §11 moves `document_info` to 4d (b16) | review of `docs/api/spec.md` |
| parser bookkeeping mutex (§3.6) | `dpdf_parser::mutex` guards `next_doc`, `docs`, `active`; taken by load, unload, page_count, run_create, run next (to read `active`), cancel, cancel_document and the run's destructor (which ends the attached run under it, so a concurrent `run_create` cannot see a half-ended engine). Load and unload release it around the engine call (the QPDF parse and the decoder destruction log) | `run_lifecycle` under TSan + bite (b), §5.2 |
| per-category errors without slicing (§3.6) | `throw_error` switch; `check`, `Run::next` and `PageResult::page()` (which stores the base `Error` by value and rethrows through the switch) use it; the SDK's own throws (`closed`, `invalid_argument` in columns, `internal`) use the subclasses | `has_category_type` on every error row in C++ (`load_error` → `DamagedError`/`PasswordError`, `page_error` → `page()` throws `UnknownError`, `closed` → `ClosedError`, …) |
| `password_supplied` | `dpdf_source_has_password`; `Parser::load` and `page_count(Source)` pass it into `PasswordError` | `load_error` and `page_count_source` on `encrypted.pdf` without (false) and with `wrong` (true) |
| default level ERROR (A2) | a static initializer in `src/capi/docling_pdf.cpp` sets the library's loguru stderr verbosity to ERROR | C `default_level_case`: before any `dpdf_set_log_level`, `dpdf_page_count(slice.pdf)` delivers no INFO record (the load logs INFO), `not_a_pdf.bin` delivers ≥ 1 ERROR record |
| log callback (§3.1) | C: one loguru callback whose `user_data` is a `{fn, user_data}` box; the trampoline maps the verbosity and calls `fn` with `Message::message`, taking no lock. Setters are serialised by a `log_mutex` the trampoline never takes; the new box is registered before the old is removed (loguru removes the first entry with the id), and the old box is deleted after `remove_callback` returns, when no call of it is in flight. While a callback is set, stderr is off; `dpdf_set_log_level` re-registers it at the new level. C++: the `std::function` box is the `user_data`; the trampoline takes no lock and swallows exceptions; only the setter has a mutex | `log_callback` (C and C++: ERROR records delivered, none below the level, none after unsetting; the C++ callback throws on an empty record, which must not escape) |
| `dpdf_page_count(Source)` (§3.6) | a `pdf_decoder<DOCUMENT>` over the source's shared bytes: the load's own QPDF calls and error categories, ≈ 15 lines instead of the scoping's ≈ 30-line `pdf_editor_tools` variant | `page_count_source` ×4 (count, `damaged`, `password`, the right password → 1) |
| unload | `dpdf_parser_unload` detaches a terminal run, refuses while the attached run is running, forgets the id, then `engine.unload_document` | `unload done` (then the id is unknown), `unload running` (refused; `cancel`, then unload works), `view_after_unload` |
| `checks.yml` | `run_lifecycle` added to the no-Python target list | replay, §5.1 |

## 4. Deviations from the scoping report and the ledger

| # | Scoping / ledger | Built | Why |
|---|---|---|---|
| D1 | §5: Python conformance of the new verbs "every language" | the Python runner skips the 14 new verbs (`PENDING_4A3`, 30 rows skipped) | 4a.3 binds requests; the brief keeps Python out of scope. 4a.3 removes the set. |
| D2 | — | `_native` keeps the 3c surface over the new SDK: a `parser_3c` adapter stores `renderable` and the loaded ids; `run()` builds `PageRequest::all(doc, {renderable})` per loaded document | minimal change to keep `_native` compiling and its tests passing (brief); signatures and the stub are unchanged. One behaviour change: `run()` with no loaded document now raises `Error(invalid_argument)` (the C ABI needs n ≥ 1) instead of returning an empty run; no test does that. |
| D3 | §5 rows: `run_total` with a selection, an error-type row | folded into `select` (total = selection size) and into C++ `expect_status` (dynamic type on every error row) | L63 rule 1: fewer verbs, every runner pays for each |
| D4 | §5: `log_callback` "loading `not_a_pdf.bin`" | the trigger is `dpdf_page_count(not_a_pdf.bin)` | no parser needed; the same QPDF path and ERROR record |
| D5 | §3.2: default level | proved in C only (`default_level_case` before the setup), not as a TSV row | the runners set `FATAL` first (L53) and a row cannot run before that; the default is the library's, not a binding's |
| D6 | §1.2: `PageRequest::pages(doc, {…}, opts)` | `std::vector<std::int32_t>` | the C type; `{1, 3, 5}` works unchanged |
| D7 | §1.2: page out of range | `set_pages` rejects pages `< 1`; pages beyond the document are rejected at `dpdf_run_create` (the request does not know the document); `set_pages` with `n == 0` is an empty selection, as today's `page_numbers=[]` | — |
| D8 | brief: "never call a callback while holding an engine lock" | the C layer never holds its own locks (bookkeeping, log setter) on the thread that logs: load and unload release the bookkeeping mutex around the engine calls that log. **The engine itself still logs while holding `queue_mutex` during a load** (`docling_threaded_base.h` load paths, decoder logging inside `process_document_from_bytesio`), so a callback can run under it | scoping b7 (accepted by L60) keeps the QPDF load under `queue_mutex`; the spec's callback contract (no `dpdf_` call, no lock a `dpdf_` thread may hold) makes it deadlock-free. Moving the load out of the lock is an engine change this step does not need. **Host: confirm this reading.** |
| D9 | §3.1: SDK trampoline without a lock | as scoped, plus a setter-only mutex in the SDK | two concurrent setters could otherwise delete a box the library still calls; the trampoline never takes it, so no cycle with loguru's mutex |
| D10 | §3.4: ASan "against the existing library" (3b fix-up route) | `libdocling_pdf` itself instrumented (one TU), with `detect_container_overflow=0` | covers the new C-layer code; the container-overflow report is the known false positive between instrumented `std::vector` code and the uninstrumented bundled `libqpdf.a` (§5.3) |
| D11 | plan §6 `Run::cancel(doc)` | `Run::cancel_document(DocumentId)` | scoping §1.2's name (and the C name) |

## 5. Verification

Builds: `/tmp/step3b1/build-py` (Python on, C API on, Release) and `/tmp/step3b1/build-native` (Python off,
C API on), both rebuilt in full for the end-of-step checks; a fresh replay tree for `checks.yml`.

| Check | Result | Baseline |
|---|---|---|
| checkpoint `ca0d2ac`: `threaded_cancellation`, `worker_containment` (build-native) | 2/2 | — |
| checkpoint `c75218d`: `c_consumer`, `c_consumer_comma_locale`, `check_exports`, `sdk_conformance`, `font_init_concurrency` (build-native) | 5/5; C 80 rows 0 failures; C++ 80 rows + closed 0 failures | 49 rows |
| checkpoint `ed90ca3`: `run_lifecycle` | passed (20 iterations, 0.4 s) | new |
| ctest, Python on (`build-py`) | **20/20** | 19/19 (+ `run_lifecycle`) |
| ctest, Python off + C API on (`build-native`) | **12/12** | 11/11 (+ `run_lifecycle`) |
| `checks.yml` no-Python step replayed (fresh `cmake -S . -B /tmp/step4a2/replay/build-native` with the step's flags, Python packages disabled, its target list incl. `run_lifecycle`, `ctest --no-tests=error`) | **12/12** | 11/11 |
| `tests/test_unit_native_conformance.py` (in-tree modules refreshed by `uv sync --reinstall-package docling-pdf`; `strings` confirms the new library) | **62 passed, 29 skipped** (91) | 60 passed (49 rows + 11 tests); +2 `load_error` rows pass, the 29 other new rows skip (D1) |
| `_native` stub drift (`checks.yml`'s `nanobind.stubgen` step) | no drift | — |
| `uv run pytest tests/test_unit_*.py` | **1230 passed, 2 failed, 43 skipped** (1275) | 1228 / 2 / 14 (1244): +31 collected = the 31 new rows (2 pass, 29 skip) |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]`: the two known environment-dependent failures of every baseline | same |
| `uv run pre-commit run --all-files` | **all passed** | green |

### 5.1 TSan (macOS, Apple clang) and bite (b)

Route: a scratch script `/tmp/step4a2/san/build.sh <src root> <out> <flags>` outside CMake compiles
`src/capi/docling_pdf.cpp` into an instrumented `libdocling_pdf.dylib` (the engine is header-only, so the whole run
machinery is instrumented) and links `test_run_lifecycle.cpp`, `test_sdk_conformance.cpp` and `c_consumer.c`
against it; the bundled static libraries (`build-native`) are not instrumented. `TSAN_OPTIONS=halt_on_error=1`,
`-fsanitize=thread -g -O1`.

| Run | Result |
|---|---|
| `run_lifecycle … 200` (tree source) | **clean**: "200 iterations, 0 failures", no report, 3.1 s |
| `c_consumer`, `sdk_conformance` under TSan (once, cheap) | clean: 80 rows, 0 failures each |
| **bite (b)**: a scratch copy of `src/` with the nine bookkeeping `lock_guard`s on `parser->mutex` removed (the log mutex kept), `run_lifecycle … 200` | **caught**: rc 134, `WARNING: ThreadSanitizer: data race`: read of `parser->active` in `dpdf_run::~dpdf_run()` (`docling_pdf.cpp:150`) on the releasing thread (`release_races_load`) against the write in `dpdf_run_create` (`:706`) on the main thread |

### 5.2 ASan/UBSan (macOS, once)

The same script with `-fsanitize=address,undefined -fno-omit-frame-pointer`;
`ASAN_OPTIONS=halt_on_error=1:detect_container_overflow=0`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.

| Run | Result |
|---|---|
| `c_consumer` (request handles, run end, page after unload, the log callback) | 80 rows, 0 failures, no report |
| `sdk_conformance` (incl. `view_after_release`, `view_after_unload`, the SDK log callback box) | 80 rows + closed, 0 failures, no report |
| `run_lifecycle … 20` | 0 failures, no report |
| first attempt without `detect_container_overflow=0` | `container-overflow` in `std::vector<QPDFObjectHandle>` inside `qpdf::impl::Writer::enqueue` (uninstrumented `libqpdf.a`) on a worker: the documented false positive of mixing annotated and unannotated vectors; not ours |

## 6. Backlog candidates (L42; not entered in the ledger)

| Item | Class | Evidence |
|---|---|---|
| loguru's `current_verbosity_cutoff()` reads `s_max_out_verbosity` without its mutex on every log statement, while `add_callback`/`remove_callback` write it under the mutex: setting the log callback while workers log is a benign race of the B8 kind (a stale cutoff for one statement) | upstream (loguru) | `build/_deps/logurugitrepo-src/loguru.cpp:914-920`, `:1014-1018`; the spec says set the callback at startup (§1.7) |
| The engine logs while holding `queue_mutex` during a load (D8); a log callback therefore runs under an engine lock | pre-existing (b7, accepted) | `docling_threaded_base.h` `load_document_from_buffer` |
| `docling_threaded_base::cancel_document` accepts a loaded key that is not in the current run and adds it to `cancelled_keys` (harmless: nothing to remove, cleared at the run's end); the C ABI filters by the run's documents | pre-existing, latent | `docling_threaded_base.h` `cancel_document` |
| `_native.Parser.run()` with no loaded document raises `invalid_argument` (D2) | introduced, temporary until 4a.3 | `src/python/native.cpp` `parser_3c` |

No other bug was found. Nothing critical.

## 7. Proposed deletions for user decision

None. (Scoping's `do_thread_safe`, `release_native_memory_every_n_pages`, `native_memory.h` and the
parser/renderer split were not touched, per L60.)

## 8. Not verified

- Linux/libstdc++, GCC TSan/ASan, x86-64, MSVC (A7), CI (Q16). The Linux export check of the 12 new symbols is
  4a.4's container session; `check_exports` passed on macOS.
- The system-loguru build, where the default level and the callback may be shared with `pdf_parsers` (spec §1.7;
  4a.4, b14).
- The C ABI's `FATAL` path at `dpdf_run_create` (no fault-injection seam, as 4a.1) and a fatal run reaching a
  detached handle (by reading: the stored message is the engine's `fatal` result).
- Python for the new verbs (4a.3); the full `uv run pytest tests` (4a.4).
- No benchmark (L46).

Scratch trees: the sanitizer builds (3.3 GB) and the replay build (1.4 GB) were deleted; the build script and
the logs stay in `/tmp/step4a2/` (280 KB). The tree is clean apart from this report.
