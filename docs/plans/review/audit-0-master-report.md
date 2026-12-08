# docling-pdf audit — master report and status board after step 5b

**Scope:** docling-parse v7.28.0 (`2c1d106`) → docling-pdf `80969cf` (steps 1a–5b). **Date:** 2026-12-08.
**Updated:** 2026-12-08 (L185) with the owner's answers (L184) and the re-investigation ([audit-6][A6]).
**Platform:** every run was on Apple Silicon (macOS arm64). No audit changed a tracked file.

**This is the one place to continue from.** §2 is settled; do not ask it again. §3 is the list of decisions that need
the owner (ledger Q54). §4 lists the facts still to measure. §5 is the work order. §6 holds the findings and links to
the evidence reports.

## 1. Verdict

- **The port met its goal.** The engine algorithms are unchanged, and output equals 7.28.0 exactly on every page
  checked. At 12 threads, Python is 1.6–2.3× faster than 7.28.0, matches C++, and uses 40–60 % less peak memory.
- **It is not ready for the ABI freeze.** The second Python editor has real bugs (it goes, S2). The editor is 41 % of
  the ABI and has no known user. Hostile PDFs crash the process or exhaust memory, as in 7.28.0. The clean CI and
  install paths fail. Nothing has run on x86-64.
- **The gain reaches Docling only if Docling stops rebuilding per-cell pydantic pages,** and only if its OCR crops
  render once per page and scale.

## 2. Settled — do not ask again

| # | Decision | Ledger | Effect on the work |
|---|---|---|---|
| D1 = S2 | (a) One Python editor: the v7-shaped `docling_pdf.PdfEditor` goes | L184 (2) | Step 3.1 is unblocked. `compat.pypdf` moves onto the native editor |
| D8 = S1 | (a) Python ≥ 3.11 is final; Docling drops 3.10 too | L184 (1) | Step 5.1 is Docling's floor change only |
| S3 | `release_native_memory_every_n_pages` stays a real, public option in all four languages | L184 (3); supersedes plan §6/§12.3, L60 A5, L163 (Q51) | Step 2.4 measures what it gains; it no longer decides whether it exists. Its shape is D14 |
| S4 | The non-threaded parser and every random-access page path in the parser stay gone; the editor keeps `page(n)` | L184 (4), L62 | Confirmed gone in all four bindings ([6b §9][6b-9]) |
| S5 | The word "key" leaves the user-facing API | L184 (5) | The new name is D16 |
| S6 | The binding layer gives convenient decoded images, the same way for embedded bitmaps and rendered pages | L184 (6) | Decoded images are a requirement; shape and v1 timing are D20 |
| S7 | The user-facing API has one coordinate convention | L184 (7) | Which one is D13 |

Also settled earlier; no audit reopens them:
- `write_path.h` with ACL and owner copying stays: your L112 (Q29).
- `orig` is gone and lost nothing: 7.28.0's `orig` was a copy of `text` on all 234,663 cells (L140, L173; [6b §4][6b-4]).
- `do_thread_safe` is gone; every path makes the thread-safe page copy (L170, L181; [6a §4][6a-4]).
- Raw XMP bytes and the `/Info` table, no `PdfMetaData` port (L87; [6b §8][6b-8]).
- No parser form dump (L161). Pillow is a required dependency (L162). Integer bookmark destinations (L114).
  `Image` is RGBA8 only (L80 A3).
- B46 and B58 stay in the backlog: L42, L178. (Set B would have fixed B46 before the release.)
- Host work with nothing for you to decide: run the line-cell cache only when asked (B73), the lazy-field table and the
  text folds in the spec (step 3.7).

## 3. Decisions needing your input (Q54)

D-numbers are stable. D17, D19 and D21 are parts of D3 (hostile-input limits). D4 is extended by audit-6.
Take **D2, D3, D7, D13 and D20 first**: they set the scope of phases 2–3.

**D2. What of the editor does ABI 1 promise?**
- (a) Freeze all ~81 editor functions. That commits forever to an API nobody has used.
- (b) Freeze the parser and the core edits (open, page, rotate, insert, remove, append, write, encrypt). The long tail
  (raw object reads, rare outline and form setters, attachments, scripts, TOC, image import) stays provisional until
  a named client exists.
- (c) A separate package. It adds a build and packaging matrix in four languages and fixes nothing. Possible later,
  on demand.
- **Recommendation: (b).** Blocks 3.2 and 4.8. [A4 §3.6][A4-36], [B3 editor][B3-editor]

**D3. Hostile-input limits before the freeze?** (one decision with D17, D19, D21)
- The proposal: a fixed recursion cap with no option; three decode limits with safe defaults (render pixels, decoded
  image pixels, decompressed bytes); an "over limit" error category; defaults above the corpus maximum, so output
  stays identical; one hostile test per guard that fails without the guard. Covers B1, B33, B34, B40. Also a frame
  and pixel budget for the Python editor's image import ([B3 follow-up][B3-followup]).
- Process-level limits stay documented as the deployment backstop: a page cannot be interrupted once started (B87).
- What a client sees: a genuinely huge page gets an explicit error instead of 5 GB.
- (a) Yes, before the freeze. (b) Only the crash fix (2.1) now; limits after v1.
- **Recommendation: (a).** Blocks 2.3, the "over limit" category in 3.3, and 4.8. [A5 §3.5][A5-35]
- **D17. `max_num_lines` / `max_num_bitmaps`.** No decoder has read them since they were added in upstream #208.
  (a) Delete them and their `run_scaling` flags; give real limits under D3. (b) Implement them as named: they would
  silently drop content and cover none of the measured cases. **Recommendation: (a).** Closes B32.
  **Conflict:** your L70 A2 asked for these options by name. L74 D1 (host) did not expose them, and you never
  answered. (a) serves your intent (limits), not the names. [6b §1][6b-1]
- **D19. Attachment byte limit.** A 510 KiB file returned 512 MiB from `get_attachment`, with 1.5 GiB more peak
  memory. Add `max_bytes` before the freeze; annotation-attached files after v1 (B75). **Recommendation: yes.**
  [6b §3][6b-3]
- **D21. Raw object JSON budget.** `get_object` on a 220 KB form produced 1.03 GB of JSON with a 10.3 GB peak (7.28.0
  the same). Add a node budget in v1; per-widget records in `get_fields` after v1 (B76). **Recommendation: yes.**
  [6b §7][6b-7]

**D4. Remove the unreached engine paths** (extended by [6a §3.3][6a-33]).
- Order: the D14 option exists → port `run_scaling` onto the C++ SDK (it stays: your L10 Q8) → delete the renderer
  engine, the engine's load-time page selection, the uncalled engine and editor methods, the `page_storage::get`
  serializer and B26.
- cxxopts: keep it, or replace it with plain argument parsing (~50 lines of CMake). Your call.
- No single-thread path comes back: `threads=1` is the same code with one worker ([6a §3][6a-3]).
- Plan §12.3, which you approved, scheduled this removal. The host's "do not touch the split" widened L60 A5.
- **Recommendation: yes.** Blocks 3.5.

**D5. Approve the fix list (step 3.3)?**
- Passwords: one preparation in `Source` for the parser, `page_count` and the editor. Text is normalised (SASLprep)
  with a raw fallback for files from other writers; bytes stay exact. Gate it with a round-trip test and fixtures
  from an external writer.
- Page-error categories instead of "unknown" (L52, host). A library version accessor in every language.
- `dpdf_run_next` returns OK together with an error object: change it or document it in the header.
- A `sys.maxsize` range end raises `TypeError`. C++ `Source::from_file` truncates a path at an embedded NUL.
- One source constructor per form. `CANCELLED` and Rust `Closed` are never produced. `dpdf_editor_open` takes three
  bare booleans.
- Consistent `source()` / `to_bytes()`, including the output password. Positional page numbers on Python editor calls.
- The other idiom findings ([A4 §2][A4-2]: enum case, `to_bytes` types, C++ `at()`, Rust `&self` edits, signed
  sizes) break callers after the freeze. No audit asks to change them. The additive ones are B80.
- **Recommendation: yes.** Blocks 3.3. [A5 §2.1 F5–F9][A5-21], [B3 fix][B3-fix]

**D6. The private render export (your L158)?**
- (a) Dev and test builds only. The render references and `scripts/inspect_rendering.py` then need that build.
- (b) Keep it shipped, documented as an unsupported diagnostic with an owner.
- **Recommendation: (a)** if the script can use the dev build. Blocks 3.5.

**D7. How do upstream changes reach docling-pdf?** Upstream has 11 commits since the fork, among them the
`/ToUnicode` crash fix #505, inherited `/Rotate`/`/CropBox` #510, and a new reference dataset.
- (a) Port them and the new references before 5c. Then engine work lands only in docling-pdf, agreed with the
  docling-parse maintainers.
- (b) Port periodically, with an owner: maintenance in two repos.
- (c) Ignore upstream. Docling then loses upstream fixes when it switches.
- **Recommendation: (a).** Blocks 2.2 and 5.4. [A5 §5][A5-5]

**D9. The Docling route.**
- (a) An eager, field-exact adapter: simplest, +33 % parse and +38 % render over 7.28.0, but it caps one consumer at
  about 580 pages/s and adds 350–450 MiB.
- (b) A lazy adapter: line cells first, word and char cells on demand, about 88 % fewer objects, no docling-core change.
- (c) Native views for read-only consumers; mutable OCR and export structures built where they are mutated. This
  touches docling-core and Docling's `isinstance` sites.
- **Recommendation: (b) as the first PR, then (c).** Gate both on milestone 5.3. Blocks 5.2.
  [A4 §4.4][A4-44], [B0 Docling][B0-docling]

**D10. CI, x86-64 and the backup (Q16).**
- Push to GitHub so CI runs. It is the only native x86-64 route, and it also backs up the 625 unpushed commits.
- **Remote and visibility: settled by L186** (user): the owner's public fork `cau-git/docling-parse`, `main`, after
  the unpushed history is scrubbed of local paths, machine names, private repo names, third-party personal data and
  credentials. 0.1 no longer waits on this.
- Still open: everything else in D10 (CI there as the x86-64 route, its jobs). Whether CI runs on the fork after the
  push is reported, not decided. Blocks 4.1's CI jobs and 4.5.

**D11. Windows ARM64 blend modes (B2).** Fix them before shipping win_arm64, or declare them unsupported there for v1.
**Recommendation: declare and record it,** unless a client needs them. Blocks 4.5.

**D12. Crop route.** Today every `RenderConfig(crop=…)` renders the whole page again (host b8/b17, L80). With Docling's
real calls (1.49 OCR crops per page at scale 3) that is 2.2× slower than 7.28.0; render once and slice is 1.08×.
- (a) Docling's adapter renders once per page and scale, then slices. No library change.
- (b) Also a native "cut a held image" call, so every language shares the pixel mapping and rounding.
- (c) A cache inside `Page`: hidden memory, a mutable shared page. Not recommended.
- (d) A true region render: new capability, not pixel-equal at the edges. After v1, if ever.
- **Recommendation: (a) now; add (b) if you want the mapping in the library.** Either way the docs say that a crop
  renders the whole page. Blocks 5.2 ((a)) or 3.4 ((b)). [6a §1][6a-1]

**D13. Which coordinate convention (S7)?** Everything is bottom-left with y up, but there are three frames: parser
content (page frame, after `/Rotate`), `geometry` boxes (rotated, not shifted) and the editor (raw PDF user space).
- (a) Bottom-left. Name one "page frame" and move `geometry` and the editor onto it. Moving the editor breaks the
  PDF-native meaning that editing libraries and pypdf compat use.
- (b) Keep the three bottom-left frames, documented under one name, with the `Rect` docs fixed.
- (c) Top-left everywhere, as Docling uses.
- **Conflict:** 6a recommends (b). Your S7 asks for one convention, which points to (a). **Your call.**
  Blocks 3.4 and the spec. [6a §2.4][6a-24]

**D14. Shape of the memory-release option (S3).**
- (a) A parser option next to `threads`, default 0, validated ≥ 0. C needs a new create call with an options struct,
  or a setter allowed before the first run.
- (b) Per request.
- **Recommendation: (a).** It is engine-wide and counts pages across runs. Blocks 3.4 and D4. [6a §5][6a-5]

**D15. `rotation` is the applied `/Rotate`** (host b11, L71). The old `angle` was the leftover after rotation, 0 for
every applied `/Rotate`, so nothing useful is lost. (a) Confirm; (b) restore the old `angle`.
**Recommendation: (a).** Blocks only the migration note (4.7). [6a §6][6a-6]

**D16. The name that replaces `key` (S5).** `step`, `name` or `stage`. The `INFO` table's `key` stays: it is the PDF
`/Info` key. **Recommendation: `step`, before 5c.** Blocks 3.4. [6a §7][6a-7]

**D18. The annotation model.** The parser's links are only `/Link` entries with an action: 71 % of links are missing,
and 72 % of the rows have an empty URI (7.28.0 the same). Parser rows and editor JSON use different frames and cannot
be matched.
- (a) One page table of every `/Annots` entry, keyed by its position, the same in parser and editor; `WIDGETS` and
  `HYPERLINKS` become subsets of it. After v1. Also delete the dead `annotations()` chain now.
- (b) Keep only links and widgets.
- **Recommendation: (a).** **Conflict:** your L182 chose to leave the dead chain (B59). Deleting it now needs your yes.
  Blocks 3.5 (the deletion). The table gets a B-number when you choose it. [6b §2][6b-2]

**D20. Decoded images (S6).**
- (a) `decoded_image(i)` returns the same RGBA `Image` type as `render()`, using the renderer's decoders and a pixel
  cap, plus `Image.to_pil()` in Python. About 1–2 weeks across four bindings.
- (b) `to_pil()` only. This leaves embedded bitmaps as encoded bytes, which S6 rejects.
- Colours of CMYK and ICC images follow the renderer and differ from 7.28.0's Pillow path: a documented difference
  under L139.
- **Recommendation: (a), in v1.** Docling needs decoded pixels when `generate_picture_images` is on. Closes B35.
  Blocks 3.4 and 5.2. [6b §6][6b-6]

**Two smaller host decisions to confirm** (no D-number; [A5 §1.3][A5-13]): L38 (qpdf 11's extra hyperlink on the RHEL
system build is a test-only known difference) and L66 (1) (Rust parser and run share one call lock that is not fair).
**Recommendation: confirm both.**

Other open ledger questions: Q15 (the v7 tags, at 5c), Q44 and Q45 (at dataset publication).

## 4. Facts still to measure or re-check

| # | Open point | Why it matters | What settles it | Step |
|---|---|---|---|---|
| 1 | **Leaks:** ~41 KiB per load in the eager-render path, ~69 KiB per editor cycle. Set A measured growth; set B could not attach a leak checker on macOS | Long-running services | A leak checker on Linux (arm64 container) over open/run/cancel/close cycles; tell leaks from caches that never shrink ([A5 §3.4.1][A5-341]) | 4.6 |
| 2 | **B57 on Linux:** what memory release gains with glibc on long documents. macOS showed no difference | Sets the default and the docs of the option (S3) | `run_scaling` or the SDK client in the arm64 container | 2.4 |
| 3 | **Editor share of the binary** (the ABI share is 41 %) | Input to D2 | One editor-less build ([A4 §6][A4-6]) | before D2 |
| 4 | **x86-64** (any OS), Windows and RHEL since 5b, the manylinux wheels | Docling's servers are x86-64; x86-64 GCC already broke 7 C rows once (L54) | CI (D10); one VM session and one RHEL replay | 4.5 |
| 5 | **Rotated-page link boxes** against the editor's `/Rect` (read only, not probed) | Input to D13 and D18 | A probe like `bench/audit-6a/origin_probe.py` with links on `/Rotate 90` | before D13 |
| 6 | **Full-page render at scale 2 is ~15 % slower** than 7.28.0 (17.9 against 15.6 ms per request) | Docling renders table pages at scale 2 | Profile one page, old against new ([6a §1.4][6a-14]); B70 | 4.6 or after v1 |
| 7 | **A form value's text cell on a 90° page has `y0 > y1`;** 7.28.0's box had them in order | A wrong box for Docling's form model | Count such cells on the corpus; find the column derivation ([6a §2.4][6a-24]); B74 | 3.6 |
| 8 | **CMYK and ICC colours** of decoded images (not checked) | D20 output | A probe against a reference viewer | with D20 |
| 9 | **Decoded-image plumbing cost** (an estimate, not prototyped) | D20 size | A prototype on one binding | with D20 |
| 10 | **Docling end to end:** model-stage cost and the full pipeline (OCR, layout, tables) | The only proof that Docling users gain | Milestone 5.3 | 5.3 |
| 11 | **Parity outside both sets:** editor reads and other platforms (A1 compared image bytes; set B did not) | "Equal to 7.28.0" is proven only for the parser on macOS | Extend the A1 parity run ([B1][B1-refs]) | 4.5 |
| 12 | **Output effect of the 11 upstream commits** | Each output change goes to you (L139) | Step 2.2 lists them | 2.2 |

## 5. Work order

Rules that apply throughout:
- **L42:** critical fixes (crash, memory exhaustion, security) need no output decision.
- **L139/L143:** every output change goes to you, and the A1 parity run is the gate for "unchanged".
- **U1:** every API change lands in all four languages.

Sizes: **S** ≤ 1 day, **M** a few days, **L** a week or more. Steps that wait for nothing can start now.

### Phase 0 — safety net
| Step | What | Why | Waits for | Size |
|---|---|---|---|---|
| 0.1 | Back up the 625 unpushed commits: push `main` to the public fork `origin` after the history scrub (L186) | One disk loss loses the whole port | Settled by L186 (D10's remote part) | S |

### Phase 1 — your answers (Q54)
D2, D3 (with D17, D19, D21), D7, D13 and D20 first. The rest can follow. See §3.

### Phase 2 — engine (sets the output baseline)
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 2.1 | Recursion guard for form XObjects (self, cycle, depth), with the 640-byte hostile test; rerun A1 parity | One upload kills a Docling or docling-serve worker | Nothing (L42 critical) | [A5 §2.1 F0][A5-21] | S |
| 2.2 | Port the 11 upstream commits and the new reference revision; list their output changes for you | "Equal to 7.28.0" is already behind upstream fixes (#505 crash; #510 is related to B31) | D7 | [A5 §5][A5-5] | M |
| 2.3 | Hostile-input limits per D3: canvas pixels, decoded image pixels, decompressed bytes, attachment bytes (D19), object JSON nodes (D21); B1, B33, B34, B40; an "over limit" category; one failing-without-guard test per guard; delete `max_num_*` (D17). Defaults above the corpus maximum | A ≤ 1.2 MB file costs 1.5–5.5 GB per page | D3, D17, D19, D21 | [A5 §3.5][A5-35], [6b §3][6b-3], [6b §7][6b-7] | M |
| 2.4 | B57: measure memory release on Linux (arm64 container) on long documents | The option stays (S3). This sets its default and documents what it gains | Nothing | [A5 §2.1 F10][A5-21], [6a §5][6a-5] | S |

### Phase 3 — API surface before the ABI freeze
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 3.1 | One Python editor: native-shaped `docling_pdf.PdfEditor` with path, stream and Pillow conveniences; `compat.pypdf` moves onto it and is the only old-shape facade; one error family. Removes the 1→0→1 page translation and the dead bookmark branch, and fixes the `Source` and copy bugs. Document "serialize page-list edits with view use" | The shape every Python user codes against; three live bugs | Nothing (D1 settled) | [A3 §2.1][A3-21], [B3 fix][B3-fix], [6b §9][6b-9] | L (−~2.6k lines) |
| 3.2 | Editor freeze scope. If frozen: int enums for the 8 string enums; a layout or size contract for the editor input structs; a schema for the JSON reads | A frozen shape cannot change | D2 | [A5 §2.1 F3][A5-21], [B3 v1][B3-v1] | M |
| 3.3 | The fix list (D5) and the page-error categories, including "over limit" (D3) | Each item becomes permanent at the freeze | D5, D3 | [A5 §2.1 F5–F9][A5-21], [B3 fix][B3-fix] | M |
| 3.4 | Your API directions: the "key" rename (S5, D16); the public memory-release option (S3, D14); decoded images and `Image.to_pil()` (S6, D20); one coordinate convention (S7, D13); the native crop cut if D12 (b) | Free before the freeze, breaking after | D16, D14, D20, D13, D12 | [6a §7][6a-7], [6a §5][6a-5], [6b §6][6b-6], [6a §2.4][6a-24] | L |
| 3.5 | Dead code, in D4's order: port `run_scaling` onto the SDK (after 3.4's option), then the renderer engine, load-time page selection, uncalled engine and editor methods, the `page_storage::get` serializer, B26; the `annotations()` chain (D18); the private render export into a dev build (D6) | Less to freeze and maintain (~2k lines) | D4, D6, D18, 3.4 | [A2 §2][A2-2], [B1 cleanup][B1-cleanup], [6a §3.3][6a-33] | M |
| 3.6 | Test gaps: `shape_lines` clipping and curve exclusion, the Windows render-worker exit guard (#357), `rendering_mode` and text direction in the comparator; the `y0 > y1` check (§4 row 7) | These protect behaviour Docling reads | Nothing | [A2 §3.3][A2-33] | S |
| 3.7 | Spec fixes (host): one section on coordinate frames and the `Rect` docs; the stale spec line 560 (`do_thread_safe`); the text-fold table; the lazy-field table; "a crop renders the whole page" | Clients must know what each call costs and returns | Nothing (frames text after D13) | [6a §8][6a-8], [6b §4][6b-4], [6b §5][6b-5] | S |

### Phase 4 — 5c release
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 4.1 | Publish and pin the dataset; connect both CI regression jobs to it; then delete the groundtruth converter, the dataset builder and the pydantic test dependency | A fresh checkout cannot run the regression | You (L175, Q41/Q44/Q45, B53); D10 for the jobs | [B1 blockers][B1-blockers], [A3 §3.4][A3-34] | M |
| 4.2 | The native CI job builds the default targets | `pdf_syntax` and `write_path` are run but not built | Nothing | [B1 blockers][B1-blockers] | S |
| 4.3 | Third-party licence notices in the wheel and sdist; fix the `LICENSE` placeholder | Binary redistribution terms (qpdf Apache-2.0 and others) | Nothing | [A5 §5][A5-5] | S |
| 4.4 | Installed layout with `pdf_resources`; clean sdist (no in-tree binaries); C, C++, Python and Rust from a clean staging prefix | An installed C client fails today | Nothing | [B0 release][B0-release] | M |
| 4.5 | x86-64 through CI; one Windows VM session and one RHEL replay after the 5b build changes; Windows ARM64 blend modes fixed or declared; parity on other platforms | Docling's servers are x86-64; nothing has run there | D10, D11 | [A5 §2.1 F11][A5-21], [B1 core][B1-core] | M |
| 4.6 | Release safety: a sanitizer matrix with leak detection over open/run/cancel/close cycles; settle the 41/69 KiB growth; a coverage-guided fuzz smoke run through the parse, render and editor entry points | Long-running services; untrusted uploads | Nothing | [A5 §3.5][A5-35], [B2 hardening][B2-hardening] | M |
| 4.7 | A short docling-pdf `AGENTS.md`; the v7→v8 migration notes (crop route b17, `rotation` b11, the "key" rename, `DOCLING_PARSE_*_FONT` → `DOCLING_PDF_*`); the README's stale CLI flag and module names | The rules this audit applied; what a migrating user must change | D15, D16 | [A5 §4][A5-4], [A5 §2.2][A5-22], [A3 §5][A3-5] | S |
| 4.8 | Freeze ABI 1, with an ABI baseline dump in CI | — | Phases 2–4 | [A5 §5][A5-5] | S |

### Phase 5 — Docling integration (Docling's code)
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 5.1 | Docling raises its Python floor to 3.11 | docling-pdf requires ≥ 3.11 (S1) | Nothing | [A4 §4.3][A4-43] | S |
| 5.2 | The backend on the chosen route; one render per page and scale for crops; decoded pictures; cancellation and lifetimes under the deployment queue limits; one `Parser` for several documents is 8–12 % faster | Keep the gain; avoid the crop and range traps | D9, D12, D20, 3.3 | [A4 §4.4][A4-44], [6a §1][6a-1], [A1 §5][A1-5] | M–L |
| 5.3 | Adoption milestone: the real Docling pipeline on a text PDF, a scan or embedded-image PDF and a form PDF; output, wall time, and peak and retained memory, against the docling-parse backend | The only proof that Docling users gain | 5.2 | [B0 release][B0-release] | M |
| 5.4 | docling-parse end of life, the 8.0.0 version story and the v7 tags (Q15), and owners for the four bindings and the Docling change | Someone must own the result | D7 | [A5 §5][A5-5] | S |

### Phase 6 — after v1
The ledger's Post-v1 backlog holds every deferred item. Those found by the audits are B60–B87 (fuzzing, memory
retention, per-call copies, the scale-2 render gap, the `do_thread_safe` copy lock, the annotation and form follow-ups,
the additive Python idioms and others), next to the earlier B1–B59.

## 6. Findings and evidence

### 6.1 Reports

Set A ran in the host conversation as five agents. Set B ("through-5b") ran in a separate session. Audit-6 answered
the owner's follow-up questions.

| Report | What it ran | What it only read |
|---|---|---|
| **A1** [Runtime evidence][A1] | The 7.28.0 wheel and HEAD, built for the same CPython 3.15, in one process. Parity on 4,686 regression pages and 1,779 bo767 pages. Throughput: old Python, new Python and a new C++ SDK client at 1–12 threads on 3,683 bo767 pages. The Docling-model adapter and a crop pattern | Docling's backend, to derive the workload |
| **A2** [Core and test integrity][A2] | A field-by-field check of 65 converted reference pages. One `/Rotate` probe | The engine diff and its attribution; test and reference history |
| **A3** [Legacy, one way, code delta][A3] | Nothing (greps and line counts) | The whole tree |
| **A4** [Bindings, PdfEditor, Docling fit][A4] | Light Python probes; adapter object counts | The four bindings, the spec and Docling's consumers |
| **A5** [Decisions, hardening, AGENTS.md][A5] | Capped hostile-input probes, a password probe, a 1,000-iteration load loop | The ledger decisions and backlog; Docling's `AGENTS.md` |
| **B0** [Through-5b summary][B0] | — | The summary of B1–B3 |
| **B1** [Output][B1] | Collection of the tests from a clean archive. SHA-256 match of 8,111 reference pairs. Parity on 1,021 pages (CPython 3.12, scale 2) | The engine diff and the assertion changes |
| **B2** [Performance][B2] | 2,387 pages from 25 bo767 PDFs: old Python, new Python and C++ at 1 and 12 threads. A crop probe. A Docling text-projection probe | Earlier step measurements |
| **B3** [Bindings and editor][B3] | C11, C++20, Rust and Python 3.15 clients; editor probes | The spec and the editor layers |
| **6-0** [Answers to the owner][A6] | — | Summary of 6a and 6b |
| **6a** [Render, geometry, options][6a] | Docling's real image calls on 332 bo767 pages, replayed old and new; a coordinate probe; a thread-safe-copy cost probe | Crop route, frames, renderer engine, options, rotation, timings |
| **6b** [Content model][6b] | Probes on 486 files: annotations, attachments, sanitization, laziness, images, forms | Both commits, for each field's history |

### 6.2 Findings of both sets (high confidence)

| Finding | Set A | Set B |
|---|---|---|
| The parsing and painting algorithms carried over; the kept engine changes serve the port (finalization, worker containment, locale, qpdf-11 outline, font init) | [A2 §1][A2-1] | [B1 core][B1-core] |
| Output through public clients equals 7.28.0 exactly | [A1 §2.2][A1-22]: 6,465 pages; scale 1, scale 2 and crop | [B1][B1-refs]: 1,021 pages; scale 2 |
| The reference conversion is lossless and nothing was regenerated | [A2 §3.4][A2-34]: 65 pages | [B1][B1-refs]: 8,111 pairs, 1,021 pages |
| The inherited comparators (whitespace, URI normalisation, 1 % geometry, PNG tolerance) are looser than exact, so a green suite alone does not prove letter- or pixel-identity | [A1 §2.1][A1-21] | [B1][B1-refs] |
| L114 (integer bookmark destinations) is the one approved output change both would have deferred; the corpus has 0 cases | [A2 §4.1][A2-41] | [B0 engine][B0-engine] |
| The one shipped private render export (L158) should leave the installed API (D6) | [A3 §1.2][A3-12] | [B1 cleanup][B1-cleanup] |
| Dead code remains: the `annotations()` chain (B59), the fake `max_num_*` caps (B32), the unreached renderer engine, B26 | [A2 §2][A2-2] | [B1 cleanup][B1-cleanup] |
| New Python runs as fast as C++; 7.28.0's Python consumer was the bottleneck | [A1 §3.6][A1-36] | [B2 fresh][B2-fresh] |
| A per-crop render is slower than 7.28.0; render once per scale and slice (numbers: D12) | [A1 §3.7][A1-37] | [B2 crops][B2-crops] |
| A backend-only swap still builds mutable `SegmentedPdfPage`, so the cost moves into Docling | [A1 §4][A1-4], [A4 §4.2][A4-42] | [B0 Docling][B0-docling] |
| There are two Python editors (~2.8k lines in the v7 shape, with their own error family) | [A3 §2.1][A3-21], [A4 §3][A4-36] | [B3 v1][B3-v1] |
| A text password opens a file in `PdfEditor` and fails in `Parser` (same `ﬁ` probe) | [A5 §3.4][A5-34] | [B3 v1][B3-v1] |
| The editor is about 41 % of the C ABI (74 + 7 page-view functions of 198) | [A4 §3.2][A4-32] | [B3 editor][B3-editor] |
| There was no fuzzing, no leak check and no sanitizer job, and CI has never run | [A5 §3.1][A5-31] | [B2 hardening][B2-hardening] |
| There are no limits in bytes or pixels on hostile input; the queue is bounded only by count | [A5 §3.3][A5-33] | [B0 AGENTS][B0-agents] |
| Docling's `AGENTS.md` is not met on untrusted input (D3), one check command, 25 attribute probes (most go with 3.1) and plain-language docs (B86); docling-pdf needs its own short `AGENTS.md` (4.7) | [A5 §4][A5-4] | [B0 AGENTS][B0-agents] |

### 6.3 Findings of one set

**Only set A:**
- **Crash:** a 640-byte PDF whose form draws itself overflows the stack and kills the process. So do form cycles and
  deep nesting. 7.28.0 crashes the same way. [A5 §3.4][A5-34]
- **Memory exhaustion:** files of 0.5–1.2 MB cost 1.5–5.5 GB for one page (flate stream, huge page box, huge
  image). [A5 §3.4][A5-34]
- **API gaps:** page errors are always "unknown"; no language exposes the library version; `dpdf_run_next` returns
  OK together with an error object; a `sys.maxsize` range end raises `TypeError`. [A4 §2][A4-2]
- **Field-exact adapter cost:** 1.2 ms per page, giving 514 parse and 327 render pages/s at 12 threads. [A1 §4][A1-4]
- **Upstream has moved on** (D7), **licences** are missing from the wheel (4.3), **no backup** (0.1). [A5 §5][A5-5]
- **Host decisions that were the user's:** L116 b13/b14 with L65 D1 (the second editor; settled by S2), L74 D1 (D17),
  L52 (D5), L60/L80 host parts (D4), b11 (D15), L38 and L66 (1) (§3, end). [A5 §1.3][A5-13]
- **Coverage gaps:** `shape_lines` clipping and curve exclusion, and the #357 guard (3.6). [A2 §3.3][A2-33]
- **Memory release every 128 pages (B57)** made no measurable difference on macOS. [A1 §3][A1-3]

**Only set B:**
- **The regression jobs stop at collection on a fresh checkout,** because the converted manifest is absent. The
  native CI job runs all CTest entries but does not build `pdf_syntax` and `write_path` (`checks.yml:99` lists 10
  targets; `CMakeLists.txt:372,391` registers both tests). [B1 blockers][B1-blockers]
- **A standalone install cannot find its resources:** a C client returns `IO` when `lib/pdf_resources` is missing.
  [B0 release][B0-release]
- **Python editor bugs:** it rejects `dp.Source` at open and append (`_source_of`, `docling_pdf/_pdf_document.py:519`);
  `copy.copy(editor).close()` closes the original; a compat page handle can read the wrong page during a concurrent
  structural edit. C++ `Source::from_file` truncates a path at an embedded NUL. [B3 fix][B3-fix]
- **The editor's typed input structs make the "descriptors only" ABI rule stale;** they need a layout or size
  contract (3.2). [B3 v1][B3-v1]
- **Docling probe:** Docling's model-free pipeline spent 54 of 87 ms materializing pages. A native projection built
  the same 769 text items in 50 ms. [B0 Docling][B0-docling]
- **One retained column pins the whole page storage,** render instructions included (B61). [B2 optimise][B2-optim]
- **Process:** the first stable surface should have been asked separately, and a step's definition of done should
  require one direct client and one downstream pipeline (5.3). [B0 decisions][B0-decisions]

### 6.4 Numbers

- **Performance, 12 threads, bo767:** parse 387 → 800 pages/s, render 242 → 389 pages/s; new Python within 1 % of
  C++ [A1 §3.5][A1-35]. Set B: 2.26× and 1.68× [B2 fresh][B2-fresh]. At 1 thread all clients are equal, so the gain
  is the removed per-page object building, not threading [A1 §3.6][A1-36]. No earlier step made this comparison
  [A1 §6][A1-6], [B2 measured][B2-measured].
- **Docling fit:** the field-exact adapter keeps +33 % parse and +38 % render, but adds 350–450 MiB and caps one
  consumer at ~580 pages/s [A1 §4][A1-4]. A lazy adapter creates ~88 % fewer objects [A4 §4.4][A4-44].
- **Code delta** (gross, excluding plans): tests 19.6k, product code 19.7k, generated 4.4k, docs 2.0k, scripts and
  build 1.9k. About 5.8k lines are deletion candidates [A3 §3][A3-31], [B0 delta][B0-delta].
- **Core:** 27 engine change groups: 19 serve the port, 7 are planned deletions, 2 are approved behaviour changes
  (L114, L69 `/UserUnit`). No drift; no fix went against L42 [A2 §1][A2-1], [A5 §1.4][A5-14]. Three full per-page
  copies are gone [A2 §1.2][A2-12].
- **Bindings:** names, defaults, 1-based pages and error categories agree across C, C++, Python and Rust
  [A4 §1.1][A4-11]. The editor came from PR #467, one day before the fork, shares only 4 helpers with the parser, and
  has no user outside this repo [A4 §3.3][A4-33].
- **Output differences, all explained:** XMP whitespace (L87), raw link URIs (L141), no decoded pictures (B35, now S6),
  docling-core's 20 MB image cap on the old side, `angle` → `rotation` (D15) [A1 §2.2][A1-22].

### 6.5 Conflicts between the sets, and how they were resolved

| # | Topic | Resolution |
|---|---|---|
| 1 | Where the editor lives (A: split it out; B: one native implementation here) | One native implementation here; no freeze of the long tail without a named client → D2 |
| 2 | `write_path.h` (A: over-engineering; B: keep) | Kept: your own L112 |
| 3 | Python floor (A: keep 3.11; B: Docling needs 3.10) | Settled: S1 |
| 4 | Crop route (A: 1.4× slower; B: 3.5× faster) | Each was right only for its input; with Docling's real calls: 2.2× per crop, 1.08× slicing ([6a §1.5][6a-15]) → D12 |
| 5 | Renderer engine and `run_scaling` (A: delete; B: keep the trim probe while B57 is open) | Option first (D14), then port `run_scaling`, then delete → D4 |
| 6 | Outline blow-up B1 (A: fix soon; B: hardening) | Inside the hostile-input limits (2.3, D3) |
| 7 | Docling route (A: lazy adapter; B: native views) | Not a conflict of facts → D9 |
| 8 | Counts (800 → 783 test functions against −96 collected tests) | Different units, consistent |
| 9 | Editor share of the ABI (74 against 82 of 198) | About 41 %; immaterial |
| 10 | `rendering_mode` and text direction | Equal to 7.28.0 (A1); the comparator does not check them (3.6) |
| 11 | Leaks (A: linear growth; B: no leak checker on macOS) | Open: §4 row 1 |

### 6.6 Corrections applied from audit-6

[6a §8][6a-8] and [6b §10][6b-10] correct earlier reports. This report now says:
- Only Docling's OCR crops reach the parser's crop route; tables take a full page at scale 2, and picture crops come
  from Docling's own cache. Per-crop rendering is 2.2× slower than 7.28.0, not 2–4× (D12).
- `run_scaling` existed in 7.28.0 too; it is ported, not deleted (D4).
- `max_num_*` were never read since upstream #208, not "since #278" (D17).
- `do_sanitization` is a line-cell cache switch, not a debug switch (B73).
- The editor already returns attachment bytes in all four languages, without a limit (D19).
- 7.28.0's decoded bitmaps were PNG data URIs, and its raw form stays reachable through the editor's object JSON (D20,
  D21).
- The dead `annotations()` chain is larger than B59 states (D18).

Each corrected report carries a dated note at the top.

[A1]: audit-1-runtime-evidence.md
[A1-21]: audit-1-runtime-evidence.md#21-method
[A1-22]: audit-1-runtime-evidence.md#22-results
[A1-23]: audit-1-runtime-evidence.md#23-capabilities-what-the-old-api-exposed-that-the-new-one-does-not-and-the-reverse
[A1-3]: audit-1-runtime-evidence.md#3-performance
[A1-35]: audit-1-runtime-evidence.md#35-quiet-re-run-of-the-headline-configurations-12-threads-06440658
[A1-36]: audit-1-runtime-evidence.md#36-where-the-python-time-goes-and-does-native-work-run-without-the-gil
[A1-37]: audit-1-runtime-evidence.md#37-doclings-crop-pattern-at-a-scale-other-than-the-eager-one-crop_benchpy
[A1-4]: audit-1-runtime-evidence.md#4-does-the-bottleneck-move-into-docling-the-transitional-adapter-plan-11
[A1-5]: audit-1-runtime-evidence.md#5-optimisation-opportunities-seen-in-the-measurements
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
[A3-5]: audit-3-legacy-one-way-code-delta.md#5-user-confusion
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
[A5-22]: audit-5-decisions-hardening-agents-md.md#22-after-v1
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
[A6]: audit-6-0-user-questions.md
[6a]: audit-6a-render-geometry-options.md
[6a-1]: audit-6a-render-geometry-options.md#1-crop-rendering
[6a-14]: audit-6a-render-geometry-options.md#14-measurement-m
[6a-15]: audit-6a-render-geometry-options.md#15-why-per-crop-rendering-is-slow-now-and-why-the-two-earlier-audits-disagreed
[6a-24]: audit-6a-render-geometry-options.md#24-is-it-consistent-recommendation
[6a-3]: audit-6a-render-geometry-options.md#3-the-threaded-renderer-deletion-target
[6a-33]: audit-6a-render-geometry-options.md#33-run_scaling-and-cxxopts
[6a-4]: audit-6a-render-geometry-options.md#4-do_thread_safe
[6a-5]: audit-6a-render-geometry-options.md#5-release_native_memory_every_n_pages
[6a-6]: audit-6a-render-geometry-options.md#6-dimensionangle--geometryrotation
[6a-7]: audit-6a-render-geometry-options.md#7-timings
[6a-8]: audit-6a-render-geometry-options.md#8-corrections-to-earlier-audits
[6b]: audit-6b-content-model.md
[6b-1]: audit-6b-content-model.md#1-the-fake-max_num_-caps
[6b-2]: audit-6b-content-model.md#2-annotations
[6b-3]: audit-6b-content-model.md#3-attachments-embedded-files
[6b-4]: audit-6b-content-model.md#4-do_sanitization-and-orig
[6b-5]: audit-6b-content-model.md#5-lazy-fields
[6b-6]: audit-6b-content-model.md#6-no-decoding-of-images-b35
[6b-7]: audit-6b-content-model.md#7-form-data
[6b-8]: audit-6b-content-model.md#8-xmp-and-document-metadata
[6b-9]: audit-6b-content-model.md#9-non-threaded-parser-and-random-page-access-confirmed-gone
[6b-10]: audit-6b-content-model.md#10-corrections-to-earlier-reports
