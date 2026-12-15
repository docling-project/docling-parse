# External check: four small fixes (L324)

You check, read-only, one small commit of docling-pdf. Repository: the current directory, branch `docling-pdf`.
Do not modify any file. Write your answer to stdout.

## Context

docling-pdf is the standalone successor of docling-parse: a native PDF library with a C ABI, a C++ SDK, a nanobind
Python binding, a Rust binding and an experimental command-line tool. The owner approved four small fixes. They
align the docs with the code, or the code with the docs. See `docs/plans/LEDGER.md` row L324 and backlog rows
B131, B134 and B135.

The commit is `361798c` (`git show 361798c`):

1. The CLI help says "Experimental:" instead of "Experimental in v1" (`app/docling_pdf_cli.cpp`), with its test
   (`tests/test_unit_cli.py`).
2. The comment in `CMakeLists.txt` about the Visual Studio generator now says that a build without `--config`
   asks for Debug and fails.
3. Three docs pages (`docs/editing.md`, `docs/performance_benchmarks.md`, `docs/quality_benchmarks.md`) link to
   `scripts/benchmarking/README.md` by a full GitHub address instead of a path outside `docs/`.
4. Python `Rect` gets a `__repr__` (`src/python/native.cpp`). The stub `docling_pdf/_native.pyi` is regenerated
   with `nanobind.stubgen`, and a test is added (`tests/test_unit_python_editor.py`).

Already run: the build; the editor and CLI tests, 191 passed; pre-commit on the changed files; the docs site
build, with no warnings.

## What to check

1. Is each change correct and complete? Does anything else still say "Experimental in v1": help text, tests,
   docs (not `docs/plans/`)? Is the CMake comment now true? Check what CMake does with `CMAKE_CONFIGURATION_TYPES`
   restricted to Release when `cmake --build` is called without `--config`. Do the anchors
   `#editing-benchmark` and `#quality-benchmarking` exist in `scripts/benchmarking/README.md`?
2. The `__repr__`: does `nb::str(...).format(...)` with `{!r}` give Python's float repr for each value, also for
   NaN, infinity and negative zero? Does it match the stub, and does the stub match what `nanobind.stubgen` would
   produce (the drift check in `.github/workflows/checks.yml`)? Is a Python-only `__repr__` consistent with the
   project's rule that every API change lands in all four languages (U1)? Rust's `Rect` derives `Debug`. Is a repr
   an API change at all?
3. Privacy: no local machine paths, host or VM names, private repo names, personal data or credentials in the
   changed files or the commit message.

## Output

For each finding: a severity (BLOCKER, MAJOR, MINOR), the file and line, what is wrong, the evidence, and a
suggested fix. End with a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES.
