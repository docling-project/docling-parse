# Building

There are two builds: the Python package, which builds the library and the Python module together, and the native
build, which builds the library, the headers and the command line without Python. Both are driven by
`CMakeLists.txt`. The first configure of a build folder fetches the bundled libraries at the versions pinned in
`cmake/extlib_*.cmake`.

## The Python build

`uv sync` builds the package in place (an editable install) the first time. After a change to the C++ code, build
it again:

```sh
uv pip install --force-reinstall --no-deps -e .
```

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
BUILD_THREADS=8 uv pip install --force-reinstall --no-deps -e .
```

The build folder remembers the Python it was configured for. After you switch to another Python version, remove
`build/` before you build again; otherwise the module is built for the old version and does not import.

The Python module's type stubs, `docling_pdf/_native.pyi`, are generated and committed. After a change to the
Python binding (`src/python/`), generate them again with Python 3.15, the version the CI check uses:

```sh
uv run python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi
```

## The native build

```sh
cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF
cmake --build build-native --parallel
```

This builds `libdocling_pdf`, the `docling-pdf` command and the thread-scaling benchmark `run_scaling.exe`.
`cmake --install build-native --prefix <prefix>` installs them, as described in
[Installation](../getting_started/installation.md#native-build-with-cmake).

### Options

| Option | Default | Effect |
|---|---|---|
| `DOCLING_PDF_BUILD_PYTHON` | `ON` | build the Python module (needs Python and nanobind) |
| `DOCLING_PDF_BUILD_C_API` | `ON` | build the library, the C++ SDK target and the command line |
| `DOCLING_PDF_BUILD_THREADED_TESTS` | `OFF` | build the native tests that `ctest` runs (see [Testing](testing.md#native-tests)) |
| `DOCLING_PDF_BUILD_BLEND2D_TESTS` | `OFF` | build the tests of the patched renderer library |
| `DOCLING_PDF_BUILD_STRUCTURE_TESTS` | `OFF` | build the structure concurrency test |
| `DOCLING_PDF_BUILD_MEMORY_PROBE` | `OFF` | build the line-memory probe and its tests |
| `USE_SYSTEM_DEPS` | `OFF` | the default of every `DOCLING_PDF_SYSTEM_*` switch |
| `DOCLING_PDF_SYSTEM_<NAME>` | `USE_SYSTEM_DEPS` | link the system's copy of one library |

## The system-library build

Each `DOCLING_PDF_SYSTEM_*` switch links the system's copy of one library instead of the bundled one. The switches,
the minimum versions and the RHEL 10 packages are listed in
[Installation](../getting_started/installation.md#build-against-the-system-libraries). The CI job
`rhel10-system-deps` in `.github/workflows/checks.yml` builds the Python package this way on CentOS Stream 10 and
checks that the system libraries are the ones linked.
