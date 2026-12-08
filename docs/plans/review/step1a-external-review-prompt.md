# Step 1a external review prompt

You are an independent reviewer of **step 1a (legacy removal)** in the git repository at
`<repo>`. It is a fork of docling-parse that is being turned into
docling-pdf, a standalone native PDF library. You did not write this change. Judge it on the evidence and trust
neither the implementer's report nor this prompt.

**You are read-only.** Do not modify, create or delete any file, and do not build: the sandbox does not allow
writes. Use `git show`, `git diff`, `git grep`, `git ls-files` and file reads. Print your review to stdout. The
host saves it to `docs/plans/review/step1a-external-review.md`.

## Resources
- `docs/plans/LEDGER.md`: the source of truth for directives (U1–U9) and decisions (L1–L15). Relevant here:
  L4, L10 (Q8: drop the CLI apps `render`, `parse`, `analyse` and `parse_fonts`, keep `run_scaling`), L11/L12/Q13
  (keep `USE_SYSTEM_DEPS`, RHEL 10 only, so the qpdf 10 shim goes), the step 0b row (E1–E3) and the step 1a
  row.
- `docs/plans/standalone-multilanguage-bindings.md` (rev 3, approved): **§12.1** is the exact delete, edit and
  keep list. **§14 "1a"** gives the exit checks, including the exact `git grep` gate. The line numbers in §12.1
  refer to commit `ef21581`. The code is unchanged from there up to `bfa9633`.
- The change under review: **`git diff bfa9633..b0f2a91`**, five commits:
  `8e9fb3d`, `3420349`, `044b0a4`, `033f9c7`, `b0f2a91`. `ce07ee0` only adds the report. Later
  commits are the host's ledger updates.
- The implementer's report: `docs/plans/review/step1a-implementation-report.md`. It holds the build and test
  commands and the baseline vs. final results.

## What to check
1. **Completeness:** every §12.1 delete and edit is done. Nothing in the "Keep" list is touched:
   `get_thread_safe_page_buffer`, `USE_SYSTEM_DEPS` and every system branch in `cmake/extlib_*.cmake`, and
   `run_scaling.exe`.
2. **Scope:** no change outside §12.1 beyond the deviations the report lists. Judge whether each deviation is
   justified.
3. **Correctness of the edits:**
   - `parse` became the INTERFACE target `docling_pdf_core`, and its users link it.
   - The cxxopts include moved into `app/run_scaling.cpp`.
   - Every `to_shared_ptr(expr)` is unwrapped to `expr`, with the same semantics on qpdf ≥ 11 (check
     `qpdf_compat.h` at `ef21581`).
   - The `NAIVE` enumerator is gone and `BLEND2D` is kept.
   - The legacy overloads have no remaining callers.
   - Only the three `get_document_timings` *bindings* are gone. The C++ method stays.
   - CMake, CI (`ci.yml` no longer refers to `rhel-build`), `MANIFEST.in` and the docs are consistent.
4. **Exit checks:** run the §14 `git grep` gate yourself at `HEAD`. Check that the deleted paths are gone from
   `git ls-files`.
5. **Anything broken that tests would not catch:** dangling references in build files, workflows, packaging,
   scripts or docs to removed files or targets; anything the system-library (`USE_SYSTEM_DEPS`) build path now
   lacks.

## Known caveats (do not re-report unless you think they are wrong)
- The 2 failing tests (`test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`)
  also fail at the baseline and depend on the environment.
- Three stale references outside §12.1 are deliberately left for the fix-up round: `tests/README.md:126`,
  `tests/README.md:567`, `src/parse/pdf_resources/page_font/cmap.h:778-779`. If you find more of this kind,
  list them.
- Commit trailer order (`Signed-off-by` after `Co-Authored-By`) is decided (L15). Do not report it.
- Verified only on macOS arm64. Not run: the `USE_SYSTEM_DEPS`/RHEL 10 build, Linux, Windows, CI, mypy.
  Reason about these from the code where you can.
- Minimal scope is a project directive. Don't propose extra work "just in case". Do flag missing correctness or
  safety.

## Output format
1. A verdict: APPROVE, APPROVE WITH CHANGES or REJECT.
2. Numbered findings. Each has a severity (blocking / should-fix / minor), `file:line` evidence, and the
   concrete fix.
3. What you checked and found correct, briefly.
4. What you could not check.
