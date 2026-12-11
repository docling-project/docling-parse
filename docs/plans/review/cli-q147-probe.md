# Q147 probe: where the `docling-pdf` binary can ship

Read-only probe for owner question Q147 (`review/cli-scoping.md` §5 "Resources", §7 C3; ledger L281). Two
questions: (1) can a binary installed by a wheel find the bundled `libdocling_pdf` and `pdf_resources` on macOS,
Linux and Windows; (2) what the native install (`CMakeLists.txt` `install(...)`) needs so an installed CLI finds
`pdf_resources`. Nothing in the repo was changed; all work was done in `/tmp/cli/q147` (and a scratch folder on
windows-vm, now removed). Date: 2026-12-11.

## How it was tested

- **Stand-in CLI** (`probe.c`, 30 lines of C on the C ABI): prints `dpdf_version()`, calls `dpdf_parser_create`
  (it fails with `DPDF_ERR_IO "asset folder not found: <dir>"` when `pdf_resources` is not found, `src/capi/docling_pdf.cpp`
  `require_assets`), then opens `tests/conformance/content.pdf` and prints its page count (3). `DOCLING_PDF_RESOURCES`
  unset in every run, so only the "beside the loaded library" lookup (`src/resources.h`) can succeed.
- **Probe wheel** (`docling_pdf-0.0.1-py3-none-<plat>.whl`, made by a small zip script) with the real layout:
  `docling_pdf/libdocling_pdf.{dylib,so}` / `docling_pdf.dll`, `docling_pdf/pdf_resources/`, the real
  `docling_pdf/__init__.py`, plus the binaries of each option:
  - **A** `docling_pdf-0.0.1.data/scripts/dpdf-scripts`: the binary in the environment's `bin/` / `Scripts\`;
  - **B** `docling_pdf/docling-pdf` (inside the package, next to the library) and a `console_scripts` entry
    point `dpdf-ep = docling_pdf._cli:main`, an 8-line shim that `os.execv`s the binary (POSIX) or runs it and
    passes its exit status on (Windows: `subprocess.call` + `sys.exit`).
  Installed with `pip` / `uv pip` into a real venv, a `--user` base (`PYTHONUSERBASE` under `/tmp`), `--prefix`,
  and the system Python where safe (in containers).
- Libraries: macOS arm64, the current in-tree build of `libdocling_pdf.dylib` (8.0.0); Linux arm64, a fresh build
  of HEAD in an `ubuntu:noble` container (`--memory 6g`, 167 s) and the same wheel on `centos:stream10`; Windows
  arm64 (windows-vm), the newest `docling_pdf.dll` already on the VM (a 3c-era wheel, from 2026-11-29: same
  resource lookup as today, older C ABI, so the Windows stand-in uses the 3c signatures and an import library made
  from a `.def`). No Windows build of the library was made (disk).
- Start-up: median of 30 runs (Windows 20) of the stand-in on `content.pdf`, process spawn included.

## Wheel route, per platform and option

### macOS (arm64, Homebrew CPython 3.13 and 3.12)

| Option | Layout | Result |
|---|---|---|
| A, run path `@executable_path/../lib/python3.13/site-packages/docling_pdf` plus `@executable_path/../lib/python/site-packages/docling_pdf` | venv 3.13 | works (`ok pages=3`) |
| A | `--user` (framework user scheme: `<base>/bin`, `<base>/lib/python/site-packages`) | works (second run path) |
| A | `--prefix` (`<p>/bin`, `<p>/lib/python3.13/site-packages`) | works |
| A | symlink to `bin/dpdf-scripts` from another folder (pipx / `uv tool` style) | works (dyld resolves the link) |
| A | the same wheel in a **3.12** venv | **fails**: `dyld: Library not loaded: @rpath/libdocling_pdf.dylib`, tried only the `python3.13` folders |
| B, run path `@loader_path` | venv, `--user`, symlinked entry point | works |
| B | `--prefix` | the entry point fails (`ModuleNotFoundError: docling_pdf`) unless `PYTHONPATH` points there, as for any Python package installed with `--prefix` |
| any | `pdf_resources` renamed away | `parser_create: status 4 asset folder not found: …/site-packages/docling_pdf/pdf_resources` (the lookup is the library's, as expected) |

Start-up: binary in `bin/` 21.7 ms, binary in the package called directly 19.5 ms, through the entry point
51.4 ms; `python -c pass` alone 33.4 ms. **B adds about 30 ms** per call.

### Linux (arm64; Ubuntu 24.04 Python 3.12, CentOS Stream 10 Python 3.12)

| Option | Layout | Result |
|---|---|---|
| A, `RUNPATH $ORIGIN/../lib/python3.12/site-packages/docling_pdf:$ORIGIN/../lib/python3.12/dist-packages/docling_pdf` | venv (pip) | works; pip keeps the exec bit |
| A | symlinks in `/usr/local/bin` to the venv's scripts | works (`$ORIGIN` is the real file's folder) |
| A | `--user` (`~/.local/bin`, `~/.local/lib/python3.12/site-packages`) | works |
| A | Debian system pip (`/usr/local/bin`, `/usr/local/lib/python3.12/dist-packages`) | works (second run path) |
| A | CentOS Stream 10 venv (`lib64 -> lib` link) and `--user` (`lib`) | works |
| A | **CentOS Stream 10 system pip** (`/usr/local/bin`, `/usr/local/lib64/python3.12/site-packages`) | **fails**: `error while loading shared libraries: libdocling_pdf.so` (no `lib64` run path) |
| B, `RUNPATH $ORIGIN` | all of the above, including Stream 10 system pip | works |

Start-up: binary 4.5 ms, package binary 4.3 ms, entry point 13.2 ms, `python -c pass` 4.8 ms. **B adds about
9 ms.**

### Windows (arm64, uv CPython 3.13; windows-vm)

The wheel's real layout matters here: CI repairs Windows wheels with `delvewheel --with-mangle`
(`.github/workflows/wheels.yml:303-308`), so `docling_pdf.dll` imports `msvcp140-<hash>.dll`, which sits in
`site-packages\docling_pdf.libs\`; the patched `__init__.py` calls `os.add_dll_directory` on it. A native exe gets
none of that.

| Option | Layout | Result |
|---|---|---|
| A, plain link (`Scripts\dpdf-scripts.exe`) | venv | **fails** at load: exit `-1073741515` (`0xC0000135`, DLL not found); `Scripts\` is not searched for `site-packages\docling_pdf\` |
| B, plain link (`docling_pdf\docling-pdf.exe` next to the DLL) | venv | **fails** too (`0xC0000135`): the DLL is found, its `msvcp140-<hash>.dll` in `docling_pdf.libs\` is not. Without the delvewheel folder (first run) the same |
| A + finder: `/DELAYLOAD:docling_pdf.dll` (+ `delayimp.lib`), and before the first `dpdf_*` call `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)` + `AddDllDirectory` on the package folder and on `docling_pdf.libs` (about 20 lines) | venv (`Scripts\..\Lib\site-packages\docling_pdf`) | works (`ok pages=3`); the resources are found beside the DLL |
| A + finder | `--user` (`<base>\Python313-arm64\Scripts`, `<base>\Python313-arm64\site-packages`, so `..\site-packages\docling_pdf`) | works |
| B + finder (same exe, the package folder is its own folder) | venv, called directly and through the entry point `dpdf-ep.exe` | works; exit status passes through (`4` for a missing file) |
| a delay-load finder that only `SetDllDirectoryW`s the package folder or preloads the DLL by full path | venv | fails (`0xC06D007E`, delay-load module not found): the mangled runtime in `docling_pdf.libs` is still missing |
| copy `docling_pdf.dll` into `Scripts\` | not tried | needs `Scripts\pdf_resources` (23 MB) and the runtime copied too, a second library in the environment, and puts a DLL on `PATH`; rejected |

Start-up: finder exe in `Scripts\` 23.9 ms, package exe 23.6 ms, through the entry point (`dpdf-ep.exe` launcher
→ `python.exe` → subprocess) 81.9 ms; `python -c pass` 27.6 ms. **B adds about 58 ms** on Windows.

Not tested on Windows: a machine **without** the Visual C++ runtime. `docling_pdf.dll` also imports
`VCRUNTIME140.dll` (and `_1`); inside Python these come with `python.exe`, but a native exe loads them from its own
folder or `System32`. windows-vm has them in `System32` (VS Build Tools), so this gap does not show here. Whichever
option ships, the packaging part must check a clean Windows (or vendor the runtime, or build the CLI and the
library with the static runtime).

### What breaks each option

- **A on macOS/Linux** (run paths relative to `bin/`): one run path per layout: the Python version folder
  (`python3.13`; free-threaded builds would add `python3.13t`), `lib/python` (macOS `--user`), `dist-packages`
  (Debian system pip), `lib64` (RHEL/Fedora system pip, failed here). Since the wheels are per CPython version
  (cp311–cp315), the binary can be linked per wheel, or with every variant listed (harmless extra run paths). Any
  layout not listed (a custom `--install-option`, `pip --target`, an unusual distro scheme) fails with a loader
  error before `main`, with no message of ours. Whether `delocate-wheel` / `auditwheel` leave an
  `@executable_path/..`/`$ORIGIN/..` run path in `.data/scripts` alone was not checked.
- **A on Windows**: needs the delay-load finder in the CLI (Windows-only code); the two relative folders cover venv,
  system and `--user` (conda and the python.org installer use `Scripts\` + `Lib\site-packages` too). Breaks on the
  same unusual layouts, but fails inside our code, so it can print a clear message.
- **B everywhere**: needs the package to be importable by the Python that owns the entry point (true for every
  normal install; `--prefix` without `PYTHONPATH` fails, as for the Python API itself). Costs a Python start-up per
  call (9 / 30 / 58 ms on Linux / macOS / Windows), which a batch run pays once but a shell loop over files pays per
  file. On Windows it still needs the finder for `docling_pdf.libs` (or a library without the mangled runtime).
  This is the pattern of the `cmake`, `ninja` and `clang-format` packages on PyPI.
- **Static link of the CLI** (not tried): no library to find, but the library code twice in the wheel (+10 MB on
  macOS), and `pdf_resources` is then looked up beside the exe in `bin/`, so the CLI would still have to locate
  `site-packages` itself. No gain over A.

### Wheel changes per option

- A: `CMakeLists.txt` installs the CLI into `<wheel>.data/scripts` (setuptools: `data_files`/`scripts` or a
  copy step in `local_build.py`), with per-platform run paths (macOS/Linux) or the finder (Windows).
- B: install the CLI next to `libdocling_pdf` in `docling_pdf/` (same rule and run path as `_native`:
  `@loader_path` / `$ORIGIN`), add `docling_pdf/_cli.py` (8 lines), `[project.scripts] docling-pdf =
  "docling_pdf._cli:main"` in `pyproject.toml`, and the binary name to `package-data`. On Windows the finder for
  `docling_pdf.libs`.

## Native route

Today (`CMakeLists.txt:330-331`, only when `DOCLING_PDF_BUILD_PYTHON=OFF`) the install writes `lib/libdocling_pdf.*`
(`bin/docling_pdf.dll` on Windows) and the two headers, and no `pdf_resources`. Tested in a copy of HEAD under
`/tmp/cli/q147` (macOS: `cmake -DDOCLING_PDF_BUILD_PYTHON=OFF`, build 147 s, `cmake --install` into
`/tmp/cli/q147/prefix`; Linux: the same in the container into `/prefix`), with these lines added after line 331:

```cmake
        # pdf_resources beside the installed library (src/resources.h looks there).
        if(WIN32)
            install(DIRECTORY "${CMAKE_PDF_DATA_DIR}" DESTINATION bin)   # beside the DLL
        else()
            install(DIRECTORY "${CMAKE_PDF_DATA_DIR}" DESTINATION lib)
        endif()
```

and, for the CLI target (here a stand-in), a run path to the library:

```cmake
        if(APPLE)
            set_target_properties(docling-pdf PROPERTIES INSTALL_RPATH "@loader_path/../lib")
        elseif(UNIX)
            set_target_properties(docling-pdf PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
        endif()
        install(TARGETS docling-pdf RUNTIME DESTINATION bin)
```

Installed layout: `bin/docling-pdf`, `lib/libdocling_pdf.{dylib,so}`, `lib/pdf_resources/` (530 files, 23 MB),
`include/`. On Windows: `bin\docling-pdf.exe`, `bin\docling_pdf.dll`, `bin\pdf_resources\`.

Results (macOS and Linux): the installed CLI prints `ok pages=3`; also after copying the whole prefix elsewhere
(relocatable) and through a symlink to `bin/docling-pdf`. Without the new rule:
`parser_create: status 4 asset folder not found: <prefix>/lib/pdf_resources` (Linux shows
`/prefix/bin/../lib/pdf_resources`, which works as is). Without `INSTALL_RPATH`, CMake strips the build run path at
install and the CLI does not start (`no LC_RPATH's found`, seen with the first unlinked stand-in). `src/resources.h`
works unchanged on macOS and Linux. Windows was not built (disk); by Windows rules the exe finds a DLL in its own
folder, the same mechanism the wheel test showed working once the runtime was found, and a native install has no
delvewheel-mangled runtime (it uses the installed Visual C++ runtime, a normal prerequisite there).

Notes for the system install (5c, not needed for the CLI step): `lib/pdf_resources` is an unusual place for
architecture-independent data (a distro would want `share/docling_pdf/`), and the rule hard-codes `lib`, as the
library rule does; if the install moves to `GNUInstallDirs` (`lib64`, `lib/<triplet>`), the resources, the library
and the run path must use the same `CMAKE_INSTALL_LIBDIR`. Moving the data to `share/` would need one more lookup
step in `src/resources.h` (a library change, out of this step).

## Recommendation for Q147

**Both**, as the scoping proposed, with these concrete forms:

1. **Native install: yes, now.** Add the `install(DIRECTORY …pdf_resources…)` rule and the CLI target with
   `INSTALL_RPATH` `@loader_path/../lib` / `$ORIGIN/../lib` (Windows: same folder). About 10 lines; tested on macOS
   and Linux, relocatable, no library change.
2. **Wheel: ship the binary inside the package next to the library, with a `console_scripts` entry point (B)**, and
   on Windows a small delay-load finder in the CLI for `docling_pdf.libs`. It works for every install layout
   tested on all three platforms, needs no Python-version folders, and uses the run path `_native` already uses. The
   cost is the Python start-up per call (about 9 ms Linux, 30 ms macOS, 58 ms Windows); users who care can call the
   binary in `site-packages/docling_pdf/` directly, or use the batch mode.

## Options for the owner

- **(a) Both: native install + wheel with the entry point (B)** (recommended). Works everywhere tested; a slower
  start in the wheel (tens of ms); simplest wheel change; Windows needs the finder for the mangled runtime.
- **(b) Both: native install + wheel binary straight in `bin/` / `Scripts\` (A).** No Python start-up cost, but
  each install layout needs its own run path (Python version, `lib/python`, `dist-packages`, `lib64`), RHEL system
  pip failed without `lib64`, any unlisted layout fails before our code runs, and Windows needs the finder for two
  relative folders. More fragile, faster.
- **(c) Native install only**: no wheel change; Python users build or install natively to get the CLI.
- **(d) Wheel only**: native/system users get no CLI until 5c; the `pdf_resources` install gap stays.

Open for the packaging part whatever is chosen: a clean-Windows test (Visual C++ runtime), and whether
`delocate-wheel` / `auditwheel` / `delvewheel` treat the CLI binary like `_native` (B) or leave the `.data/scripts`
binary and its run paths alone (A).
