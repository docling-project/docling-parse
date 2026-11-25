# Step 2a external review prompt

You are an independent reviewer of **step 2a (rename docling-parse → docling-pdf)** in the git repository at
`<repo>`. You did not write this change. Judge it on the evidence and
trust neither the implementer's report nor this prompt.

**You are read-only.** Do not modify, create or delete any file, and do not build, install or run tests: the
sandbox does not allow writes. Use `git show`, `git diff`, `git grep`, `git ls-files` and file reads. Print your
review to stdout.

## Resources
- `docs/plans/LEDGER.md`: the source of truth. Relevant: U5, L10 (Q5), **L19** (README CLI block), **L20**
  (this step's inputs: keep all workflows and only rename inside them, publish to `pypi.org/p/docling-pdf`,
  project URLs `github.com/docling-project/docling-pdf`, CI guards on `github.repository`), the step 2a row.
- `docs/plans/standalone-multilanguage-bindings.md`: **§2** (the name table; version 0.1.0), **§14 "2a"**
  (scope and exit, M2a), §7.3 (the pypdf compat module), §12.3 (what stays until later steps), Appendix A T1,
  T28.
- The change: **`git diff b35fd54..03bcb54`** (6 commits: `5158fd8`, `3554352`, `cbf9e50`, `ee6c66e`,
  `01c6ccb`, `03bcb54`). `67a73f2` adds only the report. Many paths are renames (`git diff -M --stat`).
- The report: `docs/plans/review/step2a-implementation-report.md` (commands, counts, the clean-venv install
  proof, classified grep hits, deviations).

## What to check
1. **Completeness against §2 and §14 2a:**
   - distribution and import names;
   - CMake project and `DOCLING_PDF_*` options;
   - resource lookup and error strings;
   - one setuptools declaration;
   - `MANIFEST.in`;
   - version 0.1.0;
   - `uv.lock`;
   - CI guards, the `pdf_parsers*.so` paths in `checks.yml` and `regression.yml`, the publish URL;
   - Python 3.10 removed from classifiers, `requires-python` and every CI matrix;
   - `PdfReader`/`PdfWriter` only under `docling_pdf.compat.pypdf`;
   - README;
   - no `docling_parse` compatibility alias.
2. **Nothing broken by the rename:**
   - every import, `importlib`/string-based module path, entry point, package-data glob, resource path;
   - CMake install or output directory;
   - workflow path filter, cache key and artifact name;
   - script that still names the old package or directory.
   Look especially for string literals and globs that a plain import rename misses.
3. **Grep:** run `git grep -nI -iE 'docling[_-]parse' -- . ':!docs/plans' ':!.plans/completed' ':!CHANGELOG.md'`
   at `HEAD`. Check the report's classification: only attribution, upstream references, recorded historic
   benchmark results and the dataset name may remain.
4. **Deviations** in the report: is each one justified? In particular:
   - ruff staying on target `py310` while the Python floor is now 3.11;
   - the dropped setuptools `where` entry;
   - `PdfPage`, `PdfPages` and `PdfEditablePage` losing their public import path.
5. **Scope:** nothing from later steps (no nanobind, C ABI or native asset lookup) and no unrelated edits.

## Known caveats (do not re-report unless you think they are wrong)
- 2 environment-dependent test failures (`test_unit_performance_report` cache-path cases) exist at the
  baseline.
- No asset override environment variable exists, so `DOCLING_PDF_RESOURCES` comes with native asset lookup in
  step 2b.
- The README's LF AI & Data hosting sentence and its v6→v7 migration section are with the user.
- 3 mypy errors in `tests/test_regression_parse.py` fail pre-commit. The implementer says they predate 2a.
  **Do check:** were they introduced by step 1b.1 (`85a48f2..af0bdac`, which ported that file) or are they
  older? Name the commit.
- CI was not run (nothing is pushed). Only YAML parsing and actionlint were done. Verified on macOS arm64,
  Python 3.15 only.
- Commit trailer order is decided (L15). Do not report it.
- Minimal scope is a project directive: do not propose extra work "just in case". Do flag missing correctness.

## Output format
1. A verdict: APPROVE, APPROVE WITH CHANGES or REJECT.
2. Numbered findings. Each has a severity (blocking / should-fix / minor), `file:line` evidence, and the
   concrete fix.
3. What you checked and found correct, briefly.
4. What you could not check.
