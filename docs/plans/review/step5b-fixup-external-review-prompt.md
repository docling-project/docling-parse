# Step 5b fix-up check (read-only)

You are an independent reviewer of the **fix-up** for step 5b of the docling-pdf refactoring. The repository is
the current working directory, on branch `main`.

**Do not modify, create or delete any file. Do not commit.** You may run read-only commands, and tests only if
they write nothing into the repository tree (use `-p no:cacheprovider`). Your stdout is the review.

## Context

- Step 5b removed the old Python path (the pybind11 module, `pdf_parser.py`, docling-core).
- The external review, `docs/plans/review/step5b-external-review-codex.md`, found 2 issues.
- The validation, `docs/plans/review/step5b-external-review-validation.md`, classified them, and the same
  validator applied a fix-up. The fix-up also carries items the user decided in ledger L182: remove the unused
  `-DPYTHON_EXECUTABLE` with the refresh script's check for it, and fix comments and help text that 5b made
  stale.

## Scope

Review only the fix-up commits: `git log --oneline 70a3287..cad839e`. These are `d130a5b` (the validation),
`f59c5cf`, `c002716`, `8a7e4c4` and `cad839e`. See `git diff 70a3287..cad839e`.

## What to check

1. Does `f59c5cf` restore the legacy behaviour of `scripts/benchmarking/run_performance_analysis.py`?
   - Option and run errors must fail loudly (non-zero exit with the native error).
   - Only the load and page selection may be caught, as in the legacy script: see
     `git show c27c51a~1:scripts/benchmarking/run_performance_analysis.py` or earlier history.
   - Does the new test in `tests/test_unit_performance_runtime.py` prove it?
2. Does the validation's OVER-CAUTIOUS verdict on `run_performance_benchmarking.py` hold?
3. Is the `-DPYTHON_EXECUTABLE` removal complete and consistent? Check `local_build.py`,
   `refresh_performance_benchmarks.sh`'s cache check and `tests/test_unit_performance_report.py`. Does the
   rest of that check still work?
4. Are the comment and help-text changes text only, with no behaviour change?
5. Is the Part B report's correction note accurate?
6. Did the fix-up introduce any regression, or change anything outside its scope?

## Caveats

- The 2 `test_incremental_launcher_checks_cache_before_building` failures in
  `tests/test_unit_performance_report.py` are environment-dependent and fail on the baseline as well.
- Do not rerun the full suite.
- Classify each finding as introduced (by the fix-up), pre-existing or upstream.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES or REQUEST CHANGES. List numbered findings, each with a severity
(P1/P2/P3), `file:line` evidence, its classification and a fix. Say what you ran. The review is written to
`docs/plans/review/step5b-fixup-external-review-codex.md` from your stdout.
