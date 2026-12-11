# Step 5b external review: validation

Review: `step5b-external-review-codex.md` (Codex, APPROVE WITH CHANGES, 2 findings).
Prompt: `step5b-external-review-prompt.md`. Checked against the code at `70a3287`.
Scratch: `/tmp/step5b-fixup/`.

## Finding 1: render configuration errors become empty timing results

**Classification: LEGITIMATE-MINOR for `run_performance_analysis.py`; OVER-CAUTIOUS for
`run_performance_benchmarking.py`. Introduced (5b.5, `caa58af`). Fix now (L42 (a)) for the analysis script; no
change to the benchmark.**

The native refusal itself is not new: since 4b's fix-up (L77, `15a807a`) `dpdf_run_create` refuses a renderable
request with `keep_char_cells`, `create_word_cells` and `create_line_cells` all off (`INVALID_ARGUMENT`), because
the decoder then renders no text (upstream early return, #208). The legacy scripts ran that combination and timed
pages rendered without text, silently.

**Analysis script.** Reproduced: a render CSV from `font_01.pdf`, then
`run_performance_analysis.py CSV --nth 1 --backend docling-pdf` with all six cell switches false exits 0 and prints
"No timing data available." (`/tmp/step5b-fixup/analysis-before.log`). Cause: `analyze_pages_threaded` wraps load,
request and the whole `parser.run` in `except dp.Error`, so the refusal (raised by `run`) becomes empty rows, as does
any other run error. Legacy (`caa58af~1`): only `parser.load(filename, page_numbers=wanted)` was in the `try`, so a
load or page-selection failure gave empty rows, and a run failure raised from `iterate_results` (RuntimeError) and
stopped the script. A failed page gave an empty `Timings()` in both; that part is unchanged. Probe: the native
out-of-range page error is also an `InvalidArgumentError` raised by `run`, so the page check has to move next to the
load to keep the legacy behaviour.

**Benchmark script.** Reproduced: `--mode render` with all six cell switches false exits 1 with a traceback ending
`InvalidArgumentError: a renderable request keeps shapes, bitmaps and at least one cell table`
(`/tmp/step5b-fixup/bench-bad.log`). It already fails loudly with a clear native message; no empty result. A
separate pre-run validation would repeat the native check. No change.

**Not done (from the review's fix):** a separate validation step and a request for the user's acceptance. The
restriction is L77's (host decision, 4b); the scripts now report it instead of timing textless renders.

## Finding 2: Part B report misattributes the skip and collection changes

**Classification: LEGITIMATE-MINOR. Introduced (report `004c900`, §7). Docs only; fix now as a correction note.**

Checked: `step5b2-implementation-report.md` §2.7 M4 says 9 clip tests that were skipped now run and pass; they are
still collected, so they cannot be among the "deleted" tests. The collection change also nets in the 2 added
`test_unit_native_conformance.py` cases (`+2`; they pass: 1,043 passed in that file now) and the 5b.1 equality pair
(added in 5b.1, removed in Part B, net 0). The totals in the report are right; the explanation is not. Recomputed
from the report's own per-group counts:

- Baseline tests deleted: 98 (G1 30, G2 51, 5b.2 16, alias 1). Added and kept: 2. Net −96.
- Skips 18 → 13: −9 clip cases now passing, −5 skipped tests among the deleted (inferred), +9 jsonschema skips.
- Passed 2,467 → 2,377: −93 deleted passes, +9 clip, −9 jsonschema, +2 conformance, +1 B55.

Fix: a short correction note in the Part B report's §7; the original text stays.

## Summary

| # | Finding | Classification | Origin | Action |
|---|---|---|---|---|
| 1a | Analysis script turns option and run errors into empty rows | LEGITIMATE-MINOR | introduced (`caa58af`) | fix now |
| 1b | Benchmark should pre-validate the render combination | OVER-CAUTIOUS | (L77 contract) | none |
| 2 | Part B report's skip and collection attribution | LEGITIMATE-MINOR | introduced (`004c900`) | correction note |

Nothing goes to the backlog.

## Fix-up applied

Commits (as the user, signed off): `f59c5cf` analysis fix, its test and the Part B report
correction note; `c002716` L182 P1 and P4.

- **Finding 1 (analysis).** `analyze_pages_threaded` catches `dp.Error` only around the load, and treats pages
  outside `page_count` as the legacy load did (empty rows). Request and run errors propagate. New test
  `test_unit_performance_runtime.py::test_analysis_replay_raises_refused_options_and_keeps_load_failures` (fails
  before the fix, passes after). Sample run, all cell switches off: exit 1 with the native
  `InvalidArgumentError` (`/tmp/step5b-fixup/analysis-after.log`); with defaults, exit 0 with `render_page`
  timings.
- **Finding 2.** Correction note added to `step5b-partB-implementation-report.md` §7; the original text stays.
- **L182 P1.** `local_build.py` passes only `Python_EXECUTABLE`; `refresh_performance_benchmarks.sh` checks only
  `Python_EXECUTABLE` (rest of the check unchanged); the test's cache model uses that name.
- **L182 P4.** Comments only: `app/run_scaling.cpp` (release setting vs the replay, B57), the replay's two
  `enforce_same_font` comments, `src/capi/docling_pdf.cpp` (pybind reference dropped). Left: the replay's
  `--help` epilog (fixed in the follow-up below).
- **Host follow-up (L42 (a)).** The replay's `--help` epilog no longer says `enforce_same_font=True` (text only).

**Tests.** `tests/test_unit_performance_{report,runtime,docs,memory}.py`: 182 passed, 2 failed. The 2 are the known
launcher-cache pair (`[compatible-…]`, `[after-sync-…]`), which fail the same way at `70a3287` (checked on an
archive of HEAD); they now name `Python_EXECUTABLE`. Benchmark sample with all cell switches off: exit 1, native
message, unchanged. Compile check: fresh configure in `/tmp/step5b-fixup/build`, `run_scaling.exe` and
`docling_pdf` built, no warnings in the changed files. `pre-commit run --all-files`: all hooks pass (one ruff
reformat of the new test on the first run, before any commit; rerun clean). No full suite (L40).
