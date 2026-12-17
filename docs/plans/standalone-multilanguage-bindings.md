# docling-pdf: native core, uniform API, Parser and PdfEditor, multi-language bindings

**Archived 2026-12-16.** This is the approved plan with its later amendments, kept for the record. The [decision log](LEDGER.md) and the [design record](design-record.md) supersede it where they differ. The review files it names are in `archive/planning-archive.zip` or only in the git history before the archive was compressed.

**Status:** **rev 3 final — approved for implementation** by the user (2026-11-25, ledger L13). Later ledger decisions override this text; amendments recorded inline are marked with their decision ID, e.g. "(L62)".
**Baseline:** `main` at `ef21581`; the implementation is identical to `2c1d106` (docling-parse v7.28.0, PR #467 landed as `f906bc4`). All `file:line` references are to that tree unless marked otherwise.
**Inputs:** [LEDGER.md](LEDGER.md) directives U1–U9 and decisions L1–L12 (L2 superseded by L6) and Q13, Step 0 reports review/step0-A…F, the external review and its validation (accepted changes R1–R7, M1; the validation's classification is authoritative), and the rev 3 external review with its validation (legitimate and minor items applied as E1–E18; where it conflicts with L12, L12 wins). Appendix A traces every material change.
**Previous revisions:** rev 2 (in `archive/planning-archive.zip`), rev 1 (in `archive/planning-archive.zip`). Rev 2's §0 change log (C1–C18) and its measurements remain the evidence base; this revision cites them as "rev 2 Cn" and corrects them where Step 0 found them stale.

---

## Amendments after step 5b (2026-12-08; L184, L185, L187–L198)

The user's answers after the post-5b audit (L184) override this text where they differ. The rest stands.

- **Python ≥ 3.11 is final** (L184 (1)). Docling drops 3.10 too. §13.2 and T28 stand.
- **One Python editor** (L184 (2)). The v7-shaped `docling_pdf.PdfEditor` goes. The native-shaped editor is the
  Python editor, and `compat.pypdf` (§7.3) moves onto it.
- **`release_native_memory_every_n_pages` is a public option** in all four languages (L184 (3)). It is not deleted.
  §6's last bullet says so; §12.3's first row no longer applies to it or to `native_memory.h` (L60 A5, L170).
  `do_thread_safe` went in 5b (L170, L181).
- **No random-access parser** (L184 (4)). D-K10 and §12.2 stand; the editor keeps `page(n)`.
- The word "key" leaves the user-facing API, the binding layer gives decoded images, and the API has one coordinate
  convention (L184 (5)–(7)). Each needs a decision first (D16, D20, D13).
- **The owner's second answers (L187–L196)** settle all open audit decisions but D13 (the coordinate convention,
  pending `review/audit-6f-coordinate-conventions-survey.md`; answered by L197, below) and the rest of D10 (CI, at 5c;
  now 5d, L198):
  - Editor in ABI 1 (L187) _(L290: ABI 1 is frozen at `1.0.0`; within one 0.x minor its rules apply already)_: the
    parser and the core edits are frozen; the long tail stays provisional; whatever a
    pypdf shim user could expect to work must work, unless it is obscure niche stuff.
  - Limits (L188): only the crash fixes before v1; no other limit docling-parse did not have (backlog B88–B93).
    `max_num_lines` and `max_num_bitmaps` work now, default no cap; a page over a cap fails with an error.
  - Cleanup (L189): §12.3's removal of the parser/renderer split goes ahead in D4's order: the memory option, then
    `run_scaling` on the C++ SDK, then the old render engine and the other old paths. cxxopts stays. The private
    render export (L158) stays shipped as an unsupported diagnostic. Decisions go by the existing
    docling-parse consumers, including unknown ones.
  - The fix list is approved (L190). Upstream is ported once, at the end, then docling-parse is archived (L191).
  - The Docling integration (§11) is a separate effort; its first iteration fills `SegmentedPage` with
    `model_construct` (L192).
  - win_arm64 ships as untested (L193). `page.crop(rect, scale)` keeps one render per page in a cache slot (L194).
  - API (L195): the memory option next to `threads`; `rotation` stays; `key` becomes `step`; one annotation table;
    `decoded_image(i)` and `Image.to_pil()` in v1; the axis box fixed on rotated pages.
- **Before 5c (§14):** the open decisions and the post-5b work order are in the
  master audit report (`review/audit-0-master-report.md` in `archive/planning-archive.zip`) (§3 and §5). _(2026-12-08, L198: §14's "5c" is now 5d;
  the new 5c is below.)_
- **One coordinate convention: D13 = (e)** (2026-12-08, L197; evidence `review/audit-6f-coordinate-conventions-survey.md`).
  Every parser value is in the page frame: after `/Rotate`, bottom-left at the visible box. That now includes the
  five `geometry` boxes and the outline and destination points, which fixes B97. The editor and the pypdf shim stay
  in raw PDF user space. `page.to_user_space()` and `page.from_user_space()` bridge the two; they take rects and
  points, or expose the 6-number matrix, in all four bindings. Every docstring names its frame. Document-level
  destination points have no request, so they always use the crop box (L202, Q56). §4's "Coordinates" line widens
  to the page boxes and destination points; spec line 781 follows.

### Post-audit sequence: steps 5c and 5d (2026-12-08, L198; L199, L200 and L202 the same day; approved through the external gate, L203)

The old step "5c — Release" (§14) does not start yet. The audit decisions change the API, and the API must be
complete before the ABI 1 freeze _(L290: the first release, `0.1.0` (5d), keeps the 0.x rules of spec §1.6; the
ABI 1 freeze moves to `1.0.0`)_. So a new step **5c — API completion** comes first, and the release step is
renamed **5d — Release**. §14's "5c" text stays as written; read it as 5d. In ledger rows before L197, "5c" means
the release step (L198 (2)). The parts come from the master report's §5 phases 2 and 3; the step numbers there
(2.1, 3.1, …) are cited below.

**Process (unchanged but for the branch).** Serial commits on the branch `docling-pdf` (L200; was `main`), at most two
subagents (U7). Every push to the public fork first passes the scan for local paths and personal data (L186). The owner wants few stops: each part
runs on one go, with chained agents (L176), and the host checks it before the next part. One external review gate
per part, after its exit checks (L208; was one after part 3, as for 5b, L183); the step is approved when all
three have passed with their validation, fix-up and fix-up check. User decisions stay the user's: an open point gets a Q-number and
waits for the owner. L42, L70, L188 (no new limits) and L189 (keep the consumers' capabilities) apply. Tests are
proportional to the claim; the full suite runs once, at the end of the step (L40).

**Exit of every part.**
- **All four languages (U1).** Each API change is in C, C++, Python and Rust, with a conformance row or verb in all
  four runners where it is visible. Build, ctest, C and C++ conformance, `cargo test` and the Python tests the part
  touches are green.
- **Parity with 7.28.0 (L139, L143).** The audit-1 parity run (`review/bench/audit-runtime/parity.py`; the regression
  corpus and the bo767 sample, `review/audit-1-runtime-evidence.md` §2.1) shows no difference, except the allowed
  ones, each with the decision that allows it. The allowed differences are cumulative: audit-1's accepted classes,
  plus the changes listed for this part and every earlier part. Audit-1's classes: 1, raw XMP packet (L87); 2, raw
  link URIs, compared through pydantic's URL type (L141); 4, the one page per corpus the old docling-core model
  refuses at its decoded-image size limit, an old-model artefact (L3; equal when the limit is raised); 5,
  `geometry.rotation` is the applied `/Rotate` (L195 (2)). A changed value is compared after its documented mapping,
  so the rest is still proven equal. The script keeps every existing comparison; parts 1 and 2 extend it for the
  axis box and the destination points (their rows below). Any other difference goes to the owner. If an allowed
  change touches stored reference data, the part report lists every changed file, and the owner sees the list before
  the commit.
- **The README stays true (L209).** Each part fixes the `README.md` examples and statements its own API changes
  make wrong (part 2's Python editor is the main case). The full rewrite waits for 5d.
- **A part report** `review/step5c-partN-implementation-report.md`: commits, what ran, the differences found.

#### Part 1 — engine fixes and small API (master 2.1, 2.2, 3.3, 3.4, 3.5, 3.9; about 2 weeks)

Ledger: L42, L184 (3), L188 (1), (3), L190, L195 (1), (3), (6); B32, B57, B74. Order: the error categories (3.3)
before the caps (3.5); the rest has no order.

| Change | Decision | Tests that prove it |
|---|---|---|
| Form XObject recursion guard: self, cycle, depth | L188 (1); L42 (crash) | The 640-byte hostile file (`review/audit-5-decisions-hardening-agents-md.md` §2.1 F0) plus a self, a cycle and a deep-chain case. Each fails without the guard; with it, the page fails with an error and the process lives. In the C++ tests and once through Python |
| Axis box on `/Rotate 90` and `270` pages: re-sort after turning; check images and widgets too | L195 (6); B74 | A check row on a `/Rotate 90` page in all four runners (`x0 ≤ x1`, `y0 ≤ y1`, the box equals the corner bounds); one C++ case at 270. The parity run gains an axis-box check: on every new cell, the box equals the bounds of its four corners (7.28.0 has no such columns, so this checks the new side) |
| `max_num_lines` (shape lines) and `max_num_bitmaps` as per-request options, default no cap; a page over a cap fails with an error category of its own | L188 (3) (D17); closes B32 | Per language: a page over each cap fails with that category, a page at the cap passes. The test fails when the check is removed. Default output unchanged (parity) |
| `release_native_memory_every_n_pages` as a public parser option next to `threads`, default 0, ≥ 0 | L184 (3), L195 (1) (D14) | Per language: a negative value is refused; a positive value gives the same pages as 0. One native test through the public API counts the release calls: none at 0, one every n pages at n, so a value that is checked and then dropped fails it |
| `key` → `step` in the public timings API, the spec and the conformance files; the `/Info` table's `key` stays | L195 (3) (D16) | The conformance files and runners use `step`; a search finds no timings `key` in the four bindings |
| The D5 fix list: password preparation in `Source`; page-error categories instead of "unknown"; a version accessor; `dpdf_run_next`'s OK-with-error; the `sys.maxsize` range end; `Source::from_file` and an embedded NUL; one source constructor per form; the never-produced `CANCELLED` and Rust `Closed`; `dpdf_editor_open`'s three booleans; `source()` / `to_bytes()` with the output password | L190 | One test per item, in the languages it touches: the password round trip with fixtures from an external writer; one page per error category; the version accessor in four languages; a NUL path refused; a `sys.maxsize` range end accepted in Python. D5's positional page numbers on Python editor calls land with the one Python editor in part 2 |
| B57: memory release measured on Linux (arm64 container) on long documents | L184 (3); B57 | A measurement report, no test; it runs through the public option, not the old `run_scaling` flag. The default stays 0 (L195 (1)); the docs say what the option gains |

Allowed output changes: the axis-box columns on `/Rotate 90` and `270` pages (L195 (6)); pages that crashed on form
recursion now fail with an error (L188 (1), L42); error categories in place of "unknown" (L190); the timings name
`step` (L195 (3)).

#### Part 2 — larger API (master 3.1, 3.10, 3.8, 3.6, 3.7; about 5–6 weeks, the largest part)

Ledger: L184 (2), L187, L190, L194, L195 (4), (5), L197, L199; B35, B59, B97. Depends on part 1 (error categories,
`Source`). Order: the one Python editor (3.1) first, since the annotation table and D5's editor item build on it;
the page frame (3.10) before the annotation table (3.8); the crop cache (3.6) and decoded images (3.7) have no order.

| Change | Decision | Tests that prove it |
|---|---|---|
| One Python editor: the native-shaped `docling_pdf.PdfEditor` with path, stream and Pillow conveniences; `compat.pypdf` moves onto it and is the only old-shape facade; one error family; D5's positional page numbers; the live bugs (`Source`, copy, the 1→0→1 page translation). **D2's rule:** whatever a pypdf shim user could expect to work works, unless it is obscure niche stuff | L184 (2) (D1), L187 (D2), L190 | The kept editor tests run on the one editor; one regression test per live bug. For D2: a list of the shim calls a pypdf user could expect, each with a test through `compat.pypdf`; the list goes into the part report as input to the freeze list |
| Page frame plus converters: the `geometry` boxes and the outline, named and open destination points in the page frame; destination points always relative to the crop box, which their docstrings name (L202); `to_user_space()` / `from_user_space()` for rects and points, or the 6-number matrix; every docstring names its frame; editor and shim unchanged | L197 (D13); closes B97 | A page with crop box `50 60 550 700` at `/Rotate` 0, 90, 180 and 270: `geometry.crop` reads `0 0 w h`, the other boxes move by the same shift, and the B97 outline point, flipped to top-left with the page height, gives y 50, not −12. Round trip `from_user_space(to_user_space(v)) == v` for a rect and a point. The editor `/Rect` of a link at user `100 300 200 320`, mapped by `from_user_space`, equals the parser's link box `240 350 260 450` on `/Rotate 90` (master §4 row 5). The same offset page decoded with the media box: the page values move, the destination point does not, and `from_user_space()` of its raw `arguments` on that page gives the point in that page's frame (L202). The parity run compares the outline, named and open destination points with 7.28.0 after the documented mapping; where 7.28.0 has no such value, it checks the new point against `from_user_space()` of its raw `arguments` on the crop box. One check row in all four runners |
| One annotation table: every `/Annots` entry per page, keyed by position, the same rows in parser and editor; every row carries the raw `/Rect` in PDF user space (what the editor reads and writes), and the parser's rows also a page-frame rect, for matching against text; links and widgets are subsets; the dead `annotations()` chain is deleted | L195 (4) (D18), refined by L199 (Q55); closes B59 | On the corpus: rows equal the `/Annots` entries by position; link and widget rows are the same rows; parser and editor rows match by position and carry the same raw `/Rect`; on the `/Rotate 90` page the parser's page-frame rect equals `from_user_space()` of the raw `/Rect`; four runners; the old chain is gone (build, search) |
| `page.crop(rect, scale)` with one cache slot per page, a lock, and `page.release_render_cache()` | L194 (D12) | Pixels byte-equal to `render(crop=…)` at the eager scale and at another scale; a second crop at that scale reuses the slot and a new scale replaces it (render count); a two-thread test; release frees it; four languages |
| `decoded_image(i)` returns the RGBA `Image`, decoded on access, nothing cached; `Image.to_pil()` in Python | L195 (5) (D20); closes B35 | One conformance verb in four runners; a side-by-side run against 7.28.0's Pillow path, with its colour differences listed and documented; a `to_pil()` check |

Two host readings, for the review. (1) Destination `arguments` are the raw PDF array and stay as stored; only the
points read from them move to the page frame. (2) The converters' form (rect and point calls, the matrix, or both)
is proposed in the part's scoping within L197; a form outside it goes to the owner.

Allowed output changes (added to part 1's): the `geometry` boxes and destination points in the page frame (L197; the
destination points on the crop box, L202); the shape of the
Python editor (L184 (2), L187); the new annotation table (L195 (4), L199); decoded-image colours that differ from
7.28.0's Pillow path (L195 (5), L139). Crops: none (the pixels of `render(crop=…)`, as in 7.28.0, L194).

#### Part 3 — cleanup and the freeze list (master 3.11, 3.12, 3.13, 3.2; about 2 weeks)

Ledger: L187, L189, L194, L195 (6), L197. Depends on parts 1 and 2: `run_scaling` needs part 1's options; the spec
and the freeze list need the final API. Order: D4 as listed; the idiom check after the spec (L206); the freeze list last.

| Change | Decision | Tests that prove it |
|---|---|---|
| D4 in its order: port `run_scaling` onto the C++ SDK (pages by request, render mode by eager render), keep cxxopts, drop its `do_sanitization` and `keep_qpdf_warnings` flags, route its `max_num_*` flags to part 1's options; then delete the old render engine, the engine's load-time page selection, the uncalled engine and editor methods, the `page_storage::get` serializer (its two tests get another snapshot) and B26. Document the private render export as an unsupported diagnostic with a named owner (D6) | L189 (D4, D6) | `run_scaling` runs a small corpus on the SDK and reports the same pages as before; build and the full suite after the deletions; a search finds no deleted symbol in live code; the two `page_storage` tests pass on their new snapshot |
| Test gaps: `shape_lines` clipping and curve exclusion, the Windows render-worker exit guard (#357), `rendering_mode` and text direction in the comparator | master 3.12 | Each new test fails when its behaviour is broken |
| Spec: one section on frames (the page frame, PDF user space, the converters) and the `Rect` docs; §8.1 corner order, baseline edge and the axis box; the lazy-field table; the text folds; what a crop costs and holds; the stale line 560 (`do_thread_safe`) | L197, L195 (6), L194 | Review of the text |
| An idiom check of the finished API, one read-only check per language (C, C++, Python, Rust): does each binding read as natural code in its language, within the allowed idioms of §3 "One API spec"? It starts from audit-4 §2 and the findings L190 kept, and looks at the API as it stands after parts 1 and 2. It changes nothing: each finding goes to the owner with the facts and a recommendation, and is fixed in part 3, put on the freeze list as provisional, or sent to the backlog, as the owner decides | L206 | A findings report per language, `review/step5c-part3-idioms.md`; the owner's answers in the ledger before the freeze list |
| The ABI 1 freeze list: each editor function as core, shim-expected or provisional. For the frozen part, the master's proposals (int enums for the eight string enums, a size contract for the editor input structs, a schema for the JSON reads) | L187 (D2) | The list goes to the owner before the freeze; no proposal lands without the owner's go |

Allowed output changes: those of parts 1 and 2; no further page-output changes; `run_scaling` loses two flags
(L189 (2)). Then the full suite once, and part 3's external review (L208).

#### 5d — Release (was "5c")

Starts after 5c is approved, with its own scoping. Scope: §14's "5c" text, plus master phase 4:
- 4.1 dataset publication and the `tests/constants.py` pin (L175; Q41/L142, Q44, Q45, B53), the CI regression jobs on
  it, then the converter, the dataset builder and the test-only pydantic go;
- 4.2 the native CI job builds the default targets; 4.5 CI on the fork and x86-64, with the rest of **D10 decided
  here** (Q54); _(L327: 4.2 and 4.5, with the CI part of Q16, move to the packaging step, whose scoping proposes what of D10 is
  decided there; 5d keeps 4.1's dataset-pinned regression jobs)_; win_arm64 ships as untested (L193); one Windows VM session and one RHEL replay;
- 4.3 licence notices in the wheel and sdist; 4.4 the installed layout, a clean sdist, clean-prefix clients;
- 4.6 leak checks over open/run/cancel/close cycles and a fuzz smoke run;
- 4.7 the docling-pdf `AGENTS.md` and the v7→v8 migration notes _(L290: docling-parse 7.x → docling-pdf 0.1)_;
- the `README.md` rewrite after the ABI 1 freeze (L209) _(L312: since L290, read "with the `0.1.0` release", still
  in 5d)_: what docling-pdf is, how to install it, a short example in
  each of C, C++, Python and Rust, the link to the spec, and the migration notes; it replaces 4.7's fix of the
  README's stale flag and module names.

Then **4.8, the single upstream port** (L191): lock new pull requests on docling-parse for the window, port the
upstream commits since the fork and the new reference revision, list their output changes for the owner (L139), and
archive docling-parse. Then **4.9:** freeze ABI 1 with a baseline dump, the 8.0.0 version and the v7 tags (Q15), and
release _(L290: the first release is `0.1.0`, tagged `v0.1.0` by hand, with no `v7.x` tags; the baseline dump is
still made, as a record of what changes; `DPDF_ABI_VERSION` stays `0` and ABI 1 is frozen at `1.0.0`; L312: no
start-up minor check, the per-minor library file name of the packaging step is the guard)_.
Exit: §14's "5c" exit, plus 4.1–4.9 done.

**Outside this plan.** The Docling integration is a separate effort (L192); its task and decision list is the
master report's §5, phase 5. Everything else deferred is in the ledger's Post-v1 backlog (B1–B98); new finds go
there (L42).

---

## 1. What docling-pdf is

docling-pdf is a standalone native PDF library (fork of docling-parse) with **one public API** that every language exposes with the same names, semantics, numbering and lifetimes (U1). It has two front doors over one core:

- **`Parser`**: threaded, bounded-memory, iterator-based bulk decode and render. The throughput path.
- **`PdfEditor`**: one PDF opened for reading and editing, synchronous single-page reads, writing (L5, L10).

Both return the same immutable **`Page`**. Python uses nanobind (U4). Rust follows soon after the first ABI slice (U9). End state: docling-pdf has **no docling-core or pydantic dependency**, in the library or its tests (U2, L3); both stay runtime dependencies until Step 5b removes the old Python path (§12.3).

Why (rev 2 C6, still valid): on bo767 at 12 threads native parse+render+text takes 139 s while the Python replay of Docling's backend takes 281 s; Python efficiency is 33% against native 68%. The cost is per-element crossing plus pydantic construction (review D §1.2; C measured ≈5 ms/page, 9 µs/cell, of which getters ≈17% and pydantic plus Python glue the rest). Note (A, C6): at one thread the two are equal, so this is a scaling gap, not a serial cost.

### Kept from rev 2 unchanged

D-K1 (no backward compatibility), D-K4/D-K5 (render config per call, re-decode only to gain a capability, a re-decode returns a new `Page`), D-K7 (a `Page` co-owns its closure), D-K9 (locale-independent numerics), D-K10 (no synchronous `page(n)` on `Parser`), D-R4 (process-global logging), D-R5 (`keep_image_bytes = false`), D-R6 (isolation kept), D-R7 (worker containment), D-R8/D-R9 (cache ownership, redecoder audit), D-N1 (one pipeline, two page sources), D-N2 (editor may decode synchronously), D-N6 (`RenderContext`), D-N7 (render-resolution hint), D-N8 (`EncodedImage`), D-N9 (`Page::text(TextMode)`), D-N10 (core outside `src/pybind/`), D-N13 (per-document cancel), D-N14 (asset policy), D-N15 (Python ≥ 3.11), D-N16 (editor snapshot feeds the `Parser`). Their wording lives in rev 2; where this revision renames (`Document` → `PdfEditor`) or narrows them, the section says so.

---

## 2. Names (U5)

| Item | Name |
|---|---|
| PyPI distribution / import package | `docling-pdf` / `docling_pdf` |
| Native Python module (nanobind) | `docling_pdf._native` (private; the public API is re-exported from `docling_pdf`) |
| pypdf compat module (Python only) | `docling_pdf.compat.pypdf` (`PdfReader`, `PdfWriter`) |
| C header / prefix | `docling_pdf.h`; functions and types `dpdf_*` (`dpdf_page_t`), macros and enum values `DPDF_*` |
| C++ SDK header / namespace | `docling_pdf.hpp`; `namespace docling_pdf` (engine namespaces `pdflib`, `docling` stay internal) |
| CMake project / targets | `project(docling_pdf)`; `docling_pdf_core` (internal engine), `docling_pdf` (shared library, C ABI), `docling_pdf_sdk` (INTERFACE, C++ SDK), `docling_pdf_native` (nanobind module) |
| CMake package | `find_package(DoclingPdf)` → `DoclingPdf::docling_pdf`, `DoclingPdf::sdk` |
| Library files | `libdocling_pdf.so.<abi>` (Linux), `libdocling_pdf.<abi>.dylib` (macOS), `docling_pdf.dll` + import lib (Windows) |
| Rust crates | `docling-pdf-sys` (bindgen over `docling_pdf.h`), `docling-pdf` (safe) |
| Environment / CMake options | `DOCLING_PDF_RESOURCES` (asset override); every `DOCLING_PARSE_*` option becomes `DOCLING_PDF_*` |
| Version | ~~`0.1.0`~~ ~~`8.0.0`~~ **`0.1.0`**: ~~docling-pdf continues docling-parse's version line (ledger L21 supersedes the original row)~~ _(L285, L290: the first release is `0.1.0`, a 0.x version because the ABI is not final; `DPDF_ABI_VERSION` stays `0`; ABI 1 comes with `1.0.0`)_ |

The rename is Step 2a (§14). Until the C ABI slice exists, the old pybind11 module keeps working under the new package name.

---

## 3. Architecture and the one API spec

```text
  Python (nanobind)      C++ users           Rust (sys + safe)      others (Java, …, later)
        \                    |                     |                      |
         +-- binds --> C++ SDK (header-only)       |                      |
                             |                     |                      |
                             v                     v                      v
            C ABI: libdocling_pdf — the single stable boundary, the only exported symbols
                             |
            native core (C++, internal, unstable): decode → derive cells → finalize → Page storage
```

- **L6/L7.** The C ABI is the single stable boundary, in v1. The header-only C++ SDK is written **only against the C ABI** and is the public C++ API. nanobind binds the **SDK classes**, never core internals. Rust and other languages bind the C ABI. No binding has a private path to the core (R5).
- **L9.** Canonical page content is **native owned storage** built from the existing containers at finalization. The C ABI exposes it as fixed-width **column descriptors**; the SDK and every binding read those same allocations. There is no serialization on the access path. `PageData`/FlatBuffers persistence is out of v1 (L10).
- **One API spec.** `docs/api/spec.md` (created in Step 3b, extended by every slice) lists every public type, member, parameter name and default, error and lifetime rule once. The C header, the SDK, the Python stubs and the Rust crate are checked against it in review, and one conformance fixture set (`tests/conformance/`) runs through C, C++, Python and later Rust. Allowed per-language idioms: iterators, context managers, operators and dunders, keyword arguments, `Result`/exceptions, array protocols, and pure-binding conveniences such as `to_pil()`. A language may not add a capability, rename a member or change a default.

### Normative rules (all surfaces)

1. **Numbering (U8, L8, L10).** Every user-visible page reference is 1-based: inputs, outputs, destinations, selections, insertion positions, handles, errors. Collections are addressed by page number, not by sequence index. Internal offsets stay 0-based and are converted **once, at the C ABI**. No public page-0 or page-minus-1 sentinel; end of iteration is a typed state. Sole exception: `docling_pdf.compat.pypdf`, 0-based by pypdf contract (§7.3). Non-page indices (table rows) are 0-based in every language. Inventory and migration: §10.
2. **Ownership (L6, R4).** Every handle is reference-counted: `dpdf_<type>_retain` / `dpdf_<type>_release`. A view (column descriptor, string span, image pixels) is valid while its owner handle is retained. A binding that exports a view (ndarray, memoryview, `std::span`-like view, Rust slice) **retains the owner for the view's own lifetime**. A C++ `std::span` or Rust `&[T]` borrows from a column view that retains the owner and lives no longer than that column view (§4, §9.2, §9.4). `close()` on a wrapper releases only the wrapper's own reference and makes further calls on that wrapper fail with `DPDF_ERR_CLOSED`; storage dies at the last release.
3. **Errors.** Every function returns `dpdf_status` and catches every C++ exception; nothing throws across `extern "C"` or escapes a worker thread (D-R7). Detail is returned through an optional `dpdf_error_t**` out-parameter (category, message, page number if any), itself a released handle. Categories: load `password | damaged | unsupported | io | unknown` (`src/parse/qpdf/load_error.h:16-20`, with `password_supplied`); edit `invalid_edit | stale_handle | write` (`src/edit/edit_error.h`); general `invalid_argument | missing_content | closed | cancelled | fatal | internal`. Bindings map categories to one exception/error type each, with the same names.
4. **ABI evolution (M3b).** No public structs except fixed-width descriptors; extend by adding functions. `dpdf_abi_version()` plus a compile-time macro; wrappers reject an incompatible library at load. Hidden visibility; only `dpdf_*` is exported. No callbacks in the v1 ABI except the write sink and the log callback, both documented as non-reentrant.
5. **No process-state changes.** No call changes the process locale (D-K9, §13.3) or global log level other than through `dpdf_set_log_level`.

---

## 4. Object model

| Concept | Role |
|---|---|
| `Source` | Immutable bytes plus password candidates (today's `pdf_source`, `src/edit/import_document.h:21`). Feeds `Parser` and `PdfEditor`. |
| `Parser`, `Run`, `PageRequest`, `PageResult`, `DocumentId` | Bulk front door (§6). |
| `PdfEditor`, `PageHandle` | Editor front door (§7). |
| `Page` | Immutable result of one page decode; content tables, queries, render (below). |
| `DocumentInfo` | Document-level data: the union of the parser's annotations (form, language, XMP, outline, structure) and the editor's reads (info dict, encryption, permissions, page labels, named and open destinations, viewer settings, attachment metadata, script names) — rev 2 D-R3. One native implementation; the two outline readers (`src/parse/qpdf/outline.h`, `src/edit/outline_ops.h`) merge. Exposed through typed accessors and the same table descriptors as page content. |
| `Image` | Rendered pixels: width, height, stride, pixel-format enum, owned buffer. |
| `EncodedImage` | An image as the PDF stores it: format enum, color-model enum, size, placement box, bytes (D-N8). No PIL mode strings in native types (rev 2 C17; also `page_image.h:40,400`). _(L79 A2: the bytes are the legacy `get_image_as_bytes` bytes, honestly labelled; a Flate-only image comes back as a JPEG re-encode, CCITT and JBIG2 as their codec bytes; spec §9.)_ |
| `RenderContext` | Render caches (D-N6). _(L80: withdrawn by L62 (4); no public `RenderContext`, render caches are per call or per worker, §8.)_ |

### `Page`

Holds identity (document, 1-based number), geometry (five boxes, rotation, user unit, cell frame), content tables, optional render closure, optional encoded image bytes, timings and recovery diagnostics. It retains no decoder, QPDF object or handle, source buffer or resource object (§8).

```cpp
namespace docling_pdf {
class Page {                                    // copy = retain, destructor = release
public:
    int number() const;                          // 1-based
    Geometry geometry() const;
    bool is_renderable() const;

    CellTable cells(CellKind) const;             // CHAR | WORD | LINE: columns + per-row views
    ShapeTable shapes() const;                   // per painted path: points (per-row spans, L70), bounds, graphics state
    ImageTable images() const;                   // bitmap placements and metadata (always)
    std::vector<EncodedImage> encoded_images() const;   // needs keep_image_bytes, else missing_content
    WidgetTable widgets() const;  LinkTable hyperlinks() const;  AnnotationTable annotations() const;

    Image render(const RenderConfig&) const;     // per-call caches (L80)
    // Image render(const RenderConfig&, RenderContext&) const;  // withdrawn (L80, L62 (4))
    std::string text(TextMode) const;            // PLAIN | LAYOUT (landed pdf_text_layout algorithm)
    bool intersects(Rect, ContentMask) const;
    Lines shape_lines(const ShapeLineOptions& = {}) const;
    Rects connected_shape_bounds(double tolerance = 0) const;
    Timings timings() const;  Diagnostics diagnostics() const;
};
}
```

- **Tables** are column sets. A column is `{ptr, len, stride, dtype}`; text is `{uint32 offsets, utf8 blob}`; fonts are an interned table plus an index column. Python sees `page.cells(WORD).x0` as a read-only array and `page.cells(WORD)[i].text` as a per-row view; C++ and Rust see an owning, indexed and iterable column view that honours `stride`, and a contiguous `std::span`/`&[T]` only when the descriptor is contiguous (today's `page_cell` stores fields side by side, so `x0` values are `sizeof(page_cell)` apart, `page_cell.h:57-91`). Strided columns over today's array-of-structs cells are allowed in the first slice; contiguous columns and a text arena are introduced only where the slice measures a benefit, and the old store is then removed (no two full cell stores). While the text arena is deferred, text crosses as a bulk table of borrowed `{ptr, len}` spans.
- **Cell fields** include everything the landed code produces: text, bbox and quad, font, direction, ligature and space flags, `space_width` (required by `text(LAYOUT)`, `docling_editor.h:1106-1117`), clip box, marked-content id and artifact linkage, and the fields from #488/#490 (`text_char_spacing`, `source_glyph_code`, `text_was_normalized`, `omit_from_text_runs`; A §5).
- **`shapes()`** is the public replacement for Docling's private `_require_page_decoder().get_page_shapes()` (A, E, FC2): individual path geometry and per-path bounds, not only connected-component bounds.
- Coordinates: bottom-left origin, relative to the page boundary, rotated by `/Rotate`; one frame for cells, shapes and queries (rev 2 C10), and (5c part 2, L197) the page boxes and the destination points (on the crop box, L202); `from_user_space`/`to_user_space` map to and from PDF user space, the editor's frame.

---

## 5. Decode options and rendering

```cpp
struct DecodeOptions {
    bool renderable = false;                     // keep the render closure
    // std::optional<double> render_target_ppu;  // withdrawn (L80): derived from the eager RenderConfig (D-N7), not a public option
    bool keep_image_bytes = false;               // D-R5
    // bool keep_shapes = true;                  // only if O1 justifies it
    DecodeTuning tuning;                         // sanitization, duplicate removal, ActualText, normalization, clips, page boundary
};
```

Char, word and line cells are always kept; shapes are kept unless O1 adds the opt-out (rev 2 D-R1; the cost shares are re-measured in Step 3a because #490 rewrote cell contraction, A §5). `renderable` implies shapes, embedded font programs, decoded samples and the encoded bytes the redecoder needs, shared by `shared_ptr` where buffers coincide. Asking for content that was not decoded returns `missing_content`, never an empty result. Every "re-decode" produces a new `Page` (rev 2 §3 table still holds, minus its `data()` rows).

**Rendering contract (rev 2 §3, kept).** `RenderConfig` is per call. A request may carry an eager `RenderConfig` that the worker renders before enqueueing. Crop is native (today a PIL crop, `pdf_parser.py:1752-1767`). A finer render after a reduced decode re-decodes from held encoded bytes; a coarser one reuses samples.

---

## 6. Parser

```cpp
docling_pdf::Parser parser({.threads = 8, .max_pending_results = 32});
DocumentId doc = parser.load(Source::from_file("in.pdf", {.password = "…"}));   // typed load error on failure
DocumentInfo info = parser.document_info(doc);                                  // lazy, no page decode
for (PageResult r : parser.run({PageRequest::pages(doc, {1, 3, 5}, opts)})) {
    if (!r) { handle(r.error()); continue; }                                    // page error, run continues
    consume(r.page());
}
parser.unload(doc);
```

- **Loading** is synchronous and reports `page_count` and typed load errors (rev 2 C2). Input is copied **exactly once** into the library (today one native copy, `docling_threaded_base.h:395-397`, plus a stream-dependent Python read). `dpdf_page_count(Source)` stays a cheap function without a full load (today only a static on the legacy `pdf_parser` binding, `app/pybind_parse.cpp:791,814`).
- **Running.** `PageRequest` = document, selection (all, inclusive 1-based range, or explicit 1-based numbers, sorted and de-duplicated as today), `DecodeOptions`, optional eager `RenderConfig`. Options become per request (today fixed per parser). Tasks are `{request, page}`; no cursor scheduler (L60 b5, L62). One active run per parser, single consumer, completion order with **no order promised** for any thread count, within or across documents; each result names its document and page (L62). Requests in one run must not select the same (document, page) (L62). Starting a new run detaches the previous terminal handle: it keeps returning its terminal state and cannot affect the new run (L62). `next()` yields `PAGE | PAGE_ERROR | DONE | CANCELLED
  | FATAL`. `Run::total()` is the selection size; `Run::cancel(doc)` is today's per-document cancel (D-N13);
  destroying the parser cancels, wakes blocked producers and joins (today's `shutdown_workers`).
- **Retries** to gain a capability are new requests; returned values survive `unload()`.
- **Concurrency.** Different pages may be queried and rendered concurrently; same-page concurrency only after the closure audit certifies `const`-safety. Bindings release the GIL around `next()` and native work.
- `do_thread_safe` is not public (rev 2 §9). `release_native_memory_every_n_pages` becomes a public option in all four languages (L184 (3), supersedes "not public").

---

## 7. PdfEditor

### 7.1 Contract

`PdfEditor` is rev 2's `Document` under the name used today in Python, and the editor class in **every** language (L5, L10). It is the native `docling_editor` (`src/pybind/docling_editor.h`) made public through the C ABI. There is no second editor API.

```cpp
auto ed = docling_pdf::PdfEditor::open(Source::from_file("in.pdf"), {.strict = false, .read_only = false});
Page p = ed.page(1, {.renderable = true});      // synchronous, decoded under the lock, independent of later edits
PageHandle h = ed.page_handle(1);               // {page number, generation}
ed.rotate_page(h, 90);
ed.append(Source::from_bytes(other), {.pages = {1, 3}, .outline_item = "Appendix"});
Source snapshot = ed.source();                  // D-N16: feeds Parser::load
ed.write_to(sink, output_options);              // or write_to_buffer() / write_to_path()
```

- **States, lock, isolation** as PR #467 defines them: one recursive lock per editor, no shared QPDF between editors; what crosses between editors is a `Source`.
- **Page reads** run the shared pipeline (D-N1) on the live QPDF under the lock and finalize before the lock is released (§8). No per-page cache.
- **Handles** carry a generation; a stale one fails with `stale_handle`. Every page-taking call checks owner and generation in the locked native call; calls that create pages return the new handle from that call. Today `render_page` and `ANY_GENERATION` bypass the check (`docling_editor.h:57-60,1138-1147`); both go.
- **Atomic edits.** A failed edit changes nothing: the whole request is validated before the first mutation. _(L62: overclaimed for failures after validation, e.g. `append_pages` inserts page by page; 4e states and tests the guarantee per failure class.)_
- **The seven compat-only behaviours (F, FC6) are parameters of this contract**, so no adapter needs private API:
  1. `open(…, strict)` — strict structural validation (`validate_strict`, `edit_bindings.h:226`);
  2. `append(…, outline_item)` — appended pages under a new parent bookmark;
  3. `overlay_page(…, crop, expand)` — clip to the source CropBox, expand the MediaBox;
  4. `remove_page(…, detach_references)`;
  5. `add_annotation(…)` returns the created annotation;
  6. `preserve_page_labels` option (today a `pdf_writer` constructor flag, `pdf_writer.h:102-104`);
  7. `open(…, read_only)` — editing calls fail with `invalid_edit` (today a separate native class, `pdf_reader.h`).
- **Raw-object inspection (L12 D3).** Bounded read-only `object_json(object_number, depth)`, `trailer()` and `root_object()` as named calls (not today's `0`/`-1` sentinels, `edit_bindings.h:952-963`), and `is_modified()` (today `is_editing`, `pdf_editor.py:128-130,175-194`).
- Native `unsupported` already exists for edits (`form_ops.h:478`, A §6); it joins the shared category list.

### 7.2 Semantics that move native (U1)

Today these live only in Python (rev 2 C16, plus TOC layout and XMP found by F and A-Q6). A Rust or C++ user needs them, so each becomes native in the editor slices (Step 4f):

| Semantics | Today | Native contract |
|---|---|---|
| Password candidates and output encoding | `_pdf_password.py` (SASLprep + NFKC; legacy revisions Latin-1 with UTF-8 fallback, `:50-53`) | Native; SASLprep tables per O6 |
| Values for annotations and viewer settings | `_pdf_syntax` builds PDF-syntax strings (`_pdf_document.py:116-220`) | Typed values or versioned JSON specs with a published JSON Schema (rev 2 D-N5); no caller-built PDF syntax |
| Safe file replacement (mode, ownership, ACL, symlink, fsync, rename) | `_pdf_output.py` | `write_to_path`, implemented once |
| TOC page layout | `_add_table_of_contents` (`_pdf_document.py:1388-1474`) | Native |
| XMP encoding detection | `_decode_xmp`, `_set_xmp_metadata` (`:178-203,1172-1180`) | Native |
| Image import | Pillow (`_pdf_images.py`) | Native accepts JPEG/JPX pass-through and raw pixel buffers; PNG/TIFF/GIF decoding, EXIF orientation, multi-frame stay binding conveniences |

### 7.3 pypdf compat module (Python only, the sole 0-based exception)

`docling_pdf.compat.pypdf` keeps `PdfReader` and `PdfWriter` as a **frozen pypdf 6.21.1 subset**, pure Python over the public `PdfEditor` (≈900 lines today: `pdf_reader.py`, `pdf_writer.py`, `_pdf_compat.py` and the pypdf-shaped page classes in `_pdf_document.py:392-703`). It translates indices and arguments, holds no PDF semantics and uses no private API. pypdf stays a dev-only dependency; the signature-parity test (`test_unit_pdf_compat.py:62-104`) stays; the pin moves only on user demand. No other language gets a pypdf shim. The native `pdf_reader.h`/`pdf_writer.h` facades and the three-class binding template (`edit_bindings.h:1000-1031`) disappear with the pybind11 module.

---

## 8. Page finalization and closure audit

One boundary for both page sources (rev 2 §6, kept):

```text
page source (isolated one-page document | live editor document under its lock)
  -> decode -> derive word/line cells -> optional eager render (worker render caches; L80)
  -> move post-decode state into Page storage            <- finalization
  -> destroy decoder, resources, QPDF handles, one-page QPDF and buffer
  -> publish Page (enqueue | return, then release the lock)
```

Page storage reuses the page-item and render-instruction containers. It must not hold page shapes and render geometry as independent full copies (rev 2 C7; today `pdf_decoder<PAGE>` holds `page_cells`, `char_cells`, `cells`, `word_cells`, `line_cells`, `page_shapes`, `shapes`, `page_images`, `images` and `instructions`, A C7); O5 decides how.

**Closure audit** (gate on Steps 3a and 4c): (1) every retained buffer is heap-owned and detached from QPDF — still to certify: `page_image` stream buffers, soft masks, palettes, `tint_colorspace`, the bitmap redecoder's captures, Type3 programs, patterns, shadings, `marked_content_artifact`; (2) nothing a finished `Page` reads is parser-, editor- or `thread_local`-scoped — including the two caches rev 2 missed: the process-wide mutable `freetype_font_cache::default_cache()` (`freetype_font_cache.h:67-72,209`) and the `thread_local` CMYK memo (`blend2d_renderer.h:1656-1672`) (A C8) _(L62: both are certified in place with a written reason, not moved: the memo is pure and page-independent, the font cache is process-wide behind one mutex)_; (3) no lazy QPDF access from `render`, `text`, tables or queries; (4) worker containment (D-R7); (5) proof under ASan/UBSan: decode → finalize → destroy everything else → render and query; for the editor path, decode → finalize → edit the same page → results equal those taken before the edit.

**Item 2, certified in place (4c.2; L62 (4), L80, `review/step4c-scoping.md` §3.7, `review/step4c1-implementation-report.md` §6).** Neither cache is moved and no code changed:

- *CMYK memo* (`blend2d_renderer.h:1656-1715`, `cmyk_bytes_to_rgb`): two plain, zero-initialised `thread_local` arrays with no destructor. It memoises a pure function of the four sample bytes and the convention and stores only results that survive the 3-byte round trip, so a hit returns exactly what recomputing returns and cannot change a pixel. It holds no page data and no pointer (a key is the sample bytes) and has no lifetime or teardown order (the MinGW TLS reason for moving it went with MinGW in 2e). A finished page rendered on any thread, at any time, after every other object is gone, reads correct values. Cost: a fixed 48 KB per rendering thread, caller threads and eager workers included.
- *System-font cache and resolver* (`freetype_font_cache::default_cache()`, `freetype_font_cache.h:209`, every mutation under `mutex_`; `blend2d_font_resolver::default_resolver()`, `blend2d_font_resolver.h:307-316`, its index built once under `std::call_once`, its caches under `std::shared_mutex`): function-local statics with thread-safe initialisation that live until process exit. They hold system font files only, never page data, so no page dangles into them and they outlive every page; a caller-side render and the eager worker render read the same resolver. Caveat, pre-existing (B36): the FreeType cache opens at most 24 system files and then refuses new ones without evicting, so a render can depend on what the process rendered before.
- *Not owned by the page*: the embedded-font, FreeType and glyph-box caches and the canvas pool are created per renderer (caller-side) or per worker (eager render); the eager workers' engine-level embedded-font cache is keyed by a content hash of the font bytes and locked, as the renderer engine's.
- *No public `RenderContext`*: per-call caches cost what the eager worker's warm caches save after the first render of the process (63–64 ms against 64 ms, scoping probe 3).
- *Same-page concurrency*: a render builds its own renderer and only reads the page; certified under TSan in 4c.1 (four threads on one page after four eager-render workers), so one page may be used from any number of threads (spec §1.4).

Item (5) for the parser path gained 4c.2's ASan/UBSan run: the eager image shared by page and `Image`, a crop's copy and an `EncodedImage`'s bytes read after the page, run, parser and source are gone (spec §10 `view_after_release`). With 3a.3's certifications (items (1)–(5), parser path, `review/step3a3-implementation-report.md` §5) and 4b.2's page text (item (3)), the parser-path audit is complete; the editor path (items (1), (3) and (5)) is 4e's.

---

## 9. Binding boundary

### 9.1 C ABI handle families

```text
lib        abi_version / set_log_level / set_log_callback / page_count(source)
error      category / message / page_number / release
source     from_file / from_bytes / retain / release
parser     create / load / document_info / unload / retain / release
run        create(parser, requests) / total / next / cancel_document / cancel / release
page       number / geometry / is_renderable / table(kind) / column(table, field) / row_count /
           encoded_images / render / render_with_context / text / intersects / shape_lines /
           connected_bounds / timings / diagnostics / retain / release
image      info / pixels / retain / release          encoded_image  info / bytes / retain / release
render_ctx create / release                          doc_info       section accessors / tables / retain / release
editor     open / create_empty / page / page_handle / <edit operations> / info / source /
           object_json / trailer / root_object / is_modified /
           write_to_buffer / write_to_sink / write_to_path / retain / release
```

_(L80: `render_with_context` and `render_ctx` are withdrawn by L62 (4); `render` takes a render config (4c.1); `encoded_images` is `encoded_image_count` / `encoded_image(index)` (4c.2).)_

Column and table descriptors are plain fixed-width structs filled by the call; the owner is the page (or `DocumentInfo`) handle, under §3 rule 2. Editor mutation specs that are large and still evolving cross as versioned JSON validated against a published schema at the ABI (D-N5); the SDK and bindings expose typed builders, never raw JSON, as their input shape (B I18).

The **plain-C consumer test** (`tests/c/`) compiles the installed header with a C compiler (not C++), links the shared library and runs the vertical-slice conformance fixture; it is the guard that the boundary stays C (M1, M3c). It is in CI from Step 3b.

### 9.2 C++ SDK

Header-only over `docling_pdf.h`: RAII classes with the §4 names, exceptions mapped from categories, owning view types (a column view holds a `Page` reference, is indexed and iterable and honours `stride`; `std::span` only for contiguous descriptors, §4), iterators over `Run`. No STL type or exception crosses the shared library boundary; the SDK may use them internally.

### 9.3 Python (nanobind)

`docling_pdf._native` binds the SDK classes 1:1; `docling_pdf/__init__.py` re-exports them. Columns are `nb::ndarray` objects with an explicit owner capsule that retains the page (nanobind copies when no owner is set, D §3.4); read-only. `Image` exposes the buffer protocol; `to_pil()` is a convenience. Context managers call `close()` (§3 rule 2). `copy`/`deepcopy` of an immutable `Page` or view return a new wrapper that retains the same handle and has its own close state; `Parser`, `Run` and `PdfEditor` reject `copy`/`deepcopy`. Stubs come from `nanobind.stubgen` on a native Linux job and ship with `py.typed`. No pydantic integration in docling-pdf (L3). No free-threaded wheels in v1 (L10); the GIL is released around native work. Python-only conveniences: Pillow conversions and image-import decoding, and the pypdf compat module.

### 9.4 Rust

`docling-pdf-sys` (bindgen) and the safe `docling-pdf` crate: `Clone` = retain, `Drop` = release, stride-aware column views borrowed from a retained owner (`&[T]` only for contiguous descriptors), `Iterator<Item = Result<Page, Error>>`, `PdfEditor`. `Page: Send` once storage is immutable; no `Sync` claim before same-page concurrency is certified. Starts at Step 4a and joins every later slice's conformance run.

---

## 10. Page-number inventory and migration (U8, R7)

| Surface today | Base today | Evidence | Target |
|---|---|---|---|
| Threaded result `page_number` | native 0-based, Python `+1` | `pdf_parser.py:1483` | `Page::number()` 1-based, converted in the C ABI |
| End-of-stream result | native `-1`, Python `0` | `docling_threaded_base.h:860-866`; `pdf_parser.py:2062,2072` | typed `DONE` state |
| Load selection `page_numbers` / `page_range` | 1-based (inclusive range) | `pdf_parser.py:1922-1925` | unchanged |
| Raw decoder `get_page_number` | 0-based | `app/pybind_parse.cpp:621-622` | removed with the binding (Step 5b) |
| Legacy `PdfDocument.unload_pages(range)` | half-open range | `pdf_parser.py:1104-1106` | removed (Step 1b) |
| Native editor page arguments | 0-based | `docling_editor.h:57` | 1-based at the C ABI |
| Native `render_page` | 1-based, no generation | `docling_editor.h:1138-1147` | replaced by `page(n).render()` |
| Python `PdfEditor` page arguments | 1-based via `_page_no_index` | `pdf_editor.py:209-230` | native 1-based; wrapper conversion deleted |
| Insertion positions | Python `before_page_no` 1-based, native index 0-based | `pdf_editor.py:423-448` | 1-based `before`; `page_count + 1` appends |
| Editor destinations (outline, links, named, open) | 0-based `page` | `src/edit/object_json.h:140-147`; converted by `_one_based_target`, `pdf_editor.py:67-77` | 1-based in `DocumentInfo` and specs |
| Form widget page lists | 0-based | `src/edit/form_ops.h:330-337`; converted at `pdf_editor.py:287` | 1-based |
| Page-label ranges `set_page_label(from, to, …)` | native 0-based | `docling_editor.h:247`; `pdf_editor.py:583-584` | 1-based |
| `page_labels` | `list[str]` by 0-based position | `_pdf_document.py:888-892` | `DocumentInfo.page_label(n)` by page number |
| Parser outline / structure `page_no` | 1-based | `src/parse/qpdf/outline.h:70-84`; `structure.h:28` | unchanged (merge must not add 1 twice) |
| Errors naming a page | mixed | — | 1-based `page_number` in `dpdf_error` |
| pypdf compat (`pages[0]`, negative indices, slices, `insert_page(index)`) | 0-based | `_pdf_document.py:660-703` | 0-based (sole exception), translated at the compat boundary |

Each row's conversion lands in the slice that exposes the surface (Step 4). Conformance fixture: first page, last page, non-contiguous selection, insert at the end, destination round-trip, widget page list, compat `pages[0]` and `pages[-1]` against `PdfEditor.page(1)` and `page(n)`.

---

## 11. Docling and docling-core (U2, L3, R1)

- **docling-pdf's obligation:** public, documented, cheap accessors (tables, per-row views, `shapes()`, render, encoded images, `DocumentInfo`); no docling-core import anywhere in the repo, tests included, by the end of Step 5b. Until then docling-core and pydantic are **runtime** dependencies: `pdf_parser.py:22-42` imports them at module load and `get_page()` builds `SegmentedPdfPage` (`:1585-1591`).
- **Docling-side transitional adapter (L10 Q9, R1).** Docling may fill real docling-core objects from docling-pdf tables while native consumption is not ready. It is **labelled transitional and does not satisfy U2.** A faithful adapter must keep per-instance mutable defaults (today `rgba_default.model_copy()` per cell, `pdf_parser.py:587-597`); C's 1.2 µs/cell figure is a simplified construction benchmark with a shared `rgba`, not a measured full-fidelity adapter (R8). The adapter is Docling's code.
- **U2 milestone (owned by Docling/docling-core, tracked in the ledger, not a docling-pdf step gate):** Docling consumes docling-pdf pages without whole-page pydantic reconstruction. Report C's route: docling-core structural protocols plus lazy native views, with Docling changes at its `isinstance(…, PdfTextCell)` sites, `Cluster.cells` typing, mutation sites and the deep copy in `get_cells_in_bbox`. Docling owns the test checklist.
- **Docling migration notes** (for the Docling PR, from A and E): `get_page_shapes` → `Page::shapes()`; Docling at `4c0a96de` already consumes through `iterate_results` and stops with `cancel()` then `unload()` (no `has_tasks`/`get_task` drain, `docling_parse_backend.py:455,463-471`) → `iterate_results` becomes the `Run` iterator, `cancel` becomes `Run::cancel(doc)`; `release_native_memory_every_n_pages` (a Docling CLI option) and `DecodeConfig(enforce_same_font=…)` disappear; `ContentConfig`/`ContentLevel` disappear (content is always held, access is lazy); the `PdfTableOfContents` re-export disappears; the DrawingML rasterizer uses `Parser` plus `render`.

---

## 12. Legacy removal (U3, L4, R2, R3, R5, L10 Q8)

### 12.1 Step 1a — REMOVE-NOW and CLI apps

From E §2–3, corrected by R3, FC5 and the rev 3 validation (E1–E4). Every path below was checked with `git grep` at `ef21581`.

- **Delete** `app/{parse,render,analyse,parse_fonts,page_images}.cpp`; `src/render/naive_renderer.h` **in the same commit as `render.exe`** (`app/render.cpp:631` instantiates `pdflib::renderer<pdflib::NAIVE>`); `src/parse/parser.h` (`plib::parser`); `src/parse/utils/bitmap/bitmap_exporter.h` (only `render.cpp`/`analyse.cpp` include it); `src/parse/qpdf/qpdf_compat.h`; `cmake/extlib_qpdf_v10.cmake`, `cmake/extlib_qpdf_v11.cmake`, `cmake/extlib_pybind11.cmake` (A7); `.github/workflows/rhel.yml` (A8) and the RHEL 9 / qpdf 10 `.github/scripts/build_rhel.sh` (V1; Q13 rules out RHEL 9, so it cannot build after the shim goes); `docs/PDF32000_2008.pdf` (A9); `docs/legacy/` (A10); `docs/performance_benchmarks/{amd_ryzen_7_9800x3d_8-core_processor_performance-dataset-bo767,apple_m3_max_performance-dataset-bo767_render}/` (A11); `scripts/export_dclx.py` (E D5); `.plans/planned/` (E D3).
- **Edit**
  - `CMakeLists.txt`: the app-target blocks `:182-215` except the `run_scaling.exe` lines; the commented `extlib_qpdf_v11` include (`:139`); the commented `docling_parse` module lines (`:287,290,293,296,299,320`); the `parse` STATIC library from `app/parse.cpp`, which contains `main()` (`:221-229`), becomes an INTERFACE target `docling_pdf_core`, and its users (`pdf_parsers` `:291,300`, `threaded_cancellation` `:305`) link that.
  - `src/render.h:6` (drop the include) and `src/render/template_renderer.h:19` (drop the `NAIVE` enumerator; keep `BLEND2D`).
  - `src/parse.h`: drop `#include <parse/parser.h>` (`:145`); move `<cxxopts.hpp>` (`:29`, after `nlohmann/json.hpp`, PR #248) into `app/run_scaling.cpp`, the only remaining `cxxopts` user.
  - `qpdf_compat.h` users (a passthrough on qpdf ≥ 11, `qpdf_compat.h:17-19`; RHEL 10 ships 11.8): drop the include from `stream_decoder.h:15`, `annots.h:14`, `stream_filters.h:42`, `page_font.h:10`, `page_xobject_image.h:14`, and unwrap every `to_shared_ptr(expr)` to `expr` at `stream_decoder.h:262`, `annots.h:87`, `stream_filters.h:165`, `page_font.h:1828` (comment), `:1842`, `pdf_decoders/stream.h:1264`, `page_xobject_image.h:57,535,687,1039,1052,1127,1141`.
  - `src/parse/page_item_sanitators/cells.h:169,1634` (legacy `sanitize_bbox` overload, A2); `src/parse/pdf_resources/page_font/cmap.h:84,493,901` (`populate_range_mapping_legacy`, A3).
  - `app/pybind_parse.cpp:1001,1258,1539`: the three `get_document_timings` bindings (A6; the C++ method stays for `tests/cpp/test_structure_concurrency.cpp`).
  - `.github/workflows/ci.yml:36-38`: the `rhel-build` job (no other job needs it).
  - `MANIFEST.in`: add `prune tests/data` after `recursive-include tests *` (A13).
  - Stale `tests/tools/` references (A12): `tests/README.md:129-130,220-235,315,321,591-598`, `tests/constants.py:17`, `tests/groundtruth_io.py:19`, `tests/regression_page_selection.py:3`.
  - `README.md`: the `parse.exe` section (`:341-360`, keeping the build command) and the `docs/legacy` link (`:329`); `docs/performance_benchmarks.md:127` (the other `docs/legacy` link).
- **Keep** `get_thread_safe_page_buffer` (`document.h:100,418`): `make_thread_safe_page_decoder` calls it (`:551`), and the threaded parser, renderer and `run_scaling.cpp` use that factory (E §4.2's "no callers" was wrong, E1). Keep `USE_SYSTEM_DEPS` and every system branch in `cmake/extlib_*.cmake` (L11; reshaped in Step 2e, §13.4). `run_scaling.exe` stays: it is the published native benchmark driver.

### 12.2 Step 1b — non-threaded facade

Delete `DoclingPdfParser`, `PdfDocument` (`pdf_parser.py:979-1433`), the native `pdf_parser` binding (`app/pybind_parse.cpp:776-1072`), `src/pybind/docling_parser.h`, and the random-access decoder cache in `pdf_decoder<DOCUMENT>` with its `do_thread_safe = false` branch and duplicated `get_meta_xml`/ `get_table_of_contents` (E B4; callers: three C++ probes, ported to `make_thread_safe_page_decoder`). Before that:

- **Groundtruth (R2).** Port the writer in `tests/test_regression_parse.py:594-677` to the threaded parser. **Existing truth is not regenerated**; the pinned dataset and hashes stay. `tests/test_regression_threaded_parse.py:197-210` already compares threaded output to the same truth and is the parity gate. docling-core and pydantic remain **runtime** dependencies until Step 5b (§11). Annotations/TOC truth has no in-repo writer (R2 corrects E §1.3).
- Port the 36 test files, starting with `tests/pdf_builder.py::parse_page` (16 users); delete the facade's own lifecycle tests (E §4.1). Port or drop the single-threaded arms of the benchmark scripts.
- Static page count and log level move to module-level functions (they are the only reasons three tests and two scripts construct `pdf_parser`, E §4.1).
- **Keep** `has_tasks`/`get_task`: `iterate_results` uses them (`pdf_parser.py:2059-2063`); Docling no longer calls them directly (§11). They go in Step 4a, when the `Run` iterator replaces them (R5).
- `docling_parse/visualize.py` and `docs/visualisations/` are deleted (it builds docling-core `SegmentedPdfPage` images; E D6), together with the README section that shows them (`README.md:12-56`) and the README's facade examples.

### 12.3 Later removals

| Item | Goes in | Replacement |
|---|---|---|
| `has_tasks`/`get_task`, the `_threaded_pdf_parser`/`_threaded_pdf_renderer` split, `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe` _(amended: the memory option and `native_memory.h` stay, L184 (3); `do_thread_safe` went in 5b, L170; the split waits for D4; see "Amendments after step 5b")_ | 4a | `Run`, per-request options |
| `setlocale` in `__init__.py` | 2d, after the native gate | §13.3 |
| Python import in `docling_resources.h:40` | 2b | library-relative assets (D-N14) |
| pybind11 module, raw `PdfPageDecoder` and getter bindings, `_to_*_from_decoder`, `segmented_page_from_decoder`, `ContentLevel`/`ContentConfig`, pydantic models, deprecated `decode_config` fields (`config.h:40-47`), `pybind11_json.h`, `pdf_reader.h`/`pdf_writer.h` | 5b | the nanobind API |
| `docling-core`, `pydantic`, `pybind11` dependencies | 5a (test imports), 5b (runtime, build; repository-wide no-`docling_core` gate) | — |
| Duplicate outline readers | 4d | one `DocumentInfo` reader |

### 12.4 Retained capabilities

| Current | Successor |
|---|---|
| `scheduled_page_count`, `all_scheduled_work_completed()` | `Run::total()`, `Run` state |
| `page_count(doc_key)`, static page count | `Parser` load result; `dpdf_page_count(Source)` |
| `cancel(doc_key)`, `unload`, `unload_all` | `Run::cancel(doc)`, `Parser::unload`, convenience `unload_all` |
| `set_loglevel` / `loglevel` arguments | `dpdf_set_log_level` and log callback (D-R4) |
| `get_annotations`, `get_meta`, `get_table_of_contents`, `get_structure` | `DocumentInfo` |
| `get_marked_content`, `get_page_marked_content` | per-cell marked-content columns joined with `DocumentInfo.structure` |
| `PageParseResult.get_page()` (→ `SegmentedPdfPage`) | `Page` tables |
| `_require_page_decoder().get_page_shapes()` (Docling, private) | `Page::shapes()` |
| `has_image()`, `get_image(scale / canvas_size / cropbox)` | `is_renderable()`, `render(RenderConfig{scale \| canvas, crop})` |
| `get_timings()`, `get_decoder_timings()` | `Page::timings()` |
| `take_load_error()` | typed error at load |
| `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes` | `intersects`, `shape_lines`, `connected_shape_bounds` |
| `PdfEditor.extract_text(mode)`, `render_page`, `get_page`, page images | `page(n).text(mode)`, `page(n).render(cfg)`, `page_handle(n)` / `page(n)`, `encoded_images()` |
| `PdfEditor.get_object`, `trailer`, `root_object`, `is_modified` | `object_json`, `trailer()`, `root_object()`, `is_modified()` (§7.1, L12 D3) |
| `get_source()` / `pdf_source` | `PdfEditor::source()` |
| `_export_render_instructions_json`, `_export_bitmap_artifacts` | internal debug tooling (the render regression uses them) |

---

## 13. Platform, build and packaging

### 13.1 Build

The engine stays header-only behind `docling_pdf_core`; `docling_pdf` (shared) exports only `dpdf_*`. Python is an optional CMake component: configuring the core, the C ABI and the C++ tests must not find Python (today `find_package(pybind11 CONFIG REQUIRED)` is unconditional, `CMakeLists.txt:285`, and `threaded_cancellation` links `pybind11::embed`, `:304-305`). `local_build.py` stops building every target through `--target=install` (`:131`). Python floor 3.11 (`pyproject.toml:31` says `>=3.10` today); one setuptools package declaration instead of two (`setup.py:16` and `pyproject.toml`).

### 13.2 Distribution

| Consumer | Artifact |
|---|---|
| C / C++ | header(s), `docling_pdf` shared library, CMake package `DoclingPdf` |
| Python | nanobind wheels for CPython ≥ 3.11 bundling the shared library and assets; wheel mode per O3 (linked per-version wheels for v1, L62); **no free-threaded wheels in v1** (L10) |
| Rust | crate that builds vendored source by default or links a compatible installed library; never downloads binaries |
| Java | not in v1 |

- **Windows amd64: MSVC with the `/MD` runtime** (L10 Q12), like win_arm64 today (`wheels.yml:322`; `/MD` via the forced Release configuration, `CMakeLists.txt:78-88`; verify the flags in 2e). This replaces MinGW-w64 and the three copied runtime DLLs (`wheels.yml:258-311`) and is required by nanobind split mode (D §3.1). Decided before the first nanobind slice (Step 2e).
- **Assets (D-N14).** 23 MB located relative to the loaded library (`dladdr` / `GetModuleHandleExW`, UTF-8 and wide paths as fixed in #468), overridable by API or `DOCLING_PDF_RESOURCES`.
- **System fonts.** Pin or record the fallback set used by conformance renders.
- Bundled third-party symbols (QPDF, Blend2D, FreeType, lcms2, libjpeg, OpenJPEG, JBIG2, zlib) stay hidden. This and the bundled-library artifact checks apply to the bundled build; a system-library build (§13.4) links those libraries shared.

### 13.3 Locale (D-N11 widened per A and FC7)

Today `docling_parse/__init__.py:26-31` switches `LC_NUMERIC` to `"C"` when the decimal point is not `.`. Locale- sensitive parsing at HEAD includes 12 raw `getNumericValue()` sites in the core and 5 calls in `src/edit`, raw `std::stod` in `pdf_function.h:734` and `base_font.h:422-425`, and QPDF helpers that parse reals through `atof` (e.g. `getArrayAsRectangle`, `page_ops.h:206`). Order: (1) route our own calls through the locale-safe wrapper (`utils/numeric.h`), keeping full-token validation in the Type-4 parser; (2) evaluate a per-thread C locale (`uselocale`/`newlocale` on POSIX, `_configthreadlocale` plus `setlocale` on Windows), installed at worker entry **and** at every native entry that parses on the caller's thread (editor methods, `load`, page count), which also covers QPDF-internal `atof`; the guard restores the caller's thread locale on exit, and the C ABI inherits it in 3b; (3) gate: under a comma-decimal `LC_NUMERIC`, a C++ test of the core (non-Python host) and a Python editor test pass and assert the process locale is unchanged; (4) only then delete the Python `setlocale`.

### 13.4 System-library build (L11, L12 D1, Q13)

Packagers such as RHEL AI must not bundle a library the system provides (L11), so `USE_SYSTEM_DEPS` stays. It becomes a **per-library opt-in switch, default bundled for every dependency** (L12 D1); the packager picks per library. Target: RHEL 10 only (Q13).

- System copies that RHEL 10 ships (CentOS Stream 10 AppStream/CRB, validation V2): qpdf 11.8.0, libjpeg-turbo 3.0.2, openjpeg2 2.5.2, lcms2 2.16, freetype 2.13.2, zlib-ng-compat; json, utf8cpp, cxxopts and loguru only in EPEL 10. Version floors come from these packages.
- Always bundled: Blend2D with asmjit (in neither RHEL 10 nor EPEL 10, and the renderer needs the pinned fork; its system branch in `extlib_blend2d.cmake:3-4` goes) and pdfium_jbig2.
- The code must build and pass against system qpdf 11.8 when that switch is on (bundled is 12.4.2, `extlib_qpdf_v12.cmake:22`).
- The render regression's byte comparison is not a gate for this build (codec versions differ; JPX artifacts are already compared through `raw_profile`, `tests/rendering_regression.py:150-161`).
- CI: a CentOS Stream 10 or UBI 10 job builds the wheel with the system switches on, runs the unit tests and the parse regression, and checks that the shared system libraries are linked. It lands with packaging in Step 2e (L12 D2).

### 13.5 Verification infrastructure without CI (L26)

Only an Apple Silicon MacBook is available, and nothing is pushed, so CI has never run. Steps whose exit names Windows, RHEL 10 or CI verify on these local routes first, and the report says which route produced the evidence. Docker images must be **arm64** (user rule).

| Target | Primary route (local) | Proves | Does not prove |
|---|---|---|---|
| RHEL 10 system-library build (§13.4) | `quay.io/centos/centos:stream10`, `linux/arm64`, in Rancher Desktop (VZ), with CRB and EPEL 10 enabled. Checked 2026-11-26: every §13.4 package is available (qpdf 11.8.0, openjpeg2 2.5.2 in CRB; lcms2 2.16, libjpeg-turbo 3.0.2, freetype 2.13.2, zlib-ng-compat 2.2.3, cmake 3.31.8, gcc 14.4 in AppStream; json 3.11.3, utf8cpp 4.0.5, cxxopts 3.3.1, loguru 2.2.0 in EPEL) | system switches, linking, unit tests and parse regression on aarch64 | x86_64 |
| Windows, MSVC `/MD` (win_arm64, win_amd64) | The user's **Windows 11 Pro ARM64 VM in a hypervisor**, driven from the Mac over SSH (`ssh windows-vm`, PowerShell login shell; key a dedicated SSH key; set up 2026-11-26 with `vmctl exec`/`file push` through the guest agent, hardened per L27: key-only sshd with `AllowUsers <user>@<host-ip>`, and the firewall rule admits only `<host-ip>`, the Mac's own address on the bridge). Code goes in by `git push`/`git bundle` over SSH into a clone on the VM's own disk; never computer use. Toolchain (VS Build Tools with ARM64 and x64 compilers, Windows SDK, git, CMake, x64 and arm64 CPython, uv) is installed over SSH with `winget` at the start of 2e. win_arm64 runs natively; win_amd64 is built with the x64 compilers and its tests run under Windows' x64 emulation | the MSVC build, `/MD`, the wheel contents (no MinGW DLLs), unit tests | native x86_64 execution |
| manylinux aarch64 wheel (3c, 5c) | `quay.io/pypa/manylinux_2_28_aarch64` (or the image `wheels.yml` pins) in Rancher Desktop, via `cibuildwheel --platform linux` or `docker run` | the Linux wheel build, `auditwheel` repair, unit tests on aarch64 | manylinux x86_64 |
| no-Python core build (2b) | CMake with Python disabled on the Mac (method recorded in the 2b.2 report); optionally the CentOS Stream 10 container without `python3` | — | — |

**Fallback, if a local route fails:** (1) for RHEL, `registry.access.redhat.com/ubi10/ubi` arm64 with the missing `-devel` packages taken from CentOS Stream 10; (2) for Windows, a fresh Windows 11 ARM VM in a hypervisor (the VZ backend cannot run Windows; the hypervisor's QEMU backend can). `dockur/windows-arm` in Docker is dropped: it needs `/dev/kvm`, which Rancher Desktop's VM does not offer, and the VM covers the same ground (L26). (3) Last resort, and the only route for native x86_64 (win_amd64 execution, RHEL x86_64) and for a true "CI green": GitHub Actions after a push. Whether and where to push is open (Q16). Until it is answered, exits that say "in CI" are met on the local routes and recorded as locally approximated, as for 1a–2b.

Known limits: the VM has 4 cores, 16 GB RAM and about 27 GB free disk (tight for VS Build Tools plus builds; grow the disk before 2e if needed); its IP comes from the hypervisor's shared network (`vmctl ip-address Windows`) and is pinned in the SSH config.

---

## 14. Sequence

Serial, on `main`, one reviewable commit series per step, at most two subagents, and a recorded independent review before the next step starts (U6, U7). Order per M1. Every step's evidence includes the build of every remaining target, `uv run pytest tests/test_unit_*.py`, and the regression suites the step touches; native steps add the relevant sanitizer job. Evidence or exits that involve Windows, RHEL 10, Linux or CI use the local routes of §13.5, and the step report says which route produced them; native x86_64 and real CI wait for Q16.

**Migration rule.** New slices are added alongside the legacy path, and the legacy result contract stays intact. Callers and tests move when their capability lands; an old entry point is deleted only after its last caller has moved. In particular, 3a's worker finalization must not remove the decoder the pybind11 `PageParseResult` still consumes (`pdf_parser.py:1486-1492`); 4a adds `Parser`/`Run` but deletes the old iteration machinery only once the page, render and info tests have moved (by 4d) _(L60: `has_tasks`/`get_task` were replaced in 4a.1 with every caller ported; `DoclingThreadedPdfParser`, `PageParseResult` and the pybind11 threaded classes live until 5b, because the parse regressions compare against docling-core truth until 5a)_; 4e switches each Python editor operation only together with the §7.2 semantics it needs, so the full Python rebase completes in 4f (annotation syntax has no ABI path before typed or JSON specs exist).

**1a — Dead code and CLI apps.** *Goal:* remove what no decision depends on. *Scope:* §12.1. *Exit:* all remaining targets build; unit tests green; `git grep -nE 'naive_renderer|NAIVE|plib::parser|parse/parser\.h|bitmap_exporter|qpdf_compat|to_shared_ptr|sanitize_bbox\(|populate_range_mapping_legacy|extlib_qpdf_v1[01]|extlib_pybind11|rhel\.yml|build_rhel|export_dclx|(^|[^_[:alnum:]])(parse|render|analyse|parse_fonts|page_images)\.(exe|cpp)|legacy_performance_benchmarks|tests/tools/' -- . ':!docs/plans' ':!.plans/completed' ':!CHANGELOG.md'` finds nothing (live source, build, packaging, tests, scripts, CI and user docs; the retained plans, evidence and changelog are excluded; at `ef21581` every match is in a file §12.1 deletes or edits); the deleted paths are gone from `git ls-files`; `get_thread_safe_page_buffer` and `USE_SYSTEM_DEPS` still present. *Verify:* build log, test log, grep.

**1b — Non-threaded facade.** *Goal:* U3/L4. *Scope:* §12.2. *Exit:* threaded regression green against unchanged truth; groundtruth writer runs on the threaded parser; no facade symbol left in live code (same scoping as 1a); `has_tasks`/`get_task` still work. *Verify:* `test_regression_threaded_parse.py`, `test_regression_parse.py` (ported) on the pinned dataset; dataset hashes unchanged.

**2a — Rename to docling-pdf.** *Goal:* U5 on the smaller tree. *Scope:* §2 names for package, import, CMake project/options, resource lookup, error strings; both setuptools declarations reduced to one; `MANIFEST.in`; lockfile; CI guards naming `docling-project/docling-parse` (`ci.yml:25-37`); `docling_parse/pdf_parsers*.so` in `checks.yml` and `regression.yml`; publishing URL (`wheels.yml:384`); Python 3.10 out of classifiers and matrices; `PdfReader`/ `PdfWriter` move to `docling_pdf.compat.pypdf`; README. *Exit (M2a, not M2b):* wheel builds, imports from a clean environment outside the source tree, assets found, CI green; `docling_parse` survives in live code only in attribution (same `git grep` scoping as 1a).

**2b — Python-free core target.** *Goal:* D-N10. *Scope:* move `docling_threaded_*`, `docling_editor` and native helpers out of `src/pybind/`; byte input as a span with one copy; GIL handling moves to the binding; native asset lookup (D-N14); pybind11 optional; `threaded_cancellation` without `pybind11::embed`. *Exit:* core and C++ tests configure, build and pass on a machine where CMake finds no Python.

**2c — Worker containment.** *Goal:* D-R7. *Scope:* catch-all around the whole worker entry, including per-worker cache construction and `publish_result`; a terminal fatal state. *Exit:* a C++ test injecting a throw outside a page reaches the fatal state and never calls `std::terminate`.

**2d — Locale.** *Goal:* §13.3. *Exit:* the comma-locale C++ core test and Python editor test pass; then the `setlocale` call is deleted in the same series and both tests still pass.

**2e — Packaging: Windows amd64 on MSVC `/MD`, RHEL 10 system-library build.** *Goal:* L10 Q12; L11, L12 D1/D2. *Scope:* `wheels.yml`, `local_build.py`; drop the MinGW DLL copies; verify the `/MD` flags; per-library system switches and the RHEL 10 CI job of §13.4. *Verification route:* §13.5 (local first; CI per Q16). *Exit:* win_amd64 wheel installs and passes unit tests in CI; no MinGW runtime DLL in the wheel; the RHEL 10 system-library job is green and required.

**3a — Baseline and Page finalization (parser path).** *Goal:* immutable `Page` storage for one representative page (text, shapes, one reduced JPEG, clipping, embedded and Type3 fonts, marked content, a widget). *Scope:* refresh the 7.28.0 baseline (stage shares, native peak RSS, retained memory per page, Python replay; record hashes, flags, dataset revision, queue bound) with the comparison frozen first: the same pages, eager render, cell and shape consumption, queue bound, timer scope (native timing excludes preload, replay includes load and unload) and a stated decision on the RGB conversion (`run_performance_benchmarking_with_docling_settings.py:1057`); record the RSS reference before touching the legacy path; fix the §15.2 thresholds _(withdrawn, L45/L46)_; then the finalization pipeline for workers and the closure audit items it reaches; decide O5 (an engineering decision from the closure and memory gates). *Exit:* ASan/UBSan finalization proof (§8 item 5) for the slice page; results equal today's on the regression corpus.

**3b — C ABI slice, C++ SDK, plain-C test.** *Goal:* prove the boundary. *Scope:* `lib`, `error`, `source`, `parser`, `run`, `page` (tables for cells and shapes, `render`, `intersects`), `image`; header-only SDK over it; `docs/api/spec.md` for this surface; `tests/c/` consumer; `tests/conformance/` fixture. Unfrozen. *Exit:* the C test compiles as C and passes; explicit-release-then-view-use passes under ASan; conformance passes through C and C++.

**3c — nanobind slice.** *Goal:* U4 and U2 on the slice. *Scope:* `docling_pdf._native` binding the 3b SDK classes; columns with owner capsules; `close()`; GIL release; O3 decided by building split and linked wheels. *Verification route:* §13.5: both wheel modes are built and tested on macOS arm64, manylinux aarch64 (container) and Windows (VM, MSVC; nanobind split mode needs it). *Exit:* Python conformance passes; `a = page.cells(WORD).x0; page.close()` followed by reading `a` through the buffer protocol (or NumPy as a test-only dependency) is valid under ASan; the boundary benchmark (per-cell view and column access, D §3.6) is recorded against the 3a baseline.

**4a — Parser slice and Rust start.** *Scope:* full `PageRequest`/`Run` contract (per-request options, cancel, fatal, unload, `page_count(Source)`, logging); Python `Parser` replaces `DoclingThreadedPdfParser` iteration; `has_tasks`/`get_task` and §12.3's 4a items removed; `docling-pdf-sys` and `docling-pdf` crates over the 3b–4a surface with a Rust conformance job. *Exit:* cancel/destroy with empty and full queues under TSan; conformance in C, C++, Python, Rust.

**4b — Page content and queries.** *Scope:* every table and field of §4, `shapes()`, `text(mode)` against the landed layout algorithm, `shape_lines`, `connected_shape_bounds`; decide O1; page-number rows of §10 that belong to pages. *Exit:* conformance on the regression corpus in all four languages. _(L62: the corpus runs once through the common engine; every language runs the shared TSV fixture.)_

**4c — Render, RenderContext, images.** *Scope:* render closure, eager render, native crop, reduced-resolution contract, `RenderContext` with the cache ownership fixes of §8 item 2 _(L62: the caches are certified in place; `Page.render(cfg)` stays, a public `RenderContext` comes only for a measured need)_, `Image`, `EncodedImage` (including how filter-only encodings such as RunLength, Flate and CCITT are reported, A §5). *Exit:* closure audit complete; a finer render after an eager coarse render equals a render decoded at the finer target _(L80: "equals a render whose eager decode was at the finer target"; a full-resolution decode differs by design)_; render regression green. _(L62: a Windows VM session only if 4c changes MSVC-specific code or packaging; otherwise Windows is verified at 5c.)_

**4d — DocumentInfo.** *Scope:* the union model, one outline reader, destination and label rows of §10, parser and editor readers behind one implementation. *Exit:* `get_annotations`/editor-read equivalence on the corpus.

**4e — PdfEditor core.** *Scope:* editor handle family over the existing `docling_editor`: open/create, handles, `page(n)` with editor-path finalization, page edits, append/overlay/remove with F1–F7, forms, outline, annotations, attachments, scripts, encryption options, write to buffer and sink, `source()`. Python `PdfEditor` operations rebased on the SDK as their §7.2 semantics allow. *Exit:* the mutation test of §8; failed-edit-changes-nothing byte comparison; F1–F7 tests ported from `test_unit_pdf_compat.py:200,219,339,353` to the editor layer; raw-object inspection and `is_modified` tests ported (`test_unit_pdf_editor.py:1627,1636,2344-2368`); existing editor tests green for every operation switched so far (migration rule).

**4f — Editor native semantics.** *Scope:* §7.2; decide O6/O7; JSON Schemas for remaining specs; `write_to_path`. Complete the Python `PdfEditor` rebase. Then rebase `docling_pdf.compat.pypdf` onto the public `PdfEditor` (M3f: editor-layer coverage first, pypdf parity second). *Exit:* encrypted round-trip per security revision; compat parity tests green; no private API used by the compat module.

**5a — docling-pdf-owned groundtruth.** *Goal:* remove docling-core from the tests. *Scope:* a JSON format written from the public API and a comparator owned by docling-pdf; **mechanical** port of the oracle and comparator and conversion of the existing truth, proven equivalent with the old comparator; accepted known differences recorded as reviewed exceptions. *Exit:* no `docling_core` import in the tests _(L137: in the reference path; the old-parser tests keep it until 5b)_; regression green on converted truth; a missing reference fails unless `--update-groundtruth` is given (L62).

**5b — Remove the old Python path.** *Scope:* §12.3 5b items. *Exit:* no `docling_core` or `pydantic` import in the repository _(L141/L166: pydantic stays a test-only dependency for the URI comparison; the gate covers library, scripts and runtime)_; `pyproject.toml` has no `docling-core`, `pydantic` or `pybind11`; full suite green.

**5c — Release.** *Verification route:* §13.5 for every local artifact (manylinux aarch64 and the RHEL 10 system-library variant in arm64 containers, win_arm64 and win_amd64 in the VM); manylinux x86_64 and native win_amd64 execution need CI (Q16). *Scope:* artifact checklist deferred from rename (M2b): clean sdist → wheel, binary repair, library-relative search paths, exported-symbol checks, an installed C/C++ consumer through `DoclingPdf::` targets, Rust against installed and vendored builds; the system-library variant (§13.4) builds and passes too; ~~performance gates of §15.2~~ the L46 throughput investigation (like-for-like drivers after 5b, report only); one Windows VM session for win_arm64 and win_amd64 and one RHEL replay (L62). *Exit:* reproducible artifacts on the declared matrix (manylinux x86_64/aarch64, macOS arm64, win_amd64, win_arm64); an installed prefix decodes a page with no resource override (L62); ~~gates met~~ checks met.

---

## 15. Verification gates (cross-cutting)

### 15.1 Conformance and safety

One fixture set in `tests/conformance/`, run through C, C++, Python and (from 4a) Rust, comparing values with explicit numeric tolerances: 1-based identity and §10 rows; a multi-row, non-unit-stride column; completion order and `Run::total()`; geometry and crop; absent versus empty and `missing_content`; typed load, page and fatal errors; stale and foreign handles; failed-edit atomicity; `PdfEditor.page(n)` equals the `Parser` page for an unedited document; the locale gate. Native safety: ASan/UBSan for core, C ABI and editor; TSan for queues, cancel, `RenderContext` sharing and the editor lock; every row of §12.4 has a test.

### 15.2 Performance

_Superseded by L45/L46: no thresholds; RSS and retained memory are reported; the throughput investigation runs at 5c. Kept for the record:_ Thresholds (proposed; confirmed against the Step 3a baseline before any architectural comparison, M4a): on bo767 at 12 threads, the Python path that reads what Docling reads (word and line cells, shapes, an eager render) reaches
**≥ 85% of native throughput**, and its peak RSS is **≤ 50% of today's replay** at the same queue bound and retention pattern; live retained storage is measured alongside RSS because allocators keep freed blocks. Nothing is called zero-copy without naming the allocation and owner.

---

## 16. Open questions and deferred items

### Open

| # | Question | Decided in |
|---|---|---|
| O1 | Decode-time `keep_shapes` opt-out (post-#459 synthetic: −91% RSS, −31% time with shapes off, A §6; corpus share unknown) | 3a measurement → 4b |
| O3 | Wheel mode: nanobind split (one wheel per platform; backend 1.0.0 is three months old) or linked per-version, with linked as fallback. _Closed: linked per-version for v1, split post-v1 (L56 A2, L62)._ | 3c |
| O5 | How shapes and render instructions share storage (engineering decision from the closure and memory gates) | 3a |
| O6 | Password contract: one native preparation implementation with today's candidates (`_pdf_password.py:24-79`; recommended), or bytes-only in *every* SDK, which would replace §7.2's row; no Python-only path | 4f |
| O7 | Which editor specs graduate from JSON to typed ABI functions | 4f |
| O8 | Strided columns over today's cells versus contiguous columns and a text arena (L9 leaves it to measurement) | 3b–3c |
| O9 | Column array type in Python: `nb::array_api` (no numpy dependency) or `nb::numpy` | 3c |
| O10 | Pillow as an optional extra (`docling-pdf[pil]`) once `Image` is a buffer | 4c _(L80: moved to 5b; the legacy parser and the editor import Pillow until then)_ |
| O11 | Which upstream governance workflows the fork keeps (`cd.yml`, `release.yml`, `mergify.yml`, `dco-advisor.yml`), and the 146 MB of quality-benchmark PNGs (recommended: keep working CI, publish only to a configured destination, keep the PNGs, drop governance workflows with no fork service; user confirms) | 2a |

### Deferred (not in v1)

- `PageData`/FlatBuffers persistence, `Page::from_data()`, render-restore, and persistence trust-boundary tests (L10 Q10).
- Free-threaded wheels (L10 Q11).
- Java and WebAssembly bindings.
- Cooperative in-flight cancellation, timeouts, per-page memory budgets, dynamic retry submission, multiple consumers per run, borrowed zero-copy input, a multi-reader `PdfEditor`.
- Editor features PR #467 lists as missing (incremental writing, signing, content removal, deduplication, recompression, article threads); a public render-instruction debug format.

---

## Appendix A. Traceability (rev 2 → rev 3)

| # | Change | Source |
|---|---|---|
| T1 | Product renamed docling-pdf; full name table; rename is Step 2a | U5; B §1 U5; validation M2a |
| T2 | C ABI in v1 as the single stable boundary; SDK over the C ABI; Python binds SDK classes; Rust/others on the C ABI (rev 2 D-K8 "C header source of truth" generalized; rev 2 "small RAII wrapper" becomes the public SDK) | L6, L7 (L2 superseded); D §2.1 P2, §4 |
| T3 | One API spec file plus one conformance fixture set; allowed idioms listed | U1; review §3; validation M3a |
| T4 | Canonical content = native owned storage with column descriptors; rev 2 "content crosses as a lazy view over `PageData`" removed; D's canonical FlatBuffer not adopted | L9 (L10 Q7); R6, A-CF; B I1 |
| T5 | `PageData`, `page.fbs`, `document.fbs`, `Page::data()`/`from_data()` (rev 2 D-K3, D-K6, §8, O2) deferred out of v1 | L10 Q10; validation D-PD |
| T6 | `DocumentInfo` crosses by typed accessors and table descriptors instead of `document.fbs` | consequence of T4/T5 (host judgment, see summary) |
| T7 | Ref-counted handles; views retain their owner; `close()` drops only the wrapper's reference | R4; D §3.4 |
| T8 | ABI evolution reduced to one rule; plain-C consumer test from Step 3b | M3b, M3c, M1 |
| T9 | `Document` renamed `PdfEditor` in every language; no second editor API (rev 2 D-R2, §5) | L5, L10 Q6; F §5 |
| T10 | F1–F7 written into the editor contract as parameters | L5; F §3.1, §6; FC6 |
| T11 | pypdf shims become `docling_pdf.compat.pypdf`, frozen 6.21.1, the sole 0-based exception (rev 2 D-N3 narrowed) | L10 Q5 (amends U8); A-Q5; F §5 |
| T12 | Editor C ABI moved from rev 2 Phase 7 into the capability slices (rev 2 D-N4 superseded); no private nanobind bypass | M1 unit 5; R5 |
| T13 | TOC layout and XMP decoding added to the native-semantics list; legacy password encoding corrected to Latin-1 with UTF-8 fallback; native `unsupported` already exists | A-Q6, M3f; A §6, C16 nuance |
| T14 | Page-number inventory with migration; typed end state replaces the `-1`/`0` sentinel; rev 2 §5 "one-based like the PR's `PdfEditor`" corrected (native is 0-based) | U8, L8, R7; A §6 |
| T15 | docling-pdf drops docling-core in library and tests as the end state: test imports in 5a, runtime and build dependencies and the repository-wide gate in 5b; rev 2 "pydantic views" (§8 `document.fbs`, §7 Python) removed | U2, L3; B I3; rev 3 validation F3/E5 |
| T16 | Docling-side adapter labelled transitional, non-U2; U2 milestone owned by Docling; adapter fidelity caveat | R1, R8, L10 Q9; C §4–5 |
| T17 | Public `Page::shapes()` replaces Docling's private `get_page_shapes`; Docling migration notes | A C18, E §1.2, FC2 |
| T18 | Legacy removal moved from rev 2 Phase 6 to Steps 1a/1b; REMOVE-NOW set with render.exe and NAIVE together; CLI apps except `run_scaling` removed (rev 2 §9 "apps independent" replaced); drafter deletions `visualize.py` with its images, `export_dclx.py`, `.plans/planned/`; the drafter's `USE_SYSTEM_DEPS` deletion **superseded by L11**. §12.1 is an exact file list checked at `ef21581`; `get_thread_safe_page_buffer` kept (E §4.2's "no callers" was wrong); CMake app range is `:182-215` (the validation's `:182-212` stops three lines short); README and docs links change with their removal | U3, L4, L10 Q8, L11; E §2–3; R3; validation §3.4; rev 3 validation F1, F2, F9, V4, V5 / E1–E4, E6 |
| T19 | Facade removal removes `plib::parser` and the `parse` library with `main()`; keeps `has_tasks`/`get_task` until 4a | R5; E §1.5–1.6 |
| T20 | Groundtruth writer ported to the threaded path, truth not regenerated; docling-core and pydantic stay runtime dependencies until 5b; 5a mechanically ports the oracle and comparator | R2; L4 as amended; E §1.3 corrected; rev 3 validation E5 |
| T21 | Rev 2 phases 0–8 replaced by Steps 1a–5c in M1's serial order; B's S1–S17 superseded | M1, R5, U6, U7 |
| T22 | Rust starts in Step 4a and joins every later slice; no Rust smoke client in the first slice | U9; M1 trim |
| T23 | Windows amd64 on MSVC `/MD`, decided before nanobind (rev 2 O4, D-N12 closed) | L10 Q12; D §3.1; NB1/NB4 rejected |
| T24 | No free-threaded wheels in v1 (rev 2 §7 "separate decision" closed) | L10 Q11; M4c |
| T25 | Locale migration widened to `std::stod` and QPDF helpers; per-thread C locale evaluated; non-Python gate before removal | A C12, FC7; rev 2 D-N11 |
| T26 | Closure audit adds the mutable FreeType system-font cache and the `thread_local` CMYK memo | A C8 |
| T27 | Cell fields from #488/#490 and `space_width` required; `text(LAYOUT)` targets the landed algorithm | A §5; review §3 |
| T28 | Python floor 3.11 implemented at rename; duplicate setuptools declaration removed | D-N15; B I13; validation M2a |
| T29 | Performance gates: the ≥ 85% / ≤ 50% figures are **proposed**; numbers are **established** only by the fresh 7.28.0 baseline of 3a, measured with a frozen comparison (pages, eager render, consumption, queue bound, timer scope, RGB conversion) and an RSS reference taken first; C5 shares re-measured; O5 is an engineering decision | M4a; A C5/C6; rev 3 validation J5, Q2 / E11 |
| T30 | Artifact matrix moved to the release step | M2b (deferred) |
| T31 | Input copied exactly once (today one native copy plus a stream-dependent Python read; rev 3's "twice" corrected) | D A11; rev 3 validation B4 / E18 |
| T32 | Stale rev 2 facts corrected: `.plans/active/*` now `.plans/completed/*`; C18 (no Docling user of the facade); `page_info` does not decode; arm64 generator is VS 18 2026; replay RSS in MiB | A §1, §4 |
| T33 | Removed as superseded: rev 2 §0 change log and decision record text (kept by reference), §14 rev 1 cross-reference, Phase 1 "keep `PageParseResult` working through pybind11" | B I7; L4 |
| T34 | Not adopted: MinGW/custom nanobind backend, full artifact matrix at rename, ABI struct versioning, persistence trust-boundary tests, free-threading test matrix; keeping the RHEL 9 `build_rhel.sh` (rev 3 review F2b, over-cautious) | validation NB1/NB4, M2b, M3b, M3e, M4c; rev 3 validation F2b |
| T35 | System-library build kept (§13.4): `USE_SYSTEM_DEPS` becomes per-library opt-in, default bundled; RHEL 10 only; Blend2D/asmjit and jbig2 always bundled; must build against system qpdf 11.8; `qpdf_compat.h` (qpdf 10 only) removed in 1a; no-op RHEL job and RHEL 9 script deleted in 1a; the real RHEL 10 job lands with packaging in 2e (the validation's step 1c is **not** adopted); symbol-hiding checks scoped to the bundled build, 5c also builds the system variant | L11, L12 D1/D2, Q13; rev 3 validation F2, V1, V2, V7 / E2, E17 |
| T36 | Editor raw-object inspection (`object_json`, `trailer()`, `root_object()`, `is_modified()`) in the `PdfEditor` contract and the 4e test port | L12 D3; rev 3 validation F8 / E15 |
| T37 | Migration rule: new slices alongside the legacy path; old entry points deleted after their last caller moves; 3a keeps the decoder for `PageParseResult`; 4a iteration machinery removed by 4d; full Python editor rebase in 4f | rev 3 validation F4 / E10 |
| T38 | Stride-aware owning column views in the C++ and Rust SDKs (contiguous span/slice only for contiguous descriptors); text as borrowed `{ptr, len}` spans while the arena is deferred; non-unit-stride conformance column; table rows 0-based everywhere | rev 3 validation F5, A6b / E12 |
| T39 | Smaller rev 3 corrections: Docling at `4c0a96de` no longer drains via `has_tasks`/`get_task` (kept until 4a for `iterate_results`); locale guard also on caller-thread entries, gate adds a Python editor test; `/MD` comes from the forced Release configuration; `Page`/view copy = new wrapper on the same handle, `Parser`/`Run`/`PdfEditor` not copyable; 3c exit without a hard NumPy dependency; O6 without a Python-only path; O11 recommendation | rev 3 validation V3, B3, V6, B5, F6, Q4, F7, Q1 / E7, E8, E9, E13, E14, E16 |
| R9 | Ledger handoff: master-plan line, L8/L5 wording, synthesis attribution and F index still to be fixed in `LEDGER.md`; the C and D benchmark sources are preserved in `review/bench/` | step 0 validation R9; rev 3 validation A10 / E19 |
