# Packaging step: the gate at `dc289fb`

Read-only gate agent (the brief: parts A–E serially). Scratch copies under `/tmp/packaging/gate/…` from
`git archive dc289fb`; the checkout is used only for the full pytest suite and pre-commit. Nothing fixed, no expected
value changed. Each section is written when its part is done.

## A. macOS (Apple silicon): pass, apart from 2 known local-setup failures

**A concurrent session changed the checkout during part A.** Another session worked in the same checkout: at 16:15
it edited `tests/constants.py`, `tests/conftest.py`, `tests/data_utils.py` and four more files (later committed as
`5bc3585`, L354), at 16:16 it moved the git-ignored `tests/data` to `.references/tests-data.f6556eca`, and from
~16:21 it ran the regression tests in the checkout (`-n 2`) while re-downloading `tests/data`. My checkout suite ran
16:10–16:20, so it overlapped both changes. Its result (below) is probably still valid (pytest imports every test
module at collection, 16:10, and the regression files, which read `tests/data`, run first and all passed), but to
be sure I **reran the suite and pre-commit in a clean clone at `dc289fb`** (`/tmp/packaging/gate/clone`, a fresh
`uv sync` that builds the package, `tests/data` and `.references/docling-pdf-dataset` copied with `cp -c` from the
checkout's copies at `dc289fb`'s pins `f6556eca` and `3cd3b003`). The clone's numbers are the gate's numbers; they
equal the checkout run's. The other session's regression run still loaded the machine during the clone run.

| Check | Where | Result |
|---|---|---|
| Full pytest suite, `uv run pytest -ra -p no:cacheprovider tests`, `DOCLING_PDF_RESOURCES=<tree>/docling_pdf/pdf_resources`, `DOCLING_PDF_CLI=<tree>/docling_pdf/docling-pdf`, Python 3.15.0 | clean clone | **3091 passed, 2 failed, 30 skipped** of 3123, 618 s |
| the same | checkout (concurrently changed) | 3091 passed, 2 failed, 30 skipped, 589 s |
| `uv run pre-commit run --all-files` (ruff format, ruff check, mypy, uv-lock, locale-safe numbers) | clean clone | passed, no file changed |
| the same | checkout (with the other session's uncommitted edits) | passed |
| ctest, the CI native step's configure (`-DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_C_API=ON`, Python lookups disabled), default targets, `ctest -j1` | `/tmp/packaging/gate/mac-src/build-native` | **20 passed, 1 skipped** of 21, 12 s |
| `page_finalization` by hand with the checkout's `tests/data` (the ctest skips it without `tests/data` in the copy) | same build | `ok: 4 pages, every feature covered`, rc 0 |
| Rust, `cargo test --manifest-path rust/Cargo.toml --locked` against that build, 1.100.1 (stable) and 1.75.0 | same | **30 passed, 0 failed** on each |
| `tests/test_measured_*.py` (in the full suite, at its start) | clone and checkout | **13 passed, 1 skipped** each time (the `/proc` RSS test is Linux only) |

- The plain `uv run pytest` of the brief (no path) fails at collection in the checkout: with no `testpaths` it collects
  `build/extlib_openjpeg/src/extlib_openjpeg/tests/performance/perf_test.py` from the git-ignored local `build/`
  folder, which calls `sys.exit` (INTERNALERROR, 0 tests). Local state, not the tree; `uv run pytest tests` as in
  earlier full-suite runs. Not a code finding (a clean clone has no `build/` until a local build makes one).
- **The 2 failures**, `tests/test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`
  `[compatible-CMake cache paths are compatible]` and `[after-sync-cached Python version]`: expected the launcher's
  stdout/stderr to contain `CMake cache paths are compatible` / `cached Python version`; actual: `Incompatible CMake
  cache: - Python_EXECUTABLE is '<pytest tmp>/…'`. **Pre-existing and environmental (this Mac's setup):** the
  ledger's "2 known performance-report failures" of every macOS full-suite run since 4a and W1b's "the test cache's
  `Python_EXECUTABLE`"; the test dates from `c2b39af` (#435), not from the packaging step; CI's Linux unit-test step
  passes it. Reproduced on a rerun, also outside `uv run` (`.venv/bin/python -m pytest`, `VIRTUAL_ENV` unset).
- Skips (30): 26 C/C++-only value-set rows (L247 (1)), the opt-in editor parity run, the Arabic fallback fixture, the
  Linux ACL test, the `/proc` RSS test.
- ctest: all 21 tests ran except `page_finalization` (skip code 77: no `tests/data` in the copy; run by hand above):
  `threaded_cancellation`, `worker_containment`, `locale_numeric`, `resource_lookup_env`, `resource_lookup_library`,
  `c_consumer`, `c_consumer_comma_locale`, `pdf_syntax`, `check_exports`, `sdk_conformance`, `write_path`,
  `run_lifecycle`, `font_init_concurrency`, the `cli_*` tests, `install_consumers`. The build ran while the checkout
  suite ran; ctest ran after the build, alongside the suite's unit tests (no failure, no rerun needed).
- Measuring tests (L349): 13 passed, 1 skipped, twice; no noise seen. A separate run of only those files was started
  and stopped by me: it began downloading `tests/data` again (the other session had moved it away) alongside the
  other session's regression run, so the machine was not quiet; its partial output is not counted.
- The checkout's git-ignored `docling_pdf/` binaries were not touched (`shasum` before and after the suite equal).

## B. macOS wheel at `MACOSX_DEPLOYMENT_TARGET=14.0`: pass

Scratch copy `/tmp/packaging/gate/mac-wheel-src`; the env of `wheels.yml`'s macOS arm64 step
(`MACOSX_DEPLOYMENT_TARGET=14.0`, `CMAKE_OSX_ARCHITECTURES=arm64`, `ARCHFLAGS=-arch arm64`, `BUILD_THREADS=4`).
Deviation as in run 1: `uv build --wheel` with Homebrew CPython 3.12 instead of cibuildwheel (which installs a
python.org CPython system-wide). The Homebrew interpreter tags the wheel `macosx_27_0`, so it was re-tagged with
`wheel tags --platform-tag macosx_14_0_arm64` (CI's python.org interpreters give `macosx_14_0` themselves), then
repaired with `delocate-wheel --require-archs arm64` (cibuildwheel's default repair).

- Build 201 s, rc 0; no "introduced in macOS", "unavailable" or "built for newer macOS" line in the build log.
- `docling_pdf-0.1.0-cp312-abi3-macosx_14_0_arm64.whl`, 11.27 MB; `scripts/check_no_blend2d_assertions.py`: no
  Blend2D debug assertion code.
- `vtool -show-build`: `minos 14.0` (SDK 27.2) for `_native.abi3.so`, `libdocling_pdf.dylib` and `docling-pdf`.
  `otool -L`: only `/usr/lib` and `/System` libraries plus `@loader_path`/`@rpath` `libdocling_pdf.dylib`;
  `codesign -v docling-pdf` passes.
- The test step as `pyproject.toml` (`[tool.cibuildwheel]`): a clean venv per interpreter with the wheel and the
  test-requires (`pytest>=9.0.3,<10.0.0`, `pypdf==6.21.4`), the test-sources (`tests`,
  `docs/migration/docling-parse.md`) copied to a fresh folder, `DOCLING_PDF_CLI=docling-pdf`, no
  `DOCLING_PDF_RESOURCES`, `PATH` only the venv and `/usr/bin:/bin`; the test-command verbatim. The abi3 wheel on
  **Python 3.12.15** and **3.15.0** (as CI tests it): `docling-pdf 0.1.0 (ABI 0)`, `text slice.pdf` →
  `Hello world\fRotated`, then **1429 passed, 62 skipped, 0 failed** on each (37 s). The 62 skips: 36 need `numpy`
  (not a test-require), 26 are the C/C++-only value-set rows (L247 (1)).
- Not run: the 3.11 wheel (same build, another interpreter).

## C. Containers (arm64, Rancher Desktop)

### C1. RHEL 10 system-library build (CentOS Stream 10, system qpdf 11.8): pass

Container `quay.io/centos/centos:stream10` arm64, `--memory 15g --cpus 8`, alone in the Docker VM; sources by
`docker cp` of `git archive` tarballs; removed afterwards. The steps of `checks.yml`'s `rhel10-system-deps` job: its
dnf list (CRB, EPEL); `qpdf-devel`/`qpdf-libs-11.8.0-5.el10`, `json-devel-3.11.3-2.el10_0`,
`utf8proc-devel-2.7.0-9.el10`, `cmake-3.31.8`, `gcc-c++-14.4.1`, Python 3.12.16.

- **Wheel** (`dc289fb`): `pip wheel --no-build-isolation` with `USE_SYSTEM_DEPS=ON` →
  `docling_pdf-0.1.0-cp312-abi3-linux_aarch64.whl`, installed, in-tree `docling_pdf/` removed. **Link check** (the
  job's step, verbatim): `LINK-OK` (`libqpdf`, `libjpeg`, `libopenjp2`, `liblcms2`, `libfreetype`, `libz`,
  `libloguru`, `libutf8proc` linked; no `QPDF::` symbol defined).
- **Unit tests** (`dc289fb`), `pytest -v tests/test_unit_*.py` with `DOCLING_PDF_TEST_SYSTEM_QPDF=11` and the CJK font:
  **2720 passed, 224 skipped, 0 failed** (W1b: 2734 / 224 before W4 part 2 moved the measuring tests out). Skips:
  176 CLI tests (no `DOCLING_PDF_CLI`, as in the job), 26 C/C++-only value-set rows, 12 `test_unit_damaged_pages.py`
  "qpdf < 12 does not recover a file without a trailer" (B30), **5 L338 rows** ("qpdf 11 cannot process it"), 2 CLI
  folder-permission cases (root), the two ACL tests, the Arabic fallback fixture.
- **Parse regression, at `5bc3585`'s pin (the coordinator's instruction; L354):** a fresh `git archive 5bc3585`
  (`tests/constants.py` `HF_DATASET_REVISION = 26e76467b805cfceed8d9301c250cb41030bcb11`, the format-2 revision of
  `docling-project/regression-dataset-for-docling-parse`), against the `dc289fb` wheel above (`5bc3585` changes no
  library, build or package file: `git diff dc289fb 5bc3585` touches only `tests/`, `scripts/tools/`,
  `regression.yml` and docs). The session start downloaded the dataset from Hugging Face at the pin into
  `tests/data` (8,574 files fetched, ~23 min; marker `26e76467…`; 490 regression PDFs, 4,304 parser references; its
  `manifest.json` says built from `f6556eca` at clean `1893d64`, 1,076 converted, 0 refused; no `._*` file).
  `pytest -v tests/test_regression_parse.py` with `DOCLING_PDF_TEST_SYSTEM_QPDF=11` and the CJK font:
  **9 passed, 0 failed, 0 skipped**, 52 s, `test_reference_documents_from_filenames` (the corpus) among them. Peak
  memory not measured (`docker stats` after the run: 350 MiB).
- **Native build and ctest** (extra to the job, as runs 1–2 and W1b): `dc289fb`, `CMAKE_BUILD_TYPE=Debug`, every
  system switch, Python off, C API and threaded tests, `--parallel 4`; `DOCLING_PDF_TEST_SYSTEM_QPDF=11 ctest -j1`:
  **20 passed, 1 skipped** (`page_finalization`, no `tests/data` in that tree). `c_consumer`,
  `c_consumer_comma_locale`, `sdk_conformance`: `1289 rows, 5 skipped, 0 failures` each (the L338 rows);
  `pdf_syntax`, `check_exports` and the four install tests pass.

### C2. manylinux_2_28 aarch64 wheel: pass

cibuildwheel 4.3.3 (the `uv.lock` version) on the Mac with `wheels.yml`'s Linux env for the abi3 leg
(`CIBW_BUILD="cp312-manylinux_aarch64 cp315-manylinux_aarch64"`, `CIBW_ARCHS=aarch64`, `CIBW_SKIP`,
`BUILD_THREADS=4` passed in), the container capped at `--memory 10g`; `pyproject.toml`'s `[tool.cibuildwheel]` and
`[tool.cibuildwheel.linux]` as they are (before-test, test-requires, test-sources, test-command). Scratch copy of
`dc289fb`; 400 s. cibuildwheel removed its container.

- `docling_pdf-0.1.0-cp312-abi3-manylinux_2_26_aarch64.manylinux_2_28_aarch64.whl`, 12.1 MB, after `auditwheel
  repair`; `abi3audit --strict`: `is_abi3: true`, computed 3.12, no non-abi3 symbol.
- before-test: `dnf -y install glibc-langpack-de` and the eight font packages, `Complete!`.
- Tests on **CPython 3.12.15** and (the reused abi3 wheel) **3.15**: `docling-pdf 0.1.0 (ABI 0)`, `text slice.pdf` →
  `Hello world\fRotated`, then **1427 passed, 64 skipped, 0 failed** on each. Skips: 36 `numpy`, 26 C/C++-only rows, 2
  CLI folder-permission cases (the tests run as root). The four pixel rows of W4 (364, 369, 396, 397) pass.

### C3. Offline source tarball, `--network none`: pass

- Tarball: `cmake -DOUT_DIR=/tmp/packaging/gate/srcrel -P cmake/source_release.cmake` in the clean clone at
  `dc289fb` (it needs git and network): 12 archives downloaded and checked against `cmake/vendor.cmake` (no
  mismatch), `docling-pdf-0.1.0.tar.xz`, 48.3 MB, 1,027 entries, no `._*` entry, SHA-256
  `acc442a4378e4215bfe20696f24781853e2cda99eba97ceaa6ba16adfb233ea7`, 32 s.
- Check: as the `source_release` job. A prep container (the job's dnf list, then every `python3*` package removed
  with `rpm -e --nodeps`), committed as an image; then a container with **`--network none`** (confirmed by `docker
  inspect`), `--memory 12g`, `JOBS=4`, running `.github/scripts/check_source_release.sh` (tarball and script by
  `docker cp`, as Rancher Desktop does not share `/tmp`; CI uses bind mounts). Result: no "Python is installed",
  every one of the 12 libraries configured from `vendor/` (no git clone), build passes, **ctest -j1: 20 passed,
  1 skipped** (`page_finalization`, no `tests/data` in a release), `install_consumers` passed, install passes; after
  deleting the source and build folders the installed CLI printed `docling-pdf 0.1.0 (ABI 0)` and the text of
  `slice.pdf` (`Hello world\fRotated`) with `DOCLING_PDF_RESOURCES` unset; `source release check passed`, rc 0.
- Containers and the image removed.

## D. Windows (windows-vm, arm64, MSVC): pass on the documented zlib form; one finding

Route of run 3: `utmctl` as the system account (user-account behaviour not covered), 4 CPUs, VS 2022 Build Tools,
MSVC 19.44.35230 `Hostarm64/arm64`, the warm zlib-ng 2.3.3 arm64 compat (`zlibstatic.lib`); `PROCESSOR_ARCHITECTURE=ARM64`
before `vcvarsall arm64`; Visual Studio generator `-A ARM64`, the `wheels.yml` zlib environment, threaded tests on.
Source: a slim `git archive dc289fb` (8.3 MB, SHA-256 `7b189a4b…ce69b`, checked on the VM) into a fresh source
folder; the old warm source and build folders (at `45057bf`) deleted first.

1. **First run, run 3's script unchanged: build fails** in `extlib_qpdf`'s configure: `CMake Error at
   …/extlib_qpdf-cache-Release.cmake:3 (set): Syntax error … when parsing string C:\Windows\Temp\dw/zlib/lib/zlibstatic.lib
   Invalid character escape '\W'` (MSB8066); then ctest 0 of 21 (nothing built), the install and CLI fail. Cause:
   the script passes `-DZLIB_LIBRARY=%W%/zlib/…` with `%W%` = a backslash path; since W3b commit 1 (`d16b166`)
   `cmake/extlib_qpdf_v12.cmake:100` forwards the value unquoted through `CMAKE_CACHE_ARGS
   -DZLIB_LIB_PATH:FILEPATH=${ZLIB_LIBRARY}` into an initial-cache `set()`, where `\` is an escape. In run 3
   (`45057bf`, before that forwarding) the same script built. **Class: introduced by the packaging step (W3b), but
   only with backslashes in `ZLIB_LIBRARY`/`ZLIB_INCLUDE_DIR`;** the documented form (`docs/development/index.md:73`,
   forward slashes) and CI (`C:/windows-libs/…`) are not affected; no data at risk; a configure error, not wrong
   output. Not fixed (a `file(TO_CMAKE_PATH …)` before forwarding would do it); a backlog candidate (L42, minor).
2. **Rerun with forward slashes** in the `-D` values and the environment (the documented form), fresh build folder:
   configure 0, **build 0** (10 min; no `error C`/`LNK`; warnings C4005 and the like as in run 3), **ctest -j1: 19
   passed, 2 skipped** of 21 (`page_finalization`: no `tests/data`; `c_consumer_comma_locale`: UCRT ignores
   `LC_ALL`, as in every Windows pass); `install_consumers` passed (no pkg-config on the VM: the C++ consumer only).
3. **Install** (`cmake --install --config Release`) 0: `bin\docling-pdf.exe`, `bin\docling_pdf-0.1.dll` and now,
   W3b commit 3, the Visual C++ runtime DLLs in `bin\` (`msvcp140*.dll`, `vcruntime140*.dll`, `concrt140.dll`); ARM64
   for both binaries; dependents only KERNEL32, MSVCP140, VCRUNTIME140, the UCRT (the DLL also ADVAPI32).
4. **Installed CLI** from a clean `cmd /d` (`PATH=C:\Windows\System32;C:\Windows`, no `DOCLING_PDF_RESOURCES`), in
   place and after moving the prefix: `docling-pdf 0.1.0 (ABI 0)`, `text slice.pdf` 19 bytes, the build tree's bytes.
5. **Run 3's CLI checks** (moved prefix): non-ASCII paths and output names, non-ASCII passwords (`é`, `ﬁx`; the
   wrong ones refused), binary stdout (no CR; redirected bytes equal the `-o` file) as in run 3; **`-o NUL`/`-o nul`
   now exit 20** (`invalid_argument: the output NUL is not a regular file`) for `append`, `remove-page`,
   `remove-encryption`, `info` and `text` (run 3: 12; W3a commit 3's fix holds).
- **Not run: the wheel test-command on Windows.** The route has no cibuildwheel setup (it installs python.org
  CPython system-wide, NASM, delvewheel with the toolset's CRT); building the wheel by hand under the system
  account would test a different repair. CI ran it at `dc289fb` (E): win_amd64 and win_arm64 py3.11 and win_amd64
  py3.12 passed, win_arm64 py3.12 was cancelled by a later push.
- Left on the VM: the warm folder `C:\Windows\Temp\dw` (1.59 GB: the `dc289fb` source with the bundled libraries
  built in place, the VS build, `ninja.exe`, zlib, `build.log`, `clean.bat`), as after run 3; my `gate-*` files
  removed except the cleanup script and its log; 6.69 GB free.

## E. CI on PR #513 (read once, no waiting): the current head pending; `dc289fb` green where it finished

`gh pr checks 513 --repo docling-project/docling-parse`, read once at about 21:37: the PR's head is now **`f477292`**
("docs(plans): 5d part 1 scoping; the owner's answers (L356)"), not `dc289fb`. At that read: **DCO fail** (expected,
Q165), Mergify Merge Protections pass, build-docs pass, dco_advisor pass; **every other check pending** (the 10 wheel
builds, sdist, the offline source release, `rhel10-system-deps`, `run-checks` 3.11–3.15, `run-regression`). No result
for `f477292` yet.

For `dc289fb` itself (one read of its check runs through the API): passed: the offline source release, sdist, the
wheels py3.11 on all five platforms, py3.12 `macosx_arm64`, `manylinux_aarch64`, `win_amd64`, `rhel10-system-deps`,
`run-checks` (3.11), (3.12), (3.15), `run-regression`, build-docs, Mergify, dco_advisor; **cancelled** (superseded by
the later pushes, not failed): py3.12 `manylinux_x86_64` and `win_arm64`, `run-checks` (3.13) and (3.14), and the
release-only jobs (archive attach, PyPI publish); DCO failure (Q165). No check failed on `dc289fb` apart from DCO.

## Summary

| Part | Result | Numbers |
|---|---|---|
| A macOS | pass (2 known local failures) | pytest 3091 passed / 2 failed / 30 skipped (clean clone at `dc289fb`; checkout run identical); ctest 20/1 skipped; Rust 30/30 on 1.100.1 and 1.75.0; pre-commit passed; measured 13 passed / 1 skipped |
| B macOS wheel 14.0 | pass | `minos 14.0` ×3; test-command 1429 passed / 62 skipped on 3.12 and 3.15 |
| C1 RHEL 10 | pass | unit 2720 / 224 skipped / 0 failed; parse regression at `5bc3585`'s pin `26e76467` 9 passed; native ctest 20/1 skipped, runners 5 skipped each |
| C2 manylinux aarch64 | pass | abi3audit clean; test-command 1427 passed / 64 skipped on 3.12 and 3.15 |
| C3 offline source | pass | 1,027 entries; offline ctest 20/1 skipped; installed CLI works |
| D windows-vm | pass with forward-slash zlib paths | ctest 19/2 skipped; install and CLI pass; `-o NUL` exits 20; finding: backslash `ZLIB_LIBRARY` breaks qpdf's configure (introduced in W3b, minor) |
| E CI | head `f477292` pending; `dc289fb` no failure but DCO | see E |

Failures: (1) the two `test_incremental_launcher_checks_cache_before_building` cases on macOS: pre-existing,
local-environment, reproduced on rerun; (2) the Windows backslash-path configure error: introduced (W3b commit 1),
only with a non-documented path form, reproduced by construction, passes with the documented form; (3) DCO on CI
(Q165). Nothing fixed; no expected value changed. Scratch folders under `/tmp/packaging/gate/` left in place (the
clone, the builds, the logs); no container, image or process of the gate left.
