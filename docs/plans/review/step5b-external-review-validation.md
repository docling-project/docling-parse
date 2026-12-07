# Step 5b external review: validation

Review: `step5b-external-review-codex.md` (Codex, APPROVE WITH CHANGES, 2 findings).
Prompt: `step5b-external-review-prompt.md`. Checked against the code at `dcbbb51`.
Scratch: `/tmp/step5b-fixup/`.

## Finding 1: render configuration errors become empty timing results

**Classification: LEGITIMATE-MINOR for `run_performance_analysis.py`; OVER-CAUTIOUS for
`run_performance_benchmarking.py`. Introduced (5b.5, `32b45ea`). Fix now (L42 (a)) for the analysis script; no
change to the benchmark.**

The native refusal itself is not new: since 4b's fix-up (L77, `4c2f7f3`) `dpdf_run_create` refuses a renderable
request with `keep_char_cells`, `create_word_cells` and `create_line_cells` all off (`INVALID_ARGUMENT`), because
the decoder then renders no text (upstream early return, #208). The legacy scripts ran that combination and timed
pages rendered without text, silently.

**Analysis script.** Reproduced: a render CSV from `font_01.pdf`, then
`run_performance_analysis.py CSV --nth 1 --backend docling-pdf` with all six cell switches false exits 0 and prints
"No timing data available." (`/tmp/step5b-fixup/analysis-before.log`). Cause: `analyze_pages_threaded` wraps load,
request and the whole `parser.run` in `except dp.Error`, so the refusal (raised by `run`) becomes empty rows, as does
any other run error. Legacy (`32b45ea~1`): only `parser.load(filename, page_numbers=wanted)` was in the `try`, so a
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

**Classification: LEGITIMATE-MINOR. Introduced (report `e4e01fb`, §7). Docs only; fix now as a correction note.**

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
| 1a | Analysis script turns option and run errors into empty rows | LEGITIMATE-MINOR | introduced (`32b45ea`) | fix now |
| 1b | Benchmark should pre-validate the render combination | OVER-CAUTIOUS | (L77 contract) | none |
| 2 | Part B report's skip and collection attribution | LEGITIMATE-MINOR | introduced (`e4e01fb`) | correction note |

Nothing goes to the backlog.
