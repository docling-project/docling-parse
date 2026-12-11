# External check: CLI scoping rev 4 (the fix-up of rev 3's review)

You are an independent reviewer. You are read-only: do not modify, create or delete any file, and run no build or
test. Read files in this repository only.

## What to check

`docs/plans/review/cli-scoping.md` rev 4 (commit `5bb7bd5`) fixes the findings of the review of rev 3
(`docs/plans/review/cli-scoping-rev3-external-review-codex.md`), as its validation decided
(`docs/plans/review/cli-scoping-rev3-external-review-validation.md`; owner answer Q148 in ledger row L282 of
`docs/plans/LEDGER.md`). Check **only** `git diff b8ed538 5bb7bd5 -- docs/plans/review/cli-scoping.md`; do not review
the rest of the scoping again. API reference: `docs/api/spec.md`, `include/docling_pdf.h`, `include/docling_pdf.hpp`,
`src/capi/docling_pdf.cpp`.

## Questions

1. Does rev 4 fix each finding the validation rated legitimate (1–9), as the validation says? Name any finding left
   open or fixed only in part.
2. Does a fix introduce a new problem: an API rule it breaks, a contradiction with the rest of the scoping or with
   L281/L282, an unbounded resource, a deadlock between the loader, the run's consumer, the writers and the per-file
   assembler, or a case that loses or corrupts output?
3. The validation rated two requests over-cautious (an extra benchmark baseline; fault injection into the writers,
   delayed early pages and forced completion orders as tests). Is either needed after all to prove §2.6? Give the
   reason, or agree.

## Output

Start with a one-line verdict: APPROVE, APPROVE WITH CHANGES, or REWORK. Then numbered findings, most severe first,
each with a severity (BLOCKING, MAJOR, MINOR, NIT), the scoping line (`docs/plans/review/cli-scoping.md:N`), the
evidence (`path:line`), and a concrete fix. Mark what you could not verify as UNVERIFIED. Under about 700 words.
