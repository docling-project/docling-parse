# Step 5c part 3 fix-up check (read-only)

You are an independent reviewer of the **fix-up of step 5c part 3** of docling-pdf. The repository is the current
working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 being turned into a native PDF library with a C ABI, a header-only
C++ SDK, a nanobind Python binding and a Rust binding. Step 5c part 3 (cleanup, idiom check, freeze list) was
reviewed in `docs/plans/review/step5c-part3-external-review-codex.md` (REQUEST CHANGES, three findings) and
validated in `docs/plans/review/step5c-part3-external-review-validation.md` (all three reproduced, each with a
prototyped fix and a test). The fix-up decisions are ledger **L255** (`docs/plans/LEDGER.md`; grep `^| L255 `):
F1 and F3 fixed; F2 fixed so images inside tiling patterns decode no coarser than the page's render scale; the two
false spec §7 sentences the validation found corrected; the owner's **Q104** (the form-nesting cap goes from 32 to
8) and **Q105** (class E accepted: after the F2 fix, a finer render after a coarser eager render inside a pattern
differs slightly from 7.28.0).

The fix-up is `git log --oneline b2cf657..4693447`:
- `5e9577d` fix(render): **F1** (`src/capi/docling_pdf.cpp` `is_eager`: the eager image is reused only for the same
  canvas size, the same decode scale and the same options) and **F2** (`src/render/blend2d_renderer.h`:
  `decode_scale()`; a tile renderer's floor is its parent's decode scale, so nested tiles carry the page's scale);
  fixtures `tests/conformance/fractional.pdf`, `pattern_image.pdf` (`make_fixtures.py`); `slice.tsv` rows;
  `tests/test_unit_pattern_image_render.py` (SHA-256 of 7.28.0's RGBA pixels); spec §7, §10; class E in spec §7 and
  `docs/plans/review/step5c-part3-lazy-render.md` §8;
- `5992699` fix(python): **F3** (`src/python/native.cpp`: `ErrorCategory` gets the open-enum `_missing_` of Q94,
  `make_error` converts through `output_enum`); test `test_a_newer_status_code_keeps_its_error`; spec §1.6;
- `07e2d24` fix(engine): **Q104** (`src/parse/pdf_decoders/stream.h` `form_level::max_depth` 8; `FORM_CAP = 8`; the
  three deep fixtures regenerated at 8 and 9 levels; `tests/test_unit_form_recursion.py`; spec §1.3);
- `4693447` docs: the section "Fix-up after the external review" in
  `docs/plans/review/step5c-part3-implementation-report.md` (what changed, what ran, Windows, backlog candidates).

## What to check

1. Each fix does what L255 and the validation say, fully. F1: does any other reuse or cache path (crops, page
   images, decoded images, `render_after_eager` through every binding) still key on output size alone? F2: do
   nested patterns, patterns in forms, Type 3 glyphs and soft masks all inherit the floor; can the floor make a
   render decode *finer* than 7.28.0 anywhere other than class E? F3: is any other output enum on the Python side
   still closed against Q94/Q98? Q104: is 8 enforced on every path that recurses into forms (page content,
   annotation appearances, soft masks, the editor), and does a page past it fail as `over_limit` everywhere?
2. The new tests would fail without their fixes; nothing was weakened, skipped or adjusted (L139); the regenerated
   fixtures changed only in depth, and every other fixture is byte-identical.
3. The four languages agree (U1); the spec, the stub and the report match what was built.
4. Nothing outside the fix-up changed, no other output changed, and nothing new was introduced.
5. Privacy (L201): no tracked file or commit message in the range contains local machine paths, machine, VM or host
   names, private repository names or personal data. Generic scratch folders such as `/tmp/step5c3/` are allowed
   (L215); `windows-vm` is the allowed placeholder.

## Known caveats (do not report these unless you disagree with the reasoning)

- **Class E is accepted by the owner (Q105).** On the fix-up's own fixture `pattern_image.pdf` it reaches 47,283 of
  160,000 pixels, mean 1.24, at most 9 of 255 per channel (the validation's fixtures gave at most 4).
- The memory probe (`tests/cpp/run_memory_on_lines.py`, `test_memory_on_lines.cpp`) still accepts a generated form
  depth up to 32; above 8 the page now fails as `over_limit`. A backlog candidate, not part of the fix.
- No fixture nests Type 3 glyphs and tiling cells inside 8 form levels; the cap's safety there rests on the frame
  estimate in `docs/plans/review/step5c-part3-q104-windows-stack.md` §5–§6. A backlog candidate.
- The validation's status-99 probe library is not in the tests (it needs a test-only API).
- The F2 reference hashes were made with docling-parse 7.28.0 outside the repo: the regression's render references
  live in an external dataset, so a new reference could not be committed there.
- Windows ran through `utmctl` as the system account (user-account behaviour not covered); Python and Rust were not
  run on Windows. B51's pixel row is a known Windows failure.
- Reported: full suite 2,647 passed / 2 failed / 30 skipped (the 2 are the known environment-dependent launcher-cache
  tests in `test_unit_performance_report.py`); ctest 14/14; C, comma-locale C, C++ and Rust conformance 1,256 rows,
  0 failures; `cargo test` 30 on 1.100.1 and 1.75; the regression and sample parity summaries identical to the
  gate's; the route matrix 1,043 pairs, 0 mismatched.
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings, each with a severity
(P1 blocking, P2 should fix, P3 minor), `file:line` evidence, the classification, and a concrete fix. Say what you
ran. The review is written to `docs/plans/review/step5c-part3-fixup-external-review-codex.md` from your stdout.
