# External review prompt — Step 0 (plan scrutiny)

Paste everything below the line into an independent coding agent that runs with
`<repo>` as its working directory.

---

You are an independent reviewer. Another agent (the "host") orchestrated Step 0 of a large refactoring and
recorded its findings and decisions. Your job is to find what is wrong, unsupported or missing. Do not trust
the reports; check them against the code. You have no access to the conversation that produced them, so only
judge what is written down.

## Context

`docling-pdf` (this repo) is a fresh fork of `docling-parse` at `2c1d106` (v7.28.0). The goal is a standalone,
language-neutral native PDF library with efficient Python bindings and C++, Rust and other bindings soon.
The user's directives are U1–U9 in the ledger. Step 0 checked the existing rev-2 plan against those directives
and against the code, and took decisions L1–L8. Step 0 changed no code. Its outputs are all in `docs/plans/`.

## Resources

- `docs/plans/LEDGER.md`: start here. It holds the directives (U1–U9), the decisions (L1–L8 with reasoning),
  the step log, the Step 0 synthesis (items 1–8) and the open questions.
- `docs/plans/standalone-multilanguage-bindings.md`: the plan under review (rev 2, 687 lines). Rev 1 sits
  next to it for history only.
- `docs/plans/review/step0-A-baseline-fidelity.md`: are the plan's factual claims true at HEAD?
- `docs/plans/review/step0-B-directive-alignment.md`: plan vs U1–U5, internal consistency, proposed S1–S17.
- `docs/plans/review/step0-C-docling-consumer-types.md`: how Docling and docling-core consume
  `SegmentedPdfPage`, with measured costs.
- `docs/plans/review/step0-D-nanobind-marshalling.md`: the current pybind11 boundary costs, nanobind
  feasibility and layering.
- `docs/plans/review/step0-E-legacy-inventory.md`: removal candidates (REMOVE-NOW / REMOVE-AFTER / DECIDE).
- `docs/plans/review/step0-F-editor-shims.md`: what dropping `PdfEditor` and `PdfReader`/`PdfWriter` would lose.
- The code at HEAD: `src/`, `docling_parse/`, `app/`, `tests/`, `CMakeLists.txt`, `setup.py`,
  `.github/workflows/`.
- Consumers:
  - docling-core: `<dev>/docling-core`.
  - Docling: https://github.com/docling-project/docling at `4c0a96de` (used by C) and `48b9b8ce` (used by A
    and the plan). Shallow-clone it into a temp directory if needed, and do not run its code.
- nanobind: https://github.com/wjakob/nanobind (docs and changelog; D cites 3.1.0).

## What to check

1. **Factual fidelity.** Verify the load-bearing claims with evidence. At least:
   - The plan's claim C18 is stale: no Docling code uses `PdfDocument`/`DoclingPdfParser` since Docling #4244.
   - Docling calls the private `_require_page_decoder().get_page_shapes()`.
   - Docling mutates cells, validates them inside pydantic models, and uses `isinstance(cell, PdfTextCell)`.
     This is why pure duck-typing is ruled out.
   - C's numbers: about 5 ms/page for the Python conversion, about 80% of it pydantic, and about 1.2 µs/cell
     for an unvalidated adapter. Re-run the cheap micro-benchmarks if you can.
   - D's boundary-copy hotspots, and its nanobind claims: split mode needs MSVC on win_amd64, abi3 needs
     Python 3.12+, and split mode covers free-threading only for 3.15t.
   - E's REMOVE-NOW set really has no live dependants (build, tests, packaging, CI).
   - F's seven "real behaviours" are reachable only through the pypdf shims.
   - A's locale finding: raw `std::stod` and QPDF helper calls are not covered by D-N11.
2. **Soundness of the decisions.** Does each of L3–L8 follow from the evidence and satisfy U1–U9? In
   particular:
   - **L6** (C ABI as the single stable boundary; header-only C++ SDK on top; nanobind binds the SDK classes;
     Rust and others on the C ABI): are there cost or zero-copy problems with U2, sequencing risks, or a
     better layering?
   - **L3** (docling-core compatibility is Docling's job): does anything in docling-pdf still need docling-core,
     for example the regression groundtruth stored as `SegmentedPdfPage` JSON?
   - **L8** (uniform 1-based page numbering): which existing surfaces and data models are 0-based today, and
     is the proposed pypdf exception (Q5) justified?
   - **L5** (keep `PdfReader`, `PdfWriter` and `PdfEditor`; proposal: `PdfEditor` is the uniform editor name
     everywhere): does this conflict with U1?
3. **Unresolved conflicts the host may have glossed over.** For example, the page content's canonical form:
   D wants one columnar FlatBuffer per page, B wants FlatBuffers for persistence only, and rev 2 says
   "`PageData` is not a serialized record". The ledger leaves this open. Say what you would decide and why.
4. **Completeness.** What should Step 0 have investigated but did not? For example: build, packaging and CI
   impact of the rename (U5), a regression and conformance-test strategy across languages, free-threading,
   performance baselines to gate later steps, Windows toolchain (O4), and the sequencing of B's S1–S17 under
   L4, L6 and U7.
5. **Process.** Could someone resume from `LEDGER.md` alone? Are claims traceable to report sections and
   evidence?

## Caveats the host states up front

- The host did not re-verify the sub-reports itself. It relied on cross-agreement between them (A and E agree
  independently on C18 and `get_page_shapes`).
- These claims are not measured: C's option-1 cost (< 0.05 ms/page), nanobind proxy costs, and split mode on
  Windows and Linux.
- C's Docling clone was in a temporary scratch directory and may be gone. Use GitHub at the commits listed
  under Resources.

## Output

Write your review to `docs/plans/review/step0-external-review.md` and modify nothing else. Structure it as:

1. **Verdict:** APPROVE, APPROVE WITH CHANGES, or REJECT.
2. **Findings**, most severe first. Each gives the claim or decision, what is wrong, the evidence (file:line,
   commit or URL), and the fix you recommend.
3. **Answers** to the open questions Q5 and Q6, and to the page-content conflict in item 3 above.
4. **Missing investigations.**
