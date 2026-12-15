# External review: the README and documentation round

You review, read-only, the rewrite of docling-pdf's README and its new documentation site. Repository: the current
directory, branch `docling-pdf`. Do not modify any file. Write your review to stdout.

## Context

docling-pdf is the standalone successor of docling-parse: a native PDF library (parse text, words, lines, shapes and
images with coordinates; render pages to images; edit PDFs) with a C ABI (`include/docling_pdf.h`), a header-only
C++ SDK (`include/docling_pdf.hpp`), a nanobind Python binding (`docling_pdf/`, stubs `docling_pdf/_native.pyi`), a
Rust binding (`rust/`) and an experimental command-line tool. The full API is `docs/api/spec.md`. The first release
will be `0.1.0` (ledger L290, L312).

The owner's requirements are in `docs/plans/readme-requirements.md`, with the decisions in `docs/plans/LEDGER.md`
rows L313, L314 and L317. Read these first: they are the yardstick.

## What to review

These commits only, not the other commits between them:

- `fc41080`: the requirements file and the ledger rows;
- `c3fdd69`: `mkdocs.yml`, the `docs` dependency group in `pyproject.toml`, `uv.lock`, `.github/workflows/docs.yml`;
- `c573905`: the new pages under `docs/` (`index.md`, `getting_started/`, `concepts/`, `usage/`, `migration/`,
  `reference/`, `development/`, `stability.md`, `comparison.md`, `licenses.md`, `faq.md`) and the two writers'
  reports under `docs/plans/review/docs-round-*-report.md`;
- `28d1a6e`: `README.md`, and the workaround markings in `docs/getting_started/installation.md` and
  `docs/usage/rust.md`.

## What to check

1. **Requirements.** Does the README follow `readme-requirements.md`: its order, its "must not say" list (no legacy
   talk outside the one successor sentence, no workaround hints, no untrue badges or claims), its length, and full
   URLs for the PyPI page? Does the docs set have every part the requirements list?
2. **Correctness against the code.** Check each code example and each API statement in the README and the new pages
   against the headers, the Python stubs and sources, the Rust crate and the spec: names, signatures, parameter
   names, defaults, return types, enum members, CLI commands and options (`src/cli/` or wherever the CLI is
   defined), exit codes, and the build and install commands (`CMakeLists.txt`, `pyproject.toml`, the workflows).
   Report anything that would not compile, run, or behave as described. You may run read-only commands; you may not
   build into the repository.
3. **The migration guide** (`docs/migration/docling-parse.md`): are the old docling-parse 7.x names it cites real
   (check against `git show 2c1d106:<path>`, the fork baseline v7.28.0), and do the new names it maps them to exist?
4. **Not-final markers and workarounds.** Every passage about the CLI, packaging and distribution, or versioning
   should carry an invisible `<!-- not-final: <topic> | ... -->` marker. Every workaround in the docs should be in a
   visible warning box. Report the passages that lack them.
5. **The docs tooling.** Is `mkdocs.yml` valid for Zensical, does the nav point at existing files, is `docs/plans/`
   kept out of the site, and does `.github/workflows/docs.yml` build the site without the native build? Is the
   `uv.lock` change limited to the new group's packages?
6. **Licenses** (`docs/licenses.md`): does each bundled library's stated license match what `cmake/extlib_*.cmake`
   fetches?
7. **Privacy.** No local machine paths, host or VM names, private repository names, personal data or credentials in
   any of these files or commit messages.
8. **Plain language.** The owner wants short sentences and no tool acronyms in prose. Flag only clear cases.

## Known and accepted (do not report)

- `pip install docling-pdf` does not work until 0.1.0 is on PyPI; it is marked `not-final: packaging`.
- The comparison table is an empty stub, and the speed and quality claims do not yet link to evidence (L313 (12)).
- Repository links point at `docling-project/docling-parse` (the name after the upstream merge is open, L305).
- The reference pages for C, C++, Rust and the CLI are stubs.
- Three docs build warnings in existing pages (`editing.md`, `performance_benchmarks.md`, `quality_benchmarks.md`)
  link to files outside `docs/`.
- The open questions Q155–Q158 and the backlog rows B131–B134.

## Output

For each finding: a severity (BLOCKER, MAJOR, MINOR), the file and line, what is wrong, the evidence (the code or
command that shows it), and a suggested fix. Mark each as introduced by these commits or pre-existing. End with a
verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES.
