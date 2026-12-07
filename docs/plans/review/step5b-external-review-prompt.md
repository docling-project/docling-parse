# Step 5b external review (read-only)

You are an independent reviewer of step **5b** of the docling-pdf refactoring. The repository is the current
working directory, on branch `main`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse that is being turned into a standalone native PDF library. It has a C ABI,
a header-only C++ SDK, a nanobind Python binding and Rust. Step 5b **removes the old Python path**:
- the pybind11 module `pdf_parsers`, `docling_pdf/pdf_parser.py` (`DoclingThreadedPdfParser`, `DecodeConfig`, and
  the docling-core page building), and `src/pybind/`;
- docling-core as a dependency, and pydantic at runtime.

Every test, script and helper that used the old path was ported to the native API or deleted with the user's
approval.

The user's rules:
- **Fidelity (ledger L139, verbatim):** "The docling-pdf output must match that of docling-parse to the letter and
  the pixel, or explain very well why it differs. [...] None of the reference data must be _skipped or adjusted_
  to match changed docling-pdf behaviour or output." Only the user accepts a difference (L143).
- **L70 (verbatim):** "The main principle is not to change things that don't need changing."
- **L42:** port, not bug hunt.

## Resources

- `docs/plans/LEDGER.md` is the source of truth. Read:
  - **L157–L182**: the 5b decisions, sub-step results, and the user's answers on every native difference;
  - L60 A5, L62, L63 (2), L70, L139–L143, B57–B59.
- `docs/plans/standalone-multilanguage-bindings.md`: §12.3 (the "5b" items), §12.4, and §14 "5b" (the exit,
  amended inline per L141/L166 so that pydantic is test-only).
- Reports in `docs/plans/review/`:
  - `step5b-scoping.md`;
  - `step5b1-implementation-report.md`;
  - `step5b2-implementation-report.md` (§4 and §10: differences D1–D7);
  - `step5b-partA-implementation-report.md` (§4: differences A-D1–A-D7);
  - `step5b-partB-implementation-report.md`.
- Commits: run `git log --oneline 663fbf7..HEAD`. Implementation commits have the prefixes `feat(5b.1)`,
  `test(5b.2)`, `test(5b.3)`, `test(5b.4)`, `feat(5b.5)`, and `refactor/build/ci/docs/perf/test(5b.6)`. `docs:`
  commits are the ledger and the reports. The deleted legacy code is visible with `git show fcfcec1~1:<path>`.

## What to check

1. **Faithful ports (L139, L143).** Pick a meaningful sample of ported tests across groups G3–G7 and the scripts.
   For each, does the native test assert the same values on the same data as the legacy test it replaces?
   - Is any assertion weakened, removed, loosened, skipped or re-referenced beyond the differences the user
     accepted (L173, L177, L179)?
   - Are the before/after pass-count changes in the reports fully explained?
2. **Deletions (L60, L70, L168, L170).** Is only what the plan, the scoping or a ledger entry approves deleted?
   - `release_native_memory_every_n_pages`, `maybe_release_native_memory` and `native_memory.h` must be
     untouched.
   - `do_thread_safe` must be gone.
   - Is anything still needed now missing, or anything dead left behind that 5b made dead?
3. **Exit (plan §14 "5b" as amended).**
   - The repository-wide gate: no `docling_core`, `pybind11`, `pdf_parsers`, `pdf_parser` or
     `DoclingThreadedPdfParser` use in `docling_pdf/ tests/ scripts/ src/ app/` or the build files; `pydantic`
     only in tests.
   - Packaging: `pyproject.toml`, `uv.lock`, `setup.py`, `local_build.py`, CMake, `MANIFEST.in` and the CI
     workflows are consistent with the deletion. CI cannot run (nothing is pushed), so read the workflows for
     references to deleted files or steps.
   - A wheel does not need docling-core or pydantic.
4. **The 5b.1 native additions.** Check the structure tree in `DocumentInfo` and the private
   `dpdf_private_page_render_export`, both in C, C++, Python and Rust. Are they correct, and do they keep the
   private entry out of the public spec and header?
5. **Correctness bugs** in new or changed code (helpers in `tests/pdf_builder.py` and
   `tests/rendering_regression.py`, the ported scripts, the warm-up), including edge cases.
6. **Docs.** Do the README, `docs/`, `tests/README.md` and the benchmark docs still describe deleted code? Are the
   historical benchmark numbers clearly marked?
7. **Over-engineering** (minimal scope). Flag code that is not needed.

## Known caveats (do not report these as findings unless you disagree with the reasoning)

- The 5a dataset is not published, and the `tests/constants.py` pin is unchanged. Tests read the local git-ignored
  `.references/docling-pdf-dataset/`. Publication is release prep (L175).
- CI has never run. MSVC and RHEL are not verified in 5b (L62 (3)).
- Differences the user accepted: D1–D7 (L173), A-D1, A-D2, A-D4, A-D6 and A-D7 (L177, L179). A-D3 and A-D5 are
  backlog item B58, after v1.
- Already decided for the coming fix-up (L182): remove `local_build.py`'s unused `-DPYTHON_EXECUTABLE` with its
  refresh-script check, and fix the stale comments of Part B report §8 P4.
- Left on purpose:
  - `docling_editor::annotations()` (B59);
  - three unused test helpers (L177);
  - `jsonschema` in the dev group (L182).
- The full suite counts (2,377 passed / 2 failed / 13 skipped) come from Part B. Both failures are
  environment-dependent launcher-cache tests in `test_unit_performance_report.py` that also fail on the baseline.
  The full suite takes about 35 minutes; do not rerun it. Run targeted files only if you need evidence.
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical issues are fixed in this step.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings. Each finding needs:
- a severity: P1 blocking, P2 should fix, or P3 minor;
- `file:line` evidence;
- the classification: introduced, pre-existing or upstream;
- a concrete fix.

Say what you ran. The review is written to `docs/plans/review/step5b-external-review-codex.md` from your stdout.
