# Audit 5 — decisions, open points, hardening, Docling's AGENTS.md, forgotten questions

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - R5, §1.3 and §2.2 on `max_num_*`: no decoder has read them since upstream #208, not "since #278" ([6b §1](audit-6b-content-model.md#1-the-fake-max_num_-caps)).
> - §4 table, "attachments are reported as file specs, not read": true for the parser only. The editor returns the bytes in all four languages, without a limit ([6b §3](audit-6b-content-model.md#3-attachments-embedded-files)).
> - R6 and F10 ("add the option only if RSS grows, else delete the field"): overruled. The option stays public (L184 (3)); the measurement sets its default ([6a §5](audit-6a-render-geometry-options.md#5-release_native_memory_every_n_pages)).
> - R1 and R8: settled by L184 (2) and (1).

Status: DONE (the leak bisection in §3.4.1 was added after the hand-back). Auditor: independent read-only sub-agent, 2026-12-08, HEAD `80969cf`.
Inputs: audits 1–4 in this folder (audit 1 still in progress), `docs/plans/LEDGER.md` (decisions L1–L183,
backlog B1–B59, open questions), the plan, the code, `docling_release/AGENTS.md`. Probes in `/tmp/audit-final/`
(scripts `mkpdf.py`, `guard.py`, `probe.py`), run against the in-tree module. No build, no test suite.

Filter used throughout (the user's): an item counts only if it changes what a real client sees or pays —
Docling, a Python/C++/Rust user, a packager. Process-only items are left out or listed in one line.

## 0. Verdict in brief

- **The port is faithful; the asset is not yet safe or ready to freeze.** Audits 1–4 show the output equals
  docling-parse 7.28 bit for bit and the process held its own rules. What they could not show is what happens with
  hostile input, and that is where this audit finds the serious problems.
- **Critical (new finding, pre-existing code):** a form XObject that draws itself (640 bytes), or 200 nested forms,
  **kills the process** (signal 10, stack overflow) at Docling's default settings — in docling-pdf and in
  docling-parse 7.28. Files of 0.5–1.2 MB cost **1.5–5.5 GB for one page** (decompression bomb, huge page box,
  big real image); there is no limit on canvas, image or decompressed size. Fuzzing: never. Leak checking: never
  (switched off in every sanitizer run); a 1,000-iteration load loop grows RSS by ≈ 72 KiB per iteration, from the eager render path and the editor (§3.4.1).
  CI: never ran; x86-64: never executed.
- **Decisions to revise** (§1.2): one Python editor and one error family (R1); decide whether the editor freezes
  with the parser (R2); the private render export out of the shipped library (R3); the parser's password handling
  (R4, probe-confirmed); real limits instead of the dead `max_num_*` fields (R5); B57 needs a Linux measurement (R6).
- **Host decisions that were the user's** (§1.3): the second Python editor shape (L116 b13/b14, L65 D1), L74 D1
  (reversed the user's L70), L52 (page errors always `UNKNOWN`), keeping the engine split and `run_scaling`'s
  private path against plan §12.3 (L60/L80), L38.
- **Forgotten questions with consequences** (§5): no x86-64 run and no backup of 625 unpushed commits; upstream
  docling-parse has 11 commits and a new reference dataset since the fork, with no plan to bring them over; the
  wheel lacks the third-party licence notices; nobody owns the Docling-side change.

## 1. Decisions

### 1.1 How decisions were taken (numbers)

The decision table has 182 rows (L1–L183, L-numbers with gaps). By the "Status" column: 80 user, 85 host,
17 mixed (user for the named A-items, host for the scoping "b-items"). Most host rows are step records ("4c.1
done, host-checked: 5 commits …") and review fix-up rounds; they decide nothing a client sees. The client-visible
host decisions hide inside the mixed rows, as "host b1–b17 of the scoping accepted" (L52, L60, L71, L80, L90,
L100, L116, L166).

### 1.2 Decisions I would revise now

Each item: what was decided, what a client sees, evidence, what I recommend.

**R1. Two Python editors and two exception families** — L99 Q22 (user: the uniform editor uses the names of
today's Python `PdfEditor`), then L116 b13/b14 (host: the public `docling_pdf.PdfEditor` stays a Python class
with the v7 return types and maps errors back to `pdf_errors`), L65 D1 (host: the new error classes are not
mapped onto `pdf_errors`), L126/L127 (host, implementation).
- What a Python user sees: `import docling_pdf as dp; dp.PdfEditor` is a 2,900-line wrapper that returns
  `PdfBox`, dicts and `PdfImage`, raises `pdf_errors.PdfPasswordError` (not a `dp.Error`), and has 28 members no
  other language has; `dp._native.PdfEditor` is the specified editor with other names for the same things
  (audit 4 §1.2 row "PdfEditor", probe `py_err.py`; audit 3 D1–D5). `except dp.PasswordError` catches a parser
  failure but not the same failure from the editor.
- Known users of the v7 editor shape: none (audit 4 §3.3: no import in Docling or anywhere in the dev tree).
- Recommend: one editor (`docling_pdf.PdfEditor` = the native class plus the few Python idioms: path/stream
  input, `to_pil`, write to a stream); `compat.pypdf` is the only facade. About 2,600 lines go (audit 3 rank 1).
  Do it before the first release: after a release, every v8 user depends on whichever shape ships.

**R2. The editor is in the same library and in the same ABI freeze** — L5/L10 Q6 (user: keep `PdfEditor`,
same class name in every language). Nobody asked whether it ships in the same library and freezes with the
parser in 5c.
- What a client pays: Docling installs and loads 74 editor functions it never calls (≈40 % of the C ABI, ≈52 % of
  the C ABI implementation, ≈60 % of the conformance rows; audit 4 §3.2). The 5c freeze would freeze them,
  including the string-typed enums on the editor's write side (`set_page_box(…, const char* box)`, 8 such
  parameters, audit 4 C4) and the untyped JSON reads (`get_fields`, page `annotations`, audit 3 §1.3). The editor
  code came from docling-parse PR #467, one day before the fork, which the user's own review rejected ("request
  changes": silent document damage on forms and handles).
- Recommend: decide before 5c. Cheapest: ship it in the same library but keep the editor functions out of the
  frozen set (documented as provisional, own version number). Larger: a separate module/library over the same
  core (audit 4 §3.6 option C). Either way the parser freeze stops depending on the editor.

**R3. The private render export ships in every library** — L158 (user, "an accepted bend of L7").
- What a client sees: `dpdf_private_page_render_export` is an exported symbol of every `libdocling_pdf`, and
  `_native._page_render_export` is reachable from Python; every page handle carries five members and a
  `once_flag` for it (audit 3 §1.2). Once the ABI is frozen, removing an exported symbol is a break for anyone
  who found it.
- Recommend: before 5c, compile it only in a test build, as `DPDF_WRITE_PATH_FAULTS` already does
  (`src/capi/write_path.h:53`). The user's reason (keep the old render references checkable) still holds in a
  test build.

**R4. A text password is prepared only by the editor** — L110 (user: "one behaviour in C, C++, Python and
Rust"). The implementation applied it per language, not per entry point: the editor SASLprep-normalises a text
password and also tries Latin-1 and raw UTF-8; the parser and `page_count` pass it unchanged
(`docs/api/spec.md:462-468`, `src/capi/pdf_password.h`; audit 3 D7). Pre-existing: docling-parse 7.28's parser
also passed the password unchanged (`2c1d106:docling_parse/pdf_parser.py:1324-1362`), only its Python editor used
`_pdf_password.py`; the port kept the split.
- What a client sees (probe P15, §3.4): an AES-256 file whose password is typed as `"ﬁx"` opens in `PdfEditor`
  and fails in `Parser.load` and `page_count` with `PasswordError`. Docling uses `Parser`.
- Recommend: apply the same preparation in `dpdf_parser_load` and `dpdf_page_count`. It only adds candidates,
  so every password that opens today still opens. Not an ABI change.

**R5. The "work/limit" options the user asked for do not exist** — L70 A2 (user: expose `keep_bitmaps`,
`max_num_lines`, `max_num_bitmaps`, … "docling-pdf is a standalone product"); L74 D1 (host, "the user may
override"): `max_num_lines`/`max_num_bitmaps` are not exposed because no decoder reads them (true: unused since
upstream #278; backlog B32). No later user answer to D1 found.
- The host's call was correct (exposing a cap that does nothing would mislead). But the user's intent — a
  standalone product needs limits — stayed unserved, and §3 shows that the library has no limit on page canvas
  size, declared image size or decompressed size.
- Recommend: revise in the user's direction: real limits with safe defaults (§3.5), not the two dead fields.

**R6. The memory-release route (B57)** — L163/L170 (user: no route; keep the inert field "I hope it be
effecting something!"). The user was told it is inert.
- New evidence: audit 1 §3.2 measured peak RSS 43–52 % lower than docling-parse 7.28 *without* any release,
  where the old run released every 128 pages, and §3.4 found that on 7.28 itself release-every-128 versus never
  changes neither throughput nor peak RSS (≤ 5 %) — on macOS. Docling's servers run Linux with glibc, where
  `malloc_trim` matters most; nobody measured that.
- Recommend: one Linux (glibc) measurement of a long document before Docling integration. If RSS grows, add the
  option (ABI-additive, not freeze-blocking); if not, delete the inert field and Docling's knob becomes a no-op
  to remove on Docling's side.

**R7. `run_scaling` bypasses the C ABI** — L10 Q8 (user: keep the `run_scaling` benchmark); plan §12.3 (user-
approved rev 3) said the parser/renderer engine split goes in 4a; L60 (host) deferred it "to 4c", L80 (host)
"to 5b", 5b scoping kept it because `run_scaling` uses it.
- What a client sees: published benchmark numbers come from a path no client can use (it uses the internal
  renderer engine and releases memory every 128 pages, which no binding can; `scripts/benchmarking/README.md:386`).
  It also keeps ≈650 lines of engine API alive and the cxxopts dependency (audits 2 §2.3, 3 §1.2).
- Recommend: replace it with a client of the public C++ SDK (audit 1 already wrote one,
  `bench/audit-runtime/perf_client.cpp`, and found the SDK and Python equal), then delete the engine leftovers.
  Not a freeze blocker; do it before numbers are published again.

**R8. Python floor 3.11** — D-N15, carried into plan rev 3 (approved as a whole, L13; originally a "host default,
user may override" item, LEDGER open-questions section). Docling requires `>=3.10` and its AGENTS.md asks for
3.10+ compatible public APIs.
- What a client sees: Docling cannot depend on docling-pdf unconditionally until it drops 3.10. Python 3.10 is
  past end of life (October 2026). The package source uses no 3.11-only feature (grep for `Self`, `StrEnum`,
  `tomllib`, `except*`, `ExceptionGroup`: none), so 3.10 would mostly be a classifier and wheel-matrix change
  (not tested).
- Recommend: keep 3.11, but ask the Docling maintainers now; lower to 3.10 only if they ask (cheap, by the grep).

**Not revised (checked and fine for clients):** L38's qpdf-11 hyperlink difference (RHEL system build only, one
extra link on two corpus files, the test is strict; a packager-visible difference that should have been told to
the user, but it is upstream qpdf behaviour); L114 integer destinations (user; 0 of 2,602 corpus items); L80 A3
RGBA8 only (user; RGB8 can be added without a break); the rotation field's new meaning (audit 1 class 5; host;
no consumer in Docling).

### 1.3 Host decisions that were the user's to take

"The user's to take" here means: it fixes what a client sees, and the user was not asked (or was told "the user
may override" and never answered).

| ID | What the host decided | Why it was the user's |
|---|---|---|
| L116 b13, b14 (+ L65 D1, L126) | The public Python `PdfEditor` keeps the v7 return types and its own error family next to the native editor and `dp.Error` | It created the second Python editor and the second exception family (R1): the most visible API-shape choice in the Python package. L99 Q22 (user) settled method names, not a second class. L113's host note told the user "the Python `PdfEditor` class is not legacy (it is the uniform API)", which framed the later questions |
| L74 D1 | `max_num_lines`/`max_num_bitmaps` not exposed, although the user's L70 listed them | Reverses a user decision; the host wrote "the user may override", but no answer is recorded. The right technical call, but the user's intent (limits) needed a decision (R5) |
| L52 b-items | A page error has category `UNKNOWN` "until 4a" | Never revisited; it is now the specified behaviour in all four languages (spec §1.3 "Page errors") and would be frozen in 5c. A client cannot tell a damaged page from an unsupported one or, after §3.5, from a page over a limit |
| L60 (host part), L80 b-items, 5b scoping | The parser/renderer split and `run_scaling`'s engine access stay | Plan §12.3 (user-approved) said they go in 4a. The host extended the user's "do not touch arbitrary stuff" (L60 A5) to a planned deletion without asking (R7) |
| L38 | qpdf 11's extra hyperlink accepted as a test-only known difference | An output difference between two shipped builds (bundled vs RHEL system). L143's own rule says "no difference is host-accepted"; this one predates it and was never put to the user. Low stakes |
| spec §7 / step4b scoping b11 (L71 b-items) | `rotation` is the applied `/Rotate`, not the old residual angle | A field that changed meaning (audit 1 class 5); low stakes (no consumer found) |
| L66 (1) | Rust: parser and run share one non-fair lock | Rust concurrency behaviour a user notices (a parser call can wait for a run's `next`). Reasonable; "user may override", unanswered |

### 1.4 Where the process worked

- **No output change slipped through.** Audit 1 compared 6,465 pages bit for bit with docling-parse 7.28; every
  difference is explained in the ledger, and all but the rotation field have a user decision. Audit 2 found 0
  drift commits in the core and 0 reference files regenerated or edited.
- **The port rule L42 held.** Audits 2 and 3 found no engine fix outside L42; the ledger applies it in every
  fix-up round (introduced / pre-existing / upstream). I found no fix made against L42 (§2.3).
- **Reviews found real bugs and the fixes came with tests that fail without the fix.** Examples: SDK spans that
  outlived their storage (L54, found under the address checker); a Python race where one run could take another
  run's page (L66 (3) → L67 (2), fixed with one shared call mutex and a test); a Rust log callback that freed its
  own captures (L67 (1)); 4e/4f fix-up rounds (L107, L132).
- **The user was asked the big questions** (layering, nanobind, editor names, passwords, write path, every
  deletion outside the plan, every accepted difference after L139/L143) and the ledger records the verbatim
  answers. The weak spot is the batch acceptance of scoping "b-items": that is where the client-visible host
  decisions in §1.3 come from.

## 2. Open points (one list)

Sources: backlog B1–B59 (B56 was only reserved), open questions Q15/Q16/Q44/Q45, audits 1–4, and §3 of this
audit. "Before freeze" means before the 5c ABI freeze or before Docling switches, whichever comes first: the item
changes output, memory, crash/security behaviour, or an API shape that is costly to change after a release.

### 2.1 Fix before the ABI freeze / Docling integration

| # | Item | Source | Why a client cares |
|---|---|---|---|
| F0 | **A form XObject that draws itself, or 200 nested forms, kills the process** (signal 10, a stack overflow in the worker): a recursion guard for forms with a hostile test. Pre-existing (docling-parse 7.28 crashes the same way) | §3.4 P11–P14 (new) | A 640-byte upload takes down a Docling or docling-serve worker with every document in it. L42 (c) "crashes … security holes": fixable now without a user decision on output |
| F1 | **Limits on hostile input**: a cap on page-canvas pixels, on decoded image size, on decompressed stream size; a per-page work budget or a documented "run in a subprocess" rule; the known denial-of-service cases B1 (outline: 380 KB file → 2.1 GB), B33 (30,000 off-page words: > 100 s), B34 (inline image samples kept on parse-only pages), B40 (huge scale → `INTERNAL`) | §3.3–§3.4 P1–P10; B1, B33, B34, B40, B32 | Docling and docling-serve parse uploads from anyone; a 0.5–1.2 MB file costs 1.5–5.5 GB for one page at Docling's defaults. Safe defaults change behaviour, so they belong in v1 |
| F2 | One Python editor and one exception family | R1; audit 3 D1–D5; audit 4 §5.1 | The shape every Python user codes against |
| F3 | Decide what of the editor the freeze covers (separate, or provisional); if it is frozen: int enums instead of the 8 string-typed enum parameters, and a schema (or tables) for the JSON-text reads | R2; audit 4 C4; audit 3 §1.3 | Frozen shapes cannot change later |
| F4 | The private render export only in a test build | R3; audit 3 §1.2 | Removing an exported symbol after the freeze is a break |
| F5 | The same password preparation in `Parser.load` and `page_count` as in the editor | R4; audit 3 D7 | Docling opens files through `Parser` |
| F6 | A library version accessor (`dpdf_version()`, `docling_pdf.__version__`, C++/Rust) | audit 4 gap 4 | ABI version 0/1 cannot tell builds apart; bug reports and wrappers need it |
| F7 | Page-error categories (now always `UNKNOWN`), including one for "over a limit" if F1 adds limits | audit 4 gap 3; L52 | A client cannot tell a damaged page from an unsupported or an over-limit one |
| F8 | ABI clean-ups that are free now and breaking later: `dpdf_run_next`'s page error with status OK and `*err` set (audit 4 C2) — change or document in the header; the duplicate source constructors (D9); `CANCELLED` and Rust `Closed`, never produced (audit 3 §4); the three bare booleans of `dpdf_editor_open` (C3) | audits 3, 4 | Each becomes permanent at the freeze |
| F9 | `PageRequest.range(doc, 1, sys.maxsize)` raises `TypeError` (int32); Docling's default end is `sys.maxsize` | audit 4 §4.1 | A direct migration trap |
| F10 | B57: measure RSS on Linux (glibc) for a long document; add the release option only if it grows, else delete the inert field | R6; audit 1 §3.2 | Docling sets 128 by default; today the knob would be dead |
| F11 | Run once on x86-64 (Linux, macOS, Windows amd64), and again on Windows ARM64 and RHEL after the 5b build changes | Q16; L183 "not verified"; §5 Q1 | Every test and benchmark so far ran on arm64; Docling's servers are x86-64 |
| F12 | Third-party licence notices in the wheel and the LICENSE placeholder | §5 Q4 | Binary redistribution terms (Apache-2.0, BSD, FreeType licence) |
| F13 | Dataset publication and the `tests/constants.py` pin (with B53's manifest check); until then the CI regression jobs stop at start | L175, Q41/Q44/Q45, B53 | Without it nobody outside this Mac can run the regression |

### 2.2 After v1

- **Output, pre-existing, same as docling-parse 7.28 today** (a fix changes output, so each needs the user's
  yes): B31 `/Rotate` outside 0…359 puts cells outside the reported crop box (audit 2 probe); B10
  `rendering_mode` −1 on pages without `Tr`; B44 reversed `/Rect` on the editor route; B36 the FreeType cache
  stops at 24 files, so a render depends on what the process rendered before (matters in long-running
  services); B38 renders depend on the floating-point rounding mode.
- **Capabilities clients will ask for**: B35 decoded image pixels (Docling's picture path; until then "render the
  crop"); Python `to_pil()`/buffer protocol on `Image`, `repr`/`==`/unpacking on value types, positional `page_no`
  (audit 4 P1–P5); text-in-rectangle query (audit 4 §4.1); B58 per-occurrence timings (user, L178).
- **Editor behaviour**: B43/B46/B49/B50 (a refused edit marks the document modified or keeps part of the edit),
  B47/B48 (password normalisation details).
- **Simplification** (no client change): `run_scaling` onto the SDK, then the engine leftovers and cxxopts go
  (R7; audit 2 §2.1, ≈650 lines; B23, B26, B59); write-path ACL/owner copying (audit 3 rank 3); the XMP text pair
  (D8); `DOCLING_PDF_NANOBIND_SPLIT`, the `__init__.py` double listing, `PdfEditor(loglevel=)`; the groundtruth
  converter and the pydantic test dependency after the dataset is published; B32 (if F1 does not use the fields).
- **Tests worth adding** (cheap, protect Docling-read fields): a corpus check of `rendering_mode` and text direction
  (no check before or after the port, audit 2 §3.4); `shape_lines` clip and curve semantics (lost with G2, audit 2
  §3.2); B30, B39.
- **Docs**: the spec without step and ledger ids (257 of them), the README's stale CLI flag and module names
  (audit 3 §5); a migration note that `DOCLING_PARSE_{FALLBACK,ARABIC_FALLBACK,CJK_FALLBACK}_FONT` are now
  `DOCLING_PDF_*` with no fallback, so a service that set the old name silently loses its CJK font (audit 2 row 8).
- **Build tooling**: B12 (CI's `Debug` never applies), B13, B14, B17–B19, B21, B29; B2 (win_arm64 blend modes,
  a Blend2D fork patch), B51.
- **Benign races documented as "startup only"**: B8, B11, B27; B28, B4, B7, B45, B54.

### 2.3 Drop or close

- Legacy code that no longer exists: B22, B24, B37, B41, B52. Closed by a decision: B42 (L114), B25 (Q14).
- Upstream noise, to keep only as notes in a sanitizer recipe: B5, B6, B15, B16, B20. B3 (covered by newer tests),
  B9 (log noise), B55 (a timing margin), B56 (reserved, never used).
- Q44 (copy the old dataset's unread folders) can be answered "no" at publication; Q45 resolves with F13.

**Fixes made although L42 said not to:** none found. Audit 2 §4.1 lists every engine fix with its L42 basis; my
scan of the host rows for "pre-existing … fixed" found none either. What went beyond the port is scope that the
user chose, not fixes: the native write path with ACL/owner/DACL copying on three systems (L112, against the
host's recommendation), the XMP codec emulation, and SASLprep with the new utf8proc dependency (L110).

## 3. Hardening and leak checking

### 3.1 What was done (from the ledger and the step reports)

| Practice | Done? | When, on what, how often | Evidence |
|---|---|---|---|
| Address + undefined-behaviour checking (ASan/UBSan) | Yes, by hand, about once per step | 3a (Ubuntu arm64 container, GCC 13.3: page finalization), 3b (C and C++ conformance, 49 rows, release-then-view), 3c (Python views, 58 tests), 4a–4f and 5b.1 (macOS: the C and C++ runners, `run_lifecycle`, editor finalization). Each run had a "bite" (the bug put back, the checker fires). Inputs: the generated conformance fixtures (11 small PDFs, ≈1,000 TSV rows). **Never on the regression corpus, never on bo767, never over the Python suite, never on Rust** ("Rust under a sanitizer: not verified", L134) | L48, L52–L54, L57, L74, L82, L93, L101–L104, L118, L119, L169 |
| Leak checking | **No.** The Linux runs set `ASAN_OPTIONS=detect_leaks=0` (step3b2 §4.1, step3c3 §4.2); macOS's address checker has no leak detection. 3a's report says "Leaks … were not checked" | — | `review/step3b2-implementation-report.md:89`, `step3c3:144`, `step3a3:148` |
| Data-race checking (TSan) | Yes, targeted, macOS | One case per concurrency claim, 50–200 iterations, with bites: first parser creation (font tables), run cancel/destroy, same-page render, encoded images (once from an uncommitted scratch program, L84), `document_info` during a run, editor detached pages. Bundled qpdf, Blend2D, FreeType, libjpeg are not instrumented (L81, L84) | L29, L53, L74, L81, L84, L86, L93, L101 |
| Load loops / soak | Indirect only | No soak test. Audit 1 ran 96 timed runs over 3,683 bo767 pages and a 6,465-page parity run without a crash; this audit's small load loop shows steady RSS growth (§3.4.1) | audit 1 §2–§3 |
| Fuzzing | **No** | No fuzz target in the tree (`git grep LLVMFuzzerTestOneInput`: none), none at `2c1d106` either; qpdf is fuzzed upstream (OSS-Fuzz), the content interpreter, fonts, CMaps, the Blend2D fork, the JBIG2 copy and the C ABI are not | grep |
| Static analysis | **No** | No clang-tidy, cppcheck or CodeQL; compiler warnings `-Wall -Wno-sign-compare` (audit 1 build log), no `-Werror` | `CMakeLists.txt`, workflows |
| ABI checks | Partial | Export allowlist + Linux symbol check (`checks.yml:153`), committed bindgen output checked byte-identical, stub drift check. No ABI baseline tool (none needed before the freeze, needed after it) | L52, L106, `checks.yml` |
| Sanitizer recipe in the repository | **No** | The flags, suppressions (`signed-integer-overflow:arm_neon.h`) and `ASAN_OPTIONS` live only in step reports; `git grep -- -fsanitize` finds nothing tracked | grep |
| CI | **Never ran** | 625 commits not pushed (Q16) | `git rev-list --count origin/main..main` |

So the concurrency and lifetime claims of the new boundary (handles, columns, views) were checked carefully and
with bites, on small fixtures. Robustness against hostile input — the main risk of a PDF parser — was not
checked at all.

### 3.2 Against current practice for a native library that parses untrusted PDFs

What comparable projects do (qpdf, poppler, MuPDF and PDFium are all in OSS-Fuzz; qpdf ships a "fuzz mode" and
global limits; PDFium caps image and canvas sizes; MuPDF takes a memory limit through its allocator):

| Practice | docling-pdf |
|---|---|
| Continuous fuzzing of the parser and of the public API (load → run → read every table → render) | none |
| Sanitizer jobs in CI (ASan+UBSan over unit tests and a corpus sample; TSan over the threaded tests) | none in CI; by hand, small fixtures |
| Leak checks in CI (LeakSanitizer on Linux) | never, switched off |
| Static analysis in CI | none |
| Limits on declared sizes before allocation (image W×H, canvas, decompressed bytes, nesting, object/operator counts) | only nesting in places (§3.3) |
| Memory/time limit per document, or an interruptible page | none; a started page cannot be stopped (`cancel` waits for pages in flight, spec §6) |
| Documented guidance "run untrusted input in a separate process" | none (`git grep -i 'untrusted\|hostile\|malicious\|subprocess'` over README and docs: no hit) |

### 3.3 Limits on hostile input in the code

| Where | Limit? | Evidence |
|---|---|---|
| Render canvas (page box × `scale`, or `canvas_width/height`) | **No cap of our own.** `resolve_canvas_size` (`src/render/config.h:206-246`) computes `ceil(width × scale)` and `ceil(height × scale)` with no maximum; `set_size` (`blend2d_renderer.h:2245-2250`) calls `image_.create(width, height, PRGB32)` without checking its result. The scale validators only check finite and > 0 (`docling_pdf.cpp:1592,1987`). The `double → int` cast overflows (undefined behaviour) for a page extent × scale above 2³¹. The bound in practice is Blend2D's: 65,535 px per side and, measured (P2), a canvas of about 2 GiB; the RGBA copy doubles it, so ≈ 4 GB per render per thread | code; P1–P3 |
| Page box from the file (`/MediaBox`, `/CropBox`, `/UserUnit`) | **No cap.** Read as given (`page_dimension.h:215-216, 348-353, 424-425`); ISO 32000's 14,400-unit page limit is not enforced. Docling renders every page at scale 1 (eager), so a page box decides the canvas | code |
| Declared image size (`/Width`, `/Height`) | **No pixel cap before decode**; decoded into `int` (`page_xobject_image.h:392-404`) and used for `resize(w × h)` of soft masks (`:1339, 1383, 1425`). Sample-length checks exist (`:1308-1412`), and P7 shows that a size declared without matching data is skipped. An image whose data really decodes to its declared size is decoded in full (P9, P10) | code; P7–P10 |
| Decompressed stream size | **No cap.** `getStreamData(qpdf_dl_specialized)` (`page_xobject_image.h:1140`) and content streams decode fully; qpdf's `Pl_Flate::memory_limit` and `global::limits::dct_max_memory` exist (bundled qpdf 12) but are not set anywhere in `src/` (grep: no `memory_limit`, no `qpdf::global`) | code, `externals/include/qpdf/Pl_Flate.hh:48-53`, `global.hh` |
| Recursion: Type 3 glyph procedures | Yes, depth 8 (`stream.h:2199`), with a test | code |
| Recursion: tiling patterns, soft masks | Yes, depth caps (`stream.h:177-187`, `nesting_scope`) | code |
| Recursion: outline | Yes, cycles cut by object identity and a depth cap (`outline_helper.h`, L41), with tests; but B1 (shared child chains, quadratic memory) is open | code, B1 |
| Recursion: structure tree | cycles broken by object identity (`structure.h:247-251`) | code |
| Recursion: form XObjects (`Do` of a form) | **No guard** in `do_form` (`stream.h:2007-2140`) or at the `Do` dispatch (`:2846-2870`): no depth counter, no "form being drawn" set. Probes P11–P13: the process dies | code; §3.4 |
| qpdf object parsing | qpdf's own: nesting limit (always on), 5,000 objects per container when damaged, 25 filters per stream | `global.hh` |
| Result queue | Bounded (`max_pending_results`, default 32) | `docling_threaded_base.h:932` |
| `max_num_lines`, `max_num_bitmaps` | Dead fields (B32); no cap on cells, shapes, images or operators per page | L74, B32 |
| Work per page | No budget; B33 (30,000 off-page words: > 100 s) | B33 |

### 3.4 Probes

Run after audit 1's timing runs had ended (06:36), against the in-tree module, one page per document, `Parser(threads=1)`,
as a client calls it (`probe.py`: parse-only like Docling's default content; `eager` = `renderable=True,
eager=RenderConfig(scale)`, Docling's default path; `render` = `page.render(scale)`; `bytes` = `keep_image_bytes`
and `encoded_image(i)`, Docling's picture-image path). Each probe runs in a child under `guard.py` (RSS cap, time
cap); "peak" is the child's own `ru_maxrss`. PDFs from `mkpdf.py` (each under 1.2 MB). Raw output:
`/tmp/audit-final/probes.txt` and the reruns below.

| # | Input (file size) | Mode | Result |
|---|---|---|---|
| P1 | letter page, `scale` 10 / 20 / 28 / 31 | render | images 6120×7920 … 18972×24552 px; peak RSS **1.5 GB at scale 20, 3.6 GB at scale 31** (the canvas plus its RGBA copy: twice the image) |
| P2 | letter page, `scale` 34, 40, 60, 200, 1e7 | render | `InternalError: … failed to begin Blend2D context (BLResult=65537)`, no crash. The real ceiling is Blend2D's: a canvas above ≈ 2 GiB is refused (scale 31 = 1.86 GB passes, 34 = 2.24 GB fails), as an out-of-memory error, not `INVALID_ARGUMENT` (B40) |
| P3 | `/MediaBox [0 0 20000 20000]` (590 B) | eager, scale 1 | renders 20000×20000 px; **peak RSS 3.1 GB for one page of a 590-byte file**. With 12 render threads and such pages, ≈ 12 × 3 GB |
| P4 | `/MediaBox` 50000² and 1,000,000² | parse | fine (page size reported as given) |
| P5 | same | eager, scale 1 | page error `UnknownError(… BLResult=65537)` — a clean page error, but with no category (F7) |
| P6 | content stream: 512 MiB of spaces, Flate (510 KB) | parse | parses; **peak RSS 1.56 GB** (≈ 3,000 × the file size); 64 MiB variant: 214 MB. No decompression limit |
| P7 | image XObject that declares 60000×60000 RGB with 1 KiB of data (706 B) | parse, eager, bytes | fine: the sample-length check skips it (`encoded image 0: 0 bytes`). A declared size alone does not allocate |
| P8 | image XObject 20000×20000 RGB whose Flate data really inflates to 1.2 GB (1.1 MB) | parse | fine (parse-only pages skip samples, 4b b8) |
| P9 | same | eager, scale 1 | **peak RSS 4.4 GB, 3.3 s** for one 612×792 page (the image is decoded at full size, then scaled) |
| P10 | same | bytes (`keep_image_bytes`, `encoded_image(0)`) | **peak RSS 5.5 GB, 4.5 s**, returns a 6.3 MB JPEG re-encode |
| P11 | **form XObject that draws itself** (640 B) | parse | **process killed by signal 10 (SIGBUS)** after 0.1 s: no error, no page error, the whole interpreter dies |
| P12 | two forms that draw each other (797 B) | parse | **signal 10** |
| P13 | forms nested N deep, no cycle | parse | N = 10, 50, 100: fine; **N = 200, 400, 1000, 2000: signal 10**. The worker thread's stack runs out between 100 and 200 nested forms (macOS worker threads; Linux's larger default stack moves the limit but not the cycle case) |
| P14 | P11 and depth 200 with **docling-parse 7.28** (the PyPI wheel, `DoclingThreadedPdfParser`) | parse | **signal 10 as well**: pre-existing, not introduced by the port |
| P15 | AES-256 file encrypted by `PdfEditor.encrypt(user_password="ﬁx")` (U+FB01) | open | password `"ﬁx"` as typed: **`Parser.load` → `PasswordError`, `page_count` → `PasswordError`, `PdfEditor` opens**; the prepared form `"fix"` opens everywhere (`password.py`). D7 confirmed: the same `Source` and password open in one door and fail in the other |

**Reading.** The one finding that matters most is P11–P13: a PDF of a few hundred bytes crashes the process that
parses it, at Docling's default settings, in docling-parse 7.28 and in docling-pdf alike. For Docling and
docling-serve that is a one-request denial of service of a whole worker (all documents in that process). It is
L42 class (c) ("crashes … security holes"), so it was fixable during the port; it was not found because nobody
tried hostile input. The memory probes (P1, P3, P6, P9, P10) show that a file of 0.5–1.2 MB costs 1.5–5.5 GB for
one page, and nothing in the library stops it below Blend2D's 2 GiB canvas ceiling.

### 3.4.1 Load loop (leaks)

`leakloop.py`: 1,000 iterations over six conformance fixtures (`content`, `images`, `editor`, `docinfo`, `pages`,
`destinations`): a `Parser(threads=2)` per iteration, load all, one eager renderable run with `keep_image_bytes`,
every cell table (column, `text()` and row views), shapes, images, widgets, links, every encoded image, a render,
`text()`, `document_info().outline()`, unload, close; then `PdfEditor` open, `page(1)`, rotate, `to_bytes()`, close.

| Iteration | 50 | 200 | 400 | 600 | 800 | 1,000 |
|---|---|---|---|---|---|---|
| RSS (MiB) | 66.4 | 90.4 | 104.8 | 118.6 | 132.5 | 148.2 |

RSS grows linearly after warm-up, **≈ 72 KiB per iteration** (200 → 1,000), with no sign of levelling off. This
is a leak or an unbounded cache. Bisection (`leakbisect.py <part> 600 <same six fixtures>`, run 06:43 after audit
1's runs ended; RSS at iteration 100 → 600, so 500 iterations):

| Part | RSS 100 → 600 (MiB) | Growth per iteration |
|---|---|---|
| `Source.from_bytes` only | 20.0 → 20.0 | 0 |
| `Parser`, load, unload, close | 23.1 → 23.3 | ≈ 0 |
| + a run, pages taken, nothing read | 25.9 → 27.9 | ≈ 4 KiB |
| + every cell table read | 25.9 → 28.2 | ≈ 5 KiB |
| + `keep_image_bytes`, every encoded image | 26.6 → 28.9 | ≈ 5 KiB |
| + `page.render(1.0)` on the caller thread | 44.8 → 46.8 | ≈ 4 KiB |
| **eager render** (`renderable`, `eager=RenderConfig(1.0)`, in the workers) | **44.6 → 64.5** | **≈ 41 KiB** |
| `document_info().outline()` | 23.5 → 23.7 | ≈ 0 |
| `PdfEditor` open/close only | 23.8 → 28.7 | ≈ 10 KiB |
| **`PdfEditor` open, `page(1)`, rotate, `to_bytes()`** | **32.0 → 65.5** | **≈ 69 KiB** |

So two paths grow without bound: the **eager render** (Docling's default path; a render of the same pages on the
caller thread does not grow, which points at something kept per worker thread or per run) and the **editor's page
decode / edit / write**. The ≈ 4–5 KiB of the plain run may be allocator noise. Whether these are leaks or caches
needs a leak checker (macOS `leaks`, or LeakSanitizer in the Linux container); it is new evidence for F1/CI's
leak-check job, and for docling-serve, where workers live long: at ≈ 41 KiB per six small documents, the eager
path alone adds ≈ 7 KiB per document.

### 3.5 What to add (F1)

Docling already has the number to reuse: `DEFAULT_MAX_IMAGE_PIXELS = 89_478_485` (Pillow's default,
`docling/datamodel/backend_options.py:27`), applied to image inputs and METS-GBS pages but **not** to the PDF
backend's page renders, which docling-parse (and now docling-pdf) does natively. In order of client value:

1. **Recursion guard for form XObjects, first** (P11–P13 crash the process): a depth cap (Type 3 uses 8; real
   files rarely nest forms more than a few levels) plus a "form being drawn" set by object id, as for tiling
   patterns. No output changes on ordinary files; the user decides only the depth.
2. **Canvas cap** in the render config and the eager config: refuse a canvas above a maximum pixel count (default
   ≈ 89.5 M pixels, ≈ 340 MiB RGBA; a 200-inch page at scale 1 is 207 M, so the cap is a policy choice for the
   user), with a typed error, before any allocation; clamp the `double` before the `int` cast.
3. **Image cap before decode**: declared width × height × components × bits ≤ a maximum (same default), else the
   placement is reported but its samples are not decoded (as unreadable images are today).
4. **Decompression cap**: set qpdf's `Pl_Flate::memory_limit` and `global::limits::dct_max_memory` once at library
   start (process-wide), and a per-stream cap for content streams, with a page error on overflow.
5. **Per-page work budget**, or a cancel flag checked in the interpreter loop so `cancel_document` stops a page in
   flight; until then, a documented rule: untrusted input runs in a subprocess with memory and time limits.
6. **One hostile fixture per guard** that fails without the guard (Docling's AGENTS.md rule), a **fuzz target** on
   the C ABI (load → every table → render under the caps) seeded with the conformance fixtures, and **CI jobs**:
   ASan+UBSan with `detect_leaks=1` over ctest, the C and C++ runners and a corpus sample; TSan over the threaded
   tests; the sanitizer recipe committed as a CMake preset.

Items 2–4 change behaviour on files that work today (a huge page that rendered would now be refused), so the
defaults are the user's decision; the API part is additive (new setters, a new error category).

## 4. Docling's AGENTS.md

`docling_release/AGENTS.md` (107 lines). docling-pdf has no AGENTS.md or CLAUDE.md. Rule by rule:

| Rule | Applies to a native PDF library? | docling-pdf today | Change |
|---|---|---|---|
| Communication in ASD-STE100 (short sentences, active voice, consistent terms) | Yes, for docs and agent messages | `docs/editing.md` mean 20.5 words per sentence (fine). `README.md` 28.0, 8 sentences over 40 words. `docs/api/spec.md` 54.5 (tables count), 116 sentences over 40 words, 257 step/ledger ids, 44 "legacy"; the public headers carry ledger ids (audit 3 §5) | Rewrite the spec as a reference (no project log); shorten README sentences |
| Project structure, skills, `make setup/test/check/validate` | Structure/skills: no (Docling-specific). One validate command and one read-only check: yes | No Makefile. `pre-commit` runs ruff format, `ruff check --fix`, mypy, `uv lock --check` and a locale grep; nothing for C/C++ (no clang-format) or Rust (fmt/clippy only in CI and reports); no read-only variant (ruff `--fix` mutates). The stub drift check and the C/C++/Rust tests run only in `checks.yml` (never run, Q16) | A `make validate` (the hooks) and `make check` (read-only: `ruff check`, `ruff format --check`, mypy, stub drift, `cargo fmt --check`, clippy, ctest of the no-Python build) |
| Public APIs typed and compatible with Python 3.10+ | Yes | Typed: yes (`py.typed`, generated `_native.pyi`, mypy in pre-commit, not strict). 3.10: no, floor 3.11 (R8) | Ask Docling (R8); lowering looks cheap (no 3.11-only feature in the source) |
| `uv add` / project-local dependencies | Yes | Met (`uv.lock`, `uv lock --check`) | — |
| Focused tests; regenerate reference data only for intended output changes | Yes | Met: no reference regenerated or edited (audit 2 §3.4) | — |
| Structured models, not loose dicts, for data that crosses boundaries | Yes, in native form (typed tables/structs; pydantic is out by U2) | The parser side is typed (tables, `Rect`, `DocumentInfo`). Loose: the v7 editor wrapper returns dicts (`metadata`, `outline`, `get_fields`, `annotations`, `get_object`), and the C ABI returns JSON text with no schema for `get_fields`, page `annotations`, `structure_tree`, `viewer_preferences` (audit 3 §1.3; only the two input dictionaries have a schema) | One editor (F2); tables or a published schema for each JSON read before it is frozen (F3) |
| `pathlib.Path` | Yes (Python layer) | `Source.from_file` takes `str | os.PathLike`; `os.path` in 1 package line, 14 test lines, 3 script lines | Minor |
| No `hasattr`/broad `getattr` probing | Yes (Python layer) | 25 sites in `docling_pdf/` (10 `hasattr`, 15 `getattr`) — the same count as docling-parse 7.28 had, almost all in the v7 editor wrapper and `compat/pypdf`: file-like duck typing (`hasattr(source, "read")`) and string dispatch (`getattr(self._native, f"add_{kind}")(…)`, `_pdf_document.py:926,1250`). Tests 66, scripts 13 | One editor removes most; keep the file-like checks with a comment (documented protocol); replace string dispatch with explicit calls |
| No trivial, self-validating or mock-heavy tests | Yes | Mostly met for the library: the corpus parity and reference tests compare against independent data. Weak spots (audit 3 §3.3): the same TSV rows in four runners (≈10k lines; a design choice, plan T3), tests of test infrastructure (the groundtruth converter, 342 lines, dead after publication), rule-for-rule ports whose oracle was deleted (`test_pdf_syntax.cpp`, `test_write_path.cpp`). 95 `monkeypatch` uses, almost all in the upstream benchmark-tooling tests (`test_unit_performance_*.py`, 2,865 lines, unchanged from 7.28) | After v1: full TSV in C, a sample per binding; drop converter tests after publication |
| **Input documents are not trusted**: limit declared numbers before allocating or looping | **Yes, the most important rule here** | **Not met**: no cap on canvas size (MediaBox × scale), declared image size, or decompressed size (§3.3–§3.4) | F1 |
| ZIP limits | No (no archives); attachments are reported as file specs, not read | — | — |
| `max_image_pixels` before decode | Yes (native image decode) | Not met: no pixel cap in the native decoders (§3.3) | F1 |
| Safe XML parsing | Barely: XMP is returned as raw bytes, never parsed | Met by not parsing | — |
| Linear work | Yes | Not met in known cases: B1 (quadratic outline memory), B33 (super-linear off-page words) — pre-existing | F1 |
| URLs/paths from a document go through a loader; no credentials to document hosts | No fetching at all; URIs are returned raw (one can end in `\x00`, audit 1 class 2) | Met (nothing is fetched); the library reads only its asset folder and fallback fonts from env vars, not the working directory | Document the raw-URI rule for clients |
| External programs opt-in | No external programs | Met | — |
| New options default to the safe value; no config from the working directory | Yes | No working-directory config (env var or beside the library, audit 2 row 7). But every resource default is "no limit", and the default log level prints internal messages to stderr (audit 4 P10) | Safe defaults with F1 |
| A small hostile test per guard that fails without the guard | Yes | Partly: guards with such tests exist for outline cycles (`test_outline_cycle_below_the_depth_limit_is_read`), Type 3 recursion (`test_recursive_charproc_stops_at_eight_…`), tiling depth, damaged pages/streams, cyclic outlines on qpdf 11 (L41). No tests where there are no guards (canvas, image size, decompression) | One hostile fixture per F1 guard |
| `make validate` before finishing | Yes | Met in practice: every step reports "pre-commit green" | — |

**Should docling-pdf have its own AGENTS.md?** Yes, short (≈60 lines), because agents will keep working on it and
the rules that kept the port clean live only in a 276 KB ledger. Proposed content:

1. What it is: native core → C ABI (the only boundary; no binding has a private path to the core) → header-only
   C++ SDK → nanobind Python; Rust binds the C ABI. Pages are 1-based everywhere except `compat.pypdf`.
2. One way per operation; validate once, at the C ABI; no copies at the boundary (columns borrow stored rows).
3. Untrusted input (native version of Docling's section): limit every declared number before allocating or
   looping (page box × scale, image width × height × components, decompressed bytes, nesting depth, object and
   operator counts); work linear in input size; each guard has a small hostile fixture that fails without it; an
   over-limit input is a typed error, never a crash or an abort.
4. Tests: corpus parity is the oracle; never regenerate or edit references to make a test pass; every fix comes
   with a test that fails without it.
5. Commands: the CMake no-Python build + `ctest`, the four conformance runners, `cargo test` (MSRV and current),
   `pytest`, `pre-commit`, and the sanitizer build (commit its flags and suppressions, which today live only in
   step reports).
6. Communication in ASD-STE100; DCO sign-off as the committer; stage named files only.

The port-phase rule L42 ("port, not bug hunt") does not belong in it: it ends with v1.

## 5. Questions the user did not ask

Only questions whose answer changes what a client gets, or whether the asset survives. Each has the evidence and
what I would do.

**Q1. Has docling-pdf ever run on x86-64?** No. Every build, test, sanitizer run and benchmark ran on arm64: this
Mac (M3 Max), arm64 Linux containers (Rancher Desktop has no `/dev/kvm`, L26), and a Windows ARM64 VM. Native
x86-64 runs only in CI (L26), and CI has never run: `main` is 625 commits ahead of `origin/main`, nothing pushed
(Q16 still deferred). Docling's servers and most of its users run x86-64. x86-64 differences are real here:
L54 found that x86-64 GCC evaluates call arguments in another order, which broke 7 of 49 C rows and leaked errors.
*Do:* before 5c, one CI run on all six wheel targets (the 5c plan already needs it).

**Q2. Where is the backup?** The 625 commits exist only in this one local repository on a laptop that may sleep
or fail. *Do:* push to a private remote now (a backup does not need CI to run or the work to be public).

**Q3. docling-parse did not stop at the fork. How do its fixes reach docling-pdf?** Upstream `main` has 11 commits
since `2c1d106` (2026-11-26 … 12-07; `gh api …/compare/2c1d106...main`): 251 files, +8,225/−1,006, of them 20
files in `src/parse` and 4 in `src/pybind` (now `src/engine`). Among them: "read /Rotate, /CropBox and /Resources
that a page inherits from the page tree" (#510), "drop off-page cells and images in one pass" (#507, likely the
B33 case), per-glyph visibility with a new export (#501), three right-to-left text fixes (#494, #503, #502), a
`/ToUnicode` crash fix (#505), and a **new reference dataset revision** (`tests/constants.py`:
`7f1cfbf1…` → `425b707b…`). docling-pdf's references are a converted copy of the old revision. So audit 1's "bit
for bit equal to 7.28" is equality with a version upstream has already moved past; a Docling that switched today
would lose those fixes. Paths were renamed (`src/pybind` → `src/engine`, env vars), and new upstream features
arrive as pybind11 API that docling-pdf must re-expose in C, C++, Python and Rust. *Do:* agree with the
docling-parse maintainers before 5c: freeze upstream (docling-pdf becomes the engine's home), or a regular port of
upstream engine commits with an owner; port the 11 commits and the new references before the release.

**Q4. May the wheel be redistributed as it is?** The wheel carries only the project's MIT `LICENSE` and the CMap
licence (`zipfile` listing of `docling_pdf-8.0.0-…whl`). It statically bundles qpdf (Apache-2.0: the licence and
NOTICE must ship), libjpeg-turbo (BSD/IJG: acknowledgement), FreeType (FreeType licence: credit in the
documentation), OpenJPEG (BSD-2), Little-CMS (MIT), Blend2D and asmjit (zlib), pdfium's JBIG2 code (BSD-3/Apache),
nlohmann/json (MIT), utfcpp (BSL-1.0), loguru, and since 4f utf8proc (MIT plus the Unicode data licence). The
`LICENSE` still reads "Copyright (c) [year] [fullname]". Both gaps are pre-existing (the 7.28 wheel is the same),
but a new product name and a first release are the moment to fix them. *Do:* a third-party notices file in the
wheel, the sdist and the C/Rust artifacts; fill in the copyright line.

**Q5. Is the library safe to run on documents from strangers?** No. A 640-byte PDF whose form XObject draws itself
kills the process (§3.4 P11; docling-parse 7.28 too), a 1.1 MB image costs 4.4 GB at Docling's default eager render
(P9), there are no limits on canvas, image or decompressed size, a page cannot be interrupted once started, and no
fuzzing was ever done. Docling and docling-serve take uploads. *Do:* F0 now, F1 before v1, and until then a
documented rule that untrusted input runs in a subprocess with a memory and time limit.

**Q6. Who maintains four bindings and the editor?** The port added ≈19.7k hand-written product lines and ≈19.6k
test lines (audit 3 §3.1). One API change touches the C header, the C implementation, the C++ SDK, the nanobind
binding, the generated stub, the Rust crate, the generated `bindings.rs` and four conformance runners, across
Python 3.11–3.15, Rust 1.75 and current, and six wheel targets. The editor is ≈40 % of that and has no known
consumer (audit 4 §3.3). `MAINTAINERS.md` is unchanged from docling-parse. *Do:* name owners for the C/C++ SDK and
for Rust before Rust is published to crates.io (5c), or keep Rust unpublished in v1.

**Q7. What do users of `docling-parse` get, and what is the version?** docling-pdf starts at 8.0.0 under a new PyPI
name (`docling-pdf`), a new import name, and a new repository; there is no alias (audit 3 §1.1). semantic-release
computes 1.0.0 unless the v7 tags are pushed to the new repository (Q15). Nothing says whether `docling-parse`
gets a final release that points to docling-pdf, or keeps getting releases (see Q3). *Do:* decide the
docling-parse end-of-life story with Q3, and push the tags (Q15).

**Q8. Is the ABI ready to freeze?** Not yet: no library version accessor (F6), the private export is in the
symbol table (F4), the editor's string enums and schema-less JSON reads (F3), the `dpdf_run_next` convention (F8),
and no tool that checks the freeze afterwards (no libabigail or abi-compliance-checker baseline; `DPDF_ABI_VERSION`
stays 0 until 5c). *Do:* the F-list, then a baseline dump in CI at the freeze.

**Q9. Who writes the Docling change, and when?** docling-pdf alone cannot meet U2 (audit 4 §4.2, plan §11): a
faithful `SegmentedPdfPage` rebuild in Docling costs ≈1.6 ms per median page and moves the bottleneck back into
Docling; a lazy adapter cuts ≈88 % of that; the real U2 needs docling-core protocols. Without an owner and a
Docling PR, docling-pdf has no client. *Do:* name the owner and the first target (lazy adapter or protocols).

Answered by the evidence, so no question needed: **wheel size** is +5 % (macOS arm64, cp315: 10.06 → 10.57 MiB
compressed; native code 7.9 MB → 9.7 MB + 0.57 MB `_native`), and the wheel now needs only Pillow instead of
Pillow + pydantic + docling-core (+ pywin32 on Windows); **Windows and RHEL since 5b**: Windows ARM64 was last
built and tested in 4f.3 (2026-12-03). The RHEL 10 system-library build was last replayed in 3c.3 (2026-11-29,
native conformance only; its unit tests and parse regression last ran in 2e.1), so the C ABI from 4a on, the
editor and the 4f system-utf8proc switch have never been built against RHEL's libraries ("That job was not run",
`review/step4f1-implementation-report.md` §4). 5c's plan re-runs both; it is in F11, and packagers should know
the system build is the least tested variant.

## 6. Limits of this audit

- Read-only; no build and no test-suite run. Probes used the in-tree module (`docling_pdf/_native…so`,
  `libdocling_pdf.dylib`, macOS arm64) and ran only after audit 1's timing runs had ended.
- Probes are capped (RSS cap with a watchdog, time cap), so "killed at the cap" shows that the library tried to use
  more memory than the cap, not how much it would have used in the end.
- The ledger has 182 decision rows; I read every host and mixed row's summary and the full text of about 40
  rows, not every row in full. Step reports were read only where a claim needed checking.
- Upstream's 11 commits since the fork were listed through the GitHub API (titles, files, a few patches), not
  reviewed or tested.
- Licence obligations in §5 Q4 are a summary of the dependencies' published licences, not legal advice.
