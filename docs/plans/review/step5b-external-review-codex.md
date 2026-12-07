**APPROVE WITH CHANGES**

The removal is consistent with the approved scope. I found no P1 library or binding blocker. Two introduced issues remain.

1. **P2 should fix — Render configuration errors become empty timing results. Classification: introduced.**

   Evidence: [run_performance_analysis.py:420](<repo>/scripts/benchmarking/run_performance_analysis.py:420), particularly the `except dp.Error` at line 433; [run_performance_benchmarking.py:1002](<repo>/scripts/benchmarking/run_performance_benchmarking.py:1002).

   Rendering forces shapes and bitmaps on, but does not handle the native requirement to compute at least one text-cell kind. With all text-cell kinds disabled, I reproduced:
   
   - The benchmark raises `InvalidArgumentError: a renderable request keeps shapes, bitmaps and at least one cell table`.
   - The analysis script catches that same error and returns `PageTimings(..., timings={})` for a readable PDF. Its enlarged exception handler also hides native run failures.

   **Fix:** validate this render-option combination before running, report the native restriction clearly, and record it for the user’s acceptance. Restrict the analysis fallback to expected load/page-selection failures; propagate configuration and fatal run errors. Add a small check that invalid render options cannot produce empty timing rows.

2. **P3 minor — The full-suite pass/skip reconciliation misclassifies tests that now run. Classification: introduced.**

   Evidence: [step5b-partB-implementation-report.md:193](<repo>/docs/plans/review/step5b-partB-implementation-report.md:193).

   The report attributes all 14 disappearing skips to deleted tests and calls the collection reduction “96 deleted” tests. However, nine clip cases changed from skipped to passed, as correctly documented in [step5b2-implementation-report.md:153](<repo>/docs/plans/review/step5b2-implementation-report.md:153). The collection change also includes newly added conformance cases. The headline totals reconcile, but this explanation does not establish which coverage disappeared.

   **Fix:** separate deletions, additions, skip-to-pass transitions, the temporary jsonschema skips, and B55’s outcome change. Keep the reported totals; correct their attribution.

The sampled ports preserve their assertions as follows:

| Group | Sample checked against legacy code | Result |
|---|---|---|
| G3 | Inline separator regression | Same PDF, two masks, widths `[509, 1992]`, and unchanged pixel thresholds. |
| G3 | Outline tests | Titles, nesting, pages, points and rotated sizes retained; removed wrapper assertions match accepted D7. |
| G4 | Cell contraction | Same documents and expected text; fake-bold counts remain 670 characters, 112 words and 12 lines. |
| G4 | Shape-frame and clipping tests | Same rotations, coordinates, tolerances and expected words. Nine clip cases now execute. |
| G5 | RunLength images and built-in encoding | Exact decoded-byte assertions, glyph values, geometry and coverage thresholds retained. |
| G6 | Structure tree/class maps | Attributes, references, ordering and boxes retained. Resolver removals match A-D1. |
| G6 | Signed forms and cloning | Replacements and removed dump assertions stay within L160/L161/L165. |
| G7 | Editor logging | Native logging assertion matches accepted A-D2; independently reproduced. |

I found no additional assertion weakening in this sample. The render instruction and bitmap comparators retain their comparison rules.

Other checks:

- `release_native_memory_every_n_pages`, `maybe_release_native_memory` and `native_memory.h` are unchanged; `do_thread_safe` is gone.
- Dependency/import searches found no prohibited active legacy use. Pydantic remains test-only.
- Packaging and workflow edits contain no remaining dependency on deleted targets or test files, apart from the already acknowledged L182 fix-up.
- `structure_tree` follows the existing ownership/accessor patterns in C, C++, Python and Rust. The private render entry stays outside the public header, spec and Rust bindings.
- README, test documentation and historical benchmark markings are consistent with the removal. No additional over-engineering finding.

What I ran:

- Targeted pytest runs with bytecode disabled, plugin autoload disabled, `-s` and `-p no:cacheprovider`: **126 passed**, with corpus/reference-writing tests excluded.
- Read-only comparisons of instructions, bitmap artifacts and full-page images for `font_01.pdf`, `annots_01.pdf` and the inline-mask document: all passed; full-page pixel error was **zero**.
- In-memory probes of benchmark parse/render, both replay backends, analysis error handling, quality/inspection pixel equality, logging preservation and warm-up call count.
- Inspection of the existing wheel, whose Python sources match the checkout: only Pillow required, no legacy parser paths. Its installed environment parsed and rendered successfully without docling-core, pydantic or pybind11.
- Commit/diff review, gate searches and `git diff --check`. No files were changed.

Not rerun: the full suite, clean builds, sanitizers, CI, MSVC/RHEL or the deleted legacy corpus harness. Whole-corpus parity still relies on the recorded implementation runs.