# Step 3a external review validation

Validates `step3a-external-review-codex.md` (Codex, **APPROVE WITH CHANGES**: three P2 findings and one remark on
`checks.yml`) against the code at `5d5468d`. Read-only: no change to the tree. Reproductions used a scratch copy of
`src/` (`/tmp/xval3a/`), compiled with the compile and link lines of the existing `/tmp/step3a3/build-native`
(macOS Release, Python off). Each build took about 18 s and each run about 4 s.

Summary: 4 items, **0 wrong, 0 blocking**. Findings 1 and 2 and the remark are legitimate-minor and finding 3 is
legitimate. All four are introduced by 3a. They are gaps in what the tests and the spec prove. None of them is a
defect in the finalization code, which transfers every field today.

## Finding 1: the reference cannot detect omitted transfers

**Claim checked: true, and the gap is wider than the review says.** `take_reference()`
(`tests/cpp/test_page_finalization.cpp:257-271`) calls `decoder->finalize()` and snapshots the resulting
`page_storage`. Both tested routes go through the same `finalize()`: the direct route at `:291`, and the engine
workers at `docling_threaded_renderer.h:179`. A field that `finalize()` drops is therefore missing from the reference
and from the result alike, so the two still compare equal. The coverage flags (`covered()`, `:160-197`) are the only
check that does not depend on the reference. They read instructions, images, marked content and widgets, but no word,
line or char cells, no hyperlinks, no page dimension and no page frame.

**Reproduction.** These are mutations of `pdf_decoder<PAGE>::finalize()` (`src/parse/pdf_decoders/page.h:1539-1569`)
in the scratch copy:

| Mutation | `page_finalization` result |
|---|---|
| M1: drop `word_cells` and `line_cells` moves | **passes**: "ok: 4 pages, every feature covered", exit 0 |
| M2: drop `page_cells` and `page_hyperlinks` moves | fails, but only indirectly: "do not cover: marked content", because marked content is derived from the char cells. Dropping hyperlinks alone would pass, since no slice page has a link annotation (pypdfium2: annotation subtypes `[]`, `[20=Widget]`, `[]`, `[]`). |

**Mitigation the review does not mention.** The Python build does detect a dropped transfer. Since 3a.2 the pybind
`PdfPageDecoder` is the `page_storage` (`app/pybind_parse.cpp:719-722`), so `test_regression_parse.py` and
`test_regression_threaded_parse.py` compare char, word and line cells, widgets and hyperlinks from the storage with
groundtruth on the whole corpus. `test_regression_threaded_parse.py:489` also asserts `len(word_cells) > 0`. The gap
therefore affects only the native, no-Python route. That route is the `checks.yml` native job, and from 3b on it is
the C ABI.

**Classification:** LEGITIMATE-MINOR. Introduced by 3a (3a.3 test). Not blocking. The review prompt asked whether the
test "would fail if finalization were incomplete", and the 3a.3 report says it would; for the tables, it would not.

**Recommendation: fix now in 3a** (test only, about 15 lines, no `src/` change). Before `finalize()`, take the same
table dump from the decoder that the test takes from the storage afterwards, and require the two to be equal. Both
types expose the same getters. Prototype (verified):

```cpp
template<typename page_like>
std::string tables(page_like& page)
{
  auto& instructions = page.get_instructions();
  return nlohmann::json{{"dimension", page.get_page_dimension().get()}, {"chars", page.get_char_cells().get()},
                        {"words", page.get_word_cells().get()}, {"lines", page.get_line_cells().get()},
                        {"shapes", page.get_page_shapes().get()}, {"images", page.get_page_images().get()},
                        {"widgets", page.get_page_widgets().get()}, {"links", page.get_page_hyperlinks().get()},
                        {"text", instructions.get_text_instructions().size()},
                        {"shape", instructions.get_shape_instructions().size()},
                        {"bitmap", instructions.get_bitmap_instructions().size()},
                        {"shading", instructions.get_shading_instructions().size()}}.dump();
}
// in take_reference():
const std::string before = tables(*decoder);
auto page = decoder->finalize();
require(tables(*page) == before, path.string() + ": finalize() did not transfer every table");
```

**Proof (already run on the prototype):** M1 now fails with "finalize() did not transfer every table", M2 fails with
the same message, and the unmutated tree passes (4 pages, every feature covered). This one check covers both routes,
because they share `finalize()`. Gaps that remain: `page_frame_*`, which `to_page_frame_point` in the snapshot
compares only against the storage, and hyperlink content, since no slice page has a link. I do not recommend adding
another page for links. Hyperlinks are plain values (coordinates and a URI string), so they carry no lifetime risk,
and the Python regression covers their transfer.

## Finding 2: the eager image is read before engine destruction

**Claim checked: true as a statement about the test; the risk it implies cannot arise.** `engine_route()`
(`test_page_finalization.cpp:309-315`) hashes `result.image_data` inside the scope in which the engine is still alive
and keeps only the digest. It compares the digest after destruction (`:368-369`). So the closure-audit row in
`step3a3-implementation-report.md:111` ("Proof: the engine route compares the eager image after the engine is
destroyed") overstates the proof: the bytes are read while the engine is alive.

Counter-evidence on the risk: `page_render_result::image_data` is an owning
`std::shared_ptr<std::vector<unsigned char>>` (`src/engine/docling_threaded_results.h:51`).
`renderer<BLEND2D>::get_canvas()` allocates a fresh vector and copies the pixels into it
(`src/render/blend2d_renderer.h:5269-5310`), so the canvas pool is never handed out. An owning `shared_ptr<vector>`
cannot borrow worker memory, short of a null-deleter `shared_ptr`, which nobody writes. The certification in the
report holds by the type. Only its stated proof is inaccurate.

**Classification:** LEGITIMATE-MINOR. Introduced by 3a: the test and the report wording. Not blocking.

**Recommendation: fix now in 3a, bundled with finding 1** (about 4 lines in the same file). In `engine_route()`, keep
`result.image_data` and `result.image_shape` in locals, and call `image_digest()` after the engine's scope closes.
Proof: the test passes. No bite is possible, because the type rules out the failure. If the host prefers not to touch
the test, the minimum is to correct the wording of report row 111. That would be the only alternative.

## Finding 3: native consumption is narrower than Python consumption

**Claim checked: true.** `consume_page()` (`app/run_scaling.cpp:726-753`) reads, for each word and line cell, the
8 rectangle coordinates, text, font key and name, rendering mode, direction and widget flag. For widgets and
hyperlinks it reads only the counts. The Python side reads more:
- `_to_widgets_from_decoder()` and `_to_hyperlinks_from_decoder()` (`docling_pdf/pdf_parser.py:697-745`) materialise
  each widget's rectangle, text, description, field name, type, flags and appearance state, and each hyperlink's
  rectangle and URI.
- `_clip_bbox_fields_from_decoder()` (`:605-616`) reads `has_clip_bbox` per cell, but takes the clip coordinates only
  when docling-core's `PdfTextCell` has a `clip_bbox` field. **In the pinned environment it does not**:
  `.venv` reports `'clip_bbox' in PdfTextCell.model_fields == False`. Today's replay therefore reads one boolean per
  cell, not four coordinates, so the clipping part of the finding is weaker than stated.

The frozen spec's "the same native data" (`docs/performance_benchmarks/python-binding-gate.md`, Consumption row) is
therefore incomplete for widgets and hyperlinks. In cost the gap is negligible: those are a few small reads on the
pages that have annotations, against the pydantic materialisation on the Python side. It cannot have moved the 3a.1
ratio in any measurable way.

**Classification:** LEGITIMATE. Introduced by 3a (3a.1 driver and spec). Not blocking: L46 makes the 3a.1 Python
numbers context only and gates nothing on them.

**Recommendation: later step, 5c.** L46 runs the Python-versus-C++ comparison only after 5b, with these drivers. By
then `get_segmented_page()` and docling-core are gone (5b), so Python's consumption will be redefined anyway, and the
spec has to be re-frozen against the new consumer. Fixing `consume_page()` now would only match a consumer that is
about to be deleted. The 5c brief should carry: "re-freeze the Consumption row against the post-5b Python consumer;
`consume_page()` reads every field it reads (widget and hyperlink fields, clip box if materialised)".

## Remark: `checks.yml` runners skip the new test

**Claim checked: true.** The Python 3.12 job runs `uv run pytest -v tests/test_unit_*.py`
(`.github/workflows/checks.yml:84`). `tests/conftest.py:48-75` skips the corpus download for selections made only of
`test_unit_*` files, and `tests/data/**` is gitignored. The following native step (`:85-93`) therefore runs
`page_finalization` without the data, and the test exits 77. ctest reports that as skipped, not failed, and
`--no-tests=error` does not catch it. The 3a.3 report discloses this (`step3a3-implementation-report.md:13`), but the
consequence is that the native closure proof never runs on a clean runner. The system-library job, which does
download the corpus, does not build the threaded tests.

**Classification:** LEGITIMATE-MINOR. Introduced by 3a (`52afe05`). Not blocking: CI has never run (Q16), and the
proof ran locally in three builds, ASan/UBSan included.

**Recommendation: later, with Q16** (record it among the CI exit parts that are pending Q16, as for 2e). Any fix is
unverifiable until CI runs, and the obvious one is costly: `ensure_test_data_downloaded()` fetches the whole dataset,
3.3 GB, for a 4-page test. When Q16 lifts, the smallest fix is a step before ctest that downloads only the four slice
pages (`snapshot_download(..., allow_patterns=[<the 4 paths>])`). It belongs in the same change that makes CI green.

## What the review missed (no bug hunt, L42)

- Finding 1 is wider than "word_cells". It covers char cells, the page dimension, hyperlinks and the page frame, and
  the Python regression corpus already guards every one of them except the page frame in the Python build.
  Reproduced above.
- No slice page has a hyperlink, so the closure test never exercises hyperlink storage. That carries no lifetime risk,
  for the reason given under finding 1, and needs no action.
- Nothing else. The review's other checks (driver structure, finalization paths, sanitizer workarounds,
  4b/4c/4e deferrals) were not re-audited, per L42.

## Fix-now list (for the host)

| # | Fix | Size | Proof |
|---|---|---|---|
| 1 | `test_page_finalization.cpp`: compare a decoder-side table dump taken before `finalize()` with the same dump from the storage | about 15 lines, test only | run the M1 and M2 mutations: the test must fail on both and pass unmutated (both already shown with the prototype); then ctest `page_finalization` in the normal and the no-Python build |
| 2 | Same file: digest the eager image after the engine is destroyed (or, minimum: correct the wording of `step3a3-implementation-report.md:111`) | about 4 lines | `page_finalization` passes |

Deferred: finding 3 goes to the **5c** brief (re-freeze the spec and `consume_page()`). The `checks.yml` corpus gap
goes to **Q16**. Nothing goes to the Post-v1 backlog, and nothing needs a user decision.
