# External review: CLI scoping rev 3 (the changes since rev 2)

You are an independent reviewer. You are read-only: do not modify, create or delete any file, and run no build or
test. Read files in this repository only.

## What to review

`docs/plans/review/cli-scoping.md` rev 3 (commit `b8ed538`): the scoping of a native C++ command-line tool,
`docling-pdf`, over the header-only SDK. Rev 2 (`19a712c`) was reviewed before
(`docs/plans/review/cli-scoping-external-review-codex.md`, validated in
`docs/plans/review/cli-scoping-external-review-validation.md`); do not review rev 2 again. Review **only what rev 3
changed**: `git diff 19a712c b8ed538 -- docs/plans/review/cli-scoping.md`. The owner's answers it builds in are ledger
row L281 in `docs/plans/LEDGER.md` (Q134–Q147); they are decisions, not open for debate, but say where the scoping
does not carry them out faithfully.

The largest change is the new **batch mode**, §2.6 (Q146): `text`, `table`, `page`, `geometry` and `render` over
several files or folders, "as efficient as possible" within the current API, with no library change. The reference
for API behaviour is `docs/api/spec.md`, checked against `include/docling_pdf.h` and `include/docling_pdf.hpp`;
`app/run_scaling.cpp` shows how the SDK is used for many documents today.

## Questions

1. **Faithful to L281.** Does rev 3 carry out each answer (the v1 edit set with `remove-encryption`, `rotate-page`
   and `encrypt` out of v1; no stability promise, experimental; `--in-place` kept with no input modified otherwise;
   the refusal of encrypted inputs; the batch mode's commands, inputs, outputs, failures and speed rules)? Is any
   rev 2 text left that contradicts them?
2. **Batch mode against the API.** Is §2.6's design possible with the SDK as it is: one run over requests of several
   documents, two parsers used in turn with loads into one while the other's run runs, unload after a run, a loader
   thread, page results handed to a writer pool, per-file page order for the files that need it? Name every API
   rule it would break (threading rules of §1.4 of the spec, the call lock, `max_pending_results`, unload while pages
   are outstanding, page lifetime after unload, a run per parser at a time) with `path:line`.
3. **Efficiency.** Does the design actually keep the worker threads busy and memory bounded (the group size, the
   hand-over between the two parsers, the writer queue, files held open, pages held for page order)? Is there a
   simpler design within the current API that is as fast, or a bottleneck it misses?
4. **Correctness and safety of batch outputs.** The mirrored output tree, name clashes, `--recursive`, links and
   loops in folders, an output folder inside an input folder, the output-is-an-input checks of §1.7, one `--pages` and
   `--password` for every file, the exit status, a failure in the middle of a batch, the byte-for-byte equality with
   the single-file command (rule L236 in the ledger).
5. **Sizes and agents.** Are §6's sizes and the three-agent split plausible, and are the §5 tests enough to prove
   §2.6?

## Output

Start with a one-line verdict: APPROVE, APPROVE WITH CHANGES, or REWORK. Then numbered findings, most severe
first, each with a severity (BLOCKING, MAJOR, MINOR, NIT), the scoping line (`docs/plans/review/cli-scoping.md:N`),
the evidence (`path:line` in the tree), and a concrete fix. Mark a finding you could not verify as UNVERIFIED.
Do not restate the scoping. Keep it under about 1,200 words.
