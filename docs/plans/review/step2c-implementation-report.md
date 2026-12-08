# Step 2c (worker containment): implementation report

- Scope: ledger L30 (binding), with L23–L29 for the engine layout, the Python-free build and the L29 test seam; plan §14 "2c", §3 rule 3 (D-R7). The public `Run`/`FATAL` type (plan §6, step 4a) is out of scope and not touched.
- Base: `0f0ff29` on `main`. Code commits: `0a344b3`, `6f35cd7`; this report is the last commit. Nothing pushed; no branch, worktree or config edit; `LEDGER.md` and `HOST-PROMPT.md` not edited.
- Verdict: **done.** An exception that escapes a worker anywhere outside a page (per-worker cache construction, the page loop's own code, `publish_result`) now puts the run in a terminal fatal state instead of reaching `std::terminate`. The consumer and blocked producers wake, every worker joins, and Python iteration raises one `RuntimeError` naming the cause. The new C++ test passes in the normal and the no-Python build, 1000/1000 under 48-way load in both, and fails 1000/1000 per case with the catch-all removed.

## 1. Commits and files

| Hash | Subject | Files |
|---|---|---|
| `0a344b3` | feat(2c): contain worker failures outside a page in a terminal fatal state | `src/engine/docling_threaded_base.h` (+60/−5), `tests/cpp/test_worker_containment.cpp` (new, 205 lines), `CMakeLists.txt` (+6: target and ctest case `worker_containment`), `.github/workflows/checks.yml` (the no-Python step also builds `worker_containment`) |
| `6f35cd7` | test(2c): Python iteration raises RuntimeError on a fatal worker failure | `tests/test_unit_worker_containment.py` (new, 1 test), docstrings only in `app/pybind_parse.cpp` (both `get_task`) and `docling_pdf/pdf_parser.py` (`has_tasks`, `iterate_results`, `get_task`) |
| (this) | docs(2c): implementation report | this file |

Total code diff `0f0ff29..6f35cd7`: 7 files, +345/−10. `docling_threaded_parser.h` and `docling_threaded_renderer.h` are unchanged (see §2). Every commit used `git commit -s --trailer "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"` with the configured identity.

## 2. Design

**Thread entries.** `grep -rn "std::thread" src/` finds one: `docling_threaded_base::workers`. Every worker of every engine (parser, renderer, and test subclasses) is started by the one lambda in `docling_threaded_base::start_workers()`, which calls `Derived::worker_loop()` and then `finish_worker()`. The editor has no threads.

**Where the catch sits.** One `try { worker_loop(); } catch(const std::exception&) {...} catch(...) {...}` in that lambda (`docling_threaded_base.h:739-754`), then `finish_worker()` as before. It encloses the whole worker entry of both engines: the renderer's per-worker `freetype_font_cache`, `glyph_bbox_cache` and canvas pool construction, `take_task`, the per-page `try`, `publish_result` and `maybe_release_native_memory`. The per-page `catch(const std::exception&)` blocks in the parser and renderer are unchanged, so page errors stay per-page results. A non-`std::exception` thrown inside a page was not caught before (it terminated); it now becomes fatal through the `catch(...)`.

**The fatal state** (all under `queue_mutex`):
- `std::optional<std::string> fatal_error` (`:193`). `fail_run(cause) noexcept` (`:850-874`) records the first cause as `"threaded worker failed outside a page: " + cause` (`exc.what()`, or `"unknown exception"`); later failures keep the first. If building the message throws (out of memory), an empty message is stored, so the state still holds and nothing escapes.
- The run stops: as `shutdown_workers()` does, `fail_run` clears `task_queue` (other workers' `take_task` returns nothing, so they exit after their current page), evicts `results_queue` (destroyed after the lock is released) and sets `tasks_remaining = 0`. It then notifies both condition variables.
- Producers: `publish_result`'s wait predicate and its discard check include `fatal_error` (`:825`, `:830`), so a worker blocked on a full queue wakes and drops its result.
- Consumer: `get_task`'s wait predicate includes `fatal_error`; after waking it throws `std::runtime_error(*fatal_error)` (`:883-890`). `has_tasks` throws the same (`:790`), so a `while has_tasks(): get_task()` loop raises whether the failure came before or during the wait.
- Terminal: the state stays until `reset_after_completion()` clears it (`:707`), that is, when the last document is unloaded (`unload_all_documents`, or `unload_document` of the last key). The engine can then be loaded and run again. `cancel_document` is a no-op in the fatal state (`:533`), so it cannot drive `tasks_remaining` negative.
- Shutdown, destroy, unload: `tasks_remaining == 0` lets `unload_*` pass `validate_unload_state` and join; `shutdown_workers` is unchanged and joins. Both are tested after a fatal state (§3).

**Python.** No binding code changed. pybind11 maps `std::runtime_error` to `RuntimeError`; the throwing `get_task` lambdas hold a `gil_scoped_release`, whose destructor reacquires the GIL during unwinding. `DoclingThreadedPdfParser.iterate_results()` therefore raises one `RuntimeError` and ends. Only docstrings were updated. No new public API.

**Injection.** No production hook was needed, and none was added. The C++ test injects through
- a test subclass of `docling_threaded_base` (the `gated_parser` pattern of `test_threaded_cancellation.cpp`) whose `worker_loop` calls two `std::function` hooks: `construct_worker_cache` before the page loop and `before_publish(page)` right before `publish_result`;
- the real `docling_threaded_renderer` with `render_config.glyph_bbox_cache_capacity = SIZE_MAX`. The per-worker `glyph_bbox_cache` constructor calls `heap_.reserve(capacity)`, which throws `std::length_error`, so the real renderer fails in its real per-worker cache construction. The Python test uses the same lever.

Both are deterministic, with no sleeps and no environment variables. A throw *inside* `publish_result` was not added as a hook. From the catch's point of view it is the same as a throw right before it: the same claimed page, no lock held at the throw (a `unique_lock` would unwind it anyway). A hook there would be one line (an L29-style `on_publishing()` no-op) if the reviewer wants one.

## 3. Tests

`tests/cpp/test_worker_containment.cpp`, ctest `worker_containment` (TIMEOUT 30, `DOCLING_PDF_RESOURCES` as for `threaded_cancellation`), under `DOCLING_PDF_BUILD_THREADED_TESTS`. `main` installs `std::set_terminate` with a handler that prints `std::terminate was called` and `_Exit(1)`.
1. `throw_while_constructing_worker_cache`: 2 workers, both throw `std::runtime_error("cache construction failed")` before the page loop. A consumer blocked in `get_task` gets `RuntimeError` with exactly `threaded worker failed outside a page: cache construction failed`. `has_tasks` and `get_task` then report the same cause, `cancel_document` is a no-op, `unload_all_documents` joins, `all_scheduled_work_completed()` is true, and the same engine then runs a new one-page batch normally.
2. `throw_non_std_exception_around_publish_with_full_queue`: 3 workers, result capacity 1, pages 0–2. Pages 0 and 1 reach publication (one fills the slot, the other waits for capacity); page 2's worker then throws `42` (non-`std`). Nothing is consumed, so only the fatal state can release the waiting producer. `has_tasks` (spun until it throws, bounded by the ctest timeout) and `get_task` report `... unknown exception`; `unload_all_documents` must join all three workers.
3. `real_renderer_fails_constructing_worker_cache`: the real `docling_threaded_renderer` on an in-memory 1-page PDF; `get_task` throws with the fatal prefix; the renderer is destroyed without an unload (shutdown path).

`tests/test_unit_worker_containment.py` (1 test): a `DoclingThreadedPdfParser` whose private `_parser` is replaced by a `_threaded_pdf_renderer` built with the same impossible `glyph_bbox_cache_capacity`. The public `ThreadedPdfParserConfig` copies only a fixed set of render fields (`_copy_render_config`), so the private swap is needed; it uses only existing private names. `list(parser.iterate_results())` raises `RuntimeError` matching `threaded worker failed outside a page`; `get_task()` raises again; `unload(key)` returns true and `all_scheduled_work_completed()` is true.

## 4. Verification

Host: macOS 27.0 arm64, Apple clang 21.0.0, CPython 3.15.0 from `uv.lock`, bundled dependencies. Scripts and logs in `/tmp/step2c/`.

**Full check** (`/tmp/step2c/check.sh final`, the 2b method, from scratch at `6f35cd7`): `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`; fresh `/tmp/step2c/build-cpp` configured with `-DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_{THREADED,STRUCTURE}_TESTS=ON -DDOCLING_PDF_BUILD_{MEMORY_PROBE,BLEND2D_TESTS}=ON -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=.venv/bin/python3 -Dpybind11_DIR=…`, built, `ctest --no-tests=error --output-on-failure`; `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`; `uv run --no-sync pre-commit run --all-files`.

| Check | Baseline (`0f0ff29`, L30) | Final `6f35cd7` |
|---|---|---|
| clean build | ok | ok |
| ctest, normal build | 11/11 | **12/12** (+`worker_containment`, 0.42 s) |
| pytest | 1289 passed, 2 failed, 15 skipped | **1290 passed, 2 failed, 15 skipped** (565 s) |
| `SKIPPED`/`FAILED` lines | 2b final list | identical (diffed against `/tmp/step2b-fixup/sf-final.txt`) |
| pre-commit | passed | passed |
| ctest, `build-native` (checks.yml step, Python off) | 3/3 | **4/4** |

- The 2 failures are the known environment-dependent `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`.
- `git status` was clean after the run.

**No-Python build** (`/tmp/step2c/native.sh 6f35cd7`): a `git archive` of `6f35cd7`, `PATH` without any `python*`/`pip*`/`pydoc*` tool (`command -v python3 python` finds nothing), `DOCLING_PDF_RESOURCES` unset, then exactly the `checks.yml` step: `cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON`, `cmake --build build-native --target threaded_cancellation worker_containment resource_lookup --parallel 4`, `ctest --test-dir build-native --no-tests=error --output-on-failure`. Configure, build ok; **4/4 passed**; 0 libpython links (`otool -L`) in `worker_containment` and `threaded_cancellation`.

**Load loop** (`/tmp/step2c/loop.sh <binary> 1000`: `seq 1000 | xargs -P 48`, each run a separate process, any nonzero exit counted):

| Binary | Runs | Failures |
|---|---|---|
| `worker_containment`, normal build (dev build of `0a344b3`) | 1000 | 0 |
| `threaded_cancellation`, normal build (dev build of `0a344b3`) | 1000 | 0 |
| `worker_containment`, final normal build | 1000 | 0 |
| `threaded_cancellation`, final normal build | 1000 | 0 |
| `worker_containment`, no-Python build | 1000 | 0 |
| `threaded_cancellation`, no-Python build | 1000 | 0 |

The final normal-build loops ran while the no-Python build was compiling (more CPU contention).

**Bite check** (catch-all removed, `worker_loop()` called bare; everything else the same):
- Whole test, normal build: 1000 runs, **1000 failures**, all `rc=1` with `std::terminate was called` (once or twice per run; both cache-construction workers terminate).
- Per case (`/tmp/step2c/bite.sh`: the no-Python tree, patched to drop the catch-all and to run one case chosen by `argv[1]`): `cache` 1000/1000 failures, `publish` 1000/1000, `renderer` 1000/1000, each `rc=1` with `std::terminate was called`. With no case selected, the patched binary exits 0, so the failures come from the cases.
- The fixed binaries pass all three cases in the same loop (table above).

## 5. Deviations

- No production injection hook (L30 suggested "e.g." one). The test subclass's `worker_loop` and the renderer's real cache constructor already give deterministic throws outside a page, so a hook would be unused code. See §2 for the one-line hook inside `publish_result` if wanted.
- Two small behaviours beyond the bare minimum, both needed for a consistent terminal state: `cancel_document` is a no-op after a fatal failure, and unloading the last document clears the state, so the engine can run again.
- Queued results are discarded at the fatal failure (as at shutdown) instead of being delivered before the error. The run is over; the plan §6 FATAL result in 4a can revisit this.

## 6. Open items for the reviewer

1. Is throwing from `has_tasks` acceptable, or should only `get_task` throw? Throwing from both means a `while has_tasks(): get_task()` loop raises once in either order. A loop that catches the `get_task` error and goes on still ends, because the next `has_tasks` raises too.
2. Keep or deliver buffered results on a fatal failure (§5)?
3. Fatal-state clearing on the last unload: right for today's reusable engine, but 4a's `Run` may want the state per run instead.
4. The renderer and Python tests rely on `glyph_bbox_cache` reserving its capacity in its constructor. If that constructor stops reserving, those two tests stop failing the worker; the C++ subclass cases still cover the base. A comment in both tests names the dependency.
5. Case 2 cannot prove that the page-1 producer is *inside* the wait when the fatal state is set. Either it is blocked and the fatal notify wakes it, or it arrives later and sees `fatal_error` in the predicate. Without consumption, only the fatal state can release it in both orders, and the join proves that.

## 7. Not verified

- Windows (MSVC or MinGW) and Linux: not built or run. The Python-free container route of 2b was not rerun. The change is header-only C++20 with standard-library facilities only.
- CI: not run (nothing pushed). The `checks.yml` edit (one more build target) was run locally only, as the identical commands.
- TSan/ASan: not run for this step.
- The Python test was not bite-checked against an extension built without the catch-all. Without the catch-all the process aborts in `std::terminate`, as the C++ bite check shows for the same renderer path.
