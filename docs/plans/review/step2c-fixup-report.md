# Step 2c fix-up: report

- Scope: ledger L31 (binding), with L30 and the L29 hook pattern. Source: `review/step2c-external-review-validation.md`.
- Base: `6b95051` on `main`. Code commits: `a6e7f9d`, `f887d4a`; this report is the last commit. Nothing pushed; no branch, worktree or config edit; `LEDGER.md` and `HOST-PROMPT.md` not edited.
- Verdict: **done.** Both L31 fixes are applied exactly as the validator specified; all checks match the expected numbers; the new hook bites 300/300.

## 1. Commits

| Hash | Subject | Change |
|---|---|---|
| `a6e7f9d` | fix(2c): clear the result queue in place in fail_run | `src/engine/docling_threaded_base.h` `fail_run()`: the default-constructed `std::deque<ResultType> evicted` and the swap are gone; `results_queue.clear()` in place, with a one-line comment (a fresh deque allocates on libstdc++). `shutdown_workers` unchanged. |
| `f887d4a` | test(2c): gate the full-queue throw on an on_publish_waiting hook | `docling_threaded_base.h`: no-op `on_publish_waiting()` beside `on_unload_joining()`; `publish_result` calls it through `Derived` with `queue_mutex` held, only when the capacity predicate is false, right before `cv_results_consumed.wait`. `tests/cpp/test_worker_containment.cpp` case 2: `failing_engine` forwards the hook to a `std::function`; pages 0/1 no longer signal; page 2's worker waits on a `std::binary_semaphore` released by the hook (5 s bound) before `throw 42`. No sleeps. |
| (this) | docs(2c): fix-up report | this file |

Diff stat `6b95051..f887d4a`: 2 files, +16/−7. The diffs are the validator's `/tmp/v2c/fix1.diff` and `hook.{base,test}.diff`, applied unchanged with `patch -p1`.

Each commit used `git commit -s --trailer "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"` as the configured user. Each code commit was built incrementally (`cmake --build /tmp/step2c/build-cpp`) and passed ctest 12/12 before committing.

Why the hook makes case 2 deterministic: the hook runs under `queue_mutex`, and `fail_run` must take `queue_mutex`, which the waiting producer releases only atomically inside `wait`; so the fatal state is always set while a producer is blocked, and only `fail_run`'s `cv_results_consumed.notify_all()` can release it.

## 2. Verification

Host: macOS 27.0 arm64, Apple clang 21.0.0, CPython 3.15.0 from `uv.lock`. Scripts and logs in `/tmp/step2c-fixup/` (copies of the 2c scripts with paths changed; `loop.sh` now adds a per-run `perl alarm`, rc 142 = hang).

**Full check** (`check.sh final` at `f887d4a`, the 2c method from scratch: `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`; fresh `/tmp/step2c-fixup/build-cpp` with the 2c CMake flags; `ctest --no-tests=error --output-on-failure`; `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`; `uv run --no-sync pre-commit run --all-files`):

| Check | Expected | Result |
|---|---|---|
| clean build, CMake build | ok | ok |
| ctest, normal build | 12/12 | **12/12** |
| pytest | 1290 passed, 2 failed, 15 skipped | **1290 passed, 2 failed, 15 skipped** (573 s) |
| `SKIPPED`/`FAILED` lines | 2c list | identical to `/tmp/step2c/sf-final.txt` |
| pre-commit | green | **all hooks passed** |
| ctest, `build-native` (Python off) | 4/4 | **4/4** |

- The 2 failures are the known `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`.
- `git status` clean after the run.

**No-Python build** (`native.sh f887d4a`): `git archive` of `f887d4a`, no `python*`/`pip*`/`pydoc*` on `PATH` (`command -v` finds none), `DOCLING_PDF_RESOURCES` unset, the `checks.yml` step: `cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON`, build of `threaded_cancellation worker_containment resource_lookup`, ctest: configure and build ok, **4/4 passed**, 0 libpython links (`otool -L`) in both test binaries.

**Load loop** (`seq N | xargs -P 48`, one process per run, 30 s alarm, rc histogram):

| Binary | Runs | Result |
|---|---|---|
| `worker_containment`, no-Python build | 1000 | 1000 rc=0 |
| `threaded_cancellation`, no-Python build | 1000 | 1000 rc=0 |
| `worker_containment`, normal build | 1000 | 1000 rc=0 |
| `threaded_cancellation`, normal build | 1000 | 1000 rc=0 |

The no-Python loops ran while the full check's pytest was running (extra CPU load).

**Bite check of the hook.** In the scratch no-Python tree only (the repo was never mutated): deleted `fail_run`'s `cv_results_consumed.notify_all();` (`docling_threaded_base.h:878`), rebuilt `worker_containment` as `wc_bite`, then restored the header (`cmp` equal to the original and to the repo file).
- `wc_bite`, 300 runs, same 48-way loop, 10 s alarm: **300/300 hang (rc 142)**. Run under the same pytest load as above.
- Which case hangs: `sample` of a hung process shows `main` in `failing_engine::unload_all_documents()` (the join) and one worker in `condition_variable::wait` from the worker entry (the inlined `publish_result` wait). Only case 2 has a producer blocked on a full queue; cases 1 and 3 pass in the mutant.
- The fixed binaries pass 1000/1000 (table above).

## 3. Deviations

None from L31. Not added, per L31: an allocation-failure test, a consumer wake-up hook, any change to `shutdown_workers`, anything for finding 3 (→ 4a).

## 4. Not verified

- Windows, Linux/libstdc++ (the allocation-free `clear()` rests on the validator's GCC 14.4.1 probe), MSVC STL: not built or run here.
- CI: not run (nothing pushed).
- TSan/ASan: not run.
- The bite check ran in the no-Python build only (the code is header-only and identical in both builds).
- The read-only Codex check of the fix-up (L31) is the host's next step, not done here.
