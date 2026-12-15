# External review: CLI scoping

You are an independent reviewer. You are read-only: do not modify, create or delete any file, and run no build or
test. Read files in this repository only.

## What to review

`docs/plans/review/cli-scoping.md`: the scoping of a native (C++ or Rust, not Python) command-line tool for
docling-pdf. The owner asked for a CLI whose commands, options and values are **coherent and aligned with the
SDK/API terminology**, not a blend of options from other PDF tools (qpdf, poppler, pypdfium2, PyMuPDF, mutool,
pdfcpu), and **no library functionality added** to match another tool.

The reference for every name and behaviour is `docs/api/spec.md`, checked against `include/docling_pdf.h`,
`include/docling_pdf.hpp`, `docling_pdf/_native.pyi` and `rust/docling-pdf/src/`. Build facts: `CMakeLists.txt`,
`cmake/`, `app/run_scaling.cpp`. The deleted 7.28.0 apps are not in this tree; take the scoping's description of
them as given, except where this tree contradicts it.

## Questions

1. **Correctness against the API.** Does every command, option, value, default and behaviour the scoping states
   match the spec and the headers (names, 1-based pages and 0-based rows, frames, defaults, what a call refuses,
   what a decode option needs, the status codes)? Name each mismatch with the scoping line and the spec or
   header line.
2. **Coherence of the naming rule (§1).** Does the rule hold everywhere in §2–§4, or does a command, option or
   value break it (an invented name where an API name exists, two names for one thing, one name for two things,
   a value spelled differently from the enum)? Is any CLI-only semantics added beyond what §1.9 allows?
3. **Feasibility.** Can each v1 command be written with the C++ SDK as it is, with no library change? Is any
   claim about the build (dependencies, zlib, cxxopts, nlohmann/json, resource lookup, Windows arguments,
   packaging) wrong or unsupported by the tree?
4. **Gaps and risks.** Anything a user of the v1 commands would hit that the scoping misses (data loss on
   output, password exposure, page errors, output ordering, large documents, edge cases of the page-selection
   grammar, `append`'s position-sensitive options), and any decision in §7 whose recommendation is weak.
5. **Scope.** Is anything in v1 unnecessary for the owner's examples (parse, render, extract bitmaps, fuse,
   trim, delete pages), or anything necessary missing?

## Output

Start with a one-line verdict: APPROVE, APPROVE WITH CHANGES, or REWORK. Then numbered findings, most severe
first, each with a severity (BLOCKING, MAJOR, MINOR, NIT), the scoping line (`docs/plans/review/cli-scoping.md:N`),
the evidence (`path:line` in the tree), and a concrete fix. Mark a finding you could not verify as UNVERIFIED.
Do not restate the scoping. Keep it under about 1,500 words.
