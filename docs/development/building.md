# Building

There are two builds: the Python package, which builds the library and the Python module together, and the native
build, which builds the library, the headers and the command line without Python. Both are driven by
`CMakeLists.txt`. The first configure of a build folder fetches the bundled libraries at the versions pinned in
`cmake/vendor.cmake`, or takes them from `vendor/` when that folder holds their archives (the offline source
release, made by `cmake -P cmake/source_release.cmake`).

## The Python build

`uv sync` builds the package in place (an editable install) the first time. After a change to the C++ code, build
it again with `local_build.py`, the script that `uv sync` runs:

```sh
uv run --no-sync python local_build.py
```

It reuses `build/`, so only the changed files compile again. `--no-sync` keeps `uv run` from installing the package
again first. `uv pip install --force-reinstall --no-deps -e .` also works, but it builds everything again each time.

<!-- not-final: packaging | where the Python build puts its files; recheck with the packaging step (Q150) -->

The build puts the compiled module, the library and the `docling-pdf` binary into `docling_pdf/`, and its build
files into `build/`. These environment variables change it:

| Variable | Effect |
|---|---|
| `BUILD_THREADS` | the number of parallel compile jobs (default 4) |
| `USE_SYSTEM_DEPS` | `ON` links the system libraries (see [below](#the-system-library-build)) |
| `DOCLING_PDF_SYSTEM_<NAME>` | `ON` links one system library, for example `DOCLING_PDF_SYSTEM_QPDF=ON` |
| `CMAKE_ARGS` | more CMake options, for example `-A ARM64` on Windows |
| `CMAKE_GENERATOR` | the CMake generator |

For example:

```sh
BUILD_THREADS=8 uv run --no-sync python local_build.py
```

<!-- not-final: packaging | workaround: remove build/ after a Python switch, because the build folder keeps the Python it was configured for; remove this note when the build detects the switch itself (packaging step) -->
!!! warning "Workaround"
    The build folder remembers the Python it was configured for. After you switch to another Python version, remove
    `build/` before you build again; otherwise the module is built for the old version and does not import.

The Python module's type stubs, `docling_pdf/_native.pyi`, are generated and committed. After a change to the
Python binding (`src/python/`), generate them again with Python 3.15, the version the automated check uses:

```sh
uv run python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi
```

## The native build

```sh
cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF
cmake --build build-native --config Release --parallel
```

This builds `libdocling_pdf`, the `docling-pdf` command and the thread-scaling benchmark `run_scaling.exe`.

`cmake --install build-native --config Release --prefix <prefix>` installs the library, the headers, its
`pdf_resources`, the command, the CMake package, the pkg-config file and the licence files, as described in
[Installation](../getting_started/installation.md#native-build-with-cmake). The benchmark stays in the build folder.

### Options

| Option | Default | Effect |
|---|---|---|
| `DOCLING_PDF_BUILD_PYTHON` | `OFF` | build the Python module (needs Python and nanobind); `local_build.py`, which the wheel and `uv sync` run, passes `ON` |
| `DOCLING_PDF_BUILD_C_API` | `ON` | build the library, the C++ SDK target and the command line |
| `DOCLING_PDF_BUILD_THREADED_TESTS` | `OFF` | build the native tests that `ctest` runs (see [Testing](testing.md#native-tests)); in a checkout, the configure fetches their conformance fixtures |
| `DOCLING_PDF_BUILD_BLEND2D_TESTS` | `OFF` | build the tests of the patched renderer library |
| `DOCLING_PDF_BUILD_STRUCTURE_TESTS` | `OFF` | build the structure concurrency test |
| `DOCLING_PDF_BUILD_MEMORY_PROBE` | `OFF` | build the line-memory probe and its tests |
| `USE_SYSTEM_DEPS` | `OFF` | the default of every `DOCLING_PDF_SYSTEM_*` switch |
| `DOCLING_PDF_SYSTEM_<NAME>` | `USE_SYSTEM_DEPS` | link the system's copy of one library |

## The system-library build

Each `DOCLING_PDF_SYSTEM_*` switch links the system's copy of one library instead of the bundled one. The switches,
the minimum versions and the RHEL 10 packages are listed in
[Installation](../getting_started/installation.md#build-against-the-system-libraries). The automated check
`rhel10-system-deps` in `.github/workflows/checks.yml` builds the Python package this way on CentOS Stream 10 and
checks that the system libraries are the ones linked.
