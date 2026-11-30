**APPROVE**

No findings. The fix-up closes the three review findings and the C runner’s cancellation-loop defect.

- **Rust:** `rust/docling-pdf/src/lib.rs:187` sets the flag before invoking the closure and restores its previous value after `catch_unwind`, including after a callback panic. Both setters check it before locking or calling the C setters. Nested callbacks preserve the outer flag; loguru’s mutex protects against replacement from another thread. The test checks both refusals and successful unregistration afterward; its earlier panic section also checks flag restoration. Nested reentry is verified by inspection, without a dedicated test.
- **Python:** `src/python/native.cpp:245`, `:272`, and `:793` share one mutex across the parser and every run, closing the old-run/new-run interleaving. Cancellation remains outside it, and run `close()` cancels first. Locks are released before GIL reacquisition and deferred log delivery. Shared ownership and destruction order preserve the mutex when runs outlive their parser. No new lock cycle found.
- **Continuation:** `tests/c/c_consumer.c:712`, `tests/cpp/test_sdk_conformance.cpp:420`, `tests/test_unit_native_conformance.py:280`, and `rust/docling-pdf/tests/conformance.rs:420` submit the failing request first and check the complete healthy-page set. Each uses one worker, so this exercises continuation after the error. The TSV is unchanged. The C loop now exits on `CANCELLED`.

Not checked: no builds, runtime tests, sanitizers, or platform/system-qpdf verification rerun. The Python regression remains dependent on the slow-page timing assumption. No files changed.

