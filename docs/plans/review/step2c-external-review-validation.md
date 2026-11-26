# Step 2c (worker containment): validation of the Codex external review

- Review: `review/step2c-external-review-codex.md` (Codex, REQUEST CHANGES, 3 findings). Code: `0e5e7aa..b3245f0` at `main` `9abd1c2`.
- Scope reference: ledger L30 (catch-all around the whole worker entry, terminal fatal state, wake the consumer and any producer blocked on a full queue, no `std::terminate`), L29 (deterministic no-op hook instead of sleeps), plan §14 "2c" (exit: a C++ test injecting a throw outside a page reaches the fatal state and never calls `std::terminate`), plan §6 (public `Run`/`FATAL` is 4a), HOST-PROMPT rule 7.
- Method: every finding checked against the code; claims reproduced where possible. Scratch work lives in `/tmp/v2c/` only (outside the repo): `git archive b3245f0 src tests/cpp` copies, mutants and fixes applied to those copies, the test compiled with the flags of the implementer's `/tmp/step2c/build-cpp` (`CMakeFiles/worker_containment.dir/flags.make`, `link.txt`; `docling_pdf_core` is header-only), and a CentOS Stream 10 arm64 container (GCC 14.4.1, libstdc++) for the libstdc++ checks. Loops: `seq N | xargs -P 48`, one process per run, 10 s alarm per run (rc 142 = hang). No repo source was edited.
- Baseline of the scratch build: the unmodified test passes 200/200 under the loop.

**Summary:** 0 legitimate, 3 legitimate-minor (finding 2 only for its producer half; its consumer half is over-cautious), 0 wrong, 0 noise. Fix now: finding 1 (a two-line change in `fail_run`, no new test) and the producer half of finding 2 (one L29-style hook). Later: finding 3 → 4a.

## Finding 1: allocation in `fail_run() noexcept` and `shutdown_workers` — LEGITIMATE-MINOR, fix now (`fail_run` only, minimal)

**The allocation is real on libstdc++ and absent on libc++.** Probe `/tmp/v2c/alloc.cpp` (counting global `operator new`, a `std::deque` of a `{std::string, int}` result):

| | libc++ (macOS, Apple clang 21) | libstdc++ (GCC 14.4.1, container) |
|---|---|---|
| `std::deque<R> evicted;` | 0 allocations | **2 allocations** (map + first node) |
| `q.swap(evicted)` | 0 | 0 |
| `q.clear()` (results and `task_queue`) | 0 | 0 |
| `is_nothrow_default_constructible_v<std::deque<R>>` | 1 | **0** |

**The failure mode is real on libstdc++.** `/tmp/v2c/oom.cpp` reproduces the `fail_run` pattern on a worker thread whose every later allocation fails (thread-local exhausted `operator new`, the worker caught `std::bad_alloc`):
- libstdc++, `std::deque evicted; ... swap(evicted)`: `std::terminate was called`, rc 1. The fatal state is never recorded, nobody is woken.
- libstdc++, `results_queue.clear()` in place: `fatal state recorded: 1, message '', results left 0`, rc 0. The existing `catch(...)` → `fatal_error.emplace()` (`docling_threaded_base.h:862-865`) then does its job.
- libc++: both variants record the fatal state (the default constructor does not allocate).
- MSVC STL: not checked (as far as I know its deque allocates a container proxy only in debug iterator mode; unverified).

**How realistic.** A second allocation failure right after the first needs real heap exhaustion. The common `bad_alloc` in this code is one huge request (a large image or buffer) failing, which leaves the heap usable, so the 2 small allocations would succeed. Exhaustion-type `bad_alloc` happens with `vm.overcommit_memory=2`, `RLIMIT_AS`, or a Windows commit limit; under default Linux overcommit the process is OOM-killed instead and nothing helps. The consequence is `std::terminate`, which is exactly the pre-2c behaviour for every worker failure, so this is an incomplete hardening of a rare path, not a regression and not data loss. "Blocking" overstates it.

**Fix options weighed.**
- *Drop `noexcept`:* no fix. `fail_run` runs in the `std::thread` entry lambda (`:740-754`); an exception leaving it terminates anyway.
- *Pre-constructed member to swap with:* works, but adds state for nothing.
- *Clear in place* (minimal, recommended): delete `std::deque<ResultType> evicted;` (`:853`) and replace `results_queue.swap(evicted);` (`:870`) with `results_queue.clear();`. Allocation-free on both libraries (table above). The only cost is that buffered results (at most `max_concurrent_results`) are destroyed under `queue_mutex`, once, on a terminal path; `ResultType` is plain Python-free C++ (2b), its destructor takes no lock. Applied to a scratch copy (`/tmp/v2c/fix1.diff`, 1 line removed, 1 changed): the unchanged test passes 1000/1000 under the 48-way loop.
- *An allocation-failure regression test:* no. It needs a global `operator new` replacement in the test binary, and it would not bite on the macOS dev box (libc++ does not allocate there) and CI has never run. The probe above is the evidence; the fix is a deletion whose reason a one-line comment states.

**`shutdown_workers` (`:254`)** has the same pattern, but it is pre-existing (unchanged by 2c), runs on the caller thread from the destructor, not on a worker, and so is outside L30. Recommend: leave it. If the user prefers symmetry, the same two-line change applies there; a destructor under heap exhaustion has worse problems.

**Recommendation: fix now** in `fail_run` with the in-place `clear()`; no new test; no change to `shutdown_workers`. The empty fatal message under exhaustion (`fatal_error.emplace()`) is acceptable as it is.

## Finding 2: tests do not deterministically prove the blocked-waiter wake-ups — LEGITIMATE-MINOR for the producer, OVER-CAUTIOUS for the consumer; fix now (producer hook only)

**Reasoning.** In case 2 (`tests/cpp/test_worker_containment.cpp:131-154`) pages 0 and 1 release `ready` *before* `publish_result` (`:137-142`), so page 2's worker can throw while the second producer has not yet entered `cv_results_consumed.wait` (`docling_threaded_base.h:824`). In that order the producer sees `fatal_error` in the predicate and never needs the notification. The implementer says so in the report §6.5. In case 1 (`:97-129`) `go` proves the `std::async` thread started, not that it is inside `cv_results_available.wait` (`:882`).

**Mutations** (scratch copies, unchanged test, 48-way loop, 10 s alarm):

| Mutant | Runs | Result |
|---|---|---|
| none (baseline) | 200 | 200 pass |
| `fail_run` without `cv_results_consumed.notify_all()` (producer wake-up, `:872`) | 500 | **496 hang, 4 pass** |
| `fail_run` without `cv_results_available.notify_all()` (consumer wake-up, `:873`) | 500 | **500 pass** |
| both the above consumer notify and `finish_worker`'s `cv_results_available.notify_all()` (`:847`) | 500 | 498 fail (rc 1), 2 hang |

- **Producer: legitimate.** Only `fail_run` notifies `cv_results_consumed` on this path; `unload_all_documents` → `join_workers_for_unload` does not notify it, so a producer blocked when the fatal state is set would hang the join. The test catches the mutant in 99.2% of runs, not always; L30 names this wake-up explicitly and L29 settled that such a gap gets a deterministic hook, not a sleep.
- **Consumer: over-cautious.** The consumer wake-up is guaranteed twice: `fail_run` notifies, and the same thread then calls `finish_worker()`, which notifies `cv_results_available` unconditionally (`:753`, `:847`). The fail_run notify is redundant, so no test can tell it is missing, and none needs to; losing both wake-ups is caught by the existing test (498/500). A consumer hook would add a seam that proves nothing new. No change; keeping the redundant notify is harmless and keeps `fail_run` self-contained.

**Minimal deterministic hook (verified).** One no-op seam beside `on_unload_joining()` (`docling_threaded_base.h:166`), called with `queue_mutex` held immediately before the producer waits:

```cpp
    // Test seam: queue_mutex is held; the producer waits for capacity next.
    void on_publish_waiting() {}
...
    const auto can_publish = [this, &result]() {
      return shutdown_requested or fatal_error or cancelled_keys.contains(result.doc_key)
        or static_cast<int>(results_queue.size()) < max_concurrent_results;
    };
    if(not can_publish())
      {
        static_cast<Derived*>(this)->on_publish_waiting();
      }
    cv_results_consumed.wait(lock, can_publish);
```

In the test, `failing_engine` gets `void on_publish_waiting() { publish_waiting(); }` with `publish_waiting = [&] { waiting.release(); }` (a `std::binary_semaphore`); pages 0 and 1 no longer signal; page 2's worker does `require(waiting.try_acquire_for(5s), ...)` then `throw 42`. Why this is deterministic: the hook runs under `queue_mutex`, and `fail_run` must take `queue_mutex`, which the waiting producer releases only atomically inside `wait`. With capacity 1 and no consumer, the second of pages 0/1 always waits, and page 2 is always claimed by a third worker. Diff: `/tmp/v2c/hook.base.diff` (+8/−2), `/tmp/v2c/hook.test.diff` (+6/−3).

| Hooked build | Runs | Result |
|---|---|---|
| hook, unmutated | 1000 | 1000 pass |
| hook, producer notify removed | 300 | **300 hang** |

**Recommendation: fix now** with the producer hook above; no consumer hook. Bite-check it as above (remove the `cv_results_consumed.notify_all()` in `fail_run` → every run hangs to the ctest timeout).

## Finding 3: thread start failure leaves an inconsistent batch — LEGITIMATE-MINOR, pre-existing; later (4a)

- **Pre-existing:** `git show 0e5e7aa:src/engine/docling_threaded_base.h` has the same `build_task_queue(); started = true; start_workers();` (`:770-775` there); 2c changed only the lambda body (`:740-754` now). The throw (`std::system_error` from `std::thread`, or `bad_alloc` growing `workers`) happens on the caller thread inside `has_tasks`, reaches Python as an exception, and is not a worker escape, so it is outside L30.
- **Effect (confirmed by reading):** if the *first* thread fails, `started` stays true with `tasks_remaining > 0` and `active_workers == 0`; the next `has_tasks` returns true, `get_task` returns the sentinel (`active_workers == 0`, `:884`), so a second `iterate_results` ends empty, and `unload_*` throws "while threaded iteration is active" (`:677-679`) until `cancel_document`. If a later thread fails, the started workers finish the run.
- **Why not now:** the minimal fix needs a lock-held variant of `fail_run` (`has_tasks` already holds `queue_mutex`) and has no deterministic injection point without a new seam for thread creation. In 4a, starting a `Run` returns `FATAL` through the plan §6 result type, which is the natural home.
- **Recommendation: later, 4a**, as the reviewer proposes: on a thread start failure record the terminal fatal state (keeping the joins of any started workers).

## What the review missed

- **The consumer notify in `fail_run` is redundant** (finding 2 table: 500/500 pass without it), because `finish_worker()` always notifies `cv_results_available` right after on the same thread. Not a defect; it explains why the consumer half of finding 2 needs no hook.
- Nothing else of weight. Checked and correct: `fatal_error` in both wait predicates and the `publish_result` discard (`:825`, `:830`); `take_task` returns nothing after `task_queue.clear()`; `tasks_remaining = 0` lets unload pass `validate_unload_state` and join; `cancel_document` is a no-op in the fatal state (`:533`); a load during the fatal state is refused by `validate_load_state` (`started`); `unload_document` of a non-last key joins and keeps the state, the last unload resets it (`:707`); `iterate_results` and `has_tasks` in `docling_pdf/pdf_parser.py:1593-1618` do not swallow the `RuntimeError`.

## Changes to apply now

1. `src/engine/docling_threaded_base.h` `fail_run`: delete `std::deque<ResultType> evicted;`, replace `results_queue.swap(evicted);` with `results_queue.clear();` plus a one-line comment (a fresh deque allocates on libstdc++). No new test.
2. `src/engine/docling_threaded_base.h`: the no-op `on_publish_waiting()` seam called under `queue_mutex` before the `publish_result` wait (code above); `tests/cpp/test_worker_containment.cpp` case 2 gates the throw on it (diff above). Bite check: without `fail_run`'s `cv_results_consumed.notify_all()` the case hangs every run.
3. Rerun the 2c checks (ctest normal and Python-off, the 48-way loop of `worker_containment` and `threaded_cancellation`), then one read-only Codex check of the fix-up, as in 2b.

Deferred: finding 3 → 4a. Not done: an allocation-failure regression test, a consumer wake-up hook, a change to `shutdown_workers`.

## Decisions for the user

None needed. The one judgement call, leaving the pre-existing `shutdown_workers` allocation alone (caller thread, destructor, outside L30), is a host decision under rule 7; recommendation: leave it.

## Not verified

MSVC STL (Windows), TSan/ASan, a fresh CMake build (the scratch builds reuse the implementer's externals and compile flags), and the hook and the `clear()` fix in the Python-off build (both are header-only and need no Python).
