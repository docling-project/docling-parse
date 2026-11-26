# Step 2b.1 (native engine out of `src/pybind/`): implementation report

- Scope: ledger L23 (2b.1 part only), plan §14 "2b" and §13.1, rev 2 D-N10. Not in scope and not touched (L23, L24): asset lookup, `ROOT_PATH`, `find_package(pybind11)`, `threaded_cancellation`'s link to `pybind11::embed`, `USE_SYSTEM_DEPS`.
- Base: `19d68d9` on `main`. Result: `c4169e4..6244ef0` (3 commits), then this report as the last commit. Nothing pushed; no branch, worktree or config edit; `LEDGER.md` not edited.
- Verdict: **done.** The engine headers live in `src/engine/`; the threaded loaders take a `std::span<const std::byte>` and copy it once; the GIL release for worker joins sits in the binding. The moved headers include no pybind11 and no `Python.h` and call no `Py*` function. Their only remaining Python dependency is `docling_resources` (§6), which 2b.2 removes.

## 1. Environment and commands

Same host and commands as step 2a (`step2a-implementation-report.md` §1-2): macOS 27.0 arm64, Apple clang, CPython 3.15.0 from `uv.lock`, bundled dependencies. The script `/tmp/step2b1/check.sh <label>` ran these four checks in order, each time from scratch:

1. **Clean build:** `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`
2. **ctest**, in a freshly deleted `/tmp/step2b1/build-cpp`: `uv run --no-sync cmake -S . -B /tmp/step2b1/build-cpp -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DDOCLING_PDF_BUILD_STRUCTURE_TESTS=ON -DDOCLING_PDF_BUILD_MEMORY_PROBE=ON -DDOCLING_PDF_BUILD_BLEND2D_TESTS=ON -DPYBIND11_FINDPYTHON=ON -DPython_EXECUTABLE=.venv/bin/python3 -Dpybind11_DIR=$(.venv/bin/python -m pybind11 --cmakedir)`, then `cmake --build /tmp/step2b1/build-cpp --parallel 14` and `ctest --test-dir /tmp/step2b1/build-cpp --no-tests=error --output-on-failure`
3. **Full suite:** `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs`. The sorted `SKIPPED`/`FAILED`/`ERROR` lines are diffed against the baseline.
4. **Lint:** `uv run --no-sync pre-commit run --all-files` (ruff format, ruff check, mypy, `uv lock --check`)

All runs were started in the background. Logs are in `/tmp/step2b1/` (`build-*.log`, `cmake-*.log`, `ctest-*.log`, `pytest-*.log`, `sf-*.txt`, `precommit-*.log`).

## 2. Results

| Check | Baseline `19d68d9` | `c4169e4` (move) | `a1951e1` (byte span) | `6244ef0` (GIL) |
|---|---|---|---|---|
| clean build | ok | ok | ok | ok |
| ctest | 9/9 | 9/9 | 9/9 | 9/9 |
| pytest | **1281 passed, 2 failed, 15 skipped** (574 s) | 1281 / 2 / 15 (572 s) | 1281 / 2 / 15 (598 s)¹ | **1287 passed, 2 failed, 15 skipped** (575 s) |
| `SKIPPED`/`FAILED` lines vs. baseline | 16 lines | identical | identical | identical |
| pre-commit | all passed | all passed | all passed | all passed |

The 2 failures are the known environment-dependent `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[after-sync-cached Python version]` and `[compatible-CMake cache paths are compatible]`, in every run. The 6 extra passes at `6244ef0` are the new tests: 2 in `a1951e1` and 4 in `6244ef0` (§5).

¹ The full suite at `a1951e1` ran before I added its 2-test case `test_threaded_non_stream_argument_raises` to the commit. Before committing, that test ran on the same build with `tests/test_unit_load_failure.py` and `tests/test_unit_threaded_cancellation.py` (18 passed), and ruff and mypy were clean. It passes in the full run at `6244ef0`. The commit changes no build input after the full run.

**sdist:** `uv build --sdist` at `6244ef0` contains `src/engine/` (all 6 headers) and the 5 files left in `src/pybind/`. `MANIFEST.in` has `recursive-include src *`, so it needed no change.

## 3. Commits

| Hash | Subject | Content |
|---|---|---|
| `c4169e4` | refactor(2b.1): move the native engine headers from src/pybind to src/engine | 6 `git mv` (§4). Include paths `<pybind/X.h>` → `<engine/X.h>` in the moved headers, `src/pybind/{edit_bindings,pdf_reader,pdf_writer}.h`, `app/pybind_parse.cpp` and `tests/cpp/test_threaded_cancellation.cpp`. The include guards of the moved headers go from `PYBIND_*` to `ENGINE_*`. No code change. |
| `a1951e1` | refactor(2b.1): the threaded loaders take a byte span; the binding reads the stream | `docling_threaded_base::load_document_from_bytesio(key, std::span<const std::byte> data, …)`. The binding reads the stream (`read_bytes_io`). New test `test_threaded_non_stream_argument_raises` (parser and renderer). |
| `6244ef0` | refactor(2b.1): release the GIL for worker joins in the binding, not in the core | The `gil_scoped_release` / `Py_IsInitialized` / `PyGILState_Check` / `Py_IsFinalizing` block and `#include <pybind11/gil.h>` leave `join_workers`. They move to the binding's `worker_join_gil_release`, used by `unload_document`, `unload_all_documents` and a holder deleter for destruction. The C++ test and the new Python test are in this commit too (§5). |

Each commit used `git commit -s --trailer "Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"` with the configured identity.

## 4. File moves and layout

| Old | New |
|---|---|
| `src/pybind/docling_threaded_base.h` | `src/engine/docling_threaded_base.h` |
| `src/pybind/docling_threaded_parser.h` | `src/engine/docling_threaded_parser.h` |
| `src/pybind/docling_threaded_renderer.h` | `src/engine/docling_threaded_renderer.h` |
| `src/pybind/docling_threaded_results.h` | `src/engine/docling_threaded_results.h` |
| `src/pybind/docling_editor.h` | `src/engine/docling_editor.h` |
| `src/pybind/native_memory.h` | `src/engine/native_memory.h` |

`src/pybind/utils/` holds only `pybind11_json.h`, which is pybind11 code, so it stays. `src/pybind/` now holds `docling_resources.h`, `edit_bindings.h`, `pdf_reader.h`, `pdf_writer.h` and `utils/pybind11_json.h`. Binding code also lives in `app/pybind_parse.cpp`.

**Why `src/engine/`.** `src/` has one directory per subsystem (`parse/`, `render/`, `edit/`), each with an umbrella header at the top (`parse.h`, `render.h`, `edit.h`). The moved classes belong to none of the three: they drive all of them. The threaded parser and renderer orchestrate `parse` and `render`, and `docling_editor` combines `edit`, `parse` and `render`. The plan's own word for them is "engine" (§13.1 "The engine stays header-only behind `docling_pdf_core`"; D-N10 "Python-free engine classes"). I did not use `src/core/` because `parse/`, `render/` and `edit/` are core as well, and `docling_pdf_core` is their shared INTERFACE target. I added no umbrella `engine.h`: nothing needs one. CMake needed no edit: `subdirlist` already puts every `src/*` directory on the include path (`CMakeLists.txt:161-166`), and the configure log lists `src/engine`.

## 5. Design

### Byte input (`a1951e1`)

- **Core** (`src/engine/docling_threaded_base.h:101`, `:366-381`): `load_document_from_bytesio(std::string key, std::span<const std::byte> data, password, page_numbers, page_range)`. The code is C++20 (`CMAKE_CXX_STANDARD 20`), and `src/third_party/pdfium_jbig2.h` already uses `std::span`. The core locks, validates the load state, then makes **the one copy**: `std::make_shared<std::string>(reinterpret_cast<const char*>(data.data()), data.size())`. That `shared_ptr<std::string>` is what `pdf_decoder<DOCUMENT>::process_document_from_bytesio` already takes. The caller keeps ownership of `data`. The method name is unchanged (no renames).
- **Binding** (`app/pybind_parse.cpp:396` `read_bytes_io`, used by both `load_document_from_bytesio` lambdas): the same code that used to be in the core. If the object has no `read`, it raises `RuntimeError("Expected a BytesIO object")`. Then `seek(0)`, then `pybind11::bytes data = read()`, so a non-`bytes` result raises the same pybind11 `TypeError` as before. A `std::string_view` over the `bytes` object becomes `std::as_bytes(std::span(view))`, which copies nothing. The `bytes` object outlives the call. The GIL stays held during the load, as before.
- Copies: Python `read()` makes its `bytes`, then the core copies once. Before, `data.cast<std::string>()` made the same single copy, inside the core.
- The core used to check the state, call Python, then check again (a `read()` callback can start the batch). It now checks once, under the lock, after the binding has read the stream. `test_start_during_stream_read_rejects_load` (a `read()` that starts the batch) still gets "Cannot load documents while a threaded batch is active or closing". The copy now happens under `queue_mutex`. That costs nothing: a load is only allowed while no batch runs, so no worker contends for the lock, and the decode already ran under it.

### GIL (`6244ef0`)

- **Removed from the core:** the `std::optional<pybind11::gil_scoped_release>` block in `join_workers` and `#include <pybind11/gil.h>`. `join_workers` now only joins.
- **Added to the binding** (`app/pybind_parse.cpp:359` `worker_join_gil_release`): the moved logic, byte for byte. It releases the GIL only if `Py_IsInitialized() and PyGILState_Check()` and Python is not finalizing (`Py_IsFinalizing`, or `_Py_IsFinalizing` before 3.13). It is used in three places:
  - `unload_document` and `unload_all_documents` of `_threaded_pdf_parser` and `_threaded_pdf_renderer` (`:1118`, `:1129`, `:1390`, `:1396`): an RAII guard at the start of each lambda. These are the two public paths into `join_workers_for_unload`.
  - **Destruction** (the third path, `~docling_threaded_*` → `shutdown_workers` → `join_workers`): both classes now use the holder `std::unique_ptr<T, delete_without_gil<T>>` (`:386`, `:962`, `:1276`). Its deleter creates the same guard and then calls `delete`. pybind11 runs the holder deleter in `tp_dealloc` with the GIL held, which is where the old code released it.
- Differences from before, both harmless: (1) the GIL is now released for the whole unload or delete call, not only around the `join`. The parts that run without the GIL in addition are the native queue and map work under `queue_mutex`, which touches no Python object, so the lock order can no longer be GIL then mutex. (2) It is also released when there are no workers to join.
- The other `join_workers` caller, `shutdown_workers`, is reached only from the destructors.

### GIL proof

- **New Python test** `tests/test_unit_threaded_cancellation.py::test_worker_join_releases_the_gil[{unload,destroy}-{parse,render}]` (4 cases, about 1 s each). A child process sets `sys.setswitchinterval(100)`, so the main thread hands over the GIL only when it blocks. A worker gets one slow synthetic page (30 000 `Tj`). Then the main thread joins it with `cancel` + `unload` or `del parser`, while a second Python thread records a heartbeat every 1 ms. The test asserts that a heartbeat falls inside the join. It runs in a child process for the same reason as `test_destroy_after_cancelling_one_document`: the switch interval and any hang stay out of the xdist worker.
- **Negative control:** I commented out `release.emplace()` in `worker_join_gil_release`, rebuilt `pdf_parsers`, and copied it in. All 4 cases failed (`no heartbeat in 0.34-0.57 s`). With the release restored, all 4 passed. Earlier, against the baseline build (release still in the core), the same test passed 4/4. The source was restored, and the clean `6244ef0` run above built from the committed tree.
- **C++ test** `tests/cpp/test_threaded_cancellation.cpp`: two helper threads used to take `pybind11::gil_scoped_acquire` to prove that the core released the GIL. Now the core does not touch the GIL, so with the scoped interpreter holding it, those threads would have waited until the 5 s timeout. I removed the two `gil_scoped_acquire` lines. Three names that mentioned Python or the GIL changed to match: `cancel_wakes_reader_and_unload_releases_gil` → `cancel_wakes_reader_and_unload_unlocks_while_joining`, `python_thread` → `helper_thread`, and the two "…the Python helper thread run" messages → "…the helper thread run". The test still proves the core property: unload drops `queue_mutex` while it joins (`scheduled_number_of_pages`, `has_tasks`, and a refused second unload run meanwhile), and destruction with a full result queue does not deadlock. The `pybind11::embed` link and the interpreter stay; 2b.2 removes them.

## 6. Grep exit check and the `docling_resources` dependency

On `6244ef0`:

```
$ git grep -nE 'pybind11|Python\.h|Py[A-Z_][a-zA-Z_]*\(' -- src/engine/
$ echo $?
1
```

It prints nothing. The documented `docling_resources` dependency does not match the pattern, so here is all of it:

```
$ git grep -n 'docling_resources\|get_resources_path' -- src/engine/
src/engine/docling_editor.h:29:#include <pybind/docling_resources.h>
src/engine/docling_editor.h:65:  class docling_editor: private docling_resources
src/engine/docling_editor.h:437:    docling_resources(),
src/engine/docling_editor.h:461:      pdflib::pdf_resource<pdflib::PAGE_FONT>::initialise({{key, get_resources_path()}}, timings);
src/engine/docling_threaded_base.h:33:#include <pybind/docling_resources.h>
src/engine/docling_threaded_base.h:79:  class docling_threaded_base : public docling_resources
src/engine/docling_threaded_base.h:214:    docling_resources(),
```

- **What the core still needs:** the base class `docling::docling_resources` from `src/pybind/docling_resources.h`, in `docling_threaded_base` (public base) and `docling_editor` (private base). Its constructor runs `PyImport_ImportModule("docling_pdf")` to find the package folder and sets the resources directory, so it needs an initialised interpreter and the GIL. The editor also calls its `get_resources_path()`. Through that one include the engine still pulls in `Python.h` transitively, so a Python-free build is not possible yet: that is 2b.2's exit criterion, not 2b.1's.
- **Isolation check** (not committed): a stub `pybind/docling_resources.h` keeps the same class and `get_resources_path()` without Python and comes first on the include path. With it, a translation unit that includes `engine/docling_threaded_parser.h`, `engine/docling_threaded_renderer.h`, `engine/docling_editor.h`, `pdf_reader.h` and `pdf_writer.h` compiles (`-fsyntax-only`, the Python-free include path of `run_scaling.exe`, `#error` if `Py_PYTHON_H` or `PYBIND11_VERSION_MAJOR` is defined). It explicitly instantiates both `docling_threaded_base` specialisations and calls the new span loader. So 2b.2 can replace that one header and the two base-class uses, and nothing else in the engine needs Python.
- The other matches of a wider `pybind|python|gil` grep in `src/engine/` are comments only (`docling_editor.h:54`, `docling_threaded_base.h:115`, `:176`).

## 7. Deviations and judgment calls

- **D1 (order of the bad-input check during an active batch).** The stream is now read in the binding, before the core checks the load state. The private `_threaded_pdf_parser`/`_threaded_pdf_renderer.load_document_from_bytesio`, called with **both** a non-stream argument **and** a batch already running, now raises `RuntimeError("Expected a BytesIO object")`. Before, it returned `False` and recorded the batch-active load error. With a valid stream during an active batch, `read()` is now called before the load is refused (the result is the same `False` with the same load error). The public `DoclingThreadedPdfParser.load` only passes `BytesIO` objects and has already read them for hashing, so the public API is unaffected. Keeping the old order exactly would need a callback from the core into the binding, against the span design the brief asks for.
- **D2 (include guards).** The guards of the moved headers are renamed `PYBIND_*` → `ENGINE_*`, as part of the move. No other identifier changed.
- **D3 (C++ test edit).** See §5: the core can no longer release the GIL, so the C++ test's two GIL acquisitions and the names that described them changed. The GIL property is now proved by the Python test. The C++ test proves the mutex/join property.
- **D4 (new tests).** 2 + 4 test cases (§5). This is why pytest reports 1287 passed instead of 1281. No existing test changed its outcome.
- **D5 (`pdf_reader.h`, `pdf_writer.h`).** They stay in `src/pybind/` as the brief lists them, but they are Python-free C++ facades over `docling_editor`. Their only binding-specific trait is that `edit_bindings.h` binds them. They compile without Python in the §6 isolation check. If D-N10's "`src/pybind/` keeps only bindings" is meant literally, they belong in `src/engine/` too. That is a decision for the host (§9).

## 8. Not verified

- **Platforms:** only macOS arm64 / Apple clang / CPython 3.15. I did not build or test on Linux (glibc `malloc_trim` path of `native_memory.h`), Windows (MinGW or MSVC; `std::as_bytes`/`std::span` there, the `_WIN32` path conversion in the moved header), CPython 3.11-3.14 (the `_Py_IsFinalizing` branch compiles only before 3.13), free-threaded builds, or the cibuildwheel matrix.
- **CI:** nothing pushed.
- **System-library build (`USE_SYSTEM_DEPS`):** not run (out of scope, L11/L12).
- **Wheel install proof:** no clean-venv install like in 2a §5. The package built and installed through `uv sync` and passed the full suite. The sdist file list was checked (§2).
- **pybind11 floor:** the custom-deleter holder and `bytes` → `std::string_view` were compiled only with pybind11 3.1.0 (`pyproject.toml` allows `>=2.13.6`). Both features exist in 2.13, but I did not compile against that version.
- **Finalization path:** destruction while Python is finalizing (the `Py_IsFinalizing` branch) is not covered by a test, before or after. The logic moved unchanged.
- **Suite settings** as in 2a: `-n 8` instead of CI's `-n 2`, `DOCLING_PDF_CJK_FALLBACK_FONT` unset.

## 9. For 2b.2 and the host

- **2b.2:** replace `src/pybind/docling_resources.h` and its two base-class uses (§6) with the native asset lookup (L24). After that, `src/engine/` has no Python dependency left, and `threaded_cancellation` can drop `pybind11::embed`, the `PyConfig` setup and the scoped interpreter in its `main`. Its test bodies no longer need Python after this step.
- **Host decision (D5):** whether `pdf_reader.h`/`pdf_writer.h` should also move to `src/engine/`.
- **Host note (D1):** the narrow ordering change on the private loader, for the review.
