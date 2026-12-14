# Packaging step: scoping

Read-only scoping for the packaging step (L327, L328, L329; Q150 (1), L288; Q152). Branch `docling-pdf` at `8d4ed8a`
when the scoping started (`c557b19` by its end, a host ledger commit). Probes ran in `/tmp/packaging/scoping/` only.
Every finding is classified **introduced** (by docling-pdf), **pre-existing** (in docling-parse before the fork) or
**upstream** (a third-party or distribution bug), and **CI-environment** where the runner is the trigger.

Sources: `gh pr checks 513`, `gh run view --log-failed` and `gh api` GETs on docling-project/docling-parse and on the
fork (read-only; nothing re-run, approved or commented); the workflow files; `CMakeLists.txt`, `cmake/extlib_*.cmake`,
`src/resources.h`, `rust/docling-pdf-sys/build.rs`; the ledger, the host prompt, the plan (§2, §13, "5d — Release"),
`review/cli-implementation-report.md` (part C, Gate).

---

## 1. CI today

### 1.1 The failing jobs of the run at `ec49d69` (run 49238446283, `pull_request` on PR #513)

The earlier runs on PR #513 (`d481f31`, `b144ab8`, `95cb6c7`, `125b429`) failed with the same jobs and the same
causes. In `run-checks` the matrix has the default `fail-fast: true`, so the first failing Python version cancels the
other four; each version that ran to the end failed the same two tests (3.11 at `125b429` and `95cb6c7`, 3.13 at
`b144ab8`, 3.14 at `ec49d69`).

| Job | Root cause (from the log) | Class | Smallest fix | Whose |
|---|---|---|---|---|
| `build-wheels` macOS arm64, py3.11–3.15 | `app/docling_pdf_cli.cpp:247`: `std::from_chars` for a `double` is "unavailable: introduced in macOS 26.0" in Apple's libc++. The wheels build with `MACOSX_DEPLOYMENT_TARGET=14.0` (`wheels.yml`). Probe: the same 3-line program fails at targets 14.0 and 15.0 and builds at 26.0 with the local Apple clang 21. The local Mac builds passed only because they set no deployment target. The line came with the CLI's second fix-up (`number_list`, L298). | introduced | Parse the number locale-free without `from_chars<double>`: an `std::istringstream` imbued with `std::locale::classic()`, keeping the checks for no leading space or `+` and the whole-token rule. The repo's `locale_safe_stod` (`src/parse/utils/numeric.h`) is not reachable, since the CLI target has no `src/` include path (on purpose). The repo hook bans `strtod`, not streams. | packaging |
| `code-checks / rhel10-system-deps` | Configure stops: `pkg_check_modules(... libutf8proc>=2.7.0)` (`cmake/extlib_utf8proc.cmake:9`). CentOS Stream 10 installs `utf8proc-devel-2.7.0-9.el10`, but its `libutf8proc.pc` says `Version: 2.5.0`. Known as **B101** (L214). | upstream (the distribution's `.pc` file); the check is introduced (4f.1) | Drop the version from `pkg_check_modules` and check `UTF8PROC_VERSION_MAJOR`/`MINOR` from `utf8proc.h` instead (a `file(STRINGS)` read, about 5 lines). B101 closes. | packaging |
| `code-checks / run-checks (3.14)` (and every version that ran) | Two tests, both **introduced**. (1) `test_unit_performance_runtime.py::test_analysis_replay_raises_refused_options_and_keeps_load_failures` reads `tests/data/regression/font_01.pdf`. `tests/data` is the downloaded dataset, which `run-checks` does not download, so the load fails, the replay treats it as a load failure and does not raise (`DID NOT RAISE InvalidArgumentError`). Came with `f59c5cf` (5b). (2) `test_unit_native_conformance.py::test_conformance_row[394-pixel]` (`tests/conformance/slice.tsv:394`): an edge pixel of a glyph on the rotated page; expected `14 14 14 255` ± 2, CI renders `0 0 0 255`. `slice.pdf` uses a non-embedded Helvetica, so the drawn face is a system substitute, which differs between macOS and the ubuntu-24.04 image (very likely the cause; not proven by a render on Linux x86-64). Came with `6f5a16c` (4c.1). | introduced; (2) CI-environment | (1) Use the tracked `tests/conformance/slice.pdf` instead of `font_01.pdf`. (2) Move the row's probe to a pixel that is the same under any Helvetica substitute (inside a stroke, or the background beside the word), found by rendering under two faces; keep the row's purpose (the cell frame after `/Rotate`). | packaging |
| `regression-tests / run-regression` | `pytest_sessionstart` stops: `.references/docling-pdf-dataset is missing or incomplete (no manifest.json)`. The new dataset is not published (Q45). | introduced (by design, 5a.3) | See 1.3 and P3. | the regression's run belongs to 5d (L327 (2)); how it behaves until then is P3 |
| `DCO` (the DCO app, a required check) | Not an unsigned commit. The app says: "The DCO check could not be evaluated because the complete pull request commit list could not be retrieved. GitHub returned 250 commits from the REST API … That fallback did not complete." PR #513 has **918 commits**. Checked locally: every commit in `upstream/main..ec49d69` carries a `Signed-off-by:` that matches its author's email (0 mismatches; one author identity, the owner's). The repo's own `dco_advisor` job passes. | upstream (the app's limit on large PRs) | No code fix. History is not rewritten. The owner decides how the check is handled (P6). | owner |

Jobs that never ran in CI because they sit behind a cancelled or failed job, and so are unverified on x86-64:
`run-checks`' native step (no-Python build and ctest, 3.12 only), the Rust step (3.12 only), the `_native.pyi` stub
check (3.15 only), and `uv build`. One of them would fail as written: **the native step builds a fixed target list**
(`checks.yml`: `threaded_cancellation … font_init_concurrency`), without `docling-pdf` and `cli_writer`, but `ctest`
runs every registered test, so `cli_version`, `cli_text`, `cli_writer`, `cli_install` and `cli_installed_text` would fail
with a missing executable (introduced by the CLI step). That is plan item 4.2: build the default targets
(`cmake --build build-native --parallel 4`). Run ctest serially or fix B124 first.

### 1.2 The fork's own runs

The owner's decision of 2026-12-14 (L330): CI is required only on PR #513; the fork need not run CI itself. So this
report treats the PR's runs as the one CI route and does not pursue why the fork's push runs stopped after one run
(2026-12-09). The fork starts no runs today, so nothing is duplicated (see 1.4).

### 1.3 The regression job and Q45 until the dataset is published

L327 (2) leaves the dataset-pinned regression jobs to 5d (4.1). Two jobs need the dataset: `regression.yml` and the
parse regression inside `checks.yml`'s `rhel10-system-deps` (which also downloads `tests/data`, 3.5 GB, through
`pytest_sessionstart`). Until publication, the options are:
- **(a) Build the dataset in CI** (Q45 (b)): after the corpus download, run
  `scripts/tools/build_docling_pdf_dataset.py` (it converts the pinned upstream revision `f6556eca` into the local
  format-2 folder, 2.2 GB locally). It gives an x86-64 parse and render regression now, the only x86-64 regression
  route. Risk: the script refuses with less than 20 GiB free (`MIN_FREE_BYTES`); a standard `ubuntu-24.04` runner has
  about that on `/` after the 3.5 GB corpus, so the job may need to free disk (the usual removal of preinstalled
  toolchains) or a lower floor. The CI step goes away with the converter in 4.1.
- **(b) Skip both regression runs with a clear notice** until the pin points at the published dataset (a job `if:` on
  a repository variable, or the session check turned into a skip in CI only). CI turns green without x86-64
  regression evidence.
- (c) Leave them red. Then "CI green" can never be the packaging gate.

Recommendation: (a), with (b) as the fallback if the runner's disk is too small. Asked as P3.

### 1.4 Workflow inventory

| File | Trigger | What runs | Where |
|---|---|---|---|
| `ci.yml` | `pull_request` (opened, reopened, synchronize); `push` to every branch except `main`, `gh-pages`; nightly `schedule` (default branch only) | calls `checks.yml`, `regression.yml`, `wheels.yml`; jobs run on push, or on a PR whose head is in another repository | upstream, for PR #513 (the one CI route, L330) |
| `checks.yml` | called | `run-checks` ubuntu-24.04 x86-64 × py3.11–3.15: perf-doc check, fonts, `uv sync`, pre-commit, stub check (3.15), unit tests, native no-Python build and ctest (3.12), Rust stable and 1.75 (3.12), `uv build`. `rhel10-system-deps`: CentOS Stream 10 container on x86-64, every system switch, wheel, link check, unit tests, parse regression | x86-64 |
| `regression.yml` | called | regression tests on py3.13 with the cached corpus | x86-64 |
| `wheels.yml` | called (`publish` input) | sdist; cibuildwheel × py3.11–3.15 × 5 platforms (manylinux x86_64, manylinux aarch64, macOS arm64, win_amd64, win_arm64); repair (auditwheel, delocate, delvewheel); a zip listing and a Blend2D assertion check; **no wheel is installed or tested**; publish job only for a tag ref with `publish` | x86-64, arm64 |
| `release.yml` | `release: published` | `wheels.yml` with `publish: true`: builds, Sigstore-signs, uploads to the GitHub release and PyPI (trusted publishing) | — |
| `cd.yml` | `workflow_dispatch` | checks, `semantic-release print-version`, then `.github/scripts/release.sh` (bumps `pyproject.toml`, `CHANGELOG.md`, pushes `main`, creates the release, which starts `release.yml`) | upstream only (app token, `auto-release` environment) |
| `docs.yml` | as `ci.yml` (no schedule) | Zensical docs build | passes |
| `dco-advisor.yml` | `pull_request_target` | comments on DCO results | passes |

**x86-64 coverage today:** Linux unit tests, pre-commit and the RHEL system build run on x86-64. The manylinux x86_64
and win_amd64 wheels are only built. Nothing runs on Windows at all (x64 or arm64), and macOS x86-64 is neither built
nor shipped. `wheels.yml` has a dead `macosx_x86_64` step without a matrix entry, the same as upstream's
(pre-existing). So the ledger's "six wheels per Python version" (Q152's facts) is **five** today.

**Duplicate runs:** `ci.yml` and `docs.yml` also have a `push` trigger. If the fork's Actions ever started runs
again, each push would run twice: on the fork (push) and on upstream (`pull_request`). Their concurrency groups
include the event name, so the two would not cancel each other. Today there is no duplicate, since the fork starts
nothing. A guard is optional (P8).

**Stale after the rename, or wrong for docling-pdf** (none blocks packaging; for 5d's release step):
- `.github/scripts/release.sh` bumps only `pyproject.toml`; the other version strings of L315 (`CMakeLists.txt:4`,
  the Cargo files and lock, the header comment, `native.cpp`, `_native.pyi`, `lib.rs`, `slice.tsv`) would stay at the
  old version, and `dpdf_version()` comes from `PROJECT_VERSION`. Its `uv lock --upgrade-package docling` names a
  package docling-pdf does not depend on. (introduced by the rename; 5d.)
- `[tool.semantic_release]` (`pyproject.toml:186`) has no `major_on_zero = false`, so a `feat!:` commit after `v0.1.0`
  would make the next release `1.0.0`, against L290 (the freeze is `1.0.0`, by decision). (introduced; 5d.)
- The PyPI trusted publisher for `docling-pdf` must name the workflow and repository that publish (L305: PR #513
  merges into docling-project/docling-parse). (5d.)
- `wheels.yml`'s dead macOS x86_64 step (pre-existing). Backlog.

### 1.5 What of D10 (Q54) to decide now

D10's rest is "CI on the fork as the only native x86-64 route, and its jobs" (master report §3). The facts have moved:
CI runs on upstream for PR #513, with no approval (L329). Proposed for decision now (P2):
1. **CI of record:** the runs on PR #513. _Decided by L330 (owner, 2026-12-14): the fork need not run CI._
2. **The packaging gate's CI jobs:** `run-checks` (all five versions, `fail-fast: false`), the native and Rust steps,
   `rhel10-system-deps`, every wheel **built and tested** (a test step after repair, 5.2), the native release archives
   and the offline source build (sections 3 and 4), docs. The regression jobs as P3 decides. DCO as P6 decides.
3. **x86-64:** Linux x86-64 and Windows x64 run their tests in CI (wheels and archives). macOS x86-64 stays unshipped,
   as upstream (no x86 macOS runner in the matrix).
4. **win_arm64:** L193 ships it "as untested" because no route ran it. CI now has a native Windows arm64 runner in the
   matrix (`windows-11-vs2026-arm`), so the same test step runs there at no extra cost. Recommendation: test it.
   This changes L193, so it is the owner's call.

Left for 5d: the regression jobs on the published dataset (4.1), the nightly run, and the release and publish
workflows (`release.yml`, `cd.yml`, 1.4's stale items).

---

## 2. The install tree

### 2.1 What `cmake --install` gives today (a build with `-DDOCLING_PDF_BUILD_PYTHON=OFF`)

From `CMakeLists.txt:328-376` and part C's results:
- **Linux and macOS:** `bin/docling-pdf` (run path `$ORIGIN/../lib` / `@loader_path/../lib`), `lib/libdocling_pdf.so`
  or `.dylib` (no version, no symlinks), `lib/pdf_resources/`, `include/docling_pdf.h`, `include/docling_pdf.hpp`.
  Checked on macOS arm64 (19/19 ctest including `cli_install`, `cli_installed_text`; works after moving the prefix).
  Not checked on Linux (part C checked the wheel there, not the native install).
- **Windows:** `bin/docling_pdf.dll`, `bin/pdf_resources/`, `bin/docling-pdf.exe`, `lib/docling_pdf.lib`, `include/`.
  **Never built or run** (deferred item 8 of part C).
- A build with Python ON (the default) installs nothing under the prefix: it installs into the package folder.

Missing against plan §2 and L290: the CMake package (`find_package(DoclingPdf)` → `DoclingPdf::docling_pdf`,
`DoclingPdf::sdk`), a pkg-config file, the per-minor library name, standard install directories (`lib64` on RHEL),
licence files. The sdist and the wheels are not affected.

### 2.2 Smallest design (all under `if(NOT DOCLING_PDF_BUILD_PYTHON)`, so the wheels keep today's unversioned layout)

1. `include(GNUInstallDirs)`; install to `${CMAKE_INSTALL_BINDIR}`, `LIBDIR`, `INCLUDEDIR`. The CLI's run path is
   computed with `file(RELATIVE_PATH … ${CMAKE_INSTALL_FULL_BINDIR} ${CMAKE_INSTALL_FULL_LIBDIR})`, not a fixed
   `/../lib`. The release archives pass `-DCMAKE_INSTALL_LIBDIR=lib` for one layout on every platform.
2. **Per-minor name (L290 (b), L312):** `VERSION ${PROJECT_VERSION}` and `SOVERSION
   ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}` (major only from `1.0.0`; one line with the reason). This gives
   `libdocling_pdf.so.0.1.0` with soname `libdocling_pdf.so.0.1` and the dev link `libdocling_pdf.so`; on macOS
   `libdocling_pdf.0.1.0.dylib` with install name `@rpath/libdocling_pdf.0.1.dylib`. On Windows,
   `RUNTIME_OUTPUT_NAME docling_pdf-0.1` with the import library left as `docling_pdf.lib` (`ARCHIVE_OUTPUT_NAME`), so
   `-ldocling_pdf` and Rust's `dylib=docling_pdf` keep working. The CLI's `/DELAYLOAD:$<TARGET_FILE_NAME:docling_pdf>`
   follows by itself. No code names the library file except `checks.yml`'s wheel paths (wheels unchanged) and a
   comment (`app/docling_pdf_cli.cpp:1926`). The `CMakeLists.txt:314` comment goes.
3. **CMake package:** `install(TARGETS docling_pdf docling_pdf_sdk EXPORT DoclingPdfTargets …)` with
   `EXPORT_NAME sdk` on the SDK target, `install(EXPORT … NAMESPACE DoclingPdf:: DESTINATION
   ${CMAKE_INSTALL_LIBDIR}/cmake/DoclingPdf)`, a one-line `DoclingPdfConfig.cmake` and
   `write_basic_package_version_file(… COMPATIBILITY SameMinorVersion)` (under 0.x a minor is a break, L290 (b')).
   The library's `PRIVATE` links (`docling_pdf_core`, `utf8proc`) are not exported for a shared library.
4. **pkg-config:** one `docling-pdf.pc.in`, relocatable (`prefix=${pcfiledir}/../..`), `Libs: -L${libdir}
   -ldocling_pdf`, `Cflags: -I${includedir}`; the C++ SDK needs `-std=c++20` from the consumer (said in a comment).
5. **`pdf_resources`:** today beside the library, where `src/resources.h` looks (`loaded_binary_dir() /
   "pdf_resources"`). Zero code to keep. Q150's recommendation had `share/docling-pdf/` with one more lookup path,
   which FHS distributions prefer, but distribution packages are "later" (L288 (3)). P5 asks; recommendation: keep it
   beside the library now.
6. **Licences:** install `LICENSE`, `docs/licenses.md` and each bundled library's licence file (from its source tree)
   into `${CMAKE_INSTALL_DATADIR}/doc/docling-pdf/` (or `licenses/`). This is 4.3's part for the native artifacts;
   the wheel's part of 4.3 stays in 5d.
7. **Tests:** extend the `cli_install` fixture with two consumer builds against the installed prefix: a
   `find_package(DoclingPdf)` C++ project and a pkg-config C build of a few lines. Also check on Linux that
   `readelf -d` shows the soname, and on macOS that `otool -L` shows the install name.

**How consumers find the installed library:**
- C++ SDK: `find_package(DoclingPdf)` with `CMAKE_PREFIX_PATH=<prefix>`, or pkg-config; the SDK is header-only over
  the C ABI. Its start-up check stays the ABI number (L312); the file name is the minor guard.
- Rust: `docling-pdf-sys` needs `DOCLING_PDF_LIB_DIR=<prefix>/lib` (`build.rs`). It links `-ldocling_pdf` through
  the dev symlink and records the soname, so it works unchanged with item 2. Its `-rpath` is for the crate's own
  layout tests. A pkg-config lookup is part of Q150 (3) (the crates.io route), still open; not needed now.

All of this is introduced work (new). Size: about 60 lines of CMake and a `.pc.in`, plus the consumer tests.

---

## 3. The offline source release (L288 (1))

### 3.1 Facts
- 12 libraries come from git at configure time: 9 through `ExternalProject_Add(GIT_REPOSITORY … GIT_TAG …)` (qpdf,
  libjpeg-turbo, OpenJPEG, Little CMS, FreeType, nlohmann/json, UTF8-CPP, cxxopts, utf8proc) and 3 through
  `FetchContent_Declare` (Blend2D's patched copy, AsmJit, loguru). The JBIG2 decoder is in the tree
  (`src/third_party/pdfium_jbig2`). zlib comes from the system (a standard development package). The stringprep
  tables are committed (`src/capi/stringprep_tables.h`), so nothing runs Python at build time.
- `DOCLING_PDF_BUILD_PYTHON` defaults to `ON` (`CMakeLists.txt:300`) and then requires Python and nanobind.
- No patch step needs git (`lcms2` copies a CMake file in; the others have `UPDATE_COMMAND ""`).
- **Measured** (GitHub's archives of the pinned tags and commits, 2026-12-14): 45.5 MB as `.tar.gz`, **34.7 MB as one
  `.tar.xz`**. qpdf is 19.4 MB and nlohmann/json 9.7 MB (both mostly test data). With test, doc and example folders
  removed: 8.8 MB `.tar.xz` (a rough cut, not build-checked). The repo's own build sources (`CMakeLists.txt`,
  `cmake/`, `include/`, `src/`, `app/`, `pdf_resources`, `tests/c`, `tests/cpp`, `tests/conformance`, licences) are
  **3.1 MB** `.tar.xz`. A whole `git archive HEAD` is 143 MB, almost all `docs/quality_benchmarks` (157 MB raw), so
  the release must pick its files.

### 3.2 Options
- **(A) Vendored archives in the release tarball, made by a CMake script** (recommended). One small module
  (`cmake/vendor.cmake`) with a function each `extlib_*.cmake` calls: when `<release>/vendor/<name>-<tag>.tar.gz`
  exists, it gives `URL <file> URL_HASH SHA256=<hash>` (ExternalProject and FetchContent both take a local archive
  with a hash), otherwise today's `GIT_REPOSITORY`/`GIT_TAG`. The pin stays in one place, and the module also records
  each pin for the release script. `cmake -P cmake/source_release.cmake` (on the release machine, with network)
  downloads GitHub's archive of every recorded pin, checks or records its SHA-256, and packs the picked repo files
  plus `vendor/` into `docling-pdf-<version>.tar.xz`. Keep the upstream archives **unmodified**: 38 MB in all, well
  within a GitHub release asset's limit, and anyone can compare each archive's hash with GitHub's. Trimming saves
  26 MB but needs per-library exclusion lists that must be re-checked at every pin bump, so do not trim. CMake does
  it all (`file(DOWNLOAD)`, `file(ARCHIVE_CREATE)`, 3.18+), so it works the same on Linux, macOS and Windows.
- (B) `FETCHCONTENT_SOURCE_DIR_<NAME>` and `FETCHCONTENT_FULLY_DISCONNECTED`: only the 3 FetchContent libraries
  honour these; the 9 ExternalProjects would have to be moved to FetchContent, which changes how they build. More
  change, the same result.
- (C) §13.4's system switches only: offline only where the distribution has every library (json, utf8cpp, cxxopts,
  loguru only in EPEL on RHEL 10), and Blend2D (the patched copy) and AsmJit are always bundled. So (C) alone cannot
  be offline. It stays available beside (A), library by library.

Also for "no Python": flip `DOCLING_PDF_BUILD_PYTHON` to default `OFF` and pass `ON` from `local_build.py` (the wheel
and editable builds). The writing agent greps docs and scripts for direct `cmake` calls that rely on the old default.
A plain `cmake -S . -B b && cmake --build b && cmake --install b` then builds the library, the SDK and the CLI.

**Check:** build the tarball in a container with `--network none` (CentOS Stream 10 with only `gcc-c++ make cmake
zlib-devel`, and no Python), run its ctest, install, run the installed CLI. In CI this is one job; locally the arm64
RHEL 10 container.

**What it touches of 5d:** 4.3 (licence notices): each vendored archive carries its own licence files, and the
tarball carries `LICENSE` and `docs/licenses.md`, whose table already lists every bundled library and version (its
`not-final: packaging` marker gets rechecked). 4.4's "clean sdist" and **B13** (`MANIFEST.in` packs in-tree binaries
into a locally built sdist) are **not** touched: the source release is its own artifact, and the sdist stays the PyPI
one. Q152's recommendation already keeps the source tarball off PyPI (only on the GitHub release).

---

## 4. GitHub release archives (L288 (2))

**Per platform**, the same five as the wheels: `docling-pdf-<v>-linux-x86_64.tar.xz`, `-linux-aarch64.tar.xz`,
`-macos-arm64.tar.xz`, `-windows-x64.zip`, `-windows-arm64.zip`. Plus the source tarball (section 3),
`SHA256SUMS`, and build provenance attestations (`actions/attest-build-provenance`) on each file.

**Contents:** the install tree of 2.2: `bin/docling-pdf` (the CLI in each archive, L285 (2)), the library with its
per-minor name (and symlinks on Linux and macOS), `include/`, `lib/cmake/DoclingPdf/`, `lib/pkgconfig/`,
`pdf_resources` (P5), licence files. The Linux archives are built in the manylinux_2_28 images (glibc 2.28, the
wheels' floor); macOS with `MACOSX_DEPLOYMENT_TARGET=14.0`; Windows with `/MD`, carrying the Visual C++ runtime DLLs
beside the exe and DLL (the archive has no delvewheel; see 6.3).

**How CI builds and checks them:** one job matrix in `wheels.yml` (so `ci.yml` builds them on every PR push and
`release.yml` on a release), `-DDOCLING_PDF_BUILD_PYTHON=OFF -DCMAKE_INSTALL_LIBDIR=lib`, `cmake --install` into a
fresh prefix, pack. Then, on the archive unpacked elsewhere, as L291 (1) asks for every shipped artifact:
`docling-pdf --version` and one `text` call with `DOCLING_PDF_RESOURCES` unset, and the two consumer builds of 2.2
item 7. The publish job then uploads the archives with the wheels (`gh release upload … dist/**` already uploads
`dist/`). `cd.yml` and `release.sh` need no change for this. Their version bump is 5d's (1.4).

All introduced (new). Plan 4.4's "installed layout" and "clean-prefix clients" are met here for the archives.

---

## 5. Wheels and Q152

### 5.1 Today
`wheels.yml`: 5 platforms × 5 Python versions = **25 wheels** per release (not 30: no macOS x86-64, 1.4). Linked
per version (O3, L56, L62). About 11–12 MB each (L288; the CI's win_amd64 cp313 wheel is 11.1 MB). Repair: auditwheel
(Linux), delocate (macOS, after a re-tag), delvewheel `--ignore-existing --with-mangle` (Windows). **No wheel is
installed or tested in CI.**

### 5.2 Facts for the options

- **(a) per version (today):** 25 wheels ≈ 290 MB a release, plus the sdist. About **33 releases** in PyPI's 10 GB
  project limit. Each new Python version adds 5 wheels.
- **(b) nanobind's stable ABI without split mode, probed on macOS arm64 (2026-12-14):** `nanobind_add_module(_native
  STABLE_ABI …)` against `include/` and the in-tree `libdocling_pdf.dylib`, built with CPython 3.12 and nanobind 3.1.0
  (the lock's version), in a scratch CMake project in `/tmp/packaging/scoping/abi3`. Results:
  - It builds with no warning (one translation unit, a few seconds) and gives `_native.abi3.so`, 616,528 bytes against
    616,352 for the per-version `_native.cpython-315-darwin.so`, so the wheel stays the same size.
  - It **imports on CPython 3.12.15 and 3.15.0**, and `abi3audit --assume-minimum-abi3 3.12` finds 0 ABI violations.
  - `tests/test_unit_native_conformance.py`: the same result as the per-version module on 3.15, row for row: 1,287
    passed, 26 skipped, and 5 failures that both modules share in the probe's layout (3 `write_path` error rows with
    `SystemError`, and the package-version test, which needs installed metadata). They come from the probe's layout or
    the in-tree build being older than HEAD's tests. These rows pass in CI's fresh Linux build. Not chased (L42).
  - Wall time of the conformance file on 3.15: 14.1 s and 13.9 s (abi3) against 14.0 s and 14.1 s (per version),
    within noise. A wider timing belongs to the step.
  - nanobind's stable ABI needs CPython 3.12 or later, so 3.11 keeps a per-version wheel: **2 wheels per platform, 10
    a release ≈ 115 MB, about 80 releases** in 10 GB; **5 wheels, about 150 releases** once 3.11 is dropped (end of
    life October 2027). New Python versions add nothing. Self-contained, no new dependency. To do: tag the wheel
    `cp312-abi3` (setuptools `py_limited_api`), build only `cp311` and `cp312` in the matrix (cibuildwheel 4 runs
    abi3audit by itself), find `Development.SABIModule` on Windows (`python3.lib`), and test the abi3 wheel on the
    newest Python (3.15) as well as on 3.12.
- **(c) split mode:** 5 wheels ≈ 58 MB, about 150 releases. It adds the runtime dependency `nanobind-backend` from
  PyPI, whose version must agree across every split-mode package in an environment, and a new Python version waits
  for its release (Q152's facts, unchanged).
- Free-threaded wheels stay out in every option (L10).
- PyPI's per-file limit (100 MB) is far away in every option. A project-limit raise is asked on PyPI's support
  tracker and can take months.

Recommendation (P1): **(b)**, and ask PyPI for a project-limit raise now. The source tarball goes on the GitHub
release only.

### 5.3 The wheel test step (needed in every option; L291 (1), L288 (4))
A `CIBW_TEST_COMMAND` (with `CIBW_TEST_REQUIRES` from the test group, or `test-groups`) that runs, from the repaired
wheel in a clean environment and with `DOCLING_PDF_RESOURCES` unset: `docling-pdf --version` and one `text` call
through the console script, then `tests/test_unit_cli.py`, `tests/test_unit_cli_entry_point.py` and
`tests/test_unit_native_conformance.py` (none needs the dataset). Running all of `tests/test_unit_*.py` takes about
a minute per wheel and also works; keep it to those three if CI time matters. On Windows this covers most of
section 6.

---

## 6. Windows

### 6.1 The library's first MSVC compile since `a1d93f9` (L294): done in CI
The win_amd64 and win_arm64 wheel jobs at `ec49d69` **pass**. MSVC 19.52 (Visual Studio 2026) compiles the library
with the `near` rename, `_native`, and `docling-pdf.exe` with the delay-load link. delvewheel **leaves
`docling_pdf/docling-pdf.exe` in place** (858 KB in the cp313 x64 wheel), vendors and mangles `msvcp140` into
`docling_pdf.libs/`, and patches `__init__.py`. So part C's item 1 (the build) is done on both architectures. **Nothing
has run yet:** the wheels are not tested (5.3).

Two new facts from that log:
- **delvewheel vendors `msvcp140.dll` 14.40, while the binaries are built with toolset 14.52**, and warns about it
  ("built with a newer platform toolset … than the discovered msvcp140.dll (14.40)"). Microsoft supports a runtime
  that is at least as new as the toolset, not an older one. With `--with-mangle` the wheel always loads its own
  14.40 copy, whatever the machine has. (introduced by the MSVC `/MD` move of 2e; CI-environment.) Smallest fix: point
  delvewheel at the runner's matching redistributable (`--add-path` to the Visual Studio `VC\Redist\MSVC\<version>`
  CRT folder), so the vendored runtime is the toolset's own. Packaging's: it decides deferred item 7.
- `app/docling_pdf_cli.cpp(36)`: warning C4005, `NOMINMAX` macro redefinition (introduced, cosmetic). Backlog.

### 6.2 The CLI's deferred checks (HOST-PROMPT item 3, L293, L299, part C's list) and where each runs

| # | Check | Route |
|---|---|---|
| 1 | The CLI's Windows build (`wmain`, `_setmode`, `/DELAYLOAD`, the DLL finder) and the library on MSVC | **done in CI**, x64 and arm64 (6.1) |
| 2 | The CLI's tests on Windows (`tests/test_unit_cli.py`, `test_unit_cli_entry_point.py`) | CI, the wheel test step (5.3), x64 and arm64 |
| 3 | Non-ASCII input paths, passwords (`--password ﬁx`) and `--outline-item` through `wmain` | CI (in `test_unit_cli.py`; the agent confirms each case is there, else adds it) |
| 4 | Binary stdout: `\n` (no `\r\n`) and the form feed for `text`, `table`, `page` | CI |
| 5 | The edits' rename over an existing file and over the open input (`--in-place`; `append a.pdf a.pdf --in-place`); a refused edit leaves the target and no temporary file; `render`/`images` replacing page files | CI |
| 6 | The output-is-input check by file identity through a hard link and a symbolic link | CI (the runner account is an administrator, so it can make symbolic links) |
| 7 | The delvewheel wheel's entry point with the DLL finder, called directly and through `Scripts\docling-pdf.exe` | CI, the wheel test step |
| 8 | An edit to `-o NUL` refused with 20, not 12 (L299: `filesystem::exists()` is false for `NUL` on MSVC), and the test's `os.devnull` asserts outside its FIFO skip | CI |
| 9 | The native install on Windows (`bin\docling-pdf.exe`, `bin\docling_pdf-0.1.dll`, `pdf_resources`; ctest `cli_install`, `cli_installed_text`) | CI, a native Windows ctest job (the archive job of section 4 runs it) |
| 10 | The console script's exit status | CI. Ctrl+C needs an interactive console: the VM, or skipped and recorded |
| 11 | **A machine without the Visual C++ runtime** (the exe imports `MSVCP140`/`VCRUNTIME140` before `wmain`; the finder's `LOAD_LIBRARY_SEARCH_DEFAULT_DIRS` drops `PATH`) | **the VM**: CI runner images have the runtime installed. A Windows Server Core container on the x64 runner may lack it, an untested idea. |
| 12 | **A normal user account**, not only the system account | **the VM through SSH** (CI's runner is an administrator account; the VM's `utmctl` route runs as the system account) |

So CI covers 1–10 on x64 and arm64. Only 11, 12 and Ctrl+C need the VM.

### 6.3 The VM today
`ssh -o ConnectTimeout=5 windows-vm echo ok`: the `windows-vm` alias does not resolve on this Mac, and the configured
VM alias times out on port 22 (the VM address changed again; lesson L254). The `utmctl` route is there and the VM is
running. That route runs as the system account, so check 12 needs SSH fixed (the owner's, HOST-PROMPT "Lessons from
the CLI step") or is recorded as not covered (P7). Check 11 runs over `utmctl` if the VM has no Visual C++ runtime
installed. VS Build Tools are on it, which usually installs the runtime, so a fresh VM or a container may be needed.
Nothing was built on the VM.

---

## 7. B124–B128 (L303: fixed in this step)

| Item | Smallest fix | Owner decision? |
|---|---|---|
| **B124** (pre-existing): `c_consumer`, `c_consumer_comma_locale`, `sdk_conformance` write one `dpdf-write-row.pdf` | One line in `CMakeLists.txt`: `set_tests_properties(c_consumer c_consumer_comma_locale sdk_conformance PROPERTIES RESOURCE_LOCK dpdf-write-row)`; ctest then never runs them together under `-j`. No source change. (Own file names in `tests/c/c_consumer.c:2537` and `tests/cpp/test_sdk_conformance.cpp:1394` also work but touch two runners.) | no |
| **B125** (introduced): an unreadable sub-folder stops a batch with `io` | In the recursive input walk (`app/docling_pdf_cli.cpp:1021`), when a directory entry cannot be opened, report it the way an unreadable file is reported, call `disable_recursion_pending()`, and go on; an unreadable folder **argument** still stops (it is the user's input). A test with a `chmod 000` sub-folder (skips as root). About 8 lines. | no |
| **B126** (introduced): the page-JSON name map is kept in `page --help` and in the README | One test in `tests/test_unit_cli.py` that reads the README's table and `page --help`'s and compares them. The second half (the `append` option splitter and future optional-value options) needs no code; a one-line comment at the splitter is enough. | no |
| **B127** (pre-existing): an edit run twice gives different bytes (time-seeded `/ID`) | One line in `src/engine/docling_editor.h` (the `else` branch at `:806`): `writer.setDeterministicID(true)` for unencrypted output. qpdf refuses a deterministic `/ID` with encryption (`QPDFWriter.hh`: "incompatible with encrypted files"), so encrypted output stays time-seeded. It **changes the written bytes** of every unencrypted edit (the `/ID` becomes a digest of the content): **P4**. Tests compare digests without `/ID`; the agent checks the conformance rows that hash written files. | **yes (P4)** |
| **B128** (pre-existing): a wrong password reports "parsing of 1 from bytesio: invalid password" | `src/parse/pdf_decoders/document.h:286`: record `exc.getMessage()` (qpdf's message without the file description) instead of `exc.what()` for the password category, so the message is "invalid password". Leave the other categories, whose `what()` carries useful object and offset details. The agent greps the tests for the old text. | no |

---

## 8. The split

At most two subagents at once; one writes (L327 (4)). The host pushes after each scanned batch (L328). Each writing
agent does two or three commits and stays under about 250k tokens. Builds and probes go in `/tmp/packaging/<part>/`.

**Order: get CI green first**, so that each later push shows only its own new failures.

1. **W1 — CI green and the B items (3 commits).**
   (1) The CI fixes of 1.1: the CLI's number parse, the utf8proc version check (B101), the two tests, the native step
   building the default targets, `fail-fast: false` for `run-checks`. (2) B124, B125, B126, B128 (and B127 if P4 says
   yes). (3) The regression jobs as P3 decides.
   Push after (1) and again after (3). **Beside the CI run**, a read-only local-route agent works on `/tmp` copies:
   the macOS wheel built **with `MACOSX_DEPLOYMENT_TARGET=14.0`** (the lesson of 1.1), the RHEL 10 arm64 container's
   system build, and the manylinux aarch64 wheel. It reports only.
2. **W2 — the install tree (2–3 commits).** 2.2 items 1–7 (GNUInstallDirs, the per-minor names, the CMake package,
   pkg-config, the CLI run path, `pdf_resources` per P5, licence files, the consumer tests); the
   `DOCLING_PDF_BUILD_PYTHON` default flip of 3.2; the README's native-install lines. Push. Beside the CI run, the
   local-route agent installs and runs the consumers on macOS and in the RHEL 10 container, and the Windows native
   install over `utmctl`.
3. **W3 — wheels, archives, source release (3 commits).** (1) The Q152 mode (P1) and the wheel test step (5.3), with
   the delvewheel runtime fix (6.1). (2) The release archive job (section 4). (3) The source release script and its
   `--network none` build job (section 3). Push after (1) and after (3). Beside the CI run, the local-route agent runs
   the VM checks 11 and 12 (6.2) and the archive and offline build in the arm64 containers.
4. **W4, only if needed — fix-ups** of what the Windows and x86-64 test runs find (the first time anything runs there),
   at most two commits.

**The gate** (one agent, after W3/W4): the full pytest suite once on macOS (L40), ctest serially, pre-commit, the
local routes (macOS, RHEL 10 and manylinux arm64 containers, the Windows VM for 11 and 12), and **CI green on PR #513**
for every job of 1.5 (2), with the regression jobs as P3 decides and DCO as P6 decides. Then the external review
(Codex), its validation and fix-up check, as at every step.

---

## 9. Owner questions

**P1. How many wheels per release (Q152).**
Today a release has 25 wheels: 5 platforms × 5 Python versions, about 290 MB. PyPI allows 10 GB per project, so that
is about 33 releases. (Not 30 wheels: macOS on Intel is not built, as upstream.) I tested the second option on the
Mac: one module built for Python 3.12 and newer. It builds, loads on 3.12 and 3.15, passes the same conformance rows as
today's module, is the same size, and is as fast. Options:
(a) keep one wheel per Python version (25 a release);
(b) one wheel for 3.12 and newer plus one for 3.11 per platform: 10 a release, about 115 MB, about 80 releases;
5 wheels once 3.11 is dropped in October 2027. No new dependency; new Python versions need no new wheels;
(c) nanobind's split mode: 5 wheels, but every user installs an extra binary package from PyPI, and new Python
versions wait for it.
Recommendation: (b). Also ask PyPI now for a larger project limit, since that can take months.

**P2. CI: what it covers (the rest of D10, Q54).**
CI runs on PR #513 at every push, with no approval, and that is the one CI route (you decided this, L330).
Proposed: (1) the packaging step is done when these are green: unit tests on all five Python versions, the native C/C++ and Rust tests, the RHEL 10
system build, every wheel built *and tested*, the release archives, the offline source build, and the docs. (2) Intel
x86-64 is covered by the Linux and Windows x64 runs; macOS on Intel stays unshipped. (3) Windows on ARM: until now it
shipped untested, because nothing could run it (L193). CI has a Windows ARM machine, so the same tests can run there
at no extra cost.
Recommendation: yes to all three, including testing Windows on ARM.

**P3. The regression tests until the new dataset is published (Q45).**
Both regression runs stop at once because the new dataset is not published.
(a) Convert the pinned old dataset in CI with the existing script. This gives regression results on Intel now, but
the runner may need disk space freed first.
(b) Skip both regression runs, with a clear notice, until publication.
(c) Leave them failing.
Recommendation: (a). If the disk is too small, (b).

**P4. Same edit, same bytes (B127).**
Today, running the same edit twice gives files that differ in one ID field, because the ID is seeded from the clock.
One line makes that ID a digest of the content, so the same edit gives the same bytes. Encrypted output keeps a
clock-based ID, because qpdf requires it. This changes the bytes of every unencrypted file the editor writes.
Recommendation: yes.

**P5. Where the installed resource folder goes.**
The library needs its 23 MB `pdf_resources` folder. Today the install puts it beside the library (`lib/`), where the
library looks, which works after moving the install folder too. Linux distributions prefer data under
`share/docling-pdf/`, which needs one more search path in the library.
Recommendation: keep it beside the library now, and move it when the distribution packages come (L288 (3)).

**P6. The DCO check on PR #513.**
The DCO app fails because the PR has 918 commits and the app stops reading at 250. It never decides. Every one of the
918 commits is signed off by its author (checked locally; one identity, yours). Options: re-run the check (it will
most likely fail the same way); as admin, mark the check not required for this PR or override it at merge; or decide
at merge time. Rewriting the history is not proposed.
Recommendation: record the local check in the PR description, and let the admin override at merge.

**P7. Windows checks that only the VM can do.**
CI can run almost all of the CLI's Windows checks on Intel and ARM. Two cannot run there: a machine without the
Visual C++ runtime, and a normal (non-administrator) user account. The VM is running, but SSH to it times out again,
and the fallback route runs as the system account.
Options: fix the VM's SSH so it can run as your user; or accept CI's administrator account for the user-account
check, run the no-runtime check through the fallback route on a VM or container that has no runtime installed, and
record the rest as not covered.
Recommendation: fix SSH if it is quick for you; otherwise the second option.

**P8. Optional: stop double CI runs if the fork's runs ever start again.**
The two workflows (`ci.yml`, `docs.yml`) also start on a push to any branch. Today the fork starts no runs, so
nothing runs twice. If the fork's runs ever came back, each push would run CI twice. The smallest guard is one
condition on the jobs: run on a push only in the upstream repository. It changes nothing for PR #513.
Recommendation: no change now, since nothing is duplicated today.

---

## 10. Proposed backlog items (L42: not fixed in this step)

- `wheels.yml`'s dead `macosx_x86_64` step without a matrix entry (pre-existing, upstream's too).
- The CLI's `NOMINMAX` redefinition warning C4005 on MSVC (introduced, cosmetic).
- 5d inputs, not backlog: `release.sh` bumps one of the version strings and names `docling`; `major_on_zero`; the PyPI
  trusted publisher (1.4).
- The local macOS route must build wheels with `MACOSX_DEPLOYMENT_TARGET=14.0`, as CI does (a lesson for the host
  prompt, not a backlog item).

What this scoping did not check: Linux x86-64 renders (the cause of the `slice.tsv:394` difference is inferred from
the non-embedded font); the dataset build's disk use on a runner; the abi3 module on Linux and Windows; any run on
Windows.
