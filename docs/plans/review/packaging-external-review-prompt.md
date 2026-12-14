# External review: the packaging step of docling-pdf

You are an independent reviewer. Work **read-only** in this repository (the current directory). Do not modify,
create or delete any file, do not run builds that write into the checkout, and do not use the network except
read-only `git` commands on local refs. Your final answer is the review; it is saved by the harness.

## Context

docling-pdf turns the docling-parse fork into a standalone native PDF library: a C ABI (`include/docling_pdf.h`,
`src/capi/`), a header-only C++ SDK, a nanobind Python binding (`src/python/`, `docling_pdf/`), Rust crates
(`rust/`) and a native CLI (`app/`). Version 0.1.0, ABI 0. The **packaging step** makes it installable and
releasable, and makes CI on the upstream draft PR green.

Read first:
- `docs/plans/LEDGER.md`, decision rows **L327–L350** (newest first near the top of the Decisions table; grep
  `^| L3[2-5][0-9] `). They hold the owner's decisions, including what "green" means (L332 Q161), what is not
  tested on purpose (L338: what the system qpdf 11 cannot process; L349: memory and timing measurements moved out
  of CI), and the fidelity rule L139/L143 (output matches docling-parse 7.28.0 to the letter and pixel unless the
  owner accepted a difference).
- `docs/plans/review/packaging-scoping.md` (the plan of the step) and
  `docs/plans/review/packaging-implementation-report.md` (§W1, §W2, §W1b, §W3a, §W3b, §W4: what each part did and
  how it was checked), `docs/plans/review/packaging-local-routes.md` (local runs on RHEL 10, manylinux, Windows).

## What to review

The commit range **`482b7a1..98b516d`** on the branch `docling-pdf` (`git log --oneline 482b7a1..98b516d`,
`git diff 482b7a1 98b516d`). It contains:
- W1: CI fixes (the CLI's number parse for macOS 14, the utf8proc version check), B124–B128 (ctest lock,
  unreadable sub-folders, the page map test, a deterministic trailer `/ID` for unencrypted editor output, the
  password message), a conformance probe pixel moved (owner-approved, L335, L336).
- W2: the install tree (per-minor library names, `GNUInstallDirs`, the CLI's run path, `pdf_resources` in
  `share/docling-pdf` with a new lookup path, a CMake package, pkg-config, licence files, consumer tests).
- W1b: the RHEL 10 system-library build (JSON parse under the C numeric locale, the export check, the hyperlink
  annotation index under qpdf 11, skips under `DOCLING_PDF_TEST_SYSTEM_QPDF=11`).
- W3a: stable-ABI wheels (`cp312-abi3` plus a 3.11 wheel), the wheel test step on every platform, `-o NUL`
  refused on Windows.
- `1b1739a`/`eed26b1`: an upstream README commit recorded as merged with `-s ours` (tree unchanged; L344). Do not
  review `1b1739a`'s content.
- W3b: Ninja byproducts, zlib passed to the bundled qpdf, the offline source release (`cmake/vendor.cmake`,
  `cmake/source_release.cmake`, the `source_release` CI job), GitHub release archives (`wheels.yml`).
- W4: fonts in the manylinux wheel test container, `.gitattributes` for binary test inputs, the CLI's stderr in
  binary mode on Windows, the measuring tests moved to `tests/test_measured_*.py` (owner decisions L348, L349).
- `b59e002`: the tests read the published docling-pdf regression dataset at its pin (L347). Review it as part of
  the range.

Check in particular:
1. **Correctness** of the build and install logic: CMake (`CMakeLists.txt`, `cmake/*.cmake`), the CMake package
   and pkg-config files (relocatable? right targets, include dirs, link flags on Linux/macOS/Windows?), the
   library naming and run paths, the `pdf_resources` lookup order and its failure message.
2. **The offline source release:** does the tarball contain everything a build needs with no network; do the
   SHA-256 pins and the fallback to `git clone` behave correctly; anything private or machine-specific packed in?
3. **CI workflows** (`.github/workflows/*.yml`, `pyproject.toml`'s `[tool.cibuildwheel]`): wrong conditions, a
   job that can pass without testing what it claims, release-only steps that could run on a PR, secrets exposure,
   artifacts that miss files, tests that CI no longer runs by mistake (check that only the intended tests moved
   to `tests/test_measured_*.py`, and that every CI test command still selects the unit tests).
4. **Code changes** in `src/`, `app/`, `include/`: bugs introduced by this range (locale handling, the `/ID`
   digest, the hyperlink index fix, `is_special_output()`, the stable-ABI `is_finalizing()` change, stderr mode).
5. **Tests:** skips or expected value changes that the ledger does not record as owner-approved; tests that
   cannot fail.
6. **Docs** for install and packaging: claims that do not match the build.

Classify each finding as introduced (by this range) / pre-existing / upstream, give a severity (BLOCKER, MAJOR,
MINOR, NIT), the file and line, a concrete failure scenario, and the smallest fix. The project's rule L42 is
"port, not bug hunt": say clearly which findings block the step and which belong in a backlog. Keep proposals
minimal; do not suggest new features or abstractions.

Known and decided, not findings: DCO fails on the PR (the app stops at 250 commits; decided at merge, Q165);
rendering depends on the system's fonts (L336); the regression on x86-64 runs only in CI; a Windows machine
without the Visual C++ runtime and a normal Windows user account are not covered (Q166); B151.

## Output

A Markdown review: a verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ranked by severity,
each with the fields above, then a short list of what you checked and found correct.
