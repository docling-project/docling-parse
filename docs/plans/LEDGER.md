# docling-pdf — decision & implementation ledger

Single source of truth for the docling-parse → **docling-pdf** transformation. Anyone (human or agent)
picking this up cold, or reviewing any step independently, starts here.

- Repo: `docling-pdf` (fork of `docling-project/docling-parse`; `origin` = `cau-git/docling-parse`).
- Fork baseline: `main` at `2c1d106` (v7.28.0, 2026-11-25).
- Master plan: [standalone-multilanguage-bindings.md](standalone-multilanguage-bindings.md) — **rev 3 final,
  approved by the user 2026-11-25 (L13)**. Rev 1 and rev 2 kept alongside (rev 2 was copied verbatim from
  `docling-parse/docs/plans/` on 2026-11-25; it was never committed there).
- Step reports live in [review/](review/).
- Host conversation bootstrap prompt (rules for orchestration, subagents, review gate, commits):
  [HOST-PROMPT.md](HOST-PROMPT.md). Each new host conversation starts from it.

## Review protocol

Every plan and every implementation step needs a **second review by an independent coding agent** before
approval. Each step therefore records: goal, inputs (commit, files), decisions with reasoning, outputs
(report/diff), and verification evidence — enough for a neutral reviewer with no access to the
originating conversation.

## User directives (non-negotiable inputs, 2026-11-25)

| ID | Directive |
|----|-----------|
| U1 | docling-pdf becomes a language-neutral standalone asset, *super efficient* from Python, with further bindings (incl. C++) later. All bindings expose one **aligned, uniform API surface** — not a low-level C/C++ API plus a different high-level Python API. |
| U2 | Marshalling between caller language and C++ must avoid mem-copies and expensive serialization. Drop the docling-core dependency (`SegmentedPdfPage` & friends as pydantic). Docling must not simply re-serialize into `SegmentedPdfPage` on its side (that only moves the cost). Candidate idea: native types that *behave exactly like* the pydantic types without being pydantic. |
| U3 | Remove legacy: the non-threaded parser facade and any other dead/old code. |
| U4 | Python bindings use **nanobind**, not pybind11. |
| U5 | New name: **docling-pdf**. |
| U6 | Work proceeds in well-orchestrated, sized steps; the host conversation only orchestrates; this ledger must allow resumption after context loss. |
| U7 | At most **two subagents at a time**. No branches for parallel work (avoids merge/conflict token spend): edit `main` with **serial commits**. No step moves on before an **external agent** has validated the previous step. |
| U8 | **Uniform 1-based page indexing** on all user-accessible API surfaces and data models, in every language. |
| U9 | Rust and other bindings are wanted **soon**; their enablement must not require duct-tape later. |

## Decisions

| ID | Date | Decision | Reasoning | Status |
|----|------|----------|-----------|--------|
| L25 | 2026-11-26 | 2b.1 open item: `pdf_reader.h`/`pdf_writer.h` contain no Python but **stay in `src/pybind/`**. Plan §12.3 deletes them in 5b together with the pybind11 module, and only `edit_bindings.h` includes them; moving them now is churn. The 2b.1 changes to `threaded_cancellation` (the GIL check moved to `tests/test_unit_threaded_cancellation.py`) and the private loader's new ordering (a non-stream argument while a batch runs now raises instead of returning False; public `load()` unchanged) go to the review as known changes. | Host check of `review/step2b1-implementation-report.md`, `git grep` on `src/engine/` (empty) and the include sites. | host decision |
| L24 | 2026-11-26 | **Asset lookup scope in 2b (D-N14).** The core finds the asset folder (`cmap-resources`, `encodings`, `fonts`, `glyphs`, ~23 MB) without Python, in this order: (1) a C++-internal setter; (2) the `DOCLING_PDF_RESOURCES` environment variable; (3) the folder relative to the loaded native library (`dladdr` / `GetModuleHandleExW`, UTF-8 and wide paths; in the wheel this is the same folder as today). **The compile-time `ROOT_PATH` source-tree fallback (`src/resources.h:25-26`, `-DROOT_PATH` in `CMakeLists.txt`) is deleted in 2b**; C++ tests and any in-tree runs set `DOCLING_PDF_RESOURCES` instead. No public Python setter in 2b: the public override comes with the C ABI in 3b, so every language gets it at once (U1). Embedding the assets into the binary is deferred (no consumer needs it yet). | User answer, after the host explained what the assets are. The user chose to drop `ROOT_PATH` now over the host's recommendation to keep it until later: it bakes the build machine's absolute path into the binary. | user decision |
| L23 | 2026-11-26 | Step 2b runs as **two serial sub-steps**, each with its own implementation agent and commits on `main`, reviewed together (as L17): **2b.1** moves `docling_threaded_*`, `docling_editor`, `native_memory.h` and other native helpers out of `src/pybind/` into the core; byte input becomes a span with one copy instead of `pybind11::object`; the GIL handling in `join_workers` moves to the binding. The Python build is otherwise unchanged. **2b.2** native asset lookup (L24); pybind11 and Python become an optional CMake component; `threaded_cancellation` without `pybind11::embed`; the exit proof that core and C++ tests configure, build and pass with no Python found by CMake. `USE_SYSTEM_DEPS` is not touched (its RHEL 10 run is 2e, L12). | Plan §14 2b, §13.1. The Python asset import, the GIL check and the embedded interpreter in the test depend on each other, so the Python-free build and the asset lookup go together in 2b.2. 2b.1 alone is not a reviewable end state. | host decision (user go for 2b and the split) |
| L22 | 2026-11-26 | Step 2a fix-up round (from `review/step2a-external-review-validation.md`): **(1)** `assert page_numbers is not None` at `tests/test_regression_parse.py:642`, which clears the 3 mypy errors that step 1b.1 (`43e2469`) introduced; they fail CI's pre-commit job. **(2)** Version `8.0.0` in `pyproject.toml` and `CMakeLists.txt`, then `uv lock` (L21). **(3)** That commit's subject carries `!` and its body a `BREAKING CHANGE:` paragraph, because semantic-release takes the version from tags plus commit types (`version_source = "tag_only"`) and would otherwise compute 7.29.0. **(4)** The README v7→v8 entry, including the renamed `DOCLING_PARSE_*_FALLBACK_FONT` variables, whose old names are silently ignored (host: a real breaking rename users must know about). **(5)** Realign the comment table in `run_performance_benchmarking_with_docling_settings.py:15`. Then one read-only Codex check. **Process change:** from now on every implementation step's evidence includes `uv run pre-commit run --all-files` (HOST-PROMPT rule 4), because 1b passed review with a pre-commit failure. Keep `ThreadedDoclingParsePageBackend`: it mirrors Docling's class name. | Validation; Codex's "no findings" was wrong on the mypy errors, and opencode was right. | host decision |
| L21 | 2026-11-26 | **Version: docling-pdf inherits docling-parse's version line; the first release is `8.0.0`.** Supersedes plan §2's "`0.1.0` … a new package" row (that part of D-K1 is withdrawn). The README keeps the LF AI & Data section (the user confirms it is true) and the v6→v7 migration section, and gains a short v7→v8 entry for the rename (`docling_parse` → `docling_pdf`, `PdfReader`/`PdfWriter` → `docling_pdf.compat.pypdf`). Applied in the 2a fix-up round. | User answers during the 2a review. The host had wrongly proposed dropping the migration section as irrelevant to a "new 0.1.0 package". | user decision |
| L20 | 2026-11-26 | Step 2a inputs. **O11:** keep **all** workflows (`ci`, `checks`, `regression`, `wheels`, `cd`, `release`, `dco-advisor`) and only rename inside them. The wheel publish target becomes `https://pypi.org/p/docling-pdf`. The 146 MB of quality-benchmark PNGs stay. **Project URLs** (`pyproject.toml` Homepage, Repository) point to `https://github.com/docling-project/docling-pdf`. CI guards that name `docling-project/docling-parse` compare against `github.repository`, so they hold under any repository name (host). Also in 2a: delete the README "Use the CLI" block (L19). | User answers. The user chose to keep all workflows over the plan's recommendation (drop the governance workflows). | user decision |
| L19 | 2026-11-26 | Step 1b fix-up round (from `review/step1b-external-review-validation.md`): **(1)** `_pages_of_two_loads` in `tests/test_regression_parse.py` also asserts each document's page set equals `1..page_count(key)`. 1b.1's port only checked that page numbers were contiguous, so a document that lost trailing pages would pass; the facade version walked the native page count. **(2)** `tests/README.md:250` no longer calls `test_regression_parse.py` single-threaded. As for 1a (L16), one read-only Codex check of the fix-up diff. Deferred: the README "Use the CLI" block (`README.md:147-158`, an entry point removed in `eed5080`, predates 1b) is deleted in **2a**; the `decode_*` timing keys go with the pybind11 module in 5b; `do_thread_safe` goes in 4a. | Validation: Codex's should-fix C1 is LEGITIMATE (host-checked at `tests/test_regression_parse.py:843-859`); opencode's O1 is minor; opencode's "no assertion weakened" claim is WRONG. No user decision needed. | host decision |
| L18 | 2026-11-26 | 1b.1 open items: **H1:** 1b.2 deletes all the facade tests and arms listed in `review/step1b1-implementation-report.md` §7, not only E §4.1's six. Each tests the facade itself, compares it with the threaded parser, or covers the `do_thread_safe=false` branch 1b.2 deletes; every capability except the facade's own state already has a threaded test. **H2:** `test_annotations_match_groundtruth` passes vacuously, because the dataset has no annotations truth (no in-repo writer, R2). 1b.2 makes it skip with that reason rather than pass. **H3:** CPython ≥ 3.13 `gzip` writes a different OS header byte, so a future truth refresh would touch all 1021 `.json.gz` files with no content change. Noted for 5a's truth conversion; no action now. | Host check of the 1b.1 report: the remaining `PdfDocument` hits in `scripts/` are all `pypdfium2.PdfDocument`. | host decision |
| L17 | 2026-11-26 | Step 1b runs as **two serial sub-steps**, each with its own implementation agent and commits on `main`, reviewed together: **1b.1** moves every caller off the facade (groundtruth writer on the threaded parser, the 36 test files, the benchmark scripts, module-level `page_count`/log-level functions); **1b.2** deletes the facade (`DoclingPdfParser`, `PdfDocument`, the native `pdf_parser` binding, `docling_parser.h`, the random-access decoder cache), `visualize.py`, `docs/visualisations/` and their README sections. | Plan §14's migration rule (callers move before deletion). 1b is larger than 1a, and splitting it keeps each agent's context small. One review round covers both, because 1b.1 alone is not a reviewable end state. | host decision (user go for 1b) |
| L16 | 2026-11-25 | Step 1a fix-up round: apply the 6 doc/comment/config fixes from `review/step1a-external-review-validation.md`. `tests/README.md:126-131` says the page-selection tool is **missing** (deleted upstream in `38bf252`, possibly by accident), and its restoration stays open as **Q14**. The fix-up diff gets one read-only Codex review before 1a counts as approved. | User answers to the two validation decisions. The host recommended documenting hand maintenance, and the user chose to keep restoring the tool open instead. | user decision |
| L15 | 2026-11-25 | Commit trailers: commits `238dc17..8c686ff` keep `Signed-off-by` after `Co-Authored-By` (no history rewrite). From now on, `git commit -s --trailer "Co-Authored-By: …"` so that `Co-Authored-By` is last. | `git commit -s` appends the sign-off last; both trailers are present and correct, so the old order is cosmetic, and a rewrite would change the hashes the step 1a report cites. | user decision |
| L14 | 2026-11-25 | The host may run the external review gate itself with **Codex (`gpt-6.1-sol`, high)** and **opencode (`curvebender/glm-5-3`)**, read-only only (Codex `-s read-only`, opencode `--agent plan`), from the repo root. Never computer use with Codex. On Codex's 5-hour usage limit, wait for the reset, then retry. Decisions only the user can take still stop the host. Commands are in HOST-PROMPT rule 4. | User directive; both CLIs were tested on a read-only question about this ledger and answered correctly. | user decision |
| L13 | 2026-11-25 | **Rev 3 of the master plan is approved for implementation; step 1a (plan §12.1, §14 1a) starts.** Fixes the stale ledger header that still called the plan rev 2, under review. | User sign-off, asked by the host at the start of the step 1a host conversation. | user decision |
| L12 | 2026-11-25 | **D1:** system-library use is a **per-library, opt-in switch; default = bundled** for every dependency. Packagers (e.g. RHEL 10, base or EPEL) choose per library; Blend2D/jbig2 have no system package and stay bundled. Consequence: code must build against RHEL 10's system qpdf 11.8 when that switch is on. **D2:** the RHEL 10 system-deps build+test CI job lands **later, with packaging** (step 2e), not as a new step 1c. **D3:** keep the editor's raw-object inspection (`trailer`, `get_object`, `is_modified`) in the uniform editor API. | User answers to D1–D3 from the rev 3 review validation. | user decision |
| L11 | 2026-11-25 | **Keep the system-library build option (`USE_SYSTEM_DEPS`)** in docling-pdf. Overrides rev 3's deletion of it (a drafter judgment call). To apply in rev 3 after the Step 0b review, together with: re-checking E's related DECIDE item (qpdf-10 compat shim, RHEL build script) and whether the removed RHEL CI job should become a real system-deps build job. Which library versions must be supported depends on the RHEL release targeted (open, Q13). | RHEL AI ships docling (hence docling-parse/docling-pdf) and mandates that no static copies of a library are bundled when a system library is available. | user decision |
| L10 | 2026-11-25 | Accepted as recommended: Q5 pypdf shims = sole 0-based exception (pypdf-named submodule; amends U8) · Q6 `PdfEditor` is the editor class name in every language · Q7 = **L9** canonical page content is native owned storage exposed through C ABI descriptors; `PageData`/FlatBuffers is persistence only · Q8 drop CLI apps `render`, `parse`, `analyse`, `parse_fonts`; keep `run_scaling` · Q9 transitional Docling-side adapter allowed, labelled non-U2 · Q10 `PageData` persistence deferred out of v1 · Q11 no free-threaded wheels in v1 · Q12 Windows amd64 on MSVC `/MD`. Plus accepted review changes R1–R7, M1 (see Open questions section). | Validated external review (`review/step0-external-review-validation.md`). | user decision |
| L6 | 2026-11-25 | **Flips L2: the C ABI is in v1 and is the single stable boundary.** Layering: native core → **C ABI** (opaque handles, explicit ownership/release, error codes + typed load-error categories, page content exposed as columnar buffers by pointer+length, no per-field calls on hot paths) → **header-only C++ SDK** (RAII, exceptions, 1-based API, the "public C++ SDK classes") → **nanobind Python** binds those SDK classes. Rust/Java/others bind the C ABI. | U9 (Rust soon, no duct-tape) + U1. Designing the C ABI after the C++ SDK would let the SDK use types that cannot cross a C boundary (exceptions, templates, `std::` containers, callbacks, shared ownership) and force a retrofit. With the SDK built on the C ABI, every language hits the same entry points, the uniform API is structural, a prebuilt shared library is consumable across toolchains (MSVC/MinGW, libstdc++/libc++), and the C ABI is exercised by Python's full test suite from day one. Cost: the C ABI must exist before Python works; indirection is negligible because bulk data crosses as buffers. This is review D's recommended layering. | host pick, delegated by user |
| L7 | 2026-11-25 | nanobind binds the **public C++ SDK classes**, not core internals (Q1a). | User confirmation. Keeps core refactors from breaking Python; one object model for C++ and Python. | user decision |
| L8 | 2026-11-25 | Uniform **1-based page numbering** everywhere (U8). Collections of pages are addressed by page number (e.g. `doc.page(1)`, mapping/iterator semantics), not by 0-based sequence indices. **Open (Q5):** the pypdf compat shims are 0-based by pypdf contract (`reader.pages[0]`, `insert_page(..., index)`); host proposal: they are the single documented exception, since their only purpose is pypdf drop-in compatibility. | U8. | user decision; Q5 open |
| L2 | 2026-11-25 | _Superseded by L6._ **No C ABI in v1** unless a concrete need appears (no plain-C consumers planned). A C++ SDK is required as the high-level analog of the Python SDK; it may be a separate surface. Python binds C++ via nanobind (exact layer: Q1a below). | User answer to Q1. Supersedes rev 2 D-K8 ("C header is the source of truth") and review D's "Python via C ABI" recommendation. |  user decision |
| L3 | 2026-11-25 | **docling-pdf does not own docling-core compatibility.** It defines its own native types with the same design freedom as pymupdf/pypdfium. The adapter that turns docling-pdf pages into docling-core objects (e.g. the unvalidated fill measured by review C) lives on the Docling/docling-core side. docling-pdf must not make that adapter needlessly hard (stable, documented, cheap accessors). | User answer to Q2. Supersedes rev 2 §8 "pydantic views" and review C option 1/2 placement. Implication: regression groundtruth needs a docling-pdf-owned format (synthesis item 5). | user decision |
| L4 | 2026-11-25 | **Remove the non-threaded facade right after Step 0** (regenerate groundtruth from the threaded path, port tests, delete facade incl. `plib::parser`). | User answer to Q3; Docling no longer depends on it (reviews A, E). | user decision |
| L5 | 2026-11-25 | Editor: native `Document` is the API in every language. **pypdf-compatible `PdfReader`/`PdfWriter` shims: leaning keep** as a thin Python layer over `Document`, pending investigation F on what dropping them would lose. Fate of `PdfEditor` pending F. | User answer to Q4 (asked what dropping means; leans keep if functionality/convenience is lost). Investigation F (`review/step0-F-editor-shims.md`): dropping the shims loses 7 real behaviours unless `Document`'s contract lists them; dropping `PdfEditor` loses nothing (it is a 1-based keyword wrapper). F's proposal to fold `PdfEditor` away was **rejected by the user: keep `PdfReader`, `PdfWriter` and `PdfEditor`.** Resolved: shims kept as a frozen pypdf-6.21.1 compat module (~900 LOC Python) over the native editor; the 7 behaviours go into the editor's contract. Host proposal for U1: **`PdfEditor` is the uniform editor class name in every language** (it *is* rev 2's `Document`), so keeping it adds no second editor API. | user decision; naming = host proposal |
| L1 | 2026-11-25 | Step 0 = scrutinize the rev-2 plan against (a) this fork's code, (b) U1–U6, (c) the docling consumer side, (d) nanobind feasibility, plus inventory removable legacy. No code deletion before the plan is validated. | What counts as "legacy" and what the type/ABI layering is both depend on plan decisions; deleting first risks removing things the plan keeps as successors (§9 "retained capabilities") or the regression baseline. | accepted (host) |

## Step log

| Step | Status | Summary | Artifacts |
|------|--------|---------|-----------|
| 0 — Plan scrutiny | A–F done; L3–L8 taken; external review **APPROVE WITH CHANGES** (`review/step0-external-review.md`), validated (`review/step0-external-review-validation.md`: 10 legitimate, 13 minor, 5 over-engineered, 0 wrong, 12 noise); Q5–Q12 accepted (L10); **rev 3 drafting** | Six investigations (A–F below); synthesis below. Next: external review → rev 3 draft → external review → user approval → Step 1 (facade removal, L4). | `review/step0-*.md` |
| 0b — rev 3 draft | rev 3 final; edits applied | Last external plan round (user, 2026-11-25). Blocking 1a: E1 keep `get_thread_safe_page_buffer` (called by `make_thread_safe_page_decoder`, `document.h:551`); E2 apply L11/Q13 (keep `USE_SYSTEM_DEPS`, delete `qpdf_compat.h` + its uses, delete no-op RHEL job and RHEL-9 `build_rhel.sh`; RHEL 10 system-deps build/test job in step 2e per L12); E3 narrow 1a's grep exit check to live code, drop README `parse.exe`/`docs/legacy` refs. Later: E5 docling-core/pydantic stay runtime deps until 5b; E10 caller-switch rule (3a keeps old decoder, editor rebased at 4f); E12 stride-aware column views in C++/Rust SDKs; V3 Docling no longer drains via `has_tasks`/`get_task` but keep them until 4a. Benchmark sources of C and D preserved in `review/bench/`. | rev 3 + review + validation files |
| 1a — legacy removal | **approved** (2026-11-25): `616512c..321e0b5`, fix-up `baf4deb` | Reviews: Codex APPROVE WITH CHANGES, opencode APPROVE. The validation found 0 blocking items and 6 minor fixes, applied in `baf4deb` (L16), and Codex approved that fix-up with no findings (`review/step1a-fixup-external-review-codex.md`). The fix-up removes comments only and was not rebuilt. Earlier notes: | §12.1 applied in 5 commits plus the report. Host-checked: 65 files, +138/−3699; the §14 grep gate prints nothing; `get_thread_safe_page_buffer` and `USE_SYSTEM_DEPS` still present. Reported tests (macOS arm64): ctest 9/9, pytest 1308 passed / 2 failed / 14 skipped, identical to the baseline (the 2 failures pre-exist and depend on the environment). Deviations: `#include <unordered_set>` added to `src/parse.h` (cxxopts had pulled it in); the whole `tests/README.md` "Re-encoding" subsection removed. Three stale references outside §12.1 left for the review fix-up round (host decision): `tests/README.md:126,567`, `cmap.h:778-779`. Not verified: system-deps/RHEL 10, Linux, Windows, CI, mypy. | `review/step1a-implementation-report.md`, `review/step1a-external-review-{prompt,codex,opencode,validation}.md`, `review/step1a-fixup-external-review-{prompt,codex}.md` |
| 1b — non-threaded facade | **approved** (2026-11-26): 1b.1 `39b2b28..af0bdac`, 1b.2 `4f4009f..5bddc90`, fix-up `43e57c5` (L17–L19) | Scope: plan §12.2; exit per §14 1b. 1b.1 (host-checked commits, tree clean, remaining hits classified): every caller moved off the facade. Reported: pytest 1308/2/14 and ctest 9/9 at every commit, identical to the baseline; the ported writer's output is byte-identical to the facade writer's (4084 files); the dataset manifest is unchanged. 1b.2 (host-checked: 51 files, +263/−2356 across 1b.2; tree clean; facade grep leaves only a test's fake `pypdfium2.PdfDocument`; `get_thread_safe_page_buffer`/`make_thread_safe_page_decoder` present) deleted the facade, its native binding, `docling_parser.h`, the decoder cache, the 27 facade test IDs and `visualize.py`. Reported: pytest 1281/2/15 (1308 − 27 deleted + 1 rename − 1 now skipped, H2), ctest 9/9, the parity gate and the ported writer pass, the manifest is unchanged. Left for review: the README "Use the CLI" block documents an entry point removed in `eed5080`; the `decode_document`/`decode_page` timing keys have no producer; `do_thread_safe` is a no-op until 4a. Reviews: Codex and opencode both APPROVE WITH CHANGES, no blocking item. The validation found 1 legitimate and 2 minor items, 2 claims wrong. The fix-up `43e57c5` was approved by Codex with no findings; the bite check (drop a page, the test fails) was reported by the fix-up agent; pytest 1281/2/15. | `review/step1b1-implementation-report.md`, `review/step1b2-implementation-report.md`, `review/step1b-external-review-{prompt,codex,opencode,validation}.md`, `review/step1b-fixup-external-review-{prompt,codex}.md` |
| 2a — rename to docling-pdf | **approved** (2026-11-26): `5158fd8..67a73f2`, fix-up `4d77cd1`, `1f56087` (L20–L22) | Scope: plan §2, §14 2a. Host-checked: 7 commits, tree clean, `docling_parse/` gone, 125 `docling[_-]parse` hits left (the report classifies them as benchmark records, upstream issue references, the HF dataset name, and attribution). Reported: pytest 1281/2/15 and ctest 9/9 at every commit, identical to the baseline. Clean-venv proof outside the tree: import, `docling_pdf.compat.pypdf`, parse and render; a negative control shows the assets come from the installed wheel. Open: no asset override env var exists to rename (`DOCLING_PDF_RESOURCES` comes with native asset lookup in 2b); the README's LF AI & Data claim and its v6→v7 migration section need the user; 3 mypy errors in `tests/test_regression_parse.py` fail pre-commit (the agent says they predate 2a). CI cannot run without a push. Resolved: Codex APPROVE, opencode APPROVE WITH CHANGES; the validation caught the mypy failure Codex missed and the semantic-release version problem (L22). Fix-up `4d77cd1` (mypy, README v7→v8, comment table) and `1f56087` (8.0.0 with `BREAKING CHANGE:`); reported: pre-commit all green, pytest 1281/2/15, ctest 9/9, `semantic-release print-version` → 8.0.0. Codex approved the fix-up with no findings. Still unverified: CI (needs a push), Linux, Windows, Python 3.11–3.14. | `review/step2a-implementation-report.md`, `review/step2a-external-review-{prompt,codex,opencode,validation}.md`, `review/step2a-fixup-external-review-{prompt,codex}.md` |
| 2b — Python-free core target | **in progress** (user go 2026-11-26): 2b.1 done `c4169e4..6171301`; 2b.2 next (L23–L25) | Scope: plan §14 2b, D-N10, D-N14. 2b.1 (host-checked: 4 commits, 14 files, +315/−76, tree clean, `src/engine/` holds the six moved headers, the pybind11/Python grep on it prints nothing): native engine moved to `src/engine/`; byte span with one copy; GIL release in the binding. Reported: baseline reproduced; pytest 1287/2/15 (+6 new tests: 2 for the BytesIO error, 4 for the GIL release on unload and destruction, which fail with the release removed), ctest 9/9, pre-commit green at every commit. Remaining Python dependency: the `docling_resources` base (2b.2). Not verified: Linux, Windows, CPython 3.11–3.14, CI, system deps, pybind11 2.13, clean-venv wheel. | `review/step2b1-implementation-report.md` |

### Step 0 synthesis (host, 2026-11-25)

Verdict: rev 2 describes the codebase mostly correctly (A) but **does not satisfy U1–U5 as written** (B) and must be
amended to rev 3 before any architectural work. Findings corroborated by more than one investigation:

1. **Non-threaded facade is no longer needed by Docling** (A, E independently; Docling #4244). Only blockers are in this
   repo: ~300 tests via `tests/pdf_builder.py::parse_page`, `visualize.py`, benchmarks, and the regression-truth
   writer. → Facade removal can move from Phase 6 to right after Step 0 (B's S4), once groundtruth is regenerated
   from the threaded path.
2. **Docling uses private decoder access** `_require_page_decoder().get_page_shapes()` (A, E): rev 3 needs a public
   per-shape `Page` query.
3. **Pure pydantic duck-typing cannot work** (C): Docling mutates cells, validates them inside pydantic models, and
   checks `isinstance(cell, PdfTextCell)`. U2 needs coordinated docling-core + Docling changes, or a stopgap adapter.
4. **Uniform API (U1) is best enforced structurally** (D, B): every language, Python included, goes through one
   C++ SDK over the C ABI; page content = one columnar per-page buffer built in the worker, exposed as views/arrays.
   Conflicts with rev 2's "PageData is not a serialized record" (D-K2/D-K3) and with B's "FlatBuffers for
   persistence only"; C's recommended option is consistent with D.
5. **Regression groundtruth is stored as `SegmentedPdfPage` JSON** (E): dropping docling-core needs a new
   comparator/format — missing from the plan.
6. **Windows toolchain (O4) must be decided before the nanobind phase** (D, B): nanobind split mode needs MSVC.
7. **U5 rename is absent**; **locale inventory (D-N11) incomplete** (A); `parse` library is compiled from
   `app/parse.cpp` with `main()`, and `plib::parser` is a second legacy facade (E).
8. **REMOVE-NOW set** (E): ≈580 LOC dead code + ≈24 MB docs, independent of every open decision.

### Step 0 investigations
- **A** Baseline fidelity: verify §0/§1/§9/§15 claims against fork HEAD `2c1d106`. **Done** →
  `review/step0-A-baseline-fidelity.md` (12/18 §0 claims verified, 4 stale paths/wording, 2 partly wrong: C18 and
  C12 locale inventory, which misses raw `std::stod` and QPDF helper calls; `.plans/active/*` moved to `.plans/completed/`).
- **B** Directive alignment & internal consistency: plan vs U1–U5. **Done** → `review/step0-B-directive-alignment.md`
  (U1/U2/U4 partial, U3 contradicted, U5 absent; proposes 17-step resequencing S1–S17).
- **C** Docling consumer side: how docling/docling-core use `SegmentedPdfPage`; feasibility of pydantic-behaving native types.
  **Done** → `review/step0-C-docling-consumer-types.md` (Docling main 4c0a96de, docling-core 2.108.0). Pure duck-typing
  is infeasible: Docling mutates cells, validates them in pydantic models, and uses `isinstance(cell, PdfTextCell)`.
  Recommends docling-core Protocols plus native columnar storage with lazy cached cell objects (needs docling-core and
  Docling PRs); stopgap is an unvalidated adapter that fills real docling-core objects (~7–8× cheaper than today).
- **D** nanobind & zero-copy marshalling feasibility for the planned object model. **Done** → `review/step0-D-nanobind-marshalling.md`
  (recommends Python → header-only C++ SDK → C ABI; columnar per-page buffer as canonical content with views/array
  columns; nanobind 3.1.0 split mode needs MSVC on win_amd64, so O4 must precede Phase 4).
- **E** Legacy inventory: what can be deleted now vs. after which phase. **Done** → `review/step0-E-legacy-inventory.md`
  (REMOVE-NOW ≈580 LOC + ≈24 MB docs; C18 stale — Docling no longer uses `PdfDocument` since Docling #4244; the
  non-threaded facade is still needed only by this repo's ~300 tests and the regression-truth writer, which stores
  `SegmentedPdfPage` JSON; 10 DECIDE questions).

## Open questions for the user

Answered 2026-11-25 → see L3–L8 (Q1a → L7, Q4a → L5).

Changes accepted from the validated external review, to be applied in rev 3 (IDs from the validation file):
R1 Docling-side adapter is transitional, not U2-compliant; U2 milestone owned by Docling · R2 L4 ports the
groundtruth *writer* to the threaded path (no truth regeneration; `test_regression_threaded_parse.py:197–210`
already checks the threaded path) · R3 `app/render.cpp:631` uses the NAIVE renderer, so E's REMOVE-NOW item
must drop `render.exe` in the same commit · R4 views hold ref-counted handles; `close()` drops only the wrapper's
reference · R5 B's S1–S17 superseded; facade removal keeps `has_tasks`/`get_task` (used by `iterate_results`) ·
R6 proposed **L9**: canonical page content = native owned storage + C ABI descriptors; `PageData`/FlatBuffers is
explicit persistence only · R7 rev 3 inventories every 0-based page reference (editor, raw decoder,
destinations, widget lists) · M1 the review's six-step serial order, with a plain-C consumer test instead of an
early Rust smoke client. Rejected as over-engineered: MinGW/custom Windows backend (NB1/NB4), full artifact matrix
at rename (M2b), ABI struct versioning (M3b), persistence trust-boundary tests (M3e), free-threading matrix (M4c).

**All of Q5–Q12 accepted by the user as recommended (2026-11-25)** → decision L10. U8 is amended: the pypdf
compat shims, in a pypdf-named submodule, are the single 0-based exception.

Open after the rev 3 review validation (validator recommendation in brackets):
- **D1** Does "system library available" (L11) include EPEL? [RHEL 10 base repos only; per-library switch; Blend2D
  and jbig2 always bundled — Blend2D is in neither RHEL 10 nor EPEL 10; json, utf8cpp, cxxopts, loguru only in EPEL;
  RHEL 10 has qpdf 11.8.0 vs bundled 12.4.2]
- **D2** RHEL 10 system-deps CI job as new step 1c, before the rename [yes] → user chose: with packaging, step 2e (L12)
- **D3** Keep the editor's raw-object inspection (`trailer`, `get_object`, `is_modified`) [yes]

Open after step 2a (L22):
- **Q15** The new `docling-project/docling-pdf` repository needs docling-parse's `v7.x` tags, at least `v7.28.0`, before its first release. Otherwise semantic-release (`tag_only`) computes 1.0.0 instead of 8.0.0. [Recommendation: push the existing tags when the repository is created.] Not blocking until release (5c).

Open after step 1a (L16):
- **Q14** Restore the regression page-selection tool (removed upstream in `38bf252`; `PINNED_PAGES`/`ALWAYS_KEEP_PAGES` lived only there)? Open; to be decided before 5a (docling-pdf-owned groundtruth).

Open after L11:
- ~~Q13~~ **Answered 2026-11-25: RHEL 10 only.** The system-library build targets RHEL 10's packaged
  dependency versions; the qpdf-10 compat shim can go (RHEL 9 not supported). The CMake version floor and the
  replacement system-deps CI job are to be derived from RHEL 10 packages when L11 is applied.

Q5–Q12 as asked (recommendation in brackets, all accepted):
- **Q5** Amend U8: pypdf shims are the single 0-based exception, in a pypdf-named submodule [yes].
- **Q6** `PdfEditor` is the editor class name in every language [yes].
- **Q7** L9: canonical content = native owned storage [yes].
- **Q8** Drop CLI apps `render`, `parse`, `analyse`, `parse_fonts`; keep only `run_scaling` (benchmarks) [yes].
- **Q9** Allow a transitional Docling adapter, labelled non-U2 [yes].
- **Q10** `PageData` persistence in v1 [defer].
- **Q11** Free-threaded wheels in v1 [no].
- **Q12** Windows amd64 on MSVC `/MD` [yes].

Original blocking questions (asked 2026-11-25):
- **Q1** Python layering: through C++ SDK → C ABI (D's recommendation) vs nanobind directly on the core.
- **Q2** Docling consumption: docling-core Protocols + native columnar pages (needs docling-core/Docling PRs) vs
  stopgap adapter filling real docling-core objects vs both (stopgap first).
- **Q3** Non-threaded facade: remove right after Step 0 vs at Phase 6.
- **Q4** Editor: native `Document` as the only editing API (drop `PdfEditor`/pypdf-compat shims) vs keep them.

Non-blocking, host defaults proposed (user may override): MSVC on win_amd64 (D); U5 names `docling-pdf` /
`docling_pdf` / C prefix `dpdf_`; widen D-N11 to all locale-sensitive numeric parsing (A); E's 10 DECIDE items
(CLI apps, `.plans/`, system-lib builds, `export_dclx.py`, `visualize.py`, 146 MB PNGs, Python 3.10, Pillow
optional, CI workflows) to be batched into rev 3.
