# Step 2c second fix-up: report

- Scope: ledger L32 (binding), with L31 and L30. Source: `review/step2c-fixup-external-review-validation.md` (option (b) and the probe).
- Base: `261b857` on `main`. Code commits: `a836e60`, `0c555e6`; this report is the last commit. Nothing pushed; no branch, worktree or config edit; `LEDGER.md` and `HOST-PROMPT.md` not edited.
- Verdict: **done.** Option (b) and the probe are applied exactly as the validator specified; all checks match the expected numbers; the probe bites 300/300 against the old `fail_run`.

## 1. Commits

| Hash | Subject | Change |
|---|---|---|
| `a836e60` | fix(2c): destroy buffered results outside queue_mutex in fail_run | `src/engine/docling_threaded_base.h` `fail_run()`: `results_queue.clear()` removed from the locked block; after the two notifies, a loop takes `queue_mutex`, moves the front result out, `pop_front`s, unlocks, and lets the result die unlocked, until the queue is empty. No allocation; the rest unchanged. |
| `0c555e6` | test(2c): probe that buffered results die outside queue_mutex | `tests/cpp/test_worker_containment.cpp` `failing_engine::worker_loop`: every result gets a null `page_decoder` with a deleter that calls `all_scheduled_work_completed()` from a `std::async` thread and `require`s it to finish within 5 s. |
| (this) | docs(2c): second fix-up report | this file |

Diff stat `261b857..0c555e6`: 2 files, +12/−1. The diffs are the validator's `/tmp/v2c-fx/fixb.diff` and `probe.diff` (path prefixes adjusted), applied unchanged with `patch -p1`.

Each commit used `git commit -s --trailer "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"` as the configured user. Before each code commit: normal CMake build (`/tmp/step2c-fixup2/build-cpp`, the 2c flags) and ctest **12/12** (`a836e60` with the unchanged test, the probe stashed; `0c555e6` incremental).

## 2. Verification

Host: macOS 27.0 arm64, Apple clang 21, CPython from `uv.lock`. Scripts and logs in `/tmp/step2c-fixup2/` (`check.sh`, `native.sh`, `loop.sh`: copies of `/tmp/step2c-fixup/` with paths changed).

**Bite check** (no-Python CMake build of the working tree, `/tmp/step2c-fixup2/bite-build`, target `worker_containment`; 48-way loop, 30 s alarm, `DOCLING_PDF_RESOURCES` set):

| Binary | Source | Runs | Result |
|---|---|---|---|
| `wc_probe_unfixed` | `261b857` + probe | 300 | **300/300 fail, rc 1**; a second 300-run pass captured stderr: 300× "a result was destroyed under queue_mutex" |
| `wc_probe_fixed` | fix + probe | 300 | 300 rc=0 |

**Full check** (`check.sh final` at `0c555e6`: `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`; fresh `/tmp/step2c-fixup2/build-cpp` with the 2c CMake flags; `ctest --no-tests=error --output-on-failure`; `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`; `uv run --no-sync pre-commit run --all-files`):

| Check | Expected | Result |
|---|---|---|
| clean build, CMake build | ok | ok |
| ctest, normal build | 12/12 | **12/12** |
| pytest | 1290 passed, 2 failed, 15 skipped | **1290 passed, 2 failed, 15 skipped** (573 s) |
| `SKIPPED`/`FAILED` lines | first fix-up list | identical to `/tmp/step2c-fixup/sf-final.txt` |
| pre-commit | green | **all hooks passed** |
| ctest, `build-native` (Python off) | 4/4 | **4/4** |

- The 2 failures are the known `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`.
- `git status` clean after the run.

**No-Python build** (`native.sh 0c555e6`): `git archive` of `0c555e6`, no Python on `PATH` (`command -v` finds none), `DOCLING_PDF_RESOURCES` unset, `-DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON`, targets `threaded_cancellation worker_containment resource_lookup`: configure and build ok, ctest **4/4**, 0 libpython links (`otool -L`) in both test binaries.

**Load loop** (`seq N | xargs -P 48`, one process per run, 30 s alarm, rc histogram):

| Binary | Runs | Result |
|---|---|---|
| `worker_containment`, no-Python build | 1000 | 1000 rc=0 |
| `threaded_cancellation`, no-Python build | 1000 | 1000 rc=0 |
| `worker_containment`, normal build | 1000 | 1000 rc=0 |
| `threaded_cancellation`, normal build | 1000 | 1000 rc=0 |

The no-Python loops ran while the full check's pytest was running (extra CPU load).

## 3. Deviations

None from L32. No C++ formatter runs in pre-commit, so the diff kept the validator's formatting.

## 4. Not verified

- Windows, Linux/libstdc++, MSVC STL: not built or run here (the allocation-free claim for the drain rests on the validator's libc++ probe and the standard's guarantees).
- CI: not run (nothing pushed).
- TSan/ASan: not run.
- The 3b GIL-inversion deadlock remains reasoned, not reproduced (no log sink exists yet).
- The read-only Codex check of this fix-up (L32) is the host's next step, not done here.
