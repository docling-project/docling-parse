# Step 5c part 2, first half (the one Python editor): external review (read-only)

You are an independent reviewer of the **first half of step 5c part 2** ("larger API": the one Python editor) of the
docling-pdf refactoring. The repository is the current working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 that is being turned into a standalone native PDF library: a C ABI
(`include/docling_pdf.h`), a header-only C++ SDK (`include/docling_pdf.hpp`), a nanobind Python binding
(`src/python/native.cpp`, `docling_pdf/`) and a Rust binding (`rust/`). Step 5c completes the API before the ABI 1
freeze, in three parts, each with its own external review (ledger L208). Part 2 is large, so its review is split
(L217 (6)): **this review covers only the editor half**; a second review covers the page frame, the annotation
table, crops and decoded images.

The editor half:
- the public `docling_pdf.PdfEditor` is now the native editor plus Python conveniences (sources from a path, bytes,
  a stream, a `Source` or another editor, with `password=`; `write(target)`; Pillow image import; `open()`;
  `encrypt`'s `allow_*` names; `"#rrggbb"` colours; `add_uri`, `remove_links`, `get_form_text_fields`);
- leading page numbers on Python editor calls are positional (D5, L190);
- `compat.pypdf` (the pypdf-shaped shim, 0-based pages) runs on that editor with one 0/1 translation at its own
  boundary, and is the only old-shape facade; the old v7 editor files are deleted;
- one error family: `docling_pdf.pdf_errors` is deleted; the editor and the shim raise the native errors (Q69),
  while the shim keeps pypdf's `ValueError` / `IndexError` where pypdf users expect them;
- D2's rule (L187, verbatim): "Whatever a pypdf shim consumer could expect to work should work, unless it is
  obscure niche stuff. Stuff that never worked with the pypdf reader/write shim in docling-parse can be deferred to
  after v1 ABI freeze." The 22 calls deferred under it are backlog B104.

The owner's rules:
- **Fidelity (L139, verbatim):** "The docling-pdf output must match that of docling-parse to the letter and the
  pixel, or explain very well why it differs. [...] None of the reference data must be _skipped or adjusted_ to
  match changed docling-pdf behaviour or output." Only the owner accepts a difference (L143).
- **L70 (verbatim):** "The main principle is not to change things that don't need changing."
- **L42:** port, not bug hunt. **L189:** keep the capabilities the existing docling-parse consumers use.

## Resources

- `docs/plans/LEDGER.md` is the source of truth (large: grep for the rows). Read **L217–L220** (the owner's answers
  for part 2 and the host's checks of this half), and L184 (2), L187, L190, L209, L214; backlog B104.
- `docs/plans/standalone-multilanguage-bindings.md`, section "Post-audit sequence": "Exit of every part" and
  "Part 2" (the table; the editor row).
- Reports in `docs/plans/review/`: `step5c-part2-scoping.md` §3.1 (where it offers options, the ledger's answers
  win); `step5c-part2-implementation-report.md` ("Part 2 summary" first, then the agent 1 and 1b sections and the
  "Gate").
- Commits of this half: `ba7383e`, `acddfac`, `a94e8cc`, `4f08205` (`git show <hash>`; together
  `git diff 70b5b17 4f08205 -- . ':!docs/plans'`). Later commits (`2036ddd` onward) belong to the second review;
  look at them only where they change editor code you review here.

## What to check

1. **Correctness of the one editor** against the plan row and L217: every source form opens the same document;
   `password=` reaches `Source` (the part 1 password preparation) on every form, including `append`; `write`
   writes what `to_bytes()` gives; `open()` reopens correctly; positional page numbers everywhere a page number
   leads; no 1→0→1 translation is left; the live bugs the plan names (`Source`, copy, the page translation) are fixed,
   each with a regression test that fails without the fix.
2. **The shim (`docling_pdf/compat/pypdf/`):** every "works today" row of the D2 list (scoping §3.1.3, report
   "Part 2 summary") still works and has a test; 0-based pages translate exactly once; errors are the native ones
   except pypdf's expected `ValueError` / `IndexError`; nothing a pypdf user could expect that worked in 7.28.0's shim
   now fails.
3. **Deletions:** every deleted file and test has a reason (commit messages of `a94e8cc`); no deleted test covered
   something the kept tests no longer cover; no capability the existing consumers use was dropped (L189).
4. **The four languages agree** (U1) where the half touches the native API (the private `_reopen`, the stub
   `docling_pdf/_native.pyi`); the spec (`docs/api/spec.md` §1.3, §1.5, §1.9, §11) describes what was built.
5. **Tests prove the claims:** no test was weakened, skipped, or had its expected data adjusted (L139).
6. **Output parity:** no parser output changes in this half; the shim gives the same results as 7.28.0's shim
   except the error class and message of a refused password (Q69).
7. **Thread safety and memory safety** of the new Python layer: stream sources (who owns the bytes, how long), the
   Pillow import, the GIL around native calls.
8. **The README and `docs/editing*.md`** (L209): nothing in them is wrong after this half; the migration note maps
   the old error names correctly.
9. **Privacy (L201):** no tracked file or commit message in the range contains local machine paths (home folders,
   `/private/…`, `/var/folders/…`), machine, VM or host names, private repository names or personal data.
   A generic scratch folder such as `/tmp/step5c2/` is allowed (L215).

## Known caveats (do not report these as findings unless you disagree with the reasoning)

- The public editor raises `InvalidArgumentError` (a native `Error`, a `RuntimeError`) where the v7 editor raised
  `ValueError` / `IndexError`: within Q69 and the allowed new editor shape (L220 (2)). The shim keeps pypdf's types.
- Page views taken before `open()` keep reading the old document (v7 made them stale): left to this review (L220
  (3)); say whether you think it matters.
- The 22 pypdf gaps of B104 are deferred by the owner (Q70); do not report them.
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

Say what you ran. The review is written to `docs/plans/review/step5c-part2a-external-review-codex.md` from your
stdout.
