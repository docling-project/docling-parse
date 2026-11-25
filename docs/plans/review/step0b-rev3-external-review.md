# Step 0b — external review of rev 3

## 1. Verdict: APPROVE WITH CHANGES

Rev 3 resolves the main architectural disputes and is substantially closer to an implementable plan.
Keep the chosen C ABI → header-only SDK → nanobind layering, native owned page storage, explicit
retention for exported views, and the user-approved pypdf exception. No further architecture exercise
is needed before starting the cleanup.

**Do not execute step 1a as written:** it deletes a live helper on the threaded decoding path and,
following a ledger update during this review, contradicts L11. Fix findings 1–2 before that step.
Correct the later sequencing and contract gaps below before their respective implementation steps.
These are edits to the plan and its execution notes, not requests to implement deferred features.

Reviewed plan: `docs/plans/standalone-multilanguage-bindings.md`, 497 lines, SHA-256
`762991e66cbb9da378f828d0b85cc120a46913e08c6f65b339e99768658786dc`, committed at `89e2ae4`.
The review started at `89e2ae4ac2f0e8a9df9967d72f6e51ed41075344`. During review, only the ledger changed,
through `889c09a` and `c958daa0f64eabab44a88600fa2eb9b690556780`: L11 keeps system-library builds and
Q13 selects RHEL 10 only. Those newer user decisions take precedence over the unchanged draft.
Implementation files still match fork baseline `2c1d106`.

Docling was read from local Git objects at `4c0a96de53af1032a2f2ac0375fdd7f844672349`; no Docling code
was run. Code references below are to the unchanged implementation. Plan references are to rev 3.

## 2. Findings, most severe first

### 1. [P1] §12.1 / step 1a deletes a live threaded-decoder helper

**What is wrong:** plan line 306 includes `get_thread_safe_page_buffer` in the deletion set. E's
claim that it has no callers is false. Removing its declaration/body leaves the surviving threaded
page factory calling it, so the retained parser, renderer and benchmark cannot build.

**Evidence:** `src/parse/pdf_decoders/document.h:544–562` implements
`make_thread_safe_page_decoder` by calling `get_thread_safe_page_buffer` at line 551. The helper is
declared at `:100–102` and defined at `:418`. The threaded parser calls the factory at
`src/pybind/docling_threaded_parser.h:62`; the renderer at `docling_threaded_renderer.h:120`; the
retained `app/run_scaling.cpp:940` also calls it. E §4.2 looked for callers outside `document.h` and
missed this internal call (`step0-E-legacy-inventory.md:155–165`). This helper is part of the retained
page-isolation path, not the random-access cache being removed in 1b.

**Fix:** remove this helper from the deletion list and correct the inherited inventory claim. Keep it
with `make_thread_safe_page_decoder`. No replacement or refactoring is necessary for step 1a. The
existing all-remaining-targets build is an appropriate gate after that correction.

### 2. [P1] §12.1 contradicts the newer system-library decision; shim removal also has live callers

**What is wrong:** line 306 deletes `USE_SYSTEM_DEPS`, `qpdf_compat.h` and `build_rhel.sh`. L11 now
explicitly requires keeping system-library builds for RHEL AI; the subsequent Q13 answer limits that
support to RHEL 10. Deleting the option is therefore no longer an admissible drafter choice.

**Evidence:** the current ledger decision L11 and its Q13 answer supersede this draft. The option is
live in `CMakeLists.txt:118–129`, `local_build.py:94–103`, and the system branches of ten dependency
CMake files. Separately, the compatibility header has five retained includers, including
`src/parse/qpdf/stream_decoder.h:15`, `annots.h:14`, `stream_filters.h:42`,
`pdf_resources/page_font.h:10` and `page_xobject_image.h:14`. Its `to_shared_ptr` helper is used for
content streams (`stream_decoder.h:262`), fonts (`page_font.h:1842`), shading streams
(`pdf_decoders/stream.h:1264`) and image buffers. Deleting the header alone breaks these paths even
with bundled QPDF. For modern QPDF, its overload is a passthrough (`qpdf_compat.h:17–19`).

**Fix:** keep the system-dependency branches and loader option. Update the plan and Appendix A to
L11/RHEL 10. The QPDF-10 shim may go as Q13 permits, but remove its includes and replace live
`to_shared_ptr(expr)` calls with the modern shared-pointer expressions in the same change. Retain or
update the RHEL build script until its replacement is specified; the existing Podman-only CI job can
still be removed because it provides no build coverage. Derive the RHEL 10 version floors and a real
system-library job in the relevant build step. This does not require the deferred release artifact
matrix at step 1a.

### 3. [P1] §§11–12 / steps 1b, 5a and 5b have an impossible dependency-removal order

**What is wrong:** line 312 calls docling-core test-only after 1b; line 295 and step 5a require no
`docling_core` import anywhere by 5a. But §12.3 and step 5b explicitly retain the runtime pydantic
conversion path until the next step. Moving a dependency declaration into a test group does not
remove runtime imports.

**Evidence:** `docling_parse/pdf_parser.py:22–42` imports core types and pydantic at module load.
`PageParseResult.get_page()` constructs `SegmentedPdfPage` through the shared converter
(`:1527–1530,1585–1591`). Removing only `DoclingPdfParser`/`PdfDocument` in 1b leaves this threaded
path in use. Tests have separate imports too, including `tests/groundtruth_io.py:205–207` and
`tests/test_regression_threaded_render.py:12–13`. The plan itself schedules converter deletion and
runtime dependency removal in 5b (`:325–326,415`), after the no-import gate in 5a (`:413`).

**Fix:** keep these dependencies declared wherever the retained legacy runtime needs them. Make 5a
the mechanical oracle/comparator port and removal of *test* imports; put the repository-wide
no-import gate and runtime/build dependency removal in 5b. Alternatively combine 5a/5b into one
reviewed removal series once their replacements exist. Preserve the original oracle and its
equivalence proof. State the dependency-free result in §1 as the end state, with this transition
explicit.

### 4. [P1] §14 does not specify a green transition from the legacy result path to the slices

**What is wrong:** the new modules can be built alongside the old ones, but the plan does not say
which callers move with them. Step 3a finalizes worker results without a decoder; step 4a removes
the old iteration machinery; full page fields/queries arrive in 4b, render in 4c and document info in
4d. Existing regression and unit tests currently need all of those through the legacy results.
Likewise, 4e rebases the public Python editor and requires its existing tests green before 4f supplies
several of the semantics those tests exercise. An intermediate implementation would otherwise need
throwaway bindings or lose coverage.

**Evidence:** the current worker publishes a `page_decoder` (`docling_threaded_parser.h:62–92`).
`PageParseResult.__init__` immediately consumes that decoder (`pdf_parser.py:1486–1492`), and its
materializer still requires it (`:1587–1590`). Cancellation tests import the old parser and exercise
both parse and render paths (`tests/test_unit_threaded_cancellation.py:10–15,34–41,87`). On the editor
side `_PdfDocument._open` uses Python password preparation (`_pdf_document.py:714–724`), annotation
insertion sends Python-built PDF syntax (`:1694–1714`), and path writes call the Python safe-output
helper (`:1884–1893`). Rev 3 moves these semantics native only in 4f (`:196–205,411`) while rebasing
the editor in 4e (`:409`).

**Fix:** add a short migration rule: 3a–3c introduce the finalized slice on the new path while the
legacy module keeps its existing result contract. Port callers/tests when the corresponding new
capability lands, and delete each old entry point only after its last local caller moves. Step 4a
adds the new `Parser`/Rust path; defer old threaded machinery deletion until the dependent page,
render and document-info tests have migrated. Rebase the complete Python editor after 4f, or move
each required semantic into its 4e capability before switching that operation. Keep all new public
bindings on the SDK/C ABI as L6/L7 require. A small migration checklist suffices; no compatibility
framework is needed.

### 5. [P2] §§4 and 9.4 promise ordinary spans/slices for storage that may be strided

**What is wrong:** line 116 permits strided numeric columns over existing structs but says C++ and
Rust see spans/slices; line 264 again promises Rust slices. Ordinary `std::span<T>` and Rust `&[T]`
cannot describe a non-unit element stride. Treating a column's pointer/count as a contiguous slice
would read other fields instead of successive cells, and can violate native memory rules.

**Evidence:** the current cell struct places `x0,y0,x1,y1` and quad coordinates before strings and
other fields (`src/parse/page_items/page_cell.h:61–91`). Successive `x0` values are separated by the
whole cell size. Rust's slice constructor requires consecutive initialized elements, as specified in
the [standard library safety contract](https://doc.rust-lang.org/std/slice/fn.from_raw_parts.html#safety).
The descriptor already carries a stride, so the issue is its safe SDK projection, not the C ABI idea.

**Fix:** promise an owning indexed/iterable column view for the strided case in both SDKs. Offer a
contiguous span/slice only when the descriptor is contiguous. Read stride without per-element ABI
calls; retain the page once per view. Exercise a multi-row, non-unit-stride column in the existing
conformance fixture. Also settle the text descriptor in 3b: offsets plus one UTF-8 blob require an
arena, whereas today's strings are separate allocations. A bulk table of borrowed string spans can
preserve those allocations if the arena is deferred. Neither case requires a second full cell model.

### 6. [P2] §9.3's `copy`/`deepcopy = self` conflicts with closable owning wrappers

**What is wrong:** line 260 says Python copies return `self` because objects are immutable. The
same paragraph covers the SDK classes, including mutable `Parser` and `PdfEditor`; even an immutable
page's wrapper has mutable closed state. C++ `Page` copies retain independently (`:93`), and Rust
`Clone` does the same (`:264`).

**Concrete consequence:** `other = copy.copy(page); page.close(); other.number()` would fail in
Python because `other is page`, while a retained SDK copy remains usable. The payload's immutability
does not justify aliasing the wrapper's close state.

**Fix:** for immutable owning values, a shallow copy creates another wrapper retaining the same
native handle, with its own close state. An immutable value's deep copy can do the same. Do not give
mutable parsers/editors an implicit deep-copy contract; reject unsupported copies. This is a short
binding rule, not an object-cloning feature.

### 7. [P2] §16 O6 still offers a final password contract that contradicts U1

**What is wrong:** O6 (`:443`) offers bytes-only passwords *outside Python* as an alternative to
native SASLprep, but §3 (`:62`) forbids a binding-specific capability and §7.2 (`:196–200`) commits
password candidates and preparation to shared native behavior.

**Evidence:** current input preparation tries SASLprep UTF-8 plus legacy/raw candidates for
non-ASCII strings (`docling_parse/_pdf_password.py:43–76`). A Unicode password needing preparation
would work through the Python helper but require the caller to reproduce that algorithm in C++ or
Rust under the proposed fallback. This is a semantic API difference, not an iterator or exception idiom.

**Fix:** make O6 a choice of shared implementation, with the same string/byte behavior in all SDKs.
Prefer one native preparation implementation preserving current candidates. A bytes-only contract
would need to apply uniformly and explicitly replace §7.2; do not leave a Python-only preparation
path as the released answer. This decision is needed before editor semantics, not before cleanup.

### 8. [P2] §§7 and 12.4 omit existing editor inspection capabilities

**What is wrong:** the retained-capability table and C ABI family list do not map raw object
inspection or modified-state queries. `DocumentInfo`'s union is not a replacement for inspecting an
arbitrary PDF object. Step 4e nevertheless promises existing editor tests remain green.

**Evidence:** `tests/test_unit_pdf_editor.py:2346–2369` checks `trailer`, `root_object`,
`get_object(object_id=3)`, bad IDs and `is_modified`. Outline tests also use `get_object`
(`:1627,1636`). The engine already supplies bounded inspection through `object_json`
(`src/pybind/edit_bindings.h:952–963`) and modified state through `is_editing` (`:946–950`). F §3.2
explicitly identified these editor-only reads; no accepted decision removes them.

**Fix:** map these existing capabilities to the common editor contract and the 4e test port. Reuse
the bounded object inspection already implemented; choose a shared output shape when that slice is
specified. If any capability is intentionally excluded, record that scope change and its test
replacement explicitly. No new general-purpose PDF object framework is required.

### 9. [P2] §§14 / Appendix A give cleanup grep gates that cannot preserve the review history

**What is wrong:** 1a requires `git grep` to find none of the removed symbols (`:381`); 2a says
`docling_parse` survives only in changelog/attribution (`:385`). The retained plan snapshots and
evidence reports deliberately contain these symbols and imports. Applying those exits literally
would require rewriting the historical evidence that the plan says to retain.

**Evidence:** rev 2 is explicitly retained (`:6`), and Appendix A itself names deleted symbols and
old file paths (`:481–495`). `docs/plans/review/step0-A` through F and both earlier review reports
contain many source excerpts. Those are not live callers.

**Fix:** scope the grep gates to live source, build/packaging configuration, tests and executable
scripts, allowing documented fixture/history exceptions. Update current user documentation and
links with each removal, including README links to visualization assets in 1b, rather than waiting
for 2a. Leave reviewed snapshots intact.

### Decision fidelity and traceability audit

| Inputs | Assessment |
|---|---|
| U1, L5, L7, L10 editor naming and pypdf exception | Applied in §§3, 7 and 10. Findings 6–8 identify remaining contract drift; the exception itself is now authorized. |
| U2, L3, R1, R6/L9 | Native storage and the Docling-owned, non-U2 transitional adapter are correctly separated. The downstream U2 milestone is tracked without blocking internal steps. Dependency-removal timing needs finding 3. |
| U3, L4, R2/R3/R5 | Early removal, unchanged oracle, CLI/NAIVE removal together and temporary threaded task retention are applied. Finding 1 corrects a further false fact inherited from E; finding 4 repairs the later transition. |
| U4/U5 | Nanobind and rename are explicit. Keeping pybind11 during the staged transition is consistent with accepted M1; it is not a new violation of U4. |
| U6/U7 and M1 | Serial main-based steps and independent review gates are explicit. Their dependency order is largely right; findings 3–4 prevent claiming green intermediate states prematurely. |
| U8, R7 | The page-reference inventory is substantially correct. Current page selections, decoder/editor/result bases, widget lists, labels and parser destinations were spot-checked against code. `unload_pages` is specifically a **1-based half-open** range (`pdf_parser.py:1104–1114`), not an unspecified-base range. Row indices within cell tables may remain zero-based; they are not page references. |
| U9, L6 | C ABI before SDK/Python and Rust beginning at 4a satisfy the accepted order. The C header test remains in 3b, as M1's trim requires. |
| R4 | Independent view retention and the explicit-close ASan gate are present. No per-column lease machinery or concurrent-close matrix has been reintroduced. |
| L10 deferrals / rejected items | Persistence, free-threaded wheels and their deferred tests stay out of v1. No custom Windows backend, early artifact matrix or public-struct versioning framework was reintroduced. The simple ABI version/export rule remains. |
| Accepted minor R8/R9 and benchmark notes | Rev 3 correctly labels the shared-rgba benchmark and pydantic-plus-glue share. The ledger still has old L5/Q5 wording, old synthesis claims and a rev-2 master-plan description. F is still absent from its investigation index, and the accepted benchmark-source copy to `docs/plans/review/bench/` does not exist. Finish that accepted handoff work; do not silently drop it from Appendix A's coverage. |
| New L11 / Q13 | Not applied in the unchanged draft. Finding 2 is required before step 1a. |

Appendix A is useful and generally accurate, but not yet a complete record of material drafter choices:
T18 omits the decisions to delete `visualize.py`/its images, `USE_SYSTEM_DEPS`, `export_dclx.py` and
`.plans/planned/`. Add their rationale/status, marking system-dependency deletion superseded by L11.
T15/T20 must use the corrected dependency-removal milestones; T29 should distinguish proposed numbers
from numbers established by a fresh baseline. Accepted R9 handoff work also needs an explicit entry.

Other bounded factual checks:

- §10's cited selection and label lines exist and support their claims. The native editor's page
  arguments are zero-based (`docling_editor.h:57`) while its old render entry is one-based
  (`:1142–1167`). These are existing facts, not the target convention.
- Docling's per-path shape access remains exactly the cited private call at backend line 312 in
  `4c0a96de`. `Page::shapes()` addresses the real missing public capability.
- The locale inventory is accurate: 12 direct core numeric calls and five editor calls, counting
  both coordinates on `page_ops.h:374`; the Type-4/AFM `std::stod` sites remain. The thread-locale
  suggestion is still a direction to validate, not an already proven fix. Its guard must restore the
  caller's thread locale on exit. A direct C++ test can run in 2d before the C ABI exists in 3b.
- §6/T31 overstates “today copied twice.” `BytesIO.read()` can reuse its backing bytes; a fresh stdlib
  check here returned the identical bytes object on a full read. `make_shared<string>` at
  `docling_threaded_base.h:397` can move the cast result, rather than copy it again. Keep the one-copy
  target, but describe the existing path as stream-dependent instead of a proven universal count.
- The arm64 generator really is VS 18 2026 (`wheels.yml:322`). `/MD` is the intended Release CRT;
  `CMakeLists.txt:84–88` selects Release rather than explicitly setting the runtime property. Verify
  the selected build flags when 2e lands; this wording does not require another design decision.

## 3. Judgments on the drafter's choices

### Names beyond the three agreed identifiers — APPROVE

`docling_pdf_core`, shared `docling_pdf`, interface `docling_pdf_sdk`, and exported
`DoclingPdf::docling_pdf` / `DoclingPdf::sdk` are conventional and distinguish implementation from
installed API. The proposed library filenames are appropriate platform outputs. `_native` is a good
private nanobind module name; set its output/init name consistently when 3c introduces it, while the
old `pdf_parsers` module remains available during the transition. `compat.pypdf` clearly identifies
the approved exception. `DOCLING_PDF_RESOURCES` is a reasonable native asset override.

`0.1.0` is appropriate for the new distribution and its unfrozen initial surface. Ensure the release
metadata and native version report agree when renaming; no alternate naming exercise is warranted.
The rename remains a package/import/resource smoke test, with the full artifact checks left in 5c.

### DocumentInfo through typed accessors — APPROVE

This follows the persistence deferral and avoids a schema/runtime dependency used only as transport.
The union model and shared reader matter more than its storage encoding. Preserve snapshot ownership
and use bulk tables for repeated entries rather than a new cross-language object conversion for every
field. No `document.fbs` is needed in v1, and no new generic schema framework is needed to replace it.

### The four deletion decisions — MIXED

- **`visualize.py` and its image gallery: approve**, together with removal/update of current README
  commands and image links in 1b. Parser rendering/debug regression support is retained elsewhere.
  It need not be rebuilt on the new SDK just to remove the old dependency.
- **`USE_SYSTEM_DEPS`: reject the deletion under L11.** Keep RHEL 10 system-library support. The
  QPDF-10 adaptation may be removed with its callers updated; system versus bundled builds should
  remain explicit build choices. A real RHEL 10 check replaces the misleading no-op job when ready.
- **`export_dclx.py`: approve.** It is an unreferenced integration/demo with direct core-model imports
  (`scripts/export_dclx.py:27–34`), not a native library capability. Its deletion matches L3/U3.
- **`.plans/planned/`: approve as obsolete planning material.** The cancellation note still mentions
  worker exceptions, but rev 3 already carries that work in 2c. Keep the completed evidence referenced
  by the baseline; no new archive system or history rewrite is needed.

### Rust starting in 4a — APPROVE

This is the first useful parser expansion after the boundary works in C, C++ and Python. It honors
U9 without reinstating the rejected early Rust toolchain job. The stride-safe projection in finding 5
must be decided before this client is written; otherwise keep the starting point and add conformance
for each subsequent slice.

### ≥85% native throughput / ≤50% replay RSS — ACCEPT AS PROVISIONAL TARGETS

The numbers are meaningful goals, but are not supported release guarantees yet. The draft correctly
labels them proposed and confirms them in 3a. Freeze the comparison workload and timer boundaries
before adopting them. Today's publication times native work excluding preload, while replay timing
includes construction/load/processing/unload
(`docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/index.md:75,119–121`).
Its measurements are v7.26.0, one repetition, not the fresh 7.28.0 baseline.

Use the same pages, eager render, cell/shape queries, queue/retention policy and timing scope for both
new paths. In particular, merely obtaining lazy table handles is not equivalent to the replay's text
and geometry consumption. The current replay also converts images to RGB
(`run_performance_benchmarking_with_docling_settings.py:1057`); name whether that conversion belongs
in the comparison. Establish the RSS reference before changing the legacy path. Keep the ratios in
3a's recorded acceptance result; they do not block cleanup and do not require an extra benchmark
framework or an immediate full corpus run for this review.

### Splitting M1 into steps 1a–5c — APPROVE THE OUTLINE, FIX THE SWITCHOVER POINTS

Cleanup, rename, Python removal from core, containment, locale and Windows changes are sensibly
separated. The first ABI/SDK/C test and subsequent nanobind slice are coherent review units. The
large editor step can be a serial capability series with tests moved alongside each operation.

Findings 3–4 correct the dependency and caller migrations without changing this outline. Step 3a
should record the fresh baseline before its finalization edits. Its closure proof covers the
representative slice; complete cache/image/render coverage remains 4c. The 2a rename can preserve the
working pybind11 extension, update its package resource import and move the Python compatibility
exports without waiting for `_native` or the release artifact matrix.

## 4. Recommended answers to open questions affecting early steps

| Question | Recommendation and timing |
|---|---|
| **L11 / Q13, before 1a** | Already answered: keep system libraries, RHEL 10 only. Apply it to the deletion scope. Derive dependency floors from that platform when revising its build job; do not preserve QPDF-10 support for an unrequested older RHEL. |
| **O11, before 2a** | Keep functioning CI checks; update fork guards. Keep release automation only with the new repository/package/version destination correctly configured; otherwise disable that publishing path during the rename. Retain the referenced quality-benchmark PNGs for now: moving 146 MB of live images is unrelated to making renamed imports work. Drop governance automation that has no configured fork service. |
| **O5, at the start of 3a** | Prefer reusing/sharing the existing immutable geometry representation; choose the owner needed by the slice before coding finalization. Do not mandate a full renderer representation rewrite merely to deliver the first page. This is an implementation decision backed by the existing closure and memory gate, not a user preference question. |
| **O8, by 3b** | Start with strided numeric views over the retained cell store; use a stride-aware SDK view. Specify a bulk borrowed-text span representation if the text arena is deferred. Measure compact columns/arena before changing the canonical layout. The C descriptor shape must be settled enough for the slice even while the ABI remains unfrozen. |
| **O3 and O9, by 3c** | Use the planned linked/split comparison to choose wheel mode; keep linked as fallback. Prefer `nb::array_api` for dependency-free read-only columns if the slice verifies the required buffer behavior. Avoid making NumPy a hard dependency solely for `a.sum()` in the sample test; the lifetime check can use a buffer or optional test dependency. |

O1 does not block 1a–2e: keep shapes for the first slice and decide the opt-out from the 3a measurement
before 4b. O10 can wait for 4c while existing image paths still need Pillow. O6/O7 wait until the editor
slice, with the uniform-password correction in finding 7. No unresolved §16 question requires stopping
the cleanup after findings 1–2 are applied.

Not checked: no native rebuild, deletion rehearsal, full test suite, refreshed corpus benchmark or
cross-platform run. The new boundary is not implemented yet; its runtime safety remains the stated
slice acceptance work. Only this review file was added.
