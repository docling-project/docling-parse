# Step 5a external review (read-only)

You are an independent reviewer of step **5a** of the docling-pdf refactoring, in the repository at the current
working directory (branch `main`). **Do not modify, create or delete any file. Do not commit.** Read code, run
read-only commands, and run tests only if they write nothing into the repository tree (pytest caches and the
`.references/` folder must stay as they are; prefer `-p no:cacheprovider`). Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse being turned into a standalone native PDF library. Step 5a removes
docling-core from the regression **reference path**: a docling-pdf-owned JSON reference format ("format 1")
written from the public API, a comparator owned by docling-pdf, a mechanical port of the old comparator, and a
conversion of the existing references, proven equivalent with the old comparator.

The user's overriding rule (ledger L139, verbatim): "The docling-pdf output must match that of docling-parse to the
letter and the pixel, or explain very well why it differs. [...] None of the reference data must be _skipped or
adjusted_ to match changed docling-pdf behaviour or output. It must only change in shape so it doesn't require
docling-core data models to be instantiable and comparable."

## Resources

- `docs/plans/LEDGER.md`: the source of truth. Read **L136–L152** (5a's decisions and step results), L62 (f),
  L63 (2), L38, L40, L42, L60, L70, the open questions Q44/Q45.
- `docs/plans/standalone-multilanguage-bindings.md` §14 "5a" (the plan; its exit is narrowed by L137 to the
  reference path; the repository-wide gate is 5b's).
- Reports: `docs/plans/review/step5a-scoping.md`, `step5a1-implementation-report.md`,
  `step5a2-implementation-report.md`, `step5a3-implementation-report.md`.
- Commits: `git log --oneline a2eb3a0..bd36b6c` (implementation commits are prefixed `test(5a.1)`, `test(5a.2)`,
  `test(5a.3)`; `docs(...)` commits are the ledger and reports). Main code: `tests/groundtruth_page.py`,
  `tests/groundtruth_io.py`, `tests/data_utils.py`, `tests/test_regression_parse.py`,
  `tests/test_regression_threaded_parse.py`, `tests/test_regression_threaded_render.py`,
  `tests/test_unit_groundtruth_page.py`, `tests/test_unit_missing_reference.py`,
  `scripts/tools/build_docling_pdf_dataset.py`, `tests/README.md`. The deleted equivalence harness is
  `git show 7361910:tests/test_regression_groundtruth_equivalence.py`; the deleted old comparator is in
  `git show a253e04~1:tests/test_regression_parse.py`.
- The converted dataset lives in the git-ignored `.references/docling-pdf-dataset/` (with `manifest.json`).

## What to check

1. **Faithful port (L139, L140, L141).** Is the new comparator a line-for-line equivalent of the old one: the same
   counts, the strict `< eps` with eps from the truth's crop box, `normalize_text`, exact equality elsewhere, the
   URI normalised through pydantic as the old model did? Does any path compare less than before, silently skip, or
   loosen a check? Does the converter change any compared value (beyond `null`/absent → `""`, and dropping only
   the L140 placeholders after checking them and the L147 bitmap data)?
2. **Equivalence proof.** Does the 5a.2 harness (deleted, see above) actually prove what the reports claim (three
   verdicts agree; writer equals converter; textline exports byte-identical; perturbations)? Are there gaps a
   failure could slip through?
3. **Exit claims (L137, L62 (f)).** No `docling_core` import in the reference path (assess whether the module-level
   imports left in the three truth-test files, used by their old-parser tests, are consistent with L137);
   regression green on converted truth; a missing reference fails unless `--update-groundtruth` is given, for both
   the parser and the render references.
4. **Deletions (L60).** Was only what the new path replaces deleted? Anything still needed, or anything left
   dead?
5. **The data root and the build script.** Correct, minimal, clear failure when the folder is missing; nothing
   in `tests/data` or the dataset folder written by tests unexpectedly.
6. **Correctness bugs** in the new code (edge cases: empty tables, pages without cells, rotated pages, NaN,
   rounding, file naming).
7. **Over-engineering** (L70/U-rules: minimal scope). Flag code that is not needed.

## Known caveats (do not report these as findings unless you disagree with the reasoning)

- docling-core and pydantic remain runtime dependencies until 5b; old-parser tests keep docling-core until 5b
  (L137); pydantic stays as a test-only dependency (L141).
- The dataset is not published (L142); the old pin and download stay; CI regression jobs stop until then (Q45). CI
  has never run (nothing is pushed).
- `tests/README.md` still calls Q14 open (L62 (6) closed it) and an `--update-groundtruth` run leaves
  `manifest.json` stale: both already noted for the fix-up (L152).
- Per L42, classify each finding as introduced / pre-existing / upstream; only introduced, exit-blocking or
  critical issues are fixed in this step.

## Output

A review with a verdict (APPROVE / APPROVE WITH CHANGES / REQUEST CHANGES) and numbered findings, each with a
severity (P1 blocking, P2 should fix, P3 minor), file:line evidence, the classification introduced / pre-existing /
upstream, and a concrete fix. Say what you ran. It is written to
`docs/plans/review/step5a-external-review-codex.md` from your stdout.
