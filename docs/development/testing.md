# Testing

The details of the test suite, its reference data and its render checks are in
[tests/README.md](https://github.com/docling-project/docling-pdf/blob/main/tests/README.md). This page lists the
commands.

## Python tests

The self-contained tests read the conformance fixtures in `tests/conformance/`, which live in the regression
dataset on Hugging Face. Fetch them once, and again after a change of `HF_DATASET_REVISION` in `tests/constants.py`;
pytest names this command when a fixture is missing or the pin has changed:

```sh
cmake -P cmake/conformance_fixtures.cmake
```

They need no other downloaded data and run in a few minutes at most:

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
The configure fetches the conformance fixtures itself (with network on the first run); the sanitizer, fuzz and
Rust commands below read the same folder.

## Memory, data-race and fuzz checks

The automated checks do not run these; run them by hand before a release, on a quiet machine. The memory and
leak checks need Linux (the address checker of Apple's compiler has no leak check); an arm64 or x86-64 Ubuntu 24.04
container with `clang`, `libclang-rt-18-dev`, `llvm`, `g++`, `cmake`, `ninja-build`, `git` and `zlib1g-dev` is
enough. Cap the container's memory (`docker run --memory 12g`) and build with at most three jobs in 12 GiB: the
instrumented compile of the C interface needs about 2 GiB per job.

Memory errors, undefined behaviour and leaks, with the fuzz program built as well (clang):

```sh
F="-fsanitize=address,undefined,fuzzer-no-link -fno-omit-frame-pointer -g"
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_FLAGS="$F" -DCMAKE_CXX_FLAGS="$F" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined -fsanitize-link-c++-runtime -lstdc++" \
  -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address,undefined \
  -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_FUZZERS=ON
cmake --build build-asan --parallel 3
printf 'pointer-overflow:*/blend2d/*\nfunction:*/blend2d/*\n' > /tmp/ubsan.supp
export ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1:suppressions=/tmp/ubsan.supp
ctest --test-dir build-asan --output-on-failure
build-asan/run_lifecycle tests/conformance docling_pdf/pdf_resources 200
```

The C programs (`c_consumer`, the fuzz program) link the C++ part of the undefined-behaviour runtime through the
extra linker flags. The suppressions skip two reports inside Blend2D (pointer arithmetic on an empty path and a call
through a cast function pointer). The render rows of `c_consumer` and `sdk_conformance` need the
[system fonts](../getting_started/installation.md#system-fonts). `install_consumers` fails in this build, as its
consumers are built without the sanitizer flags.

Data races (macOS or Linux; not together with the address check):

```sh
F="-fsanitize=thread -g -O1"
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_FLAGS="$F" -DCMAKE_CXX_FLAGS="$F" \
  -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=thread \
  -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON
cmake --build build-tsan --parallel
ctest --test-dir build-tsan --output-on-failure
build-tsan/run_lifecycle tests/conformance docling_pdf/pdf_resources 200
```

The `docling-pdf` command is not included yet; it is added later, together with the release packages. Then, in
both builds (shown for the data-race one), a batch command of it runs its writer pool and its threads:

```sh
DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources build-tsan/docling-pdf text tests/conformance --recursive \
  --threads 2 -o /tmp/batch-text
DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources build-tsan/docling-pdf render tests/conformance --recursive \
  --threads 2 -o /tmp/batch-render
```

Exit code 2 is expected there (the folder holds damaged and locked files); a sanitizer report is the failure.

The fuzz program `tests/fuzz/fuzz_c_api.c` (`-DDOCLING_PDF_BUILD_FUZZERS=ON`, off by default, clang only) feeds
each input to the C interface as a PDF: parser load, document info, the first four pages with every page table and
a small render, then the editor's page 1 and a write to bytes. Seed it with a few PDFs and cap its time and memory:

```sh
mkdir -p /tmp/fuzz-corpus && cp tests/conformance/*.pdf /tmp/fuzz-corpus/
DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources \
  build-asan/fuzz_c_api /tmp/fuzz-corpus -max_total_time=1200 -rss_limit_mb=4096 -timeout=60 -max_len=262144
```

A crash, leak or timeout leaves its input as `crash-*`, `leak-*` or `timeout-*`; run the program on that file to
repeat it.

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

The same conformance cases run in every language. They are the PDFs and the tables `slice.tsv`, `docinfo.tsv`,
`editor.tsv` and `editor4f.tsv` in `tests/conformance/`, and the specification describes them in
[§10](../api/spec.md#10-conformance). Each table has an output table (`slice_output.tsv` and so on) with the rows
that check only what the engine computes; only C runs those. They run in:

- Python: `tests/test_unit_native_conformance.py`, part of the unit tests,
- C: `tests/c/c_consumer.c`, and C++: `tests/cpp/test_sdk_conformance.cpp`, both in `ctest`,
- Rust: `rust/docling-pdf/tests/conformance.rs`, part of `cargo test`.

## Style checks

The style checks (formatting, linting, type checks and the lock-file check) run with pre-commit:

```sh
uv run pre-commit install
uv run pre-commit run --all-files
```
