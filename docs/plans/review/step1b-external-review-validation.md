# Step 1b external review: validation

Validates `step1b-external-review-codex.md` (Codex, GPT 6.1 Sol) and `step1b-external-review-opencode.md`
(opencode, GLM 5.3) against the code at `b06cc78` (1b.1 = `24de063..ec0dc89`, 1b.2 = `00c662d..7eeb102`).
Every claim below was checked with `git show`/`git grep`/`git diff`; no file other than this one was changed, and
nothing was built or run.

**Verdict: APPROVE after a two-item fix-up round** (one test helper, one doc line). Both reviewers approve with
changes; neither has a blocking finding, and none survives as blocking.

## 1. Findings

| ID | Source | Claim | Classification | Evidence | Now / later | Fix |
|---|---|---|---|---|---|---|
| C1 | Codex (should-fix) | `_pages_of_two_loads` derives the expected page range from the number of results received, so an empty or prefix result set passes; `test_load_from_bytesio_lazy` passes when both loads give nothing. | **LEGITIMATE**, introduced by 1b.1 | `tests/test_regression_parse.py:858`: `assert sorted(pages[key]) == list(range(1, len(pages[key]) + 1))`. Lazy: `{} == {}`, `0 == 0` and `[] == []` all pass. Eager (`:895-896`, `len > 0`) and two-distinct (`:835`, `len != len`) reject empty but accept a missing tail. The old facade versions (`24de063:tests/test_regression_parse.py:831-929`) compared `number_of_pages()` (the native count) and filled `_pages` with `load_all_pages()`, which walks `range(1, number_of_pages() + 1)` (`24de063:docling_parse/pdf_parser.py:1282-1287`). A dropped page could not pass there. The port changed "native count equal" into "result count equal", which weakens it. Every other 1b.1 port of the same pattern checks against the loaded count (`test_regression_locale_safety.py` via `loaded_page_count`, the writer via `parser.page_count(key)`, `:638`), so this helper is the only outlier. | **Now** | `tests/test_regression_parse.py:851-858`: after `keys = [...]`, add `counts = {key: parser.page_count(key) for key in keys}` (before `unload_all`), and change `:858` to `assert sorted(pages[key]) == list(range(1, counts[key] + 1))`. Keep the callers' comparisons. Run `tests/test_regression_parse.py -k "two_distinct or bytesio"`. |
| C2 | Codex (minor) | README "Use the CLI" documents a `docling-parse` entry point no packaging declaration registers. | **LEGITIMATE-MINOR**, pre-existing | `README.md:147-158`. `eed5080` removed `[tool.poetry.scripts] docling-parse = "docling_parse.run:main"`; `1fccb29` deleted `docling_parse/run.py`; the block was at `24de063:README.md:246`, so it predates 1b. It is not a facade example (§12.2), so it is outside 1b's scope. | Later: **2a** (README is in 2a's scope) | Delete `README.md:147-158` ("Use the CLI" and its code block). |
| C3 | Codex (checked) | `decode_document` is still a hierarchy parent read by `run_scaling`; `PREFIX_DECODE_PAGE` has no producer and no reader; the `"decode_page"` timer still has a producer. | Correct (no finding) | Parent: `src/parse/utils/pdf_timings.h:682-684`, shown by `format_tree_table` (`:817`) from `app/run_scaling.cpp:624`. `decode_page` is produced at `src/parse/pdf_decoders/page.h:1003`. The only producers of `KEY_DECODE_DOCUMENT`/`PREFIX_DECODE_PAGE` were in the deleted cache (`00c662d:src/parse/pdf_decoders/document.h:575,589,691`). | — | — |
| C4 | Codex (checked) | 27 IDs deleted, 1 added: 1324 → 1298 collected, 1308 − 27 + 1 − 1 = 1281 passed. | Correct | Arithmetic holds: 1308+2+14 = 1324, 1281+2+15 = 1298. Opencode agrees. | — | — |
| O1 | opencode (should-fix) | `tests/README.md:250` still calls `test_regression_parse.py` the "single-threaded parser" regression. 1b made that false. | **LEGITIMATE-MINOR**, introduced by 1b | `tests/README.md:250-251`. The writer runs on `DoclingThreadedPdfParser` since `22d2abc`, and 1b.2 deleted the single-threaded parser. It was accurate at `24de063`. It is a one-line fix, like 1a's `6b333a4`. Codex missed it. | **Now** | `tests/README.md:250`: replace "single-threaded parser." with "groundtruth writer and regression, on the threaded parser." Keep the second line. |
| O2 | opencode (checked) | "Every removed assertion either has a same-meaning counterpart or lives in a test 1b.2 deletes." | **WRONG** in one place | Counter-evidence is C1: `assert pdf_doc_bytesio.number_of_pages() == pdf_doc_path.number_of_pages()` and `pdf_doc_case1.number_of_pages() != pdf_doc_case2.number_of_pages()` became `len(...)` comparisons over results received. The rest of the claim holds for the ports I sampled (locale safety, unicode paths, outline, writer). | — | Covered by C1. |
| O3 | opencode (checked) | The 1b.1 report's `scripts/tools/` path prefix is a citation slip. | **WRONG** (harmless) | The report's only `scripts/tools/` citation (`step1b1-implementation-report.md:29`) is `update_performance_docs.py`, and that file is in `scripts/tools/`. The `--only-threaded` users it lists (D6) are cited without a prefix and are in `scripts/benchmarking/`. | — | — |
| O4 | opencode (checked) | The timing keys are inert vocabulary and "correctly left for 4b". | Correct on substance; the step is imprecise | Python side: the import-only re-exports at `docling_parse/pdf_parser.py:54,75`, bound at `app/pybind_parse.cpp:811,817`. No reader exists. §12.3/§14 name no step for them. The Python constants go with the pybind11 module in **5b**, and the native vocabulary is redone with `Page::timings()` in **4b** (§12.4). | — | — |
| O5 | opencode (checked) | No native reader of `do_thread_safe` is left. `test_stream_state_lifetimes.cpp:132` sets it on a `pdf_decoder<STREAM>` config that never read it. | Correct | `git grep do_thread_safe` finds only writers, the config field (`src/parse/config.h:92,256`) and bindings. | — | — |
| O6 | opencode (checked) | Writer body byte-identical to `22d2abc`. Manifest hash `5c0e2098…` over 8111 files. Parity gate intact. | Plausible, not re-verified | I read the writer (`tests/test_regression_parse.py:620-720`). It drives pages from `parser.page_count(key)`, so a missing result is a failure row (`:664-665`). I did not recompute the hashes. Codex reports the same counts and manifest. | — | — |

Citation drift is noise: opencode cites `test_unit_pdf_editor.py:2495` (correct) where the report says `:2493`
(the import line). Both are right about different lines.

**Agreement and contradiction.** Both reviewers say the README CLI block is pre-existing and goes in 2a. Both find
the timing keys have no consumer, and both confirm the accounting, writer and manifest. They contradict each other
on test integrity: Codex finds C1 and opencode states that no assertion was weakened (O2). Codex is right. Opencode
alone finds O1.

## 2. The three implementer-flagged items

1. **README "Use the CLI" block.** Pre-existing doc rot, outside §12.2. Fix it in 2a's README pass (C2). It is not a
   1b fix-up.
2. **`decode_document`/`decode_page` timing keys.** Nothing reads `PREFIX_DECODE_PAGE` or the measured value of
   `KEY_DECODE_DOCUMENT`. `decode_document` is still the structural parent of `decode_page` and
   `decode_document_components` in `format_tree_table`, which `run_scaling` prints, so it is not dead and must stay.
   Removing `TIMING_PREFIX_DECODE_PAGE`/`TIMING_KEY_DECODE_DOCUMENT` now would change the public Python module for no
   correctness gain. **No action.** They go with the pybind11 module in 5b.
3. **`do_thread_safe` a no-op until 4a.** This is acceptable. No surviving caller changes behavior: the threaded
   base already forced the flag to `true` (`src/pybind/docling_threaded_base.h:222`), `run_scaling` sets `true`
   (`app/run_scaling.cpp:317,1331`), and only the deleted facade honored `false`. The stale comment at
   `src/parse/config.h:92` goes with the field in 4a (§12.3). **No action.**

## 3. Codex should-fix (C1): introduced or carried over?

1b.1 **introduced** it. The facade tests compared native page counts and loaded pages by walking that count, so a
dropped page could not pass. The threaded port compares counts of received results. In practice the risk is low:
failed pages still raise in `get_page()` (`docling_parse/pdf_parser.py:1062-1066`), and
`test_regression_threaded_parse.py:283,302,321` assert `count == page_count` for the threaded parser in general.
**Still fix it now.** Test integrity is 1b's primary review criterion, the port weakened an assertion it should
have kept, and the fix is two lines in the pattern the rest of the port already uses.

## 4. Consolidated fix-up list (1b fix-up round)

1. `tests/test_regression_parse.py:851-858`: capture `parser.page_count(key)` per key after loading, and assert
   `sorted(pages[key]) == list(range(1, counts[key] + 1))` (C1). Run `tests/test_regression_parse.py -k
   "two_distinct or bytesio"`, then the unit suite.
2. `tests/README.md:250`: "single-threaded parser." becomes "groundtruth writer and regression, on the threaded
   parser." (O1).

Record in the ledger for later: **2a** deletes `README.md:147-158` (C2). The dead timing constants go with the
pybind11 module in **5b** (O4).

## 5. User decisions

None required. Every item is a host-level call that follows from L4/L17/L18 and the minimal-scope directive.
