# Fix-up check: the docling-pdf CLI after its external review

You are an independent reviewer. Work **read-only** in this repository (the current directory). Do not modify, create
or delete any file, do not build into the repository, and do not run git commands that change state. Write your review
to standard output only.

## Context

The CLI step added a native command-line tool `docling-pdf` (C++ on the header-only SDK of the docling-pdf PDF
library). Its external review (`docs/plans/review/cli-external-review-codex.md`, REQUEST CHANGES) was validated in
`docs/plans/review/cli-external-review-validation.md`: findings 1–8 and the README run's (a) and (d) are to be fixed;
9 is wrong; (b) went to the backlog (B128); (c) is by design. The host's decisions are in `docs/plans/LEDGER.md` row
**L297**: (a) a `-o` target that is not a regular file is refused with status 20 and a message naming `-o -`; (d)
`page_number` is accepted in `--fields`. The design is `docs/plans/review/cli-scoping.md` rev 4.1; the implementation
report `docs/plans/review/cli-implementation-report.md` ends with the section "Fix-up after the external review".

Check these commits only:
- `229d7d8` and `8736374`: the fix-up (`app/docling_pdf_cli.cpp`, `app/cli/output.h`, `tests/test_unit_cli.py`,
  `tests/cpp/test_cli_writer.cpp`).
- `8ddc17e`: the owner's README refresh (L296): a "From the shell" part in the Quick start and the section
  "Command-line tool (experimental)" rewritten as a usage guide with real output.

## What to check

1. Is each validated finding (1–8, a, d) **actually fixed**, in every code path it applies to (single-file and batch;
   `render`, `images`, the page-order commands, the edits)? Does each have a test that would fail without the fix?
2. Did the fix-up **break or regress** anything: the byte-for-byte rule between batch and single-file output (Q146
   (d)); exit statuses (the `dpdf_status` number, a batch exiting with the first failed file's by input order); no
   input modified unless `--in-place`; `--in-place` itself; `-o -`; the writer pool's threading (data races,
   deadlocks, lost errors, threads outliving their data); Windows code paths (not compiled in this step, L293: judge
   by reading).
3. Is the new output-path logic correct: case folding (including non-ASCII), links, a second output onto one file,
   non-regular targets, temporary names, cleanup of temporary files on every failure path?
4. **README:** is every command and output it shows true for the code at `8736374` (options, defaults, file names,
   exit statuses, the `-o /dev/null` refusal now in effect)? Is it consistent with `--help`, and does it keep the
   experimental note? Is anything in it private (local paths, machine names, personal data)?
5. Anything new the fix-up introduced. Classify each finding as introduced by the fix-up, introduced by the CLI step
   and missed, or pre-existing (ledger L42, "port, not bug hunt").

## Output

Findings, most severe first: severity (**BLOCKER**, **MAJOR**, **MINOR**, **NIT**), class, `file:line`, what is wrong,
a concrete failure scenario, the smallest fix. Then a verdict: **APPROVE**, **APPROVE WITH CHANGES**, or **REQUEST
CHANGES**, and what you could not check. The host writes your output to
`docs/plans/review/cli-fixup-check-codex.md`.
