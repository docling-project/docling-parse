# Holistic review validation, part 2 (sections 5–8, 9.1, priorities 3–5)

_Validator: a subagent, read-only. Commit `4d6dd09` (tree clean except the untracked review file). Validates
`review/holistic-review-codex.md` §5, §6, §7, §8, §9 bullet 1 and priorities 3–5. Part 1 (another agent) covers
§1–§4, §9 bullets 2–4 and §10._

**What I ran.** `git show 2c1d106:<path>` and `git log --follow` for origin; grep and reads of the plan, ledger,
scoping, spec, CMake, `src/` and `tests/`. One probe (well under 2 minutes): `uv run --no-sync python /tmp/gt_probe.py`,
which loads page 1 of `024805ca-0473-491f-8e49-6444ecac3d4b-5.pdf` through the built `docling_pdf._native`
(1 thread) and compares it with the stored `….page_no_1.py.json.gz` read by `gzip` + `json`. No build, no sync, no
container, no VM, no network. The probe script lives in `/tmp`, not in the repo.

**Classes:** LEGITIMATE, LEGITIMATE-MINOR, OVER-CAUTIOUS, WRONG, NOISE, CONFLICTS-WITH-USER-DIRECTIVE.
**Origin:** introduced (by this fork, step) / pre-existing (in `2c1d106`) / upstream.

## §5 Test and CI cost

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H5.1 | The fork added four cost drivers (Python-free library, ABI lifetimes, nanobind wheels, RHEL system build); Windows is large but not proven the largest; one RHEL replay ≈ 40 min | LEGITIMATE | introduced (L26, L34, Q16 deferred) | `step4a-scoping.md:475`; L26; no time accounting exists in the ledger | Nothing to change. The real multiplier is Q16: without CI, every Windows/RHEL/x64 check needs a hand-driven local route | no |
| H5.2 | Per change: deterministic tests, conformance fixture, ASan/TSan only on changed paths | NOISE | — | Already L40 and HOST-PROMPT rule 4.1 (`HOST-PROMPT.md:76-78`); 4a.1 ran exactly this (`step4a1-implementation-report.md:131-145`: 50 runs + bites) | Keep as is | no |
| H5.3 | Cut four-language full-corpus repetition | LEGITIMATE | introduced (plan rev 3) | Plan §14 4b exit "conformance on the regression corpus in all four languages" (`standalone-multilanguage-bindings.md:447`). C++, Python and Rust are thin layers over one C ABI, so four corpus runs repeat the same native decode | Corpus once per slice through one binding (Python, where the comparator lives); the shared TSV fixture through C, C++, Python and Rust | yes (D1) |
| H5.4 | Cut routine 50–1,000-run loops | NOISE | — | L40 already forbids them; no later step schedules one | — | no |
| H5.5 | The Windows 120-load test's reproducer was MinGW-specific; downsize on MSVC | LEGITIMATE (fact), OVER-CAUTIOUS (as a pre-4a.2 action) | pre-existing (upstream `88f1c38`, #462; in `2c1d106`) | Header `tests/test_unit_render_worker_exit.py:3-17` names MinGW's emulated TLS; the skip reason says so (`:67-70`). The CMYK memo is now trivially destructible (`blend2d_renderer.h:1656-1660`), so the mechanism is gone too. The test runs only on Windows, i.e. only in a VM session, and costs one subprocess. It drives `DoclingThreadedPdfParser`, which goes in 5b | Do not touch now (L60, no unrelated deletions). At 5b, delete it with the legacy class instead of porting it (MinGW is no longer a toolchain) | no |
| H5.6 | Keep release checks: clean sdist→wheel, installed consumers, exports, resources, system qpdf, real architectures | NOISE | — | Already plan §14 5c scope (`:461`) | Keep | no |
| H5.7 | Move routine Windows qualification to 5c; 4c VM only for Windows-sensitive changes; deferring *all* Windows needs a narrower matrix | LEGITIMATE | introduced (plan: VM at 4c and 5c, L60 A7) | L60 A7; plan §14 5c `:461` declares win_amd64 and win_arm64; `2c1d106:.github/workflows/wheels.yml:64-70` already shipped both | See D1 | yes (D1) |
| H5.8 | The VM's emulated x64 leaves native x64 pending | LEGITIMATE | — | L26; `step3c4-implementation-report.md:228` | Only Q16 closes it | (Q16) |

**What the plan still schedules for 4b–5c** (plan §14 general rule `:421`, step exits `:445-463`, §15.1 `:467-469`):

| Step | Scheduled verification | Verdict |
|---|---|---|
| every step | build of every target, `tests/test_unit_*.py`, touched regression suites, "the relevant sanitizer job" | **keep** |
| 4b | corpus conformance **in all four languages** | **downsize**: corpus once, TSV per language |
| 4c | closure audit with ASan/UBSan proof (§8 item 5); render regression; TSan for `RenderContext` sharing; Windows VM session (L60 A7) | **keep** ASan proof and render regression; TSan only if a shared cache changes (see D2); VM **move to 5c** unless 4c changes MSVC-specific code or packaging |
| 4d | `get_annotations`/editor-read equivalence on the corpus | **keep** (one run) |
| 4e/4f | mutation test, failed-edit byte comparison, ported F1–F7, encrypted round-trip, compat parity; ASan/TSan for the editor lock | **keep** |
| 5a | regression on converted truth, equivalence with the old comparator | **keep**, reshaped per D3 |
| 5b | full suite | **keep** |
| 5b (L56 A2) | adopt split wheels if every probe passes, which implies a new packaging round on every route | **drop** if D4 = linked |
| 5c | manylinux aarch64 + RHEL 10 containers, win_arm64 + win_amd64 VM, sdist, repair, exports, installed C/C++ and Rust consumers | **keep**: this is where Windows and RHEL qualification belongs |
| RHEL replays | 4a.4 once (system loguru + C ABI + log callback, `step4a-scoping.md:475`), then 5c | **keep** both; none in between unless CMake/system switches change |

**The user's question (prompt Q5): move Windows work after the effort?** Partly. Moving *routine* Windows runs to 5c
saves the 4c session (1–1.5 h plus setup) and keeps the support matrix. Moving *all* Windows work after v1 means v1
ships without win_amd64/win_arm64 wheels, which v7.28.0 had. Docling on Windows would then stay on docling-parse 7.x,
and the "drop docling-core" goal would not reach those users in v1. The cheapest lever is not the VM but Q16. One push
to the fork gives GitHub's Windows and native x64 runners and replaces most VM time.

## §6 Over-engineering and drift

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H6.1 | Moving the caches into `RenderContext` to certify page independence is unneeded | LEGITIMATE | caches pre-existing (both in `2c1d106`); the move is plan rev 2/3 | Plan §8 item 2 (`:228`) names both caches; §14 4c (`:449`) "`RenderContext` with the cache ownership fixes of §8 item 2"; rev 2 D-N6 (`rev2:73`): "No render cache lives in `thread_local` (C8, Windows)". That reason was MinGW TLS, gone since 2e. The CMYK memo (`blend2d_renderer.h:1650-1700`) is two fixed `thread_local` arrays keyed only by the four bytes and the convention, a pure function with no page pointer and no destructor. `freetype_font_cache::default_cache()` (`freetype_font_cache.h:65-72,209-214`) is process-wide, holds system font files only (embedded programs stay per renderer), one mutex on every entry point, at most 24 faces (`:201`). Neither holds parser- or page-scoped state | Certify both in the closure audit (written reason, one ASan render-after-destroy run as already planned). Introduce `RenderContext` only for a measured need. Caveat: the single FreeType mutex is a possible contention point, a 5c performance question, not ownership | yes (D2) |
| H6.2 | Same rule for the cursor scheduler; 4a.1 removed the per-task key string | NOISE | — | Scoping §1.3 `:101` "not planned", b5 `:535`, accepted in L60; tasks are `std::deque<std::pair<std::uint32_t, std::int32_t>>` (`docling_threaded_base.h:229`). Plan §6 `:155` still says "keeps `(doc, range)` cursors" (text drift) | Fix the plan sentence | no |
| H6.3 | Keep L57 strided storage; no second store or text arena | NOISE | — | L57 (1) decided exactly that | — | no |
| H6.4 | Default to linked wheels until split has a distribution benefit | NOISE (already linked), with one live residue | — | L56 A2 ships linked; L57 (4) "not shipped". L56 A2 still says "adopt split at 5b only if every probe passes" | See D4 | yes (D4) |
| H6.5 | Keep U7 review but consolidate the evidence into one decision and verification record per slice | NOISE | — | That record already exists: one ledger decision row (L-ID) plus one step-log row per step (`LEDGER.md:113-117`). The separate prompt/review/validation files are what makes the review independent (U7, HOST-PROMPT rule 4.2–4.3). Merging them costs work and buys nothing | Reject. At most, ask for shorter implementation reports | no |

## §7 Groundtruth

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H7.1 | Keep the files; the loader is stdlib; only `load_segmented_page()` brings in docling-core | LEGITIMATE | pre-existing loader | `groundtruth_io.py:128-152` (`gzip` + `json`), `:196-207` (`SegmentedPdfPage.model_validate_json`). Plan 5a (`:457`) asks for "a JSON format written from the public API … and conversion of the existing truth". The reason is ownership (T15/T20, `:522,527`: docling-pdf drops docling-core in the tests), not unreadable files. The plan read "owned" as "own schema". The stored JSON is plain data in docling-core's field names and needs no schema change to be read | Keep the pinned files (`tests/constants.py:4`) | (D3) |
| H7.2 | One-page probe: 2,052 char, 191 word, 89 line texts equal in order; quads within 0.0005; no docling-core or pydantic imported | LEGITIMATE (reproduced) | — | My probe: char 2052/2052, word 191/191, line 89/89, texts equal; max quad difference 0.00050, 0.00050, 0.00048; `docling_core` and `pydantic` not in `sys.modules`. 1,021 pages = 4,084 files / 4 in `tests/data/groundtruth/parser` | Evidence holds for these fields on one page. It says nothing about fonts, widgets, links, shapes or bitmaps, which `_native` does not expose until 4b–4d | no |
| H7.3 | Rewrite 5a as a comparator migration; keep normalization, tolerances, font/widget checks, the two qpdf-11 exceptions, render PNGs, bitmap and instruction checks; old/new comparators once on the corpus with deliberate bites | LEGITIMATE | plan rev 3 | Tolerance `eps = max(w,h)/100` and exceptions `test_regression_parse.py:566-598` (L38); cell checks `:295`. Also: the `.txt` truth is compared by **line count only**, the content check is commented out (`:754-760`), so counts from native tables are enough. docling-core is also imported by 17 unit-test files (e.g. `test_unit_type3_fonts.py:22`), which move with their capability (4b–4f) or go in 5b, so 5a's exit "no `docling_core` import in the tests" depends on them | See D3 | yes (D3) |
| H7.4 | Ordinary parser and renderer regressions write missing references from the code under test | LEGITIMATE-MINOR | **pre-existing** (`2c1d106:tests/test_regression_parse.py:661`, `2c1d106:tests/test_regression_threaded_render.py:733`) | Now `test_regression_parse.py:707`, `test_regression_threaded_render.py:733`. The threaded parse regression already fails on a missing file (`test_regression_threaded_parse.py:200-201`, also in `2c1d106` at `:663`), so parser truth is guarded; render truth is not | Not a critical bug (L42). 5a rewrites both loops anyway: fail on missing unless `--update-groundtruth` there, at no extra cost | no (host) |
| H7.5 | The benchmark corpus needs no format migration | NOISE | — | No step plans one | — | no |

## §8 Usage hardening

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H8.1 | PyMuPDF/pypdfium2-style docs: examples for reading a selected page, a batch with a page error, an early break keeping a view | LEGITIMATE as run-based examples; **CONFLICTS-WITH-USER-DIRECTIVE** if "accessing a page" means a random-access page reader | introduced gap (README documents only the legacy parser, `README.md:105-170`) | User directive 2026-11-30: no random page access; out-of-order yielding is the design. Plan D-K10 (`:23`): no synchronous `page(n)` on `Parser`. A selected page through `PageRequest` pages `{n}` in a threaded run is fine | At 4a.3, the README's Python `Parser` section: whole document, selected pages through a request, page error, early break keeping a column. Say plainly that there is no random-access page reader and why. Do not copy PyMuPDF's `doc[n]` | no |
| H8.2 | State which calls block, which handles cross threads, how to release memory, coordinates, pixel format | LEGITIMATE-MINOR | introduced (new API) | Spec §1.4 already covers threads (`docs/api/spec.md:84-91`); pixel format is in `Image`; coordinates in plan §4 (`:119`). Blocking calls and memory release are not in one place | 4a.2: extend spec §1.4 (blocking: `next`, release of the last run/parser joins workers; memory: what releases what). Coordinates and pixel format at 4b/4c in their spec sections | no |
| H8.3 | An installed C/C++ artifact finds no resources without an override | LEGITIMATE | introduced (3b/3c artifact) | `CMakeLists.txt:337-339` installs only the library and the two headers; `resources.h:98-105` looks in `DOCLING_PDF_RESOURCES`, else `<dir of the library>/pdf_resources`, which is not installed. No `install(EXPORT)`, so no `DoclingPdf` CMake package either. Already 5c scope: "library-relative search paths, … an installed C/C++ consumer through `DoclingPdf::` targets" (`:461`) | 5c. Add to the 5c exit: decode one page from an installed prefix with no override. Decide the layout there: assets under `lib/` are unusual for a RHEL package (`share/` plus a relative path is the norm) | no |
| H8.4 | Publish the real limits: `max_pending_results` counts finished results only; cancel discards pending, claimed pages finish; hard deadlines need a process | LEGITIMATE-MINOR | introduced (new API) | Spec `:215`: "at most `max_pending_results` finished pages wait for the consumer" (true, but silent on source buffers, active workers and retained views); README `:158-163` describes legacy cancel the same way. Plan §16 defers in-flight cancellation, timeouts and memory budgets (`:499`). Cancelling stays possible, as the directive requires | 4a.2: one paragraph in the spec Run section with A4's quiet cancel. 4a.3: the same in the README | no |

## §9 bullet 1 Performance thresholds

| ID | Claim | Class | Origin | Evidence | Recommendation | User decision |
|---|---|---|---|---|---|---|
| H9.1 | The plan still lists 85 % throughput and ≤ 50 % RSS that L45/L46 withdrew | LEGITIMATE-MINOR (text drift) | plan | `standalone-multilanguage-bindings.md:471-474` still states both; 5c scope `:461` still says "performance gates of §15.2"; 3a `:439` "fix the §15.2 thresholds". L45 drops the gates; L46 moves the investigation to 5c | Host edits the plan text (below) | no |
| H9.1b | The historical native driver read only counts, so it cannot isolate binding overhead; compare public C++ and Python at 5c | NOISE | — | L49 finding 3 → 5c re-freeze; L46 already sets the 5c like-for-like comparison | — | no |

## Priorities 3–5

- **P3 (5a comparator migration, fail on missing):** LEGITIMATE. D3; H7.4 folds into 5a.
- **P4 (cut repeated qualification):** mixed. Sanitizers per changed path and the rule against loops are NOISE (L40).
  Split-wheel re-probes are not scheduled; the only residue is L56 A2's 5b adoption (D4). Four-language corpus runs
  and the 4c VM session are real savings (D1).
- **P5 (defer internal rewrites):** CMYK memo and caches LEGITIMATE (D2). The worker split is already deferred to a 4c
  decision (L60 host note). QPDF isolation and the editor guarantee are part 1's. "An installed native example"
  matches H8.3, which is already in 5c.

## User decisions

**D1. Verification budget for 4b–5c and Windows.**
- (a) As planned: corpus in four languages at 4b, VM session at 4c and at 5c.
- (b) **Recommended:** corpus once per slice plus the TSV fixture per language. No VM session from 4b to 5b; the 4c
  session only if 4c changes MSVC-specific code or packaging. One VM session at 5c for win_arm64 and win_amd64.
  RHEL replays only at 4a.4 and 5c. The v1 matrix stays as declared. Risk: MSVC surprises (3c.1 found two) pile up
  until 5c.
- (c) Move all Windows work after v1: v1 ships without Windows wheels, which v7.28.0 had. Docling on Windows stays on
  docling-parse 7.x.
- Related, and the larger saving: reopen **Q16** (push to the fork for CI). Windows and native x64 runners per push
  would replace most VM time and the "locally approximated" exits.

**D2. `RenderContext` and the cache moves (4c).**
- (a) As planned: `RenderContext` owns the caches, the two caches move.
- (b) **Recommended:** the closure audit certifies the CMYK memo and the system-font cache in place, with a written
  reason. `Page.render(cfg)` stays. `RenderContext` becomes public only for a measured need; an added overload is
  ABI-additive later.
- (c) A thin public `RenderContext` now (per-renderer embedded-face and glyph-bbox caches), without moving the two
  caches.

**D3. 5a scope.**
- (a) As planned: a new docling-pdf JSON format and a conversion of the existing truth.
- (b) **Recommended:** keep the pinned files. A dict-based comparator over the native API, with the same tolerances,
  checks and the L38 exceptions. `.txt` line counts from native tables. Run the old and new comparators once on the
  corpus, plus bites both must reject. A missing reference fails unless `--update-groundtruth` is given. New fields get
  small fixtures.

**D4. Wheel mode for v1 (O3, L56 A2).**
- (a) Keep L56 A2: adopt split at 5b if every probe passes. That means one more packaging round on every route.
- (b) **Recommended:** linked per-version wheels for v1, split revisited post-v1. Wheel count costs CI time only, and
  users never see it.

## Plan/ledger updates the host can record without a user decision

1. Plan §15.2 (`standalone-multilanguage-bindings.md:471-474`): mark the 85 %/50 % thresholds superseded by L45/L46
   (RSS and retained memory reported, no gate; the throughput investigation at 5c).
2. Plan §14 5c (`:461`): replace "performance gates of §15.2" with "the L46 investigation (like-for-like drivers after
   5b)". Exit "gates met" → "artifacts and checks met". §14 3a (`:439`) "fix the §15.2 thresholds": add "(withdrawn,
   L45)".
3. Plan §6 (`:155`): replace the `(doc, range)` cursor sentence with "tasks are `{request, page}` (L60 b5); no cursor
   scheduler".
4. Plan §14 5c (`:461`): add the exit "an installed prefix decodes a page with no resource override". Note the asset
   layout decision (FHS for the system build) and the `DoclingPdf` CMake package export as 5c items.
5. 5a brief, whatever D3 says: the parse and render regressions fail on a missing reference unless
   `--update-groundtruth` is given (`tests/test_regression_parse.py:707`, `tests/test_regression_threaded_render.py:733`;
   pre-existing). No backlog entry needed if 5a owns it.
6. 4a.2 brief: spec §1.4 gains blocking and memory-release rules; the spec Run section states what
   `max_pending_results` bounds and what cancel does (A4).
7. 4a.3 brief: the README's Python `Parser` examples (whole document, selected pages through a request, page error,
   early break keeping a column), and a sentence that there is no random-access page reader, by design.
8. 5b note: delete `tests/test_unit_render_worker_exit.py` with `DoclingThreadedPdfParser` (its reproducer needs
   MinGW, which 2e removed); do not port it.
