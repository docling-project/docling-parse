**REQUEST CHANGES**

1. **P1 — Safe Rust can free an executing log callback.**  
   [rust/docling-pdf/src/lib.rs:158](<repo>/rust/docling-pdf/src/lib.rs:158), especially lines 173–191.  
   **Introduced by 4a.4; blocking.** A callback can call the safe `set_log_callback(None)`, then access a captured `String`. Unregistering drops the callback’s box and captures while its invocation still borrows them: use-after-free. Loguru’s recursive mutex permits this reentry; `catch_unwind` does not prevent it. A documented prohibition cannot impose memory-safety obligations on safe Rust callers.  
   **Fix:** add a thread-local callback guard and reject reentrant callback/level setters before taking locks or entering C. Test self-unregistration followed by reading captured data.

2. **P2 — Python’s separate locks let an old run consume a new run’s results.**  
   [src/python/native.cpp:263](<repo>/src/python/native.cpp:263), [src/capi/docling_pdf.cpp:733](<repo>/src/capi/docling_pdf.cpp:733).  
   **Introduced by 4a.3; blocking.** Concrete interleaving: terminal run A’s `next()` reads `attached = true`, then pauses. Another Python thread loads a document, detaches A and starts B. A resumes inside `engine.next()` and consumes B’s result, interpreting its request index using A’s `renderable` vector. B loses a page; A can return the wrong capability or raise an internal bounds error. Existing detached-handle tests are sequential.  
   **Fix:** share one call mutex between the Python parser and all its runs, as Rust does; keep cancellation outside it. Add a concurrent replacement-run regression with differing requests/capabilities.  
   For **L66(3)** specifically, I did **not** establish an engine data race or memory unsafety from `load()`/`next()` alone: the engine state accesses examined use `queue_mutex`. The interleaving above establishes a separate correctness failure.

3. **P2 — The page-error rows do not prove that the run continues.**  
   [tests/test_unit_native_conformance.py:280](<repo>/tests/test_unit_native_conformance.py:280); equivalent checks at `tests/c/c_consumer.c:712`, `tests/cpp/test_sdk_conformance.cpp:420`, and `rust/docling-pdf/tests/conformance.rs:420`.  
   **Introduced by 4a.2, propagated through 4a.3/4a.4; non-blocking test gap.** All four runners discard successful results and assert only one error. A run returning page 2’s error and dropping every successful page passes. The damaged page is also the fixture’s last page, weakening the claimed continuation check.  
   **Fix:** include a healthy document/request after the damaged request and assert the complete unordered set of successful identities alongside the error. Reuse the existing verb.

The engine’s locking, wake predicates, rollback and destruction order showed no additional blocker. L64’s logging argument holds under the C callback restrictions and Python’s leaf-only queue lock. Scope, legacy caller migration, error dispatch, exports, ownership of Rust views, thread markers, and the ordering/queue-bound documentation otherwise appear consistent.

The reported deterministic engine tests and sanitizer bites support the lifecycle exit; they do not cover findings 1–2. The SDK empty-queue stress check alone can pass without cancellation (`n <= 5`), but the deterministic engine and Python tests provide stronger coverage. The qpdf 11 skip leaves page-error behavior untested on that route, as acknowledged.

A Rust `Run<'p>` borrowing `&mut Parser` could remove the shared lock, but would prevent starting B while terminal A remains retained. Borrowing `&Parser` would conflict with `Run: Send` while `Parser` is not `Sync`. The current lock preserves the specified handle model.

Not checked: no builds, runtime reproductions or sanitizer reruns; reported platform results were assessed from code and reports. No files changed.

