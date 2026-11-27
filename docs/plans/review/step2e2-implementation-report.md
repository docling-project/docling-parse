# Step 2e.2 (Windows amd64 on MSVC `/MD`): implementation report

- Scope: ledger L37 (2e.2 only), L10 Q12, L26/L27, L24, L33/L35, L34; plan §13.1, §13.2, §13.5, §14 "2e".
- Base: `f3ed15f` on `main`. Commits `75a7bfa..d2d4ef2` plus this report: `75a7bfa` build (`wheels.yml`, `local_build.py`), `b44c7ca` fix (libjpeg-turbo CRT), `6eaa985` fix (qpdf `/EHsc`), `1b0cca9` fix (Windows temporary-file DACL), `ea3f6b9` docs (stale MinGW comments), `b426169` fix (publication-path check on Windows), `d2d4ef2` test (benchmark-tooling tests on Windows). 11 files, +59/−74. Nothing pushed; no branch, worktree or config edit on the Mac; `LEDGER.md` and `HOST-PROMPT.md` not edited. The VM's sshd and firewall were not touched.
- Verdict: **done, with two decisions for the user (§9).** win_amd64 builds with MSVC and the release DLL CRT, the wheel holds no DLL at all, and in a clean venv under x64 emulation the unit tests pass (1093 passed, 86 skipped, 0 failed). win_arm64 builds the same way and passes everything except 3 blend-mode tests, which fail because the pinned Blend2D fork builds without its JIT on MSVC ARM64 (pre-existing; §7). The first Windows compile of 2b's asset lookup and 2d's locale guard works: the no-Python ctest passes 5/5 on win_arm64, `locale_numeric` under `de_DE.UTF-8`. Two real `/MD`-related defects in the bundled dependencies were found and fixed (§5), and one Windows-on-ARM write failure in the Python layer (§5).

## 1. What changed

| File | Change |
|---|---|
| `.github/workflows/wheels.yml` | Deleted: the amd64 `C:\msys64\mingw64\bin` PATH step, `msys2/setup-msys2` (MinGW toolchain), the copy of `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll` into `docling_pdf/`, the qpdf MinGW `external-libs` download, and the amd64 env (`MSYS Makefiles`, `PKG_CONFIG_*`, MinGW prefix/library/include paths, the `libz.a`/`libjpeg.a` `CMAKE_ARGS`). zlib now comes from zlib-ng 2.3.3 `-compat` for both architectures (`zlib-ng-win-x86-64-compat.zip` / `zlib-ng-win-arm64-compat.zip`, one step, one folder `C:\windows-libs\zlib-ng`). The build env is shared; per architecture only `CIBW_ARCHS` and `-A x64` / `-A ARM64` differ, and arm64 keeps `CMAKE_GENERATOR=Visual Studio 18 2026`. amd64 sets no generator: CMake takes the newest Visual Studio on `windows-2025` (§8). `C:\msys64\usr\bin` (MSYS tools, not MinGW) and NASM stay: libjpeg-turbo's x86_64 SIMD needs NASM. |
| `local_build.py` | Comments only: no MinGW/MSYS generator example; `/MD` named. No MinGW arguments existed in the code. |
| `cmake/extlib_jpeg.cmake` | `-DWITH_CRT_DLL=ON` on MSVC (§5.1). |
| `cmake/extlib_qpdf_v12.cmake` | Windows `QPDF_EXTRA_CXX_FLAGS` `""` → `"/EHsc"` (§5.2). |
| `docling_pdf/_pdf_output.py` | The temporary file's protected DACL is built from SDDL (§5.3). |
| `scripts/tools/update_performance_docs.py` | `checked_relative` rejects `path.anchor` instead of `is_absolute()` (§5.4). |
| `tests/test_unit_performance_{memory,runtime,report}.py` | Two Windows skips, one fixture fix (§6). |
| `CMakeLists.txt`, `tests/test_unit_render_worker_exit.py` | Comments: MinGW is not the win_amd64 toolchain any more. |

`/MD` itself needed no new flag: `CMakeLists.txt:78-88` already forces the Release configuration on MSVC, and CMake's MSVC default for Release is `MultiThreadedDLL`. The evidence in §3 shows it reaches every linked library after the two fixes. The MinGW-only branches in the CMake files (the `else()` at `CMakeLists.txt:96`, Blend2D's GNU-on-Windows generator expressions, the `libfoo.a` names) are left in place: they are inert under MSVC and also serve Linux/macOS naming; removing them is cosmetic and was not needed.

## 2. The VM (plan §13.5)

`ssh windows-vm`, Windows 11 ARM64, 4 cores, 16 GB. All installs over SSH, non-interactive; no computer use, no reboot (the VS installer asked for one; not needed for the builds).

| Installed | Version | How |
|---|---|---|
| Visual Studio 2022 Build Tools | 17.14.45 (installer 17.14.37906.3), MSVC 14.44.35207 (Hostarm64 → arm64, x64), Windows SDK 10.0.26100.0 | `winget install Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --norestart --nocache --add Microsoft.VisualStudio.Workload.VCTools --add …VC.Tools.ARM64 --add …VC.Tools.x86.x64 --add …Windows11SDK.26100"` (no recommended components) |
| Git for Windows | 2.56.1 | `winget install Git.Git` |
| CMake | 4.4.4 (arm64; the wheel builds use the `cmake` wheel from `build-system.requires`) | `winget install Kitware.CMake` |
| uv | 0.13.10 (aarch64) | `winget install astral-sh.uv` |
| NASM | 3.02 (CI uses 2.16.03) | `winget install NASM.NASM` |
| CPython | 3.13.18 arm64 and x64 (uv-managed) | `uv python install cpython-3.13-windows-{aarch64,x86_64}-none` |
| zlib-ng | 2.3.3 `-compat`, arm64 and x86-64 (the zips `wheels.yml` uses) | `Invoke-WebRequest` in the build script |

Disk on C: 19.8 GB free at the start (the host's probe said 21), 11.2 GB after VS Build Tools, **7.6 GB free at the end** (the clone with one wheel build tree, the no-Python build, two venvs, two test trees: 3.6 GB). Never below the 3 GB stop line. Code went in by `git bundle` over `scp` into `C:\Users\<user>\docling-pdf` (full bundle once, then incremental bundles); the Mac tree was never mounted. The VM's git has `core.autocrlf=true` (Git for Windows default, as on GitHub's runners), so the checkout has CRLF line ends.

## 3. Builds and `/MD` evidence

Build command per architecture (`build.ps1`): the environment of `wheels.yml` "Set up build env [windows]" (`CIBW_ARCHS`, `ZLIB_ROOT`, `CMAKE_PREFIX_PATH`, `CMAKE_LIBRARY_PATH`, `CMAKE_INCLUDE_PATH`, `PATH`, `CMAKE_ARGS="-A <x64|ARM64> -DZLIB_ROOT=… -DZLIB_LIBRARY=…/zlibstatic.lib -DZLIB_INCLUDE_DIR=…"`, `ASM_NASM`, `BUILD_THREADS=4`) with `CMAKE_GENERATOR=Visual Studio 17 2022`, then `rm build externals; uv build --wheel --python <arm64|x64 python.exe>`. That runs `setup.py` → `local_build.py` as cibuildwheel does; cibuildwheel itself was not used (§8). 8.4 min (arm64), 8.8 min (amd64).

For win_amd64 the whole build runs under x64 emulation where it matters: the x64 CPython builds with the x64 `cmake.exe` from its isolated build env, which sees `PROCESSOR_ARCHITECTURE=AMD64`, so the configure reports `cmake system: AMD64` as on an x64 runner; the compiler is the ARM64-hosted x64 cross compiler (`Hostarm64/x64/cl.exe`); libjpeg-turbo builds its x86_64 NASM SIMD (`SIMD extensions: x86_64 (WITH_SIMD = 1)`); Blend2D enables its JIT (`BLEND2D_TARGET_ARCH=X86_64`).

`verify.ps1` checks, per wheel, with `dumpbin` 14.44:

| Check | win_arm64 | win_amd64 |
|---|---|---|
| `dumpbin /headers` | `AA64 machine (ARM64)` | `8664 machine (x64)` |
| `dumpbin /dependents` of `pdf_parsers.cp313-win_*.pyd` | `python313.dll KERNEL32.dll ADVAPI32.dll MSVCP140.dll VCRUNTIME140.dll` + `api-ms-win-crt-*` (UCRT) | the same + `VCRUNTIME140_1.dll` |
| `libgcc*`, `libstdc++*`, `libwinpthread*` | none | none |
| DLLs in the wheel | none | none |
| `/DEFAULTLIB` of every linked static library (`externals\lib\*.lib`, Blend2D, loguru, pdfium_jbig2, qpdf, zlib-ng `zlibstatic.lib`) | `MSVCRT` (+ `msvcprt` for C++); 0 `LIBCMT`/`libcpmt`/debug CRT | same |
| Linker warnings | 0 `LNK4098`, 0 `C4530` | 0 `LNK4098`, 0 `C4530` |
| `scripts/check_no_blend2d_assertions.py` | no assertion code | no assertion code |

The generated `.vcxproj` files of the build show `MultiThreadedDLL` for every Release configuration; the only `MultiThreaded`/`MultiThreadedDebug` entries are in project files the upstream sources ship and our CMake build never uses (lcms2 `Projects/VC20xx`, FreeType `builds/windows/vc2010`).

**Before the fixes** (`75a7bfa`, win_arm64 build): `jpeg-static.lib` (linked into the module) carried `DEFAULTLIB:LIBCMT`, i.e. the static CRT; the link printed `LNK4098: defaultlib 'LIBCMT' conflicts with use of other libs`; and the qpdf sources compiled with repeated `C4530: C++ exception handler used, but unwind semantics are not enabled. Specify /EHsc`. Both are fixed (§5). This state is what the win_arm64 CI wheel has shipped so far.

Wheel contents (both identical apart from the module): `docling_pdf/{__init__,_pdf_document,_pdf_images,_pdf_output,_pdf_password,pdf_editor,pdf_errors,pdf_parser}.py`, `py.typed`, `compat/…` (4 files), `pdf_resources/…` (the assets), `pdf_parsers.cp313-win_arm64.pyd` (7,204,864 B) or `pdf_parsers.cp313-win_amd64.pyd` (8,188,928 B), `dist-info` (LICENSE, METADATA, WHEEL, top_level.txt, RECORD). Wheel sizes 9,749,495 B (arm64), 10,189,732 B (amd64).

## 4. Tests on Windows

`test.ps1`: a fresh venv per architecture (`uv venv --python <arch python>`), the wheel plus the `dev` group exported from `uv.lock` (`uv export --frozen --no-default-groups --group dev`), plus `fonttools==4.67.0` (uv.lock) and an AES backend for pypdf: `cryptography==50.0.2` (uv.lock) on x64, `pycryptodome` 4.6.0 on arm64 (cryptography has no win_arm64 wheel and its sdist needs OpenSSL). The `perf` group (matplotlib, PyMuPDF, …) is not installed. Tests run from a `git archive` of `tests/`, `scripts/` and `pyproject.toml` without `docling_pdf/`, so the installed wheel is imported (`…\venv-<arch>\Lib\site-packages\docling_pdf`). `pytest <the 90 tests/test_unit_*.py files> -n 4`.

| | win_amd64 (x64 CPython 3.13.18 under emulation) | win_arm64 (CPython 3.13.18) |
|---|---|---|
| Final | **1093 passed, 86 skipped, 0 failed** (44 s) | **1090 passed, 86 skipped, 3 failed** (27 s) |
| Failures | — | `test_unit_transparency.py::test_multiply_blends_with_what_is_underneath`, `test_multiply_edge_colours[0 0 0-…]`, `[0 1 1-…]` (§7) |

The 86 skips are the same on both architectures: 66 the tests already skip on Windows (POSIX permissions/FIFO/symlinks, `/proc`, the Bash launchers), 9 docling-core `clip_bbox` and 1 Arabic fallback face (as on macOS), 7 `importorskip("matplotlib")` (the `perf` group is not installed), and the 3 added in §6. `test_unit_render_worker_exit.py` (Windows only, 120 threaded render loads) passes on both.

First run on win_arm64 (before the fixes, without fontTools/cryptography): 37 failed, by first error: 6 the missing fontTools, 16 the missing AES backend (`DependencyError: cryptography>=3.1 is required`), 7 the DACL failure (§5.3), 5 benchmark tooling (§6), 3 Blend2D (§7). The qpdf and libjpeg CRT fixes did not change any test result; they are correctness fixes (§5).

**Locale on Windows, Python (extra):** `tests/test_regression_locale_safety.py` with a corpus revision marker so nothing is downloaded: on both architectures `TestEditorUnderCommaLocale::test_edit_matches_c_locale_and_keeps_the_locale` and `TestImportKeepsLocale::test_import_keeps_numeric_locale` pass (UCRT accepts `fr_FR.UTF-8`/`de_DE.UTF-8`, decimal point `,`); the 6 cases that need corpus files fail with "No regression PDFs found", as expected without the corpus.

## 5. Fixes

### 5.1 libjpeg-turbo linked the static CRT into the `/MD` module

libjpeg-turbo's `WITH_CRT_DLL` defaults to OFF, which builds its static libraries with `/MT` (`CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`). `jpeg-static.lib` is linked into the module, so the module mixed two CRTs (two heaps, two `errno`s, `LNK4098`). `-DWITH_CRT_DLL=ON` on MSVC; the configure now prints `Visual C++ run-time library … MultiThreaded…DLL` and every jpeg library shows `DEFAULTLIB:MSVCRT`. Affects win_arm64 today as well.

### 5.2 qpdf compiled without C++ exception unwinding

`extlib_qpdf_v12.cmake` passes `-DCMAKE_CXX_FLAGS=${QPDF_EXTRA_CXX_FLAGS}`, which on Windows was empty and so replaced MSVC's default `/EHsc`: qpdf's `.vcxproj` had an empty `<ExceptionHandling>` and the build printed `C4530` throughout `libqpdf`. qpdf throws on damaged input, so destructors in qpdf frames were skipped during unwinding. The Windows value is now `/EHsc` (`<ExceptionHandling>Sync</ExceptionHandling>`, 0 `C4530`). The Unix flags are unchanged. Affects win_arm64 today as well. No unit test showed a difference.

### 5.3 Writing to a path failed on win_arm64

`_windows_temporary` (the temporary file every path write goes through) called `SECURITY_DESCRIPTOR.SetSecurityDescriptorControl(SE_DACL_PROTECTED, …)`. On ARM64 pywin32 fails that call with `(87, 'SetSecurityDescriptorControl', 'The parameter is incorrect.')` in every order and with pywin32 311 and 312; the x64 build of the same pywin32 on the same VM succeeds (probe `sd.py`). So `PdfEditor.write(path)` and every other write to a path failed on win_arm64 (7 tests failed on this first; others were masked by the missing AES backend). The descriptor is now built from SDDL, `D:P(A;;FA;;;<user SID>)` (`ConvertStringSecurityDescriptorToSecurityDescriptor`): the same protected DACL with one full-access ACE for the user. Checked on both architectures: control `0x9004` (self-relative, DACL present, DACL protected) as the old code produced on x64, and the created file's DACL reads back as `D:P(A;;FA;;;S-1-5-21-…-1001)`. `test_windows_path_write_preserves_security_descriptor` and the other path-write tests pass on both. `ntsecuritycon` is no longer imported.

### 5.4 Publication-path check on Windows

`update_performance_docs.checked_relative("/absolute.png")` was accepted on Windows: `Path.is_absolute()` is false there for a root-relative path (and for `C:x`). It now rejects any `path.anchor` (on POSIX the same as `is_absolute()`). Found by `test_unit_performance_docs.py::test_path_traversal_rejected`.

## 6. Test changes and skips (Windows only)

| Test | Change | Reason |
|---|---|---|
| `test_unit_performance_memory.py::test_launcher_observes_actual_process_or_delegates_series` (2) | skip on `os.name == "nt"`, "The Bash launcher targets macOS and Linux" (the message the same files already use) | It runs a function cut out of `refresh_performance_benchmarks.sh` in `bash`. Without bash: `FileNotFoundError`; with Git's bash on `PATH` the comparison case still fails, because the script matches the log path against `/`-separated patterns and gets a Windows path. Environment and platform scope: the launcher is a macOS/Linux tool. |
| `test_unit_performance_runtime.py::test_reference_preflight_handles_native_abort[-6]` | skip that case on `nt`, "A negative return code is a POSIX signal" | `signal.Signals(6)` does not exist on Windows (`SIGABRT` is 22 there); `[0]` still runs. |
| `test_unit_performance_report.py::test_mid_run_commit_requires_exact_source_equivalence` | the fixture repository sets `core.autocrlf false` (no skip) | With Git for Windows' default `core.autocrlf=true` the recorded diff hash differs (environment). Passes on Windows with the setting, and on macOS. |

## 7. Known failure: blend modes on win_arm64 (pre-existing, not fixed)

All non-Normal blend modes paint nothing on win_arm64 (Multiply, Screen, Darken, Lighten, Difference, Overlay: the red backdrop stays `(255, 0, 0)`; macOS gives the expected colours). Root cause, traced with a stand-alone Blend2D probe linked against the build's `blend2d.lib`: `fill_rect` returns `0x10007` (`BL_ERROR_NOT_IMPLEMENTED`) for every comp op but `SRC_OVER`, with the JIT requested or not, and the runtime reports 0 dynamic pipelines. The Blend2D fork pinned in `extlib_blend2d.cmake` (`PeterStaar-IBM/blend2d@408cec0`) has a last-resort check in `blend2d/core/api-build_p.h:37-43` that defines `BL_BUILD_NO_JIT` unless one of `_M_X64 __x86_64… _M_IX86 __i386… __arm64 __arm64__ __aarch64__` is defined; MSVC on ARM64 defines `_M_ARM64`, which is missing, so the JIT is compiled out although CMake printed "Enabling JIT compiler support". The reference pipeline then implements only `SRC_OVER`/`SRC_COPY`-style operators. asmjit itself works on the VM (a probe JIT function returns 42; ASIMD, FP, CRC32 detected). Consequences on win_arm64: blend modes are not rendered, and every render uses the slower reference pipeline. win_amd64 is not affected (`_M_X64`; the same 3 tests pass). The 3 tests were left failing rather than skipped: this is a real rendering bug, not an environment difference. Fix options in §9.

## 8. Deviations

- **No cibuildwheel on the VM.** The wheels were built with `uv build --wheel` under each target CPython, which runs the same `setup.py` → `local_build.py` path with the same environment as `wheels.yml`. cibuildwheel's own steps (its Python download, `CIBW_*` selection, the empty repair command) are not exercised.
- **VS 2022 (`Visual Studio 17 2022`) instead of `Visual Studio 18 2026`** on the VM. The amd64 CI job sets no generator and relies on the newest Visual Studio on `windows-2025`; which version that image has is not verified (Q16).
- **CPython 3.13 only**; CI's matrix is 3.11–3.15.
- **win_amd64 ran under Windows' x64 emulation on ARM64**, not on x86_64 hardware.
- Test dependencies: `dev` group plus fontTools and an AES backend, not the whole lock; pycryptodome instead of cryptography on arm64 (§4).

## 9. Decisions for the user

**D1. `MSVCP140.dll` is not in the wheel (recommended: bundle it).** With `/MD` the module imports `MSVCP140.dll` (and `VCRUNTIME140.dll`, plus `VCRUNTIME140_1.dll` on x64). CPython ships the two `VCRUNTIME` DLLs but not `MSVCP140.dll`, so on a Windows machine without the Visual C++ 2015–2022 Redistributable `import docling_pdf` would fail with "DLL load failed". The MinGW wheel avoided this by copying its runtime; the win_arm64 wheel has had the same dependency all along. Options: (a) let cibuildwheel's default repair (`delvewheel`) vendor `msvcp140.dll` into the wheel, which is what numpy and others do; (b) document the Redistributable as a requirement; (c) static CRT (`/MT`), which Q12 rejected. Not verified here either way: VS Build Tools installs the Redistributable, so the VM cannot show the failure.

**D2. win_arm64 blend modes (recommended: fix in the Blend2D fork).** Add `defined(_M_ARM64)` to the architecture check in `blend2d/core/api-build_p.h` of the fork and bump the pin (`extlib_blend2d.cmake:58`); the fork is the user's (the commit is pinned for pixel stability, so the bump needs the render regression). Upstream Blend2D `master` has the same check (`blend2d/core/api-build_p.h:38-43`, fetched 2026-11-27), so the fix could also go upstream. Alternatives: a `PATCH_COMMAND` in `extlib_blend2d.cmake`, or record the 3 failures as a known win_arm64 limitation.

## 10. No-Python core build on win_arm64 (first compile of 2b's lookup and 2d's guard)

`native.ps1`: a `git archive` of HEAD in `C:\Users\<user>\native`; `PATH` without any Python (`python on PATH:` empty), the zlib-ng environment of the wheel build, then the `checks.yml` step: `cmake -S . -B build-native -G "Visual Studio 17 2022" -A ARM64 -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON <zlib args>`, `cmake --build build-native --config Release --target threaded_cancellation worker_containment resource_lookup locale_numeric`, `ctest -C Release --no-tests=error --output-on-failure`.

- Configure and build: exit 0, no compile error in `src/resources.h` (the `GetModuleHandleExW`/`GetModuleFileNameW` lookup) or in `src/parse/utils/numeric.h` (`_create_locale`/`_strtod_l`, `_configthreadlocale` + `setlocale` guard). Warnings from our sources are generic MSVC ones (`C4244`/`C4267` conversions, `C4996` for `fopen`/`_wgetenv`), none in the Windows branches' logic.
- **ctest 5/5 passed**: `threaded_cancellation`, `worker_containment`, `locale_numeric` (**"ok under de_DE.UTF-8"**: UCRT accepts the name and gives `,`; the test checks the parser and editor results against "C", the direct `locale_safe_stod` cases, and that both the thread and the process locale are restored), `resource_lookup_env`, `resource_lookup_library` (the folder beside the `.exe` via `GetModuleHandleExW`; `ENVIRONMENT "DOCLING_PDF_RESOURCES="` unsets the variable on Windows).
- No Python: `CMakeCache.txt` has no Python/pybind11 entry besides `DOCLING_PDF_BUILD_PYTHON:BOOL=OFF`; `dumpbin /dependents` of the four executables lists only `KERNEL32`, `ADVAPI32`, `MSVCP140`, `MSVCP140_ATOMIC_WAIT` (the two threaded tests), `VCRUNTIME140` and UCRT.
- First attempt failed in configure (`zlib not found` in the bundled qpdf) because my script passed zlib only as `-D` arguments; the qpdf ExternalProject finds zlib through `ZLIB_ROOT`/`CMAKE_PREFIX_PATH` in the environment, as `wheels.yml` sets them. Script issue, no code change. A Windows ctest job would need the same environment.

## 11. macOS (unchanged behaviour)

Same host and commands as the 2e.1 report (`check.sh` / `native.sh`, copied to `/tmp/step2e2/`), at `d2d4ef2`: `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`; a fresh CMake build with the threaded, structure, memory-probe and Blend2D tests and `ctest --no-tests=error`; `pytest tests/ -n 8 --dist loadfile`; `pre-commit run --all-files`; then the no-Python build from a `git archive` with no Python on `PATH`. The VM was idle during the run.

| Check | Baseline (2e.1) | `d2d4ef2` |
|---|---|---|
| build (`uv sync`) | ok | ok |
| ctest (normal) | 13/13 | **13/13** |
| pytest | 1291 / 2 / 15 | **1291 passed, 2 failed, 15 skipped** (568 s); the 2 failures are the known `test_unit_performance_report::test_incremental_launcher_checks_cache_before_building` cases; the `SKIPPED`/`FAILED` lines are identical to 2e.1's except the reworded reason of the Windows-only `test_unit_render_worker_exit.py` skip |
| `build-native` (Python off) | 5/5 | **5/5**, 0 libpython links, no Python/pybind11 cache entries |
| `pre-commit run --all-files` | green | **green** |

The changed macOS-visible code is Python/test only (`_pdf_output.py`'s Windows function is not imported on macOS; the CMake changes sit in `MSVC`/`WIN32` branches). The intermediate commits were not each rebuilt on macOS; every one of them changes only Windows-only branches, comments, CI YAML or Windows-skip markers, and the full check ran on the last code commit.

## 12. Not verified

- Native x86_64 execution (win_amd64 only ran under emulation) and the GitHub jobs themselves (`wheels.yml` Windows jobs, `checks.yml`): no push (Q16, L34). CI's exit "win_amd64 wheel installs and passes unit tests in CI" is met only locally approximated.
- cibuildwheel on Windows, `Visual Studio 18 2026`, CPython other than 3.13 on Windows, NASM 2.16.03.
- A machine without the VC++ Redistributable (D1).
- The parse/render regression corpora on Windows (only the unit tests and the synthetic locale cases ran).
- Blend2D with the `_M_ARM64` fix (D2): not built.

## 13. Follow-up: the MSVC C++ runtime bundled with delvewheel (L39, D1)

Host decision L39 on D1; D2 became Q17 and is untouched. Commits `4535371` (build) and `0004f7a` (test). This section supersedes "the wheel bundles no DLL" in §1, §3 and the verdict: the Windows wheels now carry exactly one DLL, the C++ runtime.

- **`wheels.yml`:** `CIBW_REPAIR_WHEEL_COMMAND_WINDOWS: "delvewheel repair -w {dest_dir} {wheel}"` (was `""`) and `CIBW_BEFORE_BUILD_WINDOWS: "pip install delvewheel==1.13.3"`, for both Windows jobs; `/MD` unchanged. `local_build.py` has no repair step, so it is unchanged (only CI produces repaired wheels).
- **`tests/test_unit_unicode_paths.py`:** `test_parse_from_non_ascii_package_directory` relocates the installed package by copying `docling_pdf/`; with a repaired wheel the module imports `msvcp140-<hash>.dll` from the sibling `docling_pdf.libs/`, so all 6 cases failed with "DLL load failed while importing pdf_parsers". The test now copies `docling_pdf.libs/` too when it exists (a no-op on macOS/Linux).

**VM check** (`repair.ps1`): delvewheel 1.13.3 (pefile 2024.8.26) run directly on the §3 wheels, not through cibuildwheel. `delvewheel show` before repair, both arches: "will be copied: `msvcp140.dll`"; assumed present: `python313.dll`, `vcruntime140.dll` (+ `vcruntime140_1.dll` on x64), `kernel32`, `advapi32`, the UCRT `api-ms-win-crt-*`. On the ARM64 VM the x64 `msvcp140.dll` is not in `System32` ("Error: Not Found"), so the amd64 repair got `--add-path …\VC\Redist\MSVC\14.44.35112\x64\Microsoft.VC143.CRT` (VM only; an x64 runner has it in `System32`). After repair `delvewheel show` reports "delvewheel 1.13.3 has already repaired this wheel".

| | win_arm64 | win_amd64 |
|---|---|---|
| DLLs in the repaired wheel | `docling_pdf.libs/msvcp140-045faeab0b5710816ae160ea20dae849.dll` (1,372,216 B, from `System32`) | `docling_pdf.libs/msvcp140-0f885b509a685d2bbfa652fed26b5fb3.dll` (557,728 B, VS redist 14.44.35112) |
| MinGW DLLs | none | none |
| other changes | `docling_pdf/__init__.py` gains delvewheel's `os.add_dll_directory(…/docling_pdf.libs)` patch; `dist-info/DELVEWHEEL`; the module's import of `MSVCP140.dll` is renamed to the mangled name (`dumpbin /dependents`: `msvcp140-045f….dll VCRUNTIME140.dll`; x64 also `VCRUNTIME140_1.dll`) | same |
| clean venv + `pytest tests/test_unit_*.py` | **1090 passed, 86 skipped, 3 failed** (the Q17 blend tests) | **1093 passed, 86 skipped, 0 failed** |

The `SKIPPED`/`FAILED` lines are identical to §4 on both architectures (after the test fix; before it, the 6 relocation cases failed as described). macOS: `tests/test_unit_unicode_paths.py` 11 passed; the `wheels.yml` change does not touch macOS. Still not verified: the repair inside cibuildwheel on GitHub (Q16), and an import on a machine without the Redistributable (the VM's VS install brings it).
