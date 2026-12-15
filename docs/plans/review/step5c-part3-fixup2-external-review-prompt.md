# Step 5c part 3 second fix-up check (read-only)

You are an independent reviewer of the **second fix-up of step 5c part 3** of docling-pdf. The repository is the
current working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 being turned into a native PDF library with a C ABI, a header-only
C++ SDK, a nanobind Python binding and a Rust binding. Part 3's first fix-up (`b2cf657..4693447`, ledger L255) got
a read-only check, `docs/plans/review/step5c-part3-fixup-external-review-codex.md` (REQUEST CHANGES, two findings),
validated in `docs/plans/review/step5c-part3-fixup-external-review-validation.md` (both LEGITIMATE). The decision
is ledger **L257** (`docs/plans/LEDGER.md`; grep `^| L257 `): fix both now.

The second fix-up is `git log --oneline 841a3cf..b7d9487`:
- `9aa2de1` fix(render): **P1**, every tile at any depth takes the page's decode floor (`src/render/blend2d_renderer.h`),
  so an image in a nested pattern decodes for the page's scale as in 7.28.0; fixture
  `tests/conformance/pattern_nested.pdf` (`make_fixtures.py`), four `slice.tsv` route rows,
  `tests/test_unit_pattern_image_render.py` parametrized over the two fixtures against the SHA-256 of 7.28.0's pixels;
- `4faf6c8` fix(python): **P2**, `LogLevel` open as Q94's output enums and the log callback converts through
  `output_enum` (`src/python/native.cpp`); test `test_a_newer_output_value_keeps_its_number`;
- `b7d9487` docs: the section "Second fix-up after the fix-up check (L257)" in
  `docs/plans/review/step5c-part3-implementation-report.md`; the corrected tile rule in that report's F2 bullet and in
  `docs/plans/review/step5c-part3-lazy-render.md` §8.

## What to check

1. Each fix does what L257 and the validation say, fully. P1: does the page's floor reach every tile on every path
   (nested patterns, patterns in forms and annotation appearances, Type 3 glyphs, soft masks, crops, the eager and
   lazy routes), and can any render now decode *coarser* or *finer* than 7.28.0's same call, other than the owner's
   accepted classes (class A, class E)? P2: does every Python path that delivers a log level (the callback, the
   drain, the dropped-records record, any getter) keep an unknown level; is any other output enum still closed?
2. The new tests would fail without their fixes; nothing was weakened, skipped or adjusted (L139); every other
   fixture is byte-identical.
3. The four languages agree (U1); the spec, the stub and the reports match what was built.
4. Nothing outside the fix-up changed, no other output changed, and nothing new was introduced.
5. Privacy (L201): no tracked file or commit message in the range contains local machine paths, machine, VM or host
   names, private repository names or personal data. Generic scratch folders such as `/tmp/step5c3/` are allowed
   (L215).

## Known caveats (do not report these unless you disagree with the reasoning)

- After the P1 fix, eager 2 → 1 on `pattern_nested.pdf` differs from 7.28.0 by 11,801 pixels (at most 9 of 255): a
  coarser render after a finer eager render, class A, accepted by the owner in kind. Class E (Q105) is accepted too.
- Spec §7 was not changed: its sentence already states the page-scale rule.
- The memory probe's form depth 32, the missing fixture with Type 3 glyphs and tiling cells inside 8 form levels, and
  the status-99 / level-99 probe libraries outside the tests are backlog candidates, not part of this fix-up.
- Not run: Windows, the corpus parity runs, Rust 1.75. The validation found the 45 corpus pages with an image in a
  pattern byte-equal before and after P1, and no regression document nests one pattern in another.
- Reported: C, comma-locale C, C++ and Rust conformance 1,260 rows, 0 failures; `cargo test` 30; ctest 14/14; route
  matrix 1,043 pairs, 0 mismatched; full suite 2,653 passed / 2 failed / 30 skipped (the 2 are the known
  environment-dependent launcher-cache tests in `test_unit_performance_report.py`).
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings, each with a severity
(P1 blocking, P2 should fix, P3 minor), `file:line` evidence, the classification, and a concrete fix. Say what you
ran. The review is written to `docs/plans/review/step5c-part3-fixup2-external-review-codex.md` from your stdout.
