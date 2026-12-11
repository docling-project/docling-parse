# Step 5c part 3 (cleanup, idiom check, freeze list): external review (read-only)

You are an independent reviewer of **step 5c part 3** of the docling-pdf refactoring. The repository is the
current working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 that is being turned into a standalone native PDF library: a C ABI
(`include/docling_pdf.h`), a header-only C++ SDK (`include/docling_pdf.hpp`), a nanobind Python binding
(`src/python/native.cpp`, `docling_pdf/`) and a Rust binding (`rust/`). Step 5c completes the API before the ABI 1
freeze, in three parts, each with its own external review (ledger L208). Parts 1 and 2 are approved. **This review
covers part 3**, in one review (L254: 3,691 added lines outside `docs/plans`, under the 3,722 split line of L245):
- **cleanup** (L189, L231): `run_scaling` on the public C++ SDK with two public timing steps (`page_total`,
  `make_page_decoder`) and a `glyph_bbox_cache_capacity` render option (Q79); the old render engine, the load-time
  engine selection, uncalled editor methods, `page_storage::get` and B26 deleted; the private render export marked
  an unsupported diagnostic (D6); rendering mode and text direction in the regression references (Q82); the
  `shape_lines` fixture;
- **one render rule** (L236, L242, Q93): a render draws the same pixels on every route (lazy, eager at a scale,
  eager on a canvas; scale and canvas forms); images decode for the scale the page is drawn at;
- **the idiom check's fixes** (L244, `review/step5c-part3-idioms.md`): the eight editor value sets as numbered C
  constants and typed enums in every binding (Q84; IC4: a value outside its set is `invalid_argument`); IPY1 (`Rect`
  inputs), IPY2 (positional obvious arguments, 20 calls), IPY4, IRS1, IC1 (the overlay flags word; Q96 UNDER bit),
  ICPP1 (Q95: `PageResult::page()` and `error()` return a copy), IC8, IC2, IC7, IC10; Q90, Q91 (`run_scaling`);
- **the freeze** (L187, L244, L252, L253): `struct_size` first in the three editor input structs (Q85); output value
  sets may grow, with unknown values kept in every binding (Q94); input value sets may grow (Q97; Rust input enums
  `#[non_exhaustive]`); the growth rules Q98, Q99, Q100, Q103 in the spec; the JSON key tables (Q86); the ABI 1
  freeze list `docs/plans/review/step5c-part3-freeze-list.md` with its classes (core / shim / provisional, Q88,
  Q102) and the provisional marks in header, spec and binding docs (Q101).

The owner's rules:
- **Fidelity (L139, verbatim):** "The docling-pdf output must match that of docling-parse to the letter and the
  pixel, or explain very well why it differs. [...] None of the reference data must be _skipped or adjusted_ to
  match changed docling-pdf behaviour or output." Only the owner accepts a difference (L143).
- **Route independence (L236):** the same request gives the same result whatever the route; a route-dependent
  output is a bug, never "by design".
- **L70 (verbatim):** "The main principle is not to change things that don't need changing."
- **L42:** port, not bug hunt. **L188:** no new limits beyond the decided ones. **U1:** one aligned API in all four
  languages.

## Resources

- `docs/plans/LEDGER.md` is the source of truth (large: grep for the rows, e.g. `^| L2[345][0-9] `). Read **L231–
  L254** (the owner's answers and the host's record of each agent), and L187, L189, L208.
- `docs/plans/standalone-multilanguage-bindings.md`, section "Amendments after step 5b", part "Post-audit
  sequence": "Exit of every part" and "Part 3".
- Reports in `docs/plans/review/`: `step5c-part3-implementation-report.md` (**"Part 3 summary" first**, then each
  agent's section and the "Gate (agent 11)" at the end); `step5c-part3-scoping.md`; `step5c-part3-idioms.md`;
  `step5c-part3-lazy-render.md` §1–§7; `step5c-part3-q82-references.md`; `step5c-part3-freeze-list.md`.
- Range: `git diff 11c323d 9c46f5b -- . ':!docs/plans'` (25 code and doc commits, from `329d594` to `96dc33c`;
  `git log --oneline 11c323d..9c46f5b`). `docs(plans)` commits are the ledger, the host prompt and the reports.

## What to check

1. **Correctness of each change** against the ledger and the scoping:
   - the render rule: every route gives the same pixels for the same request; the eager-image reuse matches by
     scale and form, not only by canvas size; the decode size follows the drawn scale in both forms;
   - the value sets: every C number maps to the engine's name and back; a value outside its set is refused before
     any change (`is_modified` stays 0); the C++, Python and Rust enums carry the same numbers as the header; the
     pypdf compat layer still takes pypdf's names;
   - `struct_size`: a smaller size is refused, a larger one is read only up to the known members, `add_images`
     steps through its array by the caller's size; no struct changed layout;
   - the overlay flags: an unknown bit is refused; 0 is every binding's default;
   - unknown output values: no binding throws or panics on a number it does not know;
   - ICPP1: no dangling reference remains in the C++ SDK's run and page types;
   - the deletions: each deleted function has no caller left and its tests were ported, not dropped (L60, L168).
2. **The four languages agree** (U1): names, defaults, errors and behaviour in C, C++, Python and Rust; the Python
   stub and the Rust sys bindings match the header; the spec (`docs/api/spec.md`) describes what was built.
3. **The freeze list:** it lists every public declaration of the header once, in the class the ledger gives
   (Q88, Q102); the provisional marks in header, spec, C++, Python and Rust are the same set; the growth rules in
   spec §1.3, §1.6 and §8.6 match L252 and L253; say if something that should be frozen is not, or the reverse.
4. **Tests prove the claims:** each new test would fail if its change were removed; no test was weakened or
   skipped, and no expected data adjusted (L139), except the 26 Python rows that hold a value no typed enum can
   hold (L247 (1), run in C and C++ only) and the IC4 category change (L244).
5. **Output parity:** the only output changes are the ones the owner accepted (L231's Q82 references, L242's
   classes A–D against 7.28.0, the IC4 error category, Q91's message). Look for any change in page output the
   gate's parity run could miss.
6. **Thread safety and memory safety** of the changed native code: the render cache and eager images across
   routes, the copies of ICPP1, the `struct_size` reads, the glyph-cache reserve of IC8.
7. **Scope:** nothing outside part 3 changed; no new limits; nothing deleted without its reason.
8. **The README** (L209): nothing in it is wrong after part 3.
9. **Privacy (L201):** no tracked file or commit message in the range contains local machine paths (home
   folders, `/private/…`, `/var/folders/…`), machine, VM or host names, private network addresses, private
   repository names or personal data. A generic scratch folder such as `/tmp/step5c3/` is allowed (L215).

## Known caveats (do not report these as findings unless you disagree with the reasoning)

- **Windows stack overflow, open as Q104:** on Windows the C and C++ runners crash with a stack overflow on the 8
  rows with chains of about 32 nested form XObjects (`tests/conformance/form_deep.pdf`, `form_appearance_deep.pdf`,
  `form_smask_deep.pdf`), the depth cap of 5c part 1 (`459e6d0`, L213), which fits macOS's stack but not Windows'
  1 MB default. It is being investigated for an owner decision and will be fixed in part 3. Say if you see
  something the investigation should cover.
- The gate's Windows pass ran through the VM tool as the system account: user-account behaviour is not covered;
  Windows Python tests have not run since step 2e.2.
- Python conformance: 1,250 passed, 26 skipped (the rows of L247 (1)). The two failing pytest tests are the known
  environment-dependent launcher-cache tests in `test_unit_performance_report.py`.
- Rendering against 7.28.0 differs in the owner-accepted classes A–D of L242; the counts are in the gate section.
- Bindgen was checked by the gate with a container (byte-equal).
- The commits before `14b2b8b` carry a Claude attribution trailer; the later ones had it removed on the owner's
  instruction (L249). Not a finding.
- Backlog candidates are in each agent's section and the "Part 3 summary". Say if you think one is introduced and
  must be fixed in part 3 rather than later.
- CI has never run; the in-tree `build/` folder is incomplete and read by no test. Mac plus the Windows VM only.
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings. Each finding needs:
- a severity: P1 blocking, P2 should fix, or P3 minor;
- `file:line` evidence;
- the classification: introduced, pre-existing or upstream;
- a concrete fix.

Say what you ran. The review is written to `docs/plans/review/step5c-part3-external-review-codex.md` from your
stdout.
