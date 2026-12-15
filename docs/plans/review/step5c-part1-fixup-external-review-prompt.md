# Step 5c part 1 fix-up check (read-only)

You are an independent reviewer of the **fix-up of step 5c part 1** of docling-pdf. The repository is the current
working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 being turned into a native PDF library with a C ABI, a header-only
C++ SDK, a nanobind Python binding and a Rust binding. Step 5c part 1 was reviewed
(`docs/plans/review/step5c-part1-external-review-codex.md`, REQUEST CHANGES, 2 P2 and 1 P3), the review was
validated (`docs/plans/review/step5c-part1-external-review-validation.md`), and the fix-up decisions are ledger
L213 and L214 (`docs/plans/LEDGER.md`), with the owner's box rule L211 and L212.

The fix-up is `git log --oneline 411a7e3..6375243`:
- `591feb4`: the form depth count at the annotation-appearance and soft-mask entry points (review finding 1);
- `e502c7d`: the memory option's page count restarts with every run, in the spec and the C header, plus a two-run
  C case (finding 2);
- `28595de`: the B57 numbers at run end are "a third to four fifths" (finding 3);
- `d55793b`: the reported widget and link boxes are ordered (L211, L212); the raw box that drives drawing stays as
  stored, so rendering is unchanged (L213 (2)); one reference record refreshed (L213 (3));
- `6375243`: the report section "Fix-up (L214)" in `docs/plans/review/step5c-part1-implementation-report.md`.

## What to check

1. Each fix does what L214 says, fully: for finding 1, does every path that first draws a form now count toward the
   32-level cap, with no double counting on the ordinary `Do` path and no leak or stale state on the error path?
2. The box fix orders only the reported widget and link boxes, in every table and language that reports them, and
   changes nothing that drawing reads.
3. The new tests would fail without their fixes; nothing was weakened, skipped or adjusted (L139). The only reference
   change is the one record L213 (3) allows.
4. The four languages agree (U1); the spec matches what was built.
5. Nothing outside the fix-up changed, and nothing new was introduced.
6. Privacy (L201): no tracked file or commit message in the range contains local machine paths, machine, VM or host
   names, private repository names or personal data.

## Known caveats (do not report these unless you disagree with the reasoning)

- The form fixtures are two two-page files instead of one four-page file, because a `page_error` row allows one
  failing page per file.
- Bindgen was not rerun (the header change is a comment only); Rust 1.75 and the bo767 sample were not rerun.
- The two failing pytest tests are the known environment-dependent launcher-cache tests.
- Backlog items B99–B103 (L214) are deferred on purpose; candidates 2 and 5 go to part 2.
- Classify each finding as **introduced / pre-existing / upstream** (L42). Only introduced, exit-blocking or
  critical findings are fixed now.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings, each with a
severity (P1 blocking, P2 should fix, P3 minor), `file:line` evidence, the classification, and a concrete fix. Say
what you ran. The review is written to `docs/plans/review/step5c-part1-fixup-external-review-codex.md` from your
stdout.
