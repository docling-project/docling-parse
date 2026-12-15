# Step 5c part 2, second half (page frame, annotation table, crops, decoded images): external review (read-only)

You are an independent reviewer of the **second half of step 5c part 2** ("larger API") of the docling-pdf
refactoring. The repository is the current working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 that is being turned into a standalone native PDF library: a C ABI
(`include/docling_pdf.h`), a header-only C++ SDK (`include/docling_pdf.hpp`), a nanobind Python binding
(`src/python/native.cpp`, `docling_pdf/`) and a Rust binding (`rust/`). Step 5c completes the API before the ABI 1
freeze, in three parts, each with its own external review (ledger L208). Part 2 is large, so its review is split
(L217 (6)): the editor half was reviewed separately (`docs/plans/review/step5c-part2a-external-review-codex.md`);
**this review covers the rest**:
- **page frame plus converters** (L197, L202; closes B97): `geometry` boxes and the outline, named and open
  destination points in the page frame P (turned by `/Rotate`, origin at the bottom-left of the visible box, y up);
  destination points always on the crop box, the editor's `info()` too (Q73); raw destination `arguments` stay as
  stored; `dpdf_page_from_user_space` / `dpdf_page_to_user_space` with rect and point wrappers in four languages;
  every docstring names its frame. The editor and the pypdf shim otherwise stay in raw PDF user space;
- **one annotation table** (L195 (4), L199; closes B59): every `/Annots` entry per page by position, the same rows in
  parser and editor; every row carries the raw `/Rect` as stored, the parser's rows also a page-frame rect; links and
  widgets are subsets (the `annotation` column); the dead `annotations()` chain deleted;
- **`page.crop(rect, scale)`** (L194, Q72): one render slot per page, a lock, `release_render_cache()`; pixels equal
  to `render(crop=…)`;
- **`decoded_image(i)`** (L195 (5); closes B35): the RGBA image decoded per call, nothing cached; `Image.to_pil()`;
  the renderer's colour step shared by render and decode; 16-bit (Q71) and `/Lab` (open Q74) refused as
  `UNSUPPORTED`.

The owner's rules:
- **Fidelity (L139, verbatim):** "The docling-pdf output must match that of docling-parse to the letter and the
  pixel, or explain very well why it differs. [...] None of the reference data must be _skipped or adjusted_ to
  match changed docling-pdf behaviour or output." Only the owner accepts a difference (L143).
- **L70 (verbatim):** "The main principle is not to change things that don't need changing."
- **L42:** port, not bug hunt. **L188:** no new limits beyond the decided ones.

## Resources

- `docs/plans/LEDGER.md` is the source of truth (large: grep for the rows). Read **L217, L221–L224** (the owner's
  answers and the host's checks of each change; open Q74–Q76), and L194, L195 (4), (5), L197, L199, L202, L211,
  L212; backlog B35, B59, B94, B95, B97.
- `docs/plans/standalone-multilanguage-bindings.md`, section "Post-audit sequence": "Exit of every part" and
  "Part 2" (the table, the two host readings, the allowed output changes).
- Reports in `docs/plans/review/`: `step5c-part2-scoping.md` §3.2–§3.5, §4, §6 (where it offers options, the
  ledger's answers win); `step5c-part2-implementation-report.md` ("Part 2 summary" first, then the agent 2, 3 and 4
  sections and the "Gate").
- Commits of this half: `2036ddd`, `fd01b33`, `f1c2b69`, `3565580`, `e55584a`, `9f3180e`, `14f36e4`, and the gate
  report `c102d8e` (together `git diff 4d7226d 14f36e4 -- . ':!docs/plans'`; the parity scripts are under
  `docs/plans/review/bench/audit-runtime/`). `docs(plans)` commits are the ledger and the host prompt.

## What to check

1. **Correctness of each change** against the plan's table and the ledger:
   - page frame: every `geometry` box and destination point goes through the same turn and shift as the cells; the
     crop box reads `0 0 w h`; destination points use the crop box even when the page is decoded with another
     boundary; `from_user_space` / `to_user_space` are exact inverses up to rounding on all four rotations (the rows
     use a 1e-9 tolerance, L221: say if you disagree); the B97 point gives y 50, not −12; a link at user
     `100 300 200 320` maps to the parser's link box `240 350 260 450` on `/Rotate 90`;
   - annotation table: rows by position equal the `/Annots` array, including entries without a subtype, non-dict
     entries and `/Popup`; parser and editor rows equal; the raw `/Rect` is as stored (rows read before qpdf's page
     copy rewrites it, L222); the deleted chain has no caller left;
   - crop: the slot, the lock and the release under concurrent `crop` / `release_render_cache` / page drop; no use of
     freed memory; the render count proves reuse and replacement;
   - decoded images: the shared colour step does not change render output; soft-mask and `/Mask` alpha; stencils;
     the refusals; no cache.
2. **The four languages agree** (U1): the same names, defaults, errors and behaviour in C, C++, Python and Rust;
   bindings, the Python stub and the Rust sys bindings match the header; the spec (`docs/api/spec.md`) describes what
   was built; every docstring names its frame (L197 (4)).
3. **Tests prove the claims:** each new test would fail if its change were removed; no test was weakened, skipped,
   or had its expected data adjusted (L139). The conformance rows that changed expected values (the `set_page_box`
   read-back in `editor.tsv`, `content.pdf`) changed only by the page-frame mapping.
4. **Output parity:** the only output changes are those the plan allows for part 2 plus Q71, Q73 (and Q74–Q76 once
   answered). Look for any change in page output the parity run could miss.
5. **Thread safety and memory safety** of the new native code: the crop slot and its lock, page lifetime against the
   document, the decoded image buffer's lifetime in Python (`to_pil()` over `frombuffer`, no copy) and Rust.
6. **Scope:** nothing outside part 2 changed; no new limits; nothing deleted without reason.
7. **The README** (L209): nothing in it is wrong after part 2.
8. **Privacy (L201):** no tracked file or commit message in the range contains local machine paths (home folders,
   `/private/…`, `/var/folders/…`), machine, VM or host names, private repository names or personal data.
   A generic scratch folder such as `/tmp/step5c2/` is allowed (L215).

## Known caveats (do not report these as findings unless you disagree with the reasoning)

- Open owner questions, not findings: Q74 (`/Lab` refused), Q75 (18 images at their finer soft mask's size, the
  engine's existing upsampling), Q76 (one inline image with an array `/I` colour space refused as `DAMAGED`, an old
  decoder gap).
- Decoded-image colours differ from 7.28.0's Pillow path in six explained classes (L224); allowed by L195 (5).
  Decoded images were not compared on the bo767 sample.
- 180/270-degree turns leave float noise (e.g. `499.9999999999999`), as in 7.28.0 (pre-existing).
- On multi-page files, link and widget boxes use qpdf's six-decimal `/Rect` (up to about 5e-7 off), as in 7.28.0.
- The two failing pytest tests are the known environment-dependent launcher-cache tests in
  `test_unit_performance_report.py`.
- Backlog candidates are listed in the report's "Part 2 summary". Say if you think one is introduced and must be
  fixed in part 2 rather than later.
- CI has never run; the in-tree `build/` folder is incomplete and read by no test. Mac only.
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings. Each finding needs:
- a severity: P1 blocking, P2 should fix, or P3 minor;
- `file:line` evidence;
- the classification: introduced, pre-existing or upstream;
- a concrete fix.

Say what you ran. The review is written to `docs/plans/review/step5c-part2b-external-review-codex.md` from your
stdout.
