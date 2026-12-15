Verdict: **REQUEST CHANGES**

1. **blocking — Fatal handling can itself terminate on allocation failure.** `src/engine/docling_threaded_base.h:853`: `fail_run() noexcept` default-constructs a deque outside its guarded allocation block. libstdc++ allocates during that constructor—confirmed in the installed `bits/stl_deque.h:461,641`. If a worker fails from memory exhaustion and this allocation also fails, `std::terminate` runs before fatal state or notifications are set. `shutdown_workers()` at line 254 has the same allocation during destruction. **Fix now:** make fatal recording and subsequent shutdown allocation-free, using storage prepared before worker startup or allocation-free queue disposal. Add an allocation-failure regression.

2. **should-fix — The tests do not deterministically exercise blocked-waiter wake-up.** `tests/cpp/test_worker_containment.cpp:109,137`: starting the consumer does not establish that it entered its wait; both publication semaphores are released **before** `publish_result()`. Both producers can therefore pause before publication while the third worker records the fatal state. The test can pass without exercising the producer notification. **Fix now:** use L29-style hooks under `queue_mutex`, immediately before the consumer wait and the full-queue producer wait. Gate failure on those hooks, and verify that removing each notification fails the corresponding test.

3. **minor, pre-existing; may wait for 4a — Failed thread startup leaves an inconsistent batch.** `src/engine/docling_threaded_base.h:740,797`: if the first thread construction throws, `started` remains true with positive `tasks_remaining` and zero workers. Subsequent `has_tasks()` returns true, `get_task()` returns the sentinel, and unload rejects the batch until cancellation. This exception occurs on the caller, so it does not itself escape a worker or immediately terminate. **Fix:** roll back startup or record a terminal failure while preserving cleanup of any workers already created.

Otherwise, the shared boundary covers both engines’ caches, page loops, publication, and memory-release calls. First-cause retention, queue predicates, notifications, cancellation, and join-before-reset ordering look correct. `finish_worker()` remains outside the catch; its current body only locks, updates the counter, and notifies.

I agree with throwing from both `has_tasks` and `get_task`, discarding buffered results immediately, and retaining failure until last unload: these give today’s iteration one consistent terminal outcome. Public `Run`/`FATAL` semantics can remain in 4a. Existing standard page exceptions still become page results.

The private Python `_parser` swap is acceptable. The cache-reserve injection is implementation-dependent but documented and fails loudly if that dependency changes; independent subclass injections cover the base. No new public API or unrelated implementation changes were found.

Validation: existing normal and no-Python C++ containment binaries passed; cancellation passed; Python containment plus 17 damaged-page tests passed. All three existing bite binaries exited 1 with `std::terminate was called`. CTest registration and the no-Python CI target are correct.

Not checked: fresh builds, full suite, or allocator/thread-start fault injection. Findings 1 and 3 are source-verified; no files were changed.

