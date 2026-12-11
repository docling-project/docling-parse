# Step 1b external review prompt

You are an independent reviewer of **step 1b (removal of the non-threaded facade)** in the git repository at
`<repo>`. It is a docling-parse fork being turned into docling-pdf, a
standalone native PDF library. You did not write this change. Judge it on the evidence; trust neither the
implementers' reports nor this prompt.

**You are read-only.** Do not modify, create or delete any file, and do not build or run tests: the sandbox does
not allow writes. Use `git show`, `git diff`, `git grep`, `git ls-files` and file reads. Print your review to
stdout.

## Resources
- `docs/plans/LEDGER.md`: the source of truth. Relevant: L4, R2 and R5 (Open questions section), **L17** (1b
  split into 1b.1 "move callers" and 1b.2 "delete"), **L18** (H1–H3), the step 1b row.
- `docs/plans/standalone-multilanguage-bindings.md`: **§12.2** (1b scope; line numbers are from `ef21581`),
  §12.3 (what stays until later steps), §14 intro (migration rule) and §14 "1b" (exit).
- The change, in two ranges: **1b.1 = `git diff 24de063..ec0dc89`** and **1b.2 = `git diff 00c662d..7eeb102`**.
  `00c662d` is a ledger-only commit by the host.
- Reports: `docs/plans/review/step1b1-implementation-report.md` and
  `docs/plans/review/step1b2-implementation-report.md` (commands, baseline vs final counts, writer equivalence
  proof, deleted-test accounting, deviations).

## What to check
1. **Completeness:** everything §12.2 and L18 list is done. The facade (`DoclingPdfParser`, `PdfDocument`, the
   native `pdf_parser` binding, `src/pybind/docling_parser.h`, the random-access decoder cache with its
   `do_thread_safe = false` branch and the duplicated `get_meta_xml`/`get_table_of_contents`), its tests,
   `visualize.py`, `docs/visualisations/` and their README sections are gone. No live caller is left.
2. **Kept:** `get_thread_safe_page_buffer`, `make_thread_safe_page_decoder`, `has_tasks`/`get_task`,
   `USE_SYSTEM_DEPS`, and the §12.3 items for later steps.
3. **Test integrity (most important):** in 1b.1, were the ported tests' assertions kept in meaning, with none
   weakened, dropped or made vacuous? Spot-check the riskiest ports. In 1b.2, is every deleted test ID really a
   facade test with a threaded counterpart or a deleted capability (report §7 of 1b.1, L18 H1)? Is the
   1308 → 1281 accounting consistent with the diff?
4. **Groundtruth writer (R2):** the writer in `tests/test_regression_parse.py` now runs on the threaded parser
   and writes the same format. The truth and dataset are unchanged. The parity gate
   `tests/test_regression_threaded_parse.py` is intact.
5. **Native changes:** the decoder-cache removal in `src/parse/pdf_decoders/document.h` leaves the thread-safe
   path unchanged. The two ported C++ probes are correct. Nothing in the `pybind_parse.cpp` removal leaves
   dangling declarations or registrations.
6. **Dangling references:** build files, packaging, scripts, docs and CI that still refer to removed symbols,
   files or the `visualize` entry point.

## Known caveats (do not re-report unless you think they are wrong)
- 2 environment-dependent test failures (`test_unit_performance_report` cache-path cases) exist at the
  baseline.
- `do_thread_safe` is now a no-op flag; it is removed in step 4a (§12.3).
- The `.json.gz` gzip header byte differs under CPython 3.15 (L18 H3); content is identical.
- `test_annotations_match_groundtruth` now skips: the dataset has no annotations truth (L18 H2).
- Commit trailer order is decided (L15). Do not report it.
- Verified only on macOS arm64. Not run: Linux, Windows, CI, TSan, mypy.
- Minimal scope is a project directive: do not propose extra work "just in case". Do flag missing correctness
  or safety. The implementers flagged, for your judgment: the README "Use the CLI" block documents a
  `docling-parse` entry point removed in `eed5080`; the `decode_document`/`decode_page` timing keys have no
  producer now (check whether anything still reads them).

## Output format
1. Verdict: APPROVE, APPROVE WITH CHANGES or REJECT.
2. Numbered findings with severity (blocking / should-fix / minor), `file:line` evidence and a concrete fix.
3. What you checked and found correct, briefly.
4. What you could not check.
