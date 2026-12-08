# Step 2e external review prompt (packaging: RHEL 10 system libraries, Windows MSVC /MD)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L37** (the split), **L38** (the qpdf 11 known difference), **L39** (delvewheel, Q17),
  L34 (CI parts pending Q16), L10 Q12, L11, L12, Q13, L26/L27, and the step log row "2e — packaging".
- `docs/plans/standalone-multilanguage-bindings.md` §13.1, §13.2, §13.4, §13.5, §14 "2e".
- The implementation: 2e.1 `cb2db4c..575809a` plus `2290955..6326be9`, 2e.2 `caf89a5..9b50f87` plus `3e88b63..efc02ab`
  (`git log --oneline a5e47de..efc02ab`, `git diff a5e47de..efc02ab -- . ':!docs/plans'`).
- Reports: `docs/plans/review/step2e1-implementation-report.md`, `docs/plans/review/step2e2-implementation-report.md`.

## Check
1. **Per-library switches** (`CMakeLists.txt`, `cmake/extlib_*.cmake`, `local_build.py`): default bundled; each
   switch independent (mixed settings: e.g. system qpdf with bundled libjpeg, include/link order conflicts,
   duplicate symbols); version floors match §13.4; `USE_SYSTEM_DEPS` only sets defaults; the Blend2D system
   branch is gone; Blend2D/jbig2 always bundled; zlib always from the system (is that right for every platform,
   incl. Windows where zlib-ng is downloaded?).
2. **qpdf 11.8 compatibility fixes**: named destinations in `/D`, empty form appearances, the 12 damaged-file test
   skips (justified, narrowly scoped to qpdf 11?), and `outline_helper.h` (cyclic outline DoS): correct and complete
   at every outline reader, bounded on qpdf 12 too, no behaviour change for acyclic outlines.
3. **L38**: the `DOCLING_PDF_TEST_SYSTEM_QPDF=11` exception is exact (two documents, one known URI) and cannot
   mask other regressions.
4. **CentOS Stream 10 CI job** (`checks.yml`): would it run on GitHub as written (container, CRB/EPEL, package
   names, locked test dependencies, the linked-library and dynamic-symbol checks, memory: the threaded regression
   needs ~14.5 GB; GitHub's standard runners have 16 GB)? Anything that only worked in the local replay?
5. **Windows MSVC `/MD`** (`wheels.yml`, `CMakeLists.txt`, the libjpeg-turbo `/MD` and qpdf `/EHsc` fixes): consistent
   runtime across every static library; nothing MinGW left; the zlib-ng download; `delvewheel repair` correctly
   configured for cibuildwheel (`CIBW_BEFORE_BUILD_WINDOWS` vs `CIBW_BEFORE_ALL_WINDOWS`, where delvewheel must be
   installed for the repair command to find it; the `--add-path` the VM needed for amd64 cross-builds).
6. **The SDDL DACL change** for the Windows temporary file (pywin32 bug workaround): is the resulting ACL as
   restrictive as before (owner-only)? Any security regression?
7. **Windows path fixes and skips** in the benchmark tooling and tests: correct, reasons valid.
8. **Scope**: nothing beyond L37–L39; no regression on macOS/Linux bundled builds.

## Known caveats (do not re-report unless you disagree)
Not verified: native x86_64, CI (nothing pushed, Q16), cibuildwheel on Windows, VS 2026, CPython other than 3.13,
a machine without the VC++ Redistributable, mixed switch settings. Blend modes on win_arm64 are Q17. The bundled
Linux module's exported library symbols are deferred to 5c (L38).

## Output
Verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Findings with severity (blocking / should-fix / minor),
`file:line`, evidence, concrete fix; mark what can wait for a later step. No findings is a valid answer.
The host writes your stdout to `docs/plans/review/step2e-external-review-codex.md`.
