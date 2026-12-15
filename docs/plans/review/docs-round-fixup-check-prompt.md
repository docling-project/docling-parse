# External check: the docs round's review fix-up

You check, read-only, one fix-up commit of docling-pdf's README and docs. Repository: the current directory, branch
`docling-pdf`. Do not modify any file. Write your answer to stdout.

## Context

- The owner's requirements: `docs/plans/readme-requirements.md`.
- The earlier review: `docs/plans/review/docs-round-external-review-codex.md` (13 findings, REQUEST CHANGES).
- Its validation: `docs/plans/review/docs-round-external-review-validation.md`.
- The ledger row: `docs/plans/LEDGER.md` L319. It includes the host's marker rule for finding 11: a
  `not-final` marker goes where a passage states the command line's behaviour, a packaging or distribution fact,
  or a version promise, not on a mere mention, link or navigation row.

The commit to check is `9e5f930` (`git show 9e5f930`). Only its README and `docs/` page changes, not
`docs/plans/`.

## What to check

1. Does each of the 13 findings' fix, as the validation describes it, resolve the finding? Is each fix true
   against the code (headers, Python stubs and sources, Rust crate, CLI sources, `CMakeLists.txt`)?
2. Did the fix-up introduce anything wrong: a broken example, a wrong statement, a broken link or anchor, a
   README workaround hint, a workaround in the docs without its warning box and marker, or legacy talk outside
   the migration page?
3. Privacy: no local machine paths, host or VM names, private repo names, personal data or credentials in the
   changed files.

Do not re-review the parts of the docs the commit did not change. The known and accepted items of
`docs/plans/review/docs-round-external-review-prompt.md` stay accepted.

## Output

For each finding: a severity (BLOCKER, MAJOR, MINOR), the file and line, what is wrong, the evidence, and a
suggested fix. End with a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES.
