# Second fix-up check: the docling-pdf CLI

You are an independent reviewer. Work **read-only** in this repository (the current directory). Do not modify, create
or delete any file, do not build into the repository, and do not run git commands that change state. Write your review
to standard output only.

The CLI step's fix-up check (`docs/plans/review/cli-fixup-check-codex.md`) found three problems: (1) a batch `render`
checked each page file only against its own input, so a link in the output folder could replace another input; (2)
`--fields page_number` alone wrote malformed TSV and JSON lines; (3) the edits refused a non-regular `-o` with status
12 instead of 20. Commit **`02704a8`** fixes them; its validation and fix are described in the section "Second fix-up
(the fix-up check)" at the end of `docs/plans/review/cli-implementation-report.md`. Ledger rows L297 and L298 give the
rules (a non-regular `-o` is refused with 20; no input is ever modified unless `--in-place`).

Check **only `02704a8`**: is each of the three fixed in every path it applies to (single-file and batch; `render`,
`images`, the page-order commands, the edits)? Does each have a test that fails without it? Did the change break
anything: the byte-for-byte rule between batch and single-file output, exit statuses, `--in-place`, `-o -`, the
case-sensitive and case-insensitive file systems (the pre-write checks now ask the file system instead of folding
case), Windows paths (not compiled in this step: judge by reading)? Anything new it introduced?

Output: findings, most severe first, each with severity (BLOCKER, MAJOR, MINOR, NIT), `file:line`, a concrete failure
scenario and the smallest fix; then a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. The host writes your
output to `docs/plans/review/cli-fixup2-check-codex.md`.
