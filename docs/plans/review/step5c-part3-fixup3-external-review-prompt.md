# Step 5c part 3 third fix-up check (read-only)

You are an independent reviewer of the **third fix-up of step 5c part 3** of docling-pdf. The repository is the
current working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 being turned into a native PDF library with a C ABI, a header-only
C++ SDK, a nanobind Python binding and a Rust binding. Part 3's second fix-up (`841a3cf..b7d9487`, L257) got a
read-only check, `docs/plans/review/step5c-part3-fixup2-external-review-codex.md` (REQUEST CHANGES, two findings),
validated in `docs/plans/review/step5c-part3-fixup2-external-review-validation.md`. Read ledger row **L258** in full
(`docs/plans/LEDGER.md`; grep `^| L258 `): after a re-review of every render decision
(`docs/plans/review/step5c3-render-decisions-review.md`), the owner kept the earlier decisions and set a **render
rule**: in case of doubt, go with what is closer to pdfium, and (a) rendering ahead or later makes no difference,
(b) rendering at a canvas size or at a scale to the same size makes no difference. Q106 was answered **fix B**: a copy
of a tiling cell shifted by a step keeps the re-decoder; on a magnified overlapping cell the eager render at its own
scale then differs from 7.28.0 by the owner's choice. The log finding is fixed by the host (L42).

The third fix-up is `git log --oneline a394faf..8824219`:
- `938b296` fix(render): Q106 fix B in `src/parse/page_items/render_instructions.h` `translated()`; fixtures
  `tests/conformance/pattern_overlap.pdf`, `pattern_overlap_magnified.pdf` (`make_fixtures.py`); route rows and
  rule-(b) canvas rows in `slice.tsv`; `tests/test_unit_pattern_image_render.py` (7.28.0's hashes for
  `pattern_overlap.pdf`; the fix's own hashes for the magnified cell plus a check that the result is closer to
  pdfium than 7.28.0's); spec §7; `docs/plans/review/step5c-part3-lazy-render.md` §8;
- `1e5e6a3` fix(python): the log overflow summary keeps a negative unknown level (`src/python/native.cpp`);
- `8824219` docs: the section "Third fix-up after the second fix-up check (L258)" in
  `docs/plans/review/step5c-part3-implementation-report.md`.

## What to check

1. Each fix does what L258 and the validation say, fully. Q106: with the re-decoder kept, is every shifted copy on
   every path (nested patterns, patterns in forms and annotation appearances, soft masks, crops, eager, lazy,
   render-after-eager, canvas and scale forms) now equal across routes and forms (rule (a), (b))? Does any other
   output change? Is the re-decoder safe to share between the cell and its copies (lifetime, threads, the cache)?
   Log: does every path that delivers a level now keep an unknown one?
2. Is the spec's "same pixels on every route" statement now true everywhere the spec claims it? Name any remaining
   place in the renderer where the route or the canvas/scale form still reaches the pixels.
3. The new tests would fail without their fixes; nothing was weakened, skipped or adjusted; the pdfium comparison
   in the test is meaningful and its skip condition (pypdfium2 missing) cannot hide a regression silently in CI;
   every other fixture is byte-identical.
4. The four languages agree (U1); the spec, the stub and the reports match what was built.
5. Privacy (L201): no tracked file or commit message in the range contains local machine paths, machine, VM or host
   names, private repository names or personal data. Generic scratch folders such as `/tmp/step5c3/` are allowed
   (L215).

## Known caveats (do not report these unless you disagree with the reasoning)

- The magnified overlapping cell's difference from 7.28.0 (synthetic `pattern_overlap_magnified.pdf`; 7.28.0 draws
  the spilled strip coarser than the cell) is the owner's choice (Q106, L258). No regression-corpus tiling pattern
  overlaps; the bo767 sample was not scanned.
- Classes A–E and case D (L242, L255) are owner decisions confirmed in L258.
- The log fix has no in-repo test: ABI 1 cannot emit a negative level; an out-of-tree probe was run before and
  after (B116).
- B114–B116 are backlog.
- Not run: Windows, the corpus parity runs, Rust 1.75. Reported: C, comma-locale C, C++ and Rust conformance 1,276
  rows, 0 failures; `cargo test` 30; ctest 14/14; route matrix 1,043 pairs, 0 mismatched; the 45 corpus pattern-image
  pages unchanged on every route; full suite 2,673 passed / 2 failed / 30 skipped (the 2 are the known
  environment-dependent launcher-cache tests in `test_unit_performance_report.py`).
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings, each with a severity
(P1 blocking, P2 should fix, P3 minor), `file:line` evidence, the classification, and a concrete fix. Say what you
ran. The review is written to `docs/plans/review/step5c-part3-fixup3-external-review-codex.md` from your stdout.
