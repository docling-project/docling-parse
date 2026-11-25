# Step 0 — validation of the external review

- Validates: `docs/plans/review/step0-external-review.md` ("the review"). The review was written against
  `docs/plans/review/step0-external-review-prompt.md`.
- Repo HEAD: `bb96c1d` on `main`; implementation identical to baseline `2c1d106` (v7.28.0).
- Consumers checked: docling-core `65f1b1ab`; Docling `4c0a96de` (shallow fetch into `$TMPDIR`, read only, nothing run).
- Judged against: U1–U9 and L3–L8 in `docs/plans/LEDGER.md`, and minimal scope. Under U3, keeping legacy
  "just in case" counts as a cost. File:line references are to HEAD unless noted.
- Method: every load-bearing claim in the review was re-checked against code. Nothing was built or run. The
  review's benchmark numbers were not re-measured; their *interpretation* was checked.

Classes: **LEGITIMATE** (correct and important, changes ledger/plan) · **LEGITIMATE-MINOR** (correct, cheap fold-in) ·
**OVERENGINEERED / OVER-CAUTIOUS** (arguable, but costs more than it gives here) · **WRONG** (factually incorrect) ·
**NOISE** (restates known items, confirms, or out of scope).

## 1. Verdict on the review

The review's **APPROVE WITH CHANGES is justified.** Nothing it found invalidates the direction (C ABI, SDK,
nanobind, early facade removal). Its seven P1/P2 findings are real and must be fixed in rev 3. Its §4 "missing
investigations" is weaker: about half of it duplicates plan §12 or adds gates that come before they are needed.
No factual claim in the review was found to be wrong. Some nuances are over-cautious.

Counts (40 rows): LEGITIMATE 10 · LEGITIMATE-MINOR 13 · OVERENGINEERED/OVER-CAUTIOUS 5 · WRONG 0 · NOISE 12
(this includes rows that partly overreach; see the row text).

## 2. Finding-by-finding table

### 2.1 Findings 1–9 (review §2)

| ID | Review claim | Class | Evidence (verified) | Resulting action |
|---|---|---|---|---|
| R1 | L3 puts the adapter in Docling but does not discharge U2. A raw-fill adapter still allocates Python objects per cell. Add a downstream acceptance gate; a stopgap adapter must not satisfy U2. | **LEGITIMATE** (the gate's detailed checklist overreaches) | U2 (`LEDGER.md:25`) says Docling must not re-serialize into `SegmentedPdfPage`, yet synthesis item 3 (`:64–65`) still offers a "stopgap adapter" without saying it does not satisfy U2. Docling `4c0a96de`: `Cluster.cells: list[TextCell]` (`datamodel/base_models.py:374`), constructed with parser cells (`utils/layout_postprocessor.py:257–263`), mutation (`backend/docling_parse_backend.py:170–175`, `models/base_ocr_model.py:669`), `isinstance(cell, PdfTextCell)` at backend:77, ocr:142, heading_hierarchy:290. docling-core `types/doc/page.py:786` deep-copies every cell in `get_cells_in_bbox`. | Ledger: add a **U2 consumer milestone**. U2 counts as met only when Docling consumes docling-pdf pages without whole-page pydantic reconstruction. Any adapter is recorded as *transitional, does not satisfy U2*. Under L3, Docling/docling-core own this milestone and their own test checklist. It is tracked, but it does not gate docling-pdf's internal steps. docling-pdf's obligation stays: public, documented, cheap accessors, including the per-shape query (synthesis item 2). Do not copy the review's validation/OCR/heading list into docling-pdf's plan: that is Docling's test plan. |
| R2 | L4 says "regenerate groundtruth from the threaded path". That could bless threaded-path differences. Port the writer and keep the existing oracle, with docling-core test-only for now. E overstates the writer's scope for document-level annotations/TOC truth. | **LEGITIMATE** | `tests/test_regression_parse.py:596,659–662` (facade writer, writes truth even without `--update-groundtruth` when a file is missing). `tests/test_regression_threaded_parse.py:197–210` already compares threaded output to the *same* truth through `verify_SegmentedPdfPage`. So parity is already demonstrated by the existing threaded regression, at zero cost. `tests/groundtruth_io.py:196–207` imports `SegmentedPdfPage`. `test_annotations_match_groundtruth` (`:1410–1448`) only reads `{pdf}.json`; no writer for it exists in the repo (grep). | Rewrite L4 and synthesis item 1: "port the groundtruth writer to the threaded parser; **existing truth is not regenerated**; the existing threaded regression is the parity gate; docling-core stays a test-only dependency until the comparator is ported". The later format conversion is mechanical and proven against the old comparator. Correct E §1.3: annotations/TOC truth has no in-repo writer. |
| R3 | E A1 (delete `renderer<NAIVE>`) is wrong: `app/render.cpp` instantiates it, and `render.exe` is always built, including in wheel builds. | **LEGITIMATE** (factual error in E) | `app/render.cpp:631` `pdflib::renderer<pdflib::NAIVE> rnd(cfg);`, `:400` option text. `CMakeLists.txt:184` unconditional `add_executable(render.exe …)`. `local_build.py:128–131` runs `--target=install`, which builds ALL, so wheel builds compile every CLI app. E's grep pattern `<NAIVE>` missed `pdflib::NAIVE`. | Do not keep A1 back. **Drop `render.exe` in the same commit as A1** (see §4, D-CLI). The NAIVE removal then compiles. Every REMOVE-NOW commit must show a full build plus the unit tests green; that is normal step evidence. |
| R4 | A Python owner reference keeps a wrapper alive but not across explicit `close()`. `a = page.cells.x0; page.close(); use(a)` is unspecified. Views must hold their own storage reference through the C ABI. | **LEGITIMATE** (fix can be simpler than proposed) | The plan requires both "deterministic close/RAII for `Page`, `PageData`, `Image`…" (`standalone-multilanguage-bindings.md:295`) and "Bindings enforce that no view outlives its handle" (`:409`). It does not say what `close()` does while views exist. D's test covers only `del page` (D:110). | Plan §7: **one rule**. Page/image/data handles are reference-counted in the C ABI (`dpdf_*_retain/release`). An exported view (array, span, capsule) holds one reference. `close()` drops the wrapper's own reference and makes further wrapper calls fail with a typed error. Storage dies at the last release. C++ SDK uses an owning view type; Rust uses `Clone`/`Drop`. Gate: one ASan test of explicit close followed by view use, in C and Python. Per-column "storage leases" and concurrent-close matrices are not needed. |
| R5 | B's S1–S17 cannot run under L4/L6/L7: B puts the SDK over the core (S10), Python (S11) and the C ABI last (S15). S4 deletes `has_tasks`/`get_task`, which `iterate_results` uses. Removing `plib::parser` needs `app/parse.cpp` resolved. | **LEGITIMATE** | `step0-B-directive-alignment.md:278` (S4 deletes `has_tasks`/`get_task`), `:287–293` (S10/S11/S15 order), `:296` ("S16 may run in parallel", which contradicts U7). `docling_parse/pdf_parser.py:2059–2063`: `iterate_results` loops on `has_tasks()`/`get_task()`. Docling calls `iterate_results()` (`docling_parse_backend.py:455`). `plib::parser` is used only by `app/parse.cpp:208,262`. The `parse` static library is compiled from `app/parse.cpp` (which has `main`) and linked into `pdf_parsers` (`CMakeLists.txt:221,291,300`). | Ledger: mark B §4 order **superseded**. Record the serial order from M1 (below). In the facade-removal step: keep the threaded task machinery; delete `parse.exe` (D-CLI) together with `plib::parser`; replace the `parse` library target with a library that has no `main`. |
| R6 | D's "one canonical FlatBuffer, `data()` at zero cost" is not established. Building it is still serialization; D's benchmark had no FlatBuffer and no C ABI. Use owned native storage with borrowed descriptors and explicit persistence, and measure contiguous vs strided columns. | **LEGITIMATE** | D:157–166, 168 claims zero cost, but D's own "Not checked" (D:218) says "No FlatBuffers prototype was built". Cells are `std::string` plus inline doubles (`src/parse/page_items/page_cell.h:61–90`). Plan `:363` says reuse existing containers and `:378` says one persistence adapter. Plan §13 already defers "a FlatBuffers alternative bake-off". | Decide the canonical form as in §3.3. Ledger synthesis item 4: relabel D's FlatBuffer claim as *unmeasured*. Remove the open conflict by giving it a decision ID (L9, proposed). |
| R7 | L8 needs a field-by-field migration. Today the editor's page args are 0-based while its `render_page` is 1-based; the raw decoder is 0-based; threaded results are converted with `+1`; editor destinations and widget page lists are 0-based; outline/structure are already 1-based; `page_labels` is a plain list. | **LEGITIMATE** | `src/pybind/docling_editor.h:57` ("Page arguments are zero-based"), `:1142` (render_page 1-based). `app/pybind_parse.cpp:621–622` ("0-indexed"). `docling_parse/pdf_parser.py:1483` (`+ 1`). `src/edit/object_json.h:140–147` (index from 0). `src/edit/form_ops.h:330–337`. `src/parse/qpdf/outline.h:70,84` (`ind+1`). `docling_parse/_pdf_document.py:888–892` (`list[str]`). | Rev 3 adds a **page-reference inventory table** (every input, output, destination, widget list, label lookup, insertion position, sentinel) with its current base and its target. Convert once, at the public C ABI boundary. Internal offsets stay 0-based. Replace the `page_number < 0` end sentinel (`pdf_parser.py:2062`) with a typed end state in the new API. Add one conformance test for first/last/insert-at-end. |
| R8 | C's raw-fill adapter shares one `RGBA` across cells, so mutation aliases. The current converter gives each cell its own copy. The 1.2 µs figure is a simplified benchmark, not a full-fidelity adapter. | **LEGITIMATE-MINOR** | `docling_parse/pdf_parser.py:587–597,638` (`rgba_default.model_copy()` per cell, deliberately). C:202 ("a shared `rgba` default"). Impact is low: C:108 found that Docling never reads `rgba` on cells. Under L3 the adapter is Docling's code anyway. | Relabel in the ledger: "1.2 µs/cell = simplified construction benchmark (shared rgba); a full-fidelity adapter is unmeasured". No docling-pdf work. |
| R9 | The ledger is not yet a safe handoff. L5 mixes "pending F" with resolved text. Synthesis item 4 credits B with a layering B rejects. F is missing from the investigation index. D's benchmark path is not recorded. There are no next-step commands. | **LEGITIMATE-MINOR** | `LEDGER.md:43` (L5 text), `:66` "(D, B)" while B recommends the reverse (B:303–304). The investigations list (`:80–96`) has A–E only. D:6 says "scratchpad" without a path; C:248 records one. Both sources sit under `/tmp/…/scratchpad/`, which will disappear. | Fix L5 wording, the synthesis attribution and the F index. **Copy the C and D benchmark sources into `docs/plans/review/bench/`**, which is cheap and survives `/tmp` cleanup. Each step entry records inputs, commands, acceptance gate and reviewer result. A separate "measured / estimated" column is optional, since the Status column suffices. |

### 2.2 Independent factual checks (review §2 tables)

| ID | Review claim | Class | Evidence | Action |
|---|---|---|---|---|
| FC1 | C18 stale: Docling no longer uses `PdfDocument`/`DoclingPdfParser`. | NOISE (confirms A/E) | Docling `4c0a96de` grep: only `pdfium.PdfDocument` hits; `datamodel/pipeline_options.py:1373` states the single-threaded parser is unsupported. | None. |
| FC2 | Docling uses `_require_page_decoder().get_page_shapes()` and needs individual path bounds; connected-component bounds do not replace it. | NOISE (confirms synthesis item 2) | `docling_parse_backend.py:312–324` builds a box per shape and filters by thickness. | Rev 3's public per-shape query must return per-path bounds (already implied). |
| FC3 | Duck typing alone is insufficient. | NOISE | See R1. | None. |
| FC4 | Boundary hotspots (per-cell getters, per-point shapes, RGBA copy plus PIL `.copy()`). | NOISE (confirms D) | — | None. |
| FC5 | Rest of E's REMOVE-NOW holds. A4 needs `<cxxopts.hpp>` in the four CLI users. A13 is an exclusion fix. A6 is a policy choice. No deletion/build rehearsal was done. | LEGITIMATE-MINOR | E §8 already notes the A4 include order. If D-CLI drops the four apps, A4 reduces to the one remaining app (`run_scaling.cpp`). A6 is legitimate under U3 (fork policy). | REMOVE-NOW commit evidence = full build plus unit tests. Fold A4 into D-CLI. |
| FC6 | F1–F7 are differences between Python facades, and most are already native options. They are not new engine algorithms. | LEGITIMATE-MINOR | F §2.1: `append_pages(outline_item)`, `overlay_page(crop, expand)`, `remove_page(detach_references)`, `add_annotation(report_annotation)`, `validate_strict` are native parameters. `pdf_writer.h` sets the label-splicing flag. | L5: the seven behaviours become **parameters of the native editor contract**. No new engine work. This strengthens "shims are thin". |
| FC7 | Locale gap confirmed: `std::stod` in Type-4 functions and AFM bbox, QPDF `getArrayAsRectangle`. QPDF routes reals through `atof`, so wrapping our own calls cannot fix QPDF-internal helpers. | LEGITIMATE-MINOR | `src/parse/pdf_resources/pdf_function.h:734`, `page_font/base_font.h:422–425`, `src/edit/page_ops.h:206,348,475`. | Widen D-N11 (already the host default). **Validator addition:** evaluate a per-thread C locale (`uselocale`/`newlocale` on POSIX, `_configthreadlocale` plus `setlocale` on Windows) set in worker threads and at C ABI entry. It covers QPDF-internal `atof` without auditing QPDF and may make most of step 1 of D-N11 unnecessary. Keep the non-Python comma-locale test as the gate. |

### 2.3 nanobind and benchmark re-runs

| ID | Review claim | Class | Evidence / reasoning | Action |
|---|---|---|---|---|
| NB1 | "Split mode requires MSVC" holds only for the official backend; custom backends would allow MinGW. | OVER-CAUTIOUS | Nobody wants a custom nanobind backend. Plan O4 already recommends MSVC, and the core already builds with MSVC on arm64 (plan §13 O4). | Decide O4 = MSVC `/MD` on win_amd64 (host default). Ignore the custom-backend path. |
| NB2 | abi3 needs 3.12+ (linked); split mode floor 3.10. | NOISE (consistent with D A6) | — | None. |
| NB3 | Split free-threading is 3.15t+. | NOISE | — | None. |
| NB4 | A C-only core DLL with a static runtime is a different boundary that D has not ruled out. | OVER-CAUTIOUS | It keeps alive a MinGW/static-runtime option that U7/U9 and O4 give no reason to pursue. The review itself calls MSVC "simplest". | None. |
| BM1 | C's ~5 ms/page and ~1.2 µs/cell reproduce. "~80% pydantic" is not measured; it is pydantic plus Python glue (getters ≈17%). | LEGITIMATE-MINOR | Review re-run table; C's own split. | Relabel C's share as "≈83% pydantic + Python glue". |
| BM2 | C's origin-conversion micro-benchmark measures an already-converted rect; use the 1.01 ms/page once-per-cell loop. | LEGITIMATE-MINOR | Review §2 reasoning; consistent with Docling converting each cell once (`docling_parse_backend.py:165–170`). | Note in C's summary line in the ledger. |
| BM3 | D's synthetic benchmark reproduces (view 182 ns, columns 14 ns/cell). | NOISE | — | None. |

### 2.4 Answers (review §3)

| ID | Review claim | Class | Reasoning | Action |
|---|---|---|---|---|
| A-Q5 | Q5 cannot be approved under literal U8; only the user can amend U8. If amended, confine the exception to a separately imported `docling_pdf.compat.pypdf` frozen subset whose wrappers translate to the 1-based editor. | **LEGITIMATE** | U8 says "all user-accessible API surfaces". A 1-based `PdfReader` would no longer be a pypdf drop-in. Keeping it would then add a second editing API, which is worse for U1 than an explicit exception. | User decision D-Q5 (§4). If yes: the shims move under a pypdf-named submodule during the rename (zero extra cost, since everything moves anyway), and U8 gains one explicit carve-out. `PdfEditor` stays 1-based (F: it is already a 1-based keyword wrapper). |
| A-Q6 | Yes: `PdfEditor` is rev 2's `Document` in every SDK. Python-held semantics (passwords, output, TOC layout, XMP) must become native or be documented binding conveniences. | LEGITIMATE-MINOR | Agreement with the host proposal. The semantics point is already in F §2.2/§5 and plan C16, but TOC layout (`_pdf_document.py:1388–1474`) and XMP decoding (`:178–203`) are missing from C16. Under U1 a Rust user needs `add_table_of_contents` too, so these must go native, not stay "documented conveniences". | Add TOC layout and XMP decoding to C16 as native work in the editor slice. |
| A-CF | Canonical page content: `Page` owns immutable native storage; the C ABI exposes descriptors (ptr/len/stride) over it; `PageData` is explicit persistence; FlatBuffer-as-storage only if a prototype proves it. Keep L6/L7. `space_width` must survive. | **LEGITIMATE** | Same as R6. `space_width` is used by the layout-text algorithm (`src/pybind/docling_editor.h:1101–1117`, per the review; not re-read here). | Proposed L9 (§3.3). |

### 2.5 Missing investigations (review §4)

| ID | Review claim | Class | Reasoning | Action |
|---|---|---|---|---|
| M1 | Replace B's order with six serial units: (1) rev 3 + contract spec; (2) facade removal with frozen oracle; (3) rename + Python-free build + locale + worker containment; (4) unfrozen C ABI vertical slice with SDK, nanobind and a Rust smoke client; (5) capabilities by slice through all layers; (6) Docling gate, comparator port, legacy removal, release. | **LEGITIMATE** (one trim) | It follows from L4/L6/L7/U7 and fixes R5. Trim: in unit 4, the proof that the header is a real C ABI is a **plain-C consumer test** (cheap, CI-native). A Rust smoke client brings a Rust toolchain into CI before any Rust work. It belongs at the start of the Rust binding (U9 "soon" is satisfied by the C ABI being shaped right, not by a Rust job in slice 1). | Record this order in the ledger as the proposed rev 3 sequence, with the C-test trim. Rust smoke client: when Rust binding work starts. |
| M2a | Rename checklist: both setuptools declarations, `MANIFEST.in`, module init names, resource lookup, CI guards naming upstream, `pdf_parsers*.so` checks, publishing URL. | LEGITIMATE-MINOR | Verified: `setup.py:15–25` and `pyproject.toml:100–111` declare packages twice. `.github/workflows/ci.yml:25–37` guards on `docling-project/docling-parse`. `checks.yml:69` and `regression.yml:63` list `docling_parse/pdf_parsers*.so`. `wheels.yml:384` publishes to `pypi.org/p/docling-parse`. | Add the checklist to the rename step. Validator addition: drop one of the two duplicate setuptools declarations (legacy, U3). |
| M2b | Artifact matrix: sdist→wheel clean builds, binary repair, exported-symbol checks per platform, installed C/C++ consumer via exported CMake targets, Rust consumer of system and source builds, wheel vs standalone vs vendored identity. | OVERENGINEERED (now) | Most of it belongs to the packaging/release step, and plan §12 "Native safety" already has symbol-export and Windows DLL checks. Demanding it at rename time blocks a mechanical step on future artifacts. | Defer to the release step (M1 unit 6). The rename step's gate is: wheel builds, imports from a clean env, assets found, CI green. |
| M2c | O4 covers frontend/backend/core DLL; keep linked wheels as fallback. | NOISE | D §4.5 already states the fallback. | None. |
| M3a | Shared semantic fixture for C/C++/Python/Rust (first/last pages, empty vs absent, malformed/password PDFs, typed errors, stale handles, edit atomicity) with tolerances. | NOISE | Plan §12 "API conformance" already lists these (`:599–609`). | None beyond naming the fixture location in rev 3. |
| M3b | ABI evolution: struct size/version rules, calling convention, export macros, callback lifetime/reentrancy, status-message ownership. | OVERENGINEERED | L6 already chooses opaque handles plus accessor functions, and plan §7 already has `abi_version()`, hidden visibility, catch-all containment (`:403–405`). With opaque handles, versioned public structs barely exist. Callbacks are not in the v1 ABI. | One rule in rev 3: "no public structs except fixed-width descriptors; extend by adding functions". Nothing more. |
| M3c | Test the installed header with a C compiler; Python going through the SDK cannot prove the header is valid C. | LEGITIMATE-MINOR | Correct and cheap. It is the only guard that L6's boundary stays C. | Add to the first C ABI slice gate (also used in M1). |
| M3d | Closure tests after QPDF destruction and edits, Type3/soft masks/patterns, cancel/destroy, worker-fatal, sanitizers tied to steps. | NOISE | Plan §6 closure audit (`:365–376`) and §12 "Native safety" already contain all of these. | None. |
| M3e | Persistence trust-boundary tests: truncated/misaligned buffers, inconsistent column lengths, UTF-8 offsets, writable external buffers. | OVERENGINEERED (premature) | It only matters if v1 has `PageData` restore from untrusted bytes (see D-PD). Plan §12 already requires verification before untrusted buffers reach accessors. | Decide D-PD first. If persistence stays, add a fuzz target in the persistence step instead of a hand-written list. |
| M3f | L5 coverage at the shared editor layer first, then pypdf adapter parity; include TOC layout and XMP. | LEGITIMATE-MINOR | Same root as A-Q6. | Fold into the editor slice gate. |
| M4a | Refresh C5 stage shares at 7.28.0; agree numeric throughput/RSS tolerances before architectural comparisons. | LEGITIMATE-MINOR | Plan §12 bar ("native-like", "measurably lower" RSS, `:613–615`) has no number. | Rev 3 sets numeric thresholds (e.g. Python-path efficiency ≥ X% of native at 12 threads, peak RSS ≤ Y% of replay) from a fresh 7.28.0 baseline. |
| M4b | Record native hashes, compiler flags, dataset revision, page selections, queue bound, cold/warm, live vs RSS memory. | NOISE (largely exists) | `scripts/benchmarking/refresh_performance_benchmarks.sh:386` records `native_sha256`; `:415–416` copies `flags.make`. `recover_performance_benchmarks.py:63` checks the hash. | None, except "live retained storage" if RSS is a gate. |
| M4c | Choose free-threading explicitly. Immutable content does not prove handle/cache safety. Exercise final release on other threads, shutdown, etc. before opting in. | LEGITIMATE-MINOR (decision); test matrix OVERENGINEERED until opt-in | D A8 already asks for the decision. The GIL is released around native work, so parallelism does not need free-threaded wheels. | User decision D-FT; host default "no free-threaded wheels in v1". The test matrix is only needed if the user opts in. |
| NC | "Not checked" list (no rebuild, deletion rehearsal, sanitizers, prototype). | NOISE | Honest scoping. | None. |

## 3. Validator answers on the open items

### 3.1 Q5 (pypdf shims as the 0-based exception)
Recommend **yes, by explicit U8 amendment**. A 1-based `PdfReader` would stop being a pypdf drop-in, which is the
shims' only purpose (F §1). It would then be a second editing API, which U1 forbids more strongly than one
labelled exception. The exception covers exactly `PdfReader`/`PdfWriter` (pypdf 6.21.1 subset), lives under a
pypdf-named submodule after the rename, and translates to the 1-based `PdfEditor`. It exists only in Python.
No other language gets a pypdf shim.

### 3.2 Q6 (`PdfEditor` as the uniform editor name)
Recommend **yes**. One class, one contract, in C++, Python and Rust. Rev 2's `Document` name disappears; no alias.
Condition: the Python-only editor semantics (password encoding/SASLprep per O6, TOC layout, XMP decoding,
value→PDF-syntax conversion) become native or are explicitly listed as Python-only conveniences. TOC layout and
XMP need to go native for U1.

### 3.3 Page-content canonical form (proposed L9)
Pick the review's answer, which is also the smallest one. `Page` owns **immutable native storage** built from
the existing containers (plan `:363`). The C ABI exposes it as fixed-width descriptors (ptr, len, stride) plus a
text offsets+UTF-8 blob, where the vertical slice shows strided `std::string` cells are not enough. The C++ SDK
and nanobind read those same allocations; this satisfies U2 without serialization. `PageData` (FlatBuffer)
is **explicit persistence only**: built when `data()` is called, never on normal page access. A canonical
FlatBuffer stays admissible only if a prototype shows construction cost, peak memory and field completeness
(including `space_width`) at least as good. Plan §13 already defers that bake-off. Reasons: it avoids
building a second representation per page on the hot path (rev 2 D-K2/D-K3, B), and it needs no new
dependency on the hot path. FlatBuffers would buy only cross-language persistence, which no consumer needs
yet (see D-PD).

### 3.4 `render.exe` and the other CLI apps — recommendation: **drop**, keep only `run_scaling.exe`

- **What it is:** `app/render.cpp` (715 lines) is a developer visual-debug CLI. It renders one PDF or a
  directory with BLEND2D or NAIVE, can overlay glyph/char/word/line quads, and prints cells to stdout
  (`:395–420`). It also exports bitmaps and per-page PDFs through `bitmap_exporter.h`.
- **Who uses it:** nobody outside its own CMake lines. `git grep render.exe` hits only `CMakeLists.txt:184–212`.
  No test, CI workflow, benchmark script, doc or README mentions it. It is not installed: the only `install()`
  is `pdf_parsers` (`CMakeLists.txt:321`). It is still compiled in every wheel build, because `local_build.py`
  uses `--target=install`.
- **Coverage elsewhere:** rendering is covered by `run_scaling.exe --mode render` (benchmarks) and by the Python
  render path (`render_config`, `get_image`) plus `visualize.py` (char/word/line bbox overlays). The only loss
  is char/word/glyph-quad overlays from C++. The new SDK can provide those in about 50 lines if ever needed.
- **Same verdict for** `parse.exe` (only the README `:344` mentions it; drags in `plib::parser` and the
  `parse`-library-with-`main` problem), `analyse.exe` and `parse_fonts.exe` (no references at all).
- **Keep `run_scaling.exe`:** it is the published native benchmark driver (`docs/performance_benchmarks/**`,
  `scripts/benchmarking/refresh_performance_benchmarks.sh:289,386,424`, `recover_performance_benchmarks.py:63,272`,
  `tests/test_unit_performance_report.py`, `test_unit_performance_runtime.py`).
- **Effect:** E's A1 (NAIVE renderer) compiles once removed. `bitmap_exporter.h` goes too (its only includers
  are render/analyse). `plib::parser` and the `--populate-json` debug path (B15) lose their last callers. A4
  (cxxopts) shrinks to one app. Wheel builds get faster. Plan §9 already calls `app/*.cpp` "independent and not
  part of this project". A C++ SDK example program can be written fresh in the SDK slice.

## 4. Ledger / plan changes to apply

1. **L4 / synthesis item 1:** port the groundtruth writer to the threaded parser; do not regenerate truth; the
   existing threaded regression is the parity gate; docling-core stays test-only until the comparator port (R2).
2. **Synthesis item 3 / new U2 milestone:** any Docling-side adapter is transitional and does not satisfy U2. U2 is
   met when Docling consumes docling-pdf pages without whole-page pydantic reconstruction. Docling owns this
   milestone; it is tracked, not a docling-pdf step gate (R1).
3. **E A1 correction** plus D-CLI: delete `render.exe`, `parse.exe`, `analyse.exe`, `parse_fonts.exe`, `plib::parser`,
   `bitmap_exporter.h` and the NAIVE renderer together; replace the `parse` library target; keep `run_scaling.exe`
   (R3, R5, §3.4; pending the user's confirmation of D1).
4. **Plan §7 ownership rule:** refcounted handles; views hold a reference; `close()` drops only the wrapper's
   reference; one ASan explicit-close test (R4).
5. **Mark B §4 S1–S17 superseded;** record the M1 serial order (C-consumer test in the first ABI slice; Rust smoke
   test when Rust work starts). Keep the threaded task machinery in facade removal (R5, M1).
6. **L9 (proposed): canonical content = native owned storage + C descriptors; `PageData` explicit persistence;**
   relabel D's zero-cost FlatBuffer claim as unmeasured (R6, A-CF).
7. **Rev 3 page-reference inventory** with current/target base per surface; convert at the C ABI boundary; typed
   end state instead of `page_number < 0` (R7).
8. **L5:** F1–F7 become native editor parameters; add TOC layout and XMP decoding to C16 as native work (FC6, A-Q6).
9. **D-N11:** widen to `std::stod` sites and QPDF helpers; evaluate a per-thread C locale at worker/ABI entry (FC7).
10. **Ledger hygiene:** fix L5 wording and the synthesis-4 attribution to B; index F, this review and this
    validation; copy the C/D benchmark sources into `docs/plans/review/bench/`; relabel C's 1.2 µs (shared rgba)
    and "80% pydantic" (pydantic + glue) (R8, R9, BM1, BM2).
11. **Rename step checklist** (M2a) plus removal of the duplicate setuptools declaration. Artifact/consumer matrix
    deferred to the release step (M2b).
12. **C-compiler header test** in the first C ABI slice gate (M3c). One-line ABI evolution rule (M3b).
13. **Numeric performance thresholds** from a fresh 7.28.0 baseline (M4a).
14. **REMOVE-NOW commits** carry full-build plus unit-test evidence (FC5).

## 5. Decisions the user must make

| ID | Question | Recommendation |
|---|---|---|
| D-Q5 | Amend U8 so the pypdf compat module (`PdfReader`/`PdfWriter`, Python only) is the single 0-based exception? | Yes, under a pypdf-named submodule. |
| D-Q6 | `PdfEditor` as the editor class name in every language (no `Document`)? | Yes. |
| D-L9 | Canonical page content: native owned storage + explicit `PageData` persistence (L9), or D's canonical FlatBuffer? | L9. |
| D-CLI | (E's D1) Drop `parse.exe`, `render.exe`, `analyse.exe`, `parse_fonts.exe` (+ `plib::parser`, `bitmap_exporter.h`, NAIVE renderer); keep only `run_scaling.exe`? | Yes, drop. |
| D-U2 | Is a recorded transitional adapter on the Docling side acceptable before native consumption lands, or must the first Docling release on docling-pdf consume natively? | Allow it as transitional, explicitly not meeting U2. |
| D-PD | (Validator question) Does v1 need `PageData`/`page.fbs` persistence at all, or can it be deferred until a consumer asks? Regression truth can use a docling-pdf-owned JSON written from the public API. | Defer unless a known consumer needs store/restore. This also removes M3e and most of the FlatBuffer question. |
| D-FT | Free-threaded wheels in v1? | No. |
| D-O4 | Windows amd64 toolchain = MSVC `/MD` (host default)? | Yes, before the nanobind slice. |

Not checked by this validation: no build, deletion rehearsal or benchmark re-run. `docling_editor.h:1101–1117`
(`space_width`) and the nanobind documentation were taken from the review without re-reading. The `uselocale`
suggestion (FC7) is a direction to evaluate, not a verified fix on all three platforms.
