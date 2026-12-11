# Step 0-B — Directive alignment and internal consistency of the rev-2 plan

- **Reviewer role:** investigation B of Step 0 (see `docs/plans/LEDGER.md`). Read-only design review.
- **Inputs:** `docs/plans/LEDGER.md` (directives U1–U6, decision L1); `docs/plans/standalone-multilanguage-bindings.md`
  (rev 2, 688 lines, "the plan"); code of this fork at `2c1d106` (v7.28.0, PR #467 already merged as `f906bc4`).
- **Method:** each directive checked against the plan's text (quoted with section numbers); every phase, decision
  and gate cross-checked for contradictions and forward dependencies; code read only to test feasibility claims.
  Code evidence is cited as `path:line` at `2c1d106`.
- **Out of scope here:** baseline fact-checking (A), the Docling consumer analysis (C), nanobind mechanics (D) and the
  full legacy inventory (E). Where this report touches those, it only states what matters for alignment.

Verdict scale: **satisfies / partially satisfies / contradicts / silent**.

---

## 1. Directive-by-directive verdicts

### U1 — one aligned, uniform API surface across all bindings (not "low-level C/C++ + different high-level Python")

**Verdict: partially satisfies, with two direct contradictions.**

What aligns:
- §2 defines one object model for all languages: "There are eight public concepts. Two are front doors (`Parser`,
  `Document`), three are results (`Page`, `PageData`, `DocumentInfo`), two are buffers (`Image`, `EncodedImage`), and
  one is an execution resource (`RenderContext`)."
- §12 requires "API conformance (C++, Python, Rust; same corpus, same assertions)".
- §5 makes numbering one-based in the native `Document` API and the C ABI.

What contradicts:
1. **Python gets a second, differently-shaped API on top of the core.** §7 Python: "The Python package has two
   layers: Core views … [and] Compatibility and conveniences: `PdfReader` and `PdfWriter` (pypdf 6.21.1 surface,
   zero-based, D-N3), **`PdfEditor` as the documented Python editing API** …". D-N3: "pypdf compatibility is a
   Python-binding feature … not part of the C ABI, the C++ SDK or Rust. Other languages get the native `Document`
   API." So Python's *documented* editing API (`PdfEditor`) is not the `Document` that every other language gets.
   That is exactly the "different high-level Python API" U1 rules out. pypdf compatibility may be a legitimate
   optional adapter, but `PdfEditor` as a parallel documented surface is not.
2. **The editor surface is Python-only for most of the programme.** D-N4 and §11 put the editor C ABI, the C++
   `Document` and Rust `Document` in Phase 7 — after the C++ SDK and Rust ship in Phase 5 and after legacy removal in
   Phase 6. For six phases the surfaces are *not* uniform: C++/Rust have only `Parser`/`Page`, Python has both.

What is ambiguous (silent) and decides U1 in practice:
3. **Which layer is "the API"?** D-K8: "The stable binary boundary is C. The single C header is the source of truth for
   every generated sys layer. C++ gets a small RAII wrapper." The plan never states that the C ABI is an internal
   *sys* layer and that the public surface is defined elsewhere. Read literally, the C header is the source of
   truth, C++ is "a small RAII wrapper", and Python is "thin over the native handles" — three shapes, one generated
   from the next, with no single spec of names, parameters and semantics. There is no IDL or API spec document in
   any phase (Phase 0 writes a "behavior contract from code", which describes today's behavior, not the target API).
4. **Page content access differs per language by construction.** C++ gets "schema-generated accessors" (§7 C++),
   Rust "schema-generated `PageData` accessors" (§7 Rust), Python "`PageData` views" (§7 Python). FlatBuffers'
   generated APIs differ in shape per language (`CellsLength()`/`Cells(i)` in C++, `cells()` vectors in Rust,
   method-call accessors in Python). Unless a hand-written uniform view sits over the buffer in every language,
   reading a cell's text and box looks different in each binding.
5. **Does Python go through the C ABI?** §7 Python says nanobind "gives handle ownership" and views are "thin over
   the native handles", which suggests the C handles; nanobind, however, is a C++ binding tool. If Python binds the C
   ABI, nanobind adds little and every field read is a C call or a FlatBuffer walk; if it binds C++ classes, the C
   header is not the source of truth for Python. The plan does not say.

**Amendment needed:** (a) add a decision "one public API spec" (names, types, one-based numbering, errors, lifetimes)
that the C++ SDK, Python and Rust each implement 1:1, with an explicit, short list of permitted idiomatic
differences (iterators, context managers, `to_pil()`, snake/camel case); (b) declare the C ABI an FFI transport
("sys" layer), not a user API; (c) make `Document` the Python editing API and demote `PdfEditor` to either a
removed name or a thin alias; keep `PdfReader`/`PdfWriter` only as an optional, separately-imported pypdf adapter
(user decision, §5 below); (d) ship `Document` in C++ and Python in the same step, not five phases apart.

### U2 — no mem-copies / expensive serialization at the boundary; drop docling-core; Docling must not re-serialize into `SegmentedPdfPage`

**Verdict: partially satisfies (docling-core removal, end state); contradicts on the hot-path transport; silent on
the Docling side.**

What aligns:
- Phase 6: "Remove `docling-core` and `pydantic` from docling-parse's dependencies." §7: core views have "no
  pydantic and no `docling-core`". §1/C6 correctly identifies per-getter crossings and pydantic validation as the
  cost.
- §7 "Owned output handles, not mandatory copies" and §12 "Nothing is called zero-copy without naming the exact
  allocation and ownership path" are the right discipline.

Where copies or serialization remain on the hot path:
1. **FlatBuffers is the Python content transport.** §2 `PageData`: "It serves two purposes: **cross-language bulk
   transfer** without per-getter crossings, and store-then-restore." §3: "content crosses as a **lazy view over
   `PageData`**." §4 example: `consume(page.data())`. So on Docling's per-page path, all cells/shapes/widgets are
   *serialized* from `PageState` into a FlatBuffer (a full copy of the page content, plus a verifier pass before
   untrusted reads, §12), then read through views. That is cheaper than pydantic but is still serialization on the
   hot path — what U2 asks to avoid. It also contradicts the plan's own D-K2/D-K3: "The primary result is a live
   native `Page` … It is not a serialized record" and "FlatBuffers defines `PageData`, the portable **persistence
   form**". With nanobind binding C++ directly, Python can read `PageState` arrays in place (views with a keep-alive
   on the `Page`), and FlatBuffers is needed only for persistence (`data()` / `from_data()`), i.e. off the hot path.
   O2 (eager vs lazy `PageData`) then mostly disappears.
2. **JSON for document-level data and editor specs.** Today `get_annotations` returns `nlohmann::json` converted to
   Python dicts via `pybind11_json` (`app/pybind_parse.cpp:1007,1263,1544`), and every editor read/spec crosses as
   JSON (`src/pybind/edit_bindings.h:255–360, 635–786`). The plan replaces document reads with `document.fbs` (good)
   but keeps editor mutation specs as "versioned JSON with a published JSON Schema" (D-N5), including in Python. Not
   hot-path (one per edit), so acceptable under U2 **if declared**; but in Python the natural shape is typed
   keyword arguments/objects, and JSON as the Python-facing input would also break U1. Recommend: JSON only at the C
   ABI; C++/Python/Rust expose typed spec objects with the same field names.
3. **Strings.** Every `cell.text` read in Python creates a `str` from UTF-8 — an unavoidable copy. The plan's
   "name the allocation path" rule should explicitly cover it (lazy creation per access, no bulk pre-conversion).
4. **Input copy.** §4: "v1 copies input into the library … Borrowed zero-copy input stays deferred." One copy per
   document, not per page; acceptable but should be listed as a known copy.

Still depending on docling-core / pydantic:
5. **§8 contradicts §7 and Phase 6:** "`PdfMetaData`, `PdfTableOfContents`, `PdfAnnotations` and `PdfStructure`
   (pydantic) become views over it." `PdfMetaData` and `PdfTableOfContents` are **docling-core** types
   (`docling_parse/pdf_parser.py:24–37`), the other two are docling-parse pydantic models (`pdf_parser.py:109,211`).
   "Pydantic … become views" is self-contradictory and keeps the dependency.
6. **docling-core stays a runtime dependency until Phase 6**, i.e. through the Docling migration. U2 wants it gone;
   see U3 for sequencing.
7. **The regression oracle is docling-core.** Groundtruth is `SegmentedPdfPage` JSON
   (`tests/test_regression_parse.py:21,80`). Removing docling-core needs either a new groundtruth format with a
   one-time equivalence proof, or docling-core as a **test-only** (dev-group) dependency during the transition. The
   plan does not address this.

Docling side — **silent**:
8. Phase 4 says only "Migrate Docling's current threaded backend (C18) … Validate output equivalence". Docling's
   backend interface returns `SegmentedPdfPage` (`docling/backend/docling_parse_backend.py`, `get_segmented_page()`,
   in a local docling checkout), and the rest of Docling consumes it. The plan never says whether Docling (a) keeps
   building `SegmentedPdfPage` (forbidden by U2), (b) consumes native types that duck-type `SegmentedPdfPage`
   (U2's candidate idea), or (c) changes docling-core/docling to a protocol. D-K1 ("The new API is **not shaped
   around the current pydantic models**") actively rules out (b), so **D-K1 contradicts U2's candidate idea** and
   must be revisited. This is the largest unresolved design question in the plan (investigation C has details).

### U3 — remove legacy now (non-threaded facade and other dead/old code)

**Verdict: contradicts.**

- §9 opens with "**After Docling and the visualization tools migrate:**" and Phase 6 ("Remove legacy surfaces") is
  after the Python rewrite (4) and C++/Rust release (5). §11 Phase 1 explicitly preserves legacy: "without changing
  the current Python API: `PageParseResult` and `PdfEditor` wrap the new state."
- The plan's reason — Docling's v2/v4 backends still use `PdfDocument` (C18) — is moot after U5: those backends depend
  on the **`docling-parse`** PyPI package, which keeps existing. `docling-pdf` has no installed base to break, and
  D-K1 already waives backward compatibility.
- Keeping legacy has a real cost in this plan: the non-threaded `PdfDocument` random-access path
  (`_ensure_page_decoder`, `pdf_parser.py:1006`; `src/pybind/docling_parser.h`, 635 lines) needs the page decoder
  that Phase 1 removes from results, so Phases 1–5 must keep two page paths alive.
- **What can go now vs. later** (feasibility, not a full inventory — see E):
  - *Now, independent of the new API:* `DoclingPdfParser`, `PdfDocument`, `docling_parser.h` and their bindings;
    `visualize.py` (rewrite on the threaded API or drop); deprecated `decode_config` fields; `has_tasks()`/`get_task()`;
    `do_thread_safe`. The editor does not depend on the legacy parser (no include of `docling_parser.h` in
    `docling_editor.h`/`edit_bindings.h`). Cost: about 41 test/script files use `DoclingPdfParser`/`PdfDocument`
    (incl. `tests/test_regression_parse.py`) and must move to the threaded API first; groundtruth must stay
    byte-identical.
  - *Only when the replacement exists:* the threaded `SegmentedPdfPage` materialization (`segmented_page_from_decoder`,
    `ContentLevel`, getter bindings, `PageParseResult`). This is today's *only* Python content path. Removing it
    "now" means accepting a period in which the fork has no Python page-content API — feasible because the fork is
    unreleased, but a **user decision**.
- §12's "Rename equivalence runs against the current method names on the same inputs" and "`text(PLAIN|LAYOUT)`
  equivalence with the current editor output" require the old API at test time. Early deletion requires capturing
  those outputs as goldens first.

### U4 — Python bindings use nanobind, not pybind11

**Verdict: partially satisfies (end state yes, timing contradicts "from the start").**

- §7: "nanobind, **from the start**". But Phase 1 keeps the pybind11 API ("without changing the current Python
  API"), Phases 2–3 add C ABI and schemas, and nanobind arrives in **Phase 4** ("Python on nanobind"). Until then
  `CMakeLists.txt:285` (`find_package(pybind11 CONFIG REQUIRED)`) and `pyproject.toml` (`pybind11>=2.13.6`) stay.
- Phase 1 work that re-wires `PageParseResult`/`PdfEditor` onto `PageState` through pybind11 is throw-away work under
  U4 (and U3).
- The plan omits that the current bindings rely on `pybind11_json` for every JSON return/arg
  (`src/pybind/utils/pybind11_json.h`); nanobind has no drop-in equivalent, so JSON-returning bindings must be
  redesigned, not ported.
- `pybind11` also leaks into the core: `docling_threaded_base.h:29` includes `<pybind11/gil.h>`, `:74,373` take
  `pybind11::object`, and the C++ test `threaded_cancellation` links `pybind11::embed` (`CMakeLists.txt:305`).
  Phase 2 (D-N10) handles this, but it is a prerequisite of *any* nanobind module and should be first.
- Open: O3 (stable ABI) is "before Phase 4"; if nanobind moves earlier, O3 moves with it. nanobind's stable-ABI
  support targets 3.12+, which interacts with D-N15's 3.11 floor — `pyproject.toml` still says `>=3.10` and no phase
  changes it.

### U5 — new name docling-pdf

**Verdict: silent (and the plan hard-codes the old name).**

The plan never mentions a rename. Every name in it is the old one: Rust `docling-parse-sys` / `docling-parse`
(§7), `docling_parse/__init__.py` (D-N11, §9), "docling-parse's dependencies" (Phase 6), "Remove … from docling-parse"
(§9). It also **never names the C symbol prefix**, header name, CMake package, library file name or the
asset-override environment variable (D-N14), which are exactly the things a rename must fix once.

Current names that the rename must cover (code evidence):

| Surface | Today | Where |
|---|---|---|
| PyPI distribution | `docling-parse` | `pyproject.toml` `[project] name` |
| Import package | `docling_parse` | `docling_parse/` |
| Native module | `docling_parse.pdf_parsers` (pybind11) | `CMakeLists.txt:288` |
| CMake project / core lib | `project(docling_parse)`, `add_library(parse STATIC …)` | `CMakeLists.txt:4,221` |
| C++ namespaces | `docling` (orchestration), `pdflib` (engine, 104 uses) | `src/**` |
| Resource lookup | imports Python package `docling_parse` | `src/pybind/docling_resources.h`, `src/resources.h` |
| Error/message strings | mention `docling_parse` | `src/parse/qpdf/load_error.h`, `src/edit/edit_error.h` |
| CI / wheels | wheel names, URLs | `.github/workflows/wheels.yml`, `local_build.py` |
| Rust crates (planned) | `docling-parse-sys`, `docling-parse` | plan §7 |
| C symbol prefix | **undefined** | plan §7 |
| Docling's dependency | `docling-parse` extra, `from docling_parse.pdf_parser import …` | docling `pyproject.toml`, `docling/backend/docling_parse_backend.py` |

Decisions needed (proposed defaults in §5): PyPI `docling-pdf`; import `docling_pdf`; native module
`docling_pdf._native`; C prefix `dpdf_` (types `dpdf_page_t`, macros `DPDF_`), header `docling_pdf.h`; CMake package
`DoclingPdf`, target `DoclingPdf::docling_pdf`; C++ namespace `docling_pdf` for the public SDK (internal `pdflib` may
stay); crates `docling-pdf-sys` / `docling-pdf`; env var `DOCLING_PDF_RESOURCES`; version scheme (fresh `0.x` vs
continuing `7.x`); repo/org name; how Docling depends on it (new backend module + extra `docling[pdf]`, old backend
kept on `docling-parse` until removed).

### U6 — sized, orchestrated, resumable steps

**Verdict: partially satisfies.** The phases are coherent but each is weeks of work (Phase 1 alone: shared pipeline,
`RenderContext`, worker containment, memory rule, closure audit for two page sources, measurement). Exit criteria
exist only as end-state gates in §12, not per phase. §6 above proposes steps with per-step exit criteria.

---

## 2. Internal consistency findings

Ordered by impact. "→" gives the suggested fix.

| # | Finding | Evidence |
|---|---|---|
| I1 | **`PageData` is both "not the result" and the transport.** D-K2 says the result is a live `Page`, "not a serialized record"; D-K3 calls `PageData` the "persistence form"; yet §2/§3/§4 make it the cross-language content transport ("content crosses as a lazy view over `PageData`"). → Restrict FlatBuffers to persistence; bindings read `PageState` directly. | D-K2, D-K3, §2 `PageData`, §3 ¶1, §4 example |
| I2 | **"nanobind from the start" vs nanobind in Phase 4.** | §7 Python vs §11 Phase 1, Phase 4 |
| I3 | **"No pydantic, no docling-core" vs "pydantic … become views".** `PdfMetaData`/`PdfTableOfContents` are docling-core types. | §7 Python vs §8 `document.fbs` |
| I4 | **Native `Document` is used before it is built.** Phase 4 "Rebase `PdfEditor` … onto the native `Document`"; §5 defines `Document::open(Source)`, `PageHandle`, `source()`; but the only phase that says "Native editor API" is Phase 7. Phases 1–2 only touch editor page reads and move `docling_editor`. → Introduce the C++ `Document` class explicitly before Phase 4 (or merge with the Python rebase). | §11 Phase 4 vs Phase 7 title; §5 |
| I5 | **Conformance gates that cannot run in their phase.** §12 "document front door: `doc.page(n)` equals the `Parser` result" across C++/Python/Rust, but C++/Rust `Document` arrives in Phase 7 while Phase 5 claims "One conformance corpus through C++, Python and Rust". | §12, §11 Phase 5/7 |
| I6 | **Gates that need deleted APIs.** "Rename equivalence runs against the current method names", "`text(PLAIN|LAYOUT)` equivalence with the current editor output" need the old API alive after Phase 6. → Capture goldens before deletion. | §12 Retained-capability coverage, §12 API conformance |
| I7 | **Phase 1 preserves the old Python API while removing what it needs.** Phase 1 stops returning the page decoder but keeps `PageParseResult` working; `PageParseResult.get_page` materializes through `PdfPageDecoder` getters (`segmented_page_from_decoder`, `pdf_parser.py:833`) and `PdfDocument` uses random-access decoders (`pdf_parser.py:1006`). Keeping both means re-binding the getters onto `PageState` in pybind11 — work deleted again in Phases 4/6. | §11 Phase 1 bullets 1–2 |
| I8 | **Status mismatch.** Plan header: "The decision record was accepted on 2026-11-20". Ledger: "Master plan (under review, NOT yet approved for this fork)". U1–U5 post-date and override parts of the accepted record (D-K1, D-K8, D-N3, D-N4). → Mark D-K1, D-K8, D-N3, D-N4 as "re-opened by U1–U5". | plan line 3; LEDGER line 8 |
| I9 | **Baseline assumptions stale.** "PR #467 is assumed merged before Phase 1; nothing here asks it to change" — it is merged (`f906bc4`), and Phases 4 and 7 do change it. Minor. | §11 preamble |
| I10 | **Concept count.** "There are eight public concepts" but the C ABI handle list has ten families (adds `source`, `run`, `buffer`), and `Source`, `Run`, `PageResult`, `PageHandle`, `DocumentId` are public types in §4/§5. | §2 ¶1 vs §7 C ABI |
| I11 | **`Page::document()` type.** Declared `DocumentId document() const;` but commented "Document pages carry a document tag + generation" — two different identity types behind one return type. | §2 `Page` code |
| I12 | **Default mismatch.** `DataOptions.include_image_bytes = true` while `DecodeOptions.keep_image_bytes = false`; intended ("only if held"), but the presence semantics ("not held / held but not included / included but empty", §8) should state the result for this default combination. | §3 structs, §8 |
| I13 | **Python floor never implemented.** D-N15 "Python floor 3.11 confirmed"; `pyproject.toml` `requires-python = ">=3.10"`; no phase changes it. | D-N15, §11 |
| I14 | **O3 timing vs U4.** O3 "Before Phase 4"; under U4 the first nanobind module comes much earlier, so O3 (and the 3.11 vs 3.12 stable-ABI tension) must be decided earlier. | §13 O3 |
| I15 | **O4 vs Phase 2.** Phase 2 builds and tests a C ABI artifact (including on Windows CI) while O4 (MinGW vs MSVC) is "Before Phase 5". Either Phase 2 is Linux/macOS-only for the C ABI, or O4 moves forward. | §11 Phase 2, §13 O4 |
| I16 | **Phase 0 "behavior contract" has no home and no format.** It is the only artifact that could serve as the uniform API spec (U1) but is defined as "from code" (describes today). | §11 Phase 0 |
| I17 | **"Phases 0–6 are the parse/render core"** but Phase 4 contains the editor rebase. | §11 preamble vs Phase 4 |
| I18 | **D-N5 JSON specs in every language** vs U1/U2: JSON is fine as a C-ABI wire format but should not be the Python/C++/Rust input shape. | D-N5, §8 |

**Undefined terms** (used normatively, never defined): `Geometry`, `ContentMask`, `DecodeTuning` (fields only gestured
at), `TextMode` beyond PLAIN/LAYOUT, `RenderConfig` fields (`scale | canvas`, `crop`, paint options), `PageResult`,
`Run` (as a type), `MissingContent` (error category or type?), `Lines`/`Rects`, `PageHandle`, `sink`,
`output_options`, "stable page timings" vs "expert accessor", "schema views" (§10), "`PageData` views" (Python),
"vertical slice" content beyond §11 Phase 0's list, `STALE_HANDLE` vs `stale_handle` (casing of error categories).

**Open decisions that block early phases** (§13 and implicit):
- O5 (shape/instruction storage sharing) is decided *in* Phase 1 and shapes `PageState` — fine, but it must be the
  first design task of that phase, not an outcome.
- O1 (shapes opt-out) is "Phase 0 measurement → Phase 3", but `page.fbs` presence fields and `DecodeOptions` are
  touched in Phase 2's slice; acceptable only because the slice is explicitly unfrozen.
- O3 and O4 move forward under U4/U5 (I14, I15).
- **Implicit, not listed in §13 but blocking:** the U1 layering (Python over C++ vs over C ABI), the U2 Docling
  strategy (duck-typed native types vs docling-core protocol vs Docling-side change), the U5 names, and the U3
  scope (delete the threaded `SegmentedPdfPage` path before or after its replacement).

---

## 3. Feasibility notes from code (only what bears on sequencing)

- The editor is already decoupled from the legacy parser (`docling_editor.h` includes only `docling_resources.h`
  from `src/pybind/`), so deleting `DoclingPdfParser`/`PdfDocument`/`docling_parser.h` does not touch editing.
- The orchestration core is "almost" Python-free: pybind11 appears in `docling_threaded_base.h` (GIL header,
  `pybind11::object` byte input) and in `docling_resources.h`; the C++ cancellation test embeds Python. A
  Python-free core library target is a small, self-contained first engineering step and unblocks nanobind, the C ABI
  and the rename of the CMake targets.
- Python package size: `pdf_parser.py` 2,085 lines (legacy + threaded + pydantic models), `_pdf_document.py` 1,905,
  `pdf_editor.py` 1,034, compat/password/output/images ~1,100. Native binding code: `app/pybind_parse.cpp` 1,593,
  `edit_bindings.h` 1,034. A 1:1 port of these to nanobind would be mostly discarded later; better to build the new
  nanobind module beside the old one and delete the old one at parity.
- ~41 test/script files use `DoclingPdfParser`; ~34 use `DoclingThreadedPdfParser`. Groundtruth is
  `SegmentedPdfPage` JSON, so the regression suite currently needs docling-core.

---

## 4. Proposed re-sequenced steps (respecting U1–U6)

Each step is one reviewable unit (one PR, independent second review per the ledger protocol). "Exit" is the
acceptance evidence.

| Step | Goal | Scope | Exit criterion |
|---|---|---|---|
| **S1 Decisions & plan rev 3** | Resolve the blocking decisions (§5) and amend the plan. | Plan text only: re-open D-K1/D-K8/D-N3/D-N4; add U1 "one API spec", U2 transport rule, U3 order, U5 names. | Rev-3 plan approved by the user; ledger records decisions. |
| **S2 Public API spec** | Single source of truth for the uniform surface (U1). | Spec doc (or IDL) for `Parser`/`Run`/`Page`/`Document`/`DocumentInfo`/`Image`/`EncodedImage`/`RenderContext`/`Source`, errors, numbering, lifetimes, content views (names matching the chosen Docling strategy), permitted per-language idioms. | Reviewed spec; every §9 retained capability mapped to a spec member. |
| **S3 Golden capture** | Keep oracles before deleting anything (U3 safety). | Script on `2c1d106` that records threaded-parser output, `get_annotations`, editor `extract_text`/`render_page` outputs and §9 capability outputs into a versioned golden set. | Goldens reproducible bit-for-bit from the script. |
| **S4 Delete the non-threaded facade** | U3 part 1. | Remove `DoclingPdfParser`, `PdfDocument`, `docling_parser.h` + bindings, deprecated config fields, `has_tasks`/`get_task`, `do_thread_safe`; port ~41 tests to the threaded API; rewrite or drop `visualize.py`. | Full test suite green; existing groundtruth unchanged; no legacy symbol left (grep). |
| **S5 Rename to docling-pdf** | U5, once, on the smaller tree. | PyPI name, import package, native module name, CMake project/targets, resource lookup, error strings, CI/wheel config, README. | Wheel `docling_pdf-*.whl` builds and imports; grep finds `docling_parse` only in changelog/attribution. |
| **S6 Python-free core target** | D-N10 + U4 prerequisite. | Move orchestration/editor out of `src/pybind/`; remove `pybind11::object` input, GIL code, Python resource import (D-N14 library-relative assets + env override); pybind11 becomes optional in CMake; locale step 1 + lint. | Core lib and C++ tests build and pass with no Python found by CMake. |
| **S7 Worker containment** | D-R7. | Wrap worker entry; `FATAL` terminal state. | C++ test: throwing worker → `FATAL`, no `terminate`. |
| **S8 `PageState` + finalization (Parser path)** | D-N1, §6 for workers; `RenderContext`. | Shared pipeline, O5 decided first, closure audit items 1–4. | ASan/UBSan test: decode → destroy parser/source → render + queries equal pre-destroy; RSS vs Phase-0 numbers. |
| **S9 `PageState` for the Document path** | D-N2 + mutation safety. | Editor page reads through the same pipeline. | Mutation test (§6 item 5) green; `doc.page(n) == parser page` on unedited docs. |
| **S10 C++ SDK** | U1 surface in C++. | Public C++ classes implementing the S2 spec over the core (Parser, Page, Document, DocumentInfo native struct). | C++ conformance tests vs S3 goldens. |
| **S11 nanobind Python module** | U4 + U2. | New `docling_pdf._native` binding the S10 classes 1:1; zero-copy content views over `PageState` (no FlatBuffer, no pydantic); GIL release; O3 decided. Old pybind11 module frozen. | Same conformance tests in Python; materialization-ladder benchmark beats the Phase-0 replay; no per-page serialization in a profile. |
| **S12 Remove the old Python path** | U3 part 2, U2, U4 end state. | Delete pybind11 module, `segmented_page_from_decoder`, `ContentLevel`, old `PageParseResult`, `PdfEditor` (or alias to `Document`); convert groundtruth or keep docling-core test-only. | `pyproject.toml` has no `docling-core`/`pydantic`/`pybind11` runtime/build deps; suite green. |
| **S13 Docling migration** | U2 consumer side. | Docling backend on `docling_pdf` without constructing `SegmentedPdfPage` (strategy from S1); docling-core/Docling interface change if chosen. | Docling tests and equivalence on the pinned corpus; profile shows no `SegmentedPdfPage` construction. |
| **S14 Persistence** | D-K6. | `page.fbs`, `data()`/`from_data()` (off the hot path), `document.fbs` or typed `DocumentInfo`, outline merge. | Round-trip gate of §12. |
| **S15 C ABI + Rust** | Other languages. | C ABI as sys layer over S10; editor and parser families together; typed specs in Rust, JSON only on the wire if kept; O4 decided. | Same conformance suite in Rust; symbol-export and Windows runtime checks. |
| **S16 Editor semantics native** | C16 items. | Passwords (O6), output sink + safe replace, image import contract, typed specs (O7). | Editor conformance of §12 in C++/Python/Rust. |
| **S17 Locale step 3, packaging, release** | D-N11, §10. | Remove `setlocale`, wheels matrix, stable ABI, Windows MSVC. | Comma-locale test from C host; reproducible artifacts. |

Notes: S4 and S5 are mechanical and can be merged if the user prefers one churn step; S8 is the largest and may need
splitting (audit/measurement first, code second); S16 may run in parallel with S14/S15.

**Plan amendments this implies:** move nanobind to S11 (before any C ABI) and delete the "Phase 1 keeps
`PageParseResult` working through pybind11" bullet; make the C ABI an FFI layer over the C++ SDK rather than the
C++ SDK a wrapper over the C ABI (reverses D-K8's direction — user decision); move legacy deletion to S4/S12; ship
`Document` in C++/Python together (S10/S11), not in Phase 7; drop "pydantic views" from §8; add the rename to §7,
§10 and every crate/package name.

---

## 5. Decisions the user must make

1. **U1 layering:** Python (nanobind) binds the C++ SDK classes directly, with the C ABI as an FFI layer for
   Rust/Java/C (recommended: enables zero-copy views, one surface by construction) — or Python over the C ABI as the
   plan implies.
2. **U1 editor surface:** `Document` is the only editing API in every language; `PdfEditor` removed or a deprecated
   alias; `PdfReader`/`PdfWriter` pypdf adapters kept as an optional submodule, or dropped.
3. **U2 Docling strategy:** (a) native types that duck-type `SegmentedPdfPage` field names/methods (re-opens D-K1),
   (b) a docling-core protocol/ABC that both pydantic and native types satisfy, or (c) Docling changes its page
   backend interface to the new `Page` API. Each implies changes in docling(-core) outside this repo.
4. **U2 transport:** FlatBuffers only for persistence (recommended) vs. as the Python content transport (plan).
5. **U3 scope and timing:** delete the non-threaded facade now (S4) — and whether the threaded `SegmentedPdfPage`
   path may also go before its replacement exists (leaving the fork without a Python page API for a while).
6. **Regression oracle:** keep docling-core as a test-only dependency until groundtruth is converted, or convert
   groundtruth in S12.
7. **U5 names:** PyPI/import/native module, C prefix, header, CMake package, C++ namespace, crate names, env var,
   version scheme, repository/organization, Docling extra name.
8. **Python floor / wheel ABI (O3):** 3.11 floor with a stable-ABI build for 3.12+ — now needed by S11, not Phase 4.
9. **Windows toolchain (O4):** needed by whichever step first ships a Windows native artifact outside a wheel.
