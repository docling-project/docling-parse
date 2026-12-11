Verdict: **REQUEST CHANGES**

1. **P2 — Clearing real results under `queue_mutex` can deadlock through destructor logging.**  
   **Location:** `src/engine/docling_threaded_base.h:876`

   **Evidence:** Both production result types own a page decoder through `page_task_result::page_decoder` (`src/engine/docling_threaded_results.h:35`). Releasing its last reference executes `pdf_decoder<PAGE>::~pdf_decoder()`, which logs at INFO (`src/parse/pdf_decoders/page.h:318–320`). Font destruction also logs warnings (`src/parse/pdf_resources/page_font.h:350–357`).

   Loguru invokes registered callbacks synchronously. A callback filtered to the page-decoder destruction message that calls `engine.all_scheduled_work_completed()` tries to acquire the same nonrecursive mutex (`src/engine/docling_threaded_base.h:780`). The worker therefore deadlocks before either fatal notification. Previously, the swapped-out results were destroyed after unlocking, so this particular callback could complete.

   **Fix:** Keep result destruction outside `queue_mutex` without constructing another deque on the fatal path—for example, move each queued result into a local under the lock and destroy it after unlocking. Preserve terminal-state publication and waiter notifications. The existing synthetic test buffers null page decoders, so it does not cover this destruction path.

The deque’s **storage cleanup** is allocation-free in the inspected libc++ and libstdc++ implementations. The **whole fatal path is not allocation-free**: diagnostic construction still allocates inside its catch guard, and real-result destruction can allocate through logging and nlohmann JSON cleanup. JSON destruction explicitly reserves a temporary vector (`externals/include/nlohmann/json.hpp:569–582`). These destructor allocation risks also existed with the old swap; they are distinct from the newly introduced lock-held destruction.

The producer hook is correct: production inherits the no-op, the predicate is unchanged, and the hook runs under the mutex only when that predicate is false. Case 2’s semaphore establishes the required wait ordering without sleeps. No implementation changes beyond L31 were found.

Validation: existing normal and retained no-Python containment binaries passed. The in-place native executable matched `wc_bite` by SHA-256 and timed out as expected for that mutant. No files changed.

Not checked: fresh builds or runtime reproduction of the logging callback deadlock; that finding is source-verified.