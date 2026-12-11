# External review: the last upstream port (docling-pdf)

You review, **read-only**, a small step of docling-pdf: a standalone native PDF library refactored from docling-parse
(C ABI, header-only C++ SDK, nanobind Python binding, Rust binding, a CLI). Do not modify, create or delete any file.
Work only inside the repository root (the current directory). Write your review to stdout.

## The step

Port the three upstream docling-parse commits merged after the previous port (upstream `a7fab1c`) onto the branch
`docling-pdf`:

- `06c9034` #518: join right-to-left runs of mixed Persian and Latin digits (`cells.h`).
- `60a43e4` #519: drop shapes entirely outside the page bounds (`page_dimension.h`, `page_shapes.h`, `page_shape.h`).
- `03e97a3` #521: open RC4 and AES-128 PDFs with a non-ASCII password. Upstream fixed it in its Python layer;
  docling-pdf has handled passwords natively since an earlier step (`src/capi/pdf_password.h` `input_passwords()`), so
  only the tests are ported.
- `d22e071` (upstream's 7.29.1 version bump) is not ported on purpose: docling-pdf has its own version.

Commit range to review: `15e69fd..bf38b34` (five commits: `8f3ceef` pin and reference rebuild, `3e57a22` #518,
`493f7c2` #519, `e36b2e8` #521 tests, `bf38b34` report). The upstream commits are reachable as the SHAs above.

## Resources

- `docs/plans/LEDGER.md`: rows L292, L294, L301–L306, L276 (Q130), L139, L143, L42.
- `docs/plans/review/last-upstream-port-scoping.md` (the plan) and
  `docs/plans/review/last-upstream-port-implementation-report.md` (what was done, the gate).
- `docs/plans/review/upstream-port-implementation-report.md`: the previous port's method for the reference rebuild.

## Rules that bind the step

- Fidelity (L139, L143, L276 Q130): an output change against 7.28.0 that equals upstream main's new references exactly is
  accepted; any other output difference is a finding.
- Port, not bug hunt (L42): mark each finding **introduced** (by this range), **pre-existing**, or **upstream**. Only
  introduced, exit-blocking or critical issues need fixing now.
- The identifier `near` must not come back in `cells.h` (L294: it breaks MSVC); `close_enough` replaces it.
- #518 and #519 are tested only together, against the latest pin `f6556eca` (L301), not separately.

## What to check

1. Each ported code change equals upstream's change in effect, given docling-pdf's surrounding code (renames, removed
   legacy). Look for hunks lost, misplaced or doubled, and for upstream code that relies on things docling-pdf no
   longer has.
2. #521: is docling-pdf really free of the bug for every opener (parser load, page count, editor, edit sources, the
   CLI, all four languages)? Do the ported tests exercise the native path and would they catch a regression?
3. The pin and the rebuild: the pin moved in every place it lives; the rebuilt references match the new upstream
   dataset; no reference changed beyond what #518 and #519 explain.
4. The adapted tests (`tests/test_unit_rtl_line_runs.py`, `tests/test_unit_off_page_shapes.py`,
   `tests/test_unit_load_failure_reason.py`) test the same things as upstream's.
5. Anything the change breaks elsewhere: other consumers of the shapes filter or the line runs (render, geometry,
   editor, C ABI, SDK, Rust, CLI).
6. Privacy: no local machine paths, host names or personal data in the range's files or messages.

## Known caveats

- Windows was not built in this step (L293); MSVC is unproven for the range.
- `cargo test` was not run: no Rust, header or binding file changed.
- The gate ran on macOS only.

## Output

A list of findings, each with severity (BLOCKER / MAJOR / MINOR), `file:line`, introduced / pre-existing / upstream,
evidence, and a suggested fix; then a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Say "no findings" if
there are none. The review is saved as `docs/plans/review/last-upstream-port-external-review-codex.md`.
