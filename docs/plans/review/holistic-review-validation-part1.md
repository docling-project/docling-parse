# Validation of the holistic review, part 1 (sections 1–4, 9 bullets 2–4, 10)

- **Review:** `review/holistic-review-codex.md` (Codex, at `4d6dd09`). Part 2 (sections 5–8, 9 bullet 1) is a
  separate validation.
- **Commit checked:** `main` at `4d6dd09`, baseline `2c1d106` (v7.28.0).
- **Binding rules:** the user directive of 2026-11-30 (no random page access on the parser; out-of-order
  yielding is the design; a request that selects pages fed through the threaded run is fine), L42, L60 plus
  "no unrelated deletions", L40.
- **What I ran (read-only):** `git show 2c1d106:<path>`, `git log`, `git merge-base --is-ancestor`, `git grep`,
  `grep`/`sed` over the plan, ledger, spec, scoping and sources; one probe with the built module:
  `Source.from_file(pathlib.Path(...))` raises `TypeError` (only `str` is accepted). `ls` of
  `<dev>`. No build, no network, no other probes.
- **Classes:** LEGITIMATE, LEGITIMATE-MINOR, OVERENGINEERED/OVER-CAUTIOUS, WRONG, NOISE,
  CONFLICTS-WITH-USER-DIRECTIVE. **Origin:** introduced (commit/step) / pre-existing (in `2c1d106`) / upstream.

## Findings

### Section 1: API shape

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H1.1 | The architecture (C ABI, SDK, nanobind over SDK, Rust over C, retained tables) is coherent. | NOISE (agreement) | — | plan §2 | none | no |
| H1.2 | Keep a short path: all-pages request, normal Python paths, package re-export in 4a.3. | LEGITIMATE-MINOR (mostly already planned) | introduced gap (3c `Source.from_file(str)`) | `PageRequest.all` is planned (`step4a-scoping.md:62`); re-export is planned for 4a.3 (`step4a-scoping.md:20`, L56 "no re-export in 3c"); `_native.pyi:289` takes `utf8_path: str`, probe: `Path` → `TypeError` | 4a.3: `Source.from_file` also accepts `os.PathLike` (no new surface). Do not add `Parser.load(path)`; `load(Source)` stays uniform. | no |
| H1.3 | "Keep `PdfEditor` for synchronous access"; "show the existing editor pattern for synchronous reads". | CONFLICTS-WITH-USER-DIRECTIVE | pre-existing editor API (`2c1d106:docling_parse/pdf_editor.py:137,153`) | `pdf_editor.py:137-173`: `extract_text(page_no)` returns a plain `str`, `render_page(page_no)` a PIL image; no cells, no coordinates. Presenting the editor as the reading path re-introduces random page access through a side door. | Reject the framing. Document `Parser` + `PageRequest.pages(doc, [n])` through the run for "one page". The editor's v7 per-page calls stay (no unrelated deletions) as editor features, not as a reading API. See user decision D1 for the plan's own `ed.page(n)`. | yes (D1, before 4e) |
| H1.4 | Keep the 0-based pypdf subset and its signature checks. | NOISE (agreement) | — | L10 Q5 | none | no |
| H1.5 | Settle ordering; the spec's "threads = 1 is document order" is false across documents. | LEGITIMATE | pre-existing engine order (`unordered_map`, host-verified); spec sentence introduced in 3b | `spec.md:244`; `docling_threaded_base.h:210,859`; `slice.tsv:16` is one document | 4a.2 writes the spec text in D2 and one two-document row. | yes (D2) |

### Section 2: Lost features

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H2.1 | Restore `parse.exe`, `render.exe`, `visualize.py` workflows. | OVERENGINEERED (contradicts L10 Q8, a user decision) | introduced: `edcbcc0` (1a, CLI apps), `348ddbf` (1b.2, `visualize.py`) | `2c1d106:CMakeLists.txt:181-185` had the targets; Q8 (`LEDGER.md:241`) dropped them. `visualize.py` imported `DoclingPdfParser`, `PdfDocument` and docling-core (`2c1d106:docling_parse/visualize.py:7,13`), all removed by U3/U2. `scripts/inspect_rendering.py` already extracts boxes and renders a selected page (threaded parser, `-p`). | Reject the restore. `inspect_rendering.py` moves to the new API when its legacy import goes (5b). A "selected page" example goes through a run (part 2's usage examples, 4c). | no |
| H2.2 | Keep the removal of `analyse`, `parse_fonts`, `page_images`, naive renderer. | NOISE (agreement) | introduced `edcbcc0` | Q8 | none | no |
| H2.3a | Keep the U3 removal; "direct single-page reading deserves a documented successor through `PdfEditor`". | CONFLICTS-WITH-USER-DIRECTIVE (second half) | introduced `7faa050`, `984569e`, `75deec2` (1b) | directive of 2026-11-30 | Keep the removal. Reject an editor successor for reading. Successor: a run with selected pages. | no |
| H2.3b | The v8 migration note says "API is unchanged" while listing removals. | LEGITIMATE-MINOR (understated) | introduced (README v8 note, 1b/2a/4a.1) | `README.md:56-75`: says unchanged, lists `has_tasks`/`get_task` gone, and **omits** `DoclingPdfParser`/`PdfDocument`, `visualize.py`, the Python 3.11 floor (`cbf9e50`; `2c1d106:pyproject.toml:31` was `>=3.10`), qpdf 10/RHEL 9 (`183fde5`) | Fix the wording and add the missing removals in the next doc commit; the full v8 notes are rewritten at 5c anyway. | no |
| H2.4 | Restore the page-selection generator as a maintainer tool. | LEGITIMATE-MINOR | upstream: `38bf252` (Staar, #347) deleted `tests/tools/select_regression_pages.py`; `git merge-base --is-ancestor 38bf252 2c1d106` = true | `tests/README.md:117-128`; already open as **Q14** (`LEDGER.md:230`, L16), "decide before 5a" | Not port scope. If 5a keeps today's groundtruth and selection (part 2, section 7), Q14 moves to the Post-v1 backlog. | yes (D3, Q14 already pending) |
| H2.5 | Keep DocLang export downstream; list support changes for upgraders. | LEGITIMATE-MINOR | introduced `616512c`, `183fde5`, `cbf9e50`, `01c6ccb` | as cited | Same as H2.3b: list them in the migration note. | no |

### Section 3: Core changes

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H3.1 | Keep 1a/1b cleanup and 2b extraction. | NOISE (agreement) | introduced | U3, plan §12 | none | no |
| H3.2 | In v7 a worker called `worker_loop()` without an outer catch. | LEGITIMATE (context) | pre-existing | `2c1d106:src/pybind/docling_threaded_base.h:752-754` (lambda, no `try`); `worker_loop`'s `try` is inside the page loop, `take_task()` is outside it | none (fixed in 2c/4a.1) | no |
| H3.3 | Keep 2d locale, 2e qpdf/Windows fixes. | NOISE (agreement) | introduced | L35, L38, L41, L53 | none | no |
| H3.4 | Retained memory fell 9.47 → 7.09 MB/page in 3a.2. | LEGITIMATE (correct citation) | introduced 3a.2 | `step3a2-implementation-report.md:5,100` | none | no |
| H3.5 | Fix B23 when per-request renderer configs become reachable (4c). | LEGITIMATE-MINOR | introduced 4a.1, latent | B23 exists (`LEDGER.md:191`) | Record "target: 4c" on B23 (introduced by the port, so L42 (a) applies once reachable). | no |
| H3.6 | 4b–4f need no engine merge or rasterizer rewrite. | NOISE (agreement with L60: engine merge decided at 4c) | — | L60 | none | no |

### Section 4: Dead code

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H4.1 | `font_cids::decode_all`, `base_fonts::verify_all`, `font_glyphs::print_unknown_glyphs` have no callers. | LEGITIMATE-MINOR | introduced: orphaned by `edcbcc0` (1a) deleting `app/parse_fonts.cpp`, their only caller (`2c1d106:app/parse_fonts.cpp:48,59,60`) | `git grep`: only the declaration and definition each (`font_cids.h:32,185`, `base_fonts.h:52,179`, `glyphs.h:27,78`) | Not replaced by the new API, so L60/"no unrelated deletions" says do not delete now. | yes (D4) |
| H4.2 | `do_thread_safe` and the five deprecated contraction fields wait for 5b; remove the `run_scaling` flags with them. | LEGITIMATE-MINOR | pre-existing fields (`config.h:39-47`), flags `run_scaling.cpp:977-981` | L60 A5 | Record in 5b's list: the fields' `run_scaling` flags and setters go with them. | no |
| H4.3 | At 5c, run surviving benchmark/debug scripts from their entry points before calling the legacy path gone. | LEGITIMATE-MINOR | — | e.g. `scripts/inspect_rendering.py:30` imports `DoclingThreadedPdfParser` | Record in 5b/5c: port or drop each script that imports the legacy parser (a per-script user decision then, per "no unrelated deletions"). | no (later) |

### Section 9, bullets 2–4

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H9.2 | "A failed edit changes nothing" exceeds `append_pages`. | LEGITIMATE-MINOR | code pre-existing (`2c1d106:src/pybind/docling_editor.h:1610-1673`, same loop); promise introduced by plan rev 3 | `docling_editor.h:1628-1673`: pages are inserted one by one; the catch only re-splices labels for the pages already inserted and rethrows. Plan `:183` promises "changes nothing", with prevalidation as the mechanism. | 4e scoping rewords: "an edit rejected by validation changes nothing; a failure during the mutation may leave the pages inserted so far, with consistent labels; handles and snapshot are invalidated". No rollback design (L42). | no |
| H9.3 | Spec and L60 disagree on ABI freeze and migration; two dev builds can both report ABI 0. | LEGITIMATE-MINOR | introduced (spec 3b; plan rev 3) | `spec.md:3` "UNFROZEN until step 4a" vs L60 A1 "until 5c" (4a.2 already must change it); `spec.md:98-99` "0 means unfrozen; a wrapper requires equality"; plan `:423` ("by 4d") and `:445` ("§12.3's 4a items removed") vs L60 b11/A5 | 4a.2 spec: "until 5c"; add "ABI 0 equality does not prove two builds match; until 5c a wrapper ships with its own library (wheels already do, L56 b-table)". Plan `:423`, `:445`: mark as superseded by L60. | no |
| H9.4 | "Zero-copy" needs an object and an operation. | LEGITIMATE-MINOR | text-span index introduced 3b; Python `text()` 3c; canvas conversion pre-existing (`2c1d106:src/render/blend2d_renderer.h:5300`) | plan `:474` already says "nothing is called zero-copy without naming the allocation and owner"; `spec.md:156` names columns and pixels (true for those). Unnamed costs: table open builds an O(n) `{ptr,len}` span vector, no string copy (`docling_pdf.cpp:523-530`); Python `text()` builds a `str` per cell (`native.cpp:169-174`); render copies the PRGB32 canvas into an owned RGBA buffer (`blend2d_renderer.h:5283-5300`). | One sentence per cost in the spec (4a.2 for tables/text, 4c for render). Measure only at 5c (L46). | no |

### Section 10: Questions not asked

| ID | Claim | Class | Origin | Evidence | Smallest fix (cost) | User decision |
|---|---|---|---|---|---|---|
| H10.1 | An old run can affect a newer one. | LEGITIMATE (4a.2 design issue; host-verified) | introduced by the proposed 4a contract (`step4a-scoping.md:73-76`) over 3b's run (`docling_pdf.cpp:112-118,436-475`) | `next(A)`, `cancel(A)` and the last release of A (end_run → join) all reach the parser's single engine run | **(a, recommended)** The parser keeps its current run; `run_create` marks the previous handle *detached* (under the parser lock) after storing its terminal state. A detached handle's `next` returns that state, `cancel*` are no-ops, its release does not call `end_run`. Cost 4a.2: one pointer + flag, three C rows (`next/cancel/release(A)` while B runs); SDK/Python/Rust inherit it, 4a.4 none. **(b)** Refuse `run_create` until the old handle is released. Cheaper, but `run = parser.run(...)` in Python builds the new run before the old one is dropped, so it fails. | no (host; contract follows from scoping §1.2) |
| H10.2 | Callers cannot tell results apart when requests overlap; `renderable` is per parser. | LEGITIMATE (host-verified) | introduced by the proposed 4a contract (`step4a-scoping.md:90-91`); result type `docling_threaded_results.h:29-37`; `docling_pdf.cpp:468` | the worker already has the request (`docling_threaded_parser.h:42-47`) | **(a, recommended)** `run_create` rejects a run in which two requests select the same (document, page) (`INVALID_ARGUMENT`), and the engine result carries the request index (set in the worker) so the C layer reads `renderable` from that request. Cost 4a.2: an overlap check at run start, one field, two rows. Scoping's example (pages 1–3 parse-only, 5 renderable) stays valid. **(b)** Allow overlap and expose the request index publicly in `PageResult`. Defer to a caller that needs it. | no |
| H10.3 | Safe Rust can express what C forbids. | LEGITIMATE (host-verified) | introduced by the proposed design (`step4a-scoping.md:403-407`); spec §1.4 `:84-89` | `impl Iterator for &Run` with `Run: Sync` = two consumers; `Page: Clone (retain) + Send` = one page on two threads | **Run, (a, recommended):** `impl Iterator for Run` (`&mut`, one consumer) and `run.canceller() -> Canceller` (`Clone + Send + Sync`, retains the run, calls only `cancel`/`cancel_document`). **(b)** keep `next(&self)` with an atomic "busy" flag that returns an error to a second concurrent consumer. **Page:** `Send`, **no `Clone`** until 4c certifies one-page concurrency, then `Clone + Sync`. Tables keep `Clone + Send + Sync`. Cost 4a.4: one small type, less code for `Page`; no C change. | no |
| H10.4 | Who proves U2 for Docling users? | LEGITIMATE-MINOR (owner already assigned) | — | plan §11 `:299`: the U2 milestone is "owned by Docling/docling-core, tracked in the ledger, not a docling-pdf step gate"; "Docling owns the test checklist". A Docling checkout exists locally (`<dev>/docling_release`, has `docling/backend/docling_parse_backend.py`). The review's `4c0a96de` line numbers were not checked. | The owner exists. What is missing is evidence at release time. See D5. | yes (D5) |

No finding in my sections is WRONG.

## User decisions

- **D1. The editor as a page reader (before 4e, not blocking 4a.2).** Plan §7.1 (`standalone-multilanguage-bindings.md:172`)
  already has `Page p = ed.page(1, {.renderable = true})`, a synchronous decoded page, and §12.4 (`:361`) maps
  `extract_text`/`render_page` onto it. Under the 2026-11-30 directive this is random page access through the editor.
  Options: (a) keep the v7 editor calls (`extract_text`, `render_page`) as editor features with their v7 shape, drop
  `ed.page(n) -> Page` from the plan, and document "read pages with `Parser`"; (b) keep `ed.page(n)` for editing
  workflows only, documented as not a parsing path; (c) remove per-page reading from the editor. **Recommendation:
  (a)** (no unrelated deletions, no new random-access surface).
- **D2. Ordering text (4a.2).** Options: (a) "Pages arrive in completion order. No order is promised, within or across
  documents, for any `threads`. Sort by document and page number when order matters." The `run_order` row compares
  sorted. (b) Same, plus "with `threads = 1`, pages come in request order, and in ascending page order within a request"
  (true by construction of `start_run`; keeps `slice.tsv:16`; one two-document row). Both keep out-of-order yielding
  for parallel runs. **Recommendation: (b)**; it costs one row and keeps the single-thread case deterministic for
  tests. (a) if the user wants no order promise at all.
- **D3. Q14, page-selection tool.** Options: (a) Post-v1 backlog, keep the checked-in selection by hand; (b) restore
  from `38bf252^` in 5a. **Recommendation: (a)**, if 5a keeps the existing groundtruth (part 2).
- **D4. Three orphaned font diagnostics (H4.1).** Options: (a) Post-v1 backlog item; (b) delete in 5b's legacy sweep
  (their only caller was removed in 1a). **Recommendation: (a)** (L60: not replaced by the new API).
- **D5. U2 evidence for Docling.** Options: (a) as plan §11: Docling owns it; 5c release notes say the standalone
  release does not claim U2; (b) additionally, one real Docling conversion at 5c on the local checkout, report only,
  not a gate. **Recommendation: (a)**; (b) only if the user wants the evidence before release.

## Plan/ledger/spec updates the host can record without a user decision

1. 4a.2 contract (scoping §1.2): old run handles detach when a new run starts (H10.1a); overlapping (document, page)
   selections in one run are rejected and results carry the request index internally (H10.2a); Rust `Run` iterates by
   `&mut` with a `Canceller`, `Page` is `Send` without `Clone` until 4c (H10.3).
2. Spec in 4a.2: status "UNFROZEN until 5c"; the ABI-0 sentence of H9.3; table-open and `text()` costs (H9.4).
3. Plan `:423` and `:445` marked as superseded by L60 (iteration removed in 4a.1; legacy parser until 5b; §12.3's
   4a items stay until 5b).
4. 4e scoping: reword "a failed edit changes nothing" by failure class (H9.2).
5. 4a.3: `Source.from_file` accepts `os.PathLike` (H1.2).
6. README v8 migration note: drop "API is unchanged"; add `DoclingPdfParser`/`PdfDocument`, `visualize.py`, Python
   3.11 floor, qpdf 10/RHEL 9 (H2.3b, H2.5).
7. B23: target 4c (H3.5). 5b list: the deprecated fields' `run_scaling` flags and pybind11 setters (H4.2). 5b/5c:
   check each script that imports the legacy parser, starting with `scripts/inspect_rendering.py` (H4.3).
8. Reject, with reasons recorded: restoring the CLI apps and `visualize.py` (H2.1, Q8); `PdfEditor` as the
   synchronous reading successor (H1.3, H2.3a, directive).

Not checked: the review's Docling line numbers at `4c0a96de`; whether the render conversion also un-premultiplies;
anything in sections 5–8.
