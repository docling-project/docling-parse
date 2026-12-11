# Step 5c part 1 external review (read-only)

You are an independent reviewer of **step 5c part 1** ("engine fixes and small API") of the docling-pdf
refactoring. The repository is the current working directory, on branch `docling-pdf`.

**Do not modify, create or delete any file. Do not commit.** You may read code, run read-only commands, and run
tests only if they write nothing into the repository tree. Pytest caches, `docling_pdf/` binaries, `build/` and
`.references/` must stay as they are; use `-p no:cacheprovider`. Your stdout is the review.

## Context

docling-pdf is a fork of docling-parse v7.28.0 that is being turned into a standalone native PDF library: a C ABI
(`include/docling_pdf.h`), a header-only C++ SDK (`include/docling_pdf.hpp`), a nanobind Python binding
(`src/python/native.cpp`, `docling_pdf/`) and a Rust binding (`rust/`). Step 5c completes the API before the
ABI 1 freeze, in three parts, each with its own external review (ledger L208). Part 1 is:
- page-error categories instead of "unknown", with one classifier for parser and editor;
- a form XObject recursion guard (self, cycle, more than 32 levels), so such a page fails instead of crashing;
- `max_num_lines` and `max_num_bitmaps` as per-request caps (default no cap) with a new `OVER_LIMIT` category;
- the cell axis box on `/Rotate` 90, 180 and 270 pages, set to the bounds of its four corners;
- `release_native_memory_every_n_pages` as a public parser option, and its measurement on Linux (B57);
- the timings name `key` → `step`;
- the D5 fix list: password preparation in `Source`, a version accessor, `dpdf_run_next`'s OK-with-error documented,
  the `sys.maxsize` range end, the C++ NUL path, one source constructor per form, the never-produced `CANCELLED` and
  Rust `Closed` removed, `dpdf_editor_open`'s booleans as a flags word, `source()` / `to_bytes()`.

Every API change must be in all four languages (U1), with conformance rows in the four runners where visible.

The owner's rules:
- **Fidelity (ledger L139, verbatim):** "The docling-pdf output must match that of docling-parse to the letter and
  the pixel, or explain very well why it differs. [...] None of the reference data must be _skipped or adjusted_
  to match changed docling-pdf behaviour or output." Only the owner accepts a difference (L143).
- **L70 (verbatim):** "The main principle is not to change things that don't need changing."
- **L42:** port, not bug hunt. **L188:** no new limits that docling-parse did not have, beyond the ones decided.

## Resources

- `docs/plans/LEDGER.md` is the source of truth. Read **L204–L210** (the owner's answers for part 1, the accepted
  output changes, the review per part, the part's result), and L184 (3), L188 (1) and (3), L190, L195 (1), (3), (6);
  backlog B32, B57, B74.
- `docs/plans/standalone-multilanguage-bindings.md`, section "Post-audit sequence": "Exit of every part" and
  "Part 1" (the table of changes and the tests that prove each).
- Reports in `docs/plans/review/`:
  - `step5c-part1-scoping.md` (the plan of the part; where it offers options, the ledger's answers win);
  - `step5c-part1-implementation-report.md` (its "Part 1 summary" first; then each agent's section and the "Gate");
  - `step5c-part1-b57-memory.md`.
- Commits: `git log --oneline c1ed750..20c7c19`. The implementation commits are listed in the report's summary
  (`bd21652` … `72bf8b6`, `9b2fe6d`, `68f7f2c`, `115dfeb`). `docs(plans)` and `docs(review)` commits are the ledger,
  the plan and the reports.

## What to check

1. **Correctness of each change**, against the plan's table and the owner's answers (L204, L205, L207). In particular:
   - the form guard: does it catch self, cycles and depth on every path that draws a form (page content, nested
     forms, annotation appearances, patterns if they recurse into forms)? Is the guard state per page and per thread,
     reset correctly, with no leak on the error path?
   - the axis box: computed after the page-boundary filter, not before (the scoping's risk), on every table that has
     an axis box (cells, images, widgets);
   - the caps: checked where the rows are made, default unchanged, the page fails with `OVER_LIMIT`;
   - the memory option: validated, passed through to the engine in every language, not dropped;
   - password preparation: the candidate order, the retry only after a wrong-password error, no change for ASCII or
     bytes passwords, no file that opened before stops opening;
   - the error classifier: every category mapped in all four languages, nothing left as "unknown" that has a category.
2. **The four languages agree** (U1): the same names, defaults, errors and behaviour in C, C++, Python and Rust;
   bindings, the Python stub and the Rust sys bindings match the header; the spec (`docs/api/spec.md`) describes
   what was built.
3. **Tests prove the claims:** each new test would fail if its change were removed; no test was weakened, skipped
   or had its expected data adjusted (L139).
4. **Output parity:** the only output changes are those L205 and L207 accept. Look for any other change in page
   output that the parity run could miss.
5. **Thread safety and memory safety** of the new code: the guard, the caps, the release counter, the password
   candidates in `Source` (shared across threads?), the Rust `Bytes` type's lifetime against the written buffer.
6. **Scope:** nothing outside part 1 changed; no new limits beyond the decided ones; nothing deleted without reason.
7. **The README** (L209): nothing in it is wrong after part 1.
8. **Privacy (L201):** no tracked file or commit message in the range contains local machine paths (home folders,
   `/private/…`, `/var/folders/…`), machine, VM or host names, private repository names or personal data.

## Known caveats (do not report these as findings unless you disagree with the reasoning)

- Accepted output changes (L205, L207): the axis box on `/Rotate` 90/180/270 pages; pages that crashed on form
  recursion now fail; form chains deeper than 32 fail (7.28.0 parsed them on Linux); error categories in place of
  "unknown", including `INTERNAL` for out-of-memory on every editor call; a non-UTF-8 text password refused when a
  C or C++ `Source` is made; the timings name `step`.
- The stack frame per nesting level was not measured, and the guard was not run on Linux or Windows (Mac only).
- The two failing pytest tests are the known environment-dependent launcher-cache tests in
  `test_unit_performance_report.py`.
- The report lists eight backlog candidates (summary, "All backlog candidates"). Say if you think one of them is
  introduced and must be fixed in part 1 rather than later. Candidate 2 (legacy `pdf_errors` categories) is planned
  for part 2's one Python editor; candidate 5 (the legacy password path outside `Source`) moves onto `Source` with
  the pypdf shim in part 2.
- The positional page numbers on Python editor calls are part 2, not part 1 (plan).
- CI has never run; the in-tree `build/` folder is incomplete and read by no test.
- Per L42, classify each finding as **introduced / pre-existing / upstream**. Only introduced, exit-blocking or
  critical findings are fixed now; the rest go to the backlog.

## Output

Give a verdict: APPROVE, APPROVE WITH CHANGES, or REQUEST CHANGES. Then list numbered findings. Each finding needs:
- a severity: P1 blocking, P2 should fix, or P3 minor;
- `file:line` evidence;
- the classification: introduced, pre-existing or upstream;
- a concrete fix.

Say what you ran. The review is written to `docs/plans/review/step5c-part1-external-review-codex.md` from your stdout.
