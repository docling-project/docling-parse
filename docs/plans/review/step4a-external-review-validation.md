# Step 4a external review: validation

Validates `review/step4a-external-review-codex.md` (Codex, REQUEST CHANGES, 3 findings) against the code at
`5057a80`. Each claim was checked in the code. Findings 1 and 2 were also reproduced outside the repository, and the
proposed Rust fix was tried on a scratch copy. No repository code or test was changed. Scratch files are in
`/tmp/step4a-validation/` (`rust-reentry/`, `rust-fix/`, `seam/`, `rust-guard.diff`).

Summary: all three findings are **LEGITIMATE**. Findings 1 and 2 were introduced by 4a and must be fixed now.
Finding 3 is a minor test gap introduced by 4a; it should be fixed in the same fix-up round because it is cheap and
belongs to 4a's own exit proof. The reviewer missed one minor runner defect (M1). No finding is WRONG.

## Finding 1: safe Rust can free a running log callback (P1)

**Classification: LEGITIMATE. Introduced by 4a.4. Fix now (L42 (a); unsound in safe Rust).**

**Code.** `set_log_callback` (`rust/docling-pdf/src/lib.rs:173-194`) installs the new callback through the C setter,
then drops the old `Box<LogCallback>`. If the call comes from inside the callback, the dropped box is the closure that
is running at that moment (the trampoline borrows it at `lib.rs:159`). Two things then go wrong:

1. **Rust use-after-free.** The closure's captured data is freed while the closure still runs.
2. **The logger's own list is changed while the logger loops over it.** loguru's `log_message` holds its mutex and
   loops over `s_callbacks` (`_deps/logurugitrepo-src/loguru.cpp:1389, 1441`). That mutex is recursive
   (`loguru.cpp:194`), so the same thread can re-enter `remove_callback` (`:986-992`, which erases an entry) or
   `add_callback` (`:930-931`, which appends one) during the loop. The C side reaches these through
   `apply_log_state` (`src/capi/docling_pdf.cpp:334-344`).

`set_log_level` is affected the same way. It calls `apply_log_state(log_box)`, which appends one entry and erases
another during the loop. That case is undefined behaviour in loguru (point 2) only; no Rust box is freed.

`catch_unwind` does not help, because no panic is involved.

**Reproduced.** The test is safe Rust (`/tmp/step4a-validation/rust-reentry/`, toolchain 1.100.1, linked against
`/tmp/step3b1/build-native`). A callback calls `set_log_callback(None)`, then reads one of its own captured values.
It crashes deterministically with SIGSEGV, no sanitizer needed. Backtrace:
`Atomic<bool>::load(self=0x10) ← reentry::callback_unsets_itself::{closure#0} (reentry.rs:22) ← docling_pdf::log_trampoline (lib.rs:167)`.
A callback that calls `set_log_level` did not crash in 20 loads; it is still undefined behaviour by the code above.

**Other bindings.**
- **C and C++: a caller error by contract, not a bug.** spec §1.7 (`docs/api/spec.md:143-146`) says the callback
  "must not call any `dpdf_` function", and the C++ SDK repeats it (`include/docling_pdf.hpp:285-294`, the same
  replace-then-delete shape). Neither language promises memory safety under a broken precondition.
- **Python: not affected.** The library only ever calls the static `queue_record` (`src/python/native.cpp:92-103`),
  which is never freed. The Python callable runs later, in `drain_logs` on the calling thread with the GIL held, and
  outside every library lock. The drain holds its own strong reference to the callable (`native.cpp:123`), so a
  callable that replaces or unsets itself (`set_log_callback`, `native.cpp:144-159`) is safe. A `draining`
  thread-local flag stops recursion.
- **Other docling-pdf calls from a Rust callback are not unsafe.** I checked this so the fix does not need to cover
  more. The engine logs while holding its queue lock only during load paths (`docling_threaded_base.h:444-474, 720`),
  and a run is always detached during a load, so a `cancel*` from the callback does nothing there. Every `Parser` and
  `Run` call first takes the Rust call lock (`run.rs:76-160, 340`). Taking it again on the same thread deadlocks or
  panics, which Rust permits; it is not undefined behaviour. So the two setters are the only unsound re-entry.

**Fix options compared.**

| Option | Verdict |
|---|---|
| Keep old boxes alive until later, or leak the box on a re-entrant unset | **Insufficient.** It stops the Rust use-after-free, but loguru's list is still changed during its own loop (point 2). It also keeps memory alive or leaks it. |
| Thread-local guard in the C library, making `dpdf_set_log_callback`/`_level` return an error inside a callback | Covers C, C++ and Rust in one place. Alone it is not enough for Rust: the Rust setter takes its own `LOG_CALLBACK` lock before it enters C, so this can deadlock. Thread T is in the setter, holding `LOG_CALLBACK`, and waits for loguru's mutex. Thread W holds that mutex because it is in the callback, and W's callback now calls the setter, which waits for `LOG_CALLBACK`. It would also add behaviour to the C contract. |
| **Thread-local "inside the callback" flag in Rust, checked by both setters before any lock or C call** (the reviewer's fix) | **Recommended.** It is the smallest change, and with it both re-entries become a plain error. A setter called from another thread is already safe: loguru's mutex makes it wait until the running callback returns (the existing 500-iteration test covers that). |

**Recommended fix** (tried on a scratch copy, diff in `/tmp/step4a-validation/rust-guard.diff`, about 20 lines):
- Add `thread_local! { static IN_LOG_CALLBACK: Cell<bool> = const { Cell::new(false) }; }`.
- In the trampoline, set the flag to true before calling the callback and restore its previous value afterwards
  (`let outer = f.replace(true); …; f.set(outer)`). Restoring rather than clearing matters, because the callback can
  be re-entered when it logs.
- `set_log_callback` and `set_log_level` return `ErrorKind::InvalidArgument` ("called from the log callback") right
  after `require_abi()`, before they take any lock.
- `Cell<bool>` has no destructor, so reading the thread-local cannot fail during thread teardown.
- Docs: one sentence each in the `LogCallback` doc comment and spec §1.10 ("the setters return `InvalidArgument`
  from inside the callback").

**Test** (one test in `rust/docling-pdf/tests/log_callback.rs`, which already runs as its own process). A callback
that captures a `String` calls `set_log_callback(None)` and `set_log_level(..)`. Both must return
`InvalidArgument`, and the captured `String` must still read back. Tried in scratch:
- With the fix, it passes on 1.100.1 and on 1.75.0, and the scratch copy's full suite still passes (16 tests,
  conformance 80 rows).
- With the bug put back (the unchanged crate), it fails: `set_log_callback(None)` returns `Ok`, so `unwrap_err`
  panics, and the assertion fails with `left: []`. The first variant of the test crashes with SIGSEGV.

## Finding 2: in Python, an old run can consume the new run's result (P2)

**Classification: LEGITIMATE. Introduced by 4a.3. Fix now (L42 (a); ordinary Python code gets wrong results).**

**The interleaving is real** (`src/capi/docling_pdf.cpp`):
1. Run A has finished. Thread 1 calls `dpdf_run_next(A)`, reads `attached = true` under the bookkeeping mutex
   (`:733-737`), and releases the mutex before it calls `engine.next()` (`:740`).
2. Thread 2 calls `dpdf_parser_load`. `detach_terminal_run` (`:258-268`) consumes the final state, calls
   `end_run()` and detaches A. The load and `dpdf_run_create` (`:668-707`) then start run B.
3. Thread 1 resumes in `engine.next()`, which is now B's queue. It takes B's result and reads B's request index
   against A's `renderable` vector (`:765`).

In Python nothing stops this, because `Parser` and `Run` have separate call mutexes: `guarded<dp::Parser>::m`
(`native.cpp:219-243`) and `py_run::call_m` (`:263-268, 313`).

**Reproduced at the C layer.** I made a scratch copy of `docling_pdf.cpp` that pauses for 300 ms after the
`attached` read on a finished run (`/tmp/step4a-validation/seam/`), linked it with the `build-native` link line, and
drove it from `steal.c`:

```
--- without seam
OLD run A next(): status 0 state 3 doc 0 page 0 renderable 0 err -
NEW run B: total 3, delivered 3, final state 3
--- with seam
OLD run A next(): status 0 state 1 doc 1 page 1 renderable 0 err -
NEW run B: total 3, delivered 2, final state 3
```

In the second run, old run A returned run B's page: document 1, page 1, marked not renderable although B's request
was renderable. B delivered 2 of its 3 pages. If B's result had carried request index 1, A's `renderable.at(1)` would
have thrown `std::out_of_range`. `guarded` turns that into an error, so it is not memory-unsafe.

**L66 (3), memory safety: none found. I agree with the reviewer.** Every engine call used here (`next`, `cancel_run`,
`end_run`, `run_is_terminal`, `load_document_from_buffer`) works under `queue_mutex`
(`docling_threaded_base.h:993-1035, 1039-1087, 866-870, 438-475`). A detached run's `final_state` and
`fatal_message` are written under the bookkeeping mutex before `active` is cleared, and read only after a locked read
of `active`. The failure is a correctness failure: a lost page, a page reported under the wrong run, a wrong
capability flag. I did not check whether rendering a parse-only page that is wrongly marked renderable is safe; the
fix removes that path.

**Is the C layer itself exposed? No: in C it is a caller error by the spec.** spec §1.4 (`docs/api/spec.md:99-103`):
"A parser and its runs are used by one thread at a time", with exceptions only for `cancel*` and the last release.
The C++ SDK wraps C under the same §1.4 rule, and C++ promises no safety beyond it. Rust is safe: one
`Arc<Mutex<()>>` covers `load`, `unload`, `page_count`, `run` and `Run::next` (`rust/docling-pdf/src/run.rs:76-160,
340`), and `cancel` stays outside it (L66 (1)). Only Python lets ordinary code break the C precondition.

**The proposed fix (one call mutex per Python parser, shared by all its runs, with `cancel` outside it) is correct and
sufficient.** Sketch:
- `guarded` holds `std::shared_ptr<std::mutex>`.
- `py_run` gets the same pointer at construction (`native.cpp:787`: `new py_run(p.call(...), p.m)`), and
  `py_run::call_m` becomes that pointer.
- The pointer must be shared (`shared_ptr`), because a `Run` can outlive its Python `Parser`.
- `ptr_m` stays per run.

Deadlock check:
- **GIL.** Every path releases the GIL before it takes the mutex: `release_gil r;` comes before the lock
  (`native.cpp:228-229, 235-236, 265-266, 280-295`). Locals are destroyed in reverse order, so the mutex is released
  before the GIL is retaken and before `drain_logs` runs. A log callback that calls `parser.load()` therefore does
  not find the mutex held.
- **`Run.close()`** still cancels before it takes the (now shared) mutex (`:278-298`), so a `next()` blocked on
  another thread wakes up. If a `parser.load()` is running, close waits for it; a load is finite.
- **`Parser.close()` / `load()` while another thread is blocked in `next()`** now waits until that `next()` returns,
  which happens when the next page completes. This is the same unfair but finite wait L66 (1) accepted for Rust.
  Workers never need the GIL or this mutex, so there is no lock cycle.
- **Same-thread re-entry.** No code path takes the mutex and then calls a method that takes it again. The `py_run`
  is constructed after `call()` returns, and a `dp::Run` last release under the lock runs no Python.

Test (deterministic, built on the existing slow-page child of `test_cancel_and_close_wake_next`,
`tests/test_unit_native_conformance.py:792-855`):
- Setup: a parser with 1 thread and `max_pending_results=1`, one run over a one-page slow PDF.
- The main thread blocks in `run.next()`.
- A helper thread waits 0.3 s, then calls `parser.load(...)`.
- With the shared mutex, the load waits until `next()` returns the slow page. The run has then finished, so the load
  detaches it and succeeds. Assert: the load returned, `run.next()` returned the page, and `run.next() is None`
  afterwards.
- With the bug put back (separate mutexes), the load runs during `next()` and raises `InvalidArgumentError`
  ("cannot load while a run is running"), so the test fails.

The reviewer suggested a "concurrent replacement-run regression". Without a pause seam it would almost never hit the
race window, so it would pass with the bug present. Test the shared lock instead, as above.

Docs: spec §1.9 (`docs/api/spec.md:234`), "`Parser` and `Run` serialise their calls", becomes "a parser and its runs
share one call mutex (except `cancel*`)", as §1.10 says for Rust. The file header comment of `native.cpp` (lines
11-14) changes the same way.

## Finding 3: the page-error rows do not prove the run continues (P2)

**Classification: LEGITIMATE-MINOR (test gap, not a product bug). Introduced by 4a.2 (row and the C/C++ runners) and
copied into 4a.3 and 4a.4. Fix in this fix-up round. It is not exit-blocking, but L42 (a) allows fixing it, it is
cheap, and the 4a exit is "conformance in four languages".**

**Confirmed.**
- The row is `damaged_page.pdf	page_error	2	unknown` (`tests/conformance/slice.tsv:85`).
- All four runners skip every successful result and count only errors: `test_unit_native_conformance.py:280-291`,
  `c_consumer.c:712-745`, `test_sdk_conformance.cpp:420-433`, `conformance.rs:420-443`.
- `damaged_page.pdf` is a two-page file cut off inside page 2's content stream (`make_fixtures.py:61-65`), so the
  failing page is the last page. A run that drops successful pages, or one that ends at the first page error, still
  passes the row.

**Recommended fix (no TSV change, no new verb, L63 (1)).** In each runner, start the row's run with two requests:
`pages(doc, [n])` first, then `range(doc, 1, n-1)`. Collect the successful page numbers, and assert exactly one error
(at page `n`, as now) and successes equal to `{1, …, n-1}`.
- Putting the failing page's request first makes the run deliver a healthy page after the error.
- I checked this with the installed `_native`. With `threads=1` and with `threads=4` (`max_pending_results=1`),
  delivery is `[(2, error), (1, ok)]`.
- The set comparison does not depend on order (L62 (1)).
- This is the reviewer's "healthy request after the damaged request", inside the same document, so no runner needs
  a second source or a second load.
- spec §10 row text (`docs/api/spec.md:488`) gains "the failed page's request comes first; every other selected page
  still arrives".

**Bite (proposed, not run).** Put back "a page error ends the run", for example by calling `engine.cancel_run()`
after a `PAGE_ERROR` in `dpdf_run_next`. The new row then fails in all four runners because page 1 is missing. The
current row passes in Python, C++ and Rust. In C it hangs (M1).

## The reviewer's other statements

| Statement | Classification | Note |
|---|---|---|
| L66 (3): no engine data race or memory unsafety from `load()`/`next()` alone; a separate correctness failure | **LEGITIMATE** | Confirmed above (Finding 2), by code and reproduction. |
| "No additional blocker" in locking, wake-ups, rollback, destruction order | **Consistent with what I checked** | I re-checked `next`, `cancel_run`, `end_run`, `detach_terminal_run`, the run destructor and the load path. Nothing else blocking. This was not a full re-review of the engine. |
| L64's logging argument holds | **LEGITIMATE** | With the Finding 1 fix, Rust also cannot re-enter the setters. |
| The SDK empty-queue stress check can pass without cancelling (`n <= 5`, `tests/cpp/test_run_lifecycle.cpp:56-70`) | **LEGITIMATE-MINOR, no action** | True: the random delay can exceed the run. The check exists to give the thread sanitizer interleavings to inspect, and cancellation is proved by the deterministic engine tests and the Python wake tests, as the reviewer says. |
| The qpdf 11 skip leaves page errors untested on that route | **LEGITIMATE, already acknowledged** (L66 (2)) | Upstream qpdf behaviour. The 4a.4 report (§6) already proposed a backlog entry; record it as **B30**: a damaged-page fixture that qpdf 11.8 can recover. |
| `Run<'p>` assessment | **LEGITIMATE (agree)** | Borrowing `&mut Parser` would forbid holding finished run A while starting B (L62 (a)). Borrowing `&Parser` makes `Run: Send` need `Parser: Sync`, which it is not. Keep the shared lock. |

## Missed by the reviewer

**M1. The C runner's `page_error` loop never ends on `CANCELLED`.** `tests/c/c_consumer.c:722-728` stops only on
`DONE` or a failed call. A `CANCELLED` state (5) is skipped with `continue`, and `dpdf_run_next` keeps returning it,
so the loop spins forever. The library cannot reach this today, but it would turn the Finding 3 bite into a hang.
- Classification: **LEGITIMATE-MINOR. Introduced by 4a.2 (test code). Fix with Finding 3** (one condition: stop on
  any state other than `PAGE`/`PAGE_ERROR`).

Nothing else came up. I checked Python's own reentrant `set_log_callback` and found it safe.

## Fix now (one fix-up round)

1. **Rust log setters** (Finding 1): a thread-local "inside the callback" flag in `lib.rs`, checked by
   `set_log_callback` and `set_log_level` before any lock. Add a `log_callback.rs` test; the bite was run in scratch.
   One sentence in the doc comment and in spec §1.10.
2. **Python shared call mutex** (Finding 2): `std::shared_ptr<std::mutex>` shared by a `Parser` and all its `Run`s,
   with `cancel*` outside it. Add the deterministic slow-page test (load during a blocked `next`). Update spec §1.9
   and the `native.cpp` header comment.
3. **Page-error rows** (Finding 3 and M1): two requests (failing page first) and an exact check of the successful
   pages in all four runners. The C loop also stops on any terminal state. Update the spec §10 row text. No TSV
   change.

Verification per L40:
- Each new test, plus the bite for 1 and 2. The bite for 3 is optional; one runner suffices.
- One full run of the affected suites: cargo test on both toolchains, the Python conformance file, ctest
  `build-native`.
- Pre-commit.

## Backlog / later

- **B30**: a damaged-page fixture that qpdf 11.8 recovers, so the `page_error` row also runs on the system-qpdf
  route (upstream behaviour; L66 (2); 4a.4 report §6).
- Optional and not recommended: a thread-local guard in the C library, so that the C and C++ setters return
  `INVALID_ARGUMENT` from inside the callback. C/C++ re-entry is a documented caller error, so this would be
  hardening beyond the contract, not a fix. Add it only if a caller needs it.

## Decisions for the user

None are needed. All three fixes stay inside 4a's own code and contracts. Two host choices are open (the user may
override): recording B30, and rejecting the C-layer setter guard. The Finding 2 fix makes Python's `Parser.close()`
and `load()` wait for another thread's `next()` to return. That is a small behaviour change, already accepted for
Rust in L66 (1); it is worth one sentence in the fix-up report.
