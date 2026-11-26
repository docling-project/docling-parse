# Step 2c second fix-up external review prompt

You are an independent reviewer. Repo root: `<repo>` (`main`). Work
**read-only**: modify, create or delete no file; no builds in the tree; no commits. Print your review to stdout.

## Context
- `docs/plans/LEDGER.md` decision **L32** (this fix-up's scope), L31, L30.
- The finding it answers: `docs/plans/review/step2c-fixup-external-review-codex.md`, validated in
  `docs/plans/review/step2c-fixup-external-review-validation.md`.
- Review only: `git diff 261b857..026ef26` (`src/engine/docling_threaded_base.h` `fail_run`,
  `tests/cpp/test_worker_containment.cpp`) and the report `docs/plans/review/step2c-fixup2-report.md`.

## Check
1. `fail_run()` now pops buffered results one at a time under `queue_mutex` and destroys each after unlocking.
   Is every result destroyed outside the lock, with no allocation on libstdc++/libc++? Is it race-free while the
   lock is dropped between pops: can another thread (another failing worker in `fail_run`, `publish_result`
   after the fatal state, `get_task`/`has_tasks`, `cancel_document`, unload and the reset of the fatal state on
   the last unload, `shutdown_workers`) push to, pop from or reset `results_queue` so that a stale result
   survives into a fresh run, a result is lost to a consumer that should have had it, or a waiter misses a wake-up?
   Is `noexcept` still sound (what in the loop can throw)?
2. The probe test bites (the report gives 300/300 failures on the old code) and is deterministic.
3. Nothing beyond L32 changed.

Known and not to re-report: L31's finding 3 is deferred to 4a; no allocation-failure test; not verified on
Windows, Linux, CI, TSan/ASan.

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES; then findings with severity, `file:line`, evidence,
fix. No findings is a valid answer. The host writes your stdout to
`docs/plans/review/step2c-fixup2-external-review-codex.md`.
