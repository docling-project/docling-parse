# Validation: the last upstream port's external review

Review: `last-upstream-port-external-review-codex.md` (Codex, **APPROVE**, one MINOR finding).
Range: `15e69fd..bf38b34` (`8f3ceef` pin, `3e57a22` #518, `493f7c2` #519, `e36b2e8` #521 tests, `bf38b34` report).
Classes: LEGITIMATE / LEGITIMATE-MINOR / OVERENGINEERED / WRONG / NOISE. Origins: introduced / pre-existing /
upstream (L42).

## Summary

| # | Finding | Class | Origin | Fix now? |
|---|---|---|---|---|
| 1 | The scoping report says the instruction-based shape queries follow #519 | LEGITIMATE-MINOR | **introduced** (Codex said pre-existing) | yes, doc only: done |
| O1 | Shapes table and the instruction-based shape queries now disagree on off-page shapes | observation | introduced in effect (upstream's fix meets docling-pdf's own queries) | no: backlog candidate for the host |

No code finding. Nothing is exit-blocking or critical.

## Finding 1: the scoping report's impact statement

**Claim (Codex):** `last-upstream-port-scoping.md:167` says `shape_lines`, `connected_shape_bounds` and
`intersects(…, SHAPES)` read the sanitized `page_shapes`; they read independent shape instructions.

**Check against the code:**

- `src/parse/pdf_decoders/page_storage.h:35` is only the `page_shapes` getter. The only readers of `page_shapes`
  (`git grep get_page_shapes`) are the shapes table (`src/capi/docling_pdf.cpp:2119`) and its bounds columns
  (`:2482`).
- `intersects(…, SHAPES)` (`page_storage.h:362`), `shape_lines` (`:444`) and `connected_shape_bounds` (`:528`) all
  loop over `instructions.get_shape_instructions()`. Those are added in `src/parse/pdf_states/shape.h:1047` (and the
  annotation appearances, `src/parse/pdf_decoders/page.h:1416–1434`), a separate copy of each subpath. The shape
  sanitizer in `src/parse/page_item_sanitators/page_dimension.h:241` takes only `page_item<PAGE_SHAPES>&` and never
  touches the instructions.

So the three queries do not change with #519; only the table and its bounds do. **LEGITIMATE-MINOR.**

**Origin: introduced, not pre-existing.** The scoping report was written in this step (L302), so its mistake comes
from this step. It has no effect on code, tests or references. The same claim was also in the scoping report's API
table (`:208`). It is **not** in the implementation report and **not** in ledger rows L302 or L306.

**Fixed (doc only):** the scoping report's paragraph (§1, #519) and its API table row now say that only the shapes
table and its bounds follow the change and the three instruction-based queries do not, with a note that points to
this file.

## Observation O1: two views of the shapes after #519

Before #519 the shapes table and the instruction-based queries both kept off-page shapes. After it the table drops a
shape whose bounding box is outside the page boundary, while `shape_lines`, `connected_shape_bounds` and
`intersects(…, SHAPES)` still see it (Codex's probe: a stroke above the crop box is gone from the table but its line
is still found). The queries' output is unchanged against the pre-port build, upstream has no such queries, and the
table now equals upstream's references (Q130), so fidelity holds. Whether the queries should also skip off-page
geometry is a docling-pdf design question, not part of the port (L42). **Backlog candidate**; the host decides
whether to record it.

## Independent pass over `15e69fd..bf38b34` (nothing Codex missed)

- **#519 code** (`493f7c2`): the added and removed lines in `src/` are byte-identical to upstream `60a43e4`
  (compared with `diff` of the two commits' `+`/`-` lines). Nothing else reads `page_shapes` by index together with
  the instructions, so dropping shapes cannot misalign another view.
- **#518 code** (`3e57a22`): the same as upstream `06c9034` except `near` → `close_enough` on its two lines (L294);
  `near` does not appear in `cells.h`.
- **Tests:** `tests/test_unit_rtl_line_runs.py` and `tests/test_unit_off_page_shapes.py` differ from upstream only in
  the loader (docling-pdf's `parse_results`, `dp.CellKind`, `dp.PageBoundary`, `page.shapes().x()/.y()` instead of
  `DoclingPdfParser` and `shape.points`); inputs and assertions are upstream's. The #521 diff of
  `tests/test_unit_load_failure_reason.py` adds exactly upstream's cases (wrong password `wröng`, the three
  algorithms with `pässwörd`, the damaged file with and without a password) on `dp.Parser`.
- **Pin:** `tests/constants.py:4` is `f6556eca…`, the same value as upstream `60a43e4`; no other tracked file outside
  `docs/` names a dataset revision.
- **Targeted run** (the fresh gate build in `/tmp/lastport/gate`, brought up to date incrementally, nothing to
  rebuild; package copy with `--import-mode=append`): the three ported test files **21 passed**. On the pre-port
  in-tree build the same files give 4 failed, 17 passed, so the #518 and #519 tests do test the change.

## What to do

- Now: nothing beyond the doc fix above.
- Backlog (host's call): O1.
