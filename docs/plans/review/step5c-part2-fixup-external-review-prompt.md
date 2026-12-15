# Step 5c part 2 fix-up check (read-only)

You are an independent reviewer of the **fix-up of step 5c part 2** of docling-pdf. The repository is the current
working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 being turned into a native PDF library with a C ABI, a header-only
C++ SDK, a nanobind Python binding and a Rust binding. Step 5c part 2 was reviewed in two halves
(`docs/plans/review/step5c-part2a-external-review-codex.md`, the one Python editor;
`docs/plans/review/step5c-part2b-external-review-codex.md`, the page frame, annotation table, crops and decoded
images; both REQUEST CHANGES). Both were validated (`step5c-part2a-external-review-validation.md`,
`step5c-part2b-external-review-validation.md`, same folder). The fix-up decisions are ledger **L225**
(`docs/plans/LEDGER.md`; grep for the row): fix A1–A5 and B1, B4; B2, B3 and A6 are not fixed (owner questions Q77,
Q78; backlog B105).

The fix-up is `git log --oneline f0cf29a..17beb93`:
- `201b950` fix(python): A1 (`open(Source)` copies the `Source` before releasing the GIL; a subprocess race test),
  A2 (the shim's `append` raises `StaleHandleError` for another editor's view or a view taken before `open()`),
  A3 (`add_table_of_contents`' leading page number positional), A5 (the GIL test's child asserts its except
  branch), B1 (Python `crop()` copies its `Rect` before releasing the GIL), B4 (frames named in the
  `Page.annotations()` and C++/Python `crop()` docstrings); stub regenerated;
- `17beb93` docs: A4 (the stale guide statements and the spec §8 `get_fields` row) and the report section
  "Review fix-up (L225)" in `docs/plans/review/step5c-part2-implementation-report.md`.

## What to check

1. Each fix does what L225 and the validations say, fully. A1: is any other method that takes a `Source`, a
   stream or a borrowed object across the GIL release left with the same pattern? A2: both the selection and the
   recheck paths; nothing that worked before (views of the target editor itself) now fails. B1: the same for other
   methods that take a `Rect` and release the GIL.
2. The new tests would fail without their fixes; the race test is not flaky in the passing direction; nothing was
   weakened, skipped or adjusted (L139).
3. The four languages agree (U1); the spec and the stub match what was built.
4. Nothing outside the fix-up changed, no output changed, and nothing new was introduced.
5. Privacy (L201): no tracked file or commit message in the range contains local machine paths, machine, VM or host
   names, private repository names or personal data. A generic scratch folder such as `/tmp/step5c2-fix/` is allowed
   (L215).

## Known caveats (do not report these unless you disagree with the reasoning)

- B2 (non-dictionary `/Annots` entries get no row), B3 (the 16-bit refusal reads the dictionary depth) and A6 (the
  upstream private-path lines in `.plans/completed/` and archived benchmark files) are not part of this fix-up: owner
  questions Q78, Q77 and backlog B105. Q74–Q76 are also open owner questions.
- B1 has no regression test: the validation found the race not reproducible in ordinary use (31,952 crops).
- `cargo test` was not rerun: the only header change is a comment in the C++ header.
- Reported: full suite 2,601 passed / 2 failed / 4 skipped of 2,607 (the 2 are the known environment-dependent
  launcher-cache tests in `test_unit_performance_report.py`); ctest 14/14; C and C++ conformance 1,212 rows, 0
  failures.
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings, each with a severity
(P1 blocking, P2 should fix, P3 minor), `file:line` evidence, the classification, and a concrete fix. Say what you
ran. The review is written to `docs/plans/review/step5c-part2-fixup-external-review-codex.md` from your stdout.
