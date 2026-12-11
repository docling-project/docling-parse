# Step 2b.2 (native asset lookup, Python-free core build): implementation report

- Scope: ledger L23 (2b.2 part), L24 (asset lookup), L11/L12 (`USE_SYSTEM_DEPS` untouched); plan §2, §13.1, §13.2 "Assets (D-N14)", §14 "2b"; rev 2 D-N14.
- Base: `78bee98` on `main`. Code commits: `0c6d11c`, `f3bba0b`, `193ee6d`. The host's docs-only commits `c836fbc`, `a94b394`, `238e4c0` (plan §13.5, L26, L27) came in between; this report is the last commit. Nothing pushed; no branch, worktree or config edit; `LEDGER.md` and the plan not edited.
- Verdict: **done.** The core finds its assets without Python. `ROOT_PATH` is gone. `DOCLING_PDF_BUILD_PYTHON=OFF` configures, builds and passes the core and every C++ test with no Python found by CMake. This was shown on macOS arm64 with a PATH that has no Python plus a configure trace, and in an arm64 Linux container that has no Python installed (§5).

## 1. Commands

Same host and commands as 2b.1 (`step2b1-implementation-report.md` §1): macOS 27.0 arm64, Apple clang, CPython 3.15.0 from `uv.lock`, bundled dependencies. `/tmp/step2b2/check.sh <label>` runs these from scratch, in order:

1. `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`
2. In a freshly deleted `/tmp/step2b2/build-cpp`: `uv run --no-sync cmake -S . -B /tmp/step2b2/build-cpp -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_STRUCTURE_TESTS=ON -DDOCLING_PDF_BUILD_MEMORY_PROBE=ON -DDOCLING_PDF_BUILD_BLEND2D_TESTS=ON -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=.venv/bin/python3 -Dpybind11_DIR=$(.venv/bin/python -m pybind11 --cmakedir)`, then `cmake --build … --parallel 14` and `ctest --test-dir /tmp/step2b2/build-cpp --no-tests=error --output-on-failure`. This is the normal build, with Python ON.
3. `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`. The sorted `SKIPPED`/`FAILED`/`ERROR` lines are diffed against the baseline.
4. `uv run --no-sync pre-commit run --all-files`

All long runs ran in the background. Logs are in `/tmp/step2b2/`.

## 2. Results

| Check | Baseline `78bee98` | `0c6d11c` | `f3bba0b` | `193ee6d` | Final `238e4c0` |
|---|---|---|---|---|---|
| clean build | ok | ok | ok | ok | ok |
| ctest (normal build) | 9/9 | 9/9 | 9/9 | **11/11** | 11/11 |
| pytest | **1287 passed, 2 failed, 15 skipped** (561 s) | 1287 / 2 / 15 (566 s) | 1287 / 2 / 15 (569 s) | **1289 / 2 / 15** (613 s) | 1289 / 2 / 15 (581 s) |
| `SKIPPED`/`FAILED` lines vs. baseline | 16 lines (same as 2b.1's last run) | identical | identical | identical | identical |
| pre-commit | passed | ruff-format failed¹, then passed | passed | passed | passed |

- The 2 failures are the known environment-dependent `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`, in every run.
- The +2 ctest cases are `resource_lookup_env` and `resource_lookup_library`. The +2 pytest cases are `tests/test_unit_resource_lookup.py` (§4).
- ¹ At `0c6d11c` ruff-format rewrapped one `os.environ.setdefault(...)` call in a script I had edited. I shortened the comment above it, reran pre-commit (green) and `tests/test_unit_performance_{report,runtime}.py` (138 passed, the same 2 failures), then committed. The fix changed no build input.
- The final column is the committed tree after the host's docs commits. It is the same code as `193ee6d`.

## 3. Commits

| Hash | Subject | Content |
|---|---|---|
| `0c6d11c` | feat(2b.2): look up the assets natively and drop the ROOT_PATH fallback | `src/resources.h` rewritten (§4). `src/pybind/docling_resources.h` deleted. The `docling_resources` base class leaves `docling_threaded_base` and `docling_editor`. `getenv_path` moves from `blend2d_font_resolver` to `utils::filesystem` (`src/parse/utils/utf8_path.h`). `-DROOT_PATH` (POSIX flags, WIN32 `add_definitions`, the three commented-out lines) and the unused WIN32 `TEST_PATH` are removed from `CMakeLists.txt`. `threaded_cancellation` gets `ENVIRONMENT DOCLING_PDF_RESOURCES=${CMAKE_PDF_DATA_DIR}` instead of `WORKING_DIRECTORY` (which only served the `import docling_pdf`). The in-tree native runners set the variable (§6 D5). |
| `f3bba0b` | build(2b.2): make the Python module optional; threaded_cancellation without pybind11::embed | `option(DOCLING_PDF_BUILD_PYTHON … ON)` guards `find_package(pybind11 CONFIG REQUIRED)`, `pybind11_add_module(pdf_parsers …)` and its `install` rule. The threaded-test block moves above it and links only `docling_pdf_core`. `test_threaded_cancellation.cpp` drops `<pybind11/embed.h>`, the `PyConfig` setup, the scoped interpreter and the Python-executable argument; its four test functions are unchanged. |
| `193ee6d` | test(2b.2): asset lookup through DOCLING_PDF_RESOURCES and beside the loaded binary | `tests/cpp/test_resource_lookup.cpp` with 2 ctest cases, and `tests/test_unit_resource_lookup.py` with 2 cases (§4). |
| (this) | docs(2b.2): implementation report | this file |

Every commit used `git commit -s --trailer "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"` with the configured identity. Total code diff `78bee98..193ee6d`: 15 files, +266/−172.

## 4. Lookup design

**Where:** in `src/resources.h` (`class resource_utils`), not in a new file. `resource_utils::get_resources_dir()` is already the one owner of the asset folder. Its callers are the engine (`docling_threaded_base`, `docling_editor`), the renderer's font resolver (`blend2d_font_resolver.h`), `run_scaling.exe` and two C++ probes. `ROOT_PATH` was its default value. Replacing that default in place reaches every caller without a new type. `src/engine/` would not have worked: `src/render/` includes `resources.h` and must not depend on the engine. `src/resources.h` already sits outside `src/pybind/`.

**Order** (`resources.h:24-26`, `:90-103`):
1. `resource_utils::set_resources_dir(path)`, the existing C++-internal setter. It assigns the stored path, so it wins over 2 and 3 whenever it is called. No code calls it today. No public Python setter (L24).
2. `DOCLING_PDF_RESOURCES`, read through `utils::filesystem::getenv_path`: `_wgetenv` on Windows and `std::getenv` elsewhere, with empty meaning unset. That is the same function the font resolver used. It moved there, so there is no copy.
3. `loaded_binary_dir() / "pdf_resources"` (`resource_utils::resources_relative_path`). `loaded_binary_dir()` (`resources.h:54-86`) asks for the module that contains its own code:
   - POSIX: `dladdr(&resource_utils::loaded_binary_dir)`, then `dli_fname`'s parent. The narrow path is native bytes, as `from_utf8` treats it on POSIX.
   - Windows: `GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, …)`, then `GetModuleFileNameW` into a `std::wstring` that doubles on truncation, so long paths work. The result is a wide `std::filesystem::path`.
   - In the wheel and in the editable in-tree install, that module is `docling_pdf/pdf_parsers*.so`, so the folder is `<package dir>/pdf_resources`. That is the same folder as before, when the code derived it from `docling_pdf/__init__.py`. For a C++ test executable, it is the executable's folder.

**Once per process:** a function-local static (`resources_dir()`) runs steps 2-3 on first use. C++11 makes that initialization thread-safe. Before, every parser, renderer or editor construction re-ran the Python import and reset the path. The pybind11 module is built with hidden visibility, so the static and the `dladdr` target address belong to the module, not to another loaded copy of the header code.

**No assets found:** unchanged. `get_resources_dir(true)` logs `resources-dir does not exist ...`, then `pdf_resource<PAGE_FONT>::initialise` throws `std::logic_error("no existing pdf_resources_dir: <dir>/")`, which Python sees as `RuntimeError` when it constructs the parser or editor. Observed in the C++ test binary (`no existing pdf_resources_dir: /tmp/step2b2/build-cpp/pdf_resources/`), in `run_scaling.exe` without the variable, and in the clean-venv negative control (§7).

**Deleted as ROOT_PATH-only:** `ROOT_DIR`, `PACKAGE_DIR`, `package_name` (read only by those two), and the WIN32 `TEST_PATH` (never read). `set_resources_dir` keeps its contract: it returns whether the folder exists.

**Tests:**
- `resource_lookup_env` (C++, Python-free): with `DOCLING_PDF_RESOURCES=<src>/docling_pdf/pdf_resources`, the lookup returns that folder and it holds `glyphs/`. Then `set_resources_dir(parent)` replaces it (order 1 over 2).
- `resource_lookup_library` (C++, Python-free): with `ENVIRONMENT_MODIFICATION DOCLING_PDF_RESOURCES=unset:`, `loaded_binary_dir()` equals `$<TARGET_FILE_DIR:resource_lookup>`, and the lookup returns that folder plus `pdf_resources`.
- Negative controls (source restored afterwards; `git diff` empty): ignoring the variable (renaming it in `default_resources_dir`) fails `resource_lookup_env` with `the environment variable was not used: /tmp/step2b2/build-cpp/pdf_resources`. Taking the parent of the binary's folder fails `resource_lookup_library` with `not the folder beside the binary: /tmp/step2b2/pdf_resources`. Running ctest with `DOCLING_PDF_RESOURCES=/x` exported still passes both: the per-test environment wins.
- `test_unit_resource_lookup.py`, each case in a subprocess because the lookup runs once per process:
  - With the variable removed, constructing `_threaded_pdf_parser('warning')` logs `pdf_resources_dir: <dir of pdf_parsers.so>/pdf_resources`.
  - With `DOCLING_PDF_RESOURCES=<tmp>/no-assets`, it fails with `no existing pdf_resources_dir: <tmp>/no-assets`.

## 5. No-Python proof

### 5a. macOS arm64, PATH without Python, configure trace (`/tmp/step2b2/nopy-mac.sh 193ee6d`)

- Source: `git archive 193ee6d` into a fresh folder, with its own fresh `externals/`. No cached dependency was reused.
- `PATH` is a folder of symlinks to every `/usr/bin` and `/bin` tool **except** `python*`, `pydoc*`, `pip*`, `2to3*` and `idle*`. `command -v python3 python` prints nothing. `PYTHONHOME`, `PYTHONPATH`, `VIRTUAL_ENV` and `DOCLING_PDF_RESOURCES` are unset. cmake and ctest are called by their resolved Homebrew path (CMake 3.31.1). Compilers: `/usr/bin/clang{,++}`.
- Configure command: `cmake … -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_{THREADED,STRUCTURE}_TESTS=ON -DDOCLING_PDF_BUILD_{MEMORY_PROBE,BLEND2D_TESTS}=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,PythonInterp,PythonLibs,pybind11}=ON --trace-format=json-v1 --trace-redirect=trace.json`.
- Every `find_package` call in the configure trace:
  ```
    11 "args":["Git","QUIET"]
     1 "args":["Threads","REQUIRED"]
     1 "args":["ZLIB"]
  ```
  The only trace commands that mention python or pybind are `option(DOCLING_PDF_BUILD_PYTHON …)` and `if(DOCLING_PDF_BUILD_PYTHON)`. CMake also warns that the five `CMAKE_DISABLE_FIND_PACKAGE_*` variables were *not used by the project*, which independently confirms that nothing asked for those packages.
- The build succeeds. **ctest: 11/11 passed** (`stream_callback_regression`, `stream_state_lifetime_regression`, `clip_history_regression`, 5 × `blend2d_*`, `threaded_cancellation`, `resource_lookup_env`, `resource_lookup_library`).
- `CMakeCache.txt` lines matching `python|pybind` are only the five `CMAKE_DISABLE_FIND_PACKAGE_*` values I passed and `DOCLING_PDF_BUILD_PYTHON:BOOL=OFF`. No other `CMakeCache.txt` in the tree (externals) matches. No `pdf_parsers` target was built.
- For `threaded_cancellation`, `resource_lookup`, the 3 regression tests, `blend2d_patch_regression`, `structure_concurrency`, `test_memory_on_lines` and `run_scaling.exe`: `otool -L` shows 0 libpython entries and `nm` shows 0 `_Py*` symbols.

### 5b. Linux arm64 container with no Python installed

- Image `docling-pdf-nopython:2b2`, built with `docker build --platform linux/arm64` from `ubuntu:noble` (Ubuntu 24.04.5 LTS). It adds only `g++ make cmake git ca-certificates zlib1g-dev pkg-config file binutils` with `--no-install-recommends`. `docker image inspect --format '{{.Architecture}}'` gives `arm64` for the image and its base; `uname -m` inside gives `aarch64`. Toolchain: CMake 3.28.3, GCC 13.3.0, Rancher Desktop (Docker 29.5.3). Inside, `dpkg -l | grep -ci python` = 0, no `python*` in `/usr/bin` or `/usr/local/bin`, and `command -v python python3 python3.12 pip` finds nothing. Plan §13.5 (L26) names CentOS Stream 10 arm64 for the RHEL route; for this proof any arm64 image without Python is enough, so I used Ubuntu.
- Run: `git archive 193ee6d | docker run -i --platform linux/arm64 --name nopy2b2 docling-pdf-nopython:2b2 bash -c "$(cat /tmp/step2b2/docker/inside.sh)"`. The script runs the same configure flags as 5a (without the trace), a full build with bundled dependencies cloned and compiled inside the container, ctest, and the cache and binary checks with `ldd`/`nm`. Logs were copied out with `docker cp` and the container removed.
- Result: configure, build, **ctest 11/11 passed** (same list as 5a). The same "Manually-specified variables were not used" warning for the five `DISABLE` variables. The top-level `CMakeCache.txt` holds only the passed values; no externals cache mentions python. `ldd`: 0 libpython; `nm`: 0 `Py*` symbols in the 9 binaries.
- Note: I ran this container proof first without an explicit `--platform`. The image was already arm64, because Docker builds native on this host. I repeated it with `--platform linux/arm64` on build and run after the new rule. Both runs passed; the numbers above are from the explicit run.

**What it proves:** CMake configures the core and every C++ test target without calling `find_package` for Python or pybind11 (trace, unused-variable warning, cache). The binaries need no Python at link or run time. On Linux this holds on a system where Python is absent altogether, so CMake *could* not find it. The C++ tests pass there.

**What it does not prove:**
- Windows (MSVC/MinGW) or x86_64.
- A configure with `DOCLING_PDF_BUILD_PYTHON` left ON on a machine without Python: that fails by design at `find_package(pybind11 CONFIG REQUIRED)`.
- Python-free *external* sub-builds in every configuration. Only the bundled set was built, in both proofs.
- Whether a future `find_package` added under the option stays out of the OFF path. No check guards that yet (§9).

## 6. Deviations and judgment calls

- **D1 (location):** the lookup lives in `src/resources.h` (§4 "Where").
- **D2 (`docling_resources` deleted, not moved):** without the Python import it only wrapped `get_resources_dir`. `get_resources_path()` was not bound to Python. Its one use (`docling_editor`) now calls `utils::filesystem::to_utf8(resource_utils::get_resources_dir(true))`. The editor's `call_once` lambda no longer captures `this`.
- **D3 (`getenv_path` moved):** from a private static of `blend2d_font_resolver` to `utils::filesystem::getenv_path` in `utf8_path.h`, with its comment. The 4 resolver call sites now call it there.
- **D4 (library-relative instead of package-relative):** before, the folder came from `docling_pdf/__init__.py`'s directory; now it comes from the directory of the loaded `pdf_parsers` module. They are the same in the wheel and in the editable install. They differ only if someone loads the `.so` from somewhere else, and then the variable covers it.
- **D5 (in-tree native runners):** without `ROOT_PATH`, `run_scaling.exe`, `test_memory_on_lines` and `structure_concurrency` (none of them in ctest) resolve to `<build dir>/pdf_resources` and fail with the "no existing pdf_resources_dir" error unless `DOCLING_PDF_RESOURCES` is set. Per L24 ("any in-tree runs set `DOCLING_PDF_RESOURCES`"), the variable now defaults to `<repo>/docling_pdf/pdf_resources` in:
  - `scripts/benchmarking/refresh_performance_benchmarks.sh` (exported after `cd "$REPO_ROOT"`)
  - `recover_performance_benchmarks.py` and `tests/cpp/run_memory_on_lines.py` (`os.environ.setdefault`)
  - the reproduction script that `run_performance_report.py` writes for native workloads (one `export` line)
  - `scripts/benchmarking/README.md` (one line)

  The reproduction commands already published under `docs/performance_benchmarks/` predate this and were not regenerated. I checked `run_scaling.exe` on one corpus PDF with the variable set (parses) and without it (error above).
- **D6 (resource test placement):** `resource_lookup` sits under `DOCLING_PDF_BUILD_THREADED_TESTS`, next to `threaded_cancellation`, the other ctest case that needs the asset folder. No new option.
- **D7 (`ENVIRONMENT_MODIFICATION`):** needs CMake ≥ 3.22; `cmake_minimum_required` is 3.12. With an older CMake and an exported `DOCLING_PDF_RESOURCES`, `resource_lookup_library` would fail with its own clear message (`DOCLING_PDF_RESOURCES must be unset for this case`). CMake 3.28 and 3.31 were used here.
- **D8 (`<windows.h>` earlier):** on Windows, `resources.h` now includes `<windows.h>`, defining `NOMINMAX` first if it is not already defined. MSVC already defines it globally; MinGW did not until now. `parse.h` includes `resources.h` before the parser headers, so `windows.h` macros are now in scope for `src/parse/*`. Before, it came in later through `engine/native_memory.h`. A `git grep -w` for common `windows.h` macro names (`ERROR`, `DELETE`, `TRANSPARENT`, `OPAQUE`, `GetObject`, `RGB`, …) in `src/parse`, `src/render` and `src/edit` finds them only in comments and strings, and `LOG_S(ERROR)` token-pastes. Not compiled on Windows (§9).
- **D9 (CI file not changed):** `.github/workflows/checks.yml:86-91` still passes `-DPYBIND11_FINDPYTHON=ON`, `-DPython_EXECUTABLE` and `-Dpybind11_DIR` to the threaded-test configure and runs only `-R '^threaded_cancellation$'`. That still works, because the option defaults ON. I did not switch it to `DOCLING_PDF_BUILD_PYTHON=OFF`, because it configures the shared `build/` directory: the OFF value would stay in that cache for any later `local_build.py` run there. §9 has the follow-up.

## 7. Clean-venv wheel check

```sh
env -u DOCLING_PDF_RESOURCES uv build --out-dir /tmp/step2b2/dist   # docling_pdf-8.0.0.tar.gz, docling_pdf-8.0.0-cp315-cp315-macosx_27_0_arm64.whl (sdist → wheel)
uv venv --python 3.15 /tmp/step2b2/cleanvenv
uv pip install --python /tmp/step2b2/cleanvenv/bin/python /tmp/step2b2/proof/docling_pdf-8.0.0-cp315-cp315-macosx_27_0_arm64.whl
cd /tmp/step2b2/proof && env -u DOCLING_PDF_RESOURCES /tmp/step2b2/cleanvenv/bin/python -I /tmp/step2b2/proof.py test.pdf
```

`proof.py` is 2a's script (`step2a-implementation-report.md` §5) plus two printed lines: whether the variable is set, and the native module's path. `test.pdf` is 2a's copy of `macroman_encoding_bug_demo.pdf` (sha1 `8878a8e8…`). The wheel was built at `193ee6d`. Output:

```
DOCLING_PDF_RESOURCES set: False
python 3.15.0 cwd /tmp/step2b2/proof
docling_pdf from /tmp/step2b2/cleanvenv/lib/python3.15/site-packages/docling_pdf
native module /tmp/step2b2/cleanvenv/lib/python3.15/site-packages/docling_pdf/pdf_parsers.cpython-315-darwin.so
pdf_resources files: 498
compat: docling_pdf.compat.pypdf._reader docling_pdf.compat.pypdf._writer
top-level PdfReader exported: False
docling_parse importable: False
parse page 1 char cells 43 text[:60] 'Temperature: 100°FSpecific Gravity: 60/60°F'
render page 1: Image (612, 792) gray extrema (0, 255) extract_text[:60] 'Temperature: 100°F\nSpecific Gravity: 60/60°F'
PdfReader pages: 1
```

- **Negative control:** with the installed `site-packages/docling_pdf/pdf_resources` moved away and the variable unset, the parse fails with `RuntimeError: no existing pdf_resources_dir: /tmp/step2b2/cleanvenv/lib/python3.15/site-packages/docling_pdf/pdf_resources/`. The library-relative lookup resolves inside the installed package.
- **Override control:** with the folder still moved away and `DOCLING_PDF_RESOURCES` set to its new location, parse and render give the same output as above. The folder was restored afterwards.
- The installed module links only `libSystem` and `libz` (`otool -L`). The sdist contains `src/resources.h` and `tests/cpp/test_resource_lookup.cpp`, and no `docling_resources.h`.

## 8. Grep exit check and `USE_SYSTEM_DEPS`

```
$ git grep -n 'ROOT_PATH\|PyImport_ImportModule' -- ':!docs/plans' ':!.plans' ':!CHANGELOG.md'
$ echo $?
1
```

The remaining matches are only in `docs/plans/` (ledger, plans, review reports), which describe the history.

**`USE_SYSTEM_DEPS`** (not touched, L11/L12):
- `git diff 78bee98..193ee6d -- cmake/ local_build.py setup.py pyproject.toml` is empty. No `USE_SYSTEM_DEPS` line in `CMakeLists.txt` changed.
- Differential check without RHEL: I configured `-DUSE_SYSTEM_DEPS=ON` (Python ON, `pybind11_DIR` from `.venv`) on `git archive` snapshots of `78bee98` and `193ee6d`, on this Mac with the Homebrew qpdf, jpeg-turbo, openjpeg, little-cms2, freetype and pkgconf. After path normalisation, the two configure logs differ only in the removed `-DROOT_PATH=…` in the printed cxx-flags and a shifted line number (`CMakeLists.txt:132` → `:126`).
- Both stop at the same point: `Package 'cxxopts' not found`, because this Mac has no system cxxopts, json, utf8cpp or loguru. So only the part before cxxopts was compared. A full system build is step 2e.

## 9. Not verified, and open items

**Not verified:**
- **Windows:** the `GetModuleHandleExW`/`GetModuleFileNameW` path and the earlier `<windows.h>` (D8) were **not compiled** (no MSVC or MinGW here). The `reinterpret_cast` from a function pointer to `LPCWSTR` is the usual idiom but untested.
- **Linux:** only arm64 Ubuntu 24.04 / GCC 13 in the Python-free build (§5b). The Python build, the wheel and pytest were not run on Linux. Not run on x86_64, in a manylinux image (glibc `dladdr` with `-ldl`, already in `LIB_LINK`) or on CentOS Stream 10.
- **CI:** nothing pushed.
- **System deps:** see §8. Only the differential configure was run.
- **Python versions:** CPython 3.15 only. pybind11 3.1.0 only.
- **Relative `dli_fname`:** if a binary were loaded through a relative path and the working directory changed before the first lookup, the folder would be wrong. CPython imports extension modules by absolute path, so this does not affect the wheel. It is not tested.

**Open items for the review / host:**
1. Whether `checks.yml`'s threaded-test step should use `-DDOCLING_PDF_BUILD_PYTHON=OFF` in its own build directory and run every ctest case (it runs only `threaded_cancellation` today, so CI does not run `resource_lookup_*`). This would also put the no-Python configure on Linux into CI (D9).
2. A regression check for §5's property, e.g. a CI job like §5b. Nothing stops a future `find_package(Python…)` outside the option.
3. D5 behaviour change: standalone `run_scaling.exe` and the C++ probes now need `DOCLING_PDF_RESOURCES` (the repo scripts set it). This follows from L24 and is listed for the review.
4. D8 Windows header order: the first Windows build (2e, via plan §13.5) should confirm it.

Logs: `/tmp/step2b2/` (`run-*.log`, `build-*.log`, `cmake-*.log`, `ctest-*.log`, `pytest-*.log`, `sf-*.txt`, `precommit-*.log`, `nopy-mac.log`, `nopy-mac-trace.txt`, `nopy-mac/{configure,build,ctest}.log`, `docker/run-arm64.log`, `docker/out-arm64/`, `sysdeps/`, `uvbuild.log`, `proof-output.txt`, `proof-negative.txt`). Docker: the container and the image `docling-pdf-nopython:2b2` were removed after the run (the Dockerfile and `inside.sh` are in `/tmp/step2b2/docker/`); the pre-existing `ubuntu:noble` base stays.

## Fix-up (L29)

Applies L29's five fix-now items from `step2b-external-review-validation.md`. Findings 3 (→ 3b) and 5 (→ 3a) are not touched. Same host and commands as §1; logs in `/tmp/step2b-fixup/`.

| Commit | Item | Change |
|---|---|---|
| `79d6a4d` | 1, race | `src/engine/docling_threaded_base.h`: a protected no-op CRTP hook `on_unload_joining()`, called in `join_workers_for_unload` after `lock.unlock()` and before `join_workers()` (one-line comment: test seam). `gated_parser` overrides it with a `std::function`; the helper in `cancel_wakes_reader_and_unload_unlocks_while_joining` first waits for it (`try_acquire_for(5s)`). Parser and renderer use the base no-op. No sleep. |
| `92f2a75` | 2, compile guard | `tests/cpp/test_threaded_cancellation.cpp` includes `engine/docling_editor.h`, `docling_threaded_parser.h` and `docling_threaded_renderer.h` with a one-line comment. |
| `f8e32a9` | 3, CMake | `CMakeLists.txt:262`: `ENVIRONMENT "DOCLING_PDF_RESOURCES="`. Checked first: `getenv_path` returns `nullopt` for an empty value (`src/parse/utils/utf8_path.h:36,40`), and both `default_resources_dir` (`src/resources.h:98`) and the test's "must be unset" check go through it. |
| `d2671d4` | 4, plan | §13.5: `cibuildwheel --platform linux`. |
| `c8ff5a4` | 5, CI | `checks.yml` step "Test the native core without Python" (in place of the threaded-cancellation step): fresh `build-native`, `DOCLING_PDF_BUILD_PYTHON=OFF`, `CMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON`, builds `threaded_cancellation resource_lookup`, runs all ctest cases with `--no-tests=error --output-on-failure`. The `uv run`, `Python_EXECUTABLE`, `pybind11_DIR` and `PYBIND11_FINDPYTHON` arguments are gone. |

### Race (item 1)

`/tmp/step2b-fixup/loop.sh <binary> <runs>`: `seq N | xargs -P 48`, each run with `DOCLING_PDF_RESOURCES` set, counting non-zero exits. "Unchanged" is `HEAD~`'s `tests/cpp/test_threaded_cancellation.cpp` (`f736e61`) built in the same tree.

| Binary | Runs (48 parallel) | Failures |
|---|---|---|
| fixed test (`79d6a4d`) | 3000 | **0** |
| fixed test at HEAD, with the compile guard (`c8ff5a4`, fresh build) | 3000 | **0** |
| unchanged test (bite check) | 3000 | **14** (all rc 134) |

Injected preemption (a 200 ms sleep before the main thread's `unload_document`): the fixed test passes (rc 0); the unchanged test fails every time (rc 134, `terminating due to uncaught exception of type std::runtime_error: Cannot unload documents while another unload is in progress`). The sleep was only in scratch copies; the tree has none.

### Resource lookup (item 3)

`ctest -R 'threaded|resource'` 3/3 in the normal build; `DOCLING_PDF_RESOURCES=/x ctest -R resource_lookup_library` passes (the per-test empty value wins over the exported one). The generated `CTestTestfile.cmake` holds `ENVIRONMENT "DOCLING_PDF_RESOURCES="`.

### CI step, run locally (item 5)

`/tmp/step2b-fixup/ci-local.sh c8ff5a4`: a fresh `git archive` checkout, the workflow's `CMAKE_BUILD_TYPE=Debug`, `DOCLING_PDF_RESOURCES` unset, Homebrew Python 3 on `PATH` (as on a runner, so the `DISABLE` flags are what keeps Python out), CMake 3.31.1, AppleClang 21. The step's three commands, verbatim:

```
cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON \
  -DCMAKE_DISABLE_FIND_PACKAGE_Python=ON -DCMAKE_DISABLE_FIND_PACKAGE_Python3=ON \
  -DCMAKE_DISABLE_FIND_PACKAGE_pybind11=ON
cmake --build build-native --target threaded_cancellation resource_lookup --parallel 4
ctest --test-dir build-native --no-tests=error --output-on-failure
```

```
1/3 Test #1: threaded_cancellation ............   Passed    0.37 sec
2/3 Test #2: resource_lookup_env ..............   Passed    0.48 sec
3/3 Test #3: resource_lookup_library ..........   Passed    0.06 sec

100% tests passed, 0 tests failed out of 3
```

Wall time 5 min 47 s at `--parallel 4` (bundled dependencies built from scratch). The configure warns that the three `DISABLE` variables were not used (no `find_package` for them, as in §5). `CMakeCache.txt` holds no Python or pybind11 entry other than the passed values; `otool -L`/`nm` on both binaries: 0 libpython, 0 `_Py*` symbols. Not run on a GitHub runner (nothing pushed, Q16).

### No-Python build (item 2)

`/tmp/step2b-fixup/nopy-mac.sh c8ff5a4` (the §5a method: no Python on `PATH`, configure trace). `find_package` calls: only Git, Threads, ZLIB. Build rc 0, **ctest 11/11**. The compiler dependency file of `test_threaded_cancellation.cpp.o` lists `engine/docling_editor.h`, `docling_threaded_base.h`, `docling_threaded_parser.h`, `docling_threaded_renderer.h`, `docling_threaded_results.h` and `native_memory.h`, and 0 Python or pybind11 headers. 0 libpython links and 0 `_Py*` symbols in all 9 binaries. The arm64 container was not rerun; no Docker image or container was created.

### Suite at `c8ff5a4`

`/tmp/step2b-fixup/check.sh final` (§1's four commands from scratch): build rc 0; **ctest 11/11**; **pytest 1289 passed, 2 failed, 15 skipped** (582 s); the `SKIPPED`/`FAILED` list matches 2b.2's final run (the 2 known `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building` cases); **pre-commit passed**. Between commits, the C++ tests were rebuilt incrementally and `ctest -R 'threaded|resource'` passed 3/3 after each code commit; the full suite ran once, at the last code commit.
