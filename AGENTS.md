# AGENTS.md

A short guide for coding agents that work on docling-pdf. Humans: read [CONTRIBUTING.md](CONTRIBUTING.md) and the
[developer guide](docs/development/index.md) too; they have the details.

## What docling-pdf is

A standalone native library and command-line tool that parses PDFs, renders pages to images and edits PDFs. It has
a C interface, a header-only C++ SDK, a Python package and Rust crates. Docling is its biggest user.

The layers:

1. the native core in C++ (`src/parse/`, `src/render/`, `src/edit/`, `src/engine/`);
2. the C interface (`include/docling_pdf.h`, implemented in `src/capi/`): the one stable boundary. Every binding goes
   through it, and the library exports `dpdf_*` and nothing else;
3. the header-only C++ SDK on the C interface (`include/docling_pdf.hpp`);
4. the Python module on the C++ SDK (nanobind, `src/python/`), and the Python package `docling_pdf/`;
5. the Rust crates on the C interface (`rust/docling-pdf-sys/`, `rust/docling-pdf/`).

Also: the command line in `app/`, the tests in `tests/`, the user docs in `docs/`, and the API specification in
`docs/api/spec.md`.

## Build and test

These are the commands of `docs/development/` and the automated checks (`.github/workflows/checks.yml`).

```sh
uv sync                                              # build the package in place, with every development tool
uv run --no-sync python local_build.py               # build again after a C++ change (incremental)
cmake -P cmake/conformance_fixtures.cmake            # fetch tests/conformance/ (the unit tests, ctest and cargo read it)
uv run pytest tests/test_unit_*.py -q                # the self-contained tests
uv run pytest -v -n 2 --dist loadfile tests/test_regression_*.py   # the regression tests (download a pinned corpus)
uv run pre-commit run --all-files                    # formatting, lint, type checks, lock file

cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON
cmake --build build-native --config Release --parallel
ctest --test-dir build-native -C Release --output-on-failure

DOCLING_PDF_LIB_DIR=$PWD/build-native DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources \
  cargo test --manifest-path rust/Cargo.toml --locked   # also with cargo +1.75, the oldest supported Rust
```

`tests/README.md` explains the test kinds (`test_unit_*`, `test_regression_*`, `test_measured_*`) and the reference
data. The memory, data-race and fuzz checks are in `docs/development/testing.md`.

Generated files are committed. After a change to the Python binding, generate `docling_pdf/_native.pyi` again (the
stubgen command in `docs/development/building.md`). After a change to `include/docling_pdf.h`, run
`rust/docling-pdf-sys/bindgen.sh`.

## Conventions

- **Pages are 1-based** in every request, result and error, in every language. Table rows are 0-based. The one
  0-based page API is `docling_pdf.compat.pypdf`.
- **The C interface is the one stable boundary.** Its rules for change are in `docs/api/spec.md` §1.6: within one 0.x
  minor (and within ABI 1 from 1.0 on), the surface grows only by added functions and by members appended to the
  input structs.
- **Every API change reaches all four languages**: C, C++, Python and Rust, with the specification and the
  conformance cases in `tests/conformance/`. Every language runs the shared tables; the `*_output.tsv` tables
  run in C only.
- **One way per operation.** Validate arguments once, at the C interface.
- **PDF input is not trusted.** Limit each number a document declares (sizes, counts, depths) before you allocate
  or loop on it. An input over a limit is a typed error, never a crash. Each guard gets a small hostile test file
  that fails without it.
- **Output fidelity.** The reference data in the regression corpus is the oracle for text, images and renders.
  Never skip, regenerate or edit a reference to make a test pass. A change that alters output lists the pages that
  change and says why (see "Ground truth" and "Rendering changes" in CONTRIBUTING.md).
- **Every fix comes with a test** that fails without the fix.

## Commits and docs

- Sign off every commit as yourself (`git commit -s`, the Developer's Certificate of Origin).
- Stage files by name. Do not commit build output, local machine paths or private data.
- One topic per pull request.
- Write docs in short, plain sentences.
