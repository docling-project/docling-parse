# docling-pdf audit — master report and status board after step 5b

**Scope:** docling-parse v7.28.0 (`2c1d106`) → docling-pdf `80969cf` (steps 1a–5b). **Date:** 2026-12-08.
**Updated:** 2026-12-08 (L185) with the owner's answers (L184) and the re-investigation ([audit-6][A6]); again
2026-12-08 (L196) with the owner's answers to D2–D21 (L187–L196) and the reports [6c][6c], [6d][6d] and [6e][6e]; again
2026-12-08 (L197, L198) with D13 after the survey [6f][6f], step 0.1 done, and the work order mapped onto steps 5c and 5d; again 2026-12-08 (L199, L200) with Q55 answered and the
work moved to the branch `docling-pdf`; again 2026-12-08 (L202) with Q56 answered.
**Platform:** every run was on Apple Silicon (macOS arm64). No audit changed a tracked file.

**This is the one place to continue from.** §2 is settled; do not ask it again. §3 is what still needs the owner
(ledger Q54). §4 lists the facts still to measure. §5 is the work order. §6 holds the findings and links to the
evidence reports. The options as they were asked for D2–D21 are in this file at `935ffe2`.

## 1. Verdict

- **The port met its goal.** The engine algorithms are unchanged, and output equals 7.28.0 exactly on every page
  checked. At 12 threads, Python is 1.6–2.3× faster than 7.28.0, matches C++, and uses 40–60 % less peak memory.
- **It is not ready for the ABI freeze.** The second Python editor has real bugs (it goes, S2). The editor is 41 % of
  the ABI and has no known user. Hostile PDFs crash the process or exhaust memory, as in 7.28.0. The clean CI and
  install paths fail. Nothing has run on x86-64. On pages with `/Rotate 90` or `270` the new axis-box columns are
  inverted ([6c §2.4][6c-24]).
- **The gain reaches Docling only if Docling stops rebuilding per-cell pydantic pages,** and only if its OCR crops
  render once per page and scale (the page's crop cache, D12, does that).

## 2. Settled — do not ask again

| # | Decision | Ledger | Effect on the work |
|---|---|---|---|
| D1 = S2 | (a) One Python editor: the v7-shaped `docling_pdf.PdfEditor` goes | L184 (2) | Step 3.1 is unblocked. `compat.pypdf` moves onto the native editor |
| D8 = S1 | (a) Python ≥ 3.11 is final; Docling drops 3.10 too | L184 (1) | Docling's floor change goes with the Docling effort (phase 5) |
| S3 | `release_native_memory_every_n_pages` stays a real, public option in all four languages | L184 (3), restated L196; supersedes plan §6/§12.3, L60 A5, L163 (Q51) | Step 2.2 measures what it gains; its shape is D14 |
| S4 | The non-threaded parser and every random-access page path in the parser stay gone; the editor keeps `page(n)` | L184 (4), L62 | Confirmed gone in all four bindings ([6b §9][6b-9]) |
| S5 | The word "key" leaves the user-facing API | L184 (5), restated L196 | The new name is `step` (D16) |
| S6 | The binding layer gives convenient decoded images, the same way for embedded bitmaps and rendered pages | L184 (6) | Shape and timing: D20 |
| S7 | The user-facing API has one coordinate convention | L184 (7) | Which one: D13 (e) (L197) |
| D2 | Core frozen (parser and core edits: open, page, rotate, insert, remove, append, write, encrypt), long tail provisional. Exception: "Whatever a pypdf shim consumer could expect to work should work, unless it is obscure niche stuff. Stuff that never worked with the pypdf reader/write shim in docling-parse can be deferred to after v1 ABI freeze." | L187 | Steps 3.1, 3.2: the host lists each editor function as core, shim-expected or provisional for the owner |
| D3 (+ D19, D21) | "Definitely crash fixes. But no introduction of other limits that docling-parse didn't have. Track for follow up afterwards." Crash fixes before v1; render-pixel, decoded-pixel, decompressed-byte limits, attachment `max_bytes` (D19), object-JSON budget (D21), image-import budget after v1 | L188 | Step 2.1 only; backlog B88–B93. Old step 2.3 is gone |
| D17 | `max_num_lines` (counts shape lines, the vector segments) and `max_num_bitmaps` work now, in all four languages, default no cap; a page over a cap fails with an error of its own category. "These two were already defined in the API" | L188; supersedes L74 D1; closes B32 | Steps 3.3, 3.5 |
| D4 | Yes, in order: D14 option → port `run_scaling` onto the C++ SDK (drop its `do_sanitization` and `keep_qpdf_warnings` flags) → delete the old render engine, the engine's load-time page selection, uncalled engine and editor methods, `page_storage::get`, B26. **cxxopts stays as is.** "Nothing reaches it" holds for the old code, not for users: page ranges and lists per run moved to the request API ([6e §3][6e-3]) | L189 | Step 3.11. Principle: decisions go by the existing docling-parse consumers, including unknown ones |
| D5 | The fix list is approved in full | L190 | Step 3.3 |
| D6 | (b) The private render export stays shipped, documented as an unsupported diagnostic with an owner | L189 | Steps 3.11, 3.13 |
| D7 | Port upstream exactly once, after every other open work point; lock new pull requests for the porting window; then archive docling-parse | L191 | Step 4.8 (was 2.2) |
| D9 | The Docling integration is a separate effort, outside finalizing docling-pdf. First iteration: Docling maps into `SegmentedPage` and related pydantic models with `model_construct` (no validation, trusted source) | L192 | Phase 5 is a task and decision list for that effort |
| D10 (remote) | Back up to the public fork after the history scrub | L186 | Step 0.1, done (L198 (3)) |
| D11 | win_arm64 ships, made available as untested, with no note in code or docs. The blend-mode issue was seen only in a VM; B2 stays, re-check on real hardware (B96) | L193 | Step 4.5 |
| D12 | `page.crop(rect, scale)` is cheap at any scale, as in 7.28.0: at the eager scale it cuts the eager image; otherwise it renders once into one cache slot per page and cuts; a new scale replaces the slot; no interpolation; pixels equal to `render(crop=…)`; a lock; freed with the page and by `page.release_render_cache()` in all four languages. No batch `render_crops` | L194; supersedes host b8/b17 (L80) for this point | Step 3.6 |
| D13 | (e) Every parser value in the page frame P (after `/Rotate`, bottom-left at the visible box), the `geometry` boxes and the outline and destination points included; the editor and the pypdf shim stay in raw PDF user space U; converters `page.to_user_space()` / `page.from_user_space()` take rects and points, or expose the 6-number matrix, in all four languages; every docstring names its frame. Document-level destination points always use the crop box; other boxes through the raw `arguments` and the page's `from_user_space()`, no new API | L197, after [6f][6f]; fixes B97; the box of document-level points: L202 (Q56) | Step 3.10 (5c part 2). The annotation table's frames: L199 (D18) |
| D14 | The memory-release option is a parser option next to `threads`, default 0, validated ≥ 0 | L195 (1) | Step 3.4 |
| D15 | `geometry.rotation` stays the applied `/Rotate`; a migration note. Cell rotation is in the four corners ([6c §2][6c-2]) | L195 (2) | Step 4.7 |
| D16 | `key` → `step` in the public timings API, all four languages, spec and conformance files; the `/Info` table's `key` stays | L195 (3) | Step 3.4 |
| D18 | One annotation table before v1: every `/Annots` entry per page, keyed by position, the same rows in parser and editor; every row carries the raw `/Rect` in PDF user space (the common standard, [6f][6f]; what the editor reads and writes), the parser's rows also a page-frame rect for matching against text; links and widgets are subsets; it replaces the dead `annotations()` chain | L195 (4), refined by L199 (Q55); supersedes L182 (3); closes B59 when done | Step 3.8 |
| D20 | v1: `decoded_image(i)` returns the RGBA `Image`, decoded on access, nothing new kept or cached; `Image.to_pil()` in Python; colour differences from 7.28.0's Pillow path accepted (L139). ICC, `/Lab`, colour-key masks, `/Matte`, 16-bit images after v1 | L195 (5); closes B35 when done | Step 3.7; backlog B94, B95 |
| Axis box | Fix before v1: re-sort the cell box after `/Rotate` 90/270, a check row on a `/Rotate 90` page in all four runners; spec §8.1 documents corner order, baseline edge and how the box is derived ([6c §5][6c-5] A and B) | L195 (6); widens B74 | Step 3.9 |
| L38, L66 (1) | Confirmed: qpdf 11's extra hyperlink is a test-only known difference; the Rust parser and run share one call lock that is not fair | L196 | None |

Also settled earlier; no audit reopens them:
- `write_path.h` with ACL and owner copying stays: your L112 (Q29).
- `orig` is gone and lost nothing: 7.28.0's `orig` was a copy of `text` on all 234,663 cells (L140, L173; [6b §4][6b-4]).
- `do_thread_safe` is gone; every path makes the thread-safe page copy (L170, L181; [6a §4][6a-4]).
- Raw XMP bytes and the `/Info` table, no `PdfMetaData` port (L87; [6b §8][6b-8]).
- No parser form dump (L161). Pillow is a required dependency (L162). Integer bookmark destinations (L114).
  `Image` is RGBA8 only (L80 A3).
- B46 and B58 stay in the backlog: L42, L178. (Set B would have fixed B46 before the release.)
- Host work with nothing for you to decide: run the line-cell cache only when asked (B73), the lazy-field table and the
  text folds in the spec (step 3.13).

## 3. Decisions needing your input (Q54)

_D13 was answered on 2026-12-08: option (e) (L197, §2). The options as asked are in this file at `3732f50`._

_Q55 (the frame of the editor's annotation table, L198 (4)) was answered on 2026-12-08: the raw `/Rect` on every row
plus a page-frame rect on the parser's rows (L199, §2 D18). The options as asked are in this file at `7d00a26`._

_Q56 (the box for document-level destination points, from the 5c plan review) was answered on 2026-12-08: always the
crop box (L202, §2 D13). The options as asked are in this file at `8b64762`._

**D10 (rest). CI and x86-64.** CI on the fork as the only native x86-64 route, and its jobs. **Decided at 5d**, the
release step (was "5c": L193, L198 (2)). Whether CI runs on the fork after the push is reported, not decided. Blocks 4.1's CI jobs and 4.5's x86-64
part.

Other open ledger questions: Q15 (the v7 tags, at 5d), Q44 and Q45 (at dataset publication).

## 4. Facts still to measure or re-check

| # | Open point | Why it matters | What settles it | Step |
|---|---|---|---|---|
| 1 | **Leaks:** ~41 KiB per load in the eager-render path, ~69 KiB per editor cycle. Set A measured growth; set B could not attach a leak checker on macOS | Long-running services | A leak checker on Linux (arm64 container) over open/run/cancel/close cycles; tell leaks from caches that never shrink ([A5 §3.4.1][A5-341]) | 4.6 |
| 2 | **B57 on Linux:** what memory release gains with glibc on long documents. macOS showed no difference | Sets the default and the docs of the option (S3) | `run_scaling` or the SDK client in the arm64 container | 2.2 |
| 3 | **Editor share of the binary** (the ABI share is 41 %) | Was an input to D2 (answered, L187); now only informative | One editor-less build ([A4 §6][A4-6]) | optional |
| 4 | **x86-64** (any OS), Windows and RHEL since 5b, the manylinux wheels | Docling's servers are x86-64; x86-64 GCC already broke 7 C rows once (L54) | CI (D10, at 5d); one VM session and one RHEL replay | 4.5 |
| 5 | ~~Rotated-page link boxes against the editor's `/Rect`~~ **Settled** ([6d §0][6d-0] item 2): a link at user `100 300 200 320` reads `240 350 260 450` on `/Rotate 90` (page frame), as in 7.28.0; the editor's `/Rect` is unchanged | Input to D13 | — | — |
| 6 | **Full-page render at scale 2 is ~15 % slower** than 7.28.0 (17.9 against 15.6 ms per request) | Docling renders table pages at scale 2 | Profile one page, old against new ([6a §1.4][6a-14]); B70 | 4.6 or after v1 |
| 7 | ~~A form value's text cell on a 90° page has `y0 > y1`~~ **Cause found** ([6c §2.4][6c-24]): every char cell on `/Rotate 90`/`270` pages, plus some word and line cells; the engine turns the box without re-sorting | Wrong boxes for any client that reads `x0…y1` | The fix and its check row; also check images and widgets (B74) | 3.9 |
| 8 | **CMYK and ICC colours** of decoded images (not checked against a reference viewer) | D20 output; the differences are accepted, the docs should say what they are | A probe against a reference viewer (B94) | with 3.7 or after v1 |
| 9 | **Decoded-image cost:** 6d estimates 1–1.5 weeks ([6d §3.5][6d-35]); not prototyped | Step 3.7's size | The first binding | 3.7 |
| 10 | **Docling end to end:** model-stage cost and the full pipeline (OCR, layout, tables) | The only proof that Docling users gain | The Docling effort's adoption milestone | phase 5 |
| 11 | **Parity outside both sets:** editor reads and other platforms (A1 compared image bytes; set B did not). The axis-box columns were compared nowhere ([6c §4][6c-4]) | "Equal to 7.28.0" is proven only for the parser on macOS | Extend the A1 parity run ([B1][B1-refs]) | 4.5 |
| 12 | **Output effect of the upstream commits** | Each output change goes to you (L139) | Step 4.8 lists them | 4.8 |

## 5. Work order

Rules that apply throughout:
- **L42:** critical fixes (crash, memory exhaustion, security) need no output decision.
- **L139/L143:** every output change goes to you, and the A1 parity run is the gate for "unchanged".
- **U1:** every API change lands in all four languages.
- **L189:** decisions go by the existing docling-parse consumers, including unknown ones: keep the capability.
- **L188:** no new limits that docling-parse did not have, before v1.

Sizes: **S** ≤ 1 day, **M** a few days, **L** a week or more. Steps that wait for nothing can start now.

**Steps (L198, 2026-12-08).** Phases 2 and 3 are step **5c — API completion**, in three parts; phase 4 is step
**5d — Release** (was "5c"). The parts, their exits and tests are in the plan's "Amendments after step 5b",
part "Post-audit sequence". Part 1: 2.1, 2.2, 3.3, 3.4, 3.5, 3.9. Part 2: 3.1, 3.6, 3.7, 3.8, 3.10. Part 3: 3.2,
3.11, 3.12, 3.13.

### Phase 0 — safety net
| Step | What | Why | Waits for | Size |
|---|---|---|---|---|
| 0.1 | ~~Back up the 625 unpushed commits: push `main` to the public fork `origin` after the history scrub (L186)~~ **Done** (L198 (3)): fast-forward of `main` to `origin` after the scrub; latest push `3732f50`. Since L200 the work is on the branch `docling-pdf`; the fork's `main` stays as it is | One disk loss loses the whole port | Settled by L186 | S |

### Phase 1 — your answer
Nothing open. D13 is answered (L197). The rest of D10 waits for 5d. Q55 is answered (L199), Q56 too (L202). See §3.

### Phase 2 — engine: crash fixes and one measurement
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 2.1 | Recursion guard for form XObjects (self, cycle, depth), with the 640-byte hostile test; rerun A1 parity | One upload kills a Docling or docling-serve worker | Nothing (L42 critical; D3) | [A5 §2.1 F0][A5-21] | S |
| 2.2 | B57: measure memory release on Linux (arm64 container) on long documents | The option stays (S3). This sets its default and documents what it gains | Nothing | [A5 §2.1 F10][A5-21], [6a §5][6a-5] | S |

### Phase 3 — API surface before the ABI freeze
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 3.1 | One Python editor: native-shaped `docling_pdf.PdfEditor` with path, stream and Pillow conveniences; `compat.pypdf` moves onto it and is the only old-shape facade; one error family. **D2's rule:** whatever a pypdf shim user could expect to work works, with tests, unless it is obscure niche stuff. Removes the 1→0→1 page translation and the dead bookmark branch, and fixes the `Source` and copy bugs. Document "serialize page-list edits with view use" | The shape every Python user codes against; three live bugs | Nothing (D1, D2) | [A3 §2.1][A3-21], [B3 fix][B3-fix], [6b §9][6b-9] | L (−~2.6k lines) |
| 3.2 | Editor freeze scope (D2): list each editor function as core, shim-expected or provisional, and show the list to you. For the frozen part: int enums for the 8 string enums, a layout or size contract for the editor input structs, a schema for the JSON reads | A frozen shape cannot change | 3.1 | [A5 §2.1 F3][A5-21], [B3 v1][B3-v1] | M |
| 3.3 | The fix list (D5) and the page-error categories, with one for a page over a `max_num_*` cap (D17) | Each item becomes permanent at the freeze | Nothing | [A5 §2.1 F5–F9][A5-21], [B3 fix][B3-fix] | M |
| 3.4 | `key` → `step` in the timings API, spec and conformance files (D16); the memory-release option next to `threads`, default 0, ≥ 0 (D14) | Free before the freeze, breaking after | Nothing | [6a §7][6a-7], [6a §5][6a-5] | S–M |
| 3.5 | `max_num_lines` (shape lines) and `max_num_bitmaps` as per-request options, default no cap; a page over a cap fails with its own error; a test that fails without the check (D17) | Already in the API; they must work | 3.3 | [6b §1][6b-1] | M |
| 3.6 | `page.crop(rect, scale)`: cut from the eager image at the eager scale; otherwise one render per scale into one slot per page, reused, replaced at a new scale; a lock; freed with the page and by `page.release_render_cache()`; pixels checked equal to `render(crop=…)`; a two-thread test (D12) | Docling's OCR crops at 7.28.0's speed | Nothing | [6d §2][6d-2], [6a §1][6a-1] | M |
| 3.7 | `decoded_image(i)` → RGBA `Image`, decoded on access, no cache; `Image.to_pil()`; one conformance verb in four runners; a side-by-side run against 7.28.0, its colour differences documented (D20) | S6 | Nothing | [6d §3][6d-3], [6b §6][6b-6] | L (1–1.5 weeks) |
| 3.8 | One annotation table: every `/Annots` entry per page, keyed by position, the same rows in parser and editor; the raw `/Rect` in PDF user space on every row, a page-frame rect on the parser's rows (L199); links and widgets as subsets; delete the old `annotations()` chain (D18, B59) | 71 % of links are missing today; parser and editor rows cannot be matched | 3.1, 3.10 | [6b §2][6b-2] | M–L |
| 3.9 | The axis box: re-sort after `/Rotate` 90/270; a check row on a `/Rotate 90` page in four runners; check images and widgets; spec §8.1 corner order, baseline edge, box derivation (B74) | Every char cell on such pages is inverted | Nothing | [6c §2.4][6c-24], [6c §5][6c-5] | S |
| 3.10 | The page frame and the converters (D13 (e), L197): `geometry` boxes move to the request's P; the outline, named and open destination points move to P on the crop box, always (L202) (fixes B97); `page.to_user_space()` / `page.from_user_space()` for rects and points, or the 6-number matrix, in four languages; every docstring names its frame; the editor and the pypdf shim stay in U | Free before the freeze, breaking after | Nothing (D13 answered) | [6f §4][6f], [6d §1.4][6d-14] | M |
| 3.11 | Dead code, in D4's order: port `run_scaling` onto the SDK (after 3.4's option; drop its `do_sanitization` and `keep_qpdf_warnings` flags), then the old render engine, load-time page selection, uncalled engine and editor methods, the `page_storage::get` serializer (new test snapshot), B26. cxxopts stays. Document the private render export as an unsupported diagnostic and name its owner (D6) | Less to freeze and maintain | 3.4 | [A2 §2][A2-2], [6a §3.3][6a-33], [6e][6e] | M |
| 3.12 | Test gaps: `shape_lines` clipping and curve exclusion, the Windows render-worker exit guard (#357), `rendering_mode` and text direction in the comparator | These protect behaviour Docling reads | Nothing | [A2 §3.3][A2-33] | S |
| 3.13 | Spec fixes (host): one section on coordinate frames and the `Rect` docs; the stale spec line 560 (`do_thread_safe`); the text-fold table; the lazy-field table; what a crop costs and holds (D12) | Clients must know what each call costs and returns | 3.10 (the frames text follows L197) | [6a §8][6a-8], [6b §4][6b-4], [6b §5][6b-5] | S |

### Phase 4 — 5d release (was "5c", L198)
| Step | What | Why | Waits for | Source | Size |
|---|---|---|---|---|---|
| 4.1 | Publish and pin the dataset; connect both CI regression jobs to it; then delete the groundtruth converter, the dataset builder and the pydantic test dependency | A fresh checkout cannot run the regression | You (L175, Q41/Q44/Q45, B53); D10 for the jobs | [B1 blockers][B1-blockers], [A3 §3.4][A3-34] | M |
| 4.2 | The native CI job builds the default targets | `pdf_syntax` and `write_path` are run but not built | Nothing | [B1 blockers][B1-blockers] | S |
| 4.3 | Third-party licence notices in the wheel and sdist; fix the `LICENSE` placeholder | Binary redistribution terms (qpdf Apache-2.0 and others) | Nothing | [A5 §5][A5-5] | S |
| 4.4 | Installed layout with `pdf_resources`; clean sdist (no in-tree binaries); C, C++, Python and Rust from a clean staging prefix | An installed C client fails today | Nothing | [B0 release][B0-release] | M |
| 4.5 | x86-64 through CI (D10 at 5d); one Windows VM session and one RHEL replay after the 5b build changes; win_arm64 ships as untested (D11: no note in code or docs); parity on other platforms | Docling's servers are x86-64; nothing has run there | D10 | [A5 §2.1 F11][A5-21], [B1 core][B1-core] | M |
| 4.6 | Release safety: a sanitizer matrix with leak detection over open/run/cancel/close cycles; settle the 41/69 KiB growth; a coverage-guided fuzz smoke run through the parse, render and editor entry points | Long-running services; untrusted uploads | Nothing | [A5 §3.5][A5-35], [B2 hardening][B2-hardening] | M |
| 4.7 | A short docling-pdf `AGENTS.md`; the v7→v8 migration notes (`page.crop` and its cache, `rotation`, `key` → `step`, `DOCLING_PARSE_*_FONT` → `DOCLING_PDF_*`); the README's stale CLI flag and module names | The rules this audit applied; what a migrating user must change | Nothing | [A5 §4][A5-4], [A5 §2.2][A5-22], [A3 §5][A3-5] | S |
| 4.8 | **The upstream port, once** (D7): lock new pull requests on docling-parse for the window; port the upstream commits since the fork and the new reference revision; list their output changes for you (L139); then archive docling-parse | Upstream fixes (#505 crash; #510 near B31) reach docling-pdf once | Every other open work point | [A5 §5][A5-5] | M |
| 4.9 | Freeze ABI 1, with an ABI baseline dump in CI; the 8.0.0 version story and the v7 tags (Q15); owners for the four bindings; release | — | 4.1–4.8 | [A5 §5][A5-5] | S |

### Phase 5 — separate Docling effort (not part of finalizing docling-pdf)
The owner (L192): "How we need to put this in docling can be outlined but isn't part of finalizing docling-pdf
alone." First iteration: Docling maps docling-pdf output into `SegmentedPage` and the related pydantic models with
`model_construct`, which skips validation for a trusted source.

Open tasks:
- Docling raises its Python floor to 3.11 (S1; [A4 §4.3][A4-43]).
- A backend that fills `SegmentedPage` with `model_construct`; the cell `BoundingRectangle` from the eight corner
  columns ([6c §3][6c-3]; audit-1's adapter matched 7.28.0).
- OCR crops through `page.crop(rect, scale)` (D12); tables at scale 2 as a full render; picture images through
  `decoded_image(i)` and `Image.to_pil()` (D20).
- Page ranges: Docling's backend passes `sys.maxsize` as the range end; D5 fixes the `TypeError` in docling-pdf
  ([6e §2][6e-2]); until then the backend clips.
- The outline-point flip: Docling's `pdf_outline.py:166` flips with the page height; that is wrong when the crop box
  does not start at 0 (B97, [6d §0][6d-0] item 1). D13 (e) moves the points to the page frame (3.10); then that flip
  with the boundary height is right.
- `rotation` replaces `angle` (D15); the "key" rename (D16).
- Cancellation and lifetimes under the deployment queue limits; one `Parser` for several documents is 8–12 % faster
  ([A1 §5][A1-5]).
- An adoption milestone: the real Docling pipeline on a text PDF, a scan or embedded-image PDF and a form PDF;
  output, wall time, and peak and retained memory, against the docling-parse backend ([B0 release][B0-release]).

Open decisions of that effort: whether to go on to a lazy adapter (line cells first, about 88 % fewer objects) or
native views for read-only consumers (old D9 (b), (c); [A4 §4.4][A4-44], [B0 Docling][B0-docling]).

### Phase 6 — after v1
The ledger's Post-v1 backlog holds every deferred item. Those found by the audits are B60–B98 (fuzzing, memory
retention, per-call copies, the scale-2 render gap, the deferred input limits B88–B93, the decoded-image colour gaps
and 16-bit images B94–B95, the win_arm64 re-check B96 and others; B97 is fixed before v1 by L197), next to the earlier
B1–B59.

## 6. Findings and evidence

### 6.1 Reports

Set A ran in the host conversation as five agents. Set B ("through-5b") ran in a separate session. Audit-6 answered
the owner's follow-up questions: 6a and 6b the first round, 6c–6e the second, and [6f][6f] (a survey of coordinate
conventions in other PDF libraries) for D13.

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
| **6c** [Rotated text cells][6c] | Old and new wheels side by side on rotated cells; the axis box over all 466 regression documents by `/Rotate`. Scripts and output: `bench/audit-6c/` | Corner and box code in the engine; where `BoundingRectangle` went |
| **6d** [Crops, coordinates, images][6d] | A frame probe on shifted crop boxes, a 16-bit image probe, held bytes per render. Scripts and output: `bench/audit-6d/` | 7.28.0's crop cache; docling-core's origin flags; the image decoders (D12, D13, D20) |
| **6e** [D4 explained][6e] | Page ranges and lists per run in Python and C. Scripts and output: `bench/audit-6e/` | cxxopts in the build; what each D4 deletion covered for 7.28.0 consumers |
| **6f** [Coordinate conventions survey][6f] | — | 13 PDF libraries' docs and source: origin, `/Rotate`, box offset, read against edit frame, converters, pitfalls (D13) |

### 6.2 Findings of both sets (high confidence)

| Finding | Set A | Set B |
|---|---|---|
| The parsing and painting algorithms carried over; the kept engine changes serve the port (finalization, worker containment, locale, qpdf-11 outline, font init) | [A2 §1][A2-1] | [B1 core][B1-core] |
| Output through public clients equals 7.28.0 exactly | [A1 §2.2][A1-22]: 6,465 pages; scale 1, scale 2 and crop | [B1][B1-refs]: 1,021 pages; scale 2 |
| The reference conversion is lossless and nothing was regenerated | [A2 §3.4][A2-34]: 65 pages | [B1][B1-refs]: 8,111 pairs, 1,021 pages |
| The inherited comparators (whitespace, URI normalisation, 1 % geometry, PNG tolerance) are looser than exact, so a green suite alone does not prove letter- or pixel-identity | [A1 §2.1][A1-21] | [B1][B1-refs] |
| L114 (integer bookmark destinations) is the one approved output change both would have deferred; the corpus has 0 cases | [A2 §4.1][A2-41] | [B0 engine][B0-engine] |
| The one shipped private render export (L158) should leave the installed API (D6; the owner kept it shipped, documented as unsupported, L189) | [A3 §1.2][A3-12] | [B1 cleanup][B1-cleanup] |
| Dead code remains: the `annotations()` chain (B59; replaced by D18's table), the fake `max_num_*` caps (B32; made to work, D17), the unreached renderer engine, B26 | [A2 §2][A2-2] | [B1 cleanup][B1-cleanup] |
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
- **Coverage gaps:** `shape_lines` clipping and curve exclusion, and the #357 guard (3.12). [A2 §3.3][A2-33]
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
  require one direct client and one downstream pipeline (the Docling adoption milestone, phase 5). [B0 decisions][B0-decisions]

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
| 1 | Where the editor lives (A: split it out; B: one native implementation here) | One native implementation here; core frozen, long tail provisional, pypdf-shim expectations work (D2, L187) |
| 2 | `write_path.h` (A: over-engineering; B: keep) | Kept: your own L112 |
| 3 | Python floor (A: keep 3.11; B: Docling needs 3.10) | Settled: S1 |
| 4 | Crop route (A: 1.4× slower; B: 3.5× faster) | Each was right only for its input; with Docling's real calls: 2.2× per crop, 1.08× slicing ([6a §1.5][6a-15]). The owner chose one cache slot per page (D12, L194) |
| 5 | Renderer engine and `run_scaling` (A: delete; B: keep the trim probe while B57 is open) | Option first (D14), then port `run_scaling`, then delete (D4, L189) |
| 6 | Outline blow-up B1 (A: fix soon; B: hardening) | No new limits before v1 (D3, L188); B1 stays in the backlog with B88–B90 |
| 7 | Docling route (A: lazy adapter; B: native views) | Not a conflict of facts. The Docling integration is a separate effort (D9, L192) |
| 8 | Counts (800 → 783 test functions against −96 collected tests) | Different units, consistent |
| 9 | Editor share of the ABI (74 against 82 of 198) | About 41 %; immaterial |
| 10 | `rendering_mode` and text direction | Equal to 7.28.0 (A1); the comparator does not check them (3.12) |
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

### 6.7 Corrections applied from audit-6c, 6d and 6e

- The axis-box defect is wider than B74 said: every char cell on every `/Rotate 90` or `270` page, plus some word
  and line cells. The box is the engine's old value, turned without re-sorting and made public in 4b.1; it is not a
  new derivation. Rotation itself is not lost: the four corners equal 7.28.0's on every compared cell
  ([6c §2.4][6c-24]). Corrects 6a §2.4 and B74.
- Outline points are in the stored frame S (turned, not shifted), not the page frame ([6d §0][6d-0] item 1).
  Corrects 6a §2.2.
- With an eager scale, JPEG and JPX images are decoded down to it; a finer render decodes them again
  ([6d §0][6d-0] item 3). Corrects 6a §1.1. The parser path has a downscale hint ([6e §3][6e-3]); corrects 6a §3.1.
- lcms2 converts only `/Indexed` palettes with an ICC base; `/ICCBased` images ignore their profile
  ([6d §0][6d-0] item 4). Corrects 6b §6.
- "`Rect` is the only box type" holds for the native API; the v7-shaped editor's `PdfBox` goes with D1
  ([6c §5][6c-5]). Corrects 6a §2.3.
- `page_storage::get` had no Python caller; the pybind11 `get` returned the page object and timings
  ([6e §3][6e-3]). Corrects audit-2 §2.1.
- "Unreached" describes the old code, not the capability: page ranges and lists per run, render during the parse
  and loading are all in the request API ([6e §3][6e-3]). Qualifies audit-2 §2 and the old D4 wording.
- Parity and the reference conversion compared the eight corners, never the axis-box columns ([6c §4][6c-4]).
  Qualifies audit-1 §2.
- §4 row 5 (rotated-page link boxes) is settled ([6d §0][6d-0] item 2).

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
[6c]: audit-6c-rotated-text-cells.md
[6c-2]: audit-6c-rotated-text-cells.md#2-head
[6c-24]: audit-6c-rotated-text-cells.md#24-the-axis-box-defect-correction-to-audit-6a-24-and-b74
[6c-3]: audit-6c-rotated-text-cells.md#3-where-boundingrectangle-went
[6c-4]: audit-6c-rotated-text-cells.md#4-what-parity-and-the-reference-conversion-compared
[6c-5]: audit-6c-rotated-text-cells.md#5-options
[6d]: audit-6d-crops-coords-images-explained.md
[6d-0]: audit-6d-crops-coords-images-explained.md#0-corrections-found-on-the-way
[6d-1]: audit-6d-crops-coords-images-explained.md#1-d13-coordinates-in-7280-now-and-the-options
[6d-14]: audit-6d-crops-coords-images-explained.md#14-the-options-and-what-each-changes
[6d-2]: audit-6d-crops-coords-images-explained.md#2-d12-a-memory-bounded-simple-crop-route
[6d-3]: audit-6d-crops-coords-images-explained.md#3-d20-decoded_imagei-lazily
[6d-35]: audit-6d-crops-coords-images-explained.md#35-smallest-sensible-v1
[6e]: audit-6e-d4-dead-paths-explained.md
[6e-2]: audit-6e-d4-dead-paths-explained.md#2-load-time-page-selection
[6e-3]: audit-6e-d4-dead-paths-explained.md#3-nothing-in-the-product-reaches-it-what-7280-consumers-had-and-what-head-gives-them
[6f]: audit-6f-coordinate-conventions-survey.md
