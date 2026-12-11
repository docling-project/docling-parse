# Step 3c scoping: nanobind slice (`docling_pdf._native` over the 3b C++ SDK)

Read-only investigation at `a5a1b31` (branch `main`, tree clean). Inputs: `LEDGER.md` (L6, L7, L9 via L10 Q7, L10 Q11/Q12,
L26, L27, L39, L40, L42, L46, L52–L55, the 2e/3a/3b step-log rows, the Post-v1 backlog), plan §3 rules 1–5, §4, §9.2,
§9.3, §13.1, §13.2, §13.5, §14 "3c" (and "4a"), §15.1, §16 O3/O8/O9, `review/step0-D-nanobind-marshalling.md` with
`review/bench/D-nanobind/`, `review/step3b-scoping.md`, `review/step3b2-implementation-report.md`,
`review/step2e2-implementation-report.md`, and the code (`include/docling_pdf.h`, `include/docling_pdf.hpp`,
`docs/api/spec.md`, `CMakeLists.txt`, `setup.py`, `pyproject.toml`, `local_build.py`, `MANIFEST.in`, `.gitignore`,
`.github/workflows/{wheels,checks}.yml`, `docling_pdf/`, `tests/conformance/`, `tests/c/check_exports.cmake`,
`scripts/check_no_blend2d_assertions.py`, `src/resources.h`). Also read: the nanobind 3.1.0 and nanobind-backend 1.0.0
sources Step 0 left in the uv cache (`~/.cache/uv/archive-v0/…/nanobind/`), for the CMake split-mode logic and the
ndarray export paths. Nothing was built, installed, downloaded or contacted (no VM, no container). Line numbers are at
`a5a1b31`.

**Short version.**

- 3c needs **four serial sub-steps**, reviewed together:
  - **3c.1** opens on the VM: the first MSVC build of 3b's C ABI.
  - **3c.2** is the binding itself, on macOS.
  - **3c.3** covers the Linux routes (the manylinux wheel, the ASan exit proof, the split probe) and the boundary
    benchmark.
  - **3c.4** builds the Windows wheels and runs the final checks.
- The binding needs **one small SDK addition**: a borrowed `data()` on scalar `Column<T>`. Today the descriptor is
  private, and `as_span()` throws on the strided cell columns, so no ndarray can be built from the SDK.
- It needs **one packaging change**: `libdocling_pdf` sits in the package directory beside `_native` and
  `pdf_resources/`, because the asset lookup finds `pdf_resources` beside the loaded library.
- **Genuine user decisions:**
  - O9: the column type. Recommended: `nb::memview`, no NumPy dependency.
  - O3: the wheel mode. Recommended: ship linked per-version, which the pybind11 module forces until 5b anyway. Probe
    split mode once per route, and adopt it at 5b if every probe passes.
  - The VM plan: two sessions, delete 2e.2's build trees, no disk growth.

---

## 1. Binding surface

### 1.1 What is bound (the 3b slice, §9.3 "1:1")

`docling_pdf._native` (`NB_MODULE(_native, m)`) binds `include/docling_pdf.hpp` only.

- Thin binding-side adapters are allowed where Python needs them (§1.4). They add no capability.
- No core header is included.
- `docling_pdf/__init__.py` does **not** re-export the names in 3c (b4).

| C++ SDK | Python (`docling_pdf._native`) | Notes |
|---|---|---|
| `abi_version()`, `set_log_level(LogLevel)`, `set_resources_dir(path)` | the same module functions | `set_resources_dir` takes `str`; process-global, startup only (spec §1.7) |
| `Error` (`category()`, `what()`, `page_number()`) | `Error(RuntimeError)` with `.category: ErrorCategory`, `.page_number: int \| None`, `str(e)` = message | see §1.3 |
| `ErrorCategory`, `LogLevel`, `CellKind`, `ContentMask`, `PixelFormat` | nanobind enums with the **spec names** (`CellKind.word_cells`, `ErrorCategory.invalid_argument`); `ContentMask` with `nb::is_flag()` so `\|` works | plan §3: a language may not rename a member (b2) |
| `Source::from_file`, `from_bytes` | `Source.from_file(path, password=None)`, `Source.from_bytes(data: bytes, password=None)` | `bytes` only in 3c: it is immutable, so the copy may run with the GIL released. Any buffer-protocol input (D A11) comes with 4a's loader. |
| `Parser(ParserOptions)`, `load`, `page_count`, `run` | `Parser(threads=4, max_pending_results=32, renderable=False)` (keyword arguments are an allowed idiom); `load(source) -> int`; `page_count(doc) -> int`; `run() -> Run` | `DocumentId` is a plain `int` in Python |
| `Run` (`total`, `next`, iteration) | `Run.total` (property), `Run.next() -> PageResult \| None`, `__iter__`/`__next__` (`StopIteration` at `DONE`; `FATAL` raises `Error`) | single consumer, serialised by the adapter (§1.4) |
| `PageResult` | `bool(r)`, `.page` (raises the page's `Error`), `.error`, `.document`, `.page_number` (1-based) | |
| `Page` | `.number`, `.is_renderable`, `cells(kind) -> CellTable`, `shapes() -> ShapeTable`, `render(scale) -> Image`, `intersects(rect, mask) -> bool` | `Rect(x0, y0, x1, y1)` bound as a small class |
| `CellTable` | `len()`; column properties `r_x0` … `r_y3`, `rendering_mode`, `left_to_right` (read-only arrays, §2); `text() -> list[str]`; `column(field)`; `t[i]` and iteration give **row views** (`Cell`: `.r_x0` … `.r_y3`, `.rendering_mode`, `.left_to_right: bool`, `.text: str`) | row views are the plan §4 Python idiom (`page.cells(WORD)[i].text`), and the O8 benchmark needs them (§6). C++ has columns only, as planned. |
| `ShapeTable` | `len()`; `x()`, `y()` → `list` of read-only 1-D arrays, one per subpath, all sharing one owner | no shape row view until 4b defines the other shape fields |
| `Image` | `.width`, `.height`, `.stride`, `.format`, `.pixels` → read-only array of shape `(height, width, 4)`, strides `(stride, 4, 1)` | §9.3's "Image exposes the buffer protocol" is met through `.pixels`. A buffer slot on `Image` itself and `to_pil()` go to 4c (b7). |

**Property or method (b2).**
- A C++ zero-argument accessor that is O(1) and has no side effect becomes a read-only **property**.
- Everything else stays a **method**, with the C++ name:
  - calls with arguments;
  - calls that block or allocate per row: `text()`, `x()`, `y()`, `shapes()`, `next()`, `close()`.
- A property that rebuilds 20,000 `str` objects on every access would turn `cells.text[i]` in a loop into O(n²).
- The user sees these names in `spec.md` at the review. The surface is unfrozen until 4a.

### 1.2 Context managers, `close()`, `copy`/`deepcopy`, pickling

- **`close()` on every wrapper**, as in the SDK (3b.2 D1). `__enter__` returns `self`; `__exit__` calls `close()`.
  Later calls raise `Error(category=closed)`.
- **Copy (§9.3):**
  - `Source`, `Page`, `CellTable`, `ShapeTable`, `Image` and the row views: `copy.copy` and `copy.deepcopy` return a
    new wrapper over the **same handle**, through the C++ copy, which retains. The new wrapper has its own close state.
  - `Parser` and `Run`: `__copy__`/`__deepcopy__` raise `TypeError`, matching the move-only C++ types.
  - Column arrays follow their array type: a `memoryview` cannot be copied (`TypeError`), and a NumPy array copies its
    data. The spec records this.
- **No pickling** (`__reduce__` would need `PageData`, deferred out of v1, L10 Q10). nanobind objects without
  `__getstate__` already refuse.

### 1.3 Exceptions

The 3b SDK has **one** `Error` type, and 3b deferred per-category types to 4a (spec §1.3, 3b scoping b13). 3c mirrors
that:

- an `nb::register_exception_translator` raises `docling_pdf._native.Error`;
- the base class is `RuntimeError`, as `pdf_errors.PdfLoadError` uses today;
- the error carries `category` and `page_number`.

nanobind's own argument errors stay `TypeError`. The spec's "Python (3c)" column in §1.3 gets
`Error(category=ErrorCategory.<name>)` for each code. Mapping onto `PdfLoadError`/`PdfPasswordError`
(`docling_pdf/pdf_errors.py`) and per-category subclasses is **4a**.

### 1.4 GIL release, and the races it opens

**Released around native work** (`nb::gil_scoped_release`):
- `Parser(...)` (the first call loads the font tables);
- `load`, `run()` (starts the workers), `next()`, `render`, `Source.from_file`/`from_bytes`;
- `close()` and **destruction** of `Parser` and `Run`, whose last release joins the workers.

Not released while Python is finalizing (copy the `Py_IsFinalizing` guard of `app/pybind_parse.cpp:359-382`).

**Not released** for the O(1) getters, table creation and `intersects`.

No worker ever calls into Python: no callback exists in 3b (the log callback is 4a, L52 A2). So releasing the GIL can
cause no deadlock. It is only about concurrency.

**New hazard, introduced by `close()` plus a released GIL (must be designed in, L42 (a)).**
- Python thread A sits in `run.next()` without the GIL while thread B calls `run.close()`. The SDK's
  `handle::close()` releases the pointer that A's `dpdf_run_next` is using, so B frees the run under A.
- The same holds for `page.close()` during `page.render()` in another thread.
- Pure Python code must not be able to crash the process. The cheap fix lives in the binding:
  - `Parser` and `Run` adapters hold the SDK object in a `std::shared_ptr` plus a `std::mutex`. A call copies the
    `shared_ptr`, releases the GIL and then locks. `close()` takes the same lock and resets the adapter's pointer.
  - This also makes two Python consumers of one `Run` serial, where the spec says "undefined" (spec §1.4).
  - `Page.render` runs on a retained local copy (`Page local = self;`: one atomic increment), so a concurrent
    `close()` drops only the wrapper's reference.
- Concurrent `render` of one page from two threads stays as it is today: pybind's `render_image` already releases the
  GIL (`app/pybind_parse.cpp:806-811`). The spec says "one page, one thread until 4c". That is pre-existing, and it is
  certified in 4c.

### 1.5 Stubs and `py.typed`

- `docling_pdf/py.typed` already exists.
- 3c generates `docling_pdf/_native.pyi` with `python -m nanobind.stubgen -m docling_pdf._native` on a native build
  (macOS in 3c.2) and **commits** it. Stubgen must import the module, which a cross-compiled Windows build cannot
  (D §3.7), so the stub cannot be produced in the wheel build itself.
- Package data gains `*.pyi`. The wheel listing must show the stub, and `py.typed`, which the 2e.2 listing already
  shows.
- mypy (pre-commit, `docling_pdf tests scripts`) uses the stub for the new test file. Today's `pdf_parsers` imports
  use `# type: ignore`.
- The generated file is excluded from `ruff format`, so the drift check compares stubgen output verbatim.
- **Drift check:** one line in the `checks.yml` Linux job (regenerate, then `git diff --exit-code`). That is the plan's
  "native Linux job". It is replayed once in the manylinux container in 3c.3, and stays locally approximated until Q16.

### 1.6 What 3c leaves to 4a and later

| Left out | Step |
|---|---|
| Python `Parser` replacing `DoclingThreadedPdfParser` iteration; moving callers; re-export from `docling_pdf/__init__.py`; deleting `has_tasks`/`get_task` | 4a |
| Per-category exception classes and their mapping onto `PdfLoadError`/`PdfPasswordError`; `password_supplied` | 4a |
| `PageRequest`, per-request options, cancel, unload, `page_count(Source)`, the log callback, TSan cancel/destroy, Rust | 4a |
| Any buffer-protocol `bytes` input (bytearray, memoryview) | 4a (loader) |
| Geometry, the other tables and fields, shape row views, `text(mode)`, queries | 4b |
| `to_pil()`, a buffer slot on `Image`, `RenderConfig`/`RenderContext`, O10 | 4c |
| Split-mode **wheels**, if O3 says so (a per-version `pdf_parsers` forces per-version tags until it goes) | 5b |
| Deleting the pybind11 module, `pybind11` from `build-system.requires` | 5b |

**Migration rule.** `app/pybind_parse.cpp`, `docling_pdf/pdf_parser.py` and every existing test stay as they are.
The two native modules coexist:

- Each binary embeds its own core with its own process state (asset folder, font tables, loguru level).
- `pdf_parsers`' log level does not reach `_native`, and the reverse is true too.
- On ELF, interposition is impossible both ways:
  - `libdocling_pdf` exports only `dpdf_*`;
  - Python loads `pdf_parsers` `RTLD_LOCAL`.
- A process that uses both pays a second copy of the font tables until 5b.
- Unrelated but confusing to readers: `_pdf_document.py:25` and `pdf_editor.py:25` already alias
  `pdf_parsers as _native`. That is a local name, with no clash with the new submodule, and it is gone in 5b.

---

## 2. Columns

### 2.1 Mechanism

The ndarray is `nb::ndarray<Framework, const T, nb::ndim<1>>(data, 1, shape, owner, strides)`:
- strides are element strides, `stride / sizeof(T)`. 3b guarantees that the byte stride is a multiple of the element
  size (spec §8);
- `const T` makes it read-only: the buffer has `readonly = 1` (`nb_ndarray.cpp:258`), a writable request fails
  (`:163-167`), and DLPack carries the read-only flag;
- the owner is an `nb::capsule` holding a heap copy of the SDK `Column<T>`. That copy retains the table, and the table
  co-owns the page storage (spec §1.2). The capsule deleter deletes the copy.
- For shapes, all per-row arrays of one `x()` call share one capsule that holds the `SpanColumn<double>`.
- For pixels, the capsule holds the `Column<std::uint8_t>`, which retains the image.

**SDK gap (must fix).**
- `Column<T>` keeps its descriptor private (`docling_pdf.hpp:293-294`).
- `as_span()` throws on every strided column (`:285-290`), and every cell column is strided.
- So the binding cannot get the data pointer without calling the C ABI directly, which L7 rules out.

**Fix:** `const std::byte* data() const&` on scalar columns, the address of row 0, with the `&&` overload deleted and
a `static_assert` for it (the L54 borrowing rule). Plus one spec line in §1.8. This exposes nothing C does not already
have. About 5 lines.

**Owner is mandatory.** With `nb::memview`/`nb::array_api` and no owner, nanobind refuses (`RuntimeError`,
`nb_ndarray.cpp:1241-1251`); with `nb::numpy` it silently **copies** (D §3.4). Either way the conformance test asserts
zero copy: the array's address equals the column's `data()`, through a small test-only accessor, or through
`np.asarray(a).__array_interface__`.

**Text and empty columns.**
- `text()` builds a `list[str]` with `nb::list_builder` (D §3.6 D). The `str` objects are copies by necessity, so
  nothing borrowed outlives the call.
- A zero-length column has `data == NULL`: the binding must handle `length == 0`. No fixture page has an empty scalar
  table, so this is checked only by reading the helper, unless 4b adds a blank page.

### 2.2 O9: the array type

| | `nb::array_api` | `nb::numpy` | `nb::memview` (buffer protocol) |
|---|---|---|---|
| Runtime dependency | none | NumPy, imported when a column is first exported | none |
| Pure-Python use (`a[0]`, `len(a)`, iteration, `tolist()`) | **no**: `nanobind.nb_ndarray` has only `__dlpack__`, `__dlpack_device__` and buffer slots (`nb_ndarray.cpp:407-428`); users must wrap it | yes | yes, 1-D and the 3-D pixel view, strided |
| NumPy zero-copy | `np.asarray(a)` / `np.from_dlpack(a)` | native | `np.asarray(a)` |
| DLPack (torch, JAX) | yes | via NumPy | no (`np.asarray` first) |
| Read-only honoured | buffer + DLPack flag | `WRITEABLE=False` (D verified) | `readonly` |
| `copy.copy` | fails | copies the data | fails |
| 3c exit read ("through the buffer protocol, or NumPy as a test-only dependency") | `memoryview(a)` | needs NumPy | direct |

**Recommendation: `nb::memview`.**
- It is the only option that is usable from plain Python *and* adds no dependency.
- It is zero-copy into NumPy, which Docling uses.
- It matches the exit wording.
- `array_api` adds only DLPack, at the price of objects that cannot be indexed.
- `numpy` makes NumPy a hard dependency of `docling-pdf`. It is a user-visible requirement change, decided by the
  user (A1).
- Switching later changes a return type. The surface is unfrozen until 4a, so a consumer need for DLPack can still
  move the decision until then.

### 2.3 The exit proof: `a = page.cells(WORD).r_x0; page.close()`, then read `a`

`tests/test_unit_native_conformance.py::test_view_after_release` (the name puts it in the existing
`pytest tests/test_unit_*.py` step of `checks.yml`):

1. Load `slice.pdf`. Take `a = page.cells(CellKind.word_cells).r_x0`, `t = …text()`, and
   `px = page.render(1.0).pixels`, then record them.
2. `page.close()`. A later `page.number` raises `Error(closed)`.
3. Drop every `PageResult`, the `Run`, the `Parser` and the `Source`, then `gc.collect()`.
4. Read every element of `a` and `px` through the buffer protocol (`a.tolist()`, `bytes(px)`), plus `np.asarray(a)`
   (NumPy is already a dev dependency through the lock), and compare with step 1.
5. `a.readonly`, `a[0] = 0.0` raises `TypeError`, and `a.strides == (stride_bytes,)` with `not a.c_contiguous`:
   strides honoured, no hidden copy.

**ASan, per route:**

| Route | How | Status |
|---|---|---|
| **Linux arm64 container (primary)** | L48 image recipe (`ubuntu:noble`, GCC 13.3) plus `python3-dev python3-venv`; `pip install nanobind==<pin> pytest numpy`; configure Python ON, C API ON, sanitizer flags as in 3b.2 (`-fsanitize=address,undefined -fno-sanitize-address-use-after-scope`, shared and module linker flags too); `cmake --build --target _native` (builds `docling_pdf` too, not `pdf_parsers`). Run with `LD_PRELOAD="$(gcc -print-file-name=libasan.so):$(gcc -print-file-name=libubsan.so)"`, `ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0`, `UBSAN_OPTIONS=…suppressions=ubsan.supp` (B6), `PYTHONMALLOC=malloc`; `pytest tests/test_unit_native_conformance.py`. The interpreter is uninstrumented, so the runtime must be preloaded (otherwise "ASan runtime does not come first"). | proven route (3a.3, 3b.2) |
| macOS (cheap first try) | `DYLD_INSERT_LIBRARIES=$(xcrun clang -print-file-name=libclang_rt.asan_osx_dynamic.dylib)` with the uv-managed CPython (SIP strips `DYLD_*` only for protected system binaries); module and library built with `-fsanitize=address,undefined` | worked for C/C++ in the 3b fix-up; unverified for a Python host (the interpreter's code signature could block insertion) |
| Windows | not run | the lifetime claim is platform-independent C++ ownership; MSVC ASan on ARM64 is not established; x64 would run under emulation |

**Bite (once, never committed):** a scratch binding whose capsule neither copies nor retains the column, with a no-op
deleter. Step 4 must report `heap-use-after-free` (the freed `page_cell` vector, allocated on a worker), as 3b.2's C
and C++ bites did.

---

## 3. O3: wheel mode

### 3.1 The fact that decides the timing

The wheel keeps `pdf_parsers.cpython-3XY-*.so` (pybind11, per-version) until **5b** (migration rule). A wheel that
contains it must carry a per-version tag (`cp313-cp313-…`), so a split-mode (`abi3`) `_native` **cannot change what
ships before 5b**. In 3c the shipped `_native` is therefore linked per-version, at no extra cost: the same 25-job
matrix as today. O3 decides only what happens at 5b.

### 3.2 What each mode needs (from nanobind 3.1.0's `nanobind_add_module`)

| | Linked (per-version) | Split (`BACKEND_MODULE nanobind_backend`) |
|---|---|---|
| CMake | `find_package(Python 3.11 COMPONENTS Interpreter Development.Module)` then `find_package(nanobind CONFIG)`; builds a static `libnanobind` (≈10 sources) into the module | the same, plus **`Development.SABIModule` on Windows** (CMake ≥ 3.26, `python3.lib`); forces `STABLE_ABI`; `STABLE_ABI_VERSION 3.11` to match the floor; CPython only |
| Runtime | nothing | **`nanobind-backend>=1.0`** as a runtime dependency (no upper bound, D §3.2); backend 1.0.0 wheels: cp310–cp315 on macOS, manylinux x86_64/aarch64, win_amd64; win_arm64 cp311+ |
| C++ runtime | any | shared only: libc++ (macOS), the manylinux libstdc++, MSVC `/MD` (L10 Q12, done) |
| Binding code | — | nanobind API only, no raw CPython calls (the module compiles under `Py_LIMITED_API`) |
| Per-call cost | baseline | +4% (D §3.2, macOS, a toy page) |

### 3.3 Pins and build backend

- **nanobind:** exact pin in `[build-system].requires` and the `build` group: `nanobind==3.1.0`, the version Step 0
  used and the one in the uv cache. The implementing agent checks PyPI for a newer 3.x once, pins exactly and records
  it. The nanobind headers compile into the module, so an exact pin is what reproducibility needs. `uv lock` follows,
  enforced by the `uv-lock` hook.
- **nanobind-backend:** not in `pyproject.toml` in 3c. Installed only in the split-probe venvs (`>=1.0`; 1.0.0 is the
  only release known here).
- **Build backend:** **setuptools + `local_build.py` stay.** scikit-build-core, nanobind's documented path, is not
  needed:
  - linked builds need no re-tagging;
  - an abi3 tag at 5b is one `bdist_wheel` option (`py_limited_api = "cp311"`).

  Changing the build backend while pybind11 still builds through `local_build.py` is churn.
- **Other tools stay as they are:** cibuildwheel 4.3.x (4.3.3 locally), delvewheel 1.13.3 (`wheels.yml:305`),
  delocate 0.13, and auditwheel from the cibuildwheel image.

### 3.4 Recommendation and the evidence that decides it

**Recommendation: (ii).** Ship linked, and run a **split probe** once per route:
- build `--target _native` with the split switch;
- stage `docling_pdf/{__init__.py,_native.abi3.so|.pyd,libdocling_pdf*,pdf_resources}`;
- run the Python conformance file under **two** CPython versions with `nanobind-backend` installed.

No split wheel is repaired or shipped. The split switch is a CMake option, `DOCLING_PDF_NANOBIND_SPLIT`, default OFF.

**Decision rule, recorded now so no second user round is needed:** split mode is adopted at 5b if all of the
following hold:

1. the probe passes on macOS arm64, manylinux aarch64, win_arm64 and win_amd64 (emulated);
2. the per-call cost in the §6 benchmark is within about 5% of linked;
3. `nanobind-backend` has wheels for every shipped tag (cp311–cp315 × the five platforms; a PyPI file listing, checked
   once).

Otherwise linked stays.

The probe exists for two real unknowns, which no Step 0 run covered:
- the manylinux_2_28 gcc-toolset, which links part of libstdc++ statically through `libstdc++_nonshared`;
- Windows `SABIModule`.

---

## 4. Build: `DOCLING_PDF_BUILD_C_API` becomes ON

| Change | Where | Why |
|---|---|---|
| default `ON`; comment updated | `CMakeLists.txt:306-308` | 3c is the point L52 b9 named |
| `_native` built when `DOCLING_PDF_BUILD_PYTHON` **and** `DOCLING_PDF_BUILD_C_API` are on; `find_package(Python … Development.Module)` **before** `find_package(pybind11)`, so pybind11 reuses that interpreter | Python section, `:384-402` | one interpreter for both finders |
| `local_build.py` passes `-DPython_EXECUTABLE=sys.executable` and `-Dnanobind_DIR=$(nanobind.cmake_dir())` | `local_build.py:104`, `:127` | it passes only the legacy `PYTHON_EXECUTABLE` today |
| `_native` links **only** `docling_pdf_sdk`, clears `INCLUDE_DIRECTORIES` (as `c_consumer` does), `INSTALL_RPATH` `$ORIGIN` / `@loader_path`; installed into `docling_pdf/` like `pdf_parsers` (`:401`) | new | L7: no private path to the core; evidence: `nm -u` / `dumpbin /dependents` list only `dpdf_*`, Python and the C++ runtime |
| **drop `VERSION`/`SOVERSION`** from `docling_pdf` until 5c; install it also into `docling_pdf/` (`LIBRARY`, and `RUNTIME` for the DLL, not the import `.lib`) | `:316-318`, `:331` | wheels cannot hold symlinks, and today the file is `libdocling_pdf.8.0.0.dylib` behind `@rpath/libdocling_pdf.0.dylib`; unversioned names match the existing globs (`*.so`, `*.dll`); the SONAME matters only for a system install, which is 5c's packaging (reverses part of 3b b9) |
| the C API test executables and `check_exports` only with `DOCLING_PDF_BUILD_THREADED_TESTS` (which `checks.yml` and the test builds set) | `:339-377` | otherwise every wheel build compiles them, including `c_consumer` under MSVC's C compiler, a first that must not break a wheel |
| package data `*.dylib`, `*.pyi`; `.gitignore` `docling_pdf/*.dylib`, `*.dll`, `*.pyd` (only `*.so` is ignored, `.gitignore:151`); `check_no_blend2d_assertions.py` already scans `.dylib` (`:40`) | `pyproject.toml:100-104` | in-tree builds otherwise leave untracked binaries |

**What it changes:**

- **Existing pybind11 wheel.**
  - Unchanged code. It gains two files: `libdocling_pdf` (≈9.5 MB on macOS, against `pdf_parsers`' 8.3 MB) and
    `_native`. The native payload roughly doubles until 5b.
  - Build cost: one more engine TU of `pdf_parsers`' size (≈1 min single-threaded on the Mac, to be measured). It
    compiles in parallel with `pdf_parsers` and `run_scaling.exe` under `-j4`. Plus `libnanobind` and the small
    `_native` TU.
  - Each sub-step's report records the wheel build wall time against 2e.2's 8.4/8.8 min (VM) and the macOS figure.
- **No-Python build:** it now builds `libdocling_pdf` by default. `checks.yml:85-95` already passes the option and an
  explicit target list, so it is unchanged (keep the explicit `-DDOCLING_PDF_BUILD_C_API=ON`).
- **`checks.yml`** (verified by local replay; CI pending Q16):
  - `:71` also `ls docling_pdf/_native*`;
  - `:120` (RHEL job) `pip install … nanobind==<pin>`;
  - `:130-135` the system-library check loops over `pdf_parsers*` **and** `libdocling_pdf*`;
  - the stub drift line (§1.5).
  - `regression.yml:63` is unchanged.
- **`wheels.yml`:** no new step. Linux keeps cibuildwheel's default `auditwheel repair`. macOS keeps the manual retag
  plus `delocate-wheel` (`:187-191`). Windows keeps `delvewheel repair` (`:306`), possibly with one flag (below).

**Where the library goes, and why it must stay there.** `docling_pdf/libdocling_pdf.so` | `libdocling_pdf.dylib` |
`docling_pdf.dll` sits beside `_native` and `pdf_resources/`:

- `src/resources.h:79-110` finds the assets "beside the loaded binary that holds this code". That binary is
  `libdocling_pdf`, through `dladdr` or `GetModuleHandleExW`.
- If a repair tool **moves** the library into `docling_pdf.libs/` or `.dylibs/`, the asset lookup breaks. Only
  `DOCLING_PDF_RESOURCES` would still work. Calling the setter from `__init__.py` instead would override that variable
  (spec §1.7 order).
- Loading:
  - Linux uses `RUNPATH $ORIGIN`; auditwheel should treat the in-wheel library as internal and graft only its external
    dependencies.
  - macOS uses `@rpath` plus `LC_RPATH @loader_path`; delocate should keep in-wheel libraries.
  - On Windows, CPython loads extension dependencies with `LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR`, so a DLL next to the
    `.pyd` is found.
- **delvewheel** must also rewrite `docling_pdf.dll`'s own `MSVCP140.dll` import to the vendored, mangled copy, or a
  machine without the Redistributable fails (L39). It must do that without moving or renaming the DLL. Check
  `delvewheel show` first; the likely flag is `--analyze-existing` (not verified here).
- All three are verified by installing each **repaired** wheel into a clean venv outside the tree and running the
  conformance file, which finds the assets with `DOCLING_PDF_RESOURCES` unset (§5).

---

## 5. Verification routes (§13.5)

### 5.1 macOS arm64 (3c.2, 3c.3)

- **In-tree (3c.2):**
  - `uv sync --reinstall-package docling-pdf` (writes `_native`, `libdocling_pdf` and the stub inputs into
    `docling_pdf/`);
  - ctest in both builds;
  - the new test file;
  - the affected pytest files (`test_unit_resource_lookup.py`, `test_unit_unicode_paths.py`, which copies
    `docling_pdf/` and so now also the library, and `test_unit_threaded_*`);
  - pre-commit;
  - the macOS ASan attempt.
- **Wheel (3c.3):** `uv build --wheel`, the `wheels.yml` retag and `delocate-wheel --require-archs arm64`, a clean
  venv, then the conformance file plus `tests/test_unit_*.py` once.
- **Split probe:** uv CPython 3.11 and 3.15.
- **Benchmark** (§6).
- **Cost:** about 1 h of runs in 3c.3. **Risks:**
  - 3b.2's permission check refused writing into `docling_pdf/`; the host must allow the in-tree build for 3c.2;
  - Python ASan insertion may not start.

### 5.2 manylinux aarch64 container (3c.3)

1. **Linked wheel:** `CIBW_BUILD=cp313-manylinux_aarch64 CIBW_ARCHS=aarch64 cibuildwheel --platform linux` (the CI
   path: `manylinux_2_28` image, `auditwheel repair`). Then, in the same image, a clean venv: the repaired wheel,
   `unzip -l` (one `libdocling_pdf.so` inside `docling_pdf/`), the conformance file and `tests/test_unit_*.py` once.
   About 30–40 min. The bundled dependencies are cloned over the network; one clone failed once in 3b.2.
2. **Split probe:** `docker run` the same image; build `--target _native` with `/opt/python/cp311` and the split
   switch; venvs for cp311 and cp315 with `nanobind-backend`; the conformance file in both. About 20 min.
3. **Stub drift replay** in the same container (§1.5).
4. **ASan exit proof** in the Ubuntu container (§2.3). About 30–45 min, as 3b.2 (15 min for the sanitizer build of
   the dependencies).
5. **RHEL system-library replay**, once: the `checks.yml` `rhel10-system-deps` steps in
   `quay.io/centos/centos:stream10` arm64. Default ON reaches this build, and no other route covers it. About 40 min.

Containers and images are removed afterwards. Arm64 images only (L26).

### 5.3 Windows on the UTM VM, MSVC (3c.1, 3c.4)

**3c.1: first MSVC build of 3b's C ABI.** No Python, as 2e.2 §10, plus `-DDOCLING_PDF_BUILD_C_API=ON` and the targets
`docling_pdf c_consumer sdk_conformance font_init_concurrency`; `ctest -C Release`. Run on win_arm64 (native) and
win_amd64 (x64 compiler, tests under emulation).

Known blocker, a latent bug introduced by 3b:
- `check_exports` calls `${CMAKE_NM}`, which is empty under MSVC, so that ctest case fails on Windows.
- **Fix:** an MSVC branch running `${CMAKE_LINKER} /dump /exports` (dumpbin is a front end for it), expecting exactly
  the 36 `dpdf_*`.
- This matters: a bundled static library compiled with `__declspec(dllexport)` would leak exports into
  `docling_pdf.dll` (3b deferred the check to 3c, scoping §4.2).

Further MSVC firsts:
- the header in C mode (`C_STANDARD 99` under `cl`);
- `DPDF_API` `dllimport`;
- the SDK's C++20 `requires`/deleted `&&` overloads;
- `std::from_chars(double)`.

**L54 evidence:** `sdk_conformance`'s "native message" row (`test_sdk_conformance.cpp:446-458`) passes when built by
MSVC ARM64 and MSVC x64. That is the MSVC evidence for the sequencing fix. **x86-64 GCC execution stays Q16:**
arm64-only images (L26), and Windows x64 is MSVC.

**3c.4: Windows wheels.**
- `uv build --wheel` under arm64 and x64 CPython 3.13, as in 2e.2 §3 (VS 2022, the `wheels.yml` environment).
- `delvewheel show`, then `delvewheel repair`; on the ARM VM the x64 repair needs `--add-path` to the VS x64 CRT
  (2e.2 §13).
- `dumpbin /dependents` of `_native.pyd` and `docling_pdf.dll`.
- A clean venv per architecture: the conformance file and `tests/test_unit_*.py` (2e.2: about 1093/86/0 amd64, and
  1090/86/3 arm64 with the B2 blend failures).
- The split probe: arm64 CPython 3.12 and 3.13; x64 3.13 (and 3.12 if cheap); `Development.SABIModule`.

**What the VM needs beyond 2e.2's toolchain:**
- no new native tool: VS 2022 Build Tools (ARM64 and x64), the SDK, git, CMake 4.4, uv, NASM and dumpbin are there;
- CPython 3.12 arm64 and x64 through `uv python install`, about 0.1 GB each;
- network pip installs inside the venvs: nanobind (build isolation), nanobind-backend, delvewheel 1.13.3, and the dev
  group.

**Disk.** 7.6 GB free at the end of 2e.2 (§2; L55 says about 7.4). 2e.2 left 3.6 GB: the clone, one wheel build tree,
the no-Python build, two venvs and two test trees. Plan:

- delete 2e.2's build, venv and test trees, keeping the clone, which is updated by incremental `git bundle`. That
  frees about 2–3 GB;
- build one tree at a time, and `rm build externals` between builds, as 2e.2 did.

Estimated peak: about 3 GB above the clone. That fits in about 10 GB without growing the disk. **Stop and ask the user
if free space falls below 3 GB** (2e.2's line); growing the disk is not pre-authorised (L37). Windows Update can take
space between sessions, so check `Get-PSDrive C` at the start of each session.

**Cost:**
- 3c.1: about 1–1.5 h (two C-API builds of about 10 min each, plus setup).
- 3c.4: about 2–2.5 h (two wheel builds of about 9 min each, two split builds, tests, repair).

**Risks:**
- delvewheel and the in-package DLL (§4);
- `python3.lib` missing from the uv CPython for split mode;
- x64 runs only under emulation.

No computer use, no reboot (L26, L27).

---

## 6. O8 and the boundary benchmark (L46: a design measurement, no gate, no 3a.1 comparison)

**Question O8:**
- Do strided columns over today's array-of-structs cells, with a stride of one `page_item<PAGE_CELL>`, cost enough in
  what Docling reads to justify contiguous columns or a text arena?
- And is text access dominated by `str` construction, in which case an arena would not help?

**Input:** one synthetic dense page, generated by the bench script with `tests/pdf_builder.py`. It holds about 4,000
words and about 20,000 characters, D §3.6's scale. It is deterministic and needs no corpus. Optionally one real dense
corpus page if `tests/data` is present, labelled as context.

**Measured** (per cell, best of 5, macOS arm64, Release, CPython 3.15, linked):

| Case | What |
|---|---|
| A columns | 8 `r_*` columns: `np.asarray`, then a vector op over 4 of them (as D's D) |
| B row views | `for c in cells: c.r_x0 + c.r_y0 + c.r_x2 + c.r_y2; c.text` (D's B: 175 ns) |
| C row-view creation | `list(cells)` |
| D strided against contiguous | the same op on `np.asarray(col)` and on a pre-made contiguous copy, plus the cost of making that copy, on char and word cells |
| E text | `text()` per cell, against the row-view `.text` |
| F shapes | `x()`/`y()` per-subpath array creation on a shape-heavy page (does shapes need flat+offsets, plan §4?) |
| G O3 | B and A with the split build (from the 3c.3 macOS probe) |

**Size:** one script (≈150 lines) under `docs/plans/review/bench/3c-boundary/`, beside `D-nanobind/`, run once
(seconds). Results go in the 3c.3 report. No test, no CI, no performance page.

**Reading the results:** compare D's strided-against-contiguous gap with the per-row Python cost (B) and with
per-page decode time (milliseconds). Recommend a SoA store or an arena only if the gap is a visible share of what
Docling pays per page. Otherwise O8 closes as "strided AoS, no second store" (plan §4).

---

## 7. Proposed split

Serial, on `main`, one implementation agent and commit series per sub-step, reviewed together, as precedent: L17, L23,
L37, L44, L52.

| Sub-step | Goal | Scope | Exit | Verification (L40) | Cost | Route |
|---|---|---|---|---|---|---|
| **3c.1 MSVC C ABI** | 3b's C ABI on Windows (L52 A1) | VM session; `check_exports` MSVC branch; any header or CMake fix MSVC needs | ctest of the C API targets passes on win_arm64 and win_amd64; `dumpbin /exports` lists 36 `dpdf_*` only; the native-message row passes under MSVC ARM64 and x64 | those runs once; macOS Python-off ctest once if `check_exports.cmake` or the header changed | 1–1.5 h; ≤150 lines | VM |
| **3c.2 binding** | `_native` over the SDK, in-tree | SDK `Column::data()`; `src/python/native.cpp` (≈600 lines) with the adapters of §1.4; CMake/`local_build.py`/`pyproject.toml`/`.gitignore` (§4); `tests/test_unit_native_conformance.py` (TSV rows, `closed`, copy rules, exceptions, `view_after_release`, a GIL heartbeat on `next()` and parser close as `test_worker_join_releases_the_gil` does, a live parser at interpreter exit in a subprocess); committed stub; spec "Python (3c)" column and §1.9 Python conventions; `checks.yml` edits | Python conformance passes in-tree on macOS; `view_after_release` passes; pybind tests unaffected | build + new file + affected files; ctest both builds; replay of the `checks.yml` no-Python step; GIL bite once (release removed → heartbeat test fails); macOS ASan + bite if it starts; pre-commit | the large one: ≈1,000–1,400 lines, 3–5 h; the host may cut it after "module imports and the TSV rows pass" | macOS |
| **3c.3 Linux + benchmark** | the exit proof under ASan; Linux wheel; O3/O8 evidence | §5.2 items 1–5; macOS wheel, macOS split probe, §6 benchmark | ASan clean, bite caught; repaired manylinux wheel passes in a clean venv; split probe results on Linux and macOS; benchmark recorded | each run once; no full suite | 2.5–3.5 h of runs (keep-awake), ≤250 lines | container, macOS |
| **3c.4 Windows wheels + final** | Windows wheels; O3 on Windows; step end | §5.3 "3c.4"; then on macOS the whole `uv run pytest tests` once (baseline 1292/2/15 of 1309, plus the new file), ctest both builds, pre-commit | repaired win_arm64/win_amd64 wheels pass the conformance file and unit tests (B2 failures as before); split probe on Windows; final checks equal the baseline plus the new tests | as listed, once | 2–2.5 h VM, plus about 40 min macOS | VM, macOS |

Then the Codex review of 3c.1–3c.4, its validation and fix-ups per L40.

**Alternatives:**
- 3c.1 may merge into 3c.4 (one VM session, about 30 min saved), if the user prefers. The cost is that an MSVC header
  fix lands after the binding.
- The benchmark may move into 3c.2's end if that context stays small.

---

## 8. Decisions

### (a) Genuine user decisions

| # | Question | Options | Recommendation |
|---|---|---|---|
| A1 | O9: the Python type of a column (`page.cells(…).r_x0`) and of `Image.pixels` | (i) `memoryview` (`nb::memview`); (ii) `nb::array_api` (DLPack plus buffer; cannot be indexed); (iii) `numpy.ndarray`, with NumPy a hard dependency of `docling-pdf` | **(i)**: no new dependency, indexable from plain Python, zero-copy `np.asarray`, matches the exit wording (§2.2) |
| A2 | O3: wheel mode and how much 3c builds | (i) linked, no split probe (decide "linked" now; saves about 1.5 h); (ii) ship linked, probe split once per route, adopt split at 5b by the §3.4 rule; (iii) as plan §14 literally says, full split **and** linked wheels on all routes (+3–4 h; the split wheel cannot ship before 5b anyway) | **(ii)**: the shipped wheel is per-version until 5b regardless (§3.1); the probe answers the two real unknowns (manylinux libstdc++, Windows `SABIModule`) at about a third of (iii)'s cost |
| A3 | The UTM VM in 3c | two sessions (3c.1, 3c.4); delete 2e.2's build, venv and test trees on the VM (keep the clone); install CPython 3.12 arm64/x64; pip installs from the network inside venvs; no disk growth, stop and ask below 3 GB free | **yes, as listed** (§5.3) |

### (b) Engineering and host decisions (recommended; the user may override)

| # | Decision | Reasoning |
|---|---|---|
| b1 | Four sub-steps, reviewed together (§7) | Sized by context and route; the binding alone is the large one |
| b2 | Python names are the spec names (enums `CellKind.word_cells`); O(1) zero-argument accessors are properties, the rest methods; `Parser(**options)`; `DocumentId` is `int`; `Rect` is bound | Plan §3 uniformity; no O(n) properties (§1.1) |
| b3 | One `Error(RuntimeError)` with `category`, `page_number` | Mirrors the 3b SDK; per-category types are 4a's (3b b13) |
| b4 | No re-export from `docling_pdf/__init__.py` in 3c (timing deviation from §9.3) | Keeps the public surface unchanged until 4a's `Parser` replaces `DoclingThreadedPdfParser`; two public parsers would otherwise coexist |
| b5 | `Parser`/`Run` adapters (`shared_ptr` + mutex); GIL released for create, load, run, next, render, source reads, close and destroy (not while finalizing); render on a retained local `Page` | `close()` under a released GIL is otherwise a use-after-free reachable from Python (§1.4) |
| b6 | Cell row views via columns cached once per table wrapper; shapes give columns only; `text()` returns `list[str]` | Plan §4's Python idiom; needed by O8; no row-view work for fields 4b has not defined |
| b7 | `Image.pixels` is a `(h, w, 4)` view; a buffer slot on `Image` and `to_pil()` go to 4c | No duplicate export path in 3c; 4c owns `Image` |
| b8 | Copy rules of §1.2; no pickling | §9.3; `PageData` is out of v1 |
| b9 | SDK `Column::data()` (borrowed, `&&` deleted) | The only way to build an ndarray through the SDK (§2.1) |
| b10 | Build per §4: C API ON; `_native` needs both switches; C API tests under `THREADED_TESTS`; no `VERSION`/`SOVERSION` until 5c; library in the package dir; one FindPython; exact nanobind pin; setuptools stays | Assets beside the library; wheels cannot hold symlinks; no build-backend churn before 5b |
| b11 | Committed stubgen stub, ruff-excluded, drift check in the Linux job | Stubgen cannot run in cross-compiled wheel builds (D §3.7) |
| b12 | `check_exports` MSVC branch with `link /dump /exports` | Fixes a latent 3b bug; the check matters under MSVC too (§5.3) |
| b13 | ASan: Ubuntu container primary (`LD_PRELOAD`), macOS opportunistic, none on Windows; one bite | Proven route; lifetime is platform-independent |
| b14 | Benchmark per §6, kept in `review/bench/` | L46: design measurement only |
| b15 | RHEL system-library replay once in 3c.3 | Default ON reaches that build, and no other route covers it |
| b16 | Host: allow the 3c.2 agent's in-tree build to write into `docling_pdf/` | 3b.2's session refused that write, and the in-tree tests depend on it |

### Bugs and gaps noticed (classification)

| Item | Class | Action |
|---|---|---|
| `check_exports` cannot run under MSVC (`CMAKE_NM` empty) | **introduced by 3b**, latent (never built on MSVC) | fix in 3c.1 (blocks the Windows ctest) |
| `Column<T>` gives no data pointer for strided columns | **introduced by 3b** (an SDK gap, not a defect) | `data()` in 3c.2 |
| `local_build.py:102,105` passes `-DCMAKE_BUILD_TYPE` twice, so `checks.yml`'s `CMAKE_BUILD_TYPE: Debug` is dead (always Release) | pre-existing | **backlog candidate B12** |
| `MANIFEST.in` `recursive-include docling_pdf *.so *.pyd *.dll` puts in-tree binaries into a locally built sdist | pre-existing | **backlog candidate B13** (CI builds the sdist from a clean checkout) |
| Concurrent `render` of one page with the GIL released (also today's pybind path) | pre-existing | 4c closure audit, unchanged |

### Top risks

1. **Repair tools and the in-package library.** If auditwheel, delocate or delvewheel move or rename `libdocling_pdf`,
   the asset lookup breaks. If delvewheel leaves `docling_pdf.dll`'s `MSVCP140` import unrewritten, a machine without
   the Redistributable fails. Caught only by testing the repaired wheels in clean venvs (§4, §5).
2. **Two Python finders** (pybind11 and nanobind) choosing different interpreters, especially in CI's win_arm64
   cross-compile path for older CPythons (`local_build.py:27-75`). That path cannot be exercised locally (Q16).
3. **Split mode on manylinux** (`libstdc++_nonshared` in gcc-toolset) and on **Windows** (`SABIModule`,
   `python3.lib`). This is exactly what the probe tests, and why O3 waits for it.
4. **VM disk** (about 7.4 GB) and Windows Update between sessions. Stop and ask below 3 GB.
5. **CI has never run (Q16).** The `checks.yml` edits, the stub drift check and the per-version matrix are verified
   only by local replay. x86-64 GCC evidence for L54 needs CI.
