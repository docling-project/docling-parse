# Step 4a fix-up report (L67)

This report covers the three fixes decided in L67 (from `review/step4a-external-review-validation.md`), applied on
`main` after `3f0b354`. Nothing else was changed.

## Commits

| Commit | Subject |
|---|---|
| `0adba43` | fix(4a): Rust log setters refuse calls from inside the log callback (L67 (1)) |
| `9e7343c` | fix(4a): Python Parser and its runs share one call mutex (L67 (2)) |
| `61a1563` | test(4a): page-error rows check that every healthy page still arrives (L67 (3)) |
| `6c9df53` | test(4a): ruff format of the page-error row |

Diff stat (`3f0b354..6c9df53`, this report not included): 8 files changed, 157 insertions, 28 deletions.

```
 docs/api/spec.md                       | 10 +++++----
 rust/docling-pdf/src/lib.rs            | 28 +++++++++++++++++++++--
 rust/docling-pdf/tests/conformance.rs  | 17 +++++++++++---
 rust/docling-pdf/tests/log_callback.rs | 26 ++++++++++++++++++++-
 src/python/native.cpp                  | 26 ++++++++++++---------
 tests/c/c_consumer.c                   | 23 +++++++++++++++----
 tests/cpp/test_sdk_conformance.cpp     | 14 ++++++++++--
 tests/test_unit_native_conformance.py  | 41 ++++++++++++++++++++++++++++++++--
```

## (1) Rust: the log setters refuse calls from inside the callback

**Change** (`rust/docling-pdf/src/lib.rs`):
- A `thread_local!` flag, `IN_LOG_CALLBACK: Cell<bool>`, is const-initialised and has no destructor.
- The trampoline sets the flag around the callback and restores the previous value afterwards. It restores rather
  than clears because a callback that logs re-enters the trampoline.
- `set_log_callback` and `set_log_level` return `ErrorKind::InvalidArgument` ("called from the log callback") right
  after `require_abi()`, before they take any lock or call C.
- Doc comments and spec §1.10 each gained one sentence.

**Test** (`rust/docling-pdf/tests/log_callback.rs`): a new section at the end of the existing single-process test.
- A callback calls `set_log_level(Error)` once, then `set_log_callback(None)`, and records both error kinds.
- Expected: `[InvalidArgument, InvalidArgument]`; afterwards, unsetting from outside the callback works.
- The callback uses only statics, so with the bug back the test fails cleanly instead of crashing.

**Bug put back** (the flag check disabled with `if false && …`, then restored):
- 1.100.1: FAILED, `left: []`, `right: [InvalidArgument, InvalidArgument]`.
- 1.75.0: FAILED, same output.
- With the flag in place, both toolchains pass.

## (2) Python: a parser and all its runs share one call mutex

**Change** (`src/python/native.cpp`):
- `guarded<T>` holds `std::shared_ptr<std::mutex>`.
- `py_run` takes that pointer at construction (`new py_run(…, p.m)`) and uses it as its `call_m`. It is shared,
  because a run can outlive its parser object.
- `cancel()`/`cancel_document()` still take no call mutex, and `close()` still cancels first, then takes the
  mutex. `ptr_m` stays per run.
- The GIL is still released before the mutex is taken, and the log drain still runs after the mutex is released.
- The file header and spec §1.9 now say "a `Parser` and all its runs share one call mutex".

**Test** (`test_parser_call_waits_for_run_next`, `tests/test_unit_native_conformance.py`). It runs in a subprocess
with `timeout=60` and uses the existing slow-page PDF.
- The main thread blocks in `run.next()`.
- A helper thread calls `parser.load()` after 0.3 s.
- Expected: the load waits for `next()`, then detaches the finished run and succeeds. The test asserts the page,
  the load's result, and `run.next() is None`.

**Bug put back:** the new test was run against the module installed before the fix (built 13:11, separate
mutexes). It FAILED: the helper raised `InvalidArgumentError: cannot load while a run is running`, and the main
thread's `assert loaded` raised `AssertionError`. After the rebuild it passes.

**Module freshness (B29):**
- `uv sync --reinstall-package docling-pdf` exited 0 (15:04 to 15:10).
- `native.cpp` was last modified at 15:03:37.
- `build/CMakeFiles/_native.dir/src/python/native.cpp.o` was rebuilt at 15:09.
- The installed `docling_pdf/_native.cpython-315-darwin.so` is from 15:10:07.

## (3) Page-error rows: the failing request first, then the exact set of healthy pages

**Change:**
- In all four runners, the `page_error` row now starts its run with two requests: `pages(doc, [n])` first, then
  `range(doc, 1, n−1)`. It asserts one error at page `n` (as before) and healthy pages exactly `1 … n−1`:
  - Python: `sorted(healthy) == list(range(1, n))`.
  - C: a bitmask.
  - C++: a sorted `std::vector`.
  - Rust: a sorted `Vec`.
- The TSV and the verb are unchanged (L63 rule 1). spec §10's row text says what is checked.
- The C runner's loop now stops on any state other than `PAGE` or `PAGE_ERROR`. Before, it spun forever on
  `CANCELLED`.

**Bug put back once (C runner):** the runner was changed to skip the healthy pages. ctest `c_consumer` and
`c_consumer_comma_locale` FAILED with `line 85 (damaged_page.pdf page_error): a healthy page is missing`, and
passed again after the change was restored and rebuilt.

## Verification (L40, once at the end, macOS arm64)

| Command | Result |
|---|---|
| `cargo +1.100.1 test --manifest-path rust/Cargo.toml --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | 16 passed, 0 failed (conformance 1, log_callback 1, threads 3, layout 2, doctests 9) |
| same with `cargo +1.75.0` | 16 passed, 0 failed |
| `cargo +1.100.1 fmt --check`, `cargo +1.100.1 clippy --all-targets --locked` | clean, 0 warnings |
| `.venv/bin/python -m pytest -q tests/test_unit_native_conformance.py tests/test_unit_threaded_cancellation.py tests/test_unit_threaded_page_range.py tests/test_unit_resource_lookup.py` | 122 passed (the conformance file alone: 98 passed) |
| `/tmp/step3b1/build-py`: `make -j8 && ctest` | 20/20 passed |
| `/tmp/step3b1/build-native`: `make -j8 && ctest` | 12/12 passed |
| `uv run pre-commit run --all-files` | the first run reformatted one line (committed as `6c9df53`); the second run passed everything |

## Not verified

- Windows/MSVC, x86-64, CI, the RHEL/system-qpdf route, and the containers: not run, as the brief said.
- No thread-sanitizer or address-sanitizer run.
- The bug-put-back check for (3) was run in the C runner only, as the brief asked ("once").
- The Finding 2 race itself, a terminal run's `next()` racing a load, cannot be reproduced without an inserted
  pause. The test proves the shared lock instead; the validation reproduced the race in C with a pause.

## Scratch

`/tmp/step4a-validation/` (the validation reproductions) has been removed. Build logs are kept at
`/tmp/step4a-fixup-sync.log`, `/tmp/step4a-fixup-buildpy.log` and `/tmp/step4a-fixup-buildnative.log`.
