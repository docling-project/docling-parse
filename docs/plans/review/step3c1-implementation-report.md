# Step 3c.1 (first MSVC build of the 3b C ABI): implementation report

- Scope: ledger L56 (3c.1, A3 VM rules), L26/L27, L39, L40, L42, L52–L54; scoping report
  `step3c-scoping.md` §5.3, §7 "3c.1", §8 b12.
- Base: `02f846c` on `main`, clean tree. Commits: `b33b7c3` fix (`check_exports` MSVC branch), `96b8ff6` fix
  (`check_exports` lists the first 20 foreign exports), then this report. All are authored as the configured
  git user with sign-off. Nothing was pushed. No branch, no worktree. `LEDGER.md` is not edited.
- Verdict: **done.** On MSVC 19.44 `/MD`, `libdocling_pdf` and the C API tests build and pass on win_arm64
  (native) and on win_amd64 (x64 build, tests under emulation). On both architectures the DLL exports exactly
  the 36 `dpdf_*` functions, and the fixed `check_exports` fails on both bites. **L54:** MSVC reads `err` before
  the call in the old pattern, on both architectures. The sequenced 3b code passes the native-message test on
  both. MSVC needed no header, SDK or CMake fix beyond `check_exports`.

## 1. Changes

| Commit | File | Change |
|---|---|---|
| `b33b7c3` | `tests/c/check_exports.cmake` | New MSVC branch: `${LINKER} /dump /exports <dll>` (what `dumpbin /exports` runs). It keeps only the export table, between the `ordinal hint RVA name` header and `Summary`. The name is the fourth field of a `ordinal hint RVA name` row. Any other row counts as foreign: forwarded, `[NONAME]`, or a decorated C++ name with its undecorated text. CR is stripped. A DLL with no table counts as "no `dpdf_*` exported". The macOS and Linux branches keep their `nm` commands and allowlist. |
| `b33b7c3` | `CMakeLists.txt` | The `check_exports` test also passes `-DMSVC=${MSVC}` and `"-DLINKER=${CMAKE_LINKER}"`. |
| `96b8ff6` | `tests/c/check_exports.cmake` | The check counts every foreign export but keeps only the first 20 names for the message. Appending all 22,916 names under MSVC "export all" was quadratic, and the check **timed out** (60 s) under x64 emulation instead of failing (§4). |

Diff: 2 files, +38/−17.

## 2. The VM (L56 A3)

All work went through `ssh windows-vm` (PowerShell). There was no computer use, no GUI and no reboot. The
firewall, sshd and accounts were not touched.

| | Free on C: |
|---|---|
| Host's check before the step | 2.83 GB |
| Start of this session (`Get-PSDrive C`) | 2.83 GB (3.04 GB at a first probe minutes earlier) |
| **After deleting 2e.2's trees** | **6.07 GB** (above the 3 GB line, so the step continued) |
| Lowest during the builds | 4.76 GB (end of the x64 build) |
| **End, after deleting this step's build trees** | **6.04 GB** |

**Deleted (2e.2's build, venv and test trees, about 3.2 GB):**

- `C:\Users\<user>\native` (1.54 GB, the no-Python build);
- `venv-arm64`, `venv-x64` (0.57 GB);
- `t-arm64`, `t-x64`;
- in the clone: `build` (1.40 GB), `externals`, `dist-*`, `repaired-*`, `docling_pdf.egg-info`, and the in-tree
  `pdf_parsers.cp313-win_amd64.pyd`;
- in `s2e2\`: the wheel, sdist, probe and delvewheel trees and `tree.zip`. 2e.2's small scripts and logs
  (about 2 MB) are kept.

**Kept:**

- the clone `C:\Users\<user>\docling-pdf` (0.41 GB `.git`);
- `windows-libs` (zlib-ng 2.3.3 for both architectures);
- the uv-managed CPython 3.13 arm64/x64;
- the uv cache (0.91 GB, not touched).

The rest of the 47.6 GB used on C: is Windows, VS Build Tools and the other installed programs. I did not
investigate it.

**This step's own trees:**

- `build-capi` and `externals`, one architecture at a time, deleted after each architecture's checks;
- `venv-cmake-x64`, a venv holding the x64 `cmake==4.4.5` wheel, installed by `uv pip` from the cache and
  deleted at the end;
- the L54 scratch binaries, deleted at the end.

`C:\Users\<user>\s3c1\` keeps the scripts and logs (about 1 MB).

**Not installed:** CPython 3.12 (arm64 and x64). 3c.1 needs no Python, so it waits for 3c.4. There were no
network pip installs.

**Code transfer:** an incremental `git bundle` (`0004f7a..main`) over `scp`, then a fast-forward of the clone to
`02f846c`. The `check_exports` change was copied over `scp` as a working-tree edit, so it could be built before
it was committed. The clone is fast-forwarded to the final commit after this report (§9).

## 3. Build commands

Script `s3c1\b3c1.ps1 -Arch arm64|x64`:

- **Environment:** the zlib-ng environment of 2e.2 (`ZLIB_ROOT`, `CMAKE_PREFIX_PATH`, `CMAKE_LIBRARY_PATH`,
  `CMAKE_INCLUDE_PATH`), `ASM_NASM`, NASM on `PATH`, no Python on `PATH` (`python on PATH:` is empty), and
  `DOCLING_PDF_RESOURCES` unset.
- **Clean start:** `rm build-capi externals`.
- **Configure:**

  ```
  cmake -S . -B build-capi -G "Visual Studio 17 2022" -A ARM64|x64
        -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_C_API=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON
        -DZLIB_ROOT=… -DZLIB_LIBRARY=…/zlibstatic.lib -DZLIB_INCLUDE_DIR=…
  ```

- **Build:**

  ```
  cmake --build build-capi --config Release --target docling_pdf c_consumer sdk_conformance font_init_concurrency --parallel 4
  ```

- **Test:**

  ```
  ctest --test-dir build-capi -C Release --no-tests=error --output-on-failure -V
        -R "^(c_consumer|c_consumer_comma_locale|check_exports|sdk_conformance|font_init_concurrency)$"
  ```

**Toolchain:**

- VS 2022 Build Tools, MSVC toolset 14.44.35207, compiler 19.44.35230, Windows SDK 10.0.26100.
- `/MD`: `CMakeLists.txt` forces the Release configuration on MSVC.

**win_arm64:** CMake 4.4.4 arm64 (`cmake system: ARM64`) and the `Hostarm64/arm64` compiler.

**win_amd64:**

- The configure runs from an **x64 `cmake.exe`** (the `cmake` 4.4.5 wheel in an x64 venv, under emulation), so
  `CMAKE_SYSTEM_PROCESSOR` is `AMD64`, as on an x64 runner and as in 2e.2's x64 wheel build.
- `extlib_jpeg.cmake` corrects the processor only for an ARM64 target, so the arm64 `cmake` with `-A x64` would
  pick the wrong SIMD for libjpeg-turbo.
- The compiler is the ARM64-hosted x64 cross compiler (`Hostarm64/x64/cl.exe`, chosen by the VS generator).
- The test executables run under x64 emulation.

**Wall time** (configure, bundled dependencies, the engine TU, 3 tests; one tree): **9.8 min** (arm64) and
**9.3 min** (x64).

Script `s3c1\bite.ps1 -Arch …` runs the `dumpbin` evidence and the bites of §4 on the existing tree, relinking
only `docling_pdf`.

## 4. Results per architecture

| Check | win_arm64 (native) | win_amd64 (x64, emulated) |
|---|---|---|
| configure, build | exit 0, exit 0 | exit 0, exit 0 |
| `c_consumer` (C99 under `cl`, `DPDF_API` = `dllimport`) | **Passed**: `49 rows, 0 failures` | **Passed**: `49 rows, 0 failures` |
| `c_consumer_comma_locale` | Skipped (rc 77: "no comma-decimal locale in the environment") | Skipped (same) |
| `check_exports` (new MSVC branch) | **Passed**: `36 dpdf_* symbols exported, 0 other` | **Passed**: `36 dpdf_* symbols exported, 0 other` |
| `sdk_conformance` (C++20 `requires`, deleted `&&` overloads, `std::from_chars(double)`, the native-message row) | **Passed**: `49 rows + closed, 0 failures` | **Passed**: `49 rows + closed, 0 failures` |
| `font_init_concurrency` | **Passed**: `8 concurrent dpdf_parser_create, 0 failures` | **Passed** (same) |
| ctest | 4 passed, 1 skipped (of 5) | 4 passed, 1 skipped (of 5) |
| `dumpbin /headers` (DLL and the 3 executables) | `AA64 machine (ARM64)` | `8664 machine (x64)` |
| `dumpbin /dependents docling_pdf.dll` | `KERNEL32`, `ADVAPI32`, `MSVCP140`, `VCRUNTIME140`, 11 UCRT `api-ms-win-crt-*` | the same plus `VCRUNTIME140_1` |
| `dumpbin /exports docling_pdf.dll` | 36 functions, 36 names, all `dpdf_*` (`dpdf_abi_version` … `dpdf_table_row_count`) | 36 / 36, all `dpdf_*` |

**Why the comma-locale run skips:** the Windows CRT ignores `LC_ALL` in the environment. The test's
`setlocale(LC_ALL, "")` therefore takes the user locale, which has a `.` decimal point. See backlog candidate
C1 (§8). The Windows locale guard itself was proven by 2e.2's `locale_numeric` under `de_DE.UTF-8`.

**Warnings:** none in `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/` or the C++ tests on
either architecture. `c_consumer.c` gets two generic C4996 warnings, for `strtok` (line 65) and `fopen`
(line 382). Elsewhere:

- the same generic conversion warnings in the core as in 2e.2;
- C4005 `_SH_DENYNO` macro redefinition, from the SDK's `corecrt_share.h` in the Blend2D, pdfium_jbig2 and
  loguru projects;
- four LNK4044 "unrecognized option '/link'" warnings in bundled qpdf's own tool executables, which are not
  linked into us.

None needed a fix.

### `check_exports` output and its bites

The bites ran once per architecture on the existing tree, relinking `docling_pdf` only.

| Bite | win_arm64 | win_amd64 |
|---|---|---|
| none (as built) | `36 dpdf_* symbols exported, 0 other`, Passed | `36 dpdf_* symbols exported, 0 other`, Passed |
| **1. No export restriction:** `-DCMAKE_WINDOWS_EXPORT_ALL_SYMBOLS=ON` (CMake generates a `.def` exporting every symbol of the TU) | `36 dpdf_* symbols exported, 22896 other`, then `FATAL_ERROR` listing `?$TSS0@…utf8@@…`, `…ccitt@pdflib@@…`, …; **fails**. My log filter cut the ctest status line; this is the same `FATAL_ERROR` branch as bite 2. | at `b33b7c3`: ***Timeout 60.01 s*** (the quadratic list append under emulation). At `96b8ff6`: `36 dpdf_* symbols exported, 22916 other`, `exported symbols outside dpdf_* (first 20):` …, ***Failed* in 1.45 s** |
| **2. One extra export:** `-DCMAKE_SHARED_LINKER_FLAGS=/EXPORT:inflate` (zlib's `inflate` from a bundled static library, as a stray `dllexport` would leak it) | `36 dpdf_* symbols exported, 1 other`, `inflate`, ***Failed*** | `36 dpdf_* symbols exported, 1 other`, `inflate`, ***Failed*** |
| restored, relinked | Passed | Passed; then `c_consumer`, `sdk_conformance`, `font_init_concurrency` pass again |

**Which script version ran where:**

- **arm64** ran `b33b7c3`'s script. `96b8ff6` changes only how foreign names are collected, and the passing
  path runs none of the changed lines except the counter.
- **x64** ran both versions.
- **macOS** ran `96b8ff6`: both ctest builds pass, and the 3b bite (the script run on the `c_consumer`
  executable) fails with `0 _dpdf_* symbols exported, 2 other` (`__mh_execute_header`, `_main`).

**Known limit, unchanged from 3b and the same on every platform:** the check is "`dpdf_*` and nothing else".
A stray export whose name starts with `dpdf_` would pass, and a header function that lost `DPDF_API` is not
reported. On MSVC such a function fails the consumers' link instead.

## 5. L54: MSVC evaluation order

**Scratch program** (`s3c1\l54\`, built with `cl /MD` at `/Od` and `/O2`):

- `create(0, &err)` sits in a separate TU, standing in for the DLL call, and sets `err` and returns 20.
- **Old pattern:** `by_value(create(0, &a), a)` in C++ (the 3b `detail::check`), and
  `by_value(row, create(0, &a), a)` in C (the 3b `expect_status`).
- **Fixed pattern:** `by_ref(create(0, &b), b)` with `E* const&` in C++, and `by_pointer(row, create(0, &b), &b)`
  in C.

| Compiler | Optimisation | C old by-value | C++ old by-value | C fixed (`E**`) | C++ fixed (`const&`) |
|---|---|---|---|---|---|
| MSVC 19.44.35230 ARM64 | `/Od` | call first | **`err` read before the call (message lost)** | message kept | message kept |
| MSVC 19.44.35230 ARM64 | `/O2` | **`err` read before the call** | **`err` read before the call** | message kept | message kept |
| MSVC 19.44.35230 x64 | `/Od` | call first | **`err` read before the call** | message kept | message kept |
| MSVC 19.44.35230 x64 | `/O2` | **`err` read before the call** | **`err` read before the call** | message kept | message kept |

**What this means:**

- On MSVC the old 3b pattern loses the native error in C++ always, and in C in Release (`/O2`, the
  configuration this project builds on MSVC). This holds on both architectures.
- So the L54 fix was needed on Windows as well as on x86-64 GCC. "Irrelevant once sequenced" (L54) stands.
- **The sequenced code passes on both architectures:** `sdk_conformance`'s native-message row (`message_case`,
  `Parser({.threads = 0})` → `invalid_argument`, `"threads must be >= 1"`) is part of the
  `49 rows + closed, 0 failures` result on win_arm64 and on win_amd64. `c_consumer`'s 49 rows include the
  sequenced `parser_create` row on both.

## 6. MSVC issues fixed

Only `check_exports` needed fixes:

- the empty `CMAKE_NM` under MSVC (b12, introduced by 3b, latent);
- the quadratic failure path, which this step exposed under emulation.

These MSVC firsts compiled and ran unchanged:

- the C header in C99 mode under `cl`;
- `DPDF_API` as `dllexport` and `dllimport`;
- the SDK's C++20 `requires` clauses and deleted `&&` overloads;
- designated initialisers;
- `std::from_chars(double)`.

The DLL lands beside the test executables (`build-capi\Release\`), so ctest finds it without a `PATH` change.

## 7. Verification (L40)

| Where | What | Result |
|---|---|---|
| macOS arm64 | rebuild and ctest, Python on with the C API (`/tmp/step3b1/build-py`) | **19/19** (after `b33b7c3` and again after `96b8ff6`) |
| macOS arm64 | rebuild and ctest, Python off with the C API on (`/tmp/step3b1/build-native`) | **11/11** (after both commits) |
| VM | §4, both architectures | as listed |
| macOS | `uv run pre-commit run --all-files`, once, at the end | all hooks passed |

No pytest was run, since nothing on the Python path changed.

## 8. Not verified, and backlog candidates

**Not verified:**

- **Native x86-64 execution:** win_amd64 ran only under emulation. x86-64 GCC (the L54 trigger) and CI remain
  Q16.
- **The comma-decimal C run on Windows:** skipped, see C1.
- **arm64 with `96b8ff6`'s script:** arm64 `check_exports` ran with `b33b7c3`'s script (§4).
- **Bite 1's ctest status line on arm64:** cut by my filter. Its `FATAL_ERROR` output is shown.
- **Other toolchains:** clang-cl and `lld-link`, where `CMAKE_LINKER` may not accept `/dump`. These are not
  project toolchains. Also VS 2026 and the Ninja generator.
- **The rest of the ctest suite in this build:** the threaded tests and `page_finalization` were not built;
  2e.2 ran the no-Python suite on win_arm64.
- **Python wheels, delvewheel, CPython 3.12:** all 3c.4.

**Backlog candidates (L42; for the host to enter):**

| # | Item | Class | Evidence |
|---|---|---|---|
| C1 | `c_consumer_comma_locale` can never run on Windows: the CRT ignores `LC_ALL` in the environment, so `setlocale(LC_ALL, "")` gives the user locale and the test skips (rc 77). Passing a locale name (e.g. `de_DE.UTF-8`, which UCRT accepts, 2e.2 §10) instead of reading the environment would make it run there. | introduced by 3b (test design), not blocking | §4 |
| C2 | Bundled qpdf's tool executables link with LNK4044 "unrecognized option '/link'" (4×, both architectures). These are not our binaries; the flag source is in the qpdf ExternalProject arguments or qpdf's own build. | pre-existing (bundled build) | VM logs `s3c1\build-*.log` |
| C3 | C4005 `_SH_DENYNO` macro redefinition (about 200×), from the Windows SDK's `corecrt_share.h` in the Blend2D, pdfium_jbig2 and loguru projects. Noise. | pre-existing / upstream | VM logs |

## 9. VM state at the end

- The clone at `C:\Users\<user>\docling-pdf` is fast-forwarded to this report's commit, and its working
  tree is clean.
- No build tree and no venv is left.
- `s3c1\` holds the scripts and logs.
- 6.04 GB free on C:.
