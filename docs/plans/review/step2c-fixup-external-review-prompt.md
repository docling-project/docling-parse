# Step 2c fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout.

## Context
- `docs/plans/LEDGER.md` decision **L31** (this fix-up's scope), L30 (step 2c), L29 (the test-hook pattern).
- The validated review: `docs/plans/review/step2c-external-review-codex.md`,
  `docs/plans/review/step2c-external-review-validation.md`.
- Review only the fix-up: `git diff 6b95051..400bc9a` (`src/engine/docling_threaded_base.h`,
  `tests/cpp/test_worker_containment.cpp`) and its report `docs/plans/review/step2c-fixup-report.md`.

## Check
1. `fail_run()` no longer constructs a `std::deque`; `results_queue.clear()` runs in place. Is the fatal path now
   free of allocation on libstdc++ and libc++? Note that the buffered results are now **destroyed while
   `queue_mutex` is held** (the old swap destroyed them after the lock was released): can a `ResultType`
   destructor take `queue_mutex`, call back into the engine, block, or throw, so that this deadlocks or
   terminates? Look at the parser and renderer result types.
2. `on_publish_waiting()` is a no-op in production, called under the lock only when the producer is about to wait;
   the predicate is unchanged; test case 2 is now deterministic for the producer wake-up, with no sleeps.
3. Nothing beyond L31 changed.

Known and not to re-report: finding 3 is deferred to 4a; no allocation-failure test (L31); not verified on
Windows, Linux, CI, TSan/ASan.

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES; then findings with severity, `file:line`, evidence,
fix. No findings is a valid answer. The host writes your stdout to
`docs/plans/review/step2c-fixup-external-review-codex.md`.
