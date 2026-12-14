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
