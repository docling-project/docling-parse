# External review prompt — Step 0b (plan rev 3)

Paste everything below the line into an independent coding agent that runs with
`<repo>` as its working directory.

---

You are an independent reviewer of a refactoring plan. Find what is wrong, unsupported, inconsistent,
over-engineered, or missing. You have no access to the conversation that produced it, so judge only what is
written down, and check facts against the code.

## Context

`docling-pdf` (this repo) is a fresh fork of `docling-parse` at `2c1d106` (v7.28.0). It is to become a
standalone, language-neutral native PDF library with efficient Python bindings and C++, Rust and other bindings
soon. Step 0 reviewed the old plan (rev 2). Its findings were externally reviewed and that review was
validated. The user then took decisions L1–L10. **Rev 3 is the rewrite of the plan that applies all of this.**
Your verdict gates the implementation, which starts with rev 3 step 1a.

## Resources

- `docs/plans/LEDGER.md`: the source of truth for the user's directives U1–U9 (U8 amended by L10), the
  decisions L1–L10 (L2 is superseded by L6), the Step 0 synthesis, the accepted review changes R1–R7 and M1,
  and the rejected over-engineered items.
- `docs/plans/standalone-multilanguage-bindings.md`: **rev 3, under review.** Appendix A maps every material
  change from rev 2 to its source.
- `docs/plans/standalone-multilanguage-bindings.rev2-2026-11-20.md`: rev 2, the previous plan.
- `docs/plans/review/step0-A` … `step0-F`: the Step 0 investigation reports.
- `docs/plans/review/step0-external-review.md` and `step0-external-review-validation.md`: the previous review
  and the classification of its findings. That classification is authoritative for what rev 3 had to apply
  (LEGITIMATE / LEGITIMATE-MINOR) and what it had to leave out (OVERENGINEERED / NOISE).
- The code at HEAD: `src/`, `docling_parse/`, `app/`, `tests/`, `CMakeLists.txt`, `setup.py`, `.github/`.
- docling-core: `<dev>/docling-core`.
- Docling: https://github.com/docling-project/docling at `4c0a96de`. Clone it into a temp directory if needed,
  and do not run its code.

## What to check

1. **Fidelity to decisions.** Does rev 3 implement every directive U1–U9 and every decision L3–L10, R1–R7 and
   M1 exactly, and nothing that contradicts them? Does it leave out the items the validation rejected? Check
   Appendix A for completeness and accuracy.
2. **Factual accuracy.** Spot-check the facts rev 3 states about the code against HEAD: file paths, symbols,
   line numbers, and the 0-based page-reference inventory in §10. Line numbers were copied from the reports
   without being re-read.
3. **The drafter's own judgment calls.** These were not covered by the ledger, so judge each one explicitly:
   - names beyond PyPI `docling-pdf`, import `docling_pdf` and C prefix `dpdf_`: CMake targets, library file
     names, `_native`, `compat.pypdf`, `DOCLING_PDF_RESOURCES`, and version `0.1.0`;
   - `DocumentInfo` exposed through typed accessors instead of a `document.fbs` schema;
   - deleting `visualize.py`, `USE_SYSTEM_DEPS`, `export_dclx.py` and `.plans/planned/`;
   - Rust starting in step 4a;
   - the performance gates: at least 85% of native throughput, and at most 50% of today's replay RSS;
   - splitting the six M1 units into sub-steps 1a–5c.
4. **Sequence soundness.** Is each step one reviewable commit series with a testable exit criterion? Does every
   step's prerequisite land in an earlier step? Can the tests stay green throughout, given the user's rule of
   serial commits on `main` with no parallel branches (U7)? Look closely at 1b (removing the facade while
   porting the groundtruth writer and keeping `has_tasks`/`get_task`), at 2a (the rename), and at 3b–3c (the C
   ABI, C++ SDK and nanobind slice).
5. **Architecture risks.** These come from the layering (core → C ABI → header-only C++ SDK → nanobind binding
   the SDK classes; Rust on the C ABI) and from the content model (native owned storage plus C ABI descriptors,
   with ref-counted handles):
   - zero-copy and lifetime holes;
   - per-call overhead on hot paths;
   - error and exception mapping;
   - any place where the uniform 1-based API (U1, U8) could drift between languages.
6. **Over-engineering.** Flag anything in rev 3 that a minimal plan would not need, and anything missing that
   would block step 1a.
7. **Open questions in §16.** Do any of them block early steps? Recommend an answer where you can.

## Output

Write your review to `docs/plans/review/step0b-rev3-external-review.md` and modify nothing else. Structure:

1. **Verdict:** APPROVE, APPROVE WITH CHANGES, or REJECT.
2. **Findings**, most severe first. Each gives the rev 3 section, what is wrong, the evidence (file:line,
   commit or URL), and the fix you recommend.
3. **A judgment on each drafter judgment call** in item 3.
4. **Recommended answers** to the open questions that block early steps.
