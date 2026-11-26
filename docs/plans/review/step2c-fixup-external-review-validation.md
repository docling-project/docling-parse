# Step 2c fix-up: validation of the Codex fix-up review

- Review: `review/step2c-fixup-external-review-codex.md` (Codex, REQUEST CHANGES, one P2 finding). Code: `main` at `184939d` (fix-up `709e271`, `08c059d`).
- Scope reference: ledger L31 (the fix-up: `fail_run` allocation-free via `results_queue.clear()`), L30 (2c), L29 (deterministic hooks), HOST-PROMPT rule 7 (minimal scope; never cut correctness or safety).
- Method: code read; scratch work in `/tmp/v2c-fx/` only (`git archive 184939d src tests/cpp`, variants `base`, `fixa`, `fixb`), compiled with `/tmp/v2c/build.sh` (the implementer's `/tmp/step2c/build-cpp` flags, Apple clang 21, libc++), `DOCLING_PDF_RESOURCES` set as ctest does. Loops: `seq N | xargs -P 48`, one process per run, 30 s alarm (`/tmp/v2c/loop.sh`). No repo source edited.

**Summary:** LEGITIMATE-MINOR today (no reachable deadlock), LEGITIMATE from 3b on. Fix now with option (b), Codex's suggestion: +7/−1 in `fail_run`. Option (a) is wrong as stated (a fresh run after the reset returns the failed run's stale result, reproduced). Add a 5-line probe to the existing test (bites 300/300 against `184939d`). No user decision needed.

## Classification: LEGITIMATE-MINOR now, LEGITIMATE from 3b

**The claim holds.** `fail_run` (`src/engine/docling_threaded_base.h:858-880`) runs `results_queue.clear()` inside the `queue_mutex` block (`:876`). Buffered results are the sole owners of their `page_decoder` (`docling_threaded_results.h:35`, created per page by the worker and moved in), so `~pdf_decoder<PAGE>` runs there and logs at INFO (`src/parse/pdf_decoders/page.h:318-320`); render results also free their image buffers there.

**It breaks a house invariant the fix-up's predecessor kept.** Every other path destroys results outside `queue_mutex`: `cancel_document` (`:532`, "Keep evicted payloads alive until after the queue lock is released", `evicted` declared before the lock), `shutdown_workers` (`:254-273`, `evicted.clear()` after the block), `publish_result`'s discard (the by-value parameter dies after the local lock), `get_task` (moves the result out to the caller). The swap in 2c kept it too; L31's `clear()` dropped it. The first validation's "its destructor takes no lock" was true of `queue_mutex` but missed the logging; that is my predecessor's miss, not the implementer's (the diff was applied as specified).

**Today: no deadlock.** `git grep add_callback` in `src/ app/ docling_pdf/` is empty: loguru writes to stderr under its own mutex and never re-enters the engine. What remains is latency: up to `max_concurrent_results` decoder and image frees under the lock, once per terminal run, stalling other threads briefly. Minor.

**From 3b: a real deadlock, and a likelier one than Codex's.** Codex needs a callback that re-enters the engine. A weaker condition suffices: the Python bindings already take `queue_mutex` **with the GIL held** — `has_tasks`, `cancel_document`, `all_scheduled_work_completed` have no `gil_scoped_release` (`app/pybind_parse.cpp:1110-1140` parser, `:1386-1410` renderer; only `get_task` and the unloads release it). So the order GIL → `queue_mutex` exists today. Once 3b's process-global logging (D-R4, §9.1) forwards logs to a foreign sink that takes the GIL (a Python `logging` bridge) or another runtime's lock, the worker in `fail_run` holds `queue_mutex` and waits for the GIL while a Python thread in `has_tasks` holds the GIL and waits for `queue_mutex`: AB/BA deadlock without any engine re-entry. Rule 7 says never cut safety, and the fix is small, so fix now rather than in 3b.

**Codex's side note** (the whole fatal path is not allocation-free: the message string is catch-guarded; result destructors allocate when they log) is correct and pre-existing with the old swap; under heap exhaustion a logging destructor can still throw inside a `noexcept` destructor. Out of L31's scope; unchanged by every option below; accept.

## Options

| | Allocation-free fatal path | No result destroyed under the lock | Diff | Verdict |
|---|---|---|---|---|
| (a) delete the clear | yes | **no**, and stale results leak into the next run | −1 | wrong as stated |
| (b) move out one at a time, destroy unlocked | yes | yes | +7/−1 | **recommended** |
| (c) revert to the swap | **no** (2 allocations on libstdc++, L31 finding 1) | yes | +2/−1 | reintroduces finding 1 |

**(a) fails.** Nothing else empties `results_queue`: `reset_after_completion` (`:704-713`) assumes "Both queues are empty" (`:706`) and only bumps `batch_generation`; the unloads do not touch the queue; only `shutdown_workers` (destructor) does. In the fatal state itself nothing relies on an empty queue (`get_task` checks `fatal_error` before the queue, `publish_result` discards, `cancel_document` returns early, `has_tasks` throws, `validate_unload_state` sees `tasks_remaining = 0`), but after the last unload resets the state, the next run's `get_task` pops the stale result first (its predicate is satisfied by `not results_queue.empty()`, `:890`, and it decrements the fresh run's `tasks_remaining`). Reproduced: test case 2 plus a restart (`add_schedule("fresh", {5})`, `has_tasks`, `get_task`) → `stale result after reset: document`, rc 1 (`/tmp/v2c-fx/bin/fixa_stale`). Repairing (a) means clearing in `reset_after_completion`, which runs under `queue_mutex` (`:513`, `:526`) and so moves the same problem to the unload thread unless both unloads also gain a local deque declared before the lock; it also keeps up to `max_concurrent_results` decoders and images alive until unload. More code than (b) for a worse result.

**(b) is the smallest correct option.** `ResultType` moves are `noexcept` and allocation-free (`std::string`, `std::shared_ptr`, `std::array`), `deque::pop_front` only frees, `unique_lock` does not allocate; nothing default-constructs a container. Ordering is safe: the block above already set `fatal_error`, so between its unlock and the drain the queue can only shrink (`publish_result` discards, `get_task` throws, `cancel_document` returns, `shutdown_workers` may swap it away); no reset can start, because every reset path joins this worker first, so the queue is empty at `reset_after_completion` as its comment requires. Notifications stay before the drain, so woken waiters are not delayed by the frees.

## Recommended change (exact diff)

```diff
--- a/src/engine/docling_threaded_base.h
+++ b/src/engine/docling_threaded_base.h
@@ -873,10 +873,16 @@
       // As in shutdown_workers: no queued work or buffered result survives.
       tasks_remaining = 0;
       task_queue.clear();
-      results_queue.clear(); // in place: a fresh deque allocates on libstdc++
     }
     cv_results_consumed.notify_all();
     cv_results_available.notify_all();
+    // Buffered results die outside the lock (decoders log), one at a time: no new deque.
+    for(std::unique_lock<std::mutex> lock(queue_mutex); not results_queue.empty(); lock.lock())
+      {
+        ResultType evicted = std::move(results_queue.front());
+        results_queue.pop_front();
+        lock.unlock();
+      }
   }
```

`evicted` is destroyed at the end of each iteration, after `lock.unlock()`; the loop condition is always evaluated with the lock held. `shutdown_workers` stays as it is (caller thread, already destroys outside the lock; its libstdc++ allocation is pre-existing, L31).

## Test: add it (cheap, deterministic, bites)

Five lines in `failing_engine::worker_loop` (`tests/cpp/test_worker_containment.cpp`) give every result a `page_decoder` that is null but owns a deleter, standing in for a logging decoder whose log sink takes a foreign lock. The deleter asks another thread to take `queue_mutex` (through the public `all_scheduled_work_completed`) and fails if it cannot within 5 s. No UB (no recursive lock), no new seam, no test-only type; case 2 already buffers page 0's result in a full queue at the moment of the fatal throw, so it exercises exactly the path above.

```diff
@@ -84,6 +84,11 @@
           result.doc_key = key;
           result.page_number = page;
           result.success = true;
+          // Real decoders log when destroyed; a buffered result must die outside queue_mutex.
+          result.page_decoder = decltype(result.page_decoder)(nullptr, [this](auto) {
+            auto probe = std::async(std::launch::async, [this] { return all_scheduled_work_completed(); });
+            require(probe.wait_for(5s) == std::future_status::ready, "a result was destroyed under queue_mutex");
+          });
           before_publish(page);
           publish_result(std::move(result));
         }
```

(`<future>` and the `5s` literal are already in the file.)

## Evidence (scratch, `/tmp/v2c-fx/`)

| Binary | Source | Runs | Result |
|---|---|---|---|
| `base_probe` | `184939d` + probe | 300 | **300 fail, rc 1** ("a result was destroyed under queue_mutex") |
| `fixb_probe` | (b) + probe (the proposed repo state) | 1000 | 1000 pass |
| `fixb_orig` | (b), unchanged test | 1000 | 1000 pass |
| `fixb_stale` | (b) + probe + scratch restart check | 500 | 500 pass |
| `fixb_tc` | (b), `threaded_cancellation` | 1000 | 1000 pass |
| `fixa_stale` | (a) + probe + scratch restart check | 1 | **fail: stale result after reset** |

Allocation probe `/tmp/v2c-fx/alloc/drain.cpp` (counting `operator new`, a `page_render_result`-shaped type, 40 buffered results, a destructor that allocates as logging does): libc++, 0 allocations under the lock, all 40 destructor allocations outside it, queue empty.

The scratch-only restart check is not proposed for the repo: (b) cannot leave stale results, and case 1 already covers the restart.

## Decisions for the user

None. Fixing now rather than in 3b is a host call under rule 7 (safety, small diff); the test is cheap and bites.

## Not verified

- libstdc++ and MSVC STL for (b): not run (a container run was not permitted in this pass); the allocation-free claim rests on the standard's `noexcept` guarantees of the moved members and `pop_front`, and on the libc++ probe.
- The no-Python build, ctest, pytest, pre-commit: not rerun (header-only change; the implementer's fix-up round reruns them).
- TSan, Windows, Linux, CI.
- The 3b GIL-inversion deadlock is reasoned from the bindings, not reproduced (no log sink exists yet).
