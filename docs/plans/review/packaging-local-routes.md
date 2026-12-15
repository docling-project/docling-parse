# Packaging step: local-route checks

Read-only local-route agents of the packaging step (L327 (4), scoping §8). Each works on a plain clone under
`/tmp/packaging/…`, never in the checkout, and fixes nothing. The host saves each report here (the agents cannot write
report files).

## Run 1: W1 commit 1 (`dcf2bee`): macOS wheel at 14.0, RHEL 10 system build, manylinux aarch64 wheel

Host: Apple silicon Mac; containers in Rancher Desktop (arm64 VM, 8 CPUs, 15.6 GiB). Containers and pulled images
removed afterwards.

| # | Check | Result |
|---|---|---|
| 1 | macOS arm64 wheel, `MACOSX_DEPLOYMENT_TARGET=14.0` | **pass** |
| 2 | RHEL 10 (CentOS Stream 10 arm64) system-library build | **configure passes (B101 closed); build and ctest fail**, see 2.3 |
| 3 | manylinux aarch64 wheel (cibuildwheel, auditwheel) | **pass** |

### 1. macOS arm64 wheel at the CI target: pass

With the env of `wheels.yml`'s macOS arm64 step (`MACOSX_DEPLOYMENT_TARGET=14.0`, `CMAKE_OSX_ARCHITECTURES=arm64`,
Release): `uv build --wheel`, `wheel tags --remove --platform-tag macosx_14_0_arm64`, `delocate-wheel --require-archs
arm64`, `scripts/check_no_blend2d_assertions.py`. Deviation from CI: `uv build` instead of cibuildwheel (cibuildwheel
on macOS installs a python.org CPython system-wide, which needs admin rights); the CMake build and the environment are
the same. The local Homebrew CPython is built for a newer macOS, so setuptools tagged the wheel for that version and
warned; CI's `wheel tags` step replaces the tag, and CI's python.org interpreters are built for 11.0.

- Build 3 m 27 s; no "introduced in macOS", "unavailable" or "built for newer macOS version" line: the
  `from_chars<double>` fix compiles at 14.0.
- Wheel `docling_pdf-0.1.0-cp313-cp313-macosx_14_0_arm64.whl`, 11.28 MB; no Blend2D debug assertion code.
- `vtool -show-build` on `_native`, `libdocling_pdf.dylib`, `docling-pdf`: `minos 14.0` for all three.
- `otool -L`: only `/usr/lib` and `/System` libraries plus `@rpath/libdocling_pdf.dylib`; `LC_RPATH` `@loader_path`;
  `codesign -v docling-pdf` passes.
- delocate logged an install-name change and an rpath deletion but copied no library; the written wheel keeps the
  `@rpath` name and the `@loader_path` rpath (size changed by 1 byte, the re-tag). It loads (below). This differs from
  the CLI report's part C text, which says delocate rewrites the name; no harm.
- Fresh venv, `DOCLING_PDF_RESOURCES` unset: `docling-pdf --version` → `docling-pdf 0.1.0 (ABI 0)`, rc 0;
  `docling-pdf text tests/conformance/slice.pdf` → `Hello world\fRotated`, rc 0.
- `tests/test_unit_cli.py` and `tests/test_unit_cli_entry_point.py` against the wheel's binary: 177 passed.

### 2. RHEL 10 system-library build (CentOS Stream 10, arm64)

Image `quay.io/centos/centos:stream10`, `docker run --memory 8g --cpus 4` (12g for the rebuilds). The steps of
`checks.yml`'s `rhel10-system-deps` job (its dnf package list with CRB and EPEL, the wheel with `USE_SYSTEM_DEPS=ON`, the
link check, `pytest tests/test_unit_*.py` with `DOCLING_PDF_TEST_SYSTEM_QPDF=11` and the CJK font env), without
`test_regression_parse.py` (dataset unpublished, L332 Q162), plus a no-Python native build with every system switch,
ctest run serially (B124):

```
cmake -S . -B build-native -DUSE_SYSTEM_DEPS=ON -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON \
  -DDOCLING_PDF_BUILD_C_API=ON -DCMAKE_DISABLE_FIND_PACKAGE_Python=ON -DCMAKE_DISABLE_FIND_PACKAGE_Python3=ON
cmake --build build-native --parallel 2 -- -k      # CMAKE_BUILD_TYPE=Debug from the env, as checks.yml
ctest --test-dir build-native --no-tests=error --output-on-failure -j1
```

Versions: `utf8proc-devel-2.7.0-9.el10`, `qpdf-devel-11.8.0-5.el10`, `cmake-3.31.8`, `gcc-c++-14.4.1`.

#### 2.1 Configure: pass (B101 closed)

`libutf8proc.pc` says `Version: 2.5.0`, `utf8proc.h` says 2.7.0. The native and the wheel configure pass.

#### 2.2 Wheel, link check, unit tests (the CI job's steps)

- Wheel and install exit 0. The link check exits 0: `libdocling_pdf.so` links `libqpdf.so.29`, `libjpeg.so.62`,
  `libopenjp2.so.7`, `liblcms2.so.2`, `libloguru.so.2`, `libfreetype.so.6`, `libz.so.1`, `libutf8proc.so.2` from
  `/lib64`; no `QPDF::` symbol defined in it.
- `pytest tests/test_unit_*.py`: **8 failed, 2729 passed, 218 skipped** (the CLI tests skip as in the job). The same 8
  as CI's job at `dcf2bee`:
  1. `test_unit_groundtruth_page.py::test_qpdf11_exception` (`assert [] == ['tables']`): its first assertion expects
     `DOCLING_PDF_TEST_SYSTEM_QPDF` unset, but the job sets it to `11` for the whole run; the test only `setenv`s it
     later and never `delenv`s it first. A test-isolation bug: it always fails in this job.
  2. `test_conformance_row[394-pixel]`: row 394 (moved probe pixel, L336, `9a26f48`).
  3. `test_conformance_row[587-annotations]` (`'/Widget' == '/Link'`) and `[592-i32]` (`5 == 4`, `hyperlinks 0
     annotation`), both on `annotations.pdf`: with qpdf 11.8 the first hyperlink names annotation index 5, a
     `/Widget`, not 4. These rows have no qpdf-11 branch.
  4. `[editor18-editor_open]` (`damaged_page.pdf`: `'damaged' == 'ok'`), `[editor37-editor_page]`,
     `[editor38-editor_page]` (`DamagedError: … unable to find trailer dictionary while recovering damaged file`),
     `[editor20-editor_open]` (`docinfo_damaged.pdf`: `'ok' == 'damaged'`). qpdf 11.8 cannot recover
     `damaged_page.pdf` and opens `docinfo_damaged.pdf` without error. The parser rows already skip this case ("qpdf <
     12 does not recover a file without a trailer"); the editor rows do not. Like B30.

#### 2.3 Native build and ctest: fail

- The first build ran out of memory (`--parallel 4` under an 8g cap beside the manylinux build); at `--parallel 2` it
  compiles. Environment, not code.
- **`c_consumer` does not link:** `undefined reference to symbol 'fmax@@GLIBC_2.17'`, `libm.so.6: … DSO missing from
  command line`. `tests/c/c_consumer.c:3131-3132` calls `fmax` (since `eaf4a99`, 5c part 1); the target does not link
  `m`; macOS has no separate libm. Pre-existing; CI's native step, which now builds every target, likely fails the same
  way.
- ctest (serial, after `-k`): **14 of 19 passed**, `page_finalization` skipped (needs its option). Failures:
  - `c_consumer`, `c_consumer_comma_locale`: not built (above).
  - `pdf_syntax`: 27 of 29 pass; 2 fail under `de_DE.UTF-8`: the writer emits comma decimals, `<< /R 1,0 /S 0,5 /T 100
    /U -0,0 /V 0 /W 0,0000005 /X 0,0000015 /Y 0.000003 /Z 123,4567891 >>` where `<< /R 1 /S 0.5 … /Z 123.456789 >>` is
    expected; the large-and-small-reals case fails the same way. Likely system qpdf 11.8 formats reals by the global
    locale; the bundled qpdf 12 passes on macOS. Effect: with system qpdf, a process with a comma-decimal locale writes
    invalid PDF syntax. Not in the ledger.
  - `check_exports`: `208 dpdf_* symbols exported, 54 other`: libstdc++ template instantiations
    (`std::__detail::_AnyMatcher<…regex_traits…>`, `_Scanner<char>::_M_eat_escape_*`, `std::piecewise_construct`, …).
    Fails on the system-library Linux build; passes on macOS with the bundled libraries; a bundled Linux build not
    checked.
  - `sdk_conformance`: 1289 rows + closed, 14 failures: the qpdf-11 rows of 2.2 items 3 and 4, row 394, and row 94
    (`damaged_page.pdf page_error`), the known gap B30 that the Python runner skips.
- All five `cli_*` tests pass (`cli_version`, `cli_text`, `cli_install`, `cli_installed_text`, `cli_writer`).

### 3. manylinux aarch64 wheel: pass

cibuildwheel 4.4.0 with `wheels.yml`'s Linux env (`CIBW_BUILD=cp313-manylinux_aarch64`, the container capped at 6g),
image `quay.io/pypa/manylinux_2_28_aarch64`, default `auditwheel repair`.

- Wheel `docling_pdf-0.1.0-cp313-cp313-manylinux_2_26_aarch64.manylinux_2_28_aarch64.whl`, 12.1 MB, 4 min; contents
  `_native`, `libdocling_pdf.so`, `docling-pdf`, `entry_points.txt`, no `docling_pdf.libs`; no Blend2D debug assertion
  code.
- Clean `python:3.13-slim` container (glibc 2.41), `DOCLING_PDF_RESOURCES` unset: `docling-pdf --version` →
  `docling-pdf 0.1.0 (ABI 0)`; `text slice.pdf` → `Hello world\fRotated`; `info` prints `{"page_count":2,…}`; `ldd`:
  `libdocling_pdf.so` from the package folder, the rest system glibc, libstdc++, libz.

### Notes

- Rancher Desktop does not share `/tmp` with its VM (a `-v /tmp/...` bind mount is empty inside); copy with `docker cp`.
- Not run: the RHEL wheel's CLI tests with `DOCLING_PDF_CLI` set (the job does not run them), the full suite on the
  macOS wheel, the x86-64 targets.

## Run 2: the RHEL 10 system build's failures, investigated (read-only, at `9a26f48`)

A CentOS Stream 10 arm64 container (12g cap) with `qpdf-devel-11.8.0-5.el10`, `json-devel-3.11.3-2.el10_0`, `ld 2.41`;
the native build of run 1 §2, `c_consumer` linked by hand with `-lm`, fixes 1–3 applied and rebuilt. After them,
`pdf_syntax` and `check_exports` pass; `c_consumer`, `c_consumer_comma_locale` and `sdk_conformance` keep 5 failures
each, all item 4 (rows 94, editor 18, 20, 37, 38; before: 11, 12 and 11). Row 394 passes at `9a26f48`.

| # | Item | Cause | Class | Fix | Owner? |
|---|---|---|---|---|---|
| 1 | `pdf_syntax` comma decimals | The **system nlohmann_json 3.11.3**, not qpdf: its lexer puts `localeconv()->decimal_point` into the raw number text (`detail/input/lexer.hpp`, `add(decimal_point_char)`, `get_string()`), so under `de_DE` `raw` is `1,0`; `dpdf_syntax::dictionary`'s `sax::number_float` (`src/capi/pdf_syntax.h`) keeps the raw text as a big integer when it has no `.eE`, and writes it verbatim. Bundled v3.12.0 writes `'.'` back (lexer.hpp:1434–1439, upstream issue #4084). qpdf 11.8's `QUtil::double_to_string` already imbues the classic locale (QUtil.cc:357–358). The 2d guard (`c_numeric_locale_scope`) is entered in the editor's guarded calls and the worker, but the C API's `pdf_dictionary()` (`src/capi/docling_pdf.cpp:3849`) runs before `editor_call`. Effect: `add_annotation` / `set_viewer_preferences` with a real number in a comma-locale process (`c_consumer_comma_locale` row 159: `/Rect [10 10 20.5 20]` becomes `20,5`, qpdf refuses it as damaged): a wrong refusal, no invalid file written, no data lost. | pre-existing (system JSON only) | Treat the number as an integer only when the raw text is digits or `-`: `raw.find_first_not_of("-0123456789") == npos` (the value `v` itself is parsed right by 3.11.3). | no |
| 2 | `check_exports` 54 "other" symbols | A false positive: `readelf --dyn-syms` shows all 54 as **LOCAL** (`_ZSt19piecewise_construct` OBJECT LOCAL, `_M_eat_escape_ecma` FUNC LOCAL, `_AnyMatcher` guard variables); `nm -D --defined-only` lists them with lowercase types and the check counts every line. `nm -D --defined-only --extern-only` lists none besides `dpdf_*`: the version script and hidden visibility work. They are `std::regex` instantiations (`src/parse/utils/string.h`, `cells.h`, `stream_decoder.h`, `page_font*.h`, `src/parse.h`); likely kept because the system `libloguru` and `libqpdf` export the same instantiations as GLOBAL (not reproduced). | pre-existing test bug | `tests/c/check_exports.cmake`: add `--extern-only` to the `nm` call. | no |
| 3 | Rows 587, 592 (`annotations.pdf`) | **A real wrong-output bug under qpdf before 12.4:** the hyperlink's `annotation` index points at the `/Widget`. For a multi-page document the parser decodes a copy of the page; `pdf_decoder<PAGE>::extract_page_items_from_annots` maps copy position `l` to `source_annotation_rows[l].index` (`page.h:795–800`), assuming the copy's `/Annots` holds only dictionaries. `QPDFAcroFormDocumentHelper::transformAnnotations`: qpdf 12.4.2 drops non-dictionaries (line 1094); 11.8.0 drops only streams (lines 820–823) and keeps the integer `42` (v12.0.0–v12.3.0 like 11.8). So the link sits at copy position 4 and `rows[4].index` is 5. | pre-existing, triggered by qpdf | `src/parse/pdf_decoders/document.h`, after `fixCopiedAnnotations`: erase the copy's non-dictionary `/Annots` entries, as 12.4 does; no version branch, no expected value changes. | no |
| 4 | Editor rows 18, 20, 37, 38; C++ row 94 | `damaged_page.pdf` (18, 37, 38, 94): qpdf 12.4.2 rebuilds it with the warning "unable to find trailer dictionary while recovering damaged file"; qpdf 11.8 stops with that as an error (B30). `docinfo_damaged.pdf` (20): strict open fails on `qpdf.anyWarnings()` (`validate_strict`); the warning comes from qpdf 12.4.2's page-tree repair (`kid 0 (from 0) Resources is missing or invalid; repairing`, QPDF_pages.cc:187), absent in v11.8.0–v12.2.0, so qpdf 11 opens it with no warning. The parser rows already skip the first case (`_contract_row`, `tests/test_unit_native_conformance.py:522–528`). | upstream qpdf | Skip these rows when `DOCLING_PDF_TEST_SYSTEM_QPDF=11` in `_editor_row` (keeping row 19, which passes on qpdf 11); the C and C++ runners have no skip mechanism (about 5 lines each). The RHEL CI job runs pytest, not ctest. | **yes** |
| 5 | `test_qpdf11_exception` | Its first assertion expects `DOCLING_PDF_TEST_SYSTEM_QPDF` unset; the job sets it for the whole run. | introduced test bug | `monkeypatch.delenv("DOCLING_PDF_TEST_SYSTEM_QPDF", raising=False)` first. | no |

Also: CI's ubuntu native step at `9a26f48` (job 151556707804) stops at the `c_consumer` link error `undefined reference
to symbol 'fmax@@GLIBC_2.2.5'` (run 1 §2.3; W2 fixes it). Not checked: the Python runner after fixes 1 and 3; an
x86-64 or bundled Linux `check_exports` run; the mechanism behind item 2's local entries.

## Run 3: W2 on Windows: the first native build and install (arm64, MSVC), at `45057bf`

Route: `utmctl` as the system account (user-account behaviour not covered) on windows-vm, 4 CPUs, VS 2022 Build Tools,
MSVC 19.44.35230 (`Hostarm64/arm64`), CMake 4.4.4, zlib-ng 2.3.3 arm64 compat (`zlibstatic.lib`); source a slim `git
archive 45057bf` (7.6 MB). The guest agent runs as an x64 process, so the scripts set `PROCESSOR_ARCHITECTURE=ARM64`
before `vcvarsall arm64` (configure reports `cmake system: ARM64`). About 25 minutes of VM time; the build 7.5 minutes.

### 1. Configure and build

| Run | Command | Result |
|---|---|---|
| a | `cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DZLIB_ROOT=… -DZLIB_LIBRARY=…/zlibstatic.lib -DZLIB_INCLUDE_DIR=…`, `cmake --build` | configure 0; **build fails at once**: `ninja: error: '…/externals/lib/qpdf.lib', needed by 'threaded_cancellation.exe', missing and no known rule to make it` |
| b | the same flags, `-G "Visual Studio 17 2022" -A ARM64` | **fails** in `extlib_qpdf`: `libqpdf/CMakeLists.txt:168: zlib not found` (MSB8066) |
| c | as b, plus the environment `wheels.yml` sets (`ZLIB_ROOT`, `CMAKE_PREFIX_PATH`, `CMAKE_LIBRARY_PATH`, `CMAKE_INCLUDE_PATH`) | configure 0; `cmake --build --config Release --parallel 4` returns **0** |

- `DOCLING_PDF_BUILD_PYTHON` is `OFF` by default. No `error C` or `LNK` line; warnings C4244, C4267, C4996, C4005; none
  in `cells.h`: `src/` and `app/` compile on MSVC, so L294's `near` rename holds.
- **W2-win-1 (Ninja):** no `ExternalProject_Add` in `cmake/extlib_*.cmake` declares `BUILD_BYPRODUCTS`, so Ninja has no
  rule for `qpdf.lib` and the other imported libraries; `docs/getting_started/installation.md:63` presents Ninja as a
  usable generator. Likely every platform (not checked outside Windows).
- **W2-win-2 (zlib):** `docs/development/index.md:70-73` documents exactly run b's flags; they do not reach the bundled
  qpdf's own configure, only the environment variables do. CI works because `wheels.yml` sets both.

### 2. ctest (serial, `-C Release`): exit 0, 19 passed, 2 skipped

Passed: `threaded_cancellation`, `worker_containment`, `locale_numeric`, `resource_lookup_env`,
`resource_lookup_library`, `c_consumer`, `pdf_syntax`, `check_exports`, `sdk_conformance`, `write_path`,
`run_lifecycle`, `font_init_concurrency`, `cli_version`, `cli_text`, `cli_install`, `cli_installed_text`,
`cli_installed_override`, `install_consumers`, `cli_writer`. Skipped: `page_finalization` (no `tests/data` in the
copy), `c_consumer_comma_locale` (UCRT ignores `LC_ALL`, as in every Windows pass). `c_consumer` and `sdk_conformance`
no longer overflow the stack (W5c3-1). `install_consumers`: no pkg-config on the VM, so only the C++ `find_package`
consumer and the `docling_pdf-0.1.dll` check ran.

### 3. Install

`cmake --install --config Release --prefix <prefix>` returns 0: `bin\docling-pdf.exe`, `bin\docling_pdf-0.1.dll`,
`include\docling_pdf.h`, `include\docling_pdf.hpp`, `lib\docling_pdf.lib`, `lib\cmake\DoclingPdf\` (Config,
ConfigVersion, Targets, Targets-release), `lib\pkgconfig\docling-pdf.pc`, `share\docling-pdf\pdf_resources\` (498
files), `share\doc\docling-pdf\` (`LICENSE`, `licenses.md`, `licenses\` for asmjit, blend2d, cxxopts, freetype,
lcms2, libjpeg-turbo, loguru, nlohmann-json, openjpeg, qpdf, utf8proc, utfcpp). `dumpbin /headers`: ARM64 for both;
the executable delay-loads `docling_pdf-0.1.dll`; both depend only on KERNEL32, MSVCP140, VCRUNTIME140, the UCRT (the
DLL also ADVAPI32); no `zlib1.dll`. The Visual C++ runtime is installed system-wide on the VM, so the no-runtime check
(Q166) cannot run there.

From a clean `cmd /d` (`PATH=C:\Windows\System32;C:\Windows`, no `DOCLING_PDF_RESOURCES`), in `tests\conformance`:
`--version` → `docling-pdf 0.1.0 (ABI 0)` and `text slice.pdf` (19 B, the build tree's bytes), both in place and after
moving the prefix.

### 4. CLI checks (moved prefix, clean environment)

- **Non-ASCII paths** (a folder with ü, two CJK characters and a space; a file name with ä, € and an emoji): `text`
  gives the ASCII path's bytes; `-o` to a non-ASCII name writes it; `info` on a missing non-ASCII file exits 4 and names
  the path right.
- **Passwords:** `password_rc4.pdf` opens with `é`, refused with `e`; `password_aes256.pdf` opens with `ﬁx`, refused
  with `ﬁ`, and also opens with ASCII `fix` (SASLprep, required for AES-256); `remove-encryption … --password ﬁx -o
  <non-ASCII>.pdf` exits 0 and the output is unencrypted.
- **Binary stdout** (`> out.txt`): no CR in any output; `\n` and form feeds kept; for `content`, `rotated`,
  `visibility`, `slice`, `pages`, plain and layout, the redirected bytes equal the `-o` file and every sha256 equals the
  macOS W2 build's.
- **`-o NUL` / `-o nul` (L299):** `append`, `remove-page`, `remove-encryption` exit **12** (`write: stat failed:
  Incorrect function.: \\.\NUL`), as L299 predicted; **also** `info` and `text` exit **12** (`write: cannot create a
  file in \\.\`), where `tests/test_unit_cli.py:1063` expects 20 for `info -o os.devnull`. Every case is refused; no data
  at risk.

Left on the VM: the warm build folder `C:\Windows\Temp\dw` (1.58 GB: sources with the bundled libraries built in place,
the VS build, `ninja.exe`, zlib, `build.log`); 6.24 GB free. Not checked: Ninja on other platforms, the pkg-config
consumer on Windows, x64, a normal user account.
