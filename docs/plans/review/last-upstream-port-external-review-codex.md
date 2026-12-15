1. **MINOR — pre-existing** — `docs/plans/review/last-upstream-port-scoping.md:167`

   The plan incorrectly says `shape_lines`, `connected_shape_bounds`, and `intersects(..., SHAPES)` read the sanitized `page_shapes`. They read independent shape instructions (`src/parse/pdf_decoders/page_storage.h:362`, `:444`, `:528`), so #519 does not change these queries.

   Evidence: a 20-point stroke centered above the crop boundary is removed by the new point-bounds filter, while its overlapping stroke remains detectable through the instruction-based queries. Suggested fix: correct the plan’s impact statement. No implementation change is needed.

No introduced findings in `15e69fd..bf38b34`.

Validation:

- #518’s complete `collect_line_runs()` matches upstream after normalizing `near` to `close_enough`. All #519 code hunks match upstream. The adapted tests preserve upstream’s inputs and assertions.
- The pin has one authoritative location. Verified all **8,569 rebuilt file hashes**, their pinned-source metadata, and all **1,076 converted records**. Exactly **59 files changed**: 12 word/line records, 23 shape records, and 24 text exports. No other reference differences.
- All **11 password test cases passed** without writing fixtures. Additional native probes passed for RC4-40, RC4-128, AES-128, and AES-256 through parser load, standalone page count, editor open, and append sources. File sources and CLI opens passed existing non-ASCII fixtures. Bypassing alternatives reproduces the RC4/AES-128 failures, confirming the regression guards exercise the needed native fallback.
- Traced C, C++, Python, Rust, and CLI entry points to the shared native preparation and retry paths. Rendering retains independent instructions. No unexpected private paths, host names, credentials, or personal data found; ordinary sign-offs follow L186.

Runtime probes used the pre-port in-tree binary for unchanged password code. I did not rebuild or independently rerun the #518/#519 gate, Windows checks, or Rust tests.

**Verdict: APPROVE.** The documentation finding is pre-existing and non-blocking under L42.

Review provided in stdout only; no report file was created, honoring the read-only instruction.