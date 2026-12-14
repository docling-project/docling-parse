# Testing

The details of the test suite, its reference data and its render checks are in
[tests/README.md](https://github.com/docling-project/docling-parse/blob/main/tests/README.md). This page lists the
commands.

## Python tests

The self-contained tests need no downloaded data and run in a few minutes at most:

```sh
uv run pytest tests/test_unit_*.py -q
```

The tests that measure process memory or depend on a time window are in `tests/test_measured_*.py`. The automated
checks do not run them; run them when you want them, on a quiet machine:

```sh
uv run pytest tests/test_measured_*.py -q
```

The full suite also runs the regression tests. They download a pinned snapshot of the regression documents from
Hugging Face at the start of the session:

```sh
uv run pytest
```

The automated checks run the regression tests in two worker processes:

```sh
uv run pytest -v -n 2 --dist loadfile tests/test_regression_*.py
```

The render tests compare against images made with the [system fonts](../getting_started/installation.md#system-fonts)
installed. The automated checks also pin the CJK font with `DOCLING_PDF_CJK_FALLBACK_FONT`.

## Native tests

The C and C++ tests run with `ctest` on a native build with the test option on:

```sh
cmake -S . -B build-native-tests -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON
cmake --build build-native-tests --config Release --parallel
ctest --test-dir build-native-tests -C Release --output-on-failure
```

They include the plain C program `tests/c/c_consumer.c`, the C++ SDK conformance test, the thread and
cancellation tests, the export check (the library exports `dpdf_*` and nothing else) and the command-line tests.

## Rust tests

The Rust tests link the library of a native build:

```sh
DOCLING_PDF_LIB_DIR=$PWD/build-native DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources \
  cargo test --manifest-path rust/Cargo.toml --locked
```

The automated checks run them on stable Rust and on the oldest supported version, 1.75.

`rust/docling-pdf-sys/src/bindings.rs` is generated from `include/docling_pdf.h` and committed. After a change to
the header, run `rust/docling-pdf-sys/bindgen.sh` with the generator version it names, and commit the result.

## Conformance tests

The same conformance cases run in every language. They are the PDFs and the table `slice.tsv` in
`tests/conformance/`, and the specification describes them in [§10](../api/spec.md#10-conformance). They run in:

- Python: `tests/test_unit_native_conformance.py`, part of the unit tests,
- C: `tests/c/c_consumer.c`, and C++: `tests/cpp/test_sdk_conformance.cpp`, both in `ctest`,
- Rust: `rust/docling-pdf/tests/conformance.rs`, part of `cargo test`.

## Style checks

The style checks (formatting, linting, type checks and the lock-file check) run with pre-commit:

```sh
uv run pre-commit install
uv run pre-commit run --all-files
```
