# Step 2a external review — rename docling-parse → docling-pdf

## 1. Verdict

**APPROVE WITH CHANGES** — the rename itself is complete, consistent and verified; the two findings below are a pre-existing (but now precisely attributed) mypy regression that blocks the step's own "CI green" exit, and one undisclosed old-name identifier.

## 2. Findings

**Finding 1 — should-fix — the 3 mypy errors were introduced by step 1b.1, commit `43e2469`; they block M2a's "CI green" exit.**

- Evidence: I reproduced them at HEAD: `mypy docling_pdf tests scripts` → exactly 3 errors, `tests/test_regression_parse.py:643` (×2, `set(page_numbers)`) and `:659` (`for page_no in page_numbers`). Root cause is `page_numbers = None` at `tests/test_regression_parse.py:627`. `git blame` pins lines 625–633 to **`43e2469`** ("test(1b.1): run the groundtruth writer on the threaded parser"). At `43e2469~1` the variable was unconditionally a list (`if requested is None: page_numbers = list(range(...)) else: page_numbers = sorted(...)`), so the errors cannot be older than 1b.1. They went unnoticed because 1b.1 never ran mypy (`docs/plans/review/step1b1-implementation-report.md:194`: "mypy and `pre-commit run --all-files` were not run").
- So: the implementer's "they predate 2a" is correct at step granularity, but they are **not** older than 1b — they are a 1b.1 regression inherited by 2a, not upstream history.
- Why it matters now: §14 2a's exit (M2a) requires "CI green", and `checks.yml` runs `uv run pre-commit run --all-files`, whose mypy hook (`.pre-commit-config.yaml:19-24`) runs `mypy docling_pdf tests scripts`. CI cannot be green until this is fixed, and no later step owns it (5a rewrites the groundtruth machinery far too late to carry a red CI).
- Concrete fix (2a fix-up round): add `assert page_numbers is not None` as the first statement of the `else:` at `tests/test_regression_parse.py:642`. That narrows the join after the if/else to `list[int]` and clears all three errors (both `set()` calls at 643 and the iteration at 659); optionally add the symmetric `assert page_numbers is None` in the `if` branch. Re-run `mypy docling_pdf tests scripts` and `pre-commit run --all-files`.

**Finding 2 — minor — `ThreadedDoclingParsePageBackend` keeps the old name in CamelCase, outside the grep gate and outside the report's classification.**

- Evidence: `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:901` (class definition) and `:1272` (instantiation). The step's gate `git grep -iE 'docling[_-]parse'` cannot match CamelCase, and the report's §6 table does not mention it.
- Assessment: defensible to keep — the class mirrors Docling's own `DoclingParsePageBackend`, and the file header pins the inspected Docling revision with a link to `docling/backend/docling_parse_backend.py` (same class as the already-accepted Docling-URL hit). But it is a live code identifier, and the decision should be recorded, not accidental.
- Fix: either rename both sites (I found no other references) or add a row to the report's §6 classification ("upstream-mirrored identifier, Docling's backend class name") so the next grep audit knows CamelCase was considered.

## 3. What I checked and found correct

**Completeness (§2 / §14 2a):**
- Distribution `docling-pdf`, import `docling_pdf` (`pyproject.toml:2`, `uv.lock:781`), `project(docling_pdf)` with all four `DOCLING_PDF_BUILD_*` options, `DOCLING_PDF_STATE_LIFETIME_TESTING` define (producer in `CMakeLists.txt:227`, consumers `stream.h:95,517`, `page_pattern.h:88,97,219`), install destination `docling_pdf` (`CMakeLists.txt:287`), `CMAKE_PDF_DATA_DIR` (`CMakeLists.txt:46`).
- Version 0.1.0 consistently in `pyproject.toml:3`, `CMakeLists.txt:4`, `uv.lock`. `VERSION_INFO` (the only consumer of the CMake version, D2) is indeed referenced nowhere in `src/`, `app/` or `tests/`.
- One setuptools declaration: `setup.py` keeps only the build hook; `pyproject.toml` carries `[tool.setuptools.packages.find] include = ["docling_pdf*"]` + package-data. I verified in the installed setuptools source that `where` entries are joined literally (not globbed), so the dropped `where = [".", "docling_parse*"]` really did name a non-existent directory — D3's justification is accurate, and the drop is behavior-preserving.
- `MANIFEST.in` renamed (`docling_pdf` globs); 498 resource files in place; the report's "sdist holds 549 `docling_pdf/` entries" is exactly 512 tracked files + 37 directories (tar members) — consistent.
- `uv.lock`: `requires-python = ">=3.11"`, root `docling-pdf 0.1.0`; I diffed the package/version sets baseline vs HEAD: removed `docling-parse`, `exceptiongroup`, `pytz`, `tomli`; added `docling-pdf`; every other change is a shrunk version set (the 3.10-fork variant dropped, retained version already locked) — exactly as the report claims. `uv lock --check` passes.
- CI: all 7 workflows kept (L20); `ci.yml`'s three guards now `head.repo.full_name != github.repository` — semantics-preserving (the old duplicated `A && A` ≡ `A`, and same-repo PRs skip exactly as before, now under any host repo name per L20); `checks.yml`/`regression.yml` check `docling_pdf/pdf_parsers*.so`; publish URL `https://pypi.org/p/docling-pdf` (`wheels.yml:384`); project URLs point to `github.com/docling-project/docling-pdf`. No `3.10` anywhere under `.github/`; no path filters, hash-based cache keys and generic artifact names carry no old names. Note: `cd.yml`, `release.yml`, `dco-advisor.yml` contain no package-name references at all, so the report's "renamed inside all seven workflows" is loosely worded — three needed nothing; the L20 requirement is met either way.
- Python 3.10 gone from classifiers, `requires-python`, both matrices, and no stale "3.10" prose in README/CONTRIBUTING/docs.
- `PdfReader`/`PdfWriter` defined only under `docling_pdf.compat.pypdf` (`_reader.py`/`_writer.py`/`_compat.py` moved with `git mv`); top-level lazy exports removed from `__init__.py`; native `pdf_reader.h`/`pdf_writer.h` correctly left for 5b per §7.3.
- README: title, badges, install command, env-var table, compat-path prose, "Use the CLI" block deleted (L19), one attribution sentence (D11). The LF AI & Data sentence and v6→v7 section are known user items.
- No `docling_parse` alias: runtime-verified `find_spec("docling_parse") is None`, `hasattr(docling_pdf, "PdfReader") is False`; no shim file anywhere.

**Nothing broken:**
- Resource lookup renamed on all four paths: `src/resources.h:14` (`package_name`), `src/pybind/docling_resources.h:40` (`PyImport_ImportModule("docling_pdf")`, correctly left in place for 2b per §12.3), `src/parse/pdf_resources/page_font.h:367`, `CMAKE_PDF_DATA_DIR` (with `ROOT_PATH` = source root).
- String-based paths a plain import rename misses were caught: the subprocess import script in `tests/test_unit_pdf_editor.py:2478-2485` (the import-weight test) now imports from `docling_pdf.compat.pypdf`; `edit_bindings.h` native docstrings updated; benchmark scripts' `importlib.metadata` distribution name and backend label now `docling-pdf` everywhere (D8's non-recoverability claim verified against `recover_performance_benchmarks.py:55-77`).
- `local_build.py` is name-free (delegates to CMake whose install destination was renamed). `.pre-commit-config.yaml` targets renamed. `.gitignore` name-free, unchanged.
- Live verification in the existing venv (no writes): `import docling_pdf`, compat imports, native `pdf_parsers.cpython-315-darwin.so` load, lazy `PdfEditor`; `ruff format --check` (149 files) and `ruff check` both pass; `update_performance_docs.py --check` passes ("53 files OK") — the checks.yml step that the retained benchmark labels could have broken; all 7 workflows parse as YAML; mypy over 143 source files resolves every import with only the 3 known errors (strong evidence no import path broke).
- The wheels.yml:27 actionlint finding is pre-existing (the sdist job's `matrix.python-version` with no matrix) and untouched by the diff.

**Grep gate (§14 2a exit):** I recounted all 125 hits at HEAD: 72 recorded benchmark measurements (`docs/performance_benchmarks/{bo20,bo767}` index.md/provenance.json — renaming would misattribute measured software and break `update_performance_docs.py --check`), 46 upstream issue/PR references (13 in `src/`, `app/run_scaling.cpp:8`, `tests/cpp/test_blend2d_patches.cpp:3`, 31 in `tests/test_*.py` — all `#NNN`-form references), 5 HF dataset-name hits, 1 Docling-URL hit, 1 fork-attribution hit. All within the allowed classes; `git grep 'DOCLING_PARSE'` (scoped) is empty; no `docling_parse`/`docling-parse` file paths in `git ls-files`.

**Deviations:** D1 verified (no asset-override env var existed at `b35fd54`; adding one is 2b per §13.2/§12.3). D2, D3, D4 verified above. D5 justified (the plan text lists classifiers/matrices only; py310 target is a valid lower target and raising it adds behaviour-changing findings). D6 justified (§7.3 itself keeps the pypdf-shaped page classes in `_pdf_document.py` until 4f; baseline grep confirms nothing ever imported `PdfPage`/`PdfPages`/`PdfEditablePage` from the old public modules; `PdfBox`/`PdfImage`/`STANDARD_FONTS` remain public in `docling_pdf.pdf_editor` — runtime-verified; docling-pdf 0.1.0 carries no compatibility promise per §2/D-K1). D7–D11 verified reasonable.

**Scope:** no nanobind, no `dpdf_*` C ABI, no `DOCLING_PDF_RESOURCES` anywhere; the 6 implementation commits touch nothing under `docs/plans/`, `.plans/`, `CHANGELOG.md`; the non-rename file list is entirely rename-related; the 146 MB of quality-benchmark PNGs (145 files under `docs/quality_benchmarks/rendering-examples`) are untouched; commit 1 is a perfectly balanced +212/−212 mechanical rename (510 renames + 2 compat inits = 512 current files). Commit trailer order follows L15 (not reported per instructions).

## 4. What I could not check

- The full pytest suite and ctest at each commit (read-only mandate, no builds) — I relied on the report's numbers, which are internally consistent (1298 collected = 1281+2+15) and corroborated by the import/mypy/ruff checks I could run.
- The clean-venv wheel-install proof (§5) — building is not permitted; I corroborated it structurally (declarations, MANIFEST, resource layout) and via editable-install runtime checks in the repo venv.
- Actual CI execution (nothing pushed) and any platform other than macOS arm64 / CPython 3.15.
- actionlint itself (not installed here) — I YAML-parsed all seven workflows and verified the single reported finding by inspection instead.
- The commit-2 vs commit-3 wheel file-list comparison (§4) — took the report's evidence; the declaration equivalence is verified statically.

One operational note: an untracked `docs/plans/review/step2a-external-review-codex.md` appeared in the working tree during my review (the parallel Codex review, presumably). I did not touch it; nothing I ran wrote inside the repository.
