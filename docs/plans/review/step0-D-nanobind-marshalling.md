# Step 0 / Investigation D — Binding architecture and zero-copy marshalling

- **Scope:** the current pybind11 boundary, the plan's binding architecture against U1 (uniform API in every language), U2 (no copies or serialization on the hot path) and U4 (nanobind), nanobind feasibility, and a recommended layering.
- **Inputs:** fork `docling-pdf` at `2c1d106` (v7.28.0; PR #467 has landed as `f906bc4`). Plan rev 2 `docs/plans/standalone-multilanguage-bindings.md` §2, §3, §4, §7, §8, §10, §13. `docs/plans/LEDGER.md` U1, U2, U4.
- **External sources:** nanobind cloned 2026-11-25 at `af676a3` (2026-11-01). Latest release **v3.1.0** (changelog date Sep 28, 2026; the tag commit is dated 2026-09-18). PyPI `nanobind-backend` **1.0.0** (uploaded 2026-08-22, the only release). `docling-core` 2.108.0. Doc paths below are relative to the nanobind repository (https://github.com/wjakob/nanobind).
- **Method:** read only, plus one micro-benchmark built in the scratchpad. Nothing in the repository was changed apart from this report.

---

## 1. The current boundary: what crosses and how

### 1.1 Size of the surface to port

| File | Lines | pybind11 content |
|---|---:|---|
| `app/pybind_parse.cpp` | 1,593 | 22 `class_`, 123 `.def`, 113 `def_readonly/readwrite/property`, two dict-building export visitors |
| `src/pybind/edit_bindings.h` | 1,034 | 10 `class_`, 77 `.def` in templates that are applied to `PdfReader`, `PdfWriter` and `PdfEditor`, so the effective method count is higher |
| `src/pybind/utils/pybind11_json.h` | — | bridges `nlohmann::json` to Python objects (vendored pybind11_json) |
| Engine headers that still use Python | | `docling_threaded_base.h` (`pybind11::object` BytesIO input; GIL release in `join_workers`), `docling_parser.h` (legacy; BytesIO), `docling_resources.h` (`PyImport_ImportModule("docling_parse")`) |
| Python layer | ≈6,800 | `pdf_parser.py` 2,085 (mostly pydantic materialization, which is deleted rather than ported), `_pdf_document.py` 1,905, `pdf_editor.py` 1,034, `_pdf_compat.py` 473, plus smaller modules |
| Build glue | | `CMakeLists.txt:285-321` (`find_package(pybind11 CONFIG REQUIRED)` is unconditional; `pybind11_add_module(pdf_parsers …)`; a test links `pybind11::embed`), `pyproject.toml` build-requires `pybind11>=2.13.6`, `setup.py` → `local_build.py` → CMake, `package_data` globs `*.so/*.pyd/*.dll` |
| Wheels | | `.github/workflows/wheels.yml`: Python 3.10–3.15 × {manylinux x86_64, manylinux aarch64, macOS arm64, win_amd64 (MinGW-w64, "MSYS Makefiles", three runtime DLLs copied in by hand), win_arm64 (MSVC, now "Visual Studio 18 2026" with `-A ARM64`; the plan says 17 2022)} = 30 wheels. There are no free-threaded wheels. MSVC builds use the `/MD` CRT (`CMakeLists.txt:84`). |

### 1.2 Hot-path copy and serialization hotspots (ranked by cost to Docling)

1. **Cells (dominant).** `_to_cells_from_decoder` (`pdf_parser.py:621`) makes about 20 pybind11 attribute crossings per cell. Each `def_readonly` on a `std::string` (`text`, `font_key`, `font_name`, …) allocates a new `str` and decodes UTF-8 every time it is accessed. The function then builds a `PdfTextCell` and a `BoundingRectangle` with pydantic validation, plus an `rgba.model_copy()` per cell. Measured (§3.6): the pydantic part costs about **3.7 µs per cell**. This is the mechanism behind C6, where the Python replay reaches 33% scaling efficiency.
2. **Shapes.** `get_x/get_y/get_i/get_dash_array/get_rgb_*` return `std::vector&` with `reference_internal`. Because `pybind11/stl.h` is included, each call **copies the vector into a new Python list**: the policy does not help, and the header comment "Typed Resource Bindings (for zero-copy access)" (`pybind_parse.cpp:403`) is inaccurate. The loop also creates one `Coord2D` per point and calls `get_rgb_*` again for every sub-path (`pdf_parser.py:658-695`).
3. **Rendered page image.** The native canvas (`shared_ptr<vector<uchar>>` in `page_render_result::image_data`) is copied into `pybind11::bytes` with the GIL held (`pybind_parse.cpp:1424`, and in `render_image` at `:708`). It is then copied again by `PILImage.frombuffer(...).copy()` (`pdf_parser.py:1700`), and a third time by `crop()` when a crop is requested. That is two full copies per page, about 7.8 MB each for Letter at scale 2.
4. **Bitmaps** (off for Docling per C18, on for other callers). `get_image_as_bytes()` builds a native `std::vector` and then a `bytes` (two copies). Python then decodes it with PIL, converts to RGBA, and `ImageRef.from_pil` encodes **PNG plus a base64 data URI**: a full re-serialization.
5. **Document-level data.** `get_annotations`, `get_structure` and the TOC go `nlohmann::json` → dict (a recursive walk in pybind11_json) → pydantic `model_validate`. This happens once per document, so the cost is moderate.
6. **PDF input.** `bytes_io.read()` (copy) → `pybind11::bytes` → `cast<std::string>()` (second copy) → `make_shared<std::string>` (`docling_threaded_base.h:395-397`). That is two copies where the plan's v1 contract allows one.
7. **Small per-result items:** timings `unordered_map` → dict, `image_shape` → list. The result also keeps the **whole page decoder** alive (QPDF and resources). That costs memory rather than copies, and §6 of the plan already addresses it.
8. **Editor:** dicts per `page_info`, `bytes` for images and attachments, JSON results. This is the interactive path, not the hot path.

**Conclusion:** the expensive boundary is per-element crossing plus pydantic construction, not the C++→binding call mechanism. Any design where Python walks cells element by element into Python objects keeps most of the cost, whether it uses pybind11 or nanobind.

---

## 2. The plan's binding architecture against U1 and U2

The plan has a stable C ABI as the base (D-K8), a header-only C++ RAII wrapper over it (§7 "C++"), Python on nanobind (§7 "Python"), Rust via bindgen over the same header, FlatBuffers `page.fbs` as the persistence form (D-K3), and "owned output handles, not mandatory copies" (§7).

**What already fits:** a C ABI as the single contract, owning handles with borrowed `ptr+len` views, "nothing is called zero-copy without naming the allocation and ownership path" (§12), one conformance corpus across C++, Python and Rust (§12), and D-K1 (not shaped around pydantic).

**Gaps:**

- **G1. Python's attachment point is unspecified (U1).** §7 "Python" says the core views are "thin over the native handles", but nothing says whether the nanobind module binds the C ABI or C++ core types directly. If it binds the core, Python can grow capabilities and semantics that the C ABI, the C++ SDK and Rust lack. That is exactly the "low-level C API plus a different high-level Python API" that U1 forbids.
- **G2. `Page::data(opts) -> PageData` is a serialization step on the hot path (U2).** §3 says content "crosses as a lazy view over `PageData`". As written, every consumer pays a native pass that copies all held content into a FlatBuffer, and O2 only decides *when* that happens. It is far cheaper than pydantic, but it is still a full copy and serialization of page content.
- **G3. The `page.fbs` layout is not specified with zero-copy in mind.** A FlatBuffers table per cell (strings inline per cell) gives O(1) accessors, but it rules out zero-copy columns: every coordinate read becomes a per-element call in Python. FlatBuffers *vectors of scalars* are contiguous and aligned, so a struct-of-arrays layout gives zero-copy `numpy`/`memoryview`/DLPack columns in Python, slices in Rust and `std::span` in C++.
- **G4. How Python reads `PageData` is unspecified.** The pure-Python `flatbuffers` runtime interprets vtables in Python on every field read and would be slower than nanobind attribute access. Python views must use the generated C++ accessors compiled into the extension. Those are header-only and only read bytes, so there is no ABI coupling.
- **G5. O3 mischaracterizes split mode.** §7 reads "linked stable ABI on 3.12+, or split mode for 3.11". In fact split mode is a general alternative: **one** wheel per platform for every CPython from 3.10 up (§3.2). Its prerequisites tie O3 to O4, and the plan currently schedules O4 only "before Phase 5", while Python moves to nanobind in Phase 4.
- **G6. No views for the rendered `Image` or for `EncodedImage`, and no ownership rule for Python views.** The §7 ownership rule ("bindings enforce that no view outlives its handle") has no defined Python mechanism. The natural mechanism is the reverse: the view *keeps the handle alive*.
- **G7. Pydantic interop, pickling, deepcopy and typing stubs are not addressed.** Docling's own pydantic models hold the parsed page (investigation C covers the consumer side).

### 2.1 Should Python bind the C++ core directly, or go through the C ABI?

| | **P1: nanobind over C++ core types** | **P2: nanobind over the C ABI (via the header-only C++ SDK)** |
|---|---|---|
| U1 uniformity | Enforced only by review and the conformance suite; Python-only features can drift in. | **Structural:** Python can only do what the C ABI offers. Python, the C++ SDK and Rust are projections of one header. |
| U2 zero-copy | Spans and `string_view` map directly to ndarray and `str`. | The same: the C ABI returns `ptr+len` views valid for the handle's lifetime, and nanobind wraps them as ndarray, memoryview or DLPack with the handle as owner. |
| Per-call overhead | One C++ call. | One extra C call (a few ns), negligible against a Python call of about 50–100 ns. Only call granularity matters: columns are fetched once per page, never per cell. |
| Errors | Exceptions translated directly. | Status plus structured error → exception; mechanical, and can be generated from the header. |
| Native artifacts | The Python extension statically embeds the core, so there are two different native builds (wheel and C library). | **One** native library per platform (`libdocling_pdf`) shared by the wheel, C, C++ and Rust. The wheel's extension is a thin shim. |
| Wheel matrix | The large core is rebuilt per Python version unless the whole extension uses split mode or abi3. | Only the thin shim is Python-specific. With split mode there are 5 wheels; even without it, the per-version part is small and quick to build. |
| C++ SDK and Rust readiness | The C ABI must be built separately later, with a risk of semantic mismatch. | They are ready by construction once the Python migration is done; Python is the first heavy user of the C ABI, which de-risks it. |
| Sequencing | Python could start before the C ABI is complete. | Python needs a C ABI entry for each feature first. This matches the plan's phase order (Phase 2 C ABI slice → Phase 4 Python). |

**Recommendation: P2.** Python binds the same header-only C++ SDK that C++ users get, and that SDK wraps the C ABI. P1's advantages are developer convenience; its main cost is U1. P2's costs are mechanical (error mapping, needing an ABI entry first). The core stays statically linked *inside* `libdocling_pdf`; only the C ABI is exported (hidden visibility, as §7 already requires).

One caveat: the editor (`Document`) C ABI comes only in Phase 7 (D-N4), so a strict P2 would leave `PdfEditor` without a native path between Phases 4 and 7. Options are (a) a temporary, clearly internal nanobind binding of `docling_editor` until Phase 7, which is acceptable only if it is marked non-API, or (b) moving the editor C ABI earlier. This is a user decision (see §5).

---

## 3. nanobind specifics (v3.1.0)

### 3.1 MinGW
- **Supported for linked builds:** "Nanobind now officially supports the **MinGW-w64** … compilers" (v2.10.1, Dec 8, 2025, PR #1188), and nanobind's CI runs an MSYS2 MINGW64 / GCC 15.2 job (`.github/workflows/ci.yml:152-206`).
- **Not supported by the official split-mode backend:** `docs/split_mode.rst` "Limitations" lists Windows as "MSVC with the `/MD` runtime" only. A MinGW build would need its own custom backend compiled per Python version, which gives up the one-wheel benefit.
- Split mode also states "statically linking the C++ library into an extension or a backend module is unsupported". That **conflicts with the D-N12 option "MinGW with static libstdc++/libgcc/winpthread"**.
- **Consequence:** O4 (MSVC on amd64) should be decided **before Phase 4**, and the answer should be MSVC. The core already builds with MSVC for win_arm64.

### 3.2 Stable ABI and split mode
- **Linked `STABLE_ABI`** needs **Python ≥3.12** and is ignored on older versions (`docs/api_cmake.rst:65-73`). Its documented performance cost: "use of the stable ABI without split mode comes at performance cost" (`:176-179`). With the 3.11 floor (D-N15), this means an abi3 wheel for 3.12+ plus a separate 3.11 wheel: 10 wheels.
- **Split mode** (new in v3.0.0, Aug 22, 2026): the frontend targets the **3.10 stable ABI**, giving one wheel per platform. The per-Python-version backend comes from the `nanobind-backend` PyPI package.
  - Backend 1.0.0 has wheels for cp310–cp315 on macOS x86_64/arm64, manylinux x86_64/aarch64/riscv64 and win_amd64, plus **win_arm64 only for cp311+**, which matches the 3.11 floor.
  - The extension declares `nanobind-backend>=1.0` as a runtime dependency, and the docs forbid an upper bound.
  - Requirements: a shared C++ runtime; MSVC `/MD` on Windows; libstdc++ as manylinux provides it; libc++ on macOS. There are no musllinux backends, and the project does not build musllinux today.
- **Measured overhead:** on macOS arm64 / CPython 3.13, the same micro-benchmark (§3.6) gave 182 ns/cell in split mode (`ext.abi3.so`) against 175 ns/cell linked: about 4%, within noise.
- **Maturity risk:** split mode and backend 1.0.0 are three months old. Fallback: linked per-version wheels, today's 30.
- **Packaging note:** nanobind's documented path is scikit-build-core, where `wheel.py-api` sets the abi3 tag. The current setuptools → `local_build.py` flow would need manual re-tagging, which it already does for macOS.

### 3.3 Free-threaded Python
- **Linked** `FREE_THREADED` works since 2.2.0 for 3.13t and later, with one wheel per version. Split mode supports free-threading only through the provisional **`abi3t`, 3.15t and later** (PEP 803), built once for abi3 and once for abi3t.
- Loading any extension that does not opt in **re-enables the GIL process-wide** (`docs/free_threaded.rst`), so Docling's other extensions matter.
- **Binding audit needed:**
  - `Run` is single-consumer (§4): guard `next()` with `nb::ft_mutex` or a native lock.
  - `Page`, `PageData` and the views are immutable, so they are safe.
  - `Document` already has a native lock.
  - nanobind 3 locks `bind_vector`/`bind_map` in free-threaded builds; that is irrelevant if those are not used.
- **Relevance:** C6 shows Python-side page processing is the throughput ceiling, so free-threading is the next step after the boundary fix. That makes it a v1 or v1.x decision.

### 3.4 ndarray, ownership and zero-copy
- `nb::ndarray<Framework, T, …>(ptr, shape, owner, strides)` copies nothing. The `owner` is any Python object, typically the `Page` wrapper (via `rv_policy::reference_internal`) or an `nb::capsule` that holds a `shared_ptr` or C handle and releases it in its deleter (`docs/ndarray.rst` "Data ownership").
- With `rv_policy::automatic` and no owner, nanobind **copies**. Every view binding must therefore set an owner explicitly; the docs call this "one of the most frequent issues".
- Framework tags:
  - `nb::numpy` needs numpy at runtime.
  - `nb::memview` gives a plain `memoryview`.
  - `nb::array_api` (since 2.10.1) gives a buffer-protocol object with `__dlpack__`/`__dlpack_device__`, so there is no hard numpy dependency. Versioned DLPack carries a read-only flag.
  - Strided views are supported, so even today's array-of-structs `page_item<PAGE_CELL>` could expose double fields as strided columns. The real layout (5 `std::string`s plus a `shared_ptr` per cell, `src/parse/page_items/page_cell.h`) argues for a columnar `PageState` anyway.
- **Verified in the micro-benchmark:** a column view kept its owning page alive after `del page` (`OWNDATA=False`, `WRITEABLE=False`).
- Since v3.0.0, ndarray deallocation and the `shared_ptr` deleters use PEP 788 on 3.15+ and skip their work instead of hanging at interpreter finalization. This is relevant to today's `_Py_IsFinalizing` handling in `join_workers`.

### 3.5 Columnar data versus per-object classes
- Per-object `nb::class_` views (holding a shared reference plus an index) give a pydantic-like attribute surface (`cell.text`, `cell.rect.r_x0`).
- Columns (`cells.x0` → ndarray; `text` through offsets plus a UTF-8 blob) give vectorized access.
- Both can sit over one columnar store. The same two shapes, an indexed view and a column span, exist naturally in C++ (`std::span`), Rust (`&[f64]`) and C (`ptr+len`), so U1 holds.
- nanobind 3.0 performance changes relevant here:
  - `make_iterator` no longer raises a C++ exception at the end (a 4-element loop went from 5167 ns to 125 ns).
  - `list_builder`/`tuple_builder` speed up building sequences of known size in stable-ABI and split builds.
  - Interned attribute keys (an attribute lookup went from 30 ns to 9 ns).
  - `.freeze()` makes types immutable on 3.15+ and speeds up constructor dispatch by 7–10%.
- Upstream benchmark (`docs/benchmark.rst`): about 3× lower call overhead than pybind11 for simple functions and about 10× when classes are involved.

### 3.6 Micro-benchmark (scratchpad; macOS arm64, CPython 3.13, nanobind 3.1.0, pydantic 2.14.4, docling-core 2.108.0, 20,000 cells, best of 3)

| Access pattern | ns per cell |
|---|---:|
| A: today-like `PdfTextCell` + `BoundingRectangle` pydantic construction (values read through views) | **3,852** |
| B: nanobind `CellView` per cell, read 4 coordinates and the text | **175** (split mode: 182) |
| C: create `CellView` objects only | 55 |
| D: 4 zero-copy numpy columns + one `list[str]` of texts via `list_builder` | **13** |

Native views are about 22× cheaper than pydantic for per-object access, and columns about 300× cheaper. Pydantic construction dominates A. Today's real path also pays pybind11 getters, which cost more than B. The source is a single file, kept outside the repo; it can be recreated from the description: a `PageStore` with `vector<Cell>` plus a UTF-8 blob, `CellView{shared_ptr, index}`, and `column(k)` as a strided `nb::ndarray<nb::numpy, const double>` with `reference_internal`.

### 3.7 Typing stubs
- `nanobind.stubgen` and the CMake `nanobind_add_stub` produce `.pyi` files from runtime signatures. ndarray parameters appear as typed array annotations.
- The module must be **importable** at stub time, which is impossible when cross-compiling (win_arm64 for Python <3.12 is cross-built today, see `local_build.py:28`).
- **Plan:** generate the stubs on a native Linux job, ship them with `py.typed`, and add a CI drift check.
- Since v3.0.1, stubgen writes qualified names for nested classes.

### 3.8 Native types inside pydantic models
- Pydantic needs either `arbitrary_types_allowed` (an isinstance check only; `model_dump` fails or passes the object through) or a `__get_pydantic_core_schema__` classmethod on the type.
- The classmethod can be attached from Python after import, because nanobind type objects are mutable unless `.freeze()`d (3.15+). The schema would be an `is_instance_schema` with a plain serializer that calls `to_dict()` only when the containing model is dumped, which is off the hot path.
- Docling-side pydantic models and multiprocessing also need:
  - `__deepcopy__`/`__copy__` returning `self` (the views are immutable);
  - `__reduce__` (pickle) through the `PageData` bytes. A FlatBuffer-backed page makes this a single buffer copy.
- `isinstance(x, docling_core…TextCell)` cannot hold for native views. That is investigation C's question.

---

## 4. Recommended layering

```text
            Python (nanobind)          C++ SDK (header-only)        Rust (sys + safe)      Java (later)
                 \                            |                          /                   /
                  \__ binds C++ SDK types ____|                         /                   /
                                              v                        v                   v
                       ┌──────────── C ABI (libdocling_pdf; the only exported symbols) ────────────┐
                       │ handles: lib, source, parser, run, page, image, encoded_image, render_ctx │
                       │ views:   page_cells_columns(page, kind) -> {ptr,len} per column, text     │
                       │          offsets+utf8 blob, font table; image ptr/len/stride/format       │
                       │ buffer:  page_data(page) -> the SAME finalized buffer (refcount, 0 copy)  │
                       └────────────────────────────────────────────────────────────────────────────┘
                                              │
                       core (C++, internal, unstable): decode → derive cells → FINALIZE → PageState
                       PageState content = one immutable columnar buffer (page.fbs, SoA) built once
                       in the worker thread + render closure + query indices (shared_ptr)
```

1. **Single contract:** C ABI → header-only C++ SDK. Python binds the C++ SDK with nanobind. Rust and Java bind the C ABI. Every language gets the same objects (`Parser`, `Run`, `Page`, `Cells`/`CellView`, columns, `DocumentInfo`, `Image`, `EncodedImage`, `RenderContext`, `Source`), the same names and the same semantics. Language idioms (iterators, context managers, dunders, numpy/DLPack, `to_pil()`) may be added only as pure functions over that surface.
2. **Content storage is columnar, produced once, and shared.** Finalize writes page content into one immutable buffer in the worker thread, in parallel and with the GIL released. `Page` holds it; `data()` with default options returns **that same buffer** at zero cost; `data(opts)` with filtering is an explicit persistence copy. `Page::from_data()` becomes "wrap a verified buffer", so live and restored pages share one reader. Untrusted buffers go through the FlatBuffers verifier; buffers the library produced itself do not need it.
3. **`page.fbs` layout for zero-copy:**
   - scalar columns as `[double]`/`[float]`/`[int32]`/`[uint8]` vectors (bbox, quad, rendering mode, mcid, direction flags, clip boxes);
   - text as `[uint32]` offsets plus a `[ubyte]` UTF-8 blob;
   - an interned font table with a `[uint16]` index column;
   - variable-length shape points as flat coordinate arrays plus offsets;
   - explicit presence fields, as §8 already says.
4. **Python projection:**
   - per-object views over that store (B: about 175 ns/cell), giving the "behaves like the pydantic model" attribute surface;
   - columns as `nb::array_api` objects (buffer protocol + DLPack, no hard numpy dependency) or `nb::numpy`;
   - every array has an explicit owner (the page wrapper or a capsule holding a shared reference);
   - rendered `Image` through the buffer protocol with the image handle as owner. `to_pil()` uses `frombuffer` without `.copy()` where the mode allows; crop is native, as §3 of the plan already says;
   - GIL released around `next()` and native work.
5. **Wheels:** nanobind split mode, 5 wheels (optionally plus 5 `abi3t` wheels for 3.15t). Requires MSVC `/MD` on win_amd64. Fallback: linked per-version wheels.

---

## 5. What the plan must change

| # | Section | Amendment |
|---|---|---|
| A1 | §7 Python, D-K8 | State that the nanobind module binds the **C++ SDK over the C ABI** (P2) and links the shared `libdocling_pdf`. No Python-only native entry points. "Conveniences" are pure Python over the core views. Decide the editor bridge between Phases 4 and 7 (see the decisions below). |
| A2 | §2 `Page`/`PageData`, §3, §6, O2 | Make the finalized columnar buffer the canonical immutable content of a `Page`. `data()` defaults to a zero-copy share; filtered `data(opts)` is a persistence copy. O2 shrinks to "finalize in the worker (eager)" against "on first access", applied to the one buffer. |
| A3 | §8 `page.fbs` | Specify the struct-of-arrays layout (scalar column vectors, text offsets plus blob, interned font table, flat shape coordinates plus offsets) so columns are zero-copy spans in every language. Forbid per-cell tables on the hot content. |
| A4 | §7 "Owned output handles" | Extend the rule to column views and images, and define the per-language mechanism: Python views *keep the handle alive* (ndarray/capsule owner), C++ uses RAII spans tied to the handle, Rust uses lifetimes. Views are read-only (DLPack read-only flag, `WRITEABLE=False`). Name the exact allocation path per view (§12 rule). |
| A5 | §7, §2 | Python reads `PageData` through compiled C++ accessors, never the pure-Python `flatbuffers` runtime. |
| A6 | §7, §10, O3 | Correct the O3 text: split mode means one wheel per platform for 3.10+, not "for 3.11". Record its prerequisites (shared C++ runtime, MSVC `/MD`, runtime dependency `nanobind-backend>=1.0` with no upper bound) and the fallback (linked per-version wheels). Note the measured per-call parity (about 4%). |
| A7 | O4, D-N12, Phase 5 → Phase 4 | Move O4 **before Phase 4** and record that the "MinGW + static runtime" option is incompatible with split mode, and that MinGW cannot use the official backend. Recommend MSVC `/MD` on amd64. |
| A8 | §7, §13 | Add an explicit free-threading decision: linked `FREE_THREADED` for 3.13t/3.14t (per-version) or split `abi3t` for 3.15t+, or none. Add the binding audit (`Run` single consumer). |
| A9 | §7 Python | Pydantic interop contract: `__get_pydantic_core_schema__`, `__copy__`/`__deepcopy__` returning `self`, `__reduce__` via `PageData` bytes, `to_dict()`. Coordinate with investigation C. |
| A10 | §10, Phase 4 | Stubs: `nanobind_add_stub` on a native Linux job, shipped `.pyi` plus `py.typed`, CI drift check. Build: drop pybind11 and `pybind11_json`, add nanobind (≥3.0 if split mode); consider scikit-build-core for abi3 tagging. |
| A11 | §4 Loading | Bytes input accepts any buffer-protocol object and makes exactly **one** copy into the library, against two today (`docling_threaded_base.h:395-397`). Borrowed input stays deferred. |
| A12 | §12 | Add a boundary gate: per-cell attribute and column access costs measured against §3.6's baseline. Add a test that a view keeps its handle alive after the Python owner is dropped. Generate the C-error → exception mapping and the conformance surface from the header so the three languages cannot drift. |

### Decisions the user must make
1. **P2 (Python over the C ABI / C++ SDK)**, the recommendation, versus P1 (direct C++ core binding).
2. **Editor bridge:** a temporary internal nanobind binding of `docling_editor` until Phase 7, or moving the editor C ABI earlier.
3. **Canonical columnar page buffer** (A2/A3), versus native structs plus `data()` serialization as the plan has it now.
4. **Wheel mode:** split mode (5 wheels, new runtime dependency), linked abi3 3.12+ plus a 3.11 wheel (10), or the per-version status quo (30).
5. **MSVC on win_amd64** (O4), decided before Phase 4.
6. **Free-threaded wheels in v1:** none, 3.15t `abi3t` only, or per-version 3.13t/3.14t.
7. **Array framework for columns:** `array_api` (no numpy dependency, DLPack) or `numpy` (numpy becomes a hard dependency).
8. **How "pydantic-like" the views must be:** the attribute surface only, or also `model_dump`/`isinstance` compatibility. This is shared with investigation C.

### Not checked
- No full build of docling-parse; the cost figures for today's path are inferred from the code plus the pydantic micro-benchmark, not from an end-to-end profile.
- Split mode was tested only on macOS arm64 / CPython 3.13. It was not exercised on Windows, free-threaded or manylinux.
- No FlatBuffers prototype was built; the SoA zero-copy claim rests on the FlatBuffers vector-of-scalars layout guarantee and was not measured.
