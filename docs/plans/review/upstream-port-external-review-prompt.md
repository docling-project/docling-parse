# External review: the upstream port (docling-pdf)

You are an independent reviewer. Work **read-only** in the repository root. Do not modify, create or delete any file;
your stdout becomes the review file `docs/plans/review/upstream-port-external-review-codex.md`.

## Context

docling-pdf is a port of docling-parse v7.28.0 (forked at tag `v7.28.0`, commit `2c1d106`) to a native PDF library
with a C ABI (`include/docling_pdf.h`, `src/capi/`), a header-only C++ SDK (`include/docling_pdf.hpp`), a nanobind
Python binding (`docling_pdf/`, `src/python/`) and Rust bindings (`rust/`). Upstream docling-parse merged 15 commits
after the fork (git remote `upstream`, `2c1d106..a7fab1c`). This step ports them once (ledger L191, L268).

Read first:
- `docs/plans/LEDGER.md` rows L268–L276 (grep `^| L2(6[89]|7[0-6]) `). They hold the owner's decisions: Q119
  (`rendering_mode` 0 where no `Tr` is set), Q120 (visibility as an integer column with an enum per language), Q121
  (the `detect_occluded_text` option, default on), Q122 (no new editor function), Q123 (which chores are ported),
  Q124 (the reference dataset rebuilt once from Hugging Face revision `1873f15f`), Q126 (the dataset converter orders
  reversed widget and link boxes), Q127–Q130.
- `docs/plans/review/upstream-port-scoping.md` (the plan), `docs/plans/review/upstream-port-implementation-report.md`
  (agents 1–3 and the gate) and `docs/plans/review/upstream-port-chores-report.md`.
- The owner's fidelity rule L139 (grep `^| L139 `): output matches docling-parse to the letter and the pixel, or the
  difference is explained; reference data is never skipped or adjusted, only changed in shape. For this step (L276):
  a change against 7.28.0 that equals upstream main exactly is accepted; any difference from upstream main is a
  finding.
- The API rules: one aligned API in all four languages (U1 in the ledger's directives); `docs/api/spec.md`.

Commits to review (`git log --oneline d0e5805..HEAD`), **except** `19a712c` (a separate CLI scoping, not part of
this step) and the `docs(plans)` ledger commits (read them only as context):
- `9b72645`, `6fe7a9f`, `8e2a0d1`: chores (filelock, pypdf 6.21.4, the quality-refresh script, bo20 results).
- `e66440f`, `f8d38d1`, `45b8667`: the reference pin and page selection; #505, #512; #494, #502, #499, #507, #510.
- `5c01865`, `485b2eb`, `ed12c46`: the converter's box ordering; #493's image decoding and render fixes.
- `f2fcd3e`, `f06c69e`, `fe13378`: #501 core and public API; #503, #516.
- `fb77d31`: the gate (report only; no fix was needed). Its section of the implementation report has the counts.

Compare each port with the upstream commit it names (`git show <upstream sha>`); upstream's `docling_parse` code maps
onto `src/parse/` and the files the scoping's §2.1 lists.

## What to check

1. **Faithfulness:** each upstream fix is ported completely and correctly; nothing of an upstream commit's code that
   should be in docling-pdf is missing; docling-pdf's own adaptations (locale-safe numeric reads, no
   `to_shared_ptr`/`qpdf_compat.h`, the re-decoder `redecode_` beside `matte_color`) do not change behaviour.
2. **Route independence (L236):** #493's decoding changes give the same pixels through the first decode and the
   re-decoder (`bitmap_instruction::redecoded_for`), eager and lazy, at a scale and to a canvas.
3. **The new API (#501):** the `visibility` column and `detect_occluded_text` option are complete and consistent in
   C, C++, Python and Rust, documented in the spec, covered by conformance rows; ABI hygiene (exports, struct layout,
   enum values, error handling, null and range checks) as in the existing API.
4. **Correctness and safety** of the new C++ code (occlusion tracker, visibility classification, CCITT Group 3,
   soft-mask and `/Matte` handling, Type 7 shadings, clip outlines, inherited `/Rotate`/`/CropBox`/`/Resources`):
   memory safety, unbounded work or memory on ordinary or hostile input, integer overflow, thread safety.
5. **Tests:** the ported tests test the fix (they would fail without it); the regression on the new references is
   meaningful; the dataset build (`scripts/tools/build_docling_pdf_dataset.py`) still converts every reference and
   only changes shape.
6. **Privacy:** no tracked file or commit message in the range holds local machine paths, host or VM names, private
   repository names, personal data other than the owner's git identity, or credentials.

Do not report style nits. Classify each finding as introduced (by this step) / pre-existing / upstream, with
`file:line` and a concrete failure scenario. End with a verdict: APPROVE, APPROVE WITH CHANGES or REQUEST CHANGES.
