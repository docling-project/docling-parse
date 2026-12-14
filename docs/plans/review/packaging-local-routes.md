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
