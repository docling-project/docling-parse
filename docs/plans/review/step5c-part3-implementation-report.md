# Step 5c part 3 — implementation report

**Scope:** `review/step5c-part3-scoping.md` §8, adapted by L232 (agent 1 split into 1a and 1b; 3a beside 1a). Each
agent adds its section and a hand-over; the gate agent adds the part's summary.

## Agent 1a — the public API for `run_scaling` (Q79, L231 (1))

### Commits

| Commit | Content |
|---|---|
| `e23cbea` `feat(api)` | the two per-page timing steps `make_page_decoder` and `page_total`; the `timing_sum` verb and four rows in the four runners; the editor parity test and `run_performance_analysis.py` leave the two steps out |
| (this commit) `feat(api)` | the `glyph_bbox_cache_capacity` render option in four languages; four rows; this report |

### The API added

**Timing steps** (spec §8.6). A parser page's `TIMINGS` has two more steps, the values the worker already measured
in its task struct (`docling_threaded_results.h`, `run_scaling`'s `make_page_decoder_s` and `total_s`):

- `make_page_decoder`: making the page's decoder (the one-page copy of the document).
- `page_total`: the worker's whole time on the page, from making its decoder to the end of its eager render.

Names: the existing steps are the run_scaling fields without `_s` (`decode_page_s` is `decode_page`), and
`<thing>_total` is the existing pattern for a whole (`decode_fonts_total`, `do_image_total`); a bare `total` would
read like the table's sum. The engine adds them with `add_timing` after the eager render
(`src/engine/docling_threaded_parser.h`); the keys are `pdf_timings::KEY_MAKE_PAGE_DECODER` / `KEY_PAGE_TOTAL`, kept
out of the static key set and the key tree, so `run_scaling`'s detail filter (`is_static_key`) does not pick them up.

**What the engine guarantees** (checked before asserting it): every top-level step runs one after another inside
the `page_total` interval, on the same steady clock (`utils::timer` and the worker both use `steady_clock`), and none
nests in another (`create_line_cells` does not call `create_word_cells`; the renderer's timings have no
`render_page` of their own). So `page_total >= make_page_decoder + decode_page + create_word_cells +
create_line_cells + render_page`; the rows allow 1e-9 s for the rounding of the summed doubles. An editor page has
neither step (it decodes the document's own page, no page decoder); a caller-side render adds nothing.

**Render option `glyph_bbox_cache_capacity`** (spec §7): the most glyph boxes the render's glyph-box cache keeps,
default 65,536 (the library's default, `src/render/config.h`), so default output does not change; 0: no cache;
`< 0` refused (`INVALID_ARGUMENT`, the other setters' convention). No upper bound (L188): the cache reserves room for
that many entries when a render starts, so a value too large to reserve fails that render (`INTERNAL` for a
caller-side render, a page error for an eager one), as `run_scaling`'s flag does today and as
`tests/cpp/test_worker_containment.cpp` already uses.

| Language | Name |
|---|---|
| C | `dpdf_render_config_set_glyph_bbox_cache_capacity(dpdf_render_config_t*, int64_t capacity, dpdf_error_t**)` |
| C++ | `RenderConfig::glyph_bbox_cache_capacity` (`std::int64_t`, 65536) |
| Python | `RenderConfig(glyph_bbox_cache_capacity=65536)`, a read-write attribute (`int`) |
| Rust | `RenderConfig::glyph_bbox_cache_capacity: i64`, `Default` 65536 |

The timing steps need no new function: `TIMINGS` / `timings()` in all four languages, documented in the C header
(`DPDF_TABLE_TIMINGS`), `TimingTable` (C++), `Page.timings()`'s docstring (Python) and `Page::timings` (Rust).

**One engine fix the option needed.** The parser's worker made its glyph-box cache once, on its first eager render,
with that request's capacity, and kept it; a later request with another capacity would have been checked and then
dropped. The worker now makes it again when the capacity differs (`glyph_bbox_cache::capacity()` added). A
caller-side render makes its own cache per call from the config (unchanged).

### ABI

Additive only. **206 public `dpdf_*` functions + 1 private** (205 + 1 before): 206 `DPDF_API` declarations in
`include/docling_pdf.h`, 207 exported `_dpdf_` symbols (the extra one `dpdf_private_page_render_export`). No status
code, table kind or field change; `DPDF_ABI_VERSION` stays 0. Rust: `bindings.rs` edited by hand in bindgen's layout
(one `extern "C"` block after `dpdf_render_config_set_color_widgets`, `int64_t` as `i64`); **bindgen was not run**
(the container needs the Docker daemon, which is not running on this machine): the gate's bindgen drift check
covers it. The header's new comments are plain `/* */`, which `bindings.rs` does not carry.

### Output change

Only the accepted one (L231): two more rows in a parser page's `TIMINGS`. Tests that list steps exactly:

- `tests/test_regression_editor_parity.py` compares the parser's and the editor's step lists; it now leaves
  `make_page_decoder` and `page_total` out of both (`PARSER_ONLY_STEPS`; spec §11 says so). Run opt-in on the first
  60 corpus documents: passed.
- `scripts/benchmarking/run_performance_analysis.py` builds its stage tree from every step; it now leaves the two
  out (`WORKER_STEPS`), so its tables and sums do not change (not run end to end: it needs a benchmark CSV).
- The `has_timing` / `* step` checks of the runners and `test_unit_native_conformance.py` test for presence only;
  `run_performance_benchmarking.py` reads four named steps. No other reader of the step list (`git grep`).

### What ran

Build dir `/tmp/step5c3/build-1a` (fresh: `/tmp` had been wiped). Per commit:

| Check | Commit 1 | Commit 2 |
|---|---|---|
| build (Python module, C API, threaded tests) | ok | ok |
| ctest | 14/14 | 14/14 |
| C runner, its comma-locale run, C++ runner | 1,216 rows, 0 failures each | **1,220 rows, 0 failures each** |
| `cargo test` 1.100.1 | 27 passed | 27 passed (1.75: 27 passed) |
| `test_unit_native_conformance.py` | 1,242 passed | **1,246 passed** |
| `test_unit_performance_runtime.py` | 18 passed | (not touched) |
| `test_regression_editor_parity.py` (opt-in, 60 documents) | passed | (not touched) |
| stub regenerated, equal to the committed one | yes | yes |
| `pre-commit run --files` on the commit's files | clean | clean |

The new rows (`tests/conformance/slice.tsv`): `text 1 timings * step` for `page_total` and `make_page_decoder`;
`timing_sum 1 -` and `timing_sum 1 1.0` (no eager render, an eager render at scale 1); `render` with
`glyph_bbox_cache_capacity=-1` (`invalid_argument`), `=0` (612 792 2448, and a `pixel` row on the H of Hello
unchanged), `=2305843009213693952` (2^61, `internal`). The runners take `internal` as a status name now (Python
already took every category).

**Fails without the change:** with the C setter checking the value and not storing it, the 2^61 row fails in the C
and C++ runners ("status ok, expected internal"). Each binding passes the value in its one config conversion, which
eager and caller-side renders share (C++ `detail::make_render_config`, which Python uses; Rust `RenderConfig::to_c`).

**The eager path** (no committed row: the `eager` status form stops at the run's creation). A one-off probe
(`/tmp/step5c3/probe/probe.cpp`, C++ SDK, one thread, `slice.pdf`): two requests in one run, eager at scale 1, one
with capacity 2^61; in both orders the request with 2^61 fails its page ("Error decoding page N of 1: vector") and the
other one renders, so the worker's cache follows each request. The rendered pages' `make_page_decoder` / `page_total`
were 0.000355 / 0.060207 s and 0.000033 / 0.000804 s.

### Differences from the brief

None in scope. Tests per language: the option's pass-through and refusal are conformance rows run by all four
runners (no separate unit test per language).

### Backlog candidates (L42: not fixed)

1. The glyph-box cache reserves `capacity` heap slots up front (`glyph_bbox_cache.h`, `heap_.reserve`): 8 bytes per
   entry before the first glyph, per caller-side render and per worker; with a large capacity, much memory for a
   small page. Pre-existing.
2. A capacity too large to reserve fails with the bare `std::length_error` text ("vector"), and a caller-side render
   reports it as `INTERNAL`. Pre-existing error path; a clearer message or category would be a new contract.
3. bindgen not run for this header change (see ABI): the gate's drift check.

### Hand-over for agent 1b

- **Build dir:** `/tmp/step5c3/build-1a` (configured as in part 1's hand-over: Release, `-DDOCLING_PDF_BUILD_C_API=ON
  -DDOCLING_PDF_BUILD_THREADED_TESTS=ON`, the venv's Python and nanobind); current at this commit. Package copy for
  Python: `/tmp/step5c3/pkg-1a.sh <repo>` refreshes `/tmp/step5c3/pkg-1a`; run pytest from `/tmp/step5c3` with
  `PYTHONPATH=/tmp/step5c3/pkg-1a` and `--import-mode=append` (else `tests/__init__.py` puts the repo's stale
  `docling_pdf/` first).
- **The two steps from C++:**

  ```cpp
  const auto t = page.timings();
  const auto step = t.step();       // bind the columns first: indexing a temporary column does not compile
  const auto seconds = t.seconds();
  for(std::size_t i = 0; i < t.size(); ++i)
    {
      if(step[i] == "page_total") { total_s = seconds[i]; }
      else if(step[i] == "make_page_decoder") { make_page_decoder_s = seconds[i]; }
    }
  ```

  Both are on every page of a `Parser` run (not on a failed page, not on an editor page). `decode_page`,
  `create_word_cells`, `create_line_cells` and `render_page` are in the same table; `total_s - sum(stages)` is
  `>= 0` per page (the report script's check).
- **The option from C++:** `dp::RenderConfig cfg{.scale = scale}; cfg.glyph_bbox_cache_capacity =
  cli.glyph_bbox_cache_capacity;` (the flag is `std::size_t`: cast to `std::int64_t`; a value above `INT64_MAX`
  cannot be passed), then `DecodeOptions{.renderable = true, .eager = cfg}`. `0` turns the cache off; a value too
  large to reserve makes each page of that request a page error, as the old engine did.
- The keys are not static `pdf_timings` keys, so `collect_detail_timings` (`is_static_key`) leaves them out of the
  detail columns as before.
