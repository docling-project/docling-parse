# Step 4a fix-up external review prompt

You are an independent reviewer of a fix-up round in the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- Your earlier review of step 4a: `docs/plans/review/step4a-external-review-codex.md` (REQUEST CHANGES, 3 findings).
- Its validation: `docs/plans/review/step4a-external-review-validation.md` (all 3 LEGITIMATE, plus one missed C
  runner bug).
- The decisions: `docs/plans/LEDGER.md` **L67** (what to fix and how; rejected alternatives), and L42 (port, not bug
  hunt), L63 rule 1 (no new TSV verb unless it checks API behaviour).
- The fix-up: `git log --oneline 3f0b354..10f34b8`, `git diff 3f0b354..10f34b8 -- . ':!docs/plans'`, and its report
  `docs/plans/review/step4a-fixup-report.md`.

## Check
1. **Rust (L67 (1))**, `rust/docling-pdf/src/lib.rs`: does the thread-local "inside the callback" flag make
   `set_log_callback` and `set_log_level` from within a callback safe on every path (set before the user closure
   runs, cleared on unwind as well as on return, checked before any lock)? Can safe Rust still free or mutate the
   callback state during a call by any other route (another thread, a nested callback, panics)? Does the test
   prove it?
2. **Python (L67 (2))**, `src/python/native.cpp`: does one call mutex shared by a `Parser` and all its runs close the
   old-run-takes-new-run's-result interleaving? Are `cancel*` still outside it, does `close()` still cancel first,
   and is there any new deadlock (with the GIL, the deferred log drain, `close()` waiting for `next()`, destruction
   order of parser and runs)?
3. **Page-error rows (L67 (3))**, the four runners: is continuation now proven (exact set of healthy pages, the
   failing request first), consistently across C, C++, Python and Rust, with the TSV unchanged? Does the C runner's
   loop end on a cancelled run?
4. Anything the fix-up introduced, or any part of your three findings it left open.

## Caveats known to the host
- Not verified: Windows/MSVC, x86-64, CI (Q16), the RHEL/system-qpdf route, sanitizer runs for the fix-up.
- The Python race needs an inserted pause to reproduce, so the new test checks the shared lock (a load from another
  thread waits while `next()` waits on a slow page).
- Classify each finding as introduced by the fix-up / left open from 4a / pre-existing, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. If there are none, say so. Keep it concise. The host writes
your stdout to `docs/plans/review/step4a-fixup-external-review-codex.md`.
