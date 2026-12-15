Verdict: **APPROVE**

No findings.

- **Destruction and allocation — `src/engine/docling_threaded_base.h:880–885`:** Each owning result moves into `evicted` under the mutex and dies after `unlock()`, before the next `lock()`. `pop_front()` destroys only the moved-from shell under the lock; its shared pointers are empty. Both production result types have allocation-free, nonthrowing moves. The inspected libc++ implementation and [libstdc++ drain](https://gcc.gnu.org/onlinedocs/gcc-14.3.0/libstdc%2B%2B/api/a00614_source.html#l00577) only destroy/deallocate during removal; neither constructs another container.

- **Concurrency:** Fatal state is published under `queue_mutex` before draining. Subsequent `publish_result()` calls discard their payloads; `get_task()` throws before reading the queue; `cancel_document()` returns. Concurrent failing workers serialize their pops. `shutdown_workers()` can swap out the remaining queue safely. Both unload paths join every worker before resetting fatal state, so no drain can overlap a fresh run. Results consumed before fatal publication remain valid; buffered results are discarded as L30 requires. Both notifications follow predicate publication, so dropping the lock between pops introduces no missed wake-up.

- **`noexcept`:** The loop adds no ordinary allocation or throwing result operation. Lock acquisition can still throw `std::system_error`; [locking is not unconditionally nonthrowing](https://eel.is/c++draft/thread.lock.unique.locking). Payload destruction also retains its existing logging/allocation failure limits. Thus this fixes the deque-allocation regression without strengthening the pre-existing guarantees against mutex failures or throwing destructors.

- **Probe — `tests/cpp/test_worker_containment.cpp:87–91`:** The full-queue semaphore ordering guarantees a buffered owning result when failure occurs. Its deleter waits for another thread to acquire `queue_mutex`; old lock-held destruction therefore cannot pass. Independent retained-binary checks reproduced **3/3 old-code failures** with the expected message, **30/30 fixed containment passes**, and **10/10 cancellation passes**. The dependency is deterministic, subject to the existing five-second scheduling timeout.

- **Scope:** `3510cd0..24f43e5` contains only the L32 drain, probe, and report. Retained build logs support the report’s suite totals; its 300/300 bite count was not independently repeated.

Not checked: fresh builds or full-suite reruns; execution used retained binaries. No files changed; pre-existing destructor failure risks remain unchanged.

