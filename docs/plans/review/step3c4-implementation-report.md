# Step 3c.4 implementation report: Windows wheels, Windows split probe, owner test, final checks of 3c

Base `e9d18ef` (tree clean). Inputs: L56 (A2, A3, b10–b15), L57 (item 3), L26/L27, L39, L40, L42; `review/step3c-scoping.md`
§4, §5.3, §7 "3c.4"; the 3c.1, 3c.2, 3c.3 and 2e.2 reports. Routes: the Windows 11 ARM64 UTM VM over `ssh windows-vm`
(PowerShell, no computer use, no GUI, no reboot; firewall, sshd and accounts untouched) and macOS arm64.

**Verdict: done; the 3c exit is met on Windows too.** The win_arm64 (native) and win_amd64 (x64, under emulation)
wheels build with MSVC `/MD`, linked per-version, and repair with delvewheel 1.13.3. After repair `docling_pdf.dll`
stays in `docling_pdf/` beside `pdf_resources/` and `_native`, and every binary, `docling_pdf.dll` included, imports
the vendored, mangled `msvcp140-<hash>.dll`. Both repaired wheels pass the native conformance (58) and a pybind11 unit
subset in clean venvs with `DOCLING_PDF_RESOURCES` unset. **One fix was needed for this:** `wheels.yml`'s plain
`delvewheel repair` **fails** on the 3c wheel (§2.2). The Windows split probe passes (arm64, CPython 3.13 installed and
3.12 staged). Final macOS checks: §6.

## 1. Commits

| Commit | Content |
|---|---|
| `017fde4` | fix: `test_views_keep_their_owner_alive` reads through `tobytes()` with every other owner dropped (L57 item 3) |
| `86532d9` | build: the split probe adds `Development.SABIModule` to `find_package(Python)` on Windows |
| `b713b66` | ci: `wheels.yml` Windows repair `delvewheel repair --ignore-existing --with-mangle -w {dest_dir} {wheel}` |
| (this report) | `docs/plans/review/step3c4-implementation-report.md` |

All as the configured user, with `-s` and the `Co-Authored-By` trailer. Nothing pushed; no branch, no worktree.
`docling_pdf/__init__.py` (the public surface), `src/`, `app/` and `LEDGER.md` are unchanged.

## 2. Windows wheels

### 2.1 VM, transfer and build

**Disk on C:** (`Get-PSDrive C`; stop line 3 GB, not reached; the disk was not grown):

| Point | Free |
|---|---|
| Start of the session (the host's figure: 10.9) | **10.66 GB** |
| After the arm64 linked build / the split rebuild | 8.92 / 8.40 GB |
| Before deleting the arm64 trees → after | 8.15 → 9.81 GB |
| After the x64 build | 8.18 GB |
| **Lowest**, before the final clean-up | **7.96 GB** |
| After deleting every build tree, venv, wheel and test tree | **9.62 GB** |
| End (clone fast-forwarded to `b713b66`, clean) | **9.59 GB** |

The ≈1 GB below the start is CPython 3.12.16 arm64 and the uv cache's new downloads (numpy, nanobind-backend, the wheel
dependencies); neither was cleaned.

**Installed:** CPython 3.12.16 arm64 (`uv python install cpython-3.12-windows-aarch64-none`). The x64 3.12 was not
needed (the probe ran on arm64 only, §3). Network pip installs went only into venvs: `s3c4\dvw` (delvewheel 1.13.3,
pefile) and the test venvs (§2.4).

**Code:** an incremental `git bundle` (`a0b1334..main`) over `scp`, fast-forward of the clone to `017fde4`. The split
CMake change went over as a working-tree copy before its commit, as in 3c.1. At the end a second bundle
(`017fde4..b713b66`) fast-forwarded the clone after the copy was reverted.

**Build** (`s3c4\build.ps1 -Arch arm64|x64 [-Split]`, 2e.2's `build.ps1` with the 3c paths): the environment of
`wheels.yml` "Set up build env [windows]" (`CIBW_ARCHS`, `ZLIB_ROOT`, `CMAKE_PREFIX_PATH`, `CMAKE_LIBRARY_PATH`,
`CMAKE_INCLUDE_PATH`, `PATH` with zlib-ng 2.3.3 `-compat` and NASM, `ASM_NASM`, `BUILD_THREADS=4`),
`CMAKE_GENERATOR="Visual Studio 17 2022"`,
`CMAKE_ARGS="-A ARM64|x64 -DZLIB_ROOT=… -DZLIB_LIBRARY=…/zlibstatic.lib -DZLIB_INCLUDE_DIR=…"`, `DOCLING_PDF_RESOURCES`
unset; `rm build externals docling_pdf.egg-info` and the in-tree `.pyd`/`.dll`; then

```
uv build --wheel --python <uv CPython 3.13.18 arm64|x64> --out-dir s3c4\dist-<arch>-linked
```

(build isolation, so setup.py → `local_build.py` as under cibuildwheel; VS 2022 Build Tools, MSVC 19.44.35230,
SDK 10.0.26100). x64 ran with the x64 CPython and the x64 `cmake` from its isolated build env, under emulation:
`cmake system: AMD64`, `SIMD extensions: x86_64 (WITH_SIMD = 1)`.

| | win_arm64 | win_amd64 |
|---|---|---|
| wall time (2e.2: 8.4 / 8.8 min, without `libdocling_pdf` and `_native`) | **9.4 min** | **9.5 min** |
| installed into `docling_pdf/` (build log) | `pdf_parsers.cp313-win_arm64.pyd`, `_native.cp313-win_arm64.pyd`, `docling_pdf.dll` | the same, `win_amd64` |
| anything installed into `C:\Program Files*` (3c.3's `/usr/local` bug) | no (`Test-Path` false) | no |
| `LNK4098` / `C4530` | 0 / 0 | 0 / 0 |
| warnings in `src/python/native.cpp`, `include/docling_pdf.h(pp)` | none | none |

The 4 `LNK4044` of bundled qpdf's tools are 3c.1's C2.

### 2.2 Repair: the `wheels.yml` command fails; the fix

`delvewheel show` of the raw arm64 wheel, without flags (what `wheels.yml` ran):

```
The following DLLs will be copied into the wheel.
    msvcp140.dll (C:\WINDOWS\system32\msvcp140.dll)
    docling_pdf.dll (Error: Not Found)
```

and `delvewheel repair -w … <wheel>` stops with `FileNotFoundError: Unable to find library: docling_pdf.dll` (exit 1).
delvewheel looks for the dependencies of `_native.pyd` on the search path, not inside the wheel, unless it is told
the DLL is already there. So the CI repair would fail on both Windows jobs. **Classification: introduced by 3c.2**
(which put `docling_pdf.dll` into the package), latent until a Windows wheel was built, **blocks the exit**.

Flags tried (delvewheel 1.13.3 source read in `_wheel_repair.py`):

| Flags | Result |
|---|---|
| none | fails, as above |
| `--ignore-existing --analyze-existing --with-mangle` | crashes: `KeyError: 'msvcp140-045f….dll'` in `replace_needed`. The in-wheel DLL is in both `executable_paths` (`--analyze-existing`) and `dependency_paths_in_wheel`, so its imports are rewritten twice (upstream bug, backlog §8) |
| **`--ignore-existing --with-mangle`** | **works.** `--ignore-existing` finds `docling_pdf.dll` in the wheel and leaves it there, unrenamed; delvewheel then adds the DLL's direct dependencies to its no-mangle set, which `--with-mangle` undoes, so `msvcp140.dll` is vendored and mangled, and the in-wheel DLL's import of it is rewritten |

`--ignore-existing` alone would vendor `msvcp140.dll` **unmangled**, so a different `msvcp140.dll` already loaded in
the process would be used. The fix is `b713b66`:
`CIBW_REPAIR_WHEEL_COMMAND_WINDOWS: "delvewheel repair --ignore-existing --with-mangle -w {dest_dir} {wheel}"`.
On the VM the x64 repair also gets `--add-path <VS>\VC\Redist\MSVC\14.44.35112\x64\Microsoft.VC143.CRT` (no x64
`msvcp140.dll` in an ARM64 `System32`; VM only, as in 2e.2).

### 2.3 Wheel contents and DLL imports

`s3c4\repair.ps1`: `delvewheel show`, `repair`, the listing, `dumpbin /dependents` and `/headers` of every `.pyd` and
`.dll` in the repaired wheel, and `delvewheel show` again ("delvewheel 1.13.3 has already repaired this wheel").

| Entry (repaired) | win_arm64 | win_amd64 |
|---|---|---|
| wheel (raw → repaired) | 12,201,729 → 12,567,855 B | 13,122,131 → 13,314,174 B |
| `docling_pdf/docling_pdf.dll` | 5,478,400 B, `AA64` | 6,672,384 B, `8664` |
| `docling_pdf/_native.cp313-win_*.pyd` | 248,832 B | 235,520 B |
| `docling_pdf/pdf_parsers.cp313-win_*.pyd` | 7,207,424 B | 8,190,976 B |
| `docling_pdf/_native.pyi`, `py.typed`, `pdf_resources/…`, the Python sources | present | present |
| `docling_pdf.libs/` | `msvcp140-045faeab0b5710816ae160ea20dae849.dll` (1,372,216 B, `System32`, ARM64X) | `msvcp140-0f885b509a685d2bbfa652fed26b5fb3.dll` (557,728 B, VS redist 14.44.35112) |
| other changes | `docling_pdf/__init__.py` gets delvewheel's `os.add_dll_directory(…docling_pdf.libs)` patch; `dist-info/DELVEWHEEL` | same |

`dumpbin /dependents` after repair:

| Binary | win_arm64 | win_amd64 |
|---|---|---|
| `docling_pdf.dll` | `KERNEL32`, `ADVAPI32`, **`msvcp140-045f….dll`**, `VCRUNTIME140` | same with `msvcp140-0f88….dll`, plus `VCRUNTIME140_1` |
| `_native.pyd` | `python313`, **`docling_pdf.dll`** (unmangled, beside it), `msvcp140-045f….dll`, `VCRUNTIME140`, `KERNEL32` | same, `msvcp140-0f88….dll`, plus `VCRUNTIME140_1` |
| `pdf_parsers.pyd` | `python313`, `KERNEL32`, `ADVAPI32`, `msvcp140-045f….dll`, `VCRUNTIME140` | same, plus `VCRUNTIME140_1` |
| vendored `msvcp140-*.dll` | `VCRUNTIME140`, `KERNEL32` | plus `VCRUNTIME140_1` |

(UCRT `api-ms-win-crt-*` omitted.) No binary imports plain `MSVCP140.dll`, so L39 holds for the new DLL too.
`vcruntime140*.dll` come with CPython and stay out. **Loading:** CPython loads `_native.pyd` with
`LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR`, which finds `docling_pdf.dll` beside it; the mangled runtime is found through the
`add_dll_directory` patch.

### 2.4 Clean-venv tests

`s3c4\test.ps1`: a fresh `uv venv` outside the clone (`C:\Users\<user>\venv-<…>`) with the repaired wheel plus
`pytest numpy huggingface-hub` (pytest 9.x, numpy 2.5.5, latest from PyPI; the wheel pulls pillow, pydantic, docling-core
and pywin32). The tests run from a `git archive` of `tests/` and `pyproject.toml` without `docling_pdf/`, so the
installed package is imported; `DOCLING_PDF_RESOURCES` unset (the log prints it empty). One pytest process:
`tests/test_unit_native_conformance.py` (58) plus the pybind11 subset `test_unit_resource_lookup.py` (2),
`test_unit_unicode_paths.py` (11) and `test_unit_page_count.py` (20). Before pytest the script imports
`docling_pdf._native`, `docling_pdf.pdf_parsers` and `docling_pdf.pdf_parser` in one interpreter.

| | win_arm64 (CPython 3.13.18 arm64) | win_amd64 (CPython 3.13.18 x64, `sysconfig` `win-amd64`, emulated) |
|---|---|---|
| both modules in one process | `both modules loaded: docling_pdf._native docling_pdf.pdf_parsers` | same |
| imported from | `venv-…\Lib\site-packages\docling_pdf\_native.cp313-win_arm64.pyd` | `…_native.cp313-win_amd64.pyd` |
| **result** | **89 passed, 2 skipped** (16.5 s) | **89 passed, 2 skipped** (21.8 s) |
| skips | `test_unit_page_count.py:171` ×2, "pypdf writes the encrypted fixture" (pypdf not installed) | same |

So with the variable unset the assets resolve beside the installed `docling_pdf.dll` (the conformance render rows) and
beside `pdf_parsers` (`test_unit_resource_lookup`). The relocation case
`test_parse_from_non_ascii_package_directory` (2e.2 §13, copies `docling_pdf/` and `docling_pdf.libs/`) passes with
the DLL in the package. The lifetime, copy, error, GIL and interpreter-exit tests are in the 58.

## 3. Windows split probe (L56 A2: probe only, not shipped)

**Change (`86532d9`):** inside `if(DOCLING_PDF_NANOBIND_SPLIT)`, `if(WIN32)` repeats
`find_package(Python 3.11 COMPONENTS Interpreter Development.Module Development.SABIModule REQUIRED)` (3c.3 §8). The
configure reports `found components: Interpreter Development.Module Development.SABIModule`. The uv CPythons ship
`libs\python3.lib` (3.12 and 3.13, both architectures), so the scoping's risk did not materialise.

**Recipe (3c.3 §8):** in the arm64 linked tree, delete `build\lib*`, `build\bdist*` and `docling_pdf\_native*.pyd`,
then `build.ps1 -Arch arm64 -Split` (`CMAKE_ARGS += -DDOCLING_PDF_NANOBIND_SPLIT=ON`) and repair with the §2.2 flags.

| | Result |
|---|---|
| build | exit 0, **8.7 min** (Linux 15 s, macOS 25 s: under build isolation the reconfigure re-runs every bundled ExternalProject's configure and build; backlog §8) |
| module | `docling_pdf/_native.pyd` (the abi3 name on Windows), **132,608 B** (linked: 248,832) |
| `dumpbin /dependents _native.pyd` | **`python3.dll`** (not `python313.dll`), `docling_pdf.dll`, `msvcp140-045f….dll`, `VCRUNTIME140`, `KERNEL32` |
| repair | same layout as §2.3; `docling_pdf.dll` unmoved |
| CPython 3.13.18, installed wheel + `nanobind-backend` 1.0.0 (PyPI), same subset as §2.4 | **89 passed, 2 skipped** |
| CPython 3.12.16, the wheel's files on `PYTHONPATH` + `nanobind-backend` 1.0.0, the conformance only (`pdf_parsers` is cp313) | **58 passed** (includes `test_live_run_at_interpreter_exit`, the `sys.is_finalizing()` branch below 3.13) |

**Outcome: pass.** With 3c.3's macOS and manylinux results, every probe route passes (§3.4 rule 1). Rules 2 (cost
within 5 %, measured on macOS only) and 3 (a `nanobind-backend` wheel for every shipped tag) remain for 5b. Split is
not shipped; the default stays linked.

A slip of mine, not a project defect: the split recipe's `_native*` also deleted the committed `_native.pyi`
in the VM clone, so the split probe wheel has no stub. The clone was restored with `git checkout` before the x64
build, and the x64 wheel has the stub (§2.3); the script now deletes `_native*.pyd` only.

## 4. `test_views_keep_their_owner_alive` (L57 item 3)

**Problem (introduced by 3c.2, 3c.3 §10):** it read the column and shape views through `x0[0]` and `tolist()`, loads in
uninstrumented CPython code, and the row views it kept also retained the page. A missing column or shape owner would
pass under ASan.

**Fix (`017fde4`):**
- every read of a column or shape view goes through `tobytes()` (whose `memcpy` ASan intercepts), cast back to `d`
  (with an assert that the view's format is `d`);
- the row views are read first, then deleted and collected, so the column `x0` alone holds its page when it is read;
- the shape views come from a second document, so the column does not keep their page alive either.

`uv run pytest tests/test_unit_native_conformance.py`: **58 passed**; pre-commit (ruff, mypy) on the file passes.
**No ASan run**, per the brief: the exit test's read path (`test_view_after_release`) is unchanged, and 3c.3's
container proof covers it. No bite was run on this test either.

## 5. Not changed

- `docling_pdf/__init__.py` in the tree (delvewheel patches only the wheel's copy).
- `local_build.py` (no repair step; only CI repairs).
- B13 (`MANIFEST.in` and in-tree binaries) is untouched; this step's in-tree builds were in the VM clone, cleaned.

## 6. Final macOS checks of 3c (once, at `b713b66`)

Script `/tmp/step3c4/mac-final.sh`, run once: `BUILD_THREADS=8 uv run python local_build.py` (the in-tree binaries
predated `be46039`), then the suite, both ctest trees (as 3c.3) and pre-commit.

| Check | Result | Baseline (3c.3 / L57) |
|---|---|---|
| `local_build.py` (in-tree, incremental, 8 jobs) | ok, 5.8 min | — |
| `uv run pytest tests` (whole suite, 1367 collected) | **1350 passed, 2 failed, 15 skipped** (24 min 35 s) | 1292 / 2 / 15 of 1309, plus the 58 native tests = 1350 / 2 / 15 of 1367 |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]` and `[after-sync-…]` | the same environment-dependent pair |
| the 15 skips | 9 docling-core `clip_bbox`, the annotations groundtruth, the Arabic fallback face, `setfacl`, the Windows descriptor, the MinGW TLS case, `/proc` VmRSS | the same |
| ctest, Python on + C API (`/tmp/step3b1/build-py`, reconfigured, all targets rebuilt) | **19/19** | 19/19 |
| ctest, Python off + C API on (`/tmp/step3b1/build-native`, the `checks.yml` target list) | **11/11** | 11/11 |
| `uv run pre-commit run --all-files` | **all 5 hooks passed** (ruff format, ruff, mypy, uv-lock, locale check); tree unchanged | green |

No new ctest case in 3c.4. The numbers equal the baseline plus the native file.

## 7. Not verified

- **Native x86-64 execution:** win_amd64 ran only under emulation (Q16).
- **cibuildwheel and the `wheels.yml` Windows jobs:** the wheels were built with `uv build` and repaired with
  delvewheel directly, with the job's flags; the edited YAML did not run (no push, Q16). VS 2022 instead of 18 2026.
- **A machine without the VC++ Redistributable:** the VM's VS install brings one (as 2e.2). The evidence is the
  import tables (§2.3).
- **The full Windows unit suite** with the 3c wheels: only the brief's subset (91 tests) ran; 2e.2's 1090/1093 were
  not repeated.
- **CPython other than 3.13** for the linked wheels; the x64 split probe; the split wheel repaired with the stub.
- **Stub drift on Windows** (`nanobind.stubgen` against the committed stub): not run.
- **ASan** for the changed owner test, and a bite of it (brief).

## 8. Backlog candidates (L42; for the host to enter)

| # | Item | Class | Evidence |
|---|---|---|---|
| C1 | delvewheel 1.13.3 crashes with `--ignore-existing --analyze-existing --with-mangle`: an in-wheel DLL is both an analysed executable and an in-wheel dependency, so `replace_needed` runs twice and raises `KeyError` on the already-mangled name. Not needed here (`--analyze-existing` is not used) | upstream | §2.2; `_wheel_repair.py` lines ≈958–985 |
| C2 | A split (or any `CMAKE_ARGS`) rebuild under build isolation re-runs the configure and build of every bundled ExternalProject: 8.7 min against 15–25 s without isolation on Linux/macOS. Matters for 5b's build cost if split ships | pre-existing (build design), non-critical | §3; `build-arm64-split.log` "Performing configure step for 'extlib_*'" |
| C3 | With an x64 interpreter under emulation, `platform.machine()` reports `ARM64`; only `sysconfig.get_platform()` shows `win-amd64`. Any test or tool that keys on `platform.machine()` misreads emulated runs | upstream (Windows/CPython behaviour), informational | §2.4 |

No sanitizer or other finding in our code. The 3c.1 C2 (`LNK4044`) and C3 (C4005) warnings recur unchanged.

## 9. Logs and VM state

- Mac `/tmp/step3c4/`: `vm/` (the three VM scripts), `vmlogs/` (`repair-*.log`, `test-*.log`), `build-*.out`,
  `mac-final.sh`, `mac-*.log`.
- VM `C:\Users\<user>\s3c4\`: the scripts and the build, repair and test logs. Deleted: the build trees
  (`build`, `externals`, `docling_pdf.egg-info`, in-tree `.pyd`/`.dll`), all venvs (`venv-*`, `s3c4\dvw`), the test
  trees (`t-*`), the wheels (`dist-*`, `repaired-*`) and the bundles. Kept: the clone (clean tree, fast-forwarded to
  `b713b66`, the last code commit; the report itself goes over with the next session's bundle), `windows-libs`, the
  uv CPythons (3.13 arm64/x64, now also 3.12 arm64) and the uv cache.
