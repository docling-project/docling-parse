# Step 0 — independent external review

## 1. Verdict: APPROVE WITH CHANGES

Step 0 is a useful basis for drafting rev 3. It is **not approval to implement rev 2, execute E's
REMOVE-NOW batch, or use B's S1–S17 unchanged**. Correct the findings below in rev 3 and its execution
ledger before the next implementation step. The main direction—an independent native library, a C ABI,
one public object model, nanobind, and early removal of the non-threaded facade—is sound.

Reviewed on 2026-11-25 at repository HEAD `8691f1864b7c275a9f32299dd4e86791e5655646`.
`git diff 2c1d106 HEAD` contains only the ten plan/report files: the implementation is still the stated
v7.28.0 baseline. All repository file:line references below refer to that reviewed HEAD. Docling was
read through local Git objects at `48b9b8ce801370016048a1d29b9134ca9cb700a3` and
`4c0a96de53af1032a2f2ac0375fdd7f844672349`; **no Docling code was run**. The docling-core checkout is
`65f1b1abc4fc837a2d673e7f2704097620522a65`.

## 2. Findings, most severe first

### 1. [P1] L3 assigns ownership correctly but does not discharge U2

**Claim/decision:** `LEDGER.md:25` prohibits simply rebuilding `SegmentedPdfPage` in Docling;
L3 (`LEDGER.md:42`) puts the adapter on the Docling side and names the unvalidated fill as an example.
The synthesis still allows a stopgap adapter (`LEDGER.md:64–65`).

**Problem:** relocating the conversion does not meet the remaining performance directive. The raw-fill
adapter still allocates a real Python cell and rectangle for every cell. More seriously, switching
Docling to immutable native views without downstream work will break validation and mutation, not just
typing. L3 is a valid ownership decision, not evidence that this migration is solved.

**Evidence:** at Docling `4c0a96de`, `docling/datamodel/base_models.py:369–374` validates
`Cluster.cells: list[TextCell]`; `docling/utils/layout_postprocessor.py:257–263` constructs that model
with native-parser cells. `docling/backend/docling_parse_backend.py:159–175` changes rectangles, text
and orig; `docling/models/base_ocr_model.py:669` changes indices. Nominal `PdfTextCell` checks remain at
backend line 77, OCR line 142 and heading hierarchy line 290. Core `types/doc/page.py:767–795` requires
model instances and deep-copies cells for bbox queries. A fresh miniature `BaseModel` with
`cells: list[TextCell]` rejected an attribute-compatible object with `model_type` in this review.

**Recommended fix:** keep docling-pdf independent, as L3 requires. Add a **downstream acceptance gate**:
Docling consumes native-backed data without whole-page pydantic reconstruction; validation,
serialization, OCR mixing, mutation/identity, table queries and heading retention work. Implement that
in Docling/docling-core, using downstream overlays or changed consumers where needed. A temporary
raw-fill adapter may be a separately recorded transition, but must not satisfy U2 or close the gate.
Do not require docling-pdf to implement docling-core's model methods or import docling-core lazily.

### 2. [P1] L4 must port the oracle, not replace it with the implementation's new output

**Claim/decision:** L4 (`LEDGER.md:43`) and synthesis item 1 (`:58–61`) say to regenerate groundtruth
from the threaded path before deleting the non-threaded facade.

**Problem:** blindly accepting regenerated results can bless a threaded-path difference as the new
truth. A simultaneous change of producer, format and comparator would remove the independent evidence
needed to judge the refactor. This is avoidable: a threaded regression test already reads the old oracle.

**Evidence:** `tests/test_regression_parse.py:594–677` uses the facade and writes page JSON and text
exports; it can even write missing truth without `--update-groundtruth`. Existing threaded tests read
the same JSON and call the existing comparator (`tests/test_regression_threaded_parse.py:197–210`).
`tests/groundtruth_io.py:196–207` imports `SegmentedPdfPage` to load it. The format therefore creates a
real *test* dependency, even after the library's runtime dependency is removed. Also, E overstates the
writer's scope: `test_annotations_match_groundtruth` (`test_regression_parse.py:1410–1448`) only reads
document-level truth; the page-update loop is not a writer for those document JSON artifacts.

**Recommended fix:** preserve the pinned dataset and hashes; first demonstrate threaded output against
the existing truth, then port the writer without changing accepted expected values. Preserve known
differences as reviewed exceptions. Retain docling-core as test-only during this step if necessary.
Later convert existing oracle artifacts mechanically to a library-owned representation and prove
equivalence with the old comparator. Do not regenerate expected semantics from the new implementation
as part of that conversion. Locate the document-annotation/TOC artifact producer separately.

### 3. [P1] E's REMOVE-NOW set contains a live renderer dependency

**Claim:** E §3 A1 (`step0-E-legacy-inventory.md:91–96`) says no code instantiates `renderer<NAIVE>`;
the ledger (`:75`) endorses the deletion set as independent of open decisions.

**Problem/evidence:** `app/render.cpp:629–638` has a live `else` branch constructing
`pdflib::renderer<pdflib::NAIVE>`. The reported grep missed the namespace-qualified template argument.
`CMakeLists.txt:184` unconditionally builds `render.exe`; `local_build.py:128–140` builds the install
target during wheel construction. Deleting the enum/specialization/include as A1 prescribes leaves a
compile-time reference to the deleted renderer. Runtime use of that branch is not required to break
the build.

**Recommended fix:** remove A1 from the unconditional deletion batch. Either retain it until the CLI
decision, or remove the CLI branch and update its renderer option/help in the same reviewed change.
Then build all retained executables as well as the extension. The other A-items checked have no
comparable live code caller, but that does not establish that the entire batch builds and tests green.

### 4. [P1] A Python owner reference does not make views safe across explicit close

**Claim/decision:** L6 exposes borrowed buffers with explicit release. D §3.4/§4 recommends the page
wrapper as ndarray owner; the plan requires deterministic close of pages and buffers
(`standalone-multilanguage-bindings.md:295,407–409`).

**Problem:** `a = page.cells.x0; page.close(); use(a)` is unspecified. Keeping the Python wrapper alive
prevents garbage collection; it does not prevent `close()` from releasing its native handle. The same
gap exists for `Image`/`PageData` buffers and C++ spans. D's successful `del page` test does not cover it.
This is a missing target ownership contract, not a claim that the current decoder binding has this bug.

**Recommended fix:** an exported view must retain its own storage lease/reference through the C ABI.
Closing the front-door wrapper releases its reference and rejects subsequent wrapper operations;
existing views retain storage until their own last release. A capsule owning a separately retained
native buffer is sufficient. Specify this for cells, strings-as-byte-spans, columns and images; expose
the corresponding retain/release or owning-view mechanism to C++ and Rust. Test explicit close, derived
slices, unload, parser destruction and document mutation, including concurrent close where supported.
An ordinary non-owning `std::span` alone cannot enforce that lifetime.

### 5. [P1] B's proposed sequence cannot be executed under L4, L6 and L7

**Claim:** B §4 S1–S17 is the proposed replacement sequence, while the ledger records L6/L7 as decided.

**Problem/evidence:** B puts the SDK over the core in S10, Python in S11 and the C ABI in S15
(`step0-B-directive-alignment.md:284–298`), the opposite of L6. S16 moves editor semantics native only
after the SDK and Python editor need them. S4 also deletes `has_tasks`/`get_task` with the non-threaded
facade (`:278`), although `DoclingThreadedPdfParser.iterate_results` currently calls those mechanisms
(`docling_parse/pdf_parser.py:2050–2066`). L4's inclusion of `plib::parser` also depends on a live
`app/parse.cpp` caller, not just Python test ports (`CMakeLists.txt:182,221`; `app/parse.cpp:108`).

**Recommended fix:** mark B's order superseded and record a new serial dependency order; a concrete
proposal appears in §4 below. Keep the threaded result machinery until an iterator replacement exists;
do not silently widen facade deletion into scheduler replacement. Resolve the CLI caller in the early
deletion step. Introduce the C ABI slice before the SDK and nanobind slice. Finish each editor capability
through that same boundary before rebasing the corresponding Python operation. No temporary private
nanobind-to-core bypass is needed or justified by L6/L7.

### 6. [P2] D's FlatBuffer recommendation is feasible, but “zero-cost finalization” is not established

**Claim:** D §4 (`:165–177,192–194`) makes one columnar FlatBuffer canonical, says it is built once in
the worker, and makes default `data()` return that buffer at zero cost. The synthesis (`LEDGER.md:66–69`)
leans toward it while leaving the conflict open.

**Problem:** moving serialization into a worker does not eliminate its allocation, copying or peak
memory. Today's cell store has inline doubles and separately owned strings
(`src/parse/page_items/page_cell.h:61–90`). D's benchmark uses a `vector<Cell>` and a string blob, with
strided views. It has neither FlatBuffer construction nor a C ABI crossing. It supports cheap native
views, but cannot choose the finalized layout or establish negligible end-to-end cost for L6.

The plan also explicitly says to reuse containers (`standalone-multilanguage-bindings.md:363`) and use
one explicit persistence adapter (`:378`), while B recommends direct native views (`B:214`). These are
different implementation commitments, not interchangeable descriptions. FlatBuffers' scalar vectors
are contiguous, but its builder still has to construct the buffer; see
[FlatBuffers internals](https://flatbuffers.dev/internals/#strings-and-vectors).

**Recommended fix:** use owned native content with bulk borrowed descriptors for the first ABI slice,
and keep serialization explicit. Decide contiguous columns versus initially strided views using
measurements. A canonical FlatBuffer remains an admissible later choice if an actual prototype proves
finalization time, peak live memory, query/render sharing and U2. Do not require it merely to make the
C ABI possible. See §3 for the recommended resolution of the conflict.

### 7. [P2] L8 needs a data-model migration, and Q5 is not yet an authorized exception

**Claim/decision:** L8 (`LEDGER.md:40`) makes all user-facing page references one-based and proposes
pypdf compatibility as the sole exception.

**Problem/evidence:** the native editor's page arguments are explicitly zero-based
(`src/pybind/docling_editor.h:57`), while its `render_page` is one-based (`:1138–1167`). Raw decoder
page numbers are exposed as zero-based (`app/pybind_parse.cpp:621–622`); native threaded results are
converted by `+1` in `docling_parse/pdf_parser.py:1483`. Editor destinations serialize zero-based
`page` values (`src/edit/object_json.h:140–147,199–210`), and form widget page lists are zero-based
(`src/edit/form_ops.h:330–337`). Python `PdfEditor` selectively converts these outputs
(`pdf_editor.py:67–95,248–264,280–290`). Its inherited `page_labels` is still an ordinary list
(`_pdf_document.py:888–892`), addressable by zero-based position.

In contrast, parser outline and structure `page_no` already use one-based numbers
(`src/parse/qpdf/outline.h:70–84`; `structure.h:86–133`). Unifying `DocumentInfo` without a field-by-field
inventory risks mixing both conventions or applying `+1` twice.

**Recommended fix:** specify and test page references in inputs, outputs, destinations, widget lists,
page-label lookup, selections, insertion positions, handles, persistence and error results. Convert
internal indices once at the public boundary; internal array offsets and PDF syntax need not change.
Use typed absence/terminal states instead of public page-0 or page-minus-1 sentinels. Q5 remains an
explicit user decision because U8 currently says **all** surfaces and data models.

### 8. [P2] C's measured raw-fill adapter does not preserve mutable default isolation

**Claim:** C §3.5/§4(e′) says unvalidated genuine instances work end to end, with a shared rgba default
and zero downstream changes (`step0-C-docling-consumer-types.md`, §§3–4).

**Problem/evidence:** the benchmark's `raw()` stores the same `RGBA` object in every cell. In this
review, creating two such cells and setting `a.rgba.r = 123` changed `b.rgba.r` to 123 too. The current
converter deliberately creates a separate `rgba_default.model_copy()` per cell
(`docling_parse/pdf_parser.py:587–597,638`), preserving the mutable model contract. Equal JSON at
construction does not prove equal mutation behavior. C also declares every field set in the raw
instance, which needs separate checking if callers use `exclude_unset`.

**Recommended fix:** if a transitional adapter is used downstream, preserve per-instance mutable
defaults and field-set/serialization semantics, then remeasure it. Keep the 1.2 µs result labeled as
the simplified construction benchmark, not a full-fidelity adapter or a demonstrated 7–8× end-to-end
gain. This strengthens the case for the native-consumption gate in finding 1.

### 9. [P2] The ledger is a navigation entry point, not yet a safe execution handoff

**Claim:** `LEDGER.md:3–4` is the single source of truth allowing a cold resume; the step summary says
L3–L8 are taken (`:51`).

**Problem/evidence:** the decision table mixes historical “pending F” wording with resolved L5 text;
Q5/Q6 are still open (`:98–100`), and the canonical content conflict lacks a decision ID. The synthesis
says D and B structurally agree (`:66`), although B explicitly recommends the reverse layering
(`B:296–308`). There is no executable replacement for S1–S17, no next-step test commands, and D's
benchmark source location is not recorded in D. F is missing from the investigation index at the end
of the ledger, although the step summary says A–F are complete. Those details matter after temporary
scratch directories disappear.

**Recommended fix:** in the subsequent authorized ledger update, distinguish decided / proposed /
superseded / measured / estimated. Link each accepted amendment to report sections and reviewed
evidence; index F and this external review. Record the next step's exact inputs, scope, exclusions,
commands, dataset revision, acceptance gate and reviewer result. Preserve historical reports but mark
their superseded recommendations. Each implementation step then records its serial commit and the
external review that permits the next one. This review changes only the requested output file.

### Independent factual checks and measurements

The following load-bearing claims were checked independently, rather than inferred from agreement
between reports:

| Claim | Result and evidence |
|---|---|
| C18's v2/v4 dependency on the facade is stale | Confirmed at both requested Docling commits: both backend modules subclass `ThreadedDoclingParseDocumentBackend`. `git grep` finds no live import/use of `DoclingPdfParser` or `PdfDocument` in their Docling source. This supports L4, subject to local callers. |
| Docling uses the private shape decoder | Confirmed: `docling/backend/docling_parse_backend.py:312–324` at `4c0a96de` calls `_require_page_decoder().get_page_shapes()` and needs individual path bounds. Connected-component bounds are not an equivalent replacement. |
| Duck typing alone is insufficient | Confirmed by the source and the fresh validation probe in finding 1. Assignment without validation in one model does not make later model construction, serialization or nominal type checks work. |
| Current boundary hotspots | Confirmed: per-cell getter/model loop (`pdf_parser.py:621–655`), per-point shapes (`:658–695`), RGBA bytes copy (`app/pybind_parse.cpp:1424–1432`), then PIL `.copy()` (`pdf_parser.py:1700`). Returning STL vectors with `reference_internal` does not turn the included STL caster into a buffer view. |
| E's other REMOVE-NOW entries | Symbol/reference checks support removing the unused sanitize overload, legacy CMap mapper, inactive page-images target and old CMake files; RHEL's live job installs Podman without building. Removing cxxopts from the umbrella needs includes in its four live CLI users. PDF duplicate hashes match the dataset copies. A13 is an exclusion fix (`prune tests/data`), not deletion of the test suite. A6 deletes exposed bindings, so its justification is this fork's compatibility policy, not proof about every external caller. A1 is wrong as detailed above. No deletion/build rehearsal was performed. |
| F1–F7 | Confirmed **as differences between current public Python facades**. Strict validation, bookmark-parent append, crop/expand, detach behavior and annotation return are already native options (`edit_bindings.h:226–229,380–405,412–446,462–471,783–797`). F6 is the writer's constructor flag (`pdf_writer.h:101–103`); F7 is protected inheritance and restricted bindings (`pdf_reader.h:10–51`). They are not seven new engine algorithms, nor proof that shims must own them. L5 correctly carries them into the shared editor contract. |
| Locale inventory is incomplete | Confirmed: Type-4 function parsing calls `std::stod(token, &consumed)` (`pdf_function.h:734–738`); AFM bbox parsing calls `std::stod` (`base_font.h:422–425`); editor boxes call QPDF's `getArrayAsRectangle` (`page_ops.h:206`). Replacing only direct `getNumericValue` calls misses these paths. Preserve full-token validation when replacing the Type-4 parser. |

For the locale check, local QPDF source was available, beyond A's investigation: checkout
`../docling-parse/build/extlib_qpdf/src/extlib_qpdf` at `856d32c610334855d30e96d25eb5f9636fb62f08`
(v12.2.0, not this repository's v12.4.2 pin).
`libqpdf/QPDF_Array.cc:343–377` implements rectangle/matrix conversion through `getValueAsNumber`;
`QPDFObjectHandle.cc:728–747` routes that to `atof`. This confirms the indirect hazard in that checkout.
The pinned [v12.4.2 numeric implementation](https://github.com/qpdf/qpdf/blob/v12.4.2/libqpdf/QPDFObjectHandle.cc#L796-L815)
also routes real numbers through `atof`, confirmed from upstream source. The corresponding v12.4.2
array-helper source was not retrieved. Rev 3 still needs the complete helper audit and a non-Python
comma-locale gate before removing the import-time locale change.

Nanobind checks against the official documentation:

| D's claim | Assessment |
|---|---|
| Split mode requires MSVC on win_amd64 | Correct for the **official frontend/backend pairing**, including shared `/MD`. Custom backends are possible; this is not a prohibition on MinGW in all nanobind modes. |
| abi3 needs Python 3.12+ | Correct for **linked** `STABLE_ABI`; split mode has a 3.10 floor. |
| Split free-threading is 3.15t+ | Confirmed; classic abi3 cannot serve that interpreter. |
| No static C++ runtime in split mode | Applies to the frontend/backend runtime agreement. A separate C-only DLL with no escaping C++ objects/exceptions is a different boundary; D has not proved every such core build incompatible. MSVC for both is still the simplest proposed Windows setup. |

Sources: [split mode](https://nanobind.readthedocs.io/en/latest/split_mode.html#limitations),
[CMake options](https://nanobind.readthedocs.io/en/latest/api_cmake.html#high-level-interface),
[free-threading](https://nanobind.readthedocs.io/en/latest/free_threaded.html), and
[3.1.0 changelog](https://nanobind.readthedocs.io/en/latest/changelog.html#version-3-1-0-sep-28-2026).
No Windows or Linux split-mode build was run here.

**Re-run of C's cheap benchmarks.** Its scratch sources were still present under
`/tmp/<session>/scratchpad/c_bench/`.
I read them before executing `bench_construct.py`, `bench_e2e.py docs/PDF32000_2008.pdf 80` and
`bench_getters.py docs/PDF32000_2008.pdf 80` using
`<dev>/docling_pr5538/.venv/bin/python -I`.
That imports docling-parse **7.27.0**, docling-core 2.108.0 and pydantic 2.14.1 on CPython 3.13.16,
macOS arm64, not this fork's rebuilt 7.28.0 extension.

| Measurement | This review |
|---|---:|
| First 80 pages: word / line cells | 42,753 / 4,040 |
| Native decode, one thread including load | 8.44 ms/page |
| Python `get_page()` conversion | 5.35 ms/page; 9.15 µs/cell |
| Getter-only loop | 1.55 µs/cell |
| Docling-equivalent flip + NUL replacement loop | 1.01 ms/page |
| Synthetic validated cell + rectangle | 3.35 µs/cell |
| `model_construct` | 4.52 µs/cell |
| Raw fill, with the semantic limit in finding 8 | 1.29 µs/cell |
| Python slots stand-in | 0.22 µs/cell |

The approximate 5 ms/page and 1.2 µs/cell claims reproduce. Getter-only time is about 17% of conversion
time; the rest includes pydantic **and Python glue**, not an independently measured 83% pydantic share.
The isolated origin-conversion microbenchmark repeatedly converts the same cell and mostly measures
an already-converted rectangle; use the once-per-cell 1.01 ms/page loop for that work instead.

**Re-run of D's synthetic benchmark.** Its source/builds also survived in the sibling `bench/`
directory. I read `ext.cpp`/`run.py`, then ran the existing linked and split builds with the sibling
`venv/bin/python -I`, nanobind 3.1.0, backend 1.0.0, pydantic 2.14.4 and core 2.108.0:

| 20,000 synthetic cells | Linked | Split |
|---|---:|---:|
| Today-like pydantic construction | 4,015 ns/cell | 3,868 ns/cell |
| View + four coordinates + text | 182 ns/cell | 188 ns/cell |
| Make view objects | 57 ns/cell | 50 ns/cell |
| Four array columns + text list | 14 ns/cell | 13 ns/cell |

Both retained a read-only array after deleting the page variable (`OWNDATA=False`, `WRITEABLE=False`).
These are useful feasibility results, with the limits in findings 4 and 6. They do not measure the full
Docling consumer path, a C ABI SDK, FlatBuffer finalization, or allocation-free string access: Python
`str` conversion and the text list still allocate.

## 3. Answers

### Q5 — pypdf as the one zero-based exception

**Do not treat it as approved under the current U8.** Exact pypdf compatibility and one-based numbering
cannot both hold for `pages[0]`, negative indices, slices, insertion indices and destination results.
My recommendation is to permit the exception **only if the user explicitly amends U8**, confined to a
separately imported `docling_pdf.compat.pypdf` module frozen to the stated subset. Its page wrappers
translate to the common one-based editor and do not leak zero-based models into the primary API.
Test first/last pages, insertion at the end, destination conversion and cross-document page transfer.

If U8 remains literal, keep the requested class names but make their numbering one-based and stop
calling them drop-in pypdf shims. The reviewer cannot grant the exception on the user's behalf.

### Q6 — PdfEditor as the uniform editor name

**Yes.** Use `PdfEditor` for rev 2's `Document` in every public SDK, with one operation/return/lifetime
contract. The class can open an existing PDF or create one; its name creates no architectural problem.
Do not retain both `Document` and a second high-level `PdfEditor` implementation. Names alone are not
enough: F1–F7 and Python-held password, output, TOC-layout and XMP semantics must either be shared native
behavior or explicitly documented binding conveniences. L7 remains sound: bind this public SDK class.

Keeping separately identified compatibility adapters does not by itself violate U1. Whether their
numbering is exempt is Q5, not resolved by the editor naming decision.

### Canonical page content — choose native owned storage, explicit persistence

For rev 3, choose B's separation: `Page` owns immutable native content; C descriptors expose bulk
buffers and indexed views without conversion; the SDK and nanobind read those same allocations.
`PageData` is the explicit persistence representation. `data()` pays serialization when requested;
normal page access never calls it. A restored page may retain verified serialized storage behind the
same accessor contract, without promising that a live page is a serialized record.

**Keep L6/L7.** This layering has no inherent zero-copy obstacle, and the near-term Rust requirement
justifies a C ABI now. An SDK may use exceptions, templates and STL conveniences internally without
passing those objects through the ABI. The cost to measure is the whole ownership/access path,
including retains, descriptor lookup and Python string creation, not just an extra C call. The shared
boundary helps keep capabilities aligned; it does not by itself enforce matching names, defaults or
error semantics in the hand-written safe Rust and Python APIs. A short common spec and conformance
fixtures are still necessary. No additional IDL/code-generation framework is required for this step.

This leaves L6 intact. A C ABI needs fixed-width descriptors, pointer/length/stride metadata and owner
handles; it does not need a serialized transport. Start with reusable owned containers and strided
columns where they suffice. Introduce contiguous columns/text arenas only where the vertical slice
shows a benefit; do not retain both full cell stores indefinitely. Keep render/query geometry shared
as required by the closure audit.

D's canonical FlatBuffer could also work if it becomes the actual owned representation, rather than
a second model serialized on every delivery. It is not ruled out merely because it is serializable.
It needs measured construction and growth costs, field completeness, presence semantics, buffer-size
limits and no duplicate geometry before becoming the default. The current synthetic benchmark does
not establish those properties. In particular, `space_width` is required by the landed layout-text
algorithm (`docling_editor.h:1101–1117`); copying only the old pydantic cell fields loses behavior.

## 4. Missing investigations

### A serial sequence that implements the decisions

B's step names can remain historical. Replace their dependency order with this sequence of sized,
externally reviewed units; split the larger items into capability slices rather than parallel branches:

1. **Rev 3 and the public contract:** resolve Q5/Q6 and canonical storage, record the L3 downstream gate,
   API names, supported platforms/Python floor and an ownership/error/numbering spec. Validate rev 3
   externally, then obtain the plan approval recorded in the ledger protocol.
2. **Early facade removal, honoring L4:** freeze the existing oracle; demonstrate threaded parity;
   port tests, writer, visualization/benchmark callers and static page-count/logging entry points.
   Delete the facade. Remove or port `app/parse.cpp` and replace its `parse` library target so
   `plib::parser` can go too. Keep working threaded iteration. Retain test-only core temporarily.
3. **Rename and Python-free build:** update package/build/resource/release paths; provide a real engine
   library target with Python optional. Complete locale inventory and worker containment as their own
   small reviewed changes. Run the native locale gate before removing the Python guard.
4. **Unfrozen C ABI vertical slice:** finalize one representative page with audited ownership; add its
   C ABI, header-only SDK, nanobind projection and a small safe Rust smoke client together. Measure
   buffers, calls, explicit close and restore behavior before freezing any representation. Decide O4
   before the first Windows slice. L6 requires the C boundary before its SDK/Python consumers, not the
   entire final ABI before the first working Python slice.
5. **Complete retained capabilities by slices:** parser scheduling/cancellation, content/queries,
   render closure and context, document info, then editor operations and required native semantics.
   Each slice reaches C ABI, C++ SDK, Python and Rust conformance before it is called complete. Rebase
   the retained Python adapters only after their public editor prerequisites exist.
6. **Downstream consumption and persistence:** complete the L3/U2 Docling gate, port the comparator and
   mechanically convert the preserved oracle. Remove the old binding/materialization/dependency paths
   once replacements are covered. Finish persistence tests and installable artifacts, then release
   against declared performance and platform gates.

For every item: serial commits on main, no implementation branches for agent work, at most two
subagents when delegated, and a recorded independent review **before** starting the next step (U7).
B's suggestion that S16 run in parallel is not the accepted execution policy.

### Build, packaging and rename proof

The inventories identify strings but do not prove a renamed distribution works. Rev 3 needs a
bounded artifact checklist covering:

- Both setuptools declarations (`setup.py:16–25`, `pyproject.toml:100–111`), `MANIFEST.in`, lockfile
  metadata, import/module init names, resource discovery and inclusion of the new shared library.
- Clean sdist-to-wheel builds; clean-environment imports and asset lookup outside the source tree;
  binary repair, library-relative search paths and exported-symbol checks on the declared platforms.
- An installed C/C++ consumer using exported CMake targets, and a Rust consumer of both the selected
  system/shared artifact and supported source-build path. Define whether those are distinct builds;
  L6 does not automatically make wheel, standalone and vendored artifacts identical.
- Fork CI gates and release configuration: the existing CI guards still name the upstream repository;
  checks/regression list `docling_parse/pdf_parsers*.so`, and wheels' publishing environment URL still
  names `docling-parse`. Verify the intended package/version/release destination without publishing as
  part of a rename test.
- O4 covering the frontend, backend, core DLL and all native dependencies. An existing win_arm64
  compile is not runtime validation of the new amd64 layout. Start with MSVC `/MD`; retain linked
  nanobind wheels as a fallback until split wheels pass installation/runtime tests on every target.

### Regression and conformance gates

The plan already lists strong goals (§12), but needs runnable fixtures and pass criteria per step:

- A shared expected semantic fixture for C, C++, Python and Rust: first/last/non-contiguous pages,
  empty versus absent data, malformed/password-protected PDFs, page failures versus terminal failures,
  typed errors, foreign/stale handles and failed-edit atomicity. Compare values with explicit numeric
  tolerances; raw serialized-byte equality is not the universal cross-language oracle.
- ABI evolution and errors: fixed-width fields, struct size/version rules, calling convention and
  export macros, status/message ownership, callback lifetime/reentrancy and catch-all exception
  containment. Test the installed header from a C compiler; Python exercising the SDK cannot prove
  that the header is valid C or that an older wrapper handles a newer compatible library.
- Closure tests after source/QPDF destruction and after editor mutations, including reduced images,
  soft masks, Type3 fonts and patterns. Pin fallback fonts. Add full/empty-queue cancel/destroy and
  worker-fatal tests, with sanitizer jobs tied to the step that introduces the native behavior.
- Persistence trust-boundary tests: truncated/misaligned data, inconsistent column lengths, offsets
  outside UTF-8 arenas, invalid indices/presence flags and writable external buffers. Structural
  FlatBuffer verification alone cannot validate custom cross-column invariants or ensure that verified
  input remains immutable. Specify copy or ownership rules for restore inputs.
- L5 coverage at the shared editor layer first, then pypdf adapter parity separately. Include TOC
  layout and XMP encoding omitted from C16; F correctly identifies them as Python semantics.

### Performance and free-threading gates

Refresh C5's stage shares at 7.28.0 after the word/overprint rewrite. The old 1.5% figure is not a
current justification for always deriving every cell tier. Record native/extension hashes, compiler
flags, dataset revision, page selections, queue bound, render scale, cold/warm state and retention
pattern. Measure finalization allocations/copies and peak live memory alongside iteration, views,
string access, render and full Docling use. Include slow consumers, dense vector pages and tables.
Agree on tolerances for throughput/RSS regressions before architectural comparisons; “native-like”
and “measurably lower” do not specify a gate by themselves. RSS need not drop immediately when an
allocator retains freed blocks; also measure live retained storage and bounded repeated cycles.

Choose free-threading support explicitly. Immutability of content alone does not establish safety of
handle close, proxy caches, lazy query indices, callbacks, resource initialization or default render
contexts. Native synchronization must protect calls from all bindings; a Python-only `ft_mutex`
cannot do that. Exercise final release on another thread, concurrent render/query/close as permitted,
and interpreter shutdown before opting in. Deferring free-threaded wheels is a valid scoped choice;
claiming them safe from immutable columns alone is not.

Not checked: a full native rebuild, deletion rehearsal, complete corpus regression, cross-platform
runtime/sanitizer runs, or an actual C ABI/FlatBuffer prototype. Those remain implementation gates;
the reproduced scratch benchmarks do not substitute for them.
