# Step 2b external review prompt

You are an independent reviewer of **step 2b (Python-free core target)** in the git repository at
`<repo>`. You did not write this change. Judge it on the evidence, and trust
neither the implementers' reports nor this prompt.

**You are read-only.** Do not modify, create or delete any file, and do not build, install or run tests. The
sandbox does not allow writes. Use `git show`, `git diff`, `git grep`, `git ls-files` and file reads. Print your
review to stdout.

## Context

docling-pdf is a fork of docling-parse that is being turned into a standalone native PDF library. Its layers are a
native core, a C ABI, a header-only C++ SDK and a nanobind Python binding. Step 2b makes the core independent of
Python. It is the precondition for the C ABI (step 3b) and for Rust and other bindings. Until step 5b, the pybind11
module keeps working on top of the core.

2b ran as two serial sub-steps, reviewed together (ledger L23):
- **2b.1** `29cc304..aadd794`: the native engine headers move from `src/pybind/` to `src/engine/`. Byte input
  becomes a span with exactly one copy instead of `pybind11::object`. The GIL release around worker joins moves
  from the core to the binding.
- **2b.2** `0c6d11c..193ee6d`, report `1477a75`: native asset lookup. The order is a C++ setter, then the
  `DOCLING_PDF_RESOURCES` environment variable, then the folder beside the loaded native library (`dladdr` /
  `GetModuleHandleExW`), once per process. The compile-time `ROOT_PATH` source-tree fallback is deleted (L24).
  pybind11 and Python sit behind `DOCLING_PDF_BUILD_PYTHON` (default ON). `threaded_cancellation` no longer links
  `pybind11::embed`.

Between those commits the host made docs-only commits: `c836fbc`, `a94b394`, `238e4c0`, `31a151c`, `6769962`.
They add plan §13.5, ledger L26/L27 and HOST-PROMPT notes. Review them only as described under "Also check".

## Resources

- `docs/plans/LEDGER.md`: decisions **L23–L27** and the step-log row for 2b. The ledger wins over other docs.
- `docs/plans/standalone-multilanguage-bindings.md` §2 (names), §13.1, §13.2 "Assets (D-N14)", §13.5, §14 "2b"
  (the exit: *core and C++ tests configure, build and pass on a machine where CMake finds no Python*).
- `docs/plans/standalone-multilanguage-bindings.rev2-2026-11-20.md` D-N10 (line ~77) and D-N14 (line ~81, ~520).
- `docs/plans/review/step2b1-implementation-report.md` and `docs/plans/review/step2b2-implementation-report.md`
  (the baselines, the commands, the no-Python proof method and its output, the clean-venv wheel check).
- Full code diff: `git diff a3fb8c4 1477a75 -- . ':!docs/plans'` (`a3fb8c4` is 2b.1's parent); the series:
  `git log --oneline a3fb8c4..1477a75`.

## What to check

1. **Exit (D-N10).** Is the core really Python-free? Look for any remaining include of `pybind11`/`Python.h`, any
   `Py*` call, or any CMake path in the core, the C++ tests or `threaded_cancellation` that needs Python when
   `DOCLING_PDF_BUILD_PYTHON=OFF`. Does `src/pybind/` hold only binding code, except `pdf_reader.h`/`pdf_writer.h`,
   which stay until 5b (L25)? Does the reported proof method actually prove the exit? Say what it misses.
2. **Byte span (2b.1).** Exactly one copy? Is the source buffer's lifetime correct, given that the binding extracts
   the bytes and the core may read them on worker threads? Is the copy, now made under the queue lock, correct and
   free of deadlock? Is the error behaviour for bad input unchanged at the public API? The report names one
   narrow change: the private loader now raises instead of returning False when given a non-stream argument
   while a batch runs. Is it acceptable?
3. **GIL (2b.1).** Is the GIL released at every binding entry that can block on worker joins (unload, unload_all,
   destruction, and others)? Can a worker or a callback ever need the GIL while the binding thread has released it
   and waits, or the other way round (deadlock or a Python call without the GIL)? Do the 4 new GIL tests prove the
   release? `threaded_cancellation` lost its GIL check: is anything now untested?
4. **Asset lookup (2b.2, L24, D-N14).** Lookup order, once-only initialisation and thread safety. Is `dladdr` given
   an address inside the image that holds the code? The core is header-only and compiled into the pybind11 module
   and into each test binary. Check UTF-8 handling on POSIX and wide paths on Windows (the Windows code is **not
   compiled**, so read it carefully). Is the behaviour when nothing is found unchanged and diagnosable? Does the
   wheel layout resolve the same folder as before? Do the setter and `DOCLING_PDF_RESOURCES` really override?
   `ROOT_PATH` removal: does any script, benchmark, app (`run_scaling`), test or doc still assume the
   source-tree fallback?
5. **CMake (2b.2).** `DOCLING_PDF_BUILD_PYTHON` ON and OFF. Do `setup.py`/`local_build.py` and the wheel build stay
   unchanged? `threaded_cancellation`'s environment and arguments. Is `USE_SYSTEM_DEPS` untouched (L11, L12)?
6. **Tests.** Are the new tests meaningful, so that they would fail if the feature broke? Were any assertions
   weakened or tests deleted in 2b?
7. **Minimal scope.** Flag anything added "just in case", any new abstraction, and anything outside L23/L24's scope.
8. **CI question (put to you by the host).** `checks.yml` does not run the new ctest cases or a no-Python build.
   Should CI's threaded-test step build with `DOCLING_PDF_BUILD_PYTHON=OFF` in its own build directory and run all
   ctest cases? Or is that over-engineering for now? Give a recommendation.

**Also check (light):** plan §13.5 and ledger L26/L27 (local verification routes without CI: an arm64 CentOS
Stream 10 container for RHEL 10, a Windows 11 ARM64 UTM VM over SSH). Look only for inconsistencies with the rest
of the plan (§13.4, §14 2e/3c/5c) or claims that cannot hold. Don't review the infrastructure itself.

## Known caveats (do not re-report unless you think they are wrong)

- The 2 pytest failures in `test_unit_performance_report` depend on the environment and predate 2b. The suite
  reports 1289 passed / 2 failed / 15 skipped and ctest 11/11 (reported, macOS arm64).
- CI has never run, because nothing is pushed (Q16 deferred). Windows, Linux x86_64, CPython 3.11–3.14 and the
  RHEL 10 system-deps build are not verified. Linux arm64 was verified only for the no-Python core build, in a
  container.
- The Windows asset-lookup code is first compiled in step 2e, on the UTM VM (§13.5).
- `run_scaling` and the C++ probes now need `DOCLING_PDF_RESOURCES`. That follows from L24.
- Git LFS errors in your log come from the read-only sandbox.

## Output format

1. A verdict: APPROVE, APPROVE WITH CHANGES or REJECT.
2. Numbered findings. Each has a severity (blocking / should-fix / minor), `file:line` evidence, and the concrete
   fix.
3. Your recommendation on the CI question (item 8).
4. What you checked and found correct, briefly.
5. What you could not check.
