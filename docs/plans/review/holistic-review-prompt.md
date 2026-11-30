# Holistic external review: docling-parse → docling-pdf (read-only)

You are an independent reviewer. **Read only**: do not modify, create or delete any file, do not build, do not
install, do not commit. Work from the repository root `<repo>`. Your answer
(on stdout) becomes `docs/plans/review/holistic-review-codex.md`.

## What the effort is

This repository is a fork of docling-parse (baseline commit `2c1d106` = docling-parse v7.28.0, 2026-11-25), being
turned into **docling-pdf**: a standalone native PDF library with a C ABI, a header-only C++ SDK, a nanobind Python
binding and (from step 4a) Rust. The point of the effort is: **drop docling-core as a dependency, because it forces
pydantic types; generalize the Python-only high-level API into one uniform API across languages; avoid expensive
memory copies and serialization in the data objects** (user directives U1, U2, U4, U9 in the ledger).

## Current state (2026-11-30)

- `main` at `a68b8c3` or later, tree clean, nothing pushed; CI has **never run** (Q16), so every "CI" exit was
  approximated locally (macOS arm64, arm64 Linux containers, a Windows ARM64 VM over SSH; plan §13.5, L26).
- Steps 0, 1a–1b, 2a–2e, 3a–3c are **approved**. Step **4a** (parser slice and Rust start) is in progress:
  scoping done (`review/step4a-scoping.md`, decisions L60), sub-step **4a.1 done** (`91f5cc4..1c9d7fe`: typed engine
  run contract `start_run`/`next`/`cancel_run`/`end_run` replacing `has_tasks`/`get_task`, every legacy caller
  ported; `review/step4a1-implementation-report.md`). 4a.2 (C ABI + C++ SDK), 4a.3 (Python), 4a.4 (Rust) are
  **on hold until this review** is in.
- Not yet done: 4b page content and queries, 4c render/`RenderContext`/images, 4d `DocumentInfo`, 4e/4f `PdfEditor`,
  5a docling-pdf-owned groundtruth, 5b removal of the old Python path (pybind11, docling-core, pydantic), 5c release.
- Size so far: `git diff --shortstat 2c1d106..HEAD` → 933 files, +25,417 / −10,389, 251 commits (much of it plans,
  reports and test fixtures; check how much is product code).

## Resources

- `docs/plans/LEDGER.md`: user directives U1–U9, decisions L1–L60 (newest first; superseded ones marked), the step
  log (what each step changed and how it was verified), the Post-v1 backlog B1–B22, open questions.
- `docs/plans/standalone-multilanguage-bindings.md`: the master plan, rev 3 (approved, L13). §3–§7 API and object
  model, §8 page finalization, §9 binding boundary, §10 page numbering, §11 Docling, §12 legacy removal, §13
  platform/build/packaging and the local verification routes, §14 step sequence, §15 verification gates, §16 open
  items. Rev 2 (`…rev2-2026-11-20.md`, §1–§2) defines the D-N*/D-K*/D-R* IDs it cites. **Do not treat the plan as
  correct; judge it as well as the code.**
- `docs/api/spec.md` (the public surface across C, C++, Python), `include/docling_pdf.h`, `include/docling_pdf.hpp`,
  `src/capi/`, `docling_pdf/_native.pyi`, `docling_pdf/` (Python package), `src/` (core), `src/engine/` (threaded
  engines), `app/` (pybind11 module, `run_scaling`), `tests/`, `.github/workflows/`, `CMakeLists.txt`, `README.md`.
- Step reports and earlier reviews: `docs/plans/review/step<N>-*.md` (scoping, implementation, external review,
  validation, fix-up).
- The baseline for comparison: `git show 2c1d106:<path>`, `git diff 2c1d106..HEAD -- <path>`, `git log 2c1d106..HEAD`.
- Regression groundtruth: `tests/groundtruth_io.py`, `tests/update_groundtruth.py`, `tests/README.md`; benchmarks in
  `docs/performance_benchmarks/`, `scripts/benchmarking/`.

## Questions

Answer each with evidence (file:line, commit, ledger ID) and a concrete recommendation (keep / cut / defer / revert).

1. **API shape.** Is the target API (`Parser`/`Run`/`Page`/`PdfEditor`; C ABI → C++ SDK → Python and Rust) well
   designed, easy to reach and idiomatic, for new users and for docling-parse users? Does the port change usage
   patterns without need, compared with v7.28.0 (`DoclingThreadedPdfParser`, `PdfEditor`, `PdfReader`/`PdfWriter`)?
2. **Lost features.** What has been removed since `2c1d106`, or will be under the plan (for example the `render`,
   `parse`, `analyse`, `parse_fonts` CLI apps, `visualize.py`, the page-selection tool)? Was each removal justified?
   What should come back, for example as a frontend over the new API?
3. **Core parse and render code.** Which commits touched parsing, rendering, decoders, the QPDF or Blend2D
   integration, or threading, and which later steps will (4b–4f)? For each: is it needed for the product shape (API,
   bindings, data access, memory efficiency), or is it a fix unrelated to the port? Look especially at the
   thread-safety work (2b, 2c, L29–L32, the font-table mutex), locale (2d), the qpdf 11 and outline fixes (2e, L41),
   the Blend2D items, and 4a.1's engine iteration rewrite.
4. **Dead code.** What dead code is left now, and what will be left once 5c is done if the plan is followed?
5. **Test and CI cost.** Why were so many expensive tests and checks run at every step (sanitizers, TSan, load
   loops, containers, the Windows VM), and why was CI scrutinized so hard when docling-parse's GitHub Actions setup
   worked? What drives it: nanobind, the C ABI, Windows (the MSVC switch, delvewheel), the RHEL system-library build?
   If Windows is the main cost, propose moving Windows work to after the effort. Which tests can be dropped or
   downsized?
6. **Over-engineering and drift.** What was added beyond the actual scope, in the code and in the plan? Which
   internals were refactored without need? What in the plan does the docling-pdf product not need?
7. **Groundtruth.** Why does the plan (5a) treat docling-parse's existing regression and benchmark groundtruth as
   incompatible? Could it be kept, or read without docling-core, instead of a new format plus a conversion?
8. **Hardening.** Not features, usage: what is missing for docling-pdf to be a hardened, easy-to-use asset in the
   same league as PyMuPDF or pypdfium2?
9. **What the plan gets wrong.** Where is the plan (and the ledger's decisions) wrong, overclaimed, or hedging
   too cautiously against risks that are unlikely or fictional? Check its claims against the code and the
   evidence: stated problems that do not exist in docling-parse, guarantees it promises but cannot or need not
   give, safeguards, gates and proofs whose cost exceeds the risk they cover.
10. **Questions not asked.** Which other important questions about this effort should the user have asked here
    and did not? Name each, and answer it.

## Output

One Markdown document: a section per question (findings with evidence, verdict, recommendation), then a short list
ordered by priority: **what to cut, defer or revert, and what to change in the plan before 4a.2 starts.** Say plainly
where you could not verify something. Be concise; beyond question 10, no tangents.
