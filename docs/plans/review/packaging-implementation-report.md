# Packaging step: implementation report

## W1

Two commits on `docling-pdf`: `dcf2bee` (the CI fixes of scoping §1.1) and the B124–B128 commit with this report.
Builds and probes are in `/tmp/packaging/w1/`.

### Commit 1, `dcf2bee`: CI fixes

| Item | Change | Proof |
|---|---|---|
| macOS 14 wheels (`app/docling_pdf_cli.cpp`) | `number_list` no longer calls `std::from_chars` for a `double` (Apple's libc++: macOS 26 and newer). The token is scanned in from_chars' decimal syntax `-?(d+.?d*\|.d+)([eE][+-]?d+)?`, then converted by an `std::istringstream` with `std::locale::classic()`; the whole token must be read. | Built with `CMAKE_OSX_DEPLOYMENT_TARGET=14.0` (the binary's `minos` is 14.0). `tests/test_unit_cli.py` passed, ctest `cli_*` 3 of 3. A side-by-side probe of the old and the new parse on 46 inputs under `de_DE.UTF-8`, see below. |
| RHEL 10 (`cmake/extlib_utf8proc.cmake`, B101) | `pkg_check_modules` without a version; the 2.7 minimum is read from `UTF8PROC_VERSION_MAJOR`/`MINOR` in `utf8proc.h`. | arm64 CentOS Stream 10 container (`utf8proc-devel-2.7.0-9.el10`, `.pc` says 2.5.0): a small CMake project including the file passes the check (header 2.7), links and runs; HEAD's file fails there; a header edited to 2.6 stops with the new message. Only this file's check, not the full configure. Container removed. |
| `run-checks`, replay test | `test_analysis_replay_raises_refused_options_and_keeps_load_failures` reads `tests/conformance/slice.pdf` instead of the dataset's `font_01.pdf`; the asserts are unchanged. | 18 of 18 in `tests/test_unit_performance_runtime.py`. |
| `checks.yml` | The native step builds the default targets (`cmake --build build-native --parallel 4`), so the `cli_*` ctests have their executables; `fail-fast: false` for `run-checks`. | A local no-Python build like the step (`/tmp/packaging/w1/build-native`, macOS, no deployment target): all targets build, ctest 19 of 19 (with commit 2, under `-j8`). |

**The parse difference.** The probe agrees with `from_chars` on every input except `inf`, `infinity`, `nan` (any
case) and subnormal values (below about 2.2e-308, e.g. `4.9e-324`): these were read and are now "not a number"
(status 20). Every number option already refused `inf` and `nan` (the library's finite checks, the cutoff's
[0, 1]), so only their message changes. A subnormal was accepted where an option takes 0 or more
(`--min-visible-clip-extent`, `--min-stroke-width`, a crop coordinate); now refused. Hex, a leading space or `+`, a
bare `.`, `1e` and `1e+` are refused as before. Four of these cases are new rows of `test_syntax_errors`.

### `slice.tsv:394` (the rotated page's pixel): not changed, for the owner

Row: `slice.pdf pixel 2 - crop=690:530:760:560 12 21`, expected `14 14 14 255` ± 2. The pixel is the top edge of the
rotated "R" of the non-embedded Helvetica, so its value is the substitute face's coverage.

| Where | docling-pdf | 7.28.0 (PyPI) |
|---|---|---|
| macOS (the resolver takes `/System/Library/Fonts/Helvetica.ttc`) | 14 14 14 255 | 14 14 14 255 (same pixel of the scale-1 page) |
| Ubuntu noble arm64 container, CI's font packages (the CI wheel of run 49238446283, py3.12 aarch64) | 0 0 0 255 | 0 0 0 255 |
| the same container with macOS's Arial added and Liberation, FreeFont and URW hidden (as Windows' `arial.ttf`) | 0 0 0 255 | equal to docling-pdf |

CI x86-64 gives 0 0 0 255. In each environment docling-pdf's crop equals 7.28.0's scale-1 page pixel for pixel over
the crop, so this is the font, not a regression.

After L335 (move the probe), I searched all 2,100 pixels of the crop under the three faces. **No inked pixel agrees
within 4 across the three** (macOS and Linux agree only at (14,26), 26 and 24, which Arial gives 67). Pixels white
under all three faces exist inside the glyph's box, the R's counter: (16,24) is the middle of a white 2 × 3 block
under every face, with ink at x 14 and x 17. The proposed row is
`slice.pdf pixel 2 - crop=690:530:760:560 16 24 255 255 255 255 2`. The edit was blocked by the session's
permission check (a reference-row change), so it is **not in commit 2**; the host or the owner applies it. Note: a
white pixel passes whether or not the word is drawn, so the row would then prove only that the rotated crop renders
(row 393 still checks its size); no single pixel can prove the word's ink under every substitute at this scale.

### Commit 2: B124–B128

- **B124** `CMakeLists.txt`: `RESOURCE_LOCK dpdf-write-row` on `c_consumer`, `c_consumer_comma_locale`,
  `sdk_conformance`. Under `ctest -j8` the three ran one after another; 19 of 19 passed.
- **B125** `app/docling_pdf_cli.cpp` `batch_inputs`: in the `--recursive` walk, a directory that cannot be opened
  (not a link) is reported as `docling-pdf: io: cannot read the folder: <reason> (<path>)`, its recursion is
  disabled, and the walk goes on. A folder argument that cannot be read still stops the batch. The exit status is the
  first skipped sub-folder's, else the first failed file's (help text and `docs/usage/cli.md` say so). Test
  `test_batch_unreadable_sub_folder_skipped` (`chmod 0`, skips as root or off POSIX).
- **B126** `page --help`'s map now has `char_cells, word_cells -> char_cells, word_cells` as its own line (was a
  parenthesis), so its old names line up with the table in `docs/migration/docling-parse.md` (the README has no copy;
  the guide holds it). Test `test_page_help_names_match_migration_table` compares the old names row by row (19 rows)
  and the "new" row's fields. A one-line comment at `split_append`'s value-option set says an optional-value option
  would need its own rule.
- **B127** (Q163) `src/engine/docling_editor.h`: `writer.setDeterministicID(true)` in the unencrypted branch;
  encrypted output keeps qpdf's clock-based `/ID` (qpdf refuses the two together). Test
  `test_unencrypted_output_is_reproducible` (two edits 1.1 s apart give the same bytes). **No expected value
  changes:** every row and test that hashes written files drops the trailer `/ID` first (`tests/conformance`
  `digest`/`write_path` rows in the Python, C, comma-locale C and C++ runners, `tests/test_unit_cli.py`'s `digest`,
  `tests/test_regression_locale_safety.py`'s `/ID` regex), and the `/ID` keeps its length. The parser's internal
  one-page copy (`document.h`) is not editor output and is unchanged.
- **B128** `src/parse/pdf_decoders/document.h`: for the password category the load error is qpdf's
  `getMessageDetail()` ("invalid password"), not `what()` with "parsing of 1 from bytesio: "; the other categories
  keep `what()`. The log line keeps `what()`. Tests: the old text was only in `docs/usage/cli.md`'s example (updated);
  `tests/test_unit_load_failure_reason.py` now asserts the message equals `invalid password`.

### Commands and results (commit 2's tree)

- Builds: `/tmp/packaging/w1/build` (Release, Python on, C API and threaded tests, `CMAKE_OSX_DEPLOYMENT_TARGET=14.0`;
  `sdk_conformance` does not compile there, see the backlog item) and `/tmp/packaging/w1/build-native` (the CI native
  step's configure). Package copy `/tmp/packaging/w1/pkg` (`pkg.sh`, as in earlier steps); the in-tree
  `docling_pdf/` was not touched.
- pytest with `DOCLING_PDF_RESOURCES`, `PYTHONPATH=/tmp/packaging/w1/pkg`, `--import-mode=append`,
  `DOCLING_PDF_CLI=/tmp/packaging/w1/build/docling-pdf`: `tests/test_unit_cli.py` 178 passed;
  `test_unit_python_editor.py`, `test_unit_load_failure_reason.py`, `test_unit_native_editor.py`,
  `test_unit_pdf_editor*.py` 227 passed; `test_unit_native_conformance.py` and `test_regression_locale_safety.py`
  1305 passed, 26 skipped.
- ctest in `build-native`, `-j8`: 19 of 19. Rust (`cargo test`, stable, against `build-native`): 30 passed.
- `uv run pre-commit run --files <changed files>`: passed (ruff reformatted two test files once).

### Proposed backlog items (L42)

- `tests/cpp/test_sdk_conformance.cpp:85` also calls `std::from_chars` for a `double`, so the C++ runner does not
  compile for a macOS target below 26 (seen at 14.0). The wheels do not build it; a native macOS release build with
  tests would.

### Hand-over to W2

- HEAD is commit 2; nothing pushed by W1. Row 394 waits for the host or the owner (above).
- `build-native` is a ready no-Python configure for the install-tree work (`cmake --install` runs in ctest's
  `cli_install`).
- Build tests at macOS 14.0 only without `sdk_conformance` until the backlog item is fixed.

## W2

Three commits on `docling-pdf`: `4bf8f98` (the library name, GNUInstallDirs, the run path, the resource path),
`384ef36` (the CMake package, pkg-config, licences, consumer tests) and the commit with the Python default flip, the
docs and this report. Builds and probes are in `/tmp/packaging/w2/`.

### Commit 1, `4bf8f98`

- `CMakeLists.txt`: `include(GNUInstallDirs)`; the native install (Python OFF) uses `BINDIR`, `LIBDIR`,
  `INCLUDEDIR`, `DATADIR`. `VERSION 0.1.0`, `SOVERSION 0.1` (major only from 1.0.0, in a comment); on Windows
  `RUNTIME_OUTPUT_NAME docling_pdf-0.1`, the import library stays `docling_pdf.lib`. The CLI's run path is
  `file(RELATIVE_PATH)` from `BINDIR` to `LIBDIR` (`$ORIGIN/../lib64` on CentOS Stream 10). The wheels are
  unchanged: unversioned library, `pdf_resources` beside it.
- **`pdf_resources` (Q164)** goes to `<datadir>/docling-pdf/pdf_resources`. `src/resources.h` adds one last lookup:
  after the setter, `DOCLING_PDF_RESOURCES` and the folder beside the library, it tries
  `<library folder>/../share/docling-pdf/pdf_resources` when the folder beside it is missing. Nothing comes from
  CMake at run time. `lib`, `lib64` and Windows' `bin` are one level below the prefix, so the one relative path
  works for all three. **A two-level `LIBDIR`** (`lib/<triplet>`) or another `DATADIR`: CMake computes the relative
  path from the library's install folder to `<datadir>/docling-pdf` at configure time. If that path is not
  `../share/docling-pdf`, it installs `pdf_resources` beside the library, the earlier lookup, and prints a status
  line. `exists` uses its `error_code` form, so an unreadable folder counts as missing and nothing throws. When no
  folder is found, the error still names the folder beside the library (unchanged).
- The CLI's Windows comment names both DLL names. **libm for `c_consumer` on Linux** (the host's extra item): it
  calls `fmin` and `fmax`, and the unoptimised CI build did not link.

### Commit 2, `384ef36`

- **CMake package** `<libdir>/cmake/DoclingPdf`: `DoclingPdf::docling_pdf` and `DoclingPdf::sdk` (`EXPORT_NAME sdk`,
  `cxx_std_20`), a one-line config file and `SameMinorVersion`. The shared library's private links are not
  exported.
- **pkg-config** `cmake/docling-pdf.pc.in` becomes `<libdir>/pkgconfig/docling-pdf.pc`. It is relocatable:
  `prefix=${pcfiledir}/<relative path>`, computed at configure time, so a two-level `LIBDIR` works too. It has
  `-L${libdir} -ldocling_pdf`, `-I${includedir}`, and a comment that the SDK needs `-std=c++20`.
- **Licences** in `<datadir>/doc/docling-pdf/`: `LICENSE`, `licenses.md`, and in `licenses/<library>/` the licence
  files of qpdf (with `NOTICE.md`), Blend2D, AsmJit, FreeType (`LICENSE.TXT`, `FTL.TXT`, `GPLv2.TXT`),
  libjpeg-turbo (with `README.ijg`), OpenJPEG, Little CMS, utf8proc, UTF8-CPP, nlohmann/json, loguru and cxxopts.
  A library linked from the system installs none (`if(TARGET extlib_*)`, or an empty FetchContent folder).
- **Tests** on the `cli_install` fixture. `cli_installed_override`: a missing `DOCLING_PDF_RESOURCES` folder is the
  one reported. `install_consumers` runs `tests/install/check_install.cmake`, which checks the licence files and the
  assets. It builds `tests/install/` against the prefix: a C++ consumer through `find_package(DoclingPdf 0.1)` and a
  C99 consumer through `pkg_check_modules(IMPORTED_TARGET docling-pdf)` (skipped with a message if there is no
  pkg-config). Both run with `DOCLING_PDF_RESOURCES` unset and must print `0.1.0 5` for `pages.pdf`. The script
  then checks the name each consumer records: `otool -L` on macOS, `readelf -d` NEEDED and the library's SONAME on
  Linux (readelf is required), and `docling_pdf-0.1.dll` in `bin/` on Windows.

### Commit 3

- `DOCLING_PDF_BUILD_PYTHON` defaults to `OFF`; `local_build.py` passes `ON`. Every wheel and editable build goes
  through it: `setup.py`'s `build_py`, so `uv sync`, `uv build`, `pip wheel`, cibuildwheel in `wheels.yml`, and
  `checks.yml`, `regression.yml` and the benchmark script. `pyproject.toml` has no CMake settings (setuptools). The
  only direct configures (`checks.yml`'s native step and the docs) already pass `OFF`. `tests/README.md`'s Blend2D
  configure now skips Python, which it does not need.
- Docs: `getting_started/installation.md` (the tree, lib64, the per-minor name; its packaging marker removed),
  `development/building.md` (the option's default; marker removed), `usage/c.md` (pkg-config), `usage/cpp.md`
  (`find_package`), `usage/cli.md`, `usage/rust.md`, `stability.md` ("guards"; marker removed), `licenses.md` (where
  the licence files go), `api/spec.md` §1.7 (the lookup order). The README has no native-install lines, so it is
  unchanged.

### Checks

- **macOS arm64**, `/tmp/packaging/w2/native` (Release, Python OFF, threaded tests): `ctest` serially, 21 of 21 at
  each commit's tree. Install names: `@rpath/libdocling_pdf.0.1.dylib`, the CLI's `LC_RPATH` is
  `@loader_path/../lib`. Installed into `/tmp/packaging/w2/prefix`, then moved:
  - the moved CLI's `text` with `DOCLING_PDF_RESOURCES` unset gives the same bytes;
  - `check_install.cmake` run against the moved prefix passes, so `find_package` and pkg-config are relocatable;
  - `DOCLING_PDF_RESOURCES=/nope` gives exit 4 naming `/nope`;
  - with `share/docling-pdf` renamed away, exit 4 naming `<prefix>/lib/pdf_resources`.
- A fresh configure with no options gives `DOCLING_PDF_BUILD_PYTHON=OFF` and does not look for Python.
- **Wheel** (`uv build --wheel` on a copy of the tree, CPython 3.15): `_native`, an unversioned
  `libdocling_pdf.dylib` (install name `@rpath/libdocling_pdf.dylib`), `docling-pdf` and `pdf_resources` in
  `docling_pdf/`. In a fresh venv `import docling_pdf._native` works, and so does the console script's `text`.
- **Editable** (`uv pip install -e` of the copy, CPython 3.12): it builds `_native.cpython-312-darwin.so` in the
  copy, which imports.
- **CentOS Stream 10 arm64** (`docker run --memory 12g`, container removed), Release with
  `-DDOCLING_PDF_BUILD_PYTHON=OFF` at commit 2:
  - `CMAKE_INSTALL_LIBDIR=lib64`; ctest 21 of 21 (`page_finalization` skipped, no dataset), including
    `c_consumer` and `c_consumer_comma_locale`;
  - `SONAME libdocling_pdf.so.0.1`, the CLI's `NEEDED libdocling_pdf.so.0.1` and `RPATH $ORIGIN/../lib64`, the
    `.pc`'s `libdir=${prefix}/lib64`;
  - the moved prefix: the same `text` bytes, the consumers pass, and the override is reported.
  - The final tree, configured with only `-DDOCLING_PDF_BUILD_THREADED_TESTS=ON` and no build type (like CI's
    native step): `DOCLING_PDF_BUILD_PYTHON=OFF` by default, no Python lookup, ctest 21 of 21, `c_consumer` links
    (`NEEDED libm.so.6`) and passes, and so does `c_consumer_comma_locale`.
- `uv run pre-commit run --files <changed>` passed for each commit.

### Deviations and choices

- `install(TARGETS docling_pdf …)` moved below the SDK target, so one export set holds both.
- The pkg-config consumer is built by CMake's `pkg_check_modules`, not by a hand-written `cc` line, so it also works
  with MSVC. It uses the `.pc`'s `-L`/`-l` the same way.
- Item 5 follows Q164, not the scoping's "beside the library".

### Proposed backlog items (L42)

- The vendored PDFium JBIG2 decoder (`src/third_party/pdfium_jbig2`) says "found in the LICENSE file", but the tree
  has no such file, so the install cannot ship it. Add PDFium's `LICENSE` to the folder (`docs/licenses.md` says
  so for now).
- When no asset folder is found, the message names only the folder beside the library (`<prefix>/lib/pdf_resources`
  in a native install, where it belongs in `share/`). It could name both places.
- `docs/licenses.md` is not in the sdist (`MANIFEST.in`), so a native install from an sdist would fail at its
  `install(FILES)`. The source release (W3) packs its own file list.

### Hand-over to W3

- HEAD is commit 3; W2 pushed nothing.
- Archives: pass `-DCMAKE_INSTALL_LIBDIR=lib` for one layout. The tree is then
  `bin/ include/ lib/{libdocling_pdf*, cmake/DoclingPdf, pkgconfig} share/{docling-pdf/pdf_resources,
  doc/docling-pdf}`, and on Windows `bin/docling_pdf-0.1.dll`.
- The source release must carry `docs/licenses.md`, `LICENSE`, `cmake/docling-pdf.pc.in` and `tests/install/`.
- `install_consumers` needs pkg-config and, on Linux, readelf (binutils) on the runner.
- The Windows install (the DLL name, `bin/../share` lookup, the consumers under MSVC) is not run anywhere yet.

## W1b

Two commits on `docling-pdf`: `af43dcd` (the code fixes of `review/packaging-local-routes.md` run 2, items 1–3, with
item 1 at the cause by L340) and the commit with the L338 skips, the test-isolation fix and this report. Builds and
probes are in `/tmp/packaging/w1b/`.

### Commit 1, `af43dcd`: code fixes, no expected value changes

- **Comma decimals (item 1, L340, closes B152)** `src/capi/pdf_syntax.h`: `dpdf_syntax::dictionary()` runs inside
  `utils::numeric::c_numeric_locale_scope`, so the JSON library never sees the process's comma locale. Instead of the
  digits-only check of the run-2 draft (not needed with the guard: the raw text keeps `.`). The guard is in
  `dictionary()`, not in its caller `pdf_dictionary()` (`src/capi/docling_pdf.cpp`): it is the only JSON input parse
  in `src/capi/` (`sax_parse`; no `json::parse` there), it covers both its callers (`pdf_dictionary()` for
  `set_viewer_preferences` and `add_annotation`, and the `pdf_syntax` test, which calls it directly under
  `de_DE`), and the writer after it formats numbers without the locale.
- **`check_exports` (item 2)** `tests/c/check_exports.cmake`: `nm -D --defined-only --extern-only`.
- **Hyperlink index (item 3)** `src/parse/pdf_decoders/document.h`: after `fixCopiedAnnotations`, the copy's
  non-dictionary `/Annots` entries are erased (back to front), as qpdf 12.4 does. A no-op with the bundled qpdf.

### Commit 2: the L338 skips, `test_qpdf11_exception`

- One condition, the same in the three runners (`_skip_what_qpdf11_cannot` in
  `tests/test_unit_native_conformance.py`, `qpdf11_cannot` in `tests/c/c_consumer.c` and
  `tests/cpp/test_sdk_conformance.cpp`): with `DOCLING_PDF_TEST_SYSTEM_QPDF=11`, a row on `damaged_page.pdf`
  without `strict=1` (no recovery without a trailer) or on `docinfo_damaged.pdf` with `strict=1` (no page-tree
  `/Resources` repair warning). It skips exactly `slice.tsv` 94 and `editor.tsv` 18, 20, 37, 38; `editor.tsv` 19
  (the strict open of `damaged_page.pdf`, expects `damaged`) and `docinfo.tsv` 32 still run. C and C++ print each as
  `skip line N (file verb): qpdf 11 cannot process it (L338)` and the summary counts them (`1289 rows, 5 skipped, 0
  failures`); Python reports them as pytest skips. Row 94 is B30's case: Python already skipped it in
  `_contract_row`; the new check now skips it first, the old one stays.
- `test_qpdf11_exception` (item 5): `monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)` first.

### Commands and results

- **macOS arm64** (bundled libraries), `/tmp/packaging/w1b/build`: Release, `DOCLING_PDF_BUILD_PYTHON=ON`, C API,
  threaded tests. The package copy `/tmp/packaging/w1b/pkg` (W1's `pkg.sh`); pytest through `.venv/bin/pytest
  --import-mode=append` with `PYTHONPATH` on the copy.
  - Commit 1: ctest `-j1` 17 of 17 (`c_consumer` and its comma-locale run `1289 rows, 0 failures`, `sdk_conformance`
    `1289 rows + closed, 0 failures`, `pdf_syntax` 29 cases, `check_exports` 208 and 0 other); Rust `cargo test`
    (stable) 30 passed; the conformance, locale-safety and editor tests 1521 passed, 26 skipped; the whole unit
    suite with the digits-only draft, 2939 passed, 29 skipped, 3 failed (below).
  - Commit 2, variable unset: ctest 17 of 17, each runner `0 skipped`; the Python tests above plus
    `test_unit_groundtruth_page.py` 1613 passed, 26 skipped (the same 26). With the variable set (a check of the
    condition): the runners skip exactly the five rows and pass; Python 5 more skips.
- **CentOS Stream 10 arm64** (`docker run --memory 12g --cpus 4`, system `qpdf-devel-11.8.0-5.el10` and
  `json-devel-3.11.3-2.el10_0`; the tree by `docker cp`; the container is removed). The native build of run 1 §2
  (`CMAKE_BUILD_TYPE=Debug`, every system switch, Python off, `--parallel 2`), ctest `-j1`:
  - Commit 1: 18 of 21 pass, among them `pdf_syntax` (29 cases under `de_DE`) and `check_exports` (208, 0 other).
    `c_consumer`, `c_consumer_comma_locale` and `sdk_conformance` fail only rows 94, 18, 20, 37, 38 (the L338 rows);
    rows 587 and 592 and the comma-locale row 159 (`add_annotation` with `/Rect [10 10 20.5 20]`) pass.
  - Commit 2, `DOCLING_PDF_TEST_SYSTEM_QPDF=11`: 21 of 21; each runner `5 skipped, 0 failures`.
  - The job's steps (run 1 §2.2) on commit 2: the wheel with `USE_SYSTEM_DEPS=ON`, the link check passes, `pytest
    tests/test_unit_*.py` with `DOCLING_PDF_TEST_SYSTEM_QPDF=11` and the CJK font: **2734 passed, 224 skipped, 0
    failed** (run 1: 8 failed). The new skips are the five L338 rows.
- `uv run pre-commit run --files <changed>` passed for each commit (ruff moved one comment; `test_conformance_row`
  calls a helper that skips, to stay under the complexity limit).

### Deviations and notes

- Item 1 by L340, not the run-2 draft; the guard sits in `dictionary()` (see commit 1).
- The C and C++ runners also skip row 94 (L338's "as B30's parser skip"), or ctest would stay red on qpdf 11.
- The three failures of the whole macOS unit suite are of the local setup, not of the change:
  `test_unit_performance_report.py`'s two cache-compatibility launcher cases (the test cache's `Python_EXECUTABLE`)
  and `test_assets_beside_the_native_module` (its child process starts in the repo root and imports the in-tree
  `docling_pdf/`, whose `_native` is an older local build). The same `python -m pytest` from the repo root imports
  that in-tree package for every test, so W1's `pytest` entry point is the one to use with a package copy.
- A tarball made on macOS carries `._*` files; in `pdf_resources` they stop every parser on Linux (`no FontName
  found in …/._Courier-Bold.afm`). Pack with `COPYFILE_DISABLE=1` or delete `._*` after unpacking.

### Proposed backlog items (L42)

- The RHEL job runs pytest only. A ctest against the system qpdf must set `DOCLING_PDF_TEST_SYSTEM_QPDF=11` itself;
  CMake does not set it from `DOCLING_PDF_SYSTEM_QPDF`.
- The Rust runner (`rust/docling-pdf/tests/conformance.rs`) has no L338 skip of the editor rows; it runs against no
  system qpdf today.

### Hand-over to W3

- HEAD is commit 2; W1b pushed nothing. The RHEL job's pytest and a serial ctest are green on CentOS Stream 10 with
  the system libraries.

## W3a

Three commits: the stable-ABI wheels (Q160), the wheel test step (Q161), `-o NUL` on Windows (L299, L341 (3)).
Builds in `/tmp/packaging/w3a/`.

### Commit 1, `3f79cb2`: one `cp312-abi3` wheel and one 3.11 wheel per platform

- `CMakeLists.txt`: with CPython 3.12 or newer, `_native` is nanobind's stable-ABI module (`STABLE_ABI`, linked
  mode, not split mode): `_native.abi3.so`, `_native.pyd` on Windows. `Development.SABIModule` is required then, so no
  build falls back silently to a per-version module under an abi3 tag. `setup.py` tags such a wheel `cp312-abi3`
  (`bdist_wheel` `py_limited_api`); 3.11 and free-threaded builds keep their own tag. `local_build.py` removes an
  installed `_native.*` of another version or ABI first (it would win the import).
- **Bug found and fixed (introduced by the 3c limited-API branch, never shipped):** the limited-API `is_finalizing()`
  (Python before 3.13, so the abi3 module on every version) called `sys.is_finalizing()` with an exception pending and
  then cleared the error. An object freed while an exception propagated (`PdfEditor(...).update_form_field_values(...)`
  on a temporary) gave `SystemError: error return without exception set`: 4 conformance rows (`editor330`,
  `editor4f` 359–361) and `test_fill_form_rejects_what_it_cannot_set`, abi3 only. Now the pending exception is kept
  across the call (`PyErr_Fetch`/`PyErr_Restore`). The scoping's probe saw these rows fail as `SystemError` and put it
  down to its layout; this was the cause.
- `wheels.yml`: the matrix is {3.11, 3.12} × 5 platforms = 10 wheels; each job checks the wheel's tag and the
  module's suffix. cibuildwheel 4.3 runs `abi3audit --strict` on abi3 wheels by default.
- macOS arm64 (`uv build --wheel`, `MACOSX_DEPLOYMENT_TARGET=14.0`, Homebrew CPython): the abi3 wheel imports on 3.12
  and 3.15, the 3.11 wheel on 3.11. `test_unit_native_conformance.py`, `test_unit_pdf_editor.py`, `test_unit_cli.py`,
  `test_unit_cli_entry_point.py`: 1556 passed, 62 skipped on each, as HEAD's per-version 3.15 wheel. `abi3audit
  --strict --assume-minimum-abi3 3.12`: no violation. The stub from the abi3 module under 3.15 equals the committed one.
- Sizes: `_native.abi3.so` 616,336 bytes, `_native.cpython-315-darwin.so` 616,160, `_native.cpython-311-darwin.so`
  632,336; the wheels about 11.28 MB each. Speed on 3.15: the conformance file 13.0–13.3 s with either module; a
  binding-heavy loop (three regression PDFs, char and word cells and page text, best of 5) 0.336 and 0.339 s (abi3)
  against 0.331 and 0.327 s (per version), about 2–3 % slower.

### Commit 2, `889189e`: the wheel test step

- `pyproject.toml` `[tool.cibuildwheel]`: after the repair each wheel is installed in a clean venv; from a copy of
  `tests/` and `docs/migration/docling-parse.md` (`test-sources`, so the installed package is imported, not the
  checkout's), with no `DOCLING_PDF_RESOURCES`: `docling-pdf --version`, `docling-pdf text tests/conformance/slice.pdf`,
  then `test_unit_cli.py`, `test_unit_cli_entry_point.py`, `test_unit_native_conformance.py` (scoping §5.3) with
  `pytest` and `pypdf`. The abi3 job builds once and tests on 3.12 and 3.15 (cibuildwheel reuses the abi3 wheel).
- macOS now uses cibuildwheel's own `delocate-wheel` repair, so its tests see the repaired wheel; the re-tag is gone
  (cibuildwheel already wrote `macosx_14_0`).
- Windows (§6.1, smallest form, in scope because the tested wheel should carry the right runtime): delvewheel gets
  `--add-path` to the newest Visual Studio's `VC\Redist\MSVC\14.*\<arch>\Microsoft.VC*.CRT` (found with `vswhere`), so it
  vendors the toolset's own `MSVCP140.dll`, not the runner's older system copy (14.40 against toolset 14.52).
- `tests/conftest.py` imports the dataset helpers (huggingface_hub) only when the selection needs the dataset.
- Emulated on macOS (clean venvs, the copied tests, the exact command): 1435 passed, 62 skipped on the 3.11 wheel and
  on the abi3 wheel under 3.12 and 3.15; no CLI test skipped (the 62: numpy not installed, and the C/C++-only rows).
- **Deviation:** `DOCLING_PDF_CLI` is the bare name `docling-pdf` (`test-environment`), which resolves to the venv's
  console script, first on PATH; a full path cannot be computed before the wheel is installed, the same on every
  platform.

### Commit 3: `-o NUL` on Windows

- `app/cli/output.h` `is_special_output()`: an existing output that is not a regular file, and on Windows a final
  component `NUL` in any case (`fs::exists()` is false for it, L299). Used by the reads' `FileSink` and the edits'
  `get_edit_output()`, so both refuse with status 20 before any file is created.
- `tests/test_unit_cli.py::test_output_not_a_regular_file`: the `os.devnull` asserts (and `NUL` upper case on
  Windows) for `info`, `text` and the three edits run before and outside the FIFO part, which still needs `mkfifo`.
- macOS: `test_unit_cli.py` 178 passed with the rebuilt CLI. The Windows path runs first in CI's wheel test step.

### For CI to confirm (not run locally)

- Every wheel job's test step, on `win_amd64`, `win_arm64` (the first Windows test run of the CLI and the bindings),
  both manylinux and macOS arm64; abi3audit on the abi3 wheels; the macOS delocate inside cibuildwheel.
- The delvewheel log: the vendored `msvcp140` version and whether the "newer platform toolset" warning is gone (the
  redistributable folder's version may still be below the toolset's minor).
- That the test requirements install on `win_arm64` for 3.11 and 3.15 without a source build.

### Proposed backlog items (L42)

- numpy is not in the test requirements, so 62 conformance checks skip in the wheel test step (also in a venv without
  the dev group).
- `wheels.yml`'s dead macOS x86_64 step still re-tags and uses `CIBW_PROJECT_REQUIRES_PYTHON`.
- A free-threaded local build on 3.12+ asks for `Development.SABIModule` though nanobind then drops `STABLE_ABI`.

### Hand-over to W3b

- HEAD is commit 3; W3a pushed nothing (the host pushed commits 1 and 2). The release archives and the offline source
  release are W3b's; the source release must carry `pyproject.toml`'s `[tool.cibuildwheel]` and `tests/`.

## W3b

Three commits: the Ninja and zlib build fixes with the RHEL job's step split (L341 (1), (2); L343 (1)(a)), the
offline source release (scoping §3.2 (A), L288 (1)), the GitHub release archives (scoping §4, L288 (2)). Builds in
`/tmp/packaging/w3b/`.

### Commit 1, `d16b166` (pushed by the host)

- Every `ExternalProject_Add` that produces a library declares it in `BUILD_BYPRODUCTS` (freetype, jpeg, openjpeg,
  lcms2 in both branches, qpdf, utf8proc; the header-only ones produce none). `extlib_jpeg.cmake`'s library name
  moved above the call.
- `extlib_qpdf_v12.cmake`: `find_package(ZLIB REQUIRED)`, and qpdf's own configure gets `ZLIB_H_PATH` /
  `ZLIB_LIB_PATH` (as `CMAKE_CACHE_ARGS`, so a `debug;optimized` list stays one value). qpdf uses them when it finds
  no `zlib.pc` (Windows); where pkg-config finds a `zlib.pc`, that one still wins.
- `rhel10-system-deps`: "Unit tests" and "Parse regression" are separate steps, each with its environment.
- Checked: Ninja from scratch on macOS arm64 (ctest 21/21) and in CentOS Stream 10 arm64 (bundled libraries; ctest 20
  passed, `page_finalization` skipped, no dataset); a second Ninja run has no work to do. CentOS needs `crb` enabled
  for `ninja-build`.

### Commit 2, `f21af89`: the offline source release

- `cmake/vendor.cmake` holds the 12 pins in one place (GitHub repository, tag or commit, SHA-256 of GitHub's archive of
  it); the pin comments moved with them. `dpdf_source(<name> <var>)` gives each `extlib_*.cmake` (ExternalProject and
  FetchContent) `URL vendor/<name>-<ref>.tar.gz URL_HASH SHA256=… DOWNLOAD_EXTRACT_TIMESTAMP TRUE` when that file
  exists (the archive's equal file times keep lcms2's autotools from regenerating), else the git clone as before.
- `cmake [-DOUT_DIR=<dir>] -P cmake/source_release.cmake` (network and git): downloads the archives, checks each
  against the recorded SHA-256, and packs `git ls-files` of `CMakeLists.txt LICENSE README.md CHANGELOG.md
  pyproject.toml docs/licenses.md cmake include src app tests docling_pdf/pdf_resources` plus `vendor/` (the archives
  unmodified) into `docling-pdf-<version>.tar.xz`: 1,021 entries, 48.3 MB (the archives are 45.5 MB).
- `wheels.yml` job `source_release` (so `ci.yml` runs it on every PR push and `release.yml` on a release): builds the
  tarball, then runs `.github/scripts/check_source_release.sh` in CentOS Stream 10 x86-64 with `--network none` and
  Python removed: configure (Release, threaded tests), build, ctest serially, install, delete the source and build
  folders, then the installed CLI's `--version` and `text slice.pdf` with `DOCLING_PDF_RESOURCES` unset. Artifact
  `release-archives-source`. The PyPI job now downloads only `python-package-distributions-*`.
- Checked: the tarball built on macOS. In CentOS Stream 10 arm64 (`--network none`, `--memory 12g`, Python
  removed with `rpm -e --nodeps`, only `gcc-c++ make cmake zlib-devel` plus fonts and `glibc-langpack-de`): all 12
  libraries come from `vendor/`; ctest 20 passed, `page_finalization` skipped; `install_consumers` passed (pkgconf
  and binutils come with the toolchain); the installed CLI prints `docling-pdf 0.1.0 (ABI 0)` and the text. A fresh
  macOS build without `vendor/` (git clones) passes ctest.

### Commit 3: the release archives

- In `wheels.yml`'s `build_wheels`, on the 3.12 leg of each of the five platforms, after the wheels:
  `.github/scripts/build_release_archive.sh <platform> <format>` (configure Release with
  `-DCMAKE_INSTALL_LIBDIR=lib` and `CMAKE_ARGS`, build, `cmake --install`, pack with `cmake -E tar`) gives
  `docling-pdf-<v>-{linux-x86_64,linux-aarch64,macos-arm64}.tar.xz` / `-{windows-x64,windows-arm64}.zip`. Linux builds
  in `manylinux_2_28` (glibc 2.28), macOS with `MACOSX_DEPLOYMENT_TARGET=14.0`, Windows in the wheels' environment
  (Visual Studio, zlib-ng static, NASM). `.github/scripts/check_release_archive.sh` unpacks it elsewhere and runs
  `--version` and `text slice.pdf` with no resource override; on Linux in a plain `ubuntu:24.04` container with
  `--network none`. Artifacts `release-archives-<platform_id>`.
- `CMakeLists.txt`: with MSVC, the native install also puts the Visual C++ runtime DLLs into `bin/`
  (`InstallRequiredSystemLibraries`), as scoping §4 asks for the Windows archives.
- New job `publish-release-archives` (only with `publish` on a tag, like the PyPI job): downloads
  `release-archives-*`, writes `SHA256SUMS`, `gh release upload`s them. Pull requests build and check, publish nothing.
- Docs: `getting_started/installation.md` (the source release builds with no git or network),
  `usage/cli.md` (the per-platform archives), `development/releasing.md` (what the release adds),
  `development/building.md` (pins in `cmake/vendor.cmake`, in commit 2).
- Checked locally: the macOS arm64 archive (5.3 MB; `minos 14.0`, symlinks kept) passes the check script from an
  `env -i` environment; the Linux aarch64 archive built in `manylinux_2_28_aarch64` (5.9 MB, newest symbol
  `GLIBC_2.17`) passes `--version` and `text` in an offline `ubuntu:24.04` container (copied in with `docker cp`; the
  script's bind mount is CI's).

### Deviations and choices

- "Checks or records the SHA-256": the script checks; on a mismatch (for example after a pin change) it stops and
  prints the archive's SHA-256 to record in `cmake/vendor.cmake`. It does not edit tracked files itself.
- The offline container also gets the system fonts and the German locale: without them 15 render rows (`slice.pdf`
  and `content.pdf` pixels) fail in `c_consumer` and `sdk_conformance`, and the locale tests skip. The build itself
  needs only the four packages. `xz` is not needed: `cmake -E tar` unpacks the tarball.
- The tests need `-DDOCLING_PDF_BUILD_THREADED_TESTS=ON`; a plain configure registers none.
- No build provenance attestations (scoping §4 names them): smallest form; backlog.
- The archives are built in the wheel jobs (their environment is already set up), not in a separate matrix.

### For CI to confirm (not run locally)

- `source_release` on x86-64 (the docker `prep` image, the bind mounts, the offline build).
- The archive steps on manylinux x86_64, Windows x64 and arm64 (the first archive builds there: the zip, Git's `sh`
  finding `docling-pdf.exe`, the runtime DLLs in `bin/`); a machine without the Visual C++ runtime is still not
  covered (the runners have it installed).
- Commit 1's zlib path on Windows: qpdf now links the same `zlibstatic.lib` as the top level.
- The `publish-release-archives` job runs only at a release.

### Proposed backlog items (L42)

- The font loader stops at any unreadable `.afm` in `pdf_resources/fonts`: a copy made with macOS `tar` adds
  AppleDouble `._*.afm` files and every parser create fails (`no FontName found in …/._Courier-Bold.afm`, 8 ctests).
  It could skip files starting with `._` or only warn. The source release has none (`cmake -E tar`).
- `EXTERNALS_PREFIX_PATH` defaults to `<source>/externals`, so every build folder of one checkout installs the bundled
  libraries into the same folder (concurrent builds can overwrite each other's; the editable build does too).
- Build provenance attestations and Sigstore signatures for the archives and the source release.
- GitHub does not formally guarantee byte-stable archives; if one changes, the release script stops (the recorded
  SHA-256 catches it).

### Hand-over to the gate

- HEAD is commit 3; W3b pushed nothing (the host pushed commit 1). Commits 2 and 3 need the push and a CI run.
- Local routes for the gate: `cmake -P cmake/source_release.cmake`, then `.github/scripts/check_source_release.sh` in
  the offline CentOS Stream 10 container as above; the archive scripts on macOS and in `manylinux_2_28_aarch64`.
- Windows on the VM: the source release with MSVC (low priority, L288 (1)) and the archive zip were not run.

## W4

Part 1: the three environment fixes of L348 (1)–(3), commit `e75294f`. No test, expected value or skip changes.
Causes and reproduction: `review/packaging-w4-investigation.md`.

### Changes

- **manylinux fonts** (`pyproject.toml`): a new `[tool.cibuildwheel.linux] before-test` runs `dnf -y install` of the
  `source_release` job's font and locale packages (`glibc-langpack-de`, DejaVu Sans/Serif/Sans Mono, Liberation
  Sans/Serif/Mono, `urw-base35-fonts`, `google-noto-sans-fonts`) in the wheel test container. It applies to the Linux
  wheel jobs only; the build itself is unchanged.
- **`.gitattributes`** (new): `*.pdf binary`, `*.bin binary`. Under `tests/`, `git ls-files --eol` shows text
  detection (`i/lf`) only for 21 conformance PDFs and `tests/conformance/not_a_pdf.bin` among the non-source
  files; the rest are `.py`, `.md`, `.tsv`, `.c`, `.cpp`, `.cmake`, `.txt`, which the tests read correctly with
  either line end. No blob was renormalised: after the change `git ls-files --eol` still shows the same `i/lf` /
  `i/-text` index state for all 33 PDF and `.bin` files, now with `attr/-text`, and `git status` shows no content
  change.
- **CLI stderr** (`app/docling_pdf_cli.cpp`, `wmain`): `_setmode(_fileno(stderr), _O_BINARY);` beside the stdout one,
  so an error message ends in `\n` on Windows too (Q168).

### Checks

- manylinux_2_28 aarch64 container, the W1 CI wheel (cp312), the tests at `1893d64` (the conformance test file and
  fixtures are unchanged since), the `before-test` command read from `pyproject.toml`:
  `test_conformance_row[364-pixel]`, `[369-pixel]`, `[396-pixel]`, `[397-pixel]` all **pass** (4 passed). Without the
  install they fail with 33, 33, 45, 45 (investigation). Container removed (`--rm`).
- CRLF: a clone with `core.autocrlf=true` of this repo checked out at `e75294f` gives all 33 `tests/**/*.pdf` and
  `*.bin` byte-identical to the index; the same at `e75294f~1` (no `.gitattributes`) changes 22 of them (the 21
  text-detected PDFs and `not_a_pdf.bin`), as on the Windows runners.
- macOS: the package rebuilt from the tree (`uv run`), `tests/test_unit_cli.py` and
  `tests/test_unit_cli_entry_point.py`: 179 passed. The `_setmode` line is inside `#ifdef _WIN32`, so it is not
  compiled here.
- `pre-commit run --files pyproject.toml .gitattributes app/docling_pdf_cli.cpp`: passed.

### For CI to confirm (not run locally)

- The manylinux x86_64 and aarch64 wheel tests with the new `before-test` (`dnf` inside the cibuildwheel container);
  `glibc-langpack-de` now lets the comma-locale checks run there instead of skipping.
- Windows x64 and arm64: the 20 CRLF failures and the 2 CLI stderr failures gone. The two remaining Windows/macOS
  items of L348 ((4) the GIL timing check, (5) the heap measurement) are untouched; they move out of CI after the
  owner has seen the inventory (Q169, Q170; `review/packaging-w4-inventory.md`, untracked).

### Observed, not changed

- The checked-out `build/` folder's CMake cache points at a removed uv build environment, so `cmake --build build`
  fails; the editable install rebuilt by `uv run` was used instead. Local state only.

### W4 part 2: the measuring tests leave CI (L349, Q169–Q173)

- Moved unchanged (verbatim blocks, helpers moved or imported as `test_unit_native_editor.py` already imports
  `_slow_pdf`) into files that CI's selection does not match: CI runs `tests/test_unit_*.py` (`checks.yml` code-checks
  and the RHEL job), `tests/test_regression_*.py` (`regression.yml`), named files (`checks.yml`'s
  `test_regression_parse.py`, cibuildwheel's `test-command` in `pyproject.toml`); `ci.yml` only calls these.
  - `tests/test_measured_native_conformance.py`: `test_closed_cell_table_releases_its_page` with `_heap_in_use`,
    `test_native_work_releases_the_gil` with `_GIL_CHILD`, `test_log_queue_drops_newest_and_counts` with
    `_many_pages_pdf` and its two constants;
  - `tests/test_measured_native_editor.py`: `test_close_waits_for_a_call_on_another_thread` with `_CLOSE_CHILD`;
  - `tests/test_measured_off_page_content.py`: `test_many_cells_outside_the_page_parse_in_linear_time`;
  - `tests/test_measured_performance_memory.py`: the three memory reader tests on real children;
  - renamed whole: `tests/test_measured_shared_resource_images.py`, `tests/test_measured_text_visibility_cost.py`.
- `test_cancel_and_close_wake_next` stays in the unit suite without its 0.8 s budget: the child still asserts that
  `next()` returns `None` (woken, not the slow page); the subprocess `timeout=60` guards against a hang. The child's
  timing print and the test's `capture_output` went with the budget.
- The C++ 2–5 s deadlines stay (hang guards). No expected value changes.
- `docs/development/testing.md` names the new files and the command to run them. `tests/README.md`'s naming section
  (being edited by another session) could get one line later.
- No pytest configuration restricts `python_files`, so a plain `uv run pytest` (or `pytest tests/`) still collects
  the measured files; only the CI commands, which name their files, leave them out.

Checks (macOS): `uv run pytest tests/test_measured_*.py`: 13 passed, 1 skipped (the `/proc` RSS test is Linux
only); the four shortened unit files: 1324 passed, 26 skipped; `ruff check tests/` clean; pre-commit on the touched
files passed.

## Fix-up after the Codex review

Review `review/packaging-external-review-codex.md`, validation `review/packaging-external-review-validation.md`; commit `2062475`.
- Finding 1 (pkg-config and a prefix with a space): wrong for the shipped file; pkgconf escapes `${pcfiledir}`
  itself, and the proposed quotes would break it. No change.
- Finding 2: `install_consumers` checks `pdf_resources` where the install put it. `CMakeLists.txt` keeps the
  destination in `dpdf_resources_destination` and passes it as `-DRESOURCESDIR` to
  `tests/install/check_install.cmake`, which still checks the licences under `DATADIR`.
- Finding 3: `MANIFEST.in` includes `docs/licenses.md`, which the native install needs.
- Finding 4 (the missing-resources message names one folder): proposed backlog.

Checks (macOS arm64, scratch copies of the tree): ctest `cli_install`, `cli_installed_text`, `cli_installed_override`,
`install_consumers` 4 of 4 with `-DCMAKE_INSTALL_DATADIR=data` (assets beside `lib/`; failed before the fix) and with
the default layout; `uv build --sdist` now also holds `docs/licenses.md` and nothing else new; `uv run pre-commit run
--all-files` passed.

Second check (`review/packaging-fixup-check-codex.md`, APPROVE WITH CHANGES): `tests/install/check_install.cmake`
prepends the prefix only to relative folders, so an absolute `CMAKE_INSTALL_DATADIR` passes (it failed before);
the default layout still passes and missing assets still fail. Freedesktop pkg-config 0.29 does not escape a space
in the `.pc` file's folder (pkgconf does): the template stays, and `docs/usage/c.md` names `--define-prefix`.
