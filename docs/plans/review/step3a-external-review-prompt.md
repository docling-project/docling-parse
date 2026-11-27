# Step 3a external review prompt (baseline and Page finalization, parser path)

You are an independent reviewer of one step of the docling-pdf refactoring. Repo root:
`<repo>` (`main`). Work **read-only**: modify, create or delete no file; no
builds in the tree; no commits; no network actions beyond reading documentation. Print your review to stdout only.

## Context
- `docs/plans/LEDGER.md`: **L43–L48** (go, decisions, no performance gates, measure Python vs C++ only after 5b,
  3a.2/3a.3 open items), L40 (verification proportional to the claim), **L42 (port, not bug hunt)**, the step log row
  "3a", and the Post-v1 backlog (B1–B6).
- `docs/plans/standalone-multilanguage-bindings.md` §4 `Page`, §5, **§8**, **§14 "3a"** with its migration rule,
  §15.2 (its thresholds are superseded by L45/L46).
- The implementation: `git log --oneline 61cba1d..77bb6b1`, `git diff 61cba1d..77bb6b1 -- . ':!docs/plans'`.
  3a.1 `1a41f36..e97a734`, 3a.2 `f9b0a9e..cf77a77`, 3a.3 `c44269f..ecc7598`.
- Reports: `docs/plans/review/step3a-scoping.md`, `step3a1-implementation-report.md`,
  `step3a2-implementation-report.md`, `step3a3-implementation-report.md` (all under `docs/plans/review/`).

## Check
1. **Like-for-like drivers (L44 A2)** (`app/run_scaling.cpp`, `scripts/benchmarking/`, the frozen spec
   `docs/performance_benchmarks/python-binding-gate.md`): do the C++ driver and the Python replay really do the same
   work (documents, order, structure, in-memory loading, threads, queue bound, memory release, timer scope, consumed
   content)? Can the compiler drop the C++ reads? Was the spec committed before the runs, and are the published
   numbers traceable to that commit? Did `run_scaling` lose anything a remaining caller needs?
2. **Page finalization (3a.2)** (`src/parse/pdf_decoders/page_storage.h`, `pdf_decoder<PAGE>::finalize()`, the
   engine workers in `src/engine/`, the pybind binding): is everything a finished page reads moved into storage,
   and is the decoder, its QPDF, buffer and resources really destroyed before publishing, on every path (page
   error, eager render failure, cancellation, the 2c fatal path)? Any remaining reference, pointer, `string_view`
   or lambda capture into destroyed state? Is the Python result contract (`PageParseResult`, `get_page_shapes()`)
   unchanged (migration rule)? Are the removed duplicate copies really dead? Is the removal of the empty
   destructors (and the `static_assert`) correct, with no behaviour change?
3. **Closure proof (3a.3)** (`tests/cpp/` `page_finalization` test, ctest and `checks.yml` wiring): does the test
   prove plan §8 item 5 for the parser path (decode → finalize → destroy everything else → render and query),
   and would it fail if finalization were incomplete? Are the three sanitizer workarounds (L48) narrow enough that
   they cannot hide a defect in our code? Is the closure-audit table in the 3a.3 report accurate (certified vs
   deferred to 4b/4c/4e)? Should 3a add a sanitizer CI job, or is the local run enough while CI never runs (Q16)?
4. **Results equal today's** on the regression corpus (exit): do the reports' test runs support it?
5. **Scope (L42, L44 B8)**: anything 3a added that the plan does not need, or anything the 3a exit needs that is
   missing.

## Caveats known to the host
- The Python numbers in 3a.1 measure the legacy docling-core path; they are context only (L46). Do not review
  performance thresholds; there are none (L45).
- Retained memory per page fell 25%; the rest is mostly render input kept on purpose (L47; decided in 4c).
- The new `run_scaling` and the 3a.2 engine change were built only on macOS and in the arm64 Linux sanitizer
  container, not on Windows (the next Windows build is 3c).
- Classify each finding as introduced by 3a / pre-existing / upstream, and as blocking or not.

## Output
A verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES), then findings ordered by severity, each with file:line,
evidence, the classification above, and a concrete fix. Keep it concise. The host writes your stdout to
`docs/plans/review/step3a-external-review-codex.md`.
