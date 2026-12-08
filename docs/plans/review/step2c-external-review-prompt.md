# Step 2c external review prompt (worker containment)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (branch `main`). Work **read-only**: do not modify, create or delete
any file, do not build into the tree, do not commit. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: decision **L30** (this step's scope, from the user), L23–L29 (engine in `src/engine/`,
  the no-Python build `DOCLING_PDF_BUILD_PYTHON=OFF`, L29's deterministic test-hook pattern), and the step log row
  "2c — worker containment".
- `docs/plans/standalone-multilanguage-bindings.md` §14 "2c" (goal D-R7, scope, exit), §3 rule 3 (no exception
  escapes a worker thread), §6 (the public `FATAL` result is for step 4a, not this step), §8 item 4.
- Commit range: `0f0ff29..1ba31d1` (`git diff 0f0ff29..1ba31d1`). Implementation report:
  `docs/plans/review/step2c-implementation-report.md`.

## Check
1. **Containment is complete.** Every thread the engines start (`grep -rn "std::thread\|emplace_back(\[" src/`)
   runs entirely inside the catch-all: per-worker cache construction, the page loop, `publish_result`, and the
   code after `worker_loop()` (`finish_worker`). Can any exception still escape a thread, or reach
   `std::terminate` (e.g. `fail_run` itself throwing, `noexcept` paths, destructors, `std::thread` construction
   in `start_workers`)?
2. **Fatal state correctness.** First error kept; later workers stop; consumer and producers blocked on a full
   queue are woken; no deadlock or lost wake-up (check every wait predicate against `fatal_error`); shutdown,
   destroy, cancel and unload after a fatal state join cleanly; the reset on last unload is race-free.
3. **Behaviour choices** (state whether you agree, with reasons): `has_tasks` throws as well as `get_task`;
   results already buffered are discarded rather than delivered first; the state persists until the last
   document is unloaded.
4. **Page errors** still become per-page results, unchanged (no page failure turns fatal).
5. **Exit:** the C++ test `tests/cpp/test_worker_containment.cpp` injects throws outside a page, reaches the fatal
   state, and fails if `std::terminate` is called; it is registered in ctest and built in the no-Python
   `checks.yml` step. Are the injections real (would they fail without the fix; the report gives a bite check)?
   Are the tests deterministic? Is relying on `glyph_bbox_cache` reserving at construction fragile?
6. **Python:** `iterate_results`/`get_task` raise one `RuntimeError` naming the cause; no new public API; the
   test `tests/test_unit_worker_containment.py` (it swaps a private `_parser`) is acceptable?
7. **Scope:** nothing beyond L30 (no public Run/FATAL types, no unrelated changes); docstrings accurate.

## Known caveats (do not re-report unless you disagree)
- Not verified: Windows, Linux x86_64, CI (nothing is pushed), TSan/ASan; no bite check of the Python test.
- The font-table initialisation race (L29) is deferred to 3b.

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then findings, each with severity
(blocking / should-fix / minor), `file:line`, the evidence, and a concrete fix. Mark what can wait for a later
step (4a etc.). Be concise; no findings is a valid answer if you checked.

The host writes your stdout to `docs/plans/review/step2c-external-review.md`.
