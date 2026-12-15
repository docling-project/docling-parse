# External review prompt: second fix-up check of the engine's log levels (L318)

You are an independent reviewer. Work **read-only** in the repository root (the current directory). Do not modify,
create or delete any file; write your review to stdout only.

## Context

The log-level step (ledger row L318 in `docs/plans/LEDGER.md`): a harmless fallback becomes WARNING or INFO, a real
failure (an operation fails, data is lost or wrong) stays ERROR, and only log levels change. Commits: `b144ab8`, the
fix-up `0722a0c`, and the second fix-up `afa24f6`. You checked `0722a0c` in
`docs/plans/review/log-levels-fixup-check-codex.md` (REQUEST CHANGES, 4 findings). `afa24f6` answers those four.

## What to check

1. Finding 1: the split at `src/parse/pdf_resources/page_font.h` (about line 2268 at `afa24f6`) now logs WARNING only
   when the height the font-box fallback gives is not zero. Is the condition right for every path into the block, and
   are the message and the assignments unchanged?
2. Finding 2: `page_xobject_form.h:348` and `:362` are ERROR again.
3. Findings 3 and 4: the report (`docs/plans/review/log-levels-implementation-report.md`) now gives the right
   `case_14` account and the right place for a later loss log. `0722a0c` is pushed, so its message is not rewritten;
   the report says so.
4. `git diff b144ab8~1 afa24f6 -- src`: apart from the `page_font.h` split, only level tokens change. The report's
   table and counts match the code at `afa24f6`.
5. Privacy: no local machine paths, host or VM names, private repository names, personal data or credentials in
   `afa24f6` or its message. `/tmp/loglevels/…` is allowed (L215).

Port, not bug hunt (L42): report only what `afa24f6` gets wrong or misses.

## Output

A verdict (APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES), then numbered findings, each with severity
(BLOCKER, MAJOR, MINOR, NIT), `file:line`, what is wrong, evidence, and the fix. The host writes your stdout to
`docs/plans/review/log-levels-fixup2-check-codex.md`.
