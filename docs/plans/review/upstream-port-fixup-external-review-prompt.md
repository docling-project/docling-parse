# External check of the upstream port's review fix-up (docling-pdf)

You are an independent reviewer. Work **read-only** in the repository root. Do not modify, create or delete any file;
your stdout becomes `docs/plans/review/upstream-port-fixup-external-review-codex.md`.

## Context

The upstream port (docling-parse `2c1d106..a7fab1c` into docling-pdf) had an external review
(`docs/plans/review/upstream-port-external-review-codex.md`, four findings) and its validation
(`docs/plans/review/upstream-port-external-review-validation.md`, with a "Fix-up" section). The owner's decisions are
in `docs/plans/LEDGER.md` row L278 (grep `^| L278 `): finding 1 fixed (introduced by the port); findings 2 and 3 to
the backlog (B122, B123) with no code change; finding 4 (quadratic text-clip visibility work, from upstream #501)
fixed now **with no output change**.

Review only these two commits:
- `365364f` fix(python): a newer visibility value keeps its number (finding 1).
- `5458838` perf(parse): text-clip visibility in about linear time (finding 4), with `tests/test_unit_text_visibility_cost.py`.

Compare `5458838` with the code before it (`git show 5458838`, `src/parse/pdf_decoders/text_visibility_tracker.h`)
and with upstream #501 (`git show 074afd4`, remote `upstream`).

## What to check

1. Finding 1's fix: an unknown visibility value is readable in Python as its number, from both `TextVisibility(n)`
   and a cell row; consistent with docling-pdf's other output value sets; C, C++ and Rust already keep the number.
2. Finding 4's fix: it gives **exactly** the same classification as before on every input (every glyph, every clip,
   paint and save/restore order, nested and unbalanced `q`/`Q`, the 64-paint cap, ties at the binary-search
   boundaries), and its cost is bounded (no remaining quadratic or worse path on crafted input). Memory safety,
   iterator invalidation, integer overflow.
3. The scaling test catches a regression to quadratic cost and is not flaky on a slow machine.
4. No private data (local paths, host names, personal data, credentials) in the two commits.

Do not report style nits. Classify each finding as introduced (by these commits) / pre-existing / upstream, with
`file:line` and a concrete failure scenario. End with a verdict: APPROVE, APPROVE WITH CHANGES or REQUEST CHANGES.
