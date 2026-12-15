# Docs round: the framework pages (report)

Date: 2026-12-11. Round L313, L314. Written by the framework subagent; not committed.

## What I made

Created (all in the working tree, none staged):

- `mkdocs.yml`: site `docling-pdf`, `repo_url` `https://github.com/docling-project/docling-parse` (marked
  `not-final: packaging`), theme `variant: modern` with Docling's features (navigation.tabs, navigation.indexes,
  content.code.copy, content.tabs.link, search.suggest, toc.follow, ...), Docling's markdown extensions
  (superfences, tabbed with alternate_style, details, admonition, attr_list, autorefs as an extension), mkdocstrings
  (python handler, static: `paths: ["."]`, `allow_inspection: false`), the full nav of the brief, and
  `exclude_docs: plans/`. Left out from Docling's: logo, custom_dir, redirects, analytics, notebooks, griffe-pydantic,
  emoji.
- `docs/index.md`, `docs/getting_started/installation.md`, `docs/reference/{index,python,c,cpp,rust,cli}.md`,
  `docs/stability.md`, `docs/comparison.md`, `docs/licenses.md`, `docs/faq.md`,
  `docs/development/{index,building,testing,benchmarking,releasing}.md`.
- This report.

Not changed (the coordinator's change of plan): `pyproject.toml`, `uv.lock`, `.github/`. My `docs` group and my
`uv lock` were undone: `pyproject.toml` is back to its state before my hunk, and `uv.lock` was restored from a copy
taken just before `uv lock` (that copy was byte-identical to `HEAD`); `git diff --stat pyproject.toml uv.lock` is
empty. `.github/workflows/docs.yml` was never created. `.gitignore` already has `/site`; not changed.

The Python reference (`docs/reference/python.md`) works statically: `::: docling_pdf.<Name>` for each of the 92
names `docling_pdf` exports (checked against the `TYPE_CHECKING` import list of `docling_pdf/__init__.py`), plus
`docling_pdf.compat.pypdf.PdfReader` and `PdfWriter`. griffe reads `docling_pdf/_native.pyi` and the `.py` sources;
no compiled module is needed (the test build used a `git archive` of `docling_pdf/`, which has no `.so`). `::: docling_pdf`
alone renders nothing, because the names are `TYPE_CHECKING` aliases without `__all__`; hence the explicit list.
When a name is added to `docling_pdf`, the page needs a line.

## To apply later: the `docs` group and the workflow

In `pyproject.toml`, after the `perf` group in `[dependency-groups]`:

```toml
# The documentation site (mkdocs.yml), built with Zensical as Docling's.
docs = [
    "zensical>=0.0.40,<0.1",
    "mkdocstrings[python]>=0.27,<2",
    "pymdown-extensions>=10.0,<13",
]
```

Then `uv lock`. On `HEAD`'s lock this only adds packages (no existing version changed); it resolved zensical
0.0.74, zensical-ui 0.0.41, mkdocstrings 1.0.8, mkdocstrings-python 2.0.11, griffelib 2.4.1, mkdocs-autorefs 1.4.5,
pymdown-extensions 12.3, mkdocs 1.6.1, markdown 3.11.4 (and their small dependencies).

Note: `[tool.uv] default-groups = "all"`, so a plain `uv sync` (and the checks job's `uv sync --frozen --all-extras`,
and the RHEL job's `uv export --all-extras`) would install the docs tools too. Harmless but extra; the owner may
want `default-groups` to list the groups without `docs` (open question 3).

`.github/workflows/docs.yml` (triggers as `ci.yml`: pull requests from forks, and pushes to every branch but `main`
and `gh-pages`; build only, no deploy):

```yaml
name: "Run Docs CI"

on:
  pull_request:
    types: [opened, reopened, synchronize]
  push:
    branches:
      - "**"
      - "!main"
      - "!gh-pages"

concurrency:
  group: ${{ github.workflow }}-${{ github.event_name }}-${{ github.event.pull_request.number || github.ref }}
  cancel-in-progress: true

jobs:
  build-docs:
    if: ${{ github.event_name == 'push' || (github.event.pull_request.head.repo.full_name != github.repository) }}
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v7
      - name: Install uv and set the python version
        uses: astral-sh/setup-uv@v10.3.0
        with:
          python-version: "3.13"
      - name: Install the docs tools only (no native build)
        run: uv sync --frozen --only-group docs
      - name: Build the docs
        run: uv run --no-sync zensical build
```

Checked locally: in a scratch copy with the group added and `uv lock` run, `uv sync --frozen --only-group docs`
installed no `docling-pdf` (no native build) and `uv run --no-sync zensical build` built the site, exit 0. The
workflow file itself was not run on GitHub. Deploy (GitHub Pages) stays for the release step (L314 (1)).

## The docs build

Command (separate environment, never the repo's `.venv`):

```sh
UV_PROJECT_ENVIRONMENT=/tmp/docs-round/venv uv sync --frozen --only-group docs   # with the group above applied at the time
cd <scratch copy of mkdocs.yml, docs/ and docling_pdf/>
/tmp/docs-round/venv/bin/zensical build
```

Result (last run, with the other writer's pages as they were then): `11 issues found`, `Build finished`, exit 0.
All 11 are "page does not exist" warnings:

- mine, pages the other writer has not written yet: `index.md` lines 11, 38, 39, 40 (migration, usage index,
  concepts);
- the other writer's: `getting_started/quickstart.md` lines 7 and 454, `usage/python.md` line 11;
- existing pages I did not edit, links to files outside `docs/`:
  - `editing.md:126` → `../scripts/benchmarking/README.md#editing-benchmark`,
  - `editing/rendering.md:53` → `../../README.md#system-fonts` (the system fonts section now lives in
    `getting_started/installation.md#system-fonts`; when the README drops it, this link should point there),
  - `performance_benchmarks.md:139` → `../scripts/benchmarking/README.md`,
  - `quality_benchmarks.md:81` → `../scripts/benchmarking/README.md#quality-benchmarking`.

Zensical (0.0.74) only warns on these and exits 0; a `validation:` block made no difference, so I left it out. It
gives no warning for a nav entry whose page does not exist. It does not check anchors, so I checked every anchor my
pages link to in the built HTML (all present). `docs/plans/` is not in the site. The `not-final` markers come out as
HTML comments in the page source: not shown, and not in `search.json`.

## What I ran, and what I did not

Run as written (in a `git archive HEAD` copy under `/tmp/docs-round`, macOS arm64, Apple Clang 21, CMake 3.31,
uv 0.13, Rust 1.100.1), outputs on the pages pasted from these runs:

- the native build and install (`cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF`, `cmake --build
  build-native --parallel`, `cmake --install build-native --prefix <prefix>`): 2 min 23 s; the install tree is as
  listed on the page; `docling-pdf --version` printed `docling-pdf 0.1.0 (ABI 0)`;
- the C++ `hello.cpp` and a C `hello.c` against the install: both printed `docling-pdf 0.1.0`;
- `pip install .` into a fresh Python 3.13 venv: 5 min 25 s, then `import docling_pdf` and the entry point work;
- the Rust consumer crate with a `path` dependency, `DOCLING_PDF_LIB_DIR=<prefix>/lib` and the `RUSTFLAGS` rpath:
  printed `docling-pdf 0.1.0` (without the rpath it fails to load the library; that is why the page shows it);
- `cargo test --manifest-path rust/Cargo.toml --locked` with `DOCLING_PDF_LIB_DIR`/`DOCLING_PDF_RESOURCES`: all
  passed; `cargo doc ... --no-deps` with an absolute `DOCLING_PDF_LIB_DIR` (a relative one fails, so the page says
  absolute; I dropped `--open`);
- the native tests (`-DDOCLING_PDF_BUILD_THREADED_TESTS=ON`, build, `ctest`): 19 tests, 18 passed, 1 skipped
  (`page_finalization`, which needs the regression data);
- `BUILD_THREADS=8 uv pip install --force-reinstall --no-deps -e .` (3 min 35 s) and
  `uv run pytest tests/test_unit_*.py -q`: 2922 passed, 29 skipped, 3 failed in 1 min 34 s. The 3 failures are in
  the benchmark tooling tests (`test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`,
  two cases, "Incompatible CMake cache: Python_EXECUTABLE ..."; and
  `test_unit_performance_runtime.py::test_analysis_replay_raises_refused_options_and_keeps_load_failures`, "DID NOT
  RAISE InvalidArgumentError"). Likely the scratch copy (not a git checkout, under `/tmp`); not investigated (port,
  not bug hunt). Worth a look if the full suite shows them in the real checkout;
- `uv run pre-commit run --all-files`: all five hooks passed;
- the stub generator with Python 3.15: no diff against the committed `_native.pyi`;
- the password and page-0 facts in the FAQ (a `PasswordError` without the password, `InvalidArgumentError
  invalid page number 0`).

Found on the way: `uv sync` in a tree whose `build/` was configured for another Python builds the module for the
old Python (it then does not import), and `uv sync` may reinstall a cached build without building. The building page
says to remove `build/` after a Python switch and to rebuild with `uv pip install --force-reinstall --no-deps -e .`.
Also: `CMAKE_BUILD_TYPE` has no effect on the Python build (`local_build.py` passes `-DCMAKE_BUILD_TYPE=Release`
after it), so the page does not list it.

Not run here:

- `pip install docling-pdf`: PyPI has only a placeholder (`0.0.0.dev0`); the page says the first release is not
  published yet;
- anything on Windows or Linux: the Windows setup (Visual Studio, NASM, zlib-ng), the RHEL 10 / system-library build
  and its `dnf` lines (taken from the CI job `rhel10-system-deps`), the `apt-get`/`dnf` developer packages;
- `xcode-select --install`, `brew install cmake uv` (already present);
- `git clone https://github.com/docling-project/docling-parse.git`: its `main` does not hold this code until #513
  is merged (marked `not-final: packaging`);
- `uv run pre-commit install`: refused on this machine by a global git hooks setting (not the repository's);
- the full test suite and the regression tests (`uv run pytest`, the `-n 2` form): they need the corpus download;
- the benchmark launcher and `update_performance_docs.py` (hours; commands taken from the README and
  `scripts/benchmarking/README.md`);
- `bindgen.sh` (needs Ubuntu's pinned bindgen).

## Licenses: what I checked and where

Checked from the fetched sources in the local `build/` tree (versions matched with `git describe` against the pins
in `cmake/extlib_*.cmake`):

| Library | Pin | License file read |
|---|---|---|
| qpdf | v12.4.2 | `build/extlib_qpdf-v12.4.2/src/extlib_qpdf/LICENSE.txt`: Apache 2.0 |
| Blend2D (fork) | 408cec0 | `build/_deps/blend2d-src/LICENSE.md`: zlib |
| AsmJit | 0bd5787 | `build/asmjit-src/LICENSE.md`: zlib |
| FreeType | VER-2-14-3 | `build/extlib_freetype/.../LICENSE.TXT`: FTL or GPL 2.0 (FTL's credit line added to the page) |
| libjpeg-turbo | 3.1.1 | `build/extlib_jpeg/.../LICENSE.md`: IJG, BSD 3-Clause, zlib |
| OpenJPEG | d33cbec (v2.5.4-7) | `build/extlib_openjpeg/.../LICENSE`: BSD 2-Clause |
| Little CMS | lcms2.19.1 | `build/extlib_lcms2/.../LICENSE`: MIT |
| utf8proc | v2.11.3 | `build/extlib_utf8proc/.../LICENSE.md`: MIT, Unicode data license |
| UTF8-CPP | v4.0.6 | `build/extlib_utf8/.../LICENSE`: Boost 1.0 |
| nlohmann/json | v3.12.0 | `build/extlib_json/.../LICENSE.MIT`: MIT |
| loguru | 4adaa18 | `build/_deps/logurugitrepo-src/LICENSE`: public domain (Unlicense text) |
| cxxopts | v3.3.1 | `build/extlib_cxxopts/.../LICENSE`: MIT |
| PDFium JBIG2 | vendored | `src/third_party/pdfium_jbig2/**` file headers: "BSD-style license ... in the LICENSE file" |
| nanobind | 3.1.0 | the installed package's `licenses/LICENSE`: BSD 3-Clause; its `robin_map` header: MIT |
| zlib-ng (Windows wheels) | 2.3.3 | `LICENSE.md` at tag 2.3.3 on GitHub: zlib |
| Pillow (dependency, not bundled) | — | installed metadata: `MIT-CMU` |
| `pdf_resources/cmap-resources` | — | its `LICENSE.md`: BSD 3-Clause (Adobe) |
| `pdf_resources/glyphs/standard/glyphlist.dat` | — | file header: BSD 3-Clause (Adobe) |

## Open questions for the owner

1. **The vendored PDFium JBIG2 code has no license file.** Its headers say "governed by a BSD-style license that can
   be found in the LICENSE file", but `src/third_party/pdfium_jbig2/` has none. Add PDFium's `LICENSE` there?
2. **The font metric files in `pdf_resources/fonts`** carry mixed notices: Adobe's (standard 14, "All Rights
   Reserved", no license terms in the file), Monotype's (the Microsoft metrics), the AMS's (TeX, with "Reserved
   Font Name"), and a pdf2svg adaptation. The page says only "each file's own copyright notice". Their
   redistribution terms should be checked before the release; I did not guess them.
3. **`default-groups = "all"`** would put the docs tools into every default `uv sync` once the `docs` group lands.
   Keep it, or list the default groups without `docs`?
4. **Repository links.** Per the brief, `repo_url` and the GitHub links on my pages point at
   `docling-project/docling-parse` (after #513's merge), while `pyproject.toml`, `CONTRIBUTING.md` and the Rust
   manifests still name `docling-project/docling-pdf`. Which one is final is a packaging decision (marked).
5. **Python reference list.** The explicit list of names must be kept in step with `docling_pdf/__init__.py`. A
   small test, or an `__all__` in `__init__.py` (then `::: docling_pdf` would render all), would remove the drift
   risk. Not done (outside my files).
