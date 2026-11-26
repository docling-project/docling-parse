# Step 2b fix-up external review prompt

You are an independent reviewer of the **step 2b review fix-up** in the git repository at
`<repo>`. You did not write it. Judge it on the evidence.

**You are read-only.** Do not modify, create or delete any file, and do not build or run tests. Use `git show`,
`git diff`, `git grep` and file reads. Print your review to stdout.

## Scope

Only the fix-up commits `196d692..a410eb9`: `git diff 196d692 a410eb9`. They apply the five fix-now items of
ledger decision **L29** (`docs/plans/LEDGER.md`), which came from your earlier review
(`docs/plans/review/step2b-external-review-codex.md`) and its validation
(`docs/plans/review/step2b-external-review-validation.md`). The implementer's evidence is in
`docs/plans/review/step2b2-implementation-report.md`, section "Fix-up (L29)".

## What to check

1. Does `on_unload_joining()` (`src/engine/docling_threaded_base.h`, used in `tests/cpp/test_threaded_cancellation.cpp`)
   remove the race deterministically? Is the hook called at the right point (after unload is marked in progress,
   before or while joining)? Is it a true no-op for production (no cost, no behaviour change, correct CRTP
   dispatch)? Can the test now deadlock or pass vacuously?
2. Does the compile guard really compile the parser, renderer and editor engine headers in the no-Python build?
3. `ENVIRONMENT "DOCLING_PDF_RESOURCES="`: does the lookup treat an empty value as unset, and is the test still
   meaningful?
4. The `checks.yml` step: is it a correct Python-free build (`DOCLING_PDF_BUILD_PYTHON=OFF`, the disable flags, its
   own build directory)? Does it run every ctest case that the configuration registers? Does it rely on anything a
   GitHub runner would not have? The other steps of the job must still work.
5. The plan change (`--platform`).
6. Anything outside L29's five items, or anything L29 asked for that is missing.

Known caveats: CI has never run (nothing is pushed). The CI step was checked locally on macOS only. Findings 3 and 5
of your earlier review are deferred to 3b and 3a by L29; don't re-report them.

## Output format

1. A verdict: APPROVE, APPROVE WITH CHANGES or REJECT.
2. Numbered findings with severity (blocking / should-fix / minor), `file:line` evidence and the concrete fix, or
   "no findings".
3. What you checked, briefly.
