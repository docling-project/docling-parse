# Step 2a (rename to docling-pdf): implementation report

- Scope: plan rev 3 §2, §7.3, §14 "2a" (exit M2a, not M2b), Appendix A T1/T28; ledger U5, L10 (Q5), L19, L20.
- Base: `b35fd54` on `main`. Result: `5158fd8..03bcb54` (6 commits), then this report as the last commit. Nothing pushed; no branch, worktree or config edit.
- Verdict: **done.** Distribution `docling-pdf` 0.1.0, import package `docling_pdf`, `project(docling_pdf)`, every `DOCLING_PARSE_*` name is `DOCLING_PDF_*`, one setuptools package declaration, Python floor 3.11, `uv.lock` regenerated, CI renamed inside all seven workflows (none deleted), `PdfReader`/`PdfWriter` in `docling_pdf.compat.pypdf`, README "Use the CLI" block deleted. No `docling_parse` alias. The pybind11 extension is unchanged and lives at `docling_pdf/pdf_parsers*.so`.
- Every commit was checked with ctest and the full suite: results identical to the baseline at each commit (§3). The installed wheel works from a fresh venv outside the tree and finds its assets (§5).
- One brief item had nothing to rename: there is **no asset override environment variable** today (D1). Not added; see §8.

## 1. Environment

| Item | Value |
|---|---|
| Host | macOS 27.0, arm64, Apple clang |
| Python | 3.15.0 (uv `.venv`), from `uv.lock` |
| Dependencies | bundled (`USE_SYSTEM_DEPS=OFF`) |
| Regression corpus | HF `docling-project/regression-dataset-for-docling-parse`, already downloaded (unchanged) |

## 2. Commands

1. **Clean build:** `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package <dist>` (`docling-parse` up to commit 2, `docling-pdf` from commit 3; at the baseline the package dir was `docling_parse/`). 5:33-5:48 wall (9:50 for commit 3, which ran alongside a reference wheel build).
2. **Native targets and ctest** in `/tmp/step2a/build-cpp`, rebuilt from scratch with every build: `uv run --no-sync cmake -S . -B /tmp/step2a/build-cpp -DCMAKE_BUILD_TYPE=Release -D<P>_BUILD_THREADED_TESTS=ON -D<P>_BUILD_STRUCTURE_TESTS=ON -D<P>_BUILD_MEMORY_PROBE=ON -D<P>_BUILD_BLEND2D_TESTS=ON -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=.venv/bin/python3 -Dpybind11_DIR=$(.venv/bin/python -m pybind11 --cmakedir)` with `<P>` = `DOCLING_PARSE` (baseline, commit 1) or `DOCLING_PDF` (from commit 2), then `cmake --build … --parallel 14`, `ctest --test-dir /tmp/step2a/build-cpp --no-tests=error --output-on-failure`.
3. **Full suite:** `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`; the sorted `SKIPPED`/`FAILED`/`ERROR` lines were diffed against the baseline's. Test IDs: `pytest tests/ -q --collect-only` sorted and diffed against the baseline.
4. **Lint:** `ruff format --check` and `ruff check` on `docling_pdf tests scripts`; `mypy docling_pdf tests scripts`; `uv lock --check`; `scripts/tools/update_performance_docs.py --check`.
5. **Workflows:** `yaml.safe_load` on every `.github/workflows/*.yml`; `uvx --from actionlint-py actionlint -shellcheck= .github/workflows/*.yml` on the final tree and on `git archive b35fd54 .github`.
6. **Packaging:** `uv build` (sdist, then a wheel from the sdist). A reference wheel was built from `git archive` of commit 2 (old declarations) and of commit 3 (single declaration) and their file lists compared.

## 3. Results: baseline vs. each commit

| Check | Baseline `b35fd54` | After each commit |
|---|---|---|
| ctest | 9/9 | 9/9 at commits 1-6 (rebuilt for 1, 2, 3, 5) |
| pytest collected | 1298 IDs | identical ID list at commits 1-6 |
| pytest | **1281 passed, 2 failed, 15 skipped** (562 s) | c1 `5158fd8` 1281/2/15 (563 s); c2 `3554352` 1281/2/15 (571 s); c3 `cbf9e50` 1281/2/15 (563 s); c4 `ee6c66e` 1281/2/15 (562 s); c5 `01c6ccb` 1281/2/15 (561 s); c6 `03bcb54` 1281/2/15 (561 s) |
| `SKIPPED`/`FAILED` lines | 16 | identical at c1-c4; from c5 two `test_unit_pdf_output.py` skip lines are reported one line lower (126→127, 140→141) because an import line was added above them; same tests, same reasons |
| ruff format / check | clean | clean |
| mypy | 3 errors, `tests/test_regression_parse.py:643,659` | the same 3 errors (pre-existing, §8) |
| `uv lock --check` | ok | ok |
| actionlint | 1 finding (`wheels.yml:27`, `matrix.python-version` in the matrix-less sdist job) | the same 1 finding, nothing new |

The 2 failures are the known environment-dependent `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`.

## 4. Commits

| Hash | Subject | Files |
|---|---|---|
| `5158fd8` | refactor(2a): move the package to docling_pdf and rename every docling_parse path and import | 588 (510 renames `docling_parse/` → `docling_pdf/` with `git mv`, 78 modified): imports in `docling_pdf/`, 60 `tests/` files, `scripts/`, docs; `CMakeLists.txt` (`project(docling_pdf)`, `CMAKE_PDF_DATA_DIR`, install destination); `src/resources.h` (`package_name`), `src/pybind/docling_resources.h` (`PyImport_ImportModule("docling_pdf")`, renamed in place for 2b), `src/parse/pdf_resources/page_font.h` (default resources path), comments in `edit_error.h`, `load_error.h`, `edit_bindings.h`; `setup.py`, `pyproject.toml`, `MANIFEST.in`, `.pre-commit-config.yaml`; `checks.yml`/`regression.yml` (`docling_pdf/pdf_parsers*.so`), `wheels.yml` (DLL copy destination) |
| `3554352` | refactor(2a): rename the DOCLING_PARSE_* CMake options, define and environment variables to DOCLING_PDF_* | 16: the four `*_BUILD_*` options and `*_STATE_LIFETIME_TESTING` define (`CMakeLists.txt`, `stream.h`, `page_pattern.h`); `*_FALLBACK_FONT`, `*_CJK_FALLBACK_FONT`, `*_ARABIC_FALLBACK_FONT` (`blend2d_font_resolver.h`, including its two error strings); test variables `*_GT_FORMAT`, `*_TEST_DATA_FORCE_DOWNLOAD`; CI, READMEs, scripts, tests; `project(... VERSION 0.1.0)`; the two native strings `run_scaling.cpp:1201`, `document_info.h:20` |
| `cbf9e50` | build(2a): distribution docling-pdf 0.1.0, one setuptools package declaration, Python 3.11 floor, uv.lock | 5: `pyproject.toml` (name, version, 3.10 classifier, `requires-python >=3.11`, Homepage/Repository → `https://github.com/docling-project/docling-pdf`, the `cibuildwheel <3.11` requirement dropped in both lists, the bogus `where` entry dropped), `setup.py` (package declaration removed; keeps `cmdclass`, `distclass`, `zip_safe`), `uv.lock`, `checks.yml`/`wheels.yml` matrices without 3.10 |
| `ee6c66e` | ci(2a): guard on github.repository instead of the old repository name; publish to pypi.org/p/docling-pdf | 2: `ci.yml` (three guards; the duplicated comparison became one `!= github.repository`), `wheels.yml` publish URL |
| `01c6ccb` | refactor(2a): move PdfReader and PdfWriter to docling_pdf.compat.pypdf | 17: `pdf_reader.py` → `compat/pypdf/_reader.py`, `pdf_writer.py` → `compat/pypdf/_writer.py`, `_pdf_compat.py` → `compat/pypdf/_compat.py` (`git mv`); new `compat/__init__.py`, `compat/pypdf/__init__.py`; top-level lazy exports of `PdfReader`/`PdfWriter` removed from `__init__.py`; `edit_bindings.h` class docstrings; 5 test files, 4 docs files, README |
| `03bcb54` | docs(2a): rename docling-parse to docling-pdf in docs, docstrings, messages, scripts and tests; drop the README CLI block | 36: README (title, badges, install, "Docling PDF", CLI block deleted, one attribution sentence), `CONTRIBUTING.md`, `.github/PULL_REQUEST_TEMPLATE.md`, `.github/SECURITY.md`, docs, docstrings and the `LC_NUMERIC` log message, benchmark scripts (backend label and the distribution name in `importlib.metadata` lookups), their tests |

Each commit: `git commit -s -m … --trailer "Co-Authored-By: …"` with the configured identity.

`uv.lock` (commit 3): resolution with the new floor only removes 3.10-only entries (`exceptiongroup`, `tomli`, `pytz`, the 3.10 forks of `cibuildwheel`, `numpy`, `matplotlib`, `contourpy`, `pandas`, …) and replaces `docling-parse 7.28.0` by `docling-pdf 0.1.0`; no package moved to a version that was not already locked.

**Single declaration check.** The wheel built from commit 3 (pyproject declaration only) has exactly the file list of the wheel built from commit 2 (both declarations), with only the dist-info name changed: 516 entries, including `py.typed`, the extension and all 498 resource files. The final wheel differs from commit 3's only by the compat move.

## 5. Clean-venv install proof

```sh
uv build                                   # dist/docling_pdf-0.1.0.tar.gz, dist/docling_pdf-0.1.0-cp315-cp315-macosx_27_0_arm64.whl
cp dist/*.whl /tmp/step2a/proof/
uv venv --python 3.15 /tmp/step2a/cleanvenv
uv pip install --python /tmp/step2a/cleanvenv/bin/python /tmp/step2a/proof/docling_pdf-0.1.0-cp315-cp315-macosx_27_0_arm64.whl
cd /tmp/step2a/proof && /tmp/step2a/cleanvenv/bin/python -I /tmp/step2a/proof.py /tmp/step2a/proof/test.pdf
```

`test.pdf` is a copy of the corpus file `macroman_encoding_bug_demo.pdf` (a non-embedded font, so the text needs the bundled metrics). `proof.py` imports `docling_pdf`, counts the installed resource files, imports `PdfReader`/`PdfWriter` from `docling_pdf.compat.pypdf`, checks `docling_pdf.PdfReader` and `find_spec("docling_parse")`, parses page 1 with `DoclingThreadedPdfParser`, renders page 1 with `PdfEditor.render_page` and opens the file with `PdfReader`. Output:

```
python 3.15.0 cwd /tmp/step2a/proof
docling_pdf from /tmp/step2a/cleanvenv/lib/python3.15/site-packages/docling_pdf
pdf_resources files: 498
compat: docling_pdf.compat.pypdf._reader docling_pdf.compat.pypdf._writer
top-level PdfReader exported: False
docling_parse importable: False
parse page 1 char cells 43 text[:60] 'Temperature: 100°FSpecific Gravity: 60/60°F'
render page 1: Image (612, 792) gray extrema (0, 255) extract_text[:60] 'Temperature: 100°F\nSpecific Gravity: 60/60°F'
PdfReader pages: 1
```

`python -I -c "import docling_parse"` there: `ModuleNotFoundError: No module named 'docling_parse'`.

**Negative control:** with the installed `docling_pdf/pdf_resources` renamed away, the same script fails at the parse with `RuntimeError: no existing pdf_resources_dir: /tmp/step2a/cleanvenv/lib/python3.15/site-packages/docling_pdf/pdf_resources/`. The resource lookup therefore resolves to the installed `docling_pdf` package, and the passing run used those assets. The directory was restored afterwards.

The sdist holds 549 `docling_pdf/` entries (including `compat/`) and no `docling_parse` path.

## 6. Grep exit check

`git grep -nI -iE 'docling[_-]parse' -- . ':!docs/plans' ':!.plans/completed' ':!CHANGELOG.md'` on `03bcb54`: **125 hits, all attribution, provenance or external identifiers.**

| Class | Hits | Where |
|---|---|---|
| Recorded benchmark evidence: measurements of docling-parse 7.25.0/7.26.0 (backend column, version column, `provenance.json` package versions). Renaming them would misattribute the measured software. | 72 | `docs/performance_benchmarks/{bo20,bo767}/*/index.md` (60), `*/provenance.json` (12) |
| Upstream issue and PR references (`docling-parse#357`, `docling-project/docling-parse#394`, `docling-parse #407`, `docling-parse issue #384`, `…/docling-parse/pull/248`). They name issues in the upstream tracker; renaming them would point at the wrong repository. | 46 | comments in `src/` (13), `app/run_scaling.cpp:8`, `tests/cpp/test_blend2d_patches.cpp:3`, docstrings and comments in `tests/test_*.py` (31) |
| External identifier: the HF dataset `docling-project/regression-dataset-for-docling-parse`, which this step cannot rename | 5 | `tests/constants.py:3`, `scripts/tools/update_regression_dataset.py:27,30`, `tests/README.md:512`, `CONTRIBUTING.md:61` |
| External identifier: Docling's `docling/backend/docling_parse_backend.py` (a URL into the Docling repository) | 1 | `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:7` |
| Fork attribution: "docling-pdf is a fork of [docling-parse](…)" | 1 | `README.md:10` |

`git grep -nI 'DOCLING_PARSE'` with the same scoping prints nothing.

## 7. Deviations and judgment calls

- **D1 (no asset override variable).** The brief says the asset override env var becomes `DOCLING_PDF_RESOURCES`. No such variable exists at `b35fd54`: assets are found only through `ROOT_PATH` (build) or the Python package location (`docling_resources.h`). Adding one is new behaviour, which §13.2 and §14 assign to 2b (native asset lookup, D-N14). Not added. The lookup itself was renamed (commit 1).
- **D2 (CMake project version).** `project(docling_pdf VERSION 1.0.0)` became `0.1.0` to match the package. The value only feeds the unused `VERSION_INFO` define.
- **D3 (setuptools).** The pyproject declaration was kept and `setup.py` keeps only the build hook (`cmdclass`, `distclass`, `zip_safe`). The pyproject `where = [".", "docling_pdf*"]` entry, which named a directory that does not exist, was dropped. Wheel contents are unchanged (§4).
- **D4 (cibuildwheel requirement).** The `cibuildwheel>=2.19.2,<3.0.0; python_version < '3.11'` line went with the floor, and its sibling lost its marker (always true now), in both `[build-system]` and the `build` group.
- **D5 (ruff `target-version` stays `py310`).** Raising it to `py311` adds 5 findings (3 × UP017, 2 × UP042 `StrEnum`, not auto-fixable and a behaviour change). The brief lists classifiers, `requires-python` and CI matrices only; a lower target is valid.
- **D6 (compat layout).** `docling_pdf.compat.pypdf` is a package with private `_reader`, `_writer`, `_compat` modules and exports exactly `PdfReader`, `PdfWriter` (§2). The pypdf-shaped page classes (`PdfPage`, `PdfPages`, `PdfEditablePage`, §7.3's `_pdf_document.py:392-703`) stay in `_pdf_document.py`: moving them is a refactor that 4f's rebase covers, and nothing in the import path needs it. The old public modules `docling_pdf.pdf_reader`/`pdf_writer` also re-exported `PdfBox`, `PdfImage`, `PdfPage`, `PdfPages`, `PdfEditablePage`, `STANDARD_FONTS`; `PdfBox`, `PdfImage`, `STANDARD_FONTS` remain public in `docling_pdf.pdf_editor`, while `PdfPage`, `PdfPages`, `PdfEditablePage` no longer have a public import path (no test or doc used one).
- **D7 (no new test for the top-level removal).** Covered by the clean-venv proof (`hasattr(docling_pdf, "PdfReader")` is False); the existing import-weight test now imports from `docling_pdf.compat.pypdf`.
- **D8 (benchmark label).** The benchmark scripts' backend label and package name changed to `docling-pdf` together with their tests. `recover_performance_benchmarks.py` can therefore not recover a run recorded under the old label; it already refuses any run whose extension hash differs, so no recoverable run is lost.
- **D9 (history prose).** Comments such as "docling-pdf used to lose the whole page …" now use the new name for the same code lineage; issue references keep the upstream name (§6).
- **D10 (CI guard).** The upstream guard compared `head.repo.full_name` twice to the same string; it is now a single `!= github.repository`.
- **D11 (attribution sentence).** README gained one sentence naming the fork origin.
- **Process.** The first commit-1 run of my build script aborted on a zsh glob before deleting anything, and was rerun; no result is affected.

## 8. For the host or user

- **D1:** whether to add `DOCLING_PDF_RESOURCES` now or, as planned, with 2b's native asset lookup.
- **README claim:** "Docling (and also docling-pdf) is hosted as a project in the LF AI & Data Foundation" is the upstream sentence with the name replaced; confirm it holds for docling-pdf.
- **README "v6 -> v7 migration" section:** docling-parse version history, left as is (it no longer names the package). Keep, or replace it later with a docling-parse → docling-pdf migration note.
- **Pre-existing, unchanged:** mypy's 3 errors in `tests/test_regression_parse.py:643,659` (from 1b) and actionlint's `wheels.yml:27` finding. CI's `pre-commit run --all-files` runs mypy, so `checks.yml` would fail on the mypy errors with or without this step.
- **External renames this step cannot do:** the PyPI project `docling-pdf` and its trusted publisher, the GitHub repository `docling-project/docling-pdf` (the URLs now point there), and the HF dataset name.

## 9. Not verified

- **CI green:** nothing was pushed. The workflows were YAML-parsed and actionlint-checked only (§3).
- **Platforms:** only macOS arm64 / clang / CPython 3.15. Linux, Windows (MinGW and MSVC), the cibuildwheel matrix, CPython 3.11-3.14 and the system-library build were not run. The clean-venv proof used one wheel (cp315 macOS).
- **Publishing:** the `wheels.yml` publish job and the PyPI environment were not exercised.
- **Benchmark scripts:** linted and covered by their unit tests; no benchmark was run.
- **Suite settings** as in 1a/1b: `DOCLING_PDF_CJK_FALLBACK_FONT` unset, `-n 8` instead of CI's `-n 2`.
- **Logs** under `/tmp/step2a/`, outside the repo: `build-*.log`, `cmake-*.log`, `ctest-*.log`, `pytest-*.log`, `sf-*.txt`, `ids-*.txt`, `mypy-baseline.txt`, `actionlint-{base,now}.txt`, `uvbuild-final.log`, `proof-output.txt`, `proof-negative.txt`, `grep-final.txt`, `wheel-c2/`, `wheel-c3/`.
