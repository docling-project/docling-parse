# Step 0b: validation of the external review of plan rev 3

- **Validated:** `docs/plans/review/step0b-rev3-external-review.md` (Codex; verdict **APPROVE WITH CHANGES**).
- **Plan under review:** `docs/plans/standalone-multilanguage-bindings.md`, rev 3 (committed in `72c8eb9`). Its SHA-256 `762991e6…786dc` matches the hash the review recorded.
- **Repo state:** `main` at `42c887f`. Since `72c8eb9` only `LEDGER.md` changed, adding L11 and Q13. `git diff 2c1d106 HEAD -- src app docling_parse tests CMakeLists.txt` is empty, so the implementation is still the fork baseline.
- **Inputs:** `LEDGER.md`, with directives U1–U9 (U8 amended by L10), decisions L1–L11 (L2 superseded by L6), Q13 answered "RHEL 10 only", accepted changes R1–R7 and M1, and the rejected over-engineered items. Also the review prompt, rev 2, the step0-A…F reports and the Step 0 validation.
- **External sources:** Docling `4c0a96de` (shallow clone into `$TMPDIR`, read only, never run). The package listings of CentOS Stream 10 (`mirror.stream.centos.org/10-stream/{AppStream,CRB}`) and EPEL 10 (`dl.fedoraproject.org/pub/epel/10/Everything`), read on 2026-11-25.
- **Method:** every claim was re-checked at HEAD; neither the reviewer nor the plan was taken on trust. No build, no test run, no deletion rehearsal.

Classification key:

| Class | Meaning |
|---|---|
| LEGITIMATE | correct and important; rev 3 must change |
| LEGITIMATE-MINOR | correct and cheap to apply |
| OVER-CAUTIOUS / OVERENGINEERED | costs more than it gains |
| WRONG | contradicted by evidence |
| NOISE | correct, but needs no action (confirmations, or already in the plan) |

Items that only repeat another finding are merged into that finding's row.

## 1. Verdict on the review

**The verdict is justified.** Rev 3 is implementable. The two P1 findings that block step 1a are real:

- F1: the plan deletes a helper that is still called.
- F2: the plan contradicts L11 and the shim has live callers.

The other three P1 findings are real sequencing errors in later steps (F3, F4, F5). They do not affect 1a, but they are cheap to fix in the same rev 3 edit batch.

The review contains no WRONG claim. One sub-recommendation is over-cautious: keeping `build_rhel.sh` (F2b). The review did not notice two facts that make L11 harder than "keep the option":

- Blend2D is packaged in neither RHEL 10 nor EPEL 10 (V2).
- RHEL 10 ships qpdf 11.8.0, while the bundled build uses 12.4.2 (V2).

It also missed a stale Docling claim in rev 3 (V3).

**Counts over 39 review items:** 5 LEGITIMATE, 15 LEGITIMATE-MINOR, 1 OVER-CAUTIOUS, 0 WRONG, 18 NOISE. In addition, this validation found 7 items of its own (V1–V7).

## 2. Item-by-item classification

### 2.1 Findings

| ID | Claim | Class | Evidence (verified) | Action | Blocks 1a |
|---|---|---|---|---|---|
| F1 | §12.1 deletes `get_thread_safe_page_buffer`, which the retained threaded factory still calls. | **LEGITIMATE** | `src/parse/pdf_decoders/document.h:100` (declaration), `:418` (definition), `:551` (called from `make_thread_safe_page_decoder`, `:545`). The factory is called at `docling_threaded_parser.h:62`, `docling_threaded_renderer.h:120` and `app/run_scaling.cpp:940`. E's claim of no callers (`step0-E-legacy-inventory.md:163,165`) looked only outside `document.h`. | Remove it from §12.1. Note E §4.2 as corrected in Appendix A. | **yes** |
| F2 | §12.1 deletes `USE_SYSTEM_DEPS`, `qpdf_compat.h` and `build_rhel.sh`, which contradicts L11. The shim also has live includers. | **LEGITIMATE** | L11/Q13 in `LEDGER.md:38,118-121`. The option is used at `CMakeLists.txt:118-129` and `local_build.py:94,103`, and in the system branches of the 10 active `cmake/extlib_*.cmake` files (`qpdf_v11` is dead, A7). There are 5 retained includers of `qpdf_compat.h` (`stream_decoder.h:15`, `annots.h:14`, `stream_filters.h:42`, `page_font.h:10`, `page_xobject_image.h:14`). There are 12 live `to_shared_ptr(` calls in `src/`, also used transitively by `pdf_decoders/stream.h:1264`. On qpdf 11 and later the shim is a passthrough (`qpdf_compat.h:17-19`), and RHEL 10 has qpdf 11.8.0 (V2). Merged here: the audit row "L11/Q13 not applied", judgment J3b "reject `USE_SYSTEM_DEPS` deletion", and open-question row "L11/Q13 before 1a". | See E2 in §3. | **yes** |
| F2b | Sub-recommendation: "retain or update the RHEL build script until its replacement is specified." | **OVER-CAUTIOUS** | `.github/scripts/build_rhel.sh:14-17` builds on `centos:stream9` with EPEL 9 and copr `rhel-9-x86_64`, and installs the distro `qpdf-devel` (10.3.1 on EL9). It also uses `docling_parse` names (`:46-49`). The CI call is commented out (`rhel.yml`). After Q13 (no RHEL 9) and the shim's removal it cannot build, so keeping it is keeping dead code (U3). | Delete it in 1a together with the no-op job. Write the RHEL 10 job fresh in step 1c (E2). | yes (part of E2) |
| F3 | Dependency removal is in an impossible order. 1b calls docling-core "test-only", and 5a requires no import anywhere, but the runtime converter only goes in 5b. | **LEGITIMATE** | `docling_parse/pdf_parser.py:22-42` imports docling-core and pydantic at module load. `get_page()` builds `SegmentedPdfPage` (`:1585-1591`). `pyproject.toml:34-35` lists both as runtime deps. Test imports are at `tests/groundtruth_io.py:205` and `tests/test_regression_threaded_render.py:12-13`. Plan `:295,312,326,413,415` contradict each other. | E5. Before 1b; cheap, so apply now. | no |
| F4 | No green transition from the legacy result path to the new slices: 3a finalizes away the decoder, 4a deletes the machinery early, and 4e rebases the editor before 4f supplies its semantics. | **LEGITIMATE** | `PageParseResult.__init__` takes the decoder (`pdf_parser.py:1486-1492`), and the worker publishes it (`docling_threaded_parser.h:62-92`). The editor's Python-only semantics are password preparation (`_pdf_document.py:714-716`), caller-built PDF syntax for annotations (`:1709-1714`, which rev 3 §7.2 forbids at the ABI), and the safe path write (`:1890-1893`). Rev 3 rebases in 4e (`:409`) but moves the semantics native in 4f (`:411`). | E10. Before 3a. | no |
| F5 | §4 and §9.4 promise `std::span` and Rust slices over columns that may be strided. Text `{offsets, blob}` would need an arena. | **LEGITIMATE** | `page_cell.h:57-91` stores bools, doubles and `std::string` fields side by side, so successive `x0` values are `sizeof(page_cell)` apart. `std::span` and `&[T]` are unit-stride only ([Rust `from_raw_parts` safety](https://doc.rust-lang.org/std/slice/fn.from_raw_parts.html#safety)). `page_cell::text` is a separate `std::string` per cell. Merged here: J4's "decide stride before the Rust client" and the O8 row. | E12. Before 3b. | no |
| F6 | §9.3 `copy`/`deepcopy` returning `self` aliases the closable wrapper and contradicts C++ and Rust copy semantics. | LEGITIMATE-MINOR | Plan `:260` against `:93` (C++ copy retains) and `:264` (Rust `Clone` retains), and §3 rule 2 (per-wrapper `close()`). | E13. Before 3c. | no |
| F7 | O6 offers "bytes-only passwords outside Python", which is a Python-only capability and violates U1 and §3. | LEGITIMATE-MINOR | Plan `:443` against `:62` and `:200`. Today's candidates are in `_pdf_password.py:24-79` (SASLprep plus a legacy Latin-1/UTF-8 fallback). | E16. Before 4f. | no |
| F8 | The editor's raw-object inspection and modified-state reads are mapped nowhere, yet 4e promises the existing editor tests stay green. | LEGITIMATE-MINOR | `tests/test_unit_pdf_editor.py:2344-2368`, `:1627,1636`. `pdf_editor.py:130,182-194` reads `object_json` and `is_editing` (`edit_bindings.h:946-963`; id `0` = trailer, `-1` = catalog). F §3.2 lists them. Rev 3 has no `trailer`, `root_object`, `get_object` or `is_modified` anywhere. | E15. Before 4e. User decision D3 (keep or drop). | no |
| F9 | The `git grep` exit gates (1a, 2a) cannot pass without rewriting the retained plans and evidence. User docs should change with each removal. | LEGITIMATE-MINOR | `git grep get_thread_safe_page_buffer` already matches `.plans/completed/…findings.md:110` and `docs/plans/**`. `README.md:12-36` documents `visualize.py` and its images. | E3 (1a). E6 (1b). | **yes** (1a exit criterion) |

### 2.2 Decision-fidelity audit table and factual checks

| ID | Claim | Class | Evidence | Action | Blocks 1a |
|---|---|---|---|---|---|
| A1 | U1, L5, L7 and L10 (editor naming, pypdf exception) are applied. | NOISE | §§3, 7, 10. | — | no |
| A2 | U2, L3, R1 and R6/L9 are separated correctly. Only the timing is off (F3). | NOISE | merged into F3 | — | no |
| A3 | U3, L4, R2, R3 and R5 are applied. | NOISE | §12.1–12.2 | — | no |
| A4 | Keeping pybind11 during the transition is consistent with M1. | NOISE | §2 last line | — | no |
| A5 | U6, U7 and M1 order is largely right. | NOISE | §14 | — | no |
| A6a | `unload_pages` is a 1-based half-open range. | NOISE | True (`pdf_parser.py:1104-1114`), but rev 3 deletes the row's surface in 1b. | — | no |
| A6b | Row indices inside cell tables may stay 0-based; they are not page references. | LEGITIMATE-MINOR | U8 is about pages. Leaving it unstated invites drift between languages (U1). | E12 (add one sentence to §3 rule 1). | no |
| A7 | U9 and L6 order is right; the C test stays in 3b. | NOISE | — | — | no |
| A8 | R4 is applied without lease machinery. | NOISE | — | — | no |
| A9 | Deferred and rejected items are not reintroduced. | NOISE | §16; T34 | — | no |
| A10 | The ledger handoff (R9) is unfinished: stale master-plan line, L8 still "Q5 open", F missing from the index, no `review/bench/`. | LEGITIMATE-MINOR | `LEDGER.md:8-10` (says "rev 2"), `:42` ("Open (Q5)"), `:54` (rev 3 "Not committed", but it was committed in `72c8eb9`), `:80-97` (A–E only). `docs/plans/review/bench/` does not exist. The C and D sources still exist under `/tmp/<session>/scratchpad/{c_bench,bench,nb}` but will disappear. | E19. Copy the sources **now**. | no (but time-sensitive) |
| A12 | Appendix A is incomplete: T18 omits the four drafter deletions, T15/T20 milestones are wrong, T29 mixes proposed and established numbers, and R9 is missing. | LEGITIMATE-MINOR | Plan `:481,478,483,492` | E2, E5, E19 | no |
| B1 | §10 lines are correct; native editor is 0-based (`docling_editor.h:57`) and `render_page` 1-based (`:1142-1147`). | NOISE | verified | — | no |
| B2 | Docling's private shape call is at backend `:312` in `4c0a96de`. | NOISE | verified in the clone | — | no |
| B3 | The locale inventory is accurate; the guard must restore the caller's thread locale; a C++ test can run in 2d. | LEGITIMATE-MINOR | §13.3 puts the guard "at the C++/C ABI entry", but the C ABI arrives only in 3b. See V6. | E8. Before 2d. | no |
| B4 | §6/T31 "today copied twice" is overstated. | LEGITIMATE-MINOR | `docling_threaded_base.h:395-397`: `make_shared<std::string>(data.cast<std::string>())` moves the prvalue, so there is one native copy. A check here, `io.BytesIO(b).read() is b`, returns `True`. | E18 | no |
| B5 | `/MD` comes from forcing the Release configuration, not from an explicit runtime property. | LEGITIMATE-MINOR | `CMakeLists.txt:78-88` (comment and `CMAKE_CONFIGURATION_TYPES "Release"`); plan `:366` says "enforced". | E9. Before 2e. | no |

### 2.3 Judgments on the drafter's choices

| ID | Review verdict | Class | Evidence and reasoning | Action | Blocks 1a |
|---|---|---|---|---|---|
| J1 | Names beyond the three agreed ones, `_native`, `compat.pypdf`, `DOCLING_PDF_RESOURCES` and `0.1.0`: APPROVE. | NOISE (concur) | Conventional names, consistent with U5 and L10. | — | no |
| J2 | `DocumentInfo` through typed accessors: APPROVE. | NOISE (concur) | Follows L10 Q10 (persistence deferred). | — | no |
| J3a | Delete `visualize.py`: APPROVE, with README updated in 1b. | LEGITIMATE-MINOR | `README.md:12-36` | E6 | no |
| J3c | Delete `export_dclx.py`: APPROVE. | NOISE (concur) | Unreferenced; its only "reference" is its own usage line (`scripts/export_dclx.py:15`). | — | no |
| J3d | Delete `.plans/planned/`: APPROVE. | NOISE (concur) | Its content is carried by 2c. | — | no |
| J4 | Rust in 4a: APPROVE. | NOISE (concur) | The stride point is merged into F5. | — | no |
| J5 | Performance gates are provisional. Freeze the workload, timer scope, RGB conversion and RSS reference before adopting them. | LEGITIMATE-MINOR | Native timing excludes preload, while replay timing includes load and unload (`docs/performance_benchmarks/bo767/amd-…/index.md:75,119-121`). The published numbers are v7.26.0. | E11. Before 3a. | no |
| J6 | Splitting M1 into 1a–5c: APPROVE the outline. "3a baseline first" and "2a keeps pybind11" are already in rev 3 (`:395`, `:43`). | NOISE | — | — | no |

### 2.4 Open questions

| ID | Review recommendation | Class | Reasoning | Action | Blocks 1a |
|---|---|---|---|---|---|
| Q1 | O11 (by 2a): keep working CI; publish only to a configured destination; keep the 146 MB of PNGs for now; drop governance workflows that have no fork service. | LEGITIMATE-MINOR | Minimal scope for the rename. Moving the PNGs is unrelated work. | User confirms at 2a (D5). | no |
| Q2 | O5 is an engineering decision at 3a, not a user preference. | LEGITIMATE-MINOR | It follows from the closure and memory gates. | E11: relabel O5. | no |
| Q4 | O3/O9: prefer `nb::array_api`, and do not make NumPy a hard dependency just for the `a.sum()` exit test. | LEGITIMATE-MINOR | The 3c exit (`:399`) calls `a.sum()`, which presumes a NumPy array. | E14. Before 3c. | no |
| Q5 | O1, O10, O6 and O7 do not block cleanup. | NOISE (concur) | — | — | no |

### 2.5 Items found by this validation (not in the review)

| ID | Finding | Class | Evidence | Action | Blocks 1a |
|---|---|---|---|---|---|
| V1 | `build_rhel.sh` targets RHEL 9 and qpdf 10, and cannot be "retained" usefully (see F2b). | LEGITIMATE-MINOR | `build_rhel.sh:14-17,46-49`. Q13 rules out RHEL 9. | Delete it in 1a (E2). | yes |
| V2 | L11 cannot be met with today's all-or-nothing switch. RHEL 10 ships no Blend2D (and the renderer needs the pinned fork). json, utf8cpp, cxxopts and loguru exist only in EPEL 10. RHEL 10's qpdf is 11.8.0, while the bundled build uses v12.4.2. | LEGITIMATE | `extlib_blend2d.cmake:3-4` (`find_package(blend2d REQUIRED CONFIG)`), `extlib_qpdf_v12.cmake:22` (`v12.4.2`). CentOS Stream 10 AppStream/CRB has `qpdf-devel-11.8.0`, `libjpeg-turbo-devel-3.0.2`, `openjpeg2-devel-2.5.2`, `lcms2-devel-2.16`, `freetype-devel-2.13.2`, `zlib-ng-compat-devel`, `cmake-3.31.8`, `python3-devel-3.12`, `gcc-c++-14`; no `blend2d`. EPEL 10 has `json-devel-3.11.3`, `utf8cpp-devel-4.0.5`, `cxxopts-devel-3.3.1`, `loguru-devel`; no `blend2d`. Whether the code compiles against qpdf 11.8 is **unverified**. | E2 (step 1c). User decision D1. | no (1c) |
| V3 | Rev 3 says Docling drains with `has_tasks`/`get_task`. At `4c0a96de` it no longer does: `unload()` calls `cancel()` then `parser.unload()`. A and E read `48b9b8ce` (2026-11-17). | LEGITIMATE-MINOR | Docling `docling/backend/docling_parse_backend.py:455` (uses `iterate_results` only), `:463-471`. Keeping the methods until 4a is still right, because `iterate_results` uses them (`pdf_parser.py:2059-2063`). | E7 | no |
| V4 | The README documents CLI apps that 1a deletes, and links `docs/legacy/`, which A10 deletes. | LEGITIMATE-MINOR | `README.md:329`, `:340-358` (`./parse.exe -h`) | E3 | yes |
| V5 | The §12.1 CMake range `CMakeLists.txt:182-187` covers only the `add_executable` lines. The app targets span six blocks. | LEGITIMATE-MINOR | `CMakeLists.txt:182-212` | E4 | no (the build gate catches it) |
| V6 | 2d deletes the Python `setlocale`, but editor calls, `load` and page count run synchronously on the caller's thread, not in a worker. A guard only "at worker entry and the C ABI" (which does not exist until 3b) would let those paths regress under a comma locale. | LEGITIMATE-MINOR | §13.3 `:373`. Editor methods run under the pybind call (`docling_editor.h`). QPDF `atof` is used in the editor path (`page_ops.h:206`). | E8 | no |
| V7 | §13.2 says "bundled third-party symbols stay hidden", and the 5c artifact checks assume bundled libraries. Under L11 the system build links shared system libraries. | LEGITIMATE-MINOR | Plan `:369,417` | E17 | no |

## 3. Consolidated rev 3 edits (including L11 / Q13)

### Must land before step 1a

- **E1 (F1).** §12.1: remove `get_thread_safe_page_buffer` from the deletion list; it stays with `make_thread_safe_page_decoder`. In Appendix A, note that E §4.2's "no callers" was wrong.
- **E2 (F2, F2b, V1, V2; L11, Q13).**
  - §12.1, replacing the item "`USE_SYSTEM_DEPS`, `qpdf_compat.h` and `build_rhel.sh` (E D4)":
    - Keep `USE_SYSTEM_DEPS` and every system branch.
    - Delete `src/parse/qpdf/qpdf_compat.h` in the same commit as its 5 includes and the unwrapping of every `to_shared_ptr(expr)` to `expr`. The calls are at `stream_decoder.h:262`, `annots.h:87`, `stream_filters.h:165`, `page_font.h:1842`, `pdf_decoders/stream.h:1264` and `page_xobject_image.h:57,535,687,1039,1052,1127,1141`; `app/page_images.cpp` is deleted anyway.
    - Delete `rhel.yml` with its `ci.yml` job (A8) and the RHEL 9 `build_rhel.sh`.
  - New §13.4 "System-library build (L11, Q13)":
    - Target RHEL 10 only. Libraries come from the system where RHEL 10 ships them (qpdf ≥ 11.8, libjpeg-turbo, openjpeg2, lcms2, freetype, zlib) and are bundled otherwise (Blend2D with asmjit, pdfium_jbig2; the rest per D1).
    - Floors come from the RHEL 10 packages.
    - Render byte-comparison is skipped as `tests/rendering_regression.py:160` already does.
  - New **step 1c, "RHEL 10 system-library build"**, after 1b and before 2a:
    - Scope: make the switch per-dependency as D1 decides; add a CI job on CentOS Stream 10 or UBI 10 that builds the wheel with `USE_SYSTEM_DEPS=ON`, runs the unit tests and the parse regression, and checks that the shared system libraries are linked.
    - Exit: the job is green and required.
  - Appendix A: T18 marks `USE_SYSTEM_DEPS` deletion "superseded by L11". Add a new entry T35 for L11/Q13. The header's inputs become L1–L11 plus Q13.
- **E3 (F9, V4).** 1a exit:
  - Scope the `git grep` gate to live source, build, packaging, tests, scripts and CI.
  - Exclude `docs/plans/**`, `.plans/completed/**` and the changelog.
  - 1a also removes the README's `parse.exe` section (`README.md:340-358`) and its `docs/legacy` link (`:329`).
  - Apply the same scoping to 2a's "`docling_parse` survives only in changelog/attribution".

### Same edit batch, needed before their step (cheap; avoids another rev)

- **E4 (V5).** §12.1: the CMake range becomes `CMakeLists.txt:182-212`.
- **E5 (F3, A12).**
  - §11, §12.2, §12.3 and §14: docling-core and pydantic stay **runtime** dependencies until 5b.
  - 5a ports the oracle and comparator mechanically and removes the *test* imports, proving equivalence with the old comparator.
  - The repository-wide no-`docling_core` gate and the runtime and build dependency removal move to the 5b exit. §1 states the dependency-free state as the end state.
  - Fix T15 and T20 to match.
- **E6 (J3a, F9).** §12.2: deleting `visualize.py` and `docs/visualisations/` in 1b includes removing `README.md:12-36`.
- **E7 (V3).** §11 migration notes and §12.2: Docling at `4c0a96de` uses `iterate_results`, `cancel` and `unload`, and no longer drains. Keep `has_tasks`/`get_task` until 4a because `iterate_results` uses them. The Docling migration is `iterate_results` → `Run`.
- **E8 (B3, V6).** §13.3 and 2d:
  - Install the per-thread C-locale guard at every native entry that parses on the caller's thread (editor methods, `load`, page count) as well as at worker entry. The guard restores the caller's thread locale on exit; the C ABI inherits it in 3b.
  - The 2d gate is a C++ test of the core plus a Python editor test under a comma locale, after `setlocale` is gone.
- **E9 (B5).** §13.2: "`/MD` via the forced Release configuration (`CMakeLists.txt:78-88`); verify the flags in 2e."
- **E10 (F4).** §14 preamble, as a migration rule:
  - New slices are added alongside the legacy path, and the legacy result contract stays intact.
  - Callers and tests move when their capability lands, and an old entry point is deleted only after its last caller moves. 3a's worker finalization must not remove the decoder the pybind11 `PageParseResult` still consumes.
  - 4a adds `Parser`/`Run`, but deletes the old iteration machinery only once the page, render and info tests have moved (by 4d).
  - 4e switches each Python editor operation only together with the §7.2 semantics it needs. Annotation syntax in particular has no ABI path before typed or JSON specs exist, so the full Python rebase completes in 4f.
- **E11 (J5, Q2).** 3a:
  - Freeze the comparison: the same pages, eager render, cell and shape consumption, queue bound, timer scope, and a stated decision on the RGB conversion (`run_performance_benchmarking_with_docling_settings.py:1057`).
  - Record the RSS reference before touching the legacy path.
  - O5 becomes an engineering decision at 3a.
- **E12 (F5, A6b).**
  - §4, §9.2 and §9.4: the SDKs expose an owning indexed and iterable column view that honours `stride`. A contiguous `std::span` or `&[T]` is offered only when the descriptor is contiguous.
  - If the text arena is deferred, text crosses as a bulk table of borrowed `{ptr, len}` spans.
  - The conformance fixture includes a multi-row, non-unit-stride column.
  - §3 rule 1: non-page indices (table rows) are 0-based in every language.
- **E13 (F6).** §9.3: a copy of an immutable `Page` or view gives a new wrapper that retains the same handle and has its own close state. `Parser`, `Run` and `PdfEditor` reject `copy`/`deepcopy`.
- **E14 (Q4).** The 3c exit test reads the column through the buffer protocol, or through NumPy as a test-only dependency, not `a.sum()` on a hard NumPy dependency.
- **E15 (F8).** §7.1, §9.1 and §12.4: add bounded raw-object inspection (`object_json`; trailer and catalog as named calls, not `0`/`-1` sentinels) and `is_modified` to the `PdfEditor` contract and the 4e test port. This is subject to D3.
- **E16 (F7).** O6 becomes "one native preparation implementation with today's candidates (recommended), or bytes-only in *every* SDK, which would replace §7.2". There must be no Python-only path.
- **E17 (V7).** §13.2 and 5c: symbol hiding and bundled-library checks apply to the bundled build; 5c also builds the system-library variant.
- **E18 (B4).** §6/T31: "today one native copy (`docling_threaded_base.h:395-397`), plus a stream-dependent Python read; target: exactly one copy."
- **E19 (A10, A12).** This is ledger and handoff work, not a plan edit:
  - Fix `LEDGER.md:8-10` (master plan = rev 3, committed in `72c8eb9`), L8's "Q5 open", the 0b step-log row, the synthesis item-4 attribution and the missing F index entry.
  - Copy the C and D benchmark sources from the scratchpad into `docs/plans/review/bench/` now.
  - Appendix A: add an R9 entry, and in T29 separate the proposed thresholds from the established baseline.

## 4. Decisions only the user can make

| # | Decision | Facts | Recommendation | Needed by |
|---|---|---|---|---|
| D1 | What counts as "a system library is available" for the RHEL 10 build (L11)? | RHEL 10 (BaseOS, AppStream, CRB) ships qpdf 11.8.0, libjpeg-turbo 3.0.2, openjpeg2 2.5.2, lcms2 2.16, freetype 2.13.2 and zlib-ng. json, utf8cpp, cxxopts and loguru are only in EPEL 10. Blend2D is in neither, and the renderer groundtruth needs the pinned fork. | **RHEL 10 repositories only.** Make the switch per-dependency: use the system copy where RHEL ships one, bundle otherwise (always Blend2D/asmjit and jbig2). Confirm with the RHEL AI packagers whether EPEL counts. | step 1c |
| D2 | Where the real RHEL 10 job lands. | Today system builds have zero CI coverage. 1a only deletes code. 2a and 2b restructure CMake. | **New step 1c** after 1b, before the rename and 2b. Alternative: fold it into 2a. Not inside 1a. | before 2a |
| D3 | Keep `PdfEditor` raw-object inspection (`trailer`, `root_object`, `get_object`, `is_modified`)? | The capability is already implemented natively and tested (`test_unit_pdf_editor.py:2344-2368`). No decision removed it. | **Keep** (E15). Dropping it would be a scope cut that needs explicit test removal. | before 4e |
| D4 | O6 password contract. | See F7. | **One native SASLprep implementation** with today's candidates. | before 4f |
| D5 | O11 governance workflows and PNGs. | See Q1. | Accept the review's recommendation. | before 2a |

Nothing else blocks step 1a once E1–E3 are applied.

Not checked: nothing was built or run. In particular, it is unverified whether the code compiles against qpdf 11.8 (it builds today against the bundled 12.4.2), and the to_shared_ptr unwrapping was not rehearsed. Package versions are from the CentOS Stream 10 and EPEL 10 mirrors, which RHEL 10 point releases follow closely but not exactly.
