# Step 4a external review prompt (parser slice: run contract in C, C++, Python, Rust)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L59, L60** (go and 4a decisions A1–A7, b1–b17), **L62** (holistic review outcomes; its
  user directive: the parser has no random-access page reader by design, pages arrive in completion order and no
  order is promised; host decisions (a) detached old run handles and overlap rejection, (b) Rust iteration and thread
  markers, (c) spec, (d) Python `os.PathLike` and README), **L63** (test growth rules), **L64–L66** (4a.2–4a.4
  outcomes), L54 (SDK borrowing rule), L40, **L42 (port, not bug hunt)**, the step-log row "4a", the Post-v1 backlog.
- `docs/plans/standalone-multilanguage-bindings.md` §3, **§6 (parser)**, §9.1–9.4, §12.3, **§14 "4a"** (exit:
  cancel/destroy with empty and full queues under TSan; conformance in C, C++, Python, Rust) and its migration rule.
- `docs/plans/review/step4a-scoping.md` (where it differs from L60/L62, the ledger wins).
- The implementation: `git log --oneline f013db7..3e3d2e3`, `git diff f013db7..3e3d2e3 -- . ':!docs/plans'`
  (4a.1 `91f5cc4..1c9d7fe` engine run contract + legacy port; 4a.2 `ca0d2ac..3453e72` C ABI + C++ SDK;
  4a.3 `11d2289..08ade3b` Python `_native`; 4a.4 `d4b074f..3e3d2e3` Rust + final checks).
- Reports: `docs/plans/review/step4a1-implementation-report.md`, `step4a2-…`, `step4a3-…`,
  `step4a4-implementation-report.md`.

## Check
1. **Engine run contract** (`src/engine/docling_threaded_{base,parser,renderer,results}.h`): `start_run`/`next`/
   `cancel_run`/`end_run`, per-request decode config, the request index in results; cancel, unload, fatal and
   thread-start failure (L31) with empty and full result queues; locking and wake-ups (lost notifications, waits
   that never end, results destroyed under `queue_mutex`, L32); do the legacy callers (pybind11, `iterate_results`,
   `run_scaling`) behave as before?
2. **C ABI** (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`): requests, runs, `cancel*` from any thread,
   detached old run handles (L62 (a)), overlap rejection, `renderable` taken from the request, a quiet `CANCELLED`
   (A4), the bookkeeping mutex, `page_count(Source)`, the log callback (no lock held by any binding trampoline;
   the engine logs under `queue_mutex` during a load, accepted in L64 — is that reasoning right?), default level
   ERROR, error categories and 1-based page errors, ownership and release order, the export list.
3. **C++ SDK** (`include/docling_pdf.hpp`): per-category errors that do not slice, the L54 borrowing rule still
   enforced for the new types, `Run` iteration and `next()` → `nullopt` on cancel, the log setter.
4. **Python** (`src/python/native.cpp`, `docling_pdf/__init__.py`, `docling_pdf/_native.pyi`): `cancel*` outside the
   call mutex, `close()` = cancel + release, deferred log delivery (bounded queue, drops counted, no GIL in the
   trampoline, recursion guard), exceptions, the lazy re-export. **Specific question (L66 (3)):** `Parser` and `Run`
   have separate call mutexes, so ordinary Python code on two threads can call `parser.load()` (GIL released) while
   `run.next()` runs. Can this reach a data race or memory unsafety in the engine or C layer (e.g.
   `detach_terminal_run` calling `engine.next()`/`end_run()` under the bookkeeping mutex while `dpdf_run_next` calls
   `engine.next()` outside it)? If yes, it is a must-fix, not a backlog item.
5. **Rust** (`rust/`): soundness of every `unsafe` block and of the `Send`/`Sync` markers (L62 (b): `&mut` iteration,
   `Canceller: Clone + Send + Sync`, `Page: Send` without `Clone`); the shared parser/run call lock and cancel-on-drop
   (L66 (1)) — would a run that borrows its parser (`Run<'p>`) be simpler and equally sound?; `catch_unwind` in the
   log trampoline; the `compile_fail` doctests; `build.rs` linking; committed bindgen output and MSRV 1.75.
6. **Tests and proofs**: `tests/conformance/slice.tsv` (80 rows) and the four runners, `tests/cpp/test_run_lifecycle.cpp`,
   the Python deadlock and cross-thread cancel/close tests, the reported TSan/ASan runs and the checks that the tests
   fail with the bug put back. Do they prove the 4a exit? Rows that pass vacuously? The `page_error` skip on system
   qpdf 11 (L66 (2)).
7. **Spec and docs** (`docs/api/spec.md`, `README.md`): consistent with the code and L62 (c)/(d); no order promised;
   UNFROZEN status; what `max_pending_results` bounds; which calls block.
8. **Scope (L42, L60, L63)**: anything added beyond 4a, anything the 4a exit needs that is missing, anything deleted
   that the new API does not replace; over-engineering.

## Caveats known to the host
- Not verified: Windows/MSVC (L60 A7), native x86-64, CI (never run, Q16), Rust under a sanitizer.
- `DoclingThreadedPdfParser`, `PageParseResult` and the pybind11 module stay until 5b (L60 b11);
  `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe` and the parser/renderer split are not
  touched in 4a (L60 A5).
- The parser intentionally has no random-access page reader (L62 directive); do not recommend one.
- Known backlog: B22–B29 in the ledger. The 4a.2 report's "36 → 48" function count is a miscount (47, L66 (4)).
- Classify each finding as introduced by 4a (say which sub-step) / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step4a-external-review-codex.md`.
