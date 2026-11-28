# Step 3c.2 implementation report: `docling_pdf._native` over the C++ SDK (macOS)

Base `37efb01` (tree clean). Inputs: L56 (overrides the scoping report where they differ), L55, L6/L7/L9, U2, U4,
L10, L40, L42, L46, L52–L54; `review/step3c-scoping.md` §1–§4, §7 "3c.2", §8 b2–b11; plan §3 rules 1–5, §4,
§9.2, §9.3, §14 "3c". Route: macOS arm64 (Apple M3 Max), CPython 3.15.0 (`.venv`), Apple clang, CMake 3.31.1.
No Linux, Windows or sanitizer run in this sub-step (brief).

**Verdict: done.** `_native` binds the slice 1:1, every TSV row passes through it, the lifetime rules hold,
the pybind11 module and `docling_pdf/__init__.py` are unchanged, and ctest equals the baseline in both builds.

## 1. Commits

| Commit | Content |
|---|---|
| `8dd6196` | SDK `Column::data()` (scalar columns, borrowed, `&&` deleted), its static asserts and a `data()`/`stride()` read in the C++ `column` row; spec §1.8 |
| `1d15f85` | `src/python/native.cpp`; CMake, `local_build.py`, `pyproject.toml`, `uv.lock`, `.gitignore`; `tests/test_unit_native_conformance.py`; committed stub `docling_pdf/_native.pyi`; `checks.yml` |
| `32d915f` | spec: Python column in every table, §1.3 Python errors, §1.9 Python conventions, §10 the Python file |
| (this report) | `docs/plans/review/step3c2-implementation-report.md` |

All commits as the configured user with `-s` and the `Co-Authored-By` trailer.

## 2. Binding surface as built

`docling_pdf._native` (`NB_MODULE(_native, m)`, 487 lines; the test file 470) includes `docling_pdf.hpp` and nanobind only;
its target clears the directory-wide include paths (L7). `nm -u` of the module lists 34 `dpdf_*` symbols, the
Python C API and the C++ runtime, nothing else.

| SDK | Python |
|---|---|
| `abi_version`, `set_log_level`, `set_resources_dir` | same module functions (`str` path) |
| `Error` | `Error(RuntimeError)`: `category: ErrorCategory`, `page_number: int \| None`, `str(e)` = message |
| enums | `ErrorCategory`, `LogLevel`, `CellKind`, `ContentMask` (`enum.Flag`, `\|` works), `PixelFormat`, spec names |
| `Source` | `Source.from_file(utf8_path, password=None)`, `Source.from_bytes(data: bytes, password=None)` |
| `Parser` | `Parser(threads=4, max_pending_results=32, renderable=False)`; `load(source) -> int`; `page_count(doc) -> int`; `run() -> Run` |
| `Run` | `total` (property), `next() -> PageResult \| None`, `for r in run` (`StopIteration` at done, fatal raises) |
| `PageResult` | `bool(r)`, `document`, `page_number`, `page` (raises the page's `Error`), `error` (`Error \| None`) |
| `Page` | `number`, `is_renderable` (properties); `cells(kind)`, `shapes()`, `render(scale)`, `intersects(box, mask)`; `Rect(x0, y0, x1, y1)` |
| `Table` | `len(t)`, `column(field) -> memoryview` (scalar fields) |
| `CellTable(Table)` | properties `r_x0` … `r_y3`, `rendering_mode`, `left_to_right` (memoryviews); `text() -> list[str]`; `t[i]` (negative indices, `IndexError`) and iteration give `Cell` row views |
| `Cell` | `r_x0` … `r_y3: float`, `rendering_mode: int`, `left_to_right: bool`, `text: str` |
| `ShapeTable(Table)` | `x()`, `y()` `-> list[memoryview]`, one per subpath, one shared owner |
| `Image` | `width`, `height`, `stride`, `format`, `pixels` (memoryview `(h, w, 4)`, strides `(stride, 4, 1)`) |

- **Views (A1, b7).** Every column and `pixels` is an `nb::ndarray<nb::memview, const T, …>` with an owner
  capsule that holds a heap copy of the SDK column, so it retains the table or image; read-only, strided where
  the column is (char cells: stride 456 bytes), never copied. A zero-row column gets a static dummy address
  (its `data` is NULL), read only by inspection: no fixture has an empty scalar table.
- **Row views (b6).** A `CellTable` wrapper takes its 11 columns once, on the first row access, into a
  `shared_ptr` that its `Cell`s share; a `Cell` stays valid after the table is closed.
- **Wrappers (b8).** `close()`, `is_closed` (property), `__enter__`/`__exit__` on `Source`, `Parser`, `Run`,
  `Page`, the tables and `Image`. `copy.copy`/`copy.deepcopy` of `Source`, `Page`, tables, `Image` and `Cell`
  give a new wrapper over the same handle (the C++ copy retains), with its own close state; on `Parser` and
  `Run` they raise `TypeError`. Nothing pickles (`TypeError`); a memoryview cannot be copied.
- **Errors (b3).** A translator raises `Error` built by `PyErr_NewExceptionWithDoc` (base `RuntimeError`);
  `category` and `page_number` are properties over two private instance attributes, so the stub types them.
- **GIL (b5).** Released (unless Python is finalizing, the `app/pybind_parse.cpp` guard) around `Parser(...)`,
  `load`, `run`, `next`, `render`, `Source.from_file`/`from_bytes`, and `close()` and destruction of `Parser`
  and `Run`. `Parser` and `Run` live behind a mutex (`guarded<T>`): every call releases the GIL, then locks,
  so a `close()` from another thread waits for a running `next()` instead of freeing under it.
  `Page.render` runs on a retained local copy of the page.

### Deviations from the scoping report and why

| # | Deviation | Reason |
|---|---|---|
| D1 | The `log_level 9` row expects `TypeError` in Python, not `invalid_argument` | `set_log_level` takes a `LogLevel`; 9 is not one, so nanobind refuses it before the C ABI. Recorded in spec §1.3. |
| D2 | `Parser.page_count`, `is_closed` and `Run.total` also release the GIL | they go through the same mutex; waiting for the lock with the GIL held would stall every Python thread for the length of a concurrent `load` or `next` |
| D3 | `Cell` and `PageResult` have no `close()`; `PageResult` has no copy | a `Cell` is a view, not a handle wrapper; `PageResult` is a C++ value type without `close()` |
| D4 | A `Table` base class is bound, with `__len__` and `column(field)` | mirrors the SDK's `Table`; `column` dispatches the known scalar fields and passes any other name to the SDK, so an unknown field (and `text`, `x`, `y`, which are not scalar) is the SDK's `Error(invalid_argument)` |
| D5 | The system install of `libdocling_pdf` and the headers only when Python is OFF | with the C API ON by default, the wheel build's `install` target would otherwise write to `CMAKE_INSTALL_PREFIX` (`/usr/local`); found while turning the switch on. The C library's packaging is 5c. |
| D6 | `install(PROGRAMS $<TARGET_FILE:docling_pdf>)` into `docling_pdf/` | the DLL on Windows without its import `.lib`, the `.so`/`.dylib` elsewhere, mode 755 |
| D7 | No `DOCLING_PDF_NANOBIND_SPLIT` option | it belongs to 3c.3's split probe, which can test it |
| D8 | `checks.yml`: only the `ls` guard gains `_native` and `libdocling_pdf`; no RHEL `pip install nanobind`; no system-library loop over `libdocling_pdf`; no stub drift line | "only where the build needs it": the RHEL job's `uv export` already includes the `build` group (`nanobind==3.1.0`); the loop and the drift line are verification, left to 3c.3 (§5) |

## 3. Build changes, and the effect on the existing wheel and build time

- `DOCLING_PDF_BUILD_C_API` defaults to ON. The C ABI tests (`c_consumer`, `c_consumer_comma_locale`,
  `check_exports`, `sdk_conformance`, `font_init_concurrency`) now need `DOCLING_PDF_BUILD_THREADED_TESTS`
  too, so a wheel build compiles none of them (no `c_consumer` under MSVC's C compiler in a wheel).
- `libdocling_pdf` has no `VERSION`/`SOVERSION` (install name `@rpath/libdocling_pdf.dylib`).
- Python section: `find_package(Python 3.11 COMPONENTS Interpreter Development.Module REQUIRED)` before
  `find_package(pybind11)` (pybind11 3.1.0 reuses it); `_native` only with both switches;
  `nanobind_add_module(_native src/python/native.cpp)`, linked to `docling_pdf_sdk` only, `INSTALL_RPATH`
  `@loader_path` / `$ORIGIN`; `_native` and the library installed into `docling_pdf/` beside `pdf_resources`.
  `otool`: `_native` loads `@rpath/libdocling_pdf.dylib` with `LC_RPATH @loader_path`; the assets are found
  beside the library with `DOCLING_PDF_RESOURCES` unset (every test ran that way).
- `local_build.py` passes `-DPython_EXECUTABLE` and `-Dnanobind_DIR`. `pyproject.toml`: `nanobind==3.1.0`
  (the latest on PyPI, checked once) in `[build-system].requires` and the `build` group; package data
  `*.dylib`, `*.pyi`, `py.typed`; ruff `extend-exclude` for the stub. `.gitignore`: `docling_pdf/*.dylib`,
  `*.dll`, `*.pyd`. setuptools stays; `app/pybind_parse.cpp` is untouched.
- **In-tree build (b16):** `uv sync --reinstall-package docling-pdf` wrote `_native.cpython-315-darwin.so`
  and `libdocling_pdf.dylib` into `docling_pdf/`; the session allowed it.
- **Wheel payload:** `+ libdocling_pdf.dylib` 8.7 MB and `+ _native` 0.23 MB beside `pdf_parsers` 8.3 MB (the
  native payload roughly doubles until 5b, as scoped). No wheel was built (3c.3).
- **Build time** (macOS, single job, one TU touched): `libdocling_pdf` 20 s, `pdf_parsers` 37 s, `_native` 5 s.
  The full in-tree `uv sync` took 8 min 17 s, and `local_build.py` with 8 jobs 6 min 2 s; both rebuilt every
  object (each `uv sync` configures with a new temporary interpreter and CMake, pre-existing), at 100–140 %
  CPU, so the big TUs serialise. No baseline wall time of the same flow exists on this Mac; 3c.3 records the
  wheel wall time against 2e.2.

## 4. Test results against the baseline

| Check | Result | Baseline |
|---|---|---|
| ctest, Python on + C API + threaded/structure/memory/Blend2D tests (`/tmp/step3b1/build-py`, reconfigured, all targets rebuilt) | **19/19** | 19/19 |
| ctest, Python off + C API on (`/tmp/step3b1/build-native`, the `checks.yml` configure and target list) | **11/11** | 11/11 |
| `tests/test_unit_native_conformance.py` | **58 passed** (49 TSV rows + 9 tests) | new |
| affected pytest: the new file, `test_unit_threaded_cancellation.py`, `test_unit_threaded_page_range.py`, `test_unit_resource_lookup.py`, `test_unit_page_count.py`, `test_unit_unicode_paths.py` (copies `docling_pdf/`, now with the library) | **115 passed** | — |
| `uv run pre-commit run --all-files` | **all passed** (ruff, mypy incl. the stub and the new file, uv-lock, locale lint) | green |
| stub drift (regenerate, `diff`) | no difference | — |

The nine non-row tests: `test_view_after_release` (the plan's exit read: a word `r_x0` column, `text()`,
render pixels and shape `x()` views taken, `page.close()`, then `page.number` raises `closed`, every
result, run, parser and source dropped and `gc.collect()`, then every element read through the buffer
protocol and `np.asarray`; read-only, `a[0] = 0.0` raises `TypeError`, strided, not contiguous);
`test_columns_are_zero_copy` (two views of one column share an address; `r_y0` is 8 bytes after `r_x0`);
`test_close_raises_closed` (every wrapper, copies stay open); `test_views_keep_their_owner_alive` (row
views and shape columns after their tables are closed and dropped); `test_copy_rules`; `test_error` (the
native message "threads must be >= 1" survives); `test_native_work_releases_the_gil[next|close]` (a heartbeat
thread ticks while `next()` and `close()` wait on a slow page, in a child process);
`test_live_run_at_interpreter_exit` (a live parser and run at exit: exit 0, nothing on stderr).

**Bite (once, not committed):** with `release_gil` removed from `guarded::call` and `guarded::close`, both
GIL tests fail ("no heartbeat in 0.33 s"); restored, they pass.

## 5. What 3c.3 and 3c.4 need

- **Stub drift check** (for the Linux job; generate and check with the **same** CPython minor, since
  stubgen output may differ between versions: the committed stub is from 3.15.0):
  `uv run python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi && git diff --exit-code docling_pdf/_native.pyi`
- **ASan lifetime proof** (scoping §2.3, the L48 container recipe): configure with Python ON, C API ON and
  the sanitizer flags on compile, shared and module links; `cmake --build build --target _native` and copy
  `build/_native*.so` and `build/libdocling_pdf.so` into `docling_pdf/` (or build `install`, which also
  builds `pdf_parsers`); then
  `LD_PRELOAD="$(gcc -print-file-name=libasan.so):$(gcc -print-file-name=libubsan.so)" ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0 UBSAN_OPTIONS=print_stacktrace=1:suppressions=ubsan.supp PYTHONMALLOC=malloc python -m pytest tests/test_unit_native_conformance.py`.
  Bite: in `column_view`, give the ndarray a capsule over the static dummy with a no-op deleter (the column
  dies when the function returns); `test_view_after_release` must report a heap-use-after-free.
- **Wheels:** check that delocate, auditwheel and delvewheel keep `libdocling_pdf` in `docling_pdf/`
  (scoping §4; delvewheel must rewrite `docling_pdf.dll`'s `MSVCP140` import without moving it), then run
  this file in a clean venv with `DOCLING_PDF_RESOURCES` unset. On Windows `install(PROGRAMS …)` installs the
  DLL only; the `.pyd` must find it beside itself (not yet built anywhere).
- **`checks.yml`** (3c.3): the drift line; the RHEL system-library loop over `libdocling_pdf*` too.
- **Split probe** (3c.3/3c.4): add `DOCLING_PDF_NANOBIND_SPLIT`. `native.cpp` calls `Py_IsFinalizing` /
  `_Py_IsFinalizing`, `PyGILState_Check`, `Py_IsInitialized`, `PyErr_NewExceptionWithDoc` and
  `PyErr_SetObject`; `_Py_IsFinalizing` (CPython < 3.13) is not in the limited API, so the split build
  needs a limited-API branch there.
- **3c.4:** the full `uv run pytest tests` once (baseline 1292/2/15 of 1309, plus these 58).

## 6. Not verified

- Linux, Windows/MSVC, any wheel (built, repaired or installed outside the tree), CPython other than 3.15.
- The cross-compile path of `local_build.py` (one FindPython for both bindings, scoping risk 2).
- A configure with Python ON and the C API OFF (read only: `_native` is skipped, pdf_parsers as before).
- Sanitizers (3c.3); a zero-row scalar column (no fixture).
- The full test suite (3c.4).

## 7. Backlog candidates

| Item | Class | Evidence |
|---|---|---|
| Each `uv sync` configures `build/` with a new temporary interpreter, pybind11/nanobind dir and CMake binary, so every object is rebuilt (504 here) | pre-existing (setuptools + isolated build env) | `build/CMakeCache.txt` paths under `~/.cache/uv/builds-v0/.tmp…` |
| The in-tree build runs at 100–140 % CPU with `-j4`/`-j8`: a few large TUs dominate | pre-existing | §3 timings |

No bug outside this step's code was found.
