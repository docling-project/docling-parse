# Step 4a.1 implementation report: engine run contract and legacy port

Base `f013db7` (tree clean). Inputs: L60 (overrides the scoping report where they differ), L59, L42, L40, L30–L32;
`review/step4a-scoping.md` §1.2, §2.1, §3.3, §3.4, §5 (4a.1 row), §6 (4a.1 row), §7 b5, b8, b10, b12; plan §6, §10,
§14 (migration rule). Route: macOS arm64 (Apple M3 Max), Apple clang, CMake 3.31.1, CPython 3.15.0 (`.venv`). No
Linux, Windows or container run (brief). MSVC: not verified (A7).

**Verdict: done.** The engine's `has_tasks`/`get_task` and the `-1` sentinel are gone; a typed
`start_run`/`next`/`cancel_run`/`end_run` replaces them, every caller of scoping §2.1 is ported, L31 is fixed with
a seam and a bite, page-error messages are 1-based. Every check equals the baseline, minus the one deleted test.

## 1. Commits

| Commit | Content |
|---|---|
| `91f5cc4` | engine run contract (`src/engine/docling_threaded_base.h`, both pipelines); L31 fix; the C ABI on the new calls; pybind11 `next_result()`; `iterate_results`; `run_scaling`; C++ and Python tests; the frozen replay's drain (16 files, +495/−271) |
| `56d022b` | `README.md` (line 165's sentence, a v7→v8 migration bullet), `docs/api/spec.md` §1.3 page-error sentence |
| `f92ea73` | `tests/test_regression_threaded_parse.py`: the unload-during-iteration test keeps a page outstanding (D9) |
| (this report) | `docs/plans/review/step4a1-implementation-report.md` |

All as the configured user with `-s` and the `Co-Authored-By` trailer. `91f5cc4` is marked `!` with a
`BREAKING CHANGE:` paragraph (public `has_tasks()`/`get_task()` removed), as `0f93181` (2d) was; with
`version_source = "tag_only"` the next release stays 8.0.0. The tree was a single code commit because the engine,
the pybind11 module and `pdf_parser.py` do not build or import separately once `has_tasks` goes.

## 2. The engine contract as built

`namespace docling` (`docling_threaded_base.h`):

```cpp
enum class run_state { page, page_error, done, cancelled, fatal };
struct run_request { std::string key; std::vector<int> pages;   // 0-based
                     std::shared_ptr<const pdflib::decode_config> config; };

void start_run(std::vector<run_request> requests);  // throws: a run exists, unknown key, no thread could start
bool has_run() const;
std::vector<run_request> scheduled_run() const;     // one request per loaded document, load-time selection
std::pair<run_state, ResultType> next();            // blocks; no sentinel, no throw
void cancel_run();                                  // any thread
void end_run();                                     // cancel, join, reset
```

- **Tasks are `{uint32 request, int32 page}`** (b5); `take_task()` hands the worker `{const run_request*, page}`.
  `run_requests` is immutable while workers run (they read it without the lock, as `key2doc`). Workers decode with
  `*request->config`; the engine's own `config` still drives `maybe_release_native_memory` (A5, untouched).
- **`next()`**: `page` or `page_error` (by `result.success`) with the result; `fatal` with the cause in
  `error_message` (the same string `get_task` threw), repeated until the run ends; `cancelled` after `cancel_run`
  (or destruction); `done` otherwise, also with no run. A run that every `cancel_document` emptied ends `done`.
- **`cancel_run()`**: a no-op without a run, on a fatal run and once nothing is outstanding (`tasks_remaining == 0`:
  done or already cancelled). Otherwise it marks the run cancelled, adds every request's key to `cancelled_keys`
  (claimed pages are discarded at publication, as with `cancel_document`), clears the task queue, swaps out the
  buffered results and destroys them after unlocking (L32 pattern), and wakes both condition variables.
- **`end_run()`**: `cancel_run()`, then joins the workers under the `unloading` flag (so no load or unload overlaps
  the join, as `join_workers_for_unload` does) and calls the existing `reset_after_completion()` (which now also
  clears `run_requests` and the cancelled flag). The engine then takes a new run.
- **Legacy rules kept unchanged:** loads are refused while a run exists (`started`), including after `done`; a run,
  and a fatal state, end when the last document is unloaded; `cancel_document` keeps its rules (now matching tasks
  by `run_requests[task.first].key`); a document cancelled before the run starts is skipped by `start_run`, as
  `build_task_queue` did.
- **Seams** (no-ops, called through `Derived` like `on_unload_joining`/`on_publish_waiting`, which stay):
  `on_worker_starting(int index)` under `queue_mutex` before each thread starts (a throw stands for a failed
  `std::thread` start); `on_consumer_waiting()` under `queue_mutex` just before `next()` waits.

### 2.1 L31: thread-start failure

`start_run` builds the queue and starts the threads under `queue_mutex` (as `has_tasks` did). Any exception from
building the queue, the seam or `workers.emplace_back` is caught on the caller thread: the queue and
`tasks_remaining` are cleared, `unloading` is set, the lock is released, the workers already started are woken and
joined (they find an empty queue), and the run state is reset (`started`, `fatal_error` in case a started worker
failed meanwhile, `claimed_pages`, `run_requests`; `cancelled_keys` is kept so a cancel before the failed start still
holds). It then throws `std::runtime_error("could not start the run: <cause>")`. Nothing is left started, so the
next `start_run` works and no page is dropped silently.

- **C ABI:** `dpdf_run_create` maps the throw to `FATAL` (as before) and now sets `run_created` only **after** a
  successful start, so the parser stays usable (the latent 3b bug at `src/capi/docling_pdf.cpp:410-413`).
- **Legacy Python:** `iterate_results()` raises `RuntimeError` naming the cause (L30 contract).

### 2.2 1-based page-error messages (b10)

`"Error decoding page " + std::to_string(page_number + 1)` (parser) and `"Error rendering page …"` (renderer); the
category stays `UNKNOWN`. No test matched the text (`git grep`). `spec.md` §1.3's "3b limits" sentence, which said
the message names the 0-based page, now says 1-based.

## 3. Callers

| Caller | Port |
|---|---|
| C ABI (`src/capi/docling_pdf.cpp`) | `dpdf_run_create`: `start_run(scheduled_run())` (one request per loaded document with all pages, the 3b run); `dpdf_run_next`: `next()`; `fatal` → `FATAL` with the cause; `done`/`cancelled` → `DONE` (this ABI has no cancel; only destruction cancels). 3b behaviour unchanged; no public surface change. |
| pybind11 `_threaded_pdf_parser`, `_threaded_pdf_renderer` | `has_tasks`/`get_task` replaced by `next_result()` (one template, `next_legacy_result`): on the first call it starts the legacy run (`has_run()` checked and `start_run(scheduled_run())` called with the GIL held, as `has_tasks` did, so two Python threads cannot both start); `next()` runs with the GIL released; returns `None` at `done`/`cancelled`, raises `RuntimeError(cause)` on `fatal`. The render docstring example uses `next_result()`. |
| `DoclingThreadedPdfParser.iterate_results` | `while (raw := self._parser.next_result()) is not None: yield …`: same results, same `RuntimeError` on fatal, ends where the sentinel ended it. |
| public `has_tasks()`, `get_task()` | deleted; the `all_scheduled_work_completed` docstring rewords its `has_tasks` reference. |
| `app/run_scaling.cpp` | `start_run(scheduled_run())` + `next()`; a fatal run throws (it threw from `get_task` before); the post-run drain loops while `next()` returns pages. Smoke run: `--mode all --threads 1,4 -l 20` on `tests/data/regression`, every mode completes, 0 errors. |
| `tests/cpp/test_locale.cpp`, `test_page_finalization.cpp`, `probe_retained_memory.cpp` | mechanical; a fatal state fails the test (`require`) or throws (probe), as `get_task`'s throw did. |
| `tests/cpp/test_threaded_cancellation.cpp`, `test_worker_containment.cpp` | ported, plus the new rows (§4). |
| `tests/test_unit_threaded_cancellation.py` | `test_cancel_between_has_tasks_and_get_task` deleted (scoping §2.1: one `next()` has no such window; the engine row "cancel wakes a waiting consumer" covers the wake-up). The other starts go through `next(parser.iterate_results())` (D3). |
| `tests/test_unit_worker_containment.py` | `list(parser.iterate_results())` twice. |
| `tests/test_regression_threaded_parse.py:404` | a second one-page document is loaded, then `next(parser.iterate_results())`; the unload raises as before (D9). |
| frozen replay `run_performance_benchmarking_with_docling_settings.py:1330` | `for _ in parser.iterate_results(): pass` (b12): a no-op drain after full consumption, so the measured work is unchanged. **The frozen spec text `docs/performance_benchmarks/python-binding-gate.md:25` still says "drain (`has_tasks`/`get_task`)"; it is left as frozen (b12).** |
| `README.md:165`, `pdf_parser.py:1589` docstring | reworded; plus one v7→v8 migration bullet (D7). |

`git grep 'has_tasks\|get_task'` outside `docs/plans/` and `.plans/completed/` (historical) finds only the frozen
spec line.

## 4. Tests added

Engine level, deterministic, through the seams (scoping §3.3, §3.4):

| Test (file) | Case | Bite |
|---|---|---|
| `cancel_run_wakes_waiting_consumer` (`test_threaded_cancellation.cpp`) | empty queue: the worker holds the only page; the consumer waits in `next()` (`on_consumer_waiting`); `cancel_run` from the main thread wakes it within 2 s with `cancelled`; `cancelled` repeats; `end_run` joins | (a) |
| `cancel_run_with_full_queue_then_second_run` (same) | full queue (`max_pending_results` 1): a producer waits for capacity (`on_publish_waiting`); a second `start_run` throws; `cancel_run` twice; `next()` → `cancelled`; `end_run` joins (a producer left blocked would hang the join); a second run delivers pages 0, 1, 2; `cancel_run` after `done` is a no-op | — |
| `thread_start_failure_rolls_back(0)`, `(1)` (`test_worker_containment.cpp`) | `on_worker_starting` throws `std::system_error` at worker 0 (no worker started) and at worker 1 (one started): `start_run` throws "could not start the run: thread start…", `has_run()` is false, the started worker joined; a second run delivers all three pages | L31 |

The existing rows (cancel of one of two documents with a full queue; destroy with a full queue; fatal state from
cache construction and around publication; the real renderer's fatal) run unchanged in substance on the new calls.
The full-queue fatal row now spins on `all_scheduled_work_completed()` instead of `has_tasks()` (D4).

## 5. Verification

| Check | Result | Baseline |
|---|---|---|
| ctest, Python on + C API (`/tmp/step3b1/build-py`, all targets rebuilt, incl. `run_scaling`, `probe_retained_memory`, `pdf_parsers`) | **19/19** | 19/19 |
| ctest, Python off + C API on (`/tmp/step3b1/build-native`, the `checks.yml` target list) | **11/11** | 11/11 |
| `uv run pytest tests/test_unit_*.py` at `56d022b` (`f92ea73` touches no unit test; in-tree modules rebuilt by `uv sync --reinstall-package docling-pdf`; `strings` confirms both in-tree binaries carry the final engine) | **1228 passed, 2 failed, 14 skipped** (1244) | 1246 collected: the deleted test was parametrised twice (parse, render) |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]`: the two known environment-dependent performance-report failures of every baseline (`1292/2/15`, `1350/2/15`) | same |
| `tests/test_regression_threaded_parse.py` (incl. the parity gate `test_threaded_reference_documents_from_filenames`; corpus present) | **15 passed** (177 s) after `f92ea73`; the first run at `56d022b` gave 14 passed, 1 failed (D9) with the parity gate passing | 15 passed |
| `tests/test_regression_threaded_render.py` | **22 passed** (254 s) | 22 passed (3a.2: 56/1 over three files, minus `test_regression_parse.py`'s 19/1) |
| affected pytest during the work: `test_unit_threaded_cancellation.py`, `test_unit_worker_containment.py`, `test_unit_threaded_page_range.py`, `test_unit_render_worker_exit.py`, `test_unit_native_conformance.py` | 83 passed, 1 skipped | — |
| `uv run pre-commit run --all-files` (after `f92ea73`) | **all passed** (ruff format, ruff, mypy, uv-lock, locale lint) | green |

### 5.1 TSan and bites (macOS, Apple clang, L40-sized)

Route as 3b.2 §4.4: a scratch script `/tmp/step4a1/tsan/build.sh <src root> <out>` outside CMake compiles
`tests/cpp/test_threaded_cancellation.cpp` and `test_worker_containment.cpp` with the CMake target's own defines and
includes plus `-fsanitize=thread -g -O1`, against the bundled static libraries of `build-native` (not instrumented;
the engine is header-only, so the whole run machinery is in the instrumented TU). `TSAN_OPTIONS=halt_on_error=1`,
`DOCLING_PDF_RESOURCES` set. Bites were built from scratch copies of `src/` and `tests/cpp/`; the tree was never
edited for them (`diff -r` shows only the bite lines).

| Run | Result |
|---|---|
| tree source, 50 runs of each test | **clean**: 0 failures, no report |
| **bite (a)**: `cv_results_available.notify_all()` removed from `cancel_run` (1 line) | `threaded_cancellation` rc=1: "cancel_run did not wake the consumer" (the test waits 2 s instead of hanging to the ctest timeout) |
| **L31 bite**: `start_run`'s rollback replaced by `throw;` (the pre-4a.1 behaviour: the exception escapes with the run half started) | `worker_containment` rc=1: "a thread start failure was not reported: thread start: Resource temporarily unavailable" (index 0: nothing started, the run left `started`) |
| instrumentation check: `take_task()` without its `lock_guard` (1 line) | `worker_containment` rc=134: `WARNING: ThreadSanitizer: data race`, write in `deque::pop_front` ← `take_task()` (`docling_threaded_base.h:901`) on two workers. (`threaded_cancellation` alone stays clean there: its single worker is ordered by the test's semaphores.) |

## 6. Deviations from the scoping report

| # | Scoping | Built | Why |
|---|---|---|---|
| D1 | §2.3, §6: delete `do_thread_safe` in 4a.1 | not touched | L60 (host, following A5) |
| D2 | §3.3: on a start failure "record the fatal message"; message "could not start worker thread: …" | no fatal state is recorded; the exception says "could not start the run: <cause>" | after the rollback no run exists, so no caller can read a fatal state; the exception is the report. The `try` also covers building the queue (an allocation failure there would otherwise leave stale tasks), hence "the run" rather than "worker thread". |
| D3 | §2.1: Python start sites "port to `iterate_results()`" | `test_worker_join_releases_the_gil` uses a two-page document: an empty first page is consumed with `next(parser.iterate_results())` to start the run, the slow second page keeps the worker busy during the join. `test_start_during_stream_read_rejects_load` and `test_scheduled_work_status` start the same way and count the consumed page. | no public call starts a run without consuming a result any more; the slow page must still be in progress when the join starts (the heartbeat assertion fails otherwise, so a pass implies a real join wait). |
| D4 | — | `throw_non_std_exception_around_publish_with_full_queue` spins on `all_scheduled_work_completed()` | `next()` would consume page 0 and free capacity, which the test must not do; the spin still ends only if the fatal state releases the blocked producer. |
| D5 | §2.1: pybind11 `next_result()` "GIL released" | the GIL is released only around `next()`; the lazy start (`has_run` + `start_run`) runs with it held | as today's `has_tasks`; it keeps "check, then start" atomic between Python threads without an engine-side "start if idle" mode. |
| D6 | — | results carry no request index | nothing reads it in 4a.1. 4a.2 needs one (per-request `renderable` for `dpdf_page`); it is one field set from `request` in each worker. |
| D7 | §2.1 docs: `README.md:165` and the docstring | also a README v7→v8 bullet and `spec.md` §1.3's page-error sentence | both became false with this sub-step (a removed public method; the message is now 1-based). |
| D8 | — | `dpdf_run_next` maps `cancelled` to `DONE` | the 3b ABI has no cancel and no `CANCELLED` state (4a.2 adds it); only destruction cancels, which a live run's retained parser rules out. |
| D9 | §2.1: `test_regression_threaded_parse.py:404` "start through one `next()` of `iterate_results()`" | the test also loads page 1 of `LARGE_SAMPLE_PDF` | `SAMPLE_PDF` has one page: consuming it left nothing outstanding, so the unload succeeded and the test failed (first regression run). The second document keeps one page outstanding, as `has_tasks()` did. |

Not a deviation but worth knowing: the renderer pipeline overrides `extract_font_programs`, `extract_bitmap_pixels`
and `bitmap_target_pixels_per_unit` in its **engine** config (constructor). The legacy run uses that config
(`scheduled_run()`), so behaviour is unchanged; a future caller handing the renderer its own per-request config must
apply the same overrides (the renderer merge is 4c).

## 7. Not verified

- The C ABI half of L31 (`run_created` after the start): no seam reaches `dpdf_run_create`'s start failure without a
  production fault-injection hook in `libdocling_pdf`, which scoping §1.3 rejects; checked by reading (two lines
  moved) and covered at the engine level.
- Linux/libstdc++, GCC TSan, x86-64, MSVC (A7), CI (Q16). TSan covers the two engine tests only; the C ABI and SDK
  under TSan are 4a.2's exit.
- ASan (no new memory ownership: `run_requests` lives until the workers joined; results move as before).
- The full `uv run pytest tests` (4a.4, per the brief).
- `run_scaling` numbers (smoke run only; no benchmark comparison, L46).

## 8. Backlog candidates (L42)

| Item | Class | Evidence |
|---|---|---|
| A legacy run stays "started" after `done` until every document is unloaded, so a `DoclingThreadedPdfParser` cannot load more documents between batches without unloading all. Kept as is (Docling's usage loads, iterates, unloads). | pre-existing (legacy design) | `validate_load_state`, `reset_after_completion` only on the last unload |
| The renderer applies its decode overrides to the engine config only (see §6 note). | introduced by 4a.1's per-request config, latent (no caller passes its own config to the renderer) | `docling_threaded_renderer.h:65-80` |

No other bug was found on the way.
