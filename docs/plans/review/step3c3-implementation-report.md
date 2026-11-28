# Step 3c.3 implementation report: Linux and macOS wheels, ASan exit proof, split probes, RHEL replay, O8

Base `f4726fc` (tree clean). Inputs: L56 (A2, b10, b13–b15), L46, L26, L37/L38, L40, L42, L48; `review/step3c-scoping.md`
§2–§6, §7 "3c.3", §8; `review/step3c2-implementation-report.md` §5; the 2e.1 and 3a.3 reports; plan §13.2, §13.5,
§14 "3c". Routes: macOS arm64 (Apple M3 Max, macOS 27.0), Rancher Desktop arm64 containers (8 CPUs, 16 GB VM).

**Verdict: done; the 3c exit is met on Linux and macOS.** The repaired manylinux aarch64 wheel and the delocated macOS
arm64 wheel keep `libdocling_pdf` in `docling_pdf/`, and both pass the native conformance in clean venvs with
`DOCLING_PDF_RESOURCES` unset. The exit read is clean under ASan/UBSan and the bite is caught as heap-use-after-free,
but only after a fix to the test: as committed in 3c.2 the proof could not see a missing owner (§3). The split probe
passes on both routes on CPython 3.11 and 3.15. The RHEL system build links the system libraries into
`libdocling_pdf` too. The wheel build had a bug introduced by 3c.2 that a fresh configure exposes; it is fixed (§1).

## 1. Commits

| Commit | Content |
|---|---|
| `56864b5` | `DOCLING_PDF_NANOBIND_SPLIT` (default OFF, probe only) in `CMakeLists.txt`; the limited-API branch of the GIL guard in `src/python/native.cpp` |
| `309f22d` | fix: `DOCLING_PDF_BUILD_PYTHON` declared before the C ABI section; `test_view_after_release` reads through `tobytes()` after dropping the shape views |
| `837f322` | `checks.yml`: the RHEL link check loops over `pdf_parsers` and `libdocling_pdf`; a stub drift step (3.15) |
| `515a582` | ruff format of the test |
| `299c2da` | `docs/plans/review/bench/3c-boundary/bench.py` (O8) |
| (this report) | `docs/plans/review/step3c3-implementation-report.md` |

All as the configured user with `-s` and the `Co-Authored-By` trailer. Nothing pushed.

**The fix in `309f22d` (introduced by 3c.2, blocks the exit).** 3c.2 guarded the system install of `libdocling_pdf`
and the headers with `if(NOT DOCLING_PDF_BUILD_PYTHON)`. But that option was declared about 60 lines later, so on a
**fresh** configure the variable was undefined and the install rule was taken. Every wheel build configures fresh:
- the macOS `uv build --wheel` failed with `file INSTALL cannot copy file … to "/usr/local/lib/libdocling_pdf.dylib":
  Permission denied`;
- the manylinux build runs as root, so it **silently** installed `libdocling_pdf.so` and both headers into
  `/usr/local` (`build-linked.log:3747-3750`).

3c.2 only reconfigured existing trees, so it never saw this. The option now comes before the C ABI section. A fresh
macOS wheel build then succeeds, with no `/usr/local` line in the log. On Windows, the same bug would have tried to
install into `C:/Program Files` in 3c.4.

**The split option.** `nanobind_add_module(_native BACKEND_MODULE nanobind_backend STABLE_ABI_VERSION 3.11 …)`. Split
mode puts the Python and nanobind include paths on the module itself, so `INCLUDE_DIRECTORIES` is set to those two
instead of `""` (L7 still holds: no core paths). Under `Py_LIMITED_API`:
- `PyGILState_Check` (not in the limited API) becomes nanobind's `NB_CALL(gil_check)`;
- below 3.13, `Py_IsFinalizing` becomes `sys.is_finalizing()` through `PySys_GetObject`, read as "finalizing" when
  `sys` is already gone.

The linked branch is unchanged. Its module was rebuilt and passed the conformance on macOS.

## 2. Wheels

### 2.1 manylinux aarch64 (container)

- **Route.** The image cibuildwheel 4.3.3 pins for `manylinux_2_28` aarch64,
  `quay.io/pypa/manylinux_2_28_aarch64@sha256:0333f44c…` (2026.10.21-1), with GCC 14.2.1 (gcc-toolset) and
  auditwheel 6.8.2. Run with `docker run --memory 7g`.
- **Deviation: the image directly, not `cibuildwheel --platform linux`.** This let one build tree serve the linked
  wheel and the split rebuild. The steps are cibuildwheel's:
  - `/opt/python/cp315-cp315` venv with the `[build-system].requires` build packages (setuptools 84.2.1, pybind11
    3.1.0, nanobind 3.1.0, wheel, cmake);
  - `BUILD_THREADS=4 pip wheel --no-build-isolation --no-deps .`;
  - `auditwheel repair -w wheelhouse` (cibuildwheel's default repair command).
- **Source.** `git archive` of `56864b5` (the fix in `309f22d` changes no wheel file; see §1).
- **Build time.** Linked wheel **609 s** with 4 jobs, while the ASan build shared the VM. The split rebuild in the
  same tree took **15 s** (`_native` only). 2e.2 reference: 8.4/8.8 min on the VM.
- **Repair.** `auditwheel show`: consistent with `manylinux_2_26_aarch64`; external symbols only from libgcc_s,
  libstdc++, libc, libdl, libpthread, librt and libm. Result:
  `docling_pdf-8.0.0-cp315-cp315-manylinux_2_26_aarch64.manylinux_2_28_aarch64.whl` (15.2 MB). **Nothing was
  grafted**: there is no `docling_pdf.libs/`.

**Wheel contents (binaries).** All in `docling_pdf/`, beside `pdf_resources/`:

| File | Size | Dynamic section |
|---|---|---|
| `libdocling_pdf.so` | 9.5 MB | NEEDED libpthread, libz, libdl, librt, libresolv, libstdc++, libm, libc, ld-linux; no SONAME (b10) |
| `_native.cpython-315-aarch64-linux-gnu.so` | 334 KB | NEEDED `libdocling_pdf.so`, libstdc++, libm, libgcc_s, libc; **RUNPATH `$ORIGIN`** |
| `pdf_parsers.cpython-315-aarch64-linux-gnu.so` | 9.7 MB | unchanged |

Plus `_native.pyi`, `py.typed` and the Python sources.

**Tests.** In a **fresh** container of the same image, without the build tree, I created a clean
`/opt/python/cp315` venv and ran `pip install <repaired wheel> pytest numpy huggingface_hub nanobind==3.1.0`. The
tests ran from a copy of `tests/` without `docling_pdf/`, with `DOCLING_PDF_RESOURCES` unset:

| Check | Result |
|---|---|
| `tests/test_unit_native_conformance.py` (49 TSV rows + lifetime, copy, error, GIL, exit) | **58 passed** |
| Stub drift: `python -m nanobind.stubgen -q -m docling_pdf._native -o …` with cp315, then `diff` against the committed stub | **no difference** (stubgen rc 0, diff rc 0) |

The assets resolved beside the installed `libdocling_pdf.so`: the render rows pass with the variable unset.

### 2.2 macOS arm64

**Route.** `git archive` of a working-tree snapshot (`309f22d`'s CMake fix plus `56864b5`). Then:
- `MACOSX_DEPLOYMENT_TARGET=14.0 BUILD_THREADS=6 uv build --wheel --no-build-isolation --python .venv/bin/python`, with
  CMake 4.4.4 from `.venv`;
- the `wheels.yml` retag: `wheel tags --remove --platform-tag macosx_14_0_arm64`;
- `delocate-wheel --require-archs arm64 -v` (delocate 0.13.0).

**Deviation:** no cibuildwheel on macOS. It installs python.org CPython with sudo, so `uv build` stands in.

**Build time.** **414 s** with 6 jobs, while the RHEL container ran. The split rebuild took **25 s**. 3c.2's in-tree
`local_build.py` with 8 jobs took 6 min 2 s.

**Results:**
- **delocate** found nothing to copy and left the wheel unchanged: there is no `.dylibs/`.
- `libdocling_pdf.dylib` (8.7 MB), `_native.cpython-315-darwin.so` (234 KB) and `pdf_parsers` (8.3 MB) are in
  `docling_pdf/`.
- `_native` loads `@rpath/libdocling_pdf.dylib` with `LC_RPATH @loader_path`.
- minos is 14.0 on all three.

| Check (clean `uv venv` with 3.15.0 outside the tree, wheel + pytest/numpy/huggingface-hub, `DOCLING_PDF_RESOURCES` unset) | Result |
|---|---|
| native conformance | **58 passed** |
| stub drift with 3.15 | **no difference** |

A wart, not a failure: `libdocling_pdf.dylib` keeps a build-tree `LC_RPATH` (`…/mac-src/externals/lib`). The cause is
that `install(PROGRAMS …)` copies the file without CMake's RPATH rewrite. The library has no `@rpath` dependency, so
dyld never uses that path. Backlog candidate (§9).

### 2.3 Where `libdocling_pdf` ends up

| Route | Repair tool | Location after repair | Loaded by `_native` through |
|---|---|---|---|
| manylinux aarch64 | auditwheel 6.8.2 | `docling_pdf/libdocling_pdf.so`, unmoved, not renamed; nothing grafted | RUNPATH `$ORIGIN` |
| macOS arm64 | delocate 0.13.0 | `docling_pdf/libdocling_pdf.dylib`, unmoved; wheel unchanged | `@rpath` + `LC_RPATH @loader_path` |
| RHEL 10 system build | none (`pip install` of the raw wheel) | `docling_pdf/libdocling_pdf.so` | RPATH `$ORIGIN` (RHEL's ld writes DT_RPATH) |

## 3. ASan exit proof and its bite

**Route (L48).**
- `ubuntu:noble` arm64 with GCC 13.3.0, CMake 3.28.3 and the system CPython 3.12.3; `docker run --memory 7g`; source
  `56864b5`.
- Packages: `g++ make cmake git ca-certificates zlib1g-dev pkg-config file binutils python3-dev python3-venv`; a venv
  with nanobind 3.1.0, pybind11, pytest, numpy and huggingface_hub.
- Configure: Release, Python ON, C API ON, `CMAKE_BUILD_WITH_INSTALL_RPATH=ON`.
- Sanitizer flags: C/C++ `-fsanitize=address,undefined -fno-sanitize-address-use-after-scope -fno-omit-frame-pointer
  -g`; exe, shared and module link flags `-fsanitize=address,undefined`.
- `cmake --build --target _native`: **781 s**. The module and the library are staged beside `__init__.py` and
  `pdf_resources/`.

Run command (3c.2 §5):

```
LD_PRELOAD="$(gcc -print-file-name=libasan.so):$(gcc -print-file-name=libubsan.so)" \
ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0:log_path=… \
UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1:suppressions=ubsan.supp:log_path=… \
PYTHONMALLOC=malloc python -m pytest tests/test_unit_native_conformance.py
```

The suppression file is `signed-integer-overflow:arm_neon.h` (B6). Reports go to `log_path` files, so a pytest capture
cannot hide them.

| Run | Result |
|---|---|
| Proof, 3c.2's test | 58 passed, no ASan/UBSan log |
| **Bite** on 3c.2's test: in `column_view`, `nb::capsule owner(&empty, [](void*) noexcept {})`, so the capsule neither copies nor retains the column | **passed, no report: the proof could not bite** |
| Proof, test as fixed in `309f22d` | **58 passed, no ASan/UBSan log** (all 58, including the GIL and interpreter-exit subprocess tests) |
| **Bite** on the fixed test (`-k test_view_after_release`) | **caught**: `ERROR: AddressSanitizer: heap-use-after-free … READ of size 8` in `memcpy` (from `memoryview.tobytes`). The memory was freed by T0 in `page_storage::~page_storage` (the word-cell `std::vector<page_item<PAGE_CELL>>`) and allocated by worker T8 in `page_item_sanitator<PAGE_CELLS>::create_word_cells` (`cells.h:1586`). Exit status 1. |

**Why the first bite passed.** A scratch probe on the bite build, not committed, showed two independent holes:
1. **The reads were invisible.** `a.tolist()` and `np.asarray(a)` load in uninstrumented CPython and NumPy code, so
   ASan never checks them, and freed memory keeps its values in quarantine. `a.tobytes()` copies through `memcpy`,
   which ASan intercepts, and is reported.
2. **Something else kept the page alive.** The test also held `xs = page.shapes().x()`, and those views retain the
   page, so the word cells were never freed. `tobytes()` with `xs` alive gives no report; with `xs` dropped it gives
   the use-after-free.

The test now reads `a.tobytes()`, compares it with the value taken before `close()`, and checks `px` and `xs` first,
then deletes them and collects before it reads `a`. The other reads (`tolist`, NumPy, read-only, strides) stay. The
proof is classed as "introduced by 3c.2, blocks the exit" (L42).

No sanitizer finding in our code. macOS ASan was not tried (optional).

## 4. Split probes (L56 A2: probe only, not shipped)

**The same probe on both routes:**
- `DOCLING_PDF_NANOBIND_SPLIT=ON` through `CMAKE_ARGS`, in the tree that had just built the linked wheel. That tree
  had dropped its `_native*.so` and setuptools' `build/lib*` and `build/bdist*`. Only `_native` rebuilt.
- One split wheel per route. Each is tagged `cp315-cp315` because `pdf_parsers` is per-version; it is not repaired or
  retagged.
- Conformance on CPython 3.15 from the installed wheel, and on CPython 3.11 from the wheel's files staged on
  `PYTHONPATH`. Both venvs have `nanobind-backend` 1.0.0 from PyPI.

| Route | Module | Inspection | 3.15 | 3.11 | Outcome |
|---|---|---|---|---|---|
| macOS arm64 | `_native.abi3.so`, 126 KB (linked: 234 KB) | `Py_LIMITED_API=0x30b0000`; `nm -u` lists only stable-ABI functions; `@rpath/libdocling_pdf.dylib`, `LC_RPATH @loader_path` | **58 passed** | **58 passed** (also from the CMake build tree before the wheel) | **pass** |
| manylinux aarch64 | `_native.abi3.so`, 201 KB (linked: 334 KB) | NEEDED `libdocling_pdf.so`, libstdc++ and others, RUNPATH `$ORIGIN`; 16 undefined `GLIBCXX` symbols (dynamic libstdc++, as linked); `auditwheel show`: manylinux_2_26-consistent; `abi3audit`: **0 ABI violations** (its 3 "version mismatches" are 3.6/3.10 symbols against its default baseline, below the 3.11 floor) | **58 passed** | **58 passed** | **pass** |

- **Both risks from the scoping did not materialise** (§3.4: libstdc++_nonshared on manylinux, the limited API).
- `test_live_run_at_interpreter_exit` passes on 3.11. This exercises the `sys.is_finalizing()` branch, the one CPython
  below 3.13 needs.
- **Still open for the §3.4 adoption rule (5b):**
  - rule 1: Windows (3c.4) is still needed;
  - rule 2: within 5 % per call, per §6 G below;
  - rule 3: the `nanobind-backend` wheel listing for every shipped tag was not checked here.

## 5. RHEL system-library replay (CentOS Stream 10 arm64)

**Route.**
- `quay.io/centos/centos:stream10` arm64 (the image was already present), `docker run --memory 10g`.
- `ci-job.sh` was generated from `checks.yml` `rhel10-system-deps` at `837f322`'s content: each `run:` verbatim with
  its `env:`, under `bash -e`, and `actions/checkout` replaced by `git archive` of the snapshot.
- **Deviation (brief):** the last step, unit tests and parse regression, was replaced by the native conformance file.

| Step | Result |
|---|---|
| Install the system libraries (CRB, EPEL) | ok, 259 s |
| Build and install the wheel (`USE_SYSTEM_DEPS=ON`, the `uv.lock` dependencies including `nanobind==3.1.0`) | ok, 187 s (only Blend2D/asmjit are bundled); `CMakeCache.txt`: `USE_SYSTEM_DEPS`, all nine `DOCLING_PDF_SYSTEM_*` and `DOCLING_PDF_BUILD_C_API` are `ON`; `_native.cpython-312-aarch64-linux-gnu.so` and `libdocling_pdf.so` are in the package |
| Link check, new loop | ok: **`pdf_parsers` and `libdocling_pdf.so` both resolve libqpdf.so.29, libjpeg.so.62, libopenjp2.so.7, liblcms2.so.2, libloguru.so.2, libfreetype.so.6 and libz.so.1 from `/lib64`**; no defined `QPDF::` dynamic symbol in either |
| `tests/test_unit_native_conformance.py` (installed wheel, in-tree `docling_pdf/` deleted by the job) | **58 passed** |

Extra inspection:
- `_native` has NEEDED `libdocling_pdf.so` and RPATH `$ORIGIN`.
- `libdocling_pdf.so` defines 36 global `dpdf_*` dynamic symbols; its other 54 `.dynsym` entries are local
  (lowercase in `nm -D`, libstdc++ regex templates).
- For `libdocling_pdf` the `QPDF::` check is not discriminating, since its version script hides everything anyway;
  `ldd` is the evidence there.

The libraries are linked shared, so the qpdf-11 difference of L38 does not touch these rows.

## 6. O8 boundary benchmark (L46: a design measurement only)

**Script.** `docs/plans/review/bench/3c-boundary/bench.py`: through `_native` only, best of 5, macOS arm64, CPython
3.15.0, NumPy 2.5.5, from the installed linked wheel (§2.2), and the split wheel for G. Run twice; run 2 was on an idle
machine, and run 1 agrees within a few percent.

**Pages:**
- synthetic dense text: 80 lines × 50 five-letter words, built with `tests/pdf_builder.py`, giving 23,920 char cells
  (spaces included) and 4,000 word cells;
- synthetic shapes: 4,000 subpaths;
- context: page 1 of the corpus' `2206.01062.pdf`, with 11,970 chars and 1,887 words.

Per-page parse (load + run + page, 1 thread): synthetic 75.8 ms, real 97.4 ms.

ns per cell, run 2 (linked):

| Case | char (synthetic) | word (synthetic) | char (real) | word (real) |
|---|---|---|---|---|
| table handle `page.cells(kind)` | 1.9 | 2.1 | 2.0 | 2.1 |
| **A** columns: 8 × `np.asarray` + a sum of 4 | **4.4** | 6.2 | 5.0 | 6.9 |
| **B** row views: 4 coords + `.text` | **146.3** | 146.7 | 134.5 | 159.0 |
| **C** `list(cells)` | 46.2 | 39.7 | 42.1 | 39.5 |
| **D** strided op (stride 456 B) | 2.3 | 3.4 | 2.7 | 3.5 |
| **D** same op on contiguous copies | 0.9 | 0.9 | 1.0 | 1.2 |
| **D** making the 4 contiguous copies | 2.7 | 2.9 | 2.9 | 2.5 |
| **E** `text()` → `list[str]` | 10.6 | 20.3 | 11.1 | 25.5 |
| **E** row-view `.text` | 58.9 | 70.4 | 59.5 | 81.7 |

**F (shapes, 4,000 subpaths):** `x()` + `y()`, one view per subpath: **266 ns/subpath (1.07 ms)**; with
`np.concatenate` of each: 600 ns/subpath.

**G (split against linked, same interpreter):**

| Case | Run 1 | Run 2 |
|---|---|---|
| B char | +5.7 % | −6.6 % |
| B word | +2.1 % | +1.7 % |
| B real char | +1.8 % | +1.1 % |
| B real word | +3.2 % | +1.0 % |
| A | within ±0.3 ns/cell | within ±0.3 ns/cell |
| F | −2 % | +4 % |

No consistent penalty: the sign flips between runs and the mean is about +1 %, inside run-to-run noise. On macOS this
is consistent with §3.4 rule 2 (within about 5 %).

**Reading the numbers.**
- **Strided against contiguous.** The 4-column op costs 1.4–2.3 ns/cell more strided, which is 0.03 ms on a dense
  24k-char page, about 0.05 % of its 76 ms parse. A consumer that wants contiguous arrays pays 2.7 ns/cell (0.06 ms
  per page) to copy.
- **Per-row Python access** is 135–160 ns/cell, 3.5 ms on the same page (about 4.6 % of parse). It is dominated by
  Python object and attribute work (C alone is 40–46 ns), which a different store would not change.
- **Text** is dominated by `str` construction: a `text()` list costs 10–26 ns/cell against 59–82 ns/cell for `.text`
  per row. An arena would remove only the per-cell UTF-8 copy before `str` is built.

**Recommendation for O8: close it as "strided AoS, no second store, no text arena" (plan §4).** The one cost that scales
like per-row access is shapes: one view per subpath, 266 ns each. That is 1.1 ms for 4,000 subpaths and would be about
27 ms on a 100k-subpath page. I recommend that 4b weigh flat arrays plus offsets for shapes (plan §4's option) when it
defines the shapes surface. That is a design choice for 4b, not a defect.

## 7. Other verification

| Check | Result |
|---|---|
| macOS ctest after the split option (`/tmp/step3b1/build-py` reconfigured with `SPLIT=OFF`, all targets; `build-native` with the `checks.yml` target list) | **19/19, 11/11** |
| The same after the option move | **19/19, 11/11** |
| macOS in-tree check of the rebuilt linked `_native` (staged), 3.15 | 58 passed |
| `uv run pre-commit run --all-files` (end) | **all passed** (one ruff reformat of the test, committed as `515a582`) |

No full pytest (3c.4, brief).

## 8. What 3c.4 needs

- **Windows split probe:** `nanobind_add_module` stops with a fatal error in split mode unless `find_package(Python …)`
  includes `Development.SABIModule` on Windows (CMake ≥ 3.26, `python3.lib`). Add it under `if(DOCLING_PDF_NANOBIND_SPLIT
  AND WIN32)`; it is not added here, being untested. The `Py_LIMITED_API` branch in `native.cpp` is platform-neutral.
- **Fresh configures** now work (§1). The Windows wheel build would otherwise have tried to install the DLL and the
  headers into `C:/Program Files`.
- **delvewheel:** check `delvewheel show`, and confirm that `docling_pdf.dll` stays in `docling_pdf/` and that its
  `MSVCP140` import is rewritten (scoping §4). Auditwheel and delocate needed no flag.
- **The probe recipe that worked here:** after the linked build, remove `docling_pdf/_native*`, `build/lib*` and
  `build/bdist*` (otherwise the stale linked module lands in the split wheel), set
  `CMAKE_ARGS=-DDOCLING_PDF_NANOBIND_SPLIT=ON`, rebuild, then install `nanobind-backend` in the test venvs.
- **The full macOS `uv run pytest tests` once:** baseline 1292/2/15 of 1309, plus the 58 native tests. Also check the
  stub drift step's `uv run python -m nanobind.stubgen` once in a `uv sync` venv; here it ran in pip venvs on both
  routes.
- **`test_view_after_release` has changed** (§3). Any port of the exit proof to another language should read through an
  instrumented or intercepted path and drop every other owner first.

## 9. Not verified

- `cibuildwheel` itself, on either route (Linux used the pinned image directly, macOS used `uv build`).
- x86_64, Windows, CI (Q16).
- Linux wheels other than cp315.
- The split wheels repaired or retagged.
- `nanobind-backend` wheels for every shipped tag (§3.4 rule 3).
- macOS ASan.
- The RHEL unit tests and parse regression with this build (2e.1 ran them; this replay ran the native conformance
  only).
- The `checks.yml` stub drift step as a GitHub job: its command ran in pip venvs, not in `uv run`.
- The benchmark on Linux.

## 10. Backlog candidates

| Item | Class | Evidence |
|---|---|---|
| `libdocling_pdf.dylib` in the macOS wheel keeps a build-tree `LC_RPATH` (`…/externals/lib`): `install(PROGRAMS)` skips CMake's RPATH rewrite. Harmless (no `@rpath` dependency); fix with 5c's packaging (`install(TARGETS)` with per-platform destinations) | introduced (3c.2), non-critical | §2.2, `otool -l` of the wheel's library |
| `test_views_keep_their_owner_alive` reads its column and shape views through `x0[0]` and `tolist()` (uninstrumented), and its row views also retain the page, so a missing column or shape owner would pass under ASan there (its row-view reads run in the instrumented binding). The exit proof (`test_view_after_release`) covers the column owner; a shape-owner bite was not run | introduced (3c.2 test), non-critical | §3 probe |

No upstream or pre-existing finding. B5/B6 workarounds as in L48; the UBSan suppression produced no log.

## 11. Logs (Mac, `/tmp/step3c3/`)

- `ml/build.sh`, `ml/test.sh`, `ml/show.sh`, `ml/out/build-*.log`, `ml/test.log`, `ml/show.log`;
- `asan/run.sh`, `asan/rerun.sh`, `asan/probe.py`, `asan/out-c/`, `asan/out2/` (the bite report
  `bite.asan.161`);
- `rhel/ci-job.sh`, `rhel/rhel.log`, `rhel/out/native.log`;
- `mac-wheel.sh`, `mac-build-wheel-*.log` (`…-linked-prefix.log` is the `/usr/local` failure);
- `bench-{linked,split}-{1,2}.txt`; `mac-ctest*.log`; `precommit*.log`.

**Clean-up.** Containers `s3c3-asan`, `s3c3-asan2`, `s3c3-ml`, `s3c3-mlt`, `s3c3-mls`, `s3c3-rhel` and `s3c3-insp`
were removed, along with the committed image `s3c3-asan:work` and the pulled manylinux image. `docker ps -a` is empty;
the images are the five that were there before.
