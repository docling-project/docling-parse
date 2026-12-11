# External review prompt: fix-up check of the engine's log levels (L318)

You are an independent reviewer. Work **read-only** in the repository root (the current directory). Do not modify,
create or delete any file; write your review to stdout only.

## Context

Commit `b144ab8` changed the level of engine log calls from ERROR to WARNING or INFO, under the owner's rule in
`docs/plans/LEDGER.md` row L318: a harmless fallback (the program goes on and the result is sound) becomes WARNING
or INFO; a real failure (an operation fails, a page or document errors, data is lost or wrong) stays ERROR. Only
log levels change.

You reviewed it in `docs/plans/review/log-levels-external-review-codex.md` (REQUEST CHANGES, 8 findings). The
validation is `docs/plans/review/log-levels-external-review-validation.md`. The fix-up is commit `0722a0c`.

## What to check

1. Each accepted finding is applied in `0722a0c`: the calls the validation says to restore are at ERROR again, the
   `font_cid.h:471` split is undone (the code there equals `b144ab8~1`), and the commented call `page_font.h:1221` is
   back to its original text.
2. The calls the validation kept at the new level against the review (`cmap.h:850`, `text.h:1234`, `stream.h:3166`,
   `page_xobject_form.h:348`, `:362`): is its counter-evidence sound?
3. The new split at `page_font.h:2268` (about line 2269 at `0722a0c`): WARNING when the font box's top or bottom is
   usable, ERROR when neither is. Is the control flow and the message the same as before, and is the condition
   right?
4. `git diff b144ab8~1 0722a0c -- src`: apart from the `page_font.h` split, only level tokens change.
5. The report `docs/plans/review/log-levels-implementation-report.md` matches the code (counts, table, the case_14
   claims) and its open question for the owner (`page_font.h:856`, `:897`, `:908`, `:1196`) is stated fairly.
6. Privacy: no local machine paths (home folders, `/private/…`, `/var/folders/…`, session folders), host or VM names,
   private repository names, personal data or credentials in the diff or the commit message. `/tmp/loglevels/…` is
   allowed (L215).

Port, not bug hunt (L42): report only what the fix-up gets wrong or misses. The validation's backlog items are
pre-existing behaviour and out of scope.

## Output

A verdict (APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES), then numbered findings, each with severity
(BLOCKER, MAJOR, MINOR, NIT), `file:line`, what is wrong, evidence, and the fix. The host writes your stdout to
`docs/plans/review/log-levels-fixup-check-codex.md`.
