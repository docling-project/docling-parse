# docling-pdf audit — master report through step 5b

**Scope:** docling-parse v7.28.0 (`2c1d106`) → docling-pdf `f8ff92f` (steps 1a–5b). **Date:** 2026-12-08.
**Platform:** every run in both audit sets was on Apple Silicon (macOS arm64). Neither set changed a tracked file.

Two independent audit sets exist. Set A ran in the host conversation as five agents. Set B ("through-5b") ran in a
separate session. This report merges them. Where they conflict, §3.3 resolves the conflict or marks it open.

| Report | What it ran | What it only read |
|---|---|---|
| **A1** [Runtime evidence][A1] | The PyPI 7.28.0 wheel and HEAD, built for the same CPython 3.15, ran in one process. Differential parity on 4,686 regression pages and 1,779 bo767 pages. Throughput: old Python, new Python and a new C++ SDK client at 1–12 threads on 3,683 bo767 pages. The Docling-model adapter and the crop pattern | Docling's backend, to derive the workload |
| **A2** [Core and test integrity][A2] | A field-by-field check of 65 converted reference pages against the old docling-core references. One `/Rotate` probe | The engine diff and its attribution to commits and ledger decisions; test and reference history |
| **A3** [Legacy, one way, code delta][A3] | Nothing (greps and line counts) | The whole tree, for leftovers, duplications and size |
| **A4** [Bindings, PdfEditor, Docling fit][A4] | Light Python probes; a micro-measurement of adapter object counts | The four bindings, the spec and Docling's consumers |
| **A5** [Decisions, hardening, AGENTS.md][A5] | Capped hostile-input probes, a password probe, a 1,000-iteration load loop with bisection | The ledger decisions and backlog; Docling's `AGENTS.md` |
| **B0** [Through-5b summary][B0] | — | The summary of B1–B3 |
| **B1** [Output][B1] | Collection of the tracked tests from a clean archive of HEAD. SHA-256 match of 8,111 reference pairs. Parity of the 7.28.0 wheel against HEAD on 1,021 pages (CPython 3.12, 4 workers, scale 2) | The engine diff and the assertion changes |
| **B2** [Performance][B2] | 2,387 pages from 25 bo767 PDFs: old Python, new Python and C++ at 1 and 12 threads. A crop probe. A Docling text-projection probe | Earlier step measurements |
| **B3** [Bindings and editor][B3] | C11, C++20, Rust and Python 3.15 clients on fixtures. Editor probes (`Source`, copy, concurrent edit, NUL path, password, metadata) | The spec and the editor layers |

## 1. Verdict

- **The port met its goal.** The engine algorithms are unchanged, and output equals 7.28.0 exactly on every page
  either set checked. At 12 threads, Python is 1.6–2.3× faster than 7.28.0, matches C++, and uses 40–60% less peak memory.
- **It is not ready for the ABI freeze.** The Python editor is a second API with real bugs. The editor is 41% of the
  ABI and has no known user. Hostile PDFs crash the process or exhaust memory, as in 7.28.0. The clean CI and install
  paths fail. Nothing has run on x86-64.
- **The gain only reaches Docling if Docling stops rebuilding per-cell pydantic pages.**

## 2. Agreement and conflict

### 2.1 Both sets reach these findings (high confidence)

| Finding | Set A | Set B |
|---|---|---|
| The parsing and painting algorithms carried over; the kept engine changes serve the port (finalization, worker containment, locale, qpdf-11 outline, font init) | [A2 §1][A2-1] | [B1 core][B1-core] |
| Output through public clients equals 7.28.0 exactly | [A1 §2.2][A1-22]: 6,465 pages; scale 1, scale 2 and crop | [B1 output][B1-refs]: 1,021 pages; scale 2 |
| The reference conversion is lossless and nothing was regenerated | [A2 §3.4][A2-34]: 65 pages field by field | [B1][B1-refs]: 8,111 pairs, 1,021 pages field by field |
| The inherited comparators (whitespace, URI normalisation, 1% geometry, PNG tolerance) are looser than exact, so a green suite alone does not prove letter- or pixel-identity | [A1 §2.1][A1-21] | [B1][B1-refs] |
| L114 (integer bookmark destinations) is the one approved output change both would have deferred; the corpus has 0 cases | [A2 §4.1][A2-41] | [B0 engine][B0-engine] |
| The legacy runtime is gone; the one shipped private render export (L158) should leave the installed API | [A3 §1.2][A3-12] | [B1 cleanup][B1-cleanup] |
| Dead code remains: `annotations()` (B59), the fake `max_num_*` caps (B32), the unreached threaded renderer, B26 | [A2 §2][A2-2] | [B1 cleanup][B1-cleanup] |
| New Python runs as fast as C++; 7.28.0's Python consumer was the bottleneck | [A1 §3.6][A1-36] | [B2 fresh][B2-fresh] |
| A naive per-crop render is 2–4× slower; render once per scale and slice | [A1 §3.7][A1-37] | [B2 crops][B2-crops] |
| A backend-only swap still builds mutable `SegmentedPdfPage`, so the cost moves into Docling | [A1 §4][A1-4], [A4 §4.2][A4-42] | [B0 Docling][B0-docling] |
| There are two Python editors (~2.8k lines in the v7 shape, with their own error family) | [A3 §2.1][A3-21], [A4 §3][A4-36] | [B3 v1][B3-v1] |
| A text password opens a file in `PdfEditor` and fails in `Parser` (same `ﬁ` probe in both sets) | [A5 §3.4][A5-34] | [B3 v1][B3-v1] |
| The editor is about 41% of the C ABI | [A4 §3.2][A4-32] | [B3 editor][B3-editor] |
| The ≥3.11 floor conflicts with Docling's 3.10 | [A4 §4.3][A4-43] | [B0 AGENTS][B0-agents] |
| There was no fuzzing, no leak checks and no sanitizer job, and CI has never run | [A5 §3.1][A5-31] | [B2 hardening][B2-hardening] |
| There are no limits in bytes or pixels on hostile input; the queue is bounded only by count | [A5 §3.3][A5-33] | [B0 AGENTS][B0-agents] |

### 2.2 Only one set found these

**Only set A:**
- **Crash:** a 640-byte PDF whose form draws itself overflows the stack and kills the process. So do form cycles
  and deep nesting. 7.28.0 crashes the same way. [A5 §3.4][A5-34]
- **Memory exhaustion:** files of 0.5–1.2 MB cost 1.5–5.5 GB for one page (flate stream, huge page box, huge
  image). [A5 §3.4][A5-34]
- **Memory growth:** about 41 KiB per load in the eager-render path and about 69 KiB per editor cycle. A leak
  checker must still tell leaks from caches that never shrink. [A5 §3.4.1][A5-341]
- **API gaps:**
  - Page errors are always "unknown".
  - No language exposes the library version.
  - `dpdf_run_next` returns OK together with an error object.
  - A `sys.maxsize` range end raises `TypeError`.

  [A4 §2][A4-2]
- **Feature loss:** no decoded picture pixels (B35). [A1 §2.3][A1-23]
- **Field-exact adapter cost:** 1.2 ms per page, giving 514 parse and 327 render pages/s at 12
  threads. [A1 §4][A1-4]
- **Upstream has moved on:** 11 commits since the fork, including the `/ToUnicode` crash fix #505 and inherited
  `/Rotate`/`/CropBox` #510, plus a new reference dataset. [A5 §5][A5-5]
- **Licences:** the wheel lacks third-party licence notices, and `LICENSE` has a placeholder line. [A5 §5][A5-5]
- **No backup:** 625 commits are not pushed anywhere. [A5 §5][A5-5]
- **Host decisions that were the user's**, and the host prompt's "do not touch the parser/renderer split",
  which was the host's widening of L60 A5. [A5 §1.3][A5-13]
- **Coverage gaps:** `shape_lines` clipping and curve exclusion are no longer tested, and the Windows
  render-worker exit guard (#357) was not ported. [A2 §3.3][A2-33]
- **Memory release every 128 pages (B57)** made no measurable difference on macOS. [A1 §3][A1-3]

**Only set B:**
- **The regression jobs stop at collection on a fresh checkout,** because the converted manifest is absent.
  [B1 blockers][B1-blockers]
- **The native CI job runs all CTest entries but does not build `pdf_syntax` and `write_path`.** I checked this:
  `checks.yml:99` lists 10 targets, and `CMakeLists.txt:372,391` registers both tests. [B1 blockers][B1-blockers]
- **A standalone install cannot find its resources:** a C client returns `IO` when `lib/pdf_resources` is
  missing. [B0 release][B0-release]
- **The public Python editor rejects `dp.Source` at open and append.** I checked this: `_source_of`
  (`docling_pdf/_pdf_document.py:519`) has no `Source` branch. [B3 fix][B3-fix]
- **`copy.copy(editor).close()` closes the original.** [B3 fix][B3-fix]
- **A compat page handle can read the wrong page during a concurrent structural edit.** [B3 fix][B3-fix]
- **C++ `Source::from_file` truncates a path at an embedded NUL;** Rust and Python reject it. [B3 fix][B3-fix]
- **The editor's typed input structs make the "descriptors only" ABI rule stale;** they need a layout or size
  contract. [B3 v1][B3-v1]
- **Editing metadata is not atomic (B46, pre-existing):** a refused batch keeps its earlier writes.
  [B3 follow-up][B3-followup]
- **Docling probe:** Docling's model-free pipeline spent 54 of 87 ms materializing pages. A native projection built
  the same 769 text items in 50 ms. [B0 Docling][B0-docling]
- **One retained column pins the whole page storage,** render instructions included. [B2 optimise][B2-optim]
- **Image import gathers every Pillow frame** with no budget. [B3 follow-up][B3-followup]
- **Windows ARM64 blend modes (B2)** must be fixed or declared unsupported before Windows ARM64 is claimed. [B1 core][B1-core]

### 2.3 Disagreements and their resolution

| # | Topic | Set A | Set B | Resolution |
|---|---|---|---|---|
| 1 | Where the editor lives | Split it into its own package before the freeze ([A4 §3.6][A4-36]); the host's terminal report said "ship it, don't freeze it" | Keep one native implementation in this library. A parser-only flavour or a second library adds a matrix and fixes nothing. Require a named client before promising the long tail ([B3 editor][B3-editor]) | **B on the split, A and B together on the freeze.** Keep one native implementation here. Do not freeze the editor's long tail in ABI 1 without a named client. → D2 |
| 2 | `write_path.h` (503 lines; ACLs on three OSes) | Over-engineering ([A3 §4][A3-4]) | Keep: the user asked for it | **B.** L112 is your own answer (Q29), against the host's recommendation. This is not process drift, so it is off the decision list. Revisit only if you want ~0.7k lines less |
| 3 | Python floor | Keep 3.11; 3.10 reached end of life in October 2026 ([A4 §4.3][A4-43]) | Docling must support 3.10 or keep the old backend for it ([B0 AGENTS][B0-agents]) | **Both are workable.** It is Docling's support contract. → D8 |
| 4 | Render once and slice vs 7.28.0 | 1.4× slower than 7.28.0 (150 pages × 4 crops, scale 2 and 3) ([A1 §3.7][A1-37]) | 3.5× faster (1 page × 12 crops at scale 3) ([B2 crops][B2-crops]) | **Resolved by [6a §1](audit-6a-render-geometry-options.md#1-crop-rendering):** with Docling's real calls (1.49 OCR crops per page at scale 3), per-crop render is 2.2× slower than 7.28.0, and render once and slice is 1.08×. Each earlier probe was right only for its input → D12 |
| 5 | Threaded renderer and `run_scaling` | Delete both ([A3 §3.4][A3-34]) | Benchmark through the SDK; keep the internal trim probe while B57 is open ([B1 cleanup][B1-cleanup]) | **Order them:** measure B57 on Linux first (it needs the trim route), then delete |
| 6 | Outline blow-up B1 (380 KB → 2.1 GB) | Fix soon; Docling reads every outline ([A2 §4.2][A2-42]) | Platform hardening and performance ([B1 core][B1-core]) | **Inside the hostile-input limits (phase 2.3).** It is a memory-exhaustion case |
| 7 | Docling route | Lazy adapter first, docling-core protocols later ([A4 §4.4][A4-44]) | Native views for read-only consumers; mutable structures where they are used ([B0 Docling][B0-docling]) | **Not a conflict of facts.** B's probe makes route (c) cheaper than A assumed. → D9 |
| 8 | Counts that look different | Test functions 800 → 783; gross delta +47.7k/−22.6k excluding plans | Collected tests −96 (81 under L164); net +54,976 including plans | **Different units, consistent.** |
| 9 | Editor share of the ABI | 74 `dpdf_editor_*` | 82 of 198, including `dpdf_page_view_*` | **About 41%.** The header has 74 + 7 page-view functions by grep. Immaterial |
| 10 | `rendering_mode` and text direction | A2: never checked against the corpus; A1: compared them, identical | — | **Equality with 7.28.0 is proven by A1.** The regression comparator still does not check them, which is a test gap |
| 11 | Leaks | Linear growth measured ([A5 §3.4.1][A5-341]) | A leak check could not attach on macOS ([B2 hardening][B2-hardening]) | **Open.** Run a leak checker on Linux (phase 4.6) |

## 3. Findings by theme

**Core fidelity.**
- 27 engine change groups: 19 serve the port, 7 are planned deletions, and 2 are behaviour changes you approved
  (L114, L69 `/UserUnit`). No drift. [A2 §1][A2-1], [B1 core][B1-core]
- The memory goal holds. Three full per-page copies are gone, and qpdf and the decoder are freed before
  publication. [A2 §1.2][A2-12]
- No fix went against L42. [A2 §4.1][A2-41], [A5 §1.4][A5-14]

**Output parity.**
- Every class of difference is explained:
  - XMP whitespace (L87).
  - Raw link URIs (L141).
  - No decoded pictures (B35).
  - docling-core's 20 MB image cap on the old side.
  - `angle` renamed to `rotation`, with no user decision recorded.

  [A1 §2.2][A1-22]
- No reference was bent. [A2 §3.4][A2-34], [B1][B1-refs]

**Performance.**
- 12 threads, bo767: parse 387 → 800 pages/s, render 242 → 389 pages/s. New Python is within 1% of
  C++. [A1 §3.5][A1-35]
- B's slice gives 2.26× and 1.68×. [B2 fresh][B2-fresh]
- At 1 thread all clients are equal, so the gain is the removed per-page object building, not threading.
  [A1 §3.6][A1-36]
- No earlier step made this comparison. [A1 §6][A1-6], [B2 measured][B2-measured]

**Docling fit.**
- The field-exact adapter keeps +33% parse and +38% render over 7.28.0. But it adds 350–450 MiB and caps one
  consumer at about 580 pages/s. [A1 §4][A1-4]
- A lazy adapter creates about 88% fewer objects. [A4 §4.4][A4-44]
- Native projection is feasible for text. [B0 Docling][B0-docling]
- Migration traps:
  - `sys.maxsize` as a range end.
  - Crop reuse.
  - Decoded pictures.
  - Python 3.10.

  [A4 §4.1][A4-41]

**Legacy, one way, code delta.**
- Clean, apart from the L158 export. [A3 §1][A3-12]
- Real duplications:
  - The second Python editor.
  - Two exception families.
  - 1→0→1 page translation.
  - Info read twice.
  - Duplicate source constructors.

  [A3 §2.1][A3-21], [B3 v1][B3-v1]
- Delta (gross, excluding plans): tests 19.6k, product code 19.7k, generated 4.4k, docs 2.0k, scripts and build
  1.9k. About 5.8k lines are deletion candidates. [A3 §3][A3-31], [B0 delta][B0-delta]

**Bindings and PdfEditor.**
- Names, defaults, 1-based pages and error categories agree across C, C++, Python and Rust.
  [A4 §1.1][A4-11], [B3 v1][B3-v1]
- Odd idioms:
  - C++ `at()` throws `InvalidArgumentError`.
  - Rust edits take `&self`.
  - Python has no `repr` or equality.
  - C has `dpdf_run_next`'s status.

  [A4 §2][A4-2]
- The editor came from PR #467, one day before the fork, and nobody outside this repo uses it. It shares only 4
  helpers with the parser. [A4 §3.3][A4-33]

**Hardening and leaks.**
- Hostile input: a crash, 1.5–5.5 GB pages, and no limits of the library's own. [A5 §3.4][A5-34]
- Sanitizers ran per slice, with leak detection off and dependencies uninstrumented. There was no fuzzing.
  [A5 §3.2][A5-32], [B2 hardening][B2-hardening]
- Parser work can outlive a caller's timeout. [B0 AGENTS][B0-agents]

**Docling's AGENTS.md.**
- Not met:
  - The untrusted-input section: no limits, and no hostile test per guard.
  - The 3.10 floor.
  - 25 attribute probes, inherited from 7.28.0.
  - No single check command.
  - The docs are not in ASD-STE100.

  [A5 §4][A5-4], [B0 AGENTS][B0-agents]
- docling-pdf should get its own short `AGENTS.md`.

**Process.**
- Host decisions that were yours:
  - L116 b13/b14 with L65 D1: the second editor shape, framed as "not legacy" in L113.
  - L74 D1: reversed your L70.
  - L52: "unknown" page errors.
  - L60/L80 host parts: kept the split and `run_scaling` against plan §12.3.
  - L38.

  [A5 §1.3][A5-13]
- Set B adds:
  - The first stable surface should have been asked separately.
  - The definition of done should require one direct client and one downstream pipeline.

  [B0 decisions][B0-decisions]
- The review gate did catch real bugs. [A5 §1.4][A5-14]

## 4. What to do, in order

Rules that apply throughout:
- **L42:** critical fixes (crash, memory exhaustion, security) need no output decision.
- **L139/L143:** every output change goes to you, and the A1 parity run is the gate for "unchanged".
- **U1:** every API change lands in all four languages.

Sizes: **S** ≤ 1 day, **M** a few days, **L** a week or more.

### Phase 0 — safety net
| Step | What | Why (client impact) | Waits for | Size |
|---|---|---|---|---|
| 0.1 | Back up the 625 unpushed commits: push `main` to the private fork, or write a git bundle off the machine | One disk loss loses the whole port | Your OK (pushing is outward-facing); see D10 | S |

### Phase 1 — decisions
Take D1, D2, D3 and D7 first. They set the scope of phases 2–3. The rest can follow. See §5.

### Phase 2 — engine (sets the output baseline)
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 2.1 | Recursion guard for form XObjects (self, cycle, depth), with the 640-byte hostile test; rerun A1 parity | One upload kills a Docling or docling-serve worker | Nothing (L42 critical) | [A5 §2.1 F0][A5-21] | S |
| 2.2 | Port the 11 upstream commits and the new reference revision; list their output changes for you | "Equal to 7.28.0" is already behind upstream fixes (#505 crash; #510 is related to B31) | D7 | [A5 §5][A5-5] | M |
| 2.3 | Hostile-input limits: canvas pixels, decoded image pixels, decompressed bytes; B1 outline, B33, B34, B40; an "over limit" error category; one hostile test per guard that fails without it; delete the dead `max_num_*` (B32). Defaults above the corpus maximum, so parity holds | A ≤1.2 MB file costs 1.5–5.5 GB per page | D3 | [A5 §3.5][A5-35], [B0 AGENTS][B0-agents] | M |
| 2.4 | B57: measure memory release on Linux (arm64 container) on long documents | Docling sets 128. The option stays public (L184). This sets its default and documents what it gains | Nothing | [A5 §2.1 F10][A5-21], [B2 optimise][B2-optim] | S |

### Phase 3 — API surface before the ABI freeze
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 3.1 | One Python editor: native-shaped `docling_pdf.PdfEditor` with path, stream and Pillow conveniences; `compat.pypdf` the only old-shape facade; one error family. This removes the 1→0→1 translation and fixes the `Source` and copy bugs for free. Document "serialize page-list edits with view use" | The shape every Python user codes against; three live bugs | D1 | [A3 §2.1][A3-21], [B3 fix][B3-fix] | L (−~2.6k lines) |
| 3.2 | Editor freeze scope. If frozen: int enums for the 8 string enums; a layout or size contract for the editor input structs; a schema for the JSON reads | A frozen shape cannot change | D2 | [A5 §2.1 F3][A5-21], [B3 v1][B3-v1] | M |
| 3.3 | The fix list (D5): shared password preparation in `Source`; page-error categories; version accessor; `dpdf_run_next` contract; `sys.maxsize` range end; C++ NUL path check; decoded picture pixels (B35); one source constructor per form; consistent `source()`/`to_bytes()` and output password | Each item is visible to clients and becomes permanent at the freeze | D5 | [A5 §2.1 F5–F9][A5-21], [B3][B3-fix] | M |
| 3.4 | Dead code: threaded renderer, `run_scaling` + cxxopts (after 2.4), uncalled engine and editor methods, `annotations()` (B59), the `page_storage::get` serializer, B26; private render export into a dev build | Less to freeze and maintain (~2k lines) | D4, D6, 2.4 | [A2 §2][A2-2], [B1 cleanup][B1-cleanup] | M |
| 3.5 | Test gaps: `shape_lines` clipping and curve exclusion, the #357 guard, `rendering_mode` and direction in the comparator | These protect behaviour Docling reads | Nothing | [A2 §3.3][A2-33] | S |

### Phase 4 — 5c release
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 4.1 | Publish and pin the dataset; connect both CI regression jobs to it | A fresh checkout cannot run the regression | You (L175, Q41/Q44/Q45, B53) | [B1 blockers][B1-blockers] | M |
| 4.2 | The native CI job builds the default targets | `pdf_syntax` and `write_path` are run but not built | Nothing | [B1 blockers][B1-blockers] | S |
| 4.3 | Third-party licence notices in the wheel and sdist; fix the `LICENSE` placeholder | Binary redistribution terms (qpdf Apache-2.0 and others) | Nothing | [A5 §5][A5-5] | S |
| 4.4 | Installed layout with `pdf_resources`; clean sdist (no in-tree binaries); C, C++, Python and Rust from a clean staging prefix | An installed C client fails today | Nothing | [B0 release][B0-release] | M |
| 4.5 | x86-64 through CI; one Windows VM session and one RHEL replay after the 5b build changes; Windows ARM64 blend modes fixed or declared | Docling's servers are x86-64; nothing has run there | D10, D11 | [A5 §2.1 F11][A5-21], [B1 core][B1-core] | M |
| 4.6 | Release safety: a sanitizer matrix with leak detection over open/run/cancel/close cycles; settle the 41/69 KiB growth; a coverage-guided fuzz smoke run through the parse, render and editor entry points | Long-running services; untrusted uploads | Nothing | [A5 §3.5][A5-35], [B2 hardening][B2-hardening] | M |
| 4.7 | A short docling-pdf `AGENTS.md`: untrusted input, check and validate commands, the fidelity rule, one way | The rules this audit applied, kept for the next contributor | Nothing | [A5 §4][A5-4] | S |
| 4.8 | Freeze ABI 1 | — | Phases 2–4 | — | S |

### Phase 5 — Docling integration (Docling's code)
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 5.1 | The Python floor in Docling | docling-pdf requires ≥3.11 | D8 | [A4 §4.3][A4-43] | S |
| 5.2 | The backend on the chosen route; one render per page and scale for crops; decoded pictures; cancellation and lifetimes under the deployment queue limits | Keep the gain; avoid the crop and range traps | D9, 3.3 | [A4 §4.4][A4-44], [B2 crops][B2-crops] | M–L |
| 5.3 | Adoption milestone: the real Docling pipeline on a text PDF, a scan or embedded-image PDF and a form PDF; output, wall time, and peak and retained memory, against the docling-parse backend | The only proof that Docling users gain | 5.2 | [B0 release][B0-release] | M |
| 5.4 | docling-parse end of life, the 8.0.0 version story, and owners for the four bindings and the Docling change | Someone must own the result | D7 | [A5 §5][A5-5] | S |

### Phase 6 — after v1
- Continuous fuzzing of the content interpreter, fonts, CMaps and the C ABI. [A5 §3.2][A5-32]
- Memory:
  - Retained views pin the page storage.
  - Render instructions are kept on non-renderable pages.
  - Bitmap retention.
  - A byte budget for the queue.

  [B2 optimise][B2-optim], [A2 §1.2][A2-12]
- Pre-existing, non-critical bugs, per L42: B46 metadata atomicity, B58 timings, B31 `/Rotate -90` crop
  report (unless 2.2 brings it). [A2 §4.2][A2-42], [B3 follow-up][B3-followup]
- Low priority: a text arena; trimming the four-language test runners; a separate editor package only on demand.
  [A3 §3.3][A3-33], [B2 optimise][B2-optim]

## 5. Decisions for the user

**Settled by the user on 2026-12-08 (ledger L184):**
- **D1 → (a).** The second Python editor goes.
- **D8 → (a).** Python ≥ 3.11 stays. Docling drops 3.10 too.
- **`release_native_memory_every_n_pages` stays as a real, public option** in all four languages. Step 2.4
  (B57) now measures what the option gains. It no longer decides whether the option exists.
- **Confirmed:** the non-threaded parser and every random-access page path in the parser stay gone. The
  editor's `page(n)` is not affected.
- Further user directions S5–S7 ("key" goes, decoded images in the binding layer, one coordinate convention) and the
  answers to the user's follow-up questions are in [audit-6](audit-6-0-user-questions.md). It adds **D12–D21** (§3
  there) and extends D4: port `run_scaling` onto the SDK once the D14 option exists, then delete.

**D1. One Python editor?**
- (a) A native-shaped primary editor plus the `compat.pypdf` facade. This deletes about 2.6k lines, fixes three
  live bugs, and breaks the v7 editor call shapes. No user of those shapes is known outside this repo.
- (b) Keep the v7 shapes as the primary API but collapse its internals. The signatures stay, and so does the second
  error family.
- **Recommendation: (a).** Both sets agree.

**D2. What of the editor does ABI 1 promise?**
- (a) Freeze all ~81 editor functions. That commits forever to an API nobody has used.
- (b) Freeze the parser and the core editor operations: open, page, rotate, insert, remove, append, write and
  encrypt. Mark the long tail provisional until a named client exists: raw object reads, rare outline and form
  setters, attachments, scripts, TOC and image import.
- (c) A separate package. That adds a build and packaging matrix in four languages and fixes nothing.
- **Recommendation: (b).**

**D3. Hostile-input limits before the freeze?**
- A fixed recursion cap, with no option.
- Three decode options with safe defaults: render pixels, decoded image pixels and decompressed bytes.
- An "over limit" error category.
- Defaults above the corpus maximum, so the output stays identical.
- The consequence for clients: a genuinely huge page gets an explicit error instead of 5 GB.
- **Recommendation: yes,** and document process-level limits as the deployment backstop.

**D4. Delete the unreached engine paths, after the B57 measurement?**
- The paths: the threaded renderer, `run_scaling` + cxxopts, the no-op caps and the uncalled methods.
- Benchmarks would run through the C++ SDK client.
- Plan §12.3, which you approved, scheduled this deletion. The host prompt's "do not touch the split" was the host's
  widening of L60 A5.
- **Recommendation: yes.**

**D5. Approve the fix list in phase 3.3?**
- Passwords: text is normalised (SASLprep) with a raw fallback for files from other writers; bytes stay exact.
  Gate the change with a round-trip test and fixtures from an external writer.
- **Recommendation: yes.**

**D6. The private render export (your L158)?**
- (a) Dev and test builds only. The render references and `scripts/inspect_rendering.py` then need that build.
- (b) Keep it shipped, documented as an unsupported diagnostic with an owner.
- **Recommendation: (a)** if the script can use the dev build.

**D7. How do upstream changes reach docling-pdf?**
- (a) Port the 11 commits and the new references before 5c. Then engine work lands only in docling-pdf, agreed
  with the docling-parse maintainers.
- (b) Port periodically, with an owner. That means maintenance in two repos.
- (c) Ignore upstream. Docling then loses upstream fixes when it switches.
- **Recommendation: (a).**

**D8. The Python floor.**
- (a) Keep ≥3.11, and Docling raises its floor at the switch. 3.10 has been end of life since October 2026.
- (b) Docling keeps the docling-parse backend for 3.10.
- (c) Lower docling-pdf to 3.10. This is untested and needs extra wheels.
- **Recommendation: (a).**

**D9. The Docling route.**
- (a) An eager, field-exact adapter. It is simplest and still gains +33% parse and +38% render over 7.28.0. But it
  caps one consumer at about 580 pages/s and adds 350–450 MiB.
- (b) A lazy adapter: line cells first, word and char cells on demand, about 88% fewer objects, no docling-core
  change.
- (c) Native views for read-only consumers, with mutable OCR and export structures built where they are mutated.
  This touches docling-core and Docling's `isinstance` sites.
- **Recommendation: (b) as the first PR, then (c).** Gate both on milestone 5.3.

**D10. The CI and x86-64 route (Q16).**
- Push to GitHub so CI runs. It is the only native x86-64 route, and it also covers phase 0.
- Decide which remote, and whether it is public or private.
- **Recommendation: a private fork with CI enabled.**

**D11. Windows ARM64 blend modes (B2).**
- Fix them before shipping win_arm64, or declare blend modes unsupported there for v1.
- **Recommendation: declare and record it,** unless a client needs them.

Dropped from the list, because they do not change what a client sees or pays:
- `write_path.h`: your own L112.
- Trimming the four-language test design.
- B46 and B58: backlog under L42.

## 6. Open checks

- **Leak checker** on Linux. It must classify the eager-render growth (per worker or per run) and the editor-cycle
  growth. [A5 §3.4.1][A5-341]
- **B57 on Linux** (step 2.4).
- **Docling's model-stage cost** and the full pipeline (OCR, layout, tables) with docling-pdf (step 5.3).
- **The editor's share of the binary.** This needs an editor-less build. [A4 §6][A4-6]
- **x86-64 (any OS), Windows and RHEL since 5b, and the manylinux wheels.**
- **Parity outside the scope of both sets:** editor reads, encoded image bytes, other platforms. [B1][B1-refs]
- **The output effect of the 11 upstream commits** (step 2.2).

[A1]: audit-1-runtime-evidence.md
[A1-21]: audit-1-runtime-evidence.md#21-method
[A1-22]: audit-1-runtime-evidence.md#22-results
[A1-23]: audit-1-runtime-evidence.md#23-capabilities-what-the-old-api-exposed-that-the-new-one-does-not-and-the-reverse
[A1-3]: audit-1-runtime-evidence.md#3-performance
[A1-35]: audit-1-runtime-evidence.md#35-quiet-re-run-of-the-headline-configurations-12-threads-06440658
[A1-36]: audit-1-runtime-evidence.md#36-where-the-python-time-goes-and-does-native-work-run-without-the-gil
[A1-37]: audit-1-runtime-evidence.md#37-doclings-crop-pattern-at-a-scale-other-than-the-eager-one-crop_benchpy
[A1-4]: audit-1-runtime-evidence.md#4-does-the-bottleneck-move-into-docling-the-transitional-adapter-plan-11
[A1-6]: audit-1-runtime-evidence.md#6-did-an-earlier-step-already-produce-a-like-for-like-neutral-comparison
[A2]: audit-2-core-and-test-integrity.md
[A2-1]: audit-2-core-and-test-integrity.md#1-core-engine-delta
[A2-12]: audit-2-core-and-test-integrity.md#12-did-page-storage-remove-copies-decoder--page--c-abi-column
[A2-2]: audit-2-core-and-test-integrity.md#2-dead-code-and-kept-legacy-paths-in-the-engine
[A2-33]: audit-2-core-and-test-integrity.md#33-kept-tests-whose-assertions-changed
[A2-34]: audit-2-core-and-test-integrity.md#34-reference-data
[A2-41]: audit-2-core-and-test-integrity.md#41-engine-fixes-made-during-the-port-and-whether-l42-allowed-them
[A2-42]: audit-2-core-and-test-integrity.md#42-backlog-triage-b1b59-b56-was-only-reserved-reviewstep5b-scopingmd269
[A3]: audit-3-legacy-one-way-code-delta.md
[A3-12]: audit-3-legacy-one-way-code-delta.md#12-backdoors-and-private-paths
[A3-21]: audit-3-legacy-one-way-code-delta.md#21-real-duplications
[A3-31]: audit-3-legacy-one-way-code-delta.md#31-buckets
[A3-33]: audit-3-legacy-one-way-code-delta.md#33-tests-self-validating-or-4-without-added-coverage
[A3-34]: audit-3-legacy-one-way-code-delta.md#34-ranked-deletion--simplification-candidates
[A3-4]: audit-3-legacy-one-way-code-delta.md#4-over-engineering-and-over-protection
[A4]: audit-4-api-coherence-editor-docling-fit.md
[A4-11]: audit-4-api-coherence-editor-docling-fit.md#11-coverage-counts
[A4-2]: audit-4-api-coherence-editor-docling-fit.md#2-idioms-per-language
[A4-32]: audit-4-api-coherence-editor-docling-fit.md#32-how-much-of-the-product-it-is
[A4-33]: audit-4-api-coherence-editor-docling-fit.md#33-who-uses-it
[A4-36]: audit-4-api-coherence-editor-docling-fit.md#36-options
[A4-41]: audit-4-api-coherence-editor-docling-fit.md#41-what-docling-reads-today-and-what-a-docling-pdf-backend-would-call
[A4-42]: audit-4-api-coherence-editor-docling-fit.md#42-does-the-cost-move-into-docling
[A4-43]: audit-4-api-coherence-editor-docling-fit.md#43-python-floor
[A4-44]: audit-4-api-coherence-editor-docling-fit.md#44-recommended-shape-of-the-integration
[A4-6]: audit-4-api-coherence-editor-docling-fit.md#6-not-checked--limits
[A5]: audit-5-decisions-hardening-agents-md.md
[A5-13]: audit-5-decisions-hardening-agents-md.md#13-host-decisions-that-were-the-users-to-take
[A5-14]: audit-5-decisions-hardening-agents-md.md#14-where-the-process-worked
[A5-21]: audit-5-decisions-hardening-agents-md.md#21-fix-before-the-abi-freeze--docling-integration
[A5-31]: audit-5-decisions-hardening-agents-md.md#31-what-was-done-from-the-ledger-and-the-step-reports
[A5-32]: audit-5-decisions-hardening-agents-md.md#32-against-current-practice-for-a-native-library-that-parses-untrusted-pdfs
[A5-33]: audit-5-decisions-hardening-agents-md.md#33-limits-on-hostile-input-in-the-code
[A5-34]: audit-5-decisions-hardening-agents-md.md#34-probes
[A5-341]: audit-5-decisions-hardening-agents-md.md#341-load-loop-leaks
[A5-35]: audit-5-decisions-hardening-agents-md.md#35-what-to-add-f1
[A5-4]: audit-5-decisions-hardening-agents-md.md#4-doclings-agentsmd
[A5-5]: audit-5-decisions-hardening-agents-md.md#5-questions-the-user-did-not-ask
[B0]: through-5b-audit.md
[B0-engine]: through-5b-audit.md#what-changed-in-the-engine
[B0-delta]: through-5b-audit.md#code-delta
[B0-docling]: through-5b-audit.md#docling-fit
[B0-agents]: through-5b-audit.md#conformance-to-doclings-agentsmd
[B0-release]: through-5b-audit.md#release-checks
[B0-decisions]: through-5b-audit.md#decisions-to-revisit
[B1]: through-5b-output-audit.md
[B1-blockers]: through-5b-output-audit.md#release-blockers
[B1-core]: through-5b-output-audit.md#core-scope
[B1-refs]: through-5b-output-audit.md#stored-groundtruth-and-independently-checked-output
[B1-cleanup]: through-5b-output-audit.md#cleanup-and-decisions
[B2]: through-5b-performance-audit.md
[B2-measured]: through-5b-performance-audit.md#what-had-been-measured
[B2-fresh]: through-5b-performance-audit.md#fresh-public-client-comparison
[B2-crops]: through-5b-performance-audit.md#repeated-ocr-crops
[B2-optim]: through-5b-performance-audit.md#what-remains-worth-optimizing
[B2-hardening]: through-5b-performance-audit.md#hardening-evidence
[B3]: through-5b-api-audit.md
[B3-fix]: through-5b-api-audit.md#fix-before-the-release
[B3-v1]: through-5b-api-audit.md#which-api-should-v1-promise
[B3-editor]: through-5b-api-audit.md#how-much-of-the-editor-belongs-here
[B3-followup]: through-5b-api-audit.md#follow-up-with-a-small-scope
