# Step 5c part 3 — implementation report

**Scope:** `review/step5c-part3-scoping.md` §8, adapted by L232 (agent 1 split into 1a and 1b; 3a beside 1a). Each
agent adds its section and a hand-over; the gate agent adds the part's summary.

## Part 3 summary

**Range for the review:** `11c323d..<tip>` (this report's gate commit is the tip); one review (L254: 3,691 added
and 2,004 deleted lines outside `docs/plans` in 74 files at `09bb256`, under L245's 3,722).

**What part 3 did:** the clean-up after the port (the old render engine and the uncalled methods deleted), the
public API that `run_scaling` needed, the lazy-render fix and one decode rule per scale, the four-language idiom
check and its fixes, the ABI 1 freeze list and its rules. Agents, one at a time on `docling-pdf` (at most two on
disjoint files):

| Agent | Commits | What it did |
|---|---|---|
| 3a | `329d594` | Q82: the reference dataset gains the cell columns `rendering_mode` and `left_to_right`; the comparator checks both |
| 1a | `e23cbea`, `95ddce6` | Q79: timing steps `make_page_decoder` and `page_total` on every parser page; render option `glyph_bbox_cache_capacity` (four languages) |
| 1b | `928a236`, `d15b7fa` | `run_scaling` on the public C++ SDK; before/after on 25 documents equal but the page-error prefix |
| 2a | `ae22c5c` | deletes the old render engine, the load-time page selection and three uncalled engine methods (+87 / −569) |
| 2b | `81feb7e`, `1001153` | deletes the uncalled editor methods, `page_storage::get` and B26 (+31 / −381); the private render export documented as unsupported (D6) |
| lazy render | `46f05a1`, `f460093` | L236: a render at a scale gives the same pixels on every route (`decode_shift`, one decode-size path); parity's lazy request |
| 4 | `21cf583` | spec: coordinates and frames, the cell corners, lazy fields, text folds, the render rule |
| 3 | `863ff8a` | `shape_lines.pdf`: clipping, curve and fill exclusion rows |
| Q93 | `b7f9acd` | L242: the canvas form decodes for the scale it draws at (one line) |
| 5a, 5b | `2492579` | the idiom check, four languages (29 findings) |
| 7a | `5a585af` | Q84: numbered constants for the editor's eight value sets in the C ABI, C++ typed enums |
| 9a | `027ae79`, `0f9a593`, `25f6bfa` | IPY1 (`Rect` inputs), IPY2 (positional obvious arguments), IPY4 (typed `to_pil`), IRS1 (`From<&Error>`), Q90, Q91 |
| 7b | `52073f1`, `005b9a5`, `923d400` | Q84 in C++, Python and Rust; the string overloads go; the spec's value-set tables |
| 8 | `9a9f73a`, `ceb286c`, `25dc0f7` | IC8 (glyph cache message), ICPP1 (`page()` returns a copy), IC1 (overlay flags), Q85 (`struct_size`), Q94 (newer output values keep their number) |
| 10 | `fdf12cd` | spec and header text: JSON read tables (Q86), `struct_size`, output enum growth, IC2, IC7, IC10 |
| 6 | `32fc42f` | the ABI 1 freeze list: 206 functions (148 core, 27 shim, 31 provisional) and every type and constant |
| 12 | `546a2c1`, `09bb256` | Q97 (Rust input enums `#[non_exhaustive]`), Q98–Q100, Q103 (spec §1.3, §1.6, §8.6), Q101 (the provisional marks in every language) |
| 11 | `96dc33c`, this commit | the gate (below); the README's positional arguments |

Report commits of the agents: `d15b7fa`, `626205c`, `42df9d3`, `923d400`, `25dc0f7`, `340c1ba`, `32fc42f`; the
host's plan and ledger commits (L231–L254) sit in the same range.

**Owner decisions in part 3:** L231 (Q79 timing steps and the cache option through the public API, Q80, Q81 drop
the #357 test, Q82 the two cell columns, Q83), L232 (go for part 3), L233 (Q82's changed-file list), L236 (a lazy
render equals an eager render), L239 (push), L242 (Q93: one decode rule per effective scale; classes A–D accepted
against 7.28.0), L244 (the idiom findings; Q84 numbered value sets against the recommendation, Q85–Q91, Q94), L246
(fresh host conversation), L248 (a delta report after 5c), L249 (no Claude attribution), L250 (Q95, Q96), L252
(Q97–Q100, Q102, Q103), L253 (Q101, the provisional marks).

**Final counts:** **206** public C functions (205 after part 2; +1, the cache option) and 1 private export; 148
core, 27 shim, 31 provisional; 164 constants in 27 sets. Conformance rows **1,249** in the C, comma-locale C, C++
and Rust runners (1,212 after part 2); Python conformance 1,250 passed + 26 skipped (C and C++ only). Full suite
**2,637 passed / 2 failed / 30 skipped** (the 2 known launcher-cache tests); ctest 14/14 (17/17 with the probe
switch); `cargo test` 30 on 1.100.1 and 1.75; bindgen byte-identical.

**Parity with 7.28.0:** 6,465 pages (regression render and defaults, the bo767 sample, the two class-4 documents)
identical but the classes accepted before part 3, with part 2's counts in every table; the lazy route equals the
eager one on 2,217 pages; the Q93 route matrix 1,043 pairs, 0 mismatched; the render differences against 7.28.0
are exactly L242's classes A–D with the counts the owner saw. **No difference for the owner.**

**Open points for the owner:**
- **Q104 (new, Windows):** a chain of about 32 nested form XObjects overflows the stack on Windows ARM64 / MSVC and
  ends the process, in the parser and in the editor (8 conformance rows: `form_deep`, `form_appearance_deep`,
  `form_smask_deep`). The cap of 32 levels from 5c part 1 (`459e6d0`, L188 (1)) fits the stack on macOS but not in the
  1 MB default stack of a Windows program. Not introduced by part 3; found by the first Windows pass since 5c part 1.
  Options: a lower cap (an output change: pages nesting between the new cap and 32 levels would fail as `over_limit`),
  smaller stack frames on the form path, or larger worker stacks (which do not reach the editor, which runs on the
  caller's thread). Gate §Windows.
- Agent 12's three extra `#[non_exhaustive]` Rust enums (`EncryptionAlgorithm`, `CellKind`, `Password`), taken by
  the host as within Q97 (a) (L254).
- The Windows pass ran as the system account (`utmctl`): user-account behaviour is not covered.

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

## Agent 1b — `run_scaling` on the public C++ SDK (L189 (2), Q79, L231 (1))

### Commits

| Commit | Content |
|---|---|
| `928a236` `refactor(app)` | `app/run_scaling.cpp` on `include/docling_pdf.hpp`; its CMake target in the C ABI block; `scripts/benchmarking/README.md`; a dated note in `docs/performance_benchmarks/python-binding-gate.md` |
| (this commit) `docs(plans)` | the before/after comparison and this section |

### What changed

One `Parser` per document inside the document timer (as the engine was), `load(Source::from_bytes(…))` (bytes read
before the timer), one request per document: `PageRequest::range(doc, 1, n)` when `--max-pages` cuts the document,
else `PageRequest::all`. Render mode is `DecodeOptions{renderable, keep_shapes, keep_bitmaps, eager = RenderConfig}`;
the eager image is read with `Page::render(cfg)` with the same config (the SDK returns the eager image, no new
render). Parse with bitmaps is `keep_bitmaps + keep_image_bytes` (the one public switch that decodes the samples
without a render). The page reads are the same values through the tables; a table the request switched off is
skipped (the SDK raises `MissingContentError` where the engine returned an empty list). `count_pages` is
`page_count(Source::from_file(…))`, a file that does not open counts 0 and is skipped, as before.

Timings: `total_s` and `make_page_decoder_s` are the steps `page_total` and `make_page_decoder` (agent 1a); the other
stage columns are `decode_page`, `create_word_cells`, `create_line_cells`, `render_page` of the same `TIMINGS`
table. The detail column keeps `pdf_timings::is_static_key` and the printout `format_tree_table`, through that one
internal header, included by path. It needs `timer.h` before it (a class it defines), and `timer.h` logs through
loguru, so the target also links `loguru` (it did before). No `src/` include path and no engine header is visible
to the target (`INCLUDE_DIRECTORIES ""`, as `sdk_conformance`).

**CSV schema stays 2.** Every column keeps its meaning (the same stage of the same page). Two boundary details, both
inside the stage: `decode_page_s`, `create_*_cells_s` are now the decoder's own timer of that step, not the engine's
timer around the call (a little shorter); `render_page_s` now includes the canvas copy (`render_page.get_canvas`),
which the renderer engine's reported value left out. A failed page has no page and so no timings: its
`make_page_decoder_s` is 0 (it was the time spent before the failure). The report script reads only successful pages
and needs no change; its native checks (stage sums equal to the printed totals, `total_s` ≥ the stage sum) pass on
the new render CSV (re-done by hand on `render-profile`, below).

### Flags

| Before (26 options with `-h`, plus loguru's `-v`) | After (24 options, plus `-v` as an option) |
|---|---|
| `input`, `-r`, `--threads`, `--enable-timing`, `--timing-csv`, `--suppress-config`, `--suppress-timings`, `--mode`, `-l/--max-pages`, `--scale`, `-h` | unchanged |
| `--max-concurrent-results` | `ParserOptions::max_pending_results` |
| (fixed) memory release every 128 pages | `ParserOptions::release_native_memory_every_n_pages = 128` |
| `--glyph-bbox-cache-capacity` (`size_t`) | `RenderConfig::glyph_bbox_cache_capacity` (`int64_t`; below 0 the SDK refuses) |
| `--page-boundary crop_box\|media_box` (any string passed on) | `PageBoundary::crop\|media`; another value is refused |
| `--do-remove-duplicate-cells`, `--keep-char-cells`, `--keep-shapes`, `--create-word-cells`, `--create-line-cells`, `--keep-glyphs` | the `DecodeOptions` fields of the same meaning |
| `--keep-bitmaps` | accepted; the mode decides, as before (it was overridden then too) |
| `--max-num-lines`, `--max-num-bitmaps` | `DecodeOptions::max_num_lines/max_num_bitmaps`; −1 → no cap; below −1 the SDK refuses |
| `--loglevel` | `docling_pdf::set_log_level` (same mapping) |
| `-v LEVEL` (consumed by `loguru::init`) | a cxxopts option, accepted and ignored: `--loglevel` always overrode it; the scripts pass `-v WARNING` |
| `--do-sanitization`, `--keep-qpdf-warnings` | **dropped** (L189 (2)): "Option '…' does not exist", exit 1 |

The "Decode config" printout is now "Decode options (mode)" and lists the `DecodeOptions` and `RenderConfig` values
the program sets, in the same two-column format (no script reads it).

### Before/after run

Old: `run_scaling.exe` built from `895e201` (`git archive` into `/tmp/step5c3/src-1b-old`, build in
`/tmp/step5c3/build-1b-old`, run_scaling target only). New: `/tmp/step5c3/build-1b` at `928a236`. Corpus
`/tmp/step5c3/rs-corpus`: the 24 `tests/conformance/*.pdf` and the five regression documents of scoping §1.1 (29
files, 3.4 MB; the four password files do not open and are skipped by both, so 25 documents, 67 pages). Every run:
`--threads 1 --scale 1 --enable-timing --timing-csv <x>.csv --suppress-config`, with `DOCLING_PDF_RESOURCES` set.
A few seconds per form.

| Form | `Benchmark:` line | errors per mode | `Consumed:` line (coordinate sum, byte sum) | CSV rows |
|---|---|---|---|---|
| `--mode all` | 25 documents, 67 pages | 6 / 6 / 6 | 488699.264115, 52809122 | 201 |
| `--mode all --max-pages 7` | 1 document, 7 pages | 0 / 0 / 0 | 56089.780580, 7294631 | 21 |
| `--mode parse-without-bitmaps --max-num-lines 3` | 25 documents, 67 pages | 6 | 60008.319000, 28 | 67 |
| `--mode render --create-word-cells=false --create-line-cells=false -v WARNING` (the benchmark profile) | 25 documents, 67 pages | 6 | 310718.339319, 52809066 | 67 |
| extra: `--mode parse-without-bitmaps --keep-shapes=true --max-num-lines 3 --max-num-bitmaps 0` (the caps bite) | 25 documents, 67 pages | 11 | 95483.424680, 24 | 67 |

**Every value in the table is the same for old and new**, and in each form: the same CSV header; the same multiset
of `(mode, render, doc_key, page_number, success)`; the same failed pages; the same set of detail-timing keys per
successful page. Timings differ (not compared); the non-zero timing columns are the same per mode, except on failed
pages (`make_page_decoder_s`, above); no page has `total_s` below its stage sum (old and new: 0).

The 6 failed pages are the same in each mode: page 2 of `damaged_page.pdf`, `form_appearance_deep.pdf`,
`form_cycle.pdf`, `form_deep.pdf`, `form_self.pdf`, `form_smask_deep.pdf`. The error text after the prefix is the same
("form XObjects nest deeper than 32 levels", "form XObject `/Fm0` draws itself", the damaged `/Contents` text); the
extra form adds 5 over-cap pages with the same texts in both ("the page has 803 shape rows, over max_num_lines 3",
…). The prefix differs: old `Error decoding|rendering page 2 of <corpus>/damaged_page.pdf: …`, new
`Error decoding page 2 of 1: …` (the SDK's page error names its internal document key; backlog 1).

Also checked: `--do-sanitization true` and `--keep-qpdf-warnings true` exit 1 with cxxopts' "does not exist" (old:
accepted). `--glyph-bbox-cache-capacity 0` renders the same `Consumed` line as the default in both. A capacity of
2^61: old ends the run ("threaded worker failed outside a page: vector", exit 1); new fails each page of the request
(page errors, exit 0), agent 1a's per-request cache.

**Resources without `DOCLING_PDF_RESOURCES`** (scoping §11 left it unchecked): neither finds them in a plain build
tree. Old: "no existing pdf_resources_dir: <build>/pdf_resources/", exit 1; new: "asset folder not found:
<build>/pdf_resources (dpdf_set_resources_dir or DOCLING_PDF_RESOURCES)", exit 1. Both look beside the binary
holding the code (the executable then, `libdocling_pdf` now, both in the build folder). Unchanged behaviour, so no
fallback was added; the benchmarking README and both benchmark scripts already set the variable.

### What ran

| Check | Commit 1 |
|---|---|
| build (Python module, C API, threaded tests, `run_scaling.exe`), `/tmp/step5c3/build-1b` | ok, no warning from `run_scaling.cpp` |
| ctest | 14/14 |
| C runner, its comma-locale run, C++ runner | 1,220 rows, 0 failures each |
| Python tests | none touched, none run (L40) |
| `pre-commit run --files` on the commit's files | clean |

### Backlog candidates (L42: not fixed)

1. A parser page error names the internal document key ("Error decoding page 2 of 1: …"), where the engine named
   the caller's key; the C ABI's documents have no caller key. Pre-existing in the SDK (same family as scoping §9
   item 5, "key=1" in load errors); cosmetic, an idiom-check input.
2. `src/parse/utils/pdf_timings.h` is not self-contained: it needs `timer.h` first, which needs loguru's `LOG_S` with
   streams. A header of its own for `scoped_timer`'s definitions, or `timer.h` including what it uses, would let
   `run_scaling` drop loguru. Pre-existing.
3. `run_scaling.exe` in a build tree does not find the assets without `DOCLING_PDF_RESOURCES` (old and new alike).

### Hand-over for agent 2

- **Nothing in `app/` uses the old engine any more.** `run_scaling` no longer includes `src/engine/`, `parse.h` or
  `render.h`, and its target has no `src/` include path, so deleting engine code cannot break it. What it no longer
  needs: `docling_threaded_renderer` and its `page_render_result` (`docling_threaded_results.h`), the engine's
  load-time selection (`load_document_from_bytesio(…, page_numbers)`), `scheduled_run()`, `get_decode_config()`, and
  the document decoder it counted pages with. Remaining users (`git grep -lw` over `src app tests include rust/src
  docling_pdf scripts`): the renderer in `tests/cpp/probe_retained_memory.cpp`, `test_page_finalization.cpp`,
  `test_threaded_cancellation.cpp`, `test_worker_containment.cpp`; `scheduled_run` / `load_document_from_bytesio`
  also in `test_locale.cpp` (scoping §1.2.1's five test ports and the probe).
- `run_scaling` still uses `pdflib::pdf_timings::is_static_key` and `format_tree_table` (Q79 (a)'s one header) and
  `utils::scoped_timer`'s declaration in `timer.h`; `pdf_timings::get_decode_page_keys` (Q80 deletion) is not used.
- **Build dirs:** `/tmp/step5c3/build-1b` (Release, `-DDOCLING_PDF_BUILD_C_API=ON -DDOCLING_PDF_BUILD_THREADED_TESTS=ON`,
  the venv's Python and nanobind; current at `928a236`); `/tmp/step5c3/build-1b-old` (`895e201`, run_scaling only,
  Python and C API off). Corpus, scripts and outputs: `/tmp/step5c3/rs-corpus`, `rs-run.sh <binary> <outdir>`,
  `rs-compare.py <old> <new>`, `rs-old/`, `rs-new/`. After the deletions, `rs-run.sh` with the rebuilt
  `build-1b/run_scaling.exe` and `rs-compare.py rs-old <new>` re-checks that the benchmark's pages did not change.

## Agent 2a — the old render engine, the load-time selection, the uncalled engine methods (L189 (3), L231 (2))

### Commits

| Commit | Content |
|---|---|
| (this commit) `refactor(engine)` | scoping §1.2.1, §1.2.2 and the engine part of §1.2.3; `pdf_timings::get_decode_page_keys` (Q80 (a)); the five C++ test ports and the probe; this section |

One commit: 87 lines added, 569 removed outside `docs/plans` (scoping §8 estimated ~150 / ~600).

### Deleted, with the reason and the grep

Grep for live callers, before each deletion and again after all of them: `git grep -nw <name> -- src include app
tests rust docling_pdf scripts '*CMakeLists.txt' '*.cmake'`. Before: the only hits were the item's own lines and the
tests ported below (the scoping's list, unchanged since agent 1b). After: **no hit for any deleted name**
(`docling_threaded_renderer`, `page_render_timings`, `page_render_result`, `get_decode_page_keys`, `scheduled_run`,
`scheduled_number_of_pages`, `key2scheduled_pages`, `normalise_page_selection`, `load_document_from_bytesio`,
`get_document_decoder`, `load_document`, `image_data`, `image_shape`). No CMake list names the header.

| Item | Lines (about) | Reason |
|---|---|---|
| `src/engine/docling_threaded_renderer.h` (`docling_threaded_renderer`) | 204 | Its job, render during the parse, is the parser's eager render in every language (4c.1; 0 mismatches over 1,021 pages, 4c.3); no product path calls it |
| `page_render_timings`, `page_render_result` (`docling_threaded_results.h`) | 18 | The renderer's result types |
| `page_numbers`, `page_range` parameters of the load functions | — | Selection moved to the request in every language (spec §6.1); the C API passed `std::nullopt` twice |
| `normalise_page_selection` | 87 | Only the load-time selection used it |
| `key2scheduled_pages` | — | Each product load stored a full page list nothing read |
| `scheduled_number_of_pages` | 13 | A load-time-selection query |
| `scheduled_run()` | 14 | Turned the stored lists into a run; the C API builds its own requests |
| `load_document(key, filename, …)` (and its `_WIN32` `<locale>` / `<codecvt>` includes) | 79 | Loading from a path is `Source::from_file` + `Parser::load` |
| `load_document_from_bytesio` (and `<span>`) | 20 | A copy-then-forward wrapper of `load_document_from_buffer`; the tests call that one now |
| `get_document_decoder` | 5 | Bound only by the deleted pybind11 module (`find_document` stays: the C API calls it) |
| `pdf_timings::get_decode_page_keys` | 24 | A dead helper (`audit-6e` §3; Q80 (a)) |

Behaviour-neutral edits with them (scoping §1.2.2): `cancel_document` checks `key2doc` alone (every product load had
the stored list too); `unload_document` returns `removed_doc`. Stale comments reworded: `docling_threaded_parser.h`
(two, now giving the reasons themselves), `docling_pdf.cpp` ("as the renderer engine does" → the reason), the
`eager_image` comment in `docling_threaded_results.h` (named `run_scaling`), two in `docling_threaded_base.h` ("schedule
zero pages", "(legacy selection)").

**Kept, not orphaned here:** `src/edit/exported_image.h`. Its only user is `docling_editor::page_images` (agent 2b's
editor method), so it goes with that method, not in this commit. `get_document_timings` and the JSON debug path stay
(B108). `get_decode_config` stays: `test_locale.cpp` and the probe call it. Nothing in the list had a live caller.

### Test ports (coverage kept, route changed)

- `test_page_finalization.cpp` engine route: the threaded parser with one `run_request` (page 0,
  `renderable_config()`, `eager = at_scale(eager_scale)`), reading `eager_image` / `eager_shape`. The old engine's
  decode config was exactly `renderable_config()` (it forced the two extract flags and the scale hint), so the
  snapshot and the eager digest are compared against the same reference as before. Header comments reworded.
- `test_worker_containment.cpp`: the failing test engine keeps its own `run_request` vector (`add_schedule` replaces
  a reloaded key's entry, as the cleared map did); `real_renderer_fails_constructing_worker_cache` became
  `real_parser_fails_constructing_worker_cache`. **The outcome differs from the old one:** the parser builds the
  glyph cache per request inside the page (agent 1a, L231 (1)), so a capacity that cannot be reserved is that page's
  error (`page_error`, then `done`), not a fatal run. The test asserts that; the failure is still contained and the
  workers join on destruction. The same difference agent 1b saw in `run_scaling` (capacity 2^61).
- `test_threaded_cancellation.cpp`: the include dropped; the gated engine keeps its own request vector
  (`first_key()` is its first request, the one the single worker takes first); the check during the unload's join
  is now `find_document("cancelled")` not throwing (the document is still loaded), in place of the schedule count.
- `test_locale.cpp`: `load_document_from_buffer` and a request for every page with the parser's config.
- `probe_retained_memory.cpp` (manual, `DOCLING_PDF_BUILD_MEMORY_PROBE`): the parser with the gate's decode config
  plus what the C API sets for an eager render at scale 1, and an eager request per sampled page. It loads each
  document once (the old probe loaded twice, to select pages). Built and run once.

### What ran

| Check | Result |
|---|---|
| build `/tmp/step5c3/build-2a` (Release, C API, threaded tests, **memory probe on**, Python module) | ok, no warning from the touched files |
| ctest (serial) | 17/17 (the 14 of agent 1b plus the three regressions the probe flag adds) |
| C runner, its comma-locale run, C++ runner | 1,220 rows, 0 failures each |
| `probe_retained_memory` on the 20 unencrypted conformance PDFs, every 3rd page, 2 threads | runs; 13 pages, 2 page errors (the deep-form fixtures) |
| `run_scaling.exe --mode all --threads 1 --scale 1` on `tests/conformance/content.pdf` | 1 document, 3 pages, exit 0 |
| Python, on `/tmp/step5c3/pkg-2a` (`PYTHONPATH`, `--import-mode=append`): `test_regression_threaded_render`, `test_unit_native_conformance`, `test_unit_rerender_reduced_bitmaps`, `test_unit_pdf_editor_render`, `test_regression_locale_safety` | 1,269 passed, 4 skipped |
| `cargo test` | not run: no header, ABI or Rust change |
| `pre-commit run --files` on the commit's files | clean |

### Backlog candidates (L42: not fixed)

1. `ctest -j` runs `c_consumer` and `c_consumer_comma_locale` at once, and both write `dpdf-write-row.pdf` in the build
   folder: one run failed its `write_path` row ("PDF output target changed during the write"). Serial ctest passes.
   Pre-existing (test harness only).
2. `page_task_result` now has a single derived type (`page_decode_result`); merging them is cosmetic, not D4.
3. `start_run`'s skip of keys cancelled before the run is reachable only by a direct engine call (the C API cancels
   during a run); kept, behaviour-neutral.
4. `docs/api/spec.md` lines 575 and 804 still say "as the renderer engine does" / "renderer engine reports them"
   (the spec agent's, scoping §1.2.1).

### Hand-over for agent 2b

- Next: the editor methods of §1.2.3 (`open_file`, `open_source`, `document_settings`, `extract_text`, `render_page`,
  `page_images`, `take_import_source`), then `src/edit/exported_image.h` with its `#include` in `src/edit.h` (orphaned
  once `page_images` goes; Q80 (a)), `page_storage::get` with the test-local snapshot (§1.2.4: `test_page_finalization.cpp`
  `snapshot()` and `test_locale.cpp` `parse()` call it; `tables()` in the finalization test can serve both), B26
  (§1.2.5), then D6's docs (§1.3).
- `test_locale.cpp` still calls `parser.get_decode_config()` for `page->get(…)`; once `get` goes, check whether
  `get_decode_config` has a caller left (the probe prints it).
- Build dir `/tmp/step5c3/build-2a` (configured as in the table above; current at this commit); package copy
  `/tmp/step5c3/pkg-2a.sh <repo>` refreshes `/tmp/step5c3/pkg-2a`. Run pytest with `.venv/bin/pytest` from the repo
  folder (data paths are relative) with `PYTHONPATH=/tmp/step5c3/pkg-2a --import-mode=append`; `python -m pytest`
  from the repo puts the repo's `docling_pdf/` first. Run ctest serially (backlog 1).

## Agent 2b — the uncalled editor methods, `page_storage::get`, B26, D6 (L189 (3), L231 (2), (5))

### Commits

| Commit | Content |
|---|---|
| `81feb7e` `refactor` | scoping §1.2.3 (editor part), `src/edit/exported_image.h` (Q80 (a)), §1.2.4 with the new test snapshot, §1.2.5 (B26) |
| (this commit) `docs(api)` | D6 (§1.3): the spec paragraph (§1.6), the private header and the Python docstring; this section |

Outside `docs/plans`: `81feb7e` 31 lines added, 381 removed; this commit 14 added, 3 removed. Together 45 / 384
(scoping §8 estimated ~60 / ~400).

### Deleted, with the reason and the grep

Grep for live callers, before each deletion and again after all of them: `git grep -nw <name> -- src include app
tests rust docling_pdf scripts '*CMakeLists.txt' '*.cmake'`. Before: the only hits were the item's own lines, the two
tests ported below and unrelated names (`extract_text` is also `compat.pypdf`'s own Python method; `render_page` and
`page_images` are also a timing key and a page table). After: **no hit for any deleted name** (`open_file`,
`open_source`, `document_settings`, `extract_text`, `take_import_source`, `pdf_exported_image`, `exported_image`,
`decode_all`, `verify_all`, `print_unknown_glyphs`; no `render_page` or `page_images(` left in the editor; no
`page_storage::get(config)` call).

| Item | Lines (about) | Reason |
|---|---|---|
| `docling_editor::open_file` | 20 | `PdfEditor(Source)` covers it; the C API calls `open_buffer` |
| `docling_editor::open_source` | 6 | the same; a forward to `open_buffer` |
| `docling_editor::document_settings` | 8 | `info()` returns the settings; the C API reads them directly |
| `docling_editor::extract_text` | 31 | `page(n).text(mode)` |
| `docling_editor::render_page` (and the editor's `render/blend2d_renderer.h` include) | 44 | `page(n, renderable).render(scale)` |
| `docling_editor::page_images` | 37 | `images()` / `encoded_images()` / `decoded_image()` |
| `docling_editor::take_import_source` | 16 | `append(source=other.source())` |
| `src/edit/exported_image.h` (`pdf_exported_image`) and its include in `src/edit.h` | 105 | its only user was `page_images` (Q80 (a)) |
| `page_storage::get(const decode_config&)` | 25 | a debug JSON dump; its only product user, the `parse` program, went by L10 Q8; the column tables replaced it |
| `font_cids::decode_all` (B26) | 23 | only the `parse_fonts` program called it; dropped by L10 Q8 (`3420349`) |
| `base_fonts::verify_all` (B26) | 10 | as above |
| `font_glyphs::print_unknown_glyphs` (B26) | 18 | as above |

Comments reworded: the lock reason in `decode_finalized_page` (it pointed at `extract_text`; the reason is now
there), and "open_* instead return false" in the editor's error contract (now `open_buffer`).

**Kept:** `get_decode_config` (the locale test and the probe call it); `get_document_timings` and the JSON debug path
(B108). Nothing in the list had a live caller.

### The snapshot change (§1.2.4)

Both tests compare two in-process snapshots of the same page, never a stored file, so no reference changes.

- `test_page_finalization.cpp`: `snapshot()` starts from the existing `tables()` helper (moved above it; dimension,
  char cells, words, lines, shapes, images, widgets, links and the instruction counts) plus `page_number`, then the
  queries and renders as before. Its `config` parameter went with `get(config)`.
- `test_locale.cpp`: `parse()` writes the same members inline (`page_number`, dimension, char cells, shapes, images,
  widgets, hyperlinks, words, lines). The Type 3 check reads `["cells"]["data"]` in place of
  `["original"]["cells"]["data"]`.

Proof that each still fails when its behaviour breaks, run once on a copy of the tree in `/tmp/step5c3` (the shared
tree was not touched, the copy deleted after): finalization without `page->page_images = std::move(page_images)` in
`finalize()` fails ("finalize() did not move every table"); with the C-locale scope's constructor returning at once,
the locale test fails ("under de_DE.UTF-8: the parse differs", hyperlink rectangles 72.5 → 72.0).

### D6 (§1.3, L231 (5))

- Spec §1.6 (ABI evolution), one bullet: `dpdf_private_page_render_export` (C, in the uninstalled
  `src/capi/docling_pdf_private.h`) and `docling_pdf._native._page_render_export` (Python) are an unsupported
  diagnostic for the render references and `scripts/inspect_rendering.py`; no stability promise, outside ABI 1 and
  the freeze baseline (the baseline dump leaves out `dpdf_private_*`, the note for 5d), may change or go in any
  release; owner: the docling-pdf maintainers, with the code area.
- `docling_pdf_private.h`: the header comment says the same and names the owner; "not in docs/api/spec.md" is gone.
- `native.cpp`: the docstring says the same (checked on the built module).

### What ran

The tree held the lazy-render agent's uncommitted render changes at the same time; the build and tests below include
them.

| Check | Result |
|---|---|
| build `/tmp/step5c3/build-2b` (Release, C API, threaded tests, memory probe on, Python module) | ok, no warning from the touched files |
| ctest (serial) | 17/17 |
| C runner, its comma-locale run, C++ runner (inside ctest) | 1,226 rows, 0 failures each |
| Python on `/tmp/step5c3/pkg-2b` (`PYTHONPATH`, `--import-mode=append`): `test_regression_editor_parity`, `test_unit_native_conformance`, `test_unit_native_editor`, `test_unit_pdf_compat`, `test_unit_pdf_editor`, `_navigation`, `_render`, `_safety`, `test_unit_python_editor` | 1,499 passed, 1 skipped (three `_safety` tests counted from a run outside the repo folder, backlog 1) |
| `cargo test` | not run: no header, ABI or Rust change |
| `pre-commit run --files` on each commit's files | clean |

### Backlog candidates (L42: not fixed)

1. Three tests in `test_unit_pdf_editor_safety.py` start `python -c` subprocesses; run from the repo folder, those
   put the repo's `docling_pdf/` first on `sys.path` and so test whatever binaries sit there, not the `PYTHONPATH`
   package copy. With stale in-tree binaries they fail (`no attribute '_reopen'`), the same on agent 2a's package
   copy; from outside the repo folder all 33 pass. Test harness only.
2. `pdf_source`'s prepared-QPDF argument (`src/edit/import_document.h`, `get_prepared()`) is now set by nobody:
   `take_import_source` was its only producer. Not in D4's list, so kept.
3. `page_storage.h` keeps its `nlohmann/json.hpp` include and `docling_editor.h` its `<cmath>` / `<limits>` includes,
   which the deleted code used; kept because other files may rely on them through these headers. Cosmetic.

### Hand-over for agents 3 and 4

- **Agent 3 (`shape_lines` rows):** the tree builds and ctest passes at `81feb7e`; build dir `/tmp/step5c3/build-2b`
  (configured as above, plus `-Dnanobind_DIR=<repo>/.venv/lib/python3.15/site-packages/nanobind/cmake`), package
  copy by `/tmp/step5c3/pkg-2b.sh <repo>`. The lazy-render agent owns `tests/conformance/slice.tsv`, the fixtures and
  the four runners at the moment; coordinate before adding rows. Run ctest serially (B110). Python subprocess tests:
  run pytest from outside the repo folder or refresh the in-tree binaries (backlog 1).
- **Agent 4 (spec):** §1.6 now has the D6 bullet; leave it or move it into a §12.1 "Unsupported diagnostics" if the
  spec's layout wants one. Still open from agent 2a: lines that say "as the renderer engine does" / "renderer engine
  reports them" (§6.1, §8.6). New from this agent: §7's `dpdf_page_text` row says the layout mode is "the
  algorithm of the editor's `extract_text`"; that method is gone, the algorithm is `pdf_text_layout`
  (`src/edit/text_layout.h`). No other spec line names a deleted editor method or `page_storage::get` (the
  `render_page` hits are the timing key).

## Agent 3 — `shape_lines` clipping and curve exclusion (scoping §2, `audit-2` §3.2 (1))

### Commit

| Commit | Files |
|---|---|
| (this commit) `test(conformance)` | `tests/conformance/make_fixtures.py` (`shape_lines_pdf`), `tests/conformance/shape_lines.pdf`, `tests/conformance/slice.tsv` (three rows), `docs/api/spec.md` (§10's fixture list names the new file), this section |

### The fixture and the rows

`shape_lines.pdf` is one 200 × 200 page (media and crop box `0 0 200 200`) carrying 7.28.0's content stream byte for
byte (`2c1d106:tests/test_regression_threaded_parse.py:33-51`, `_write_shape_geometry_pdf`): the lines
`10 10 → 110 10` and `20 20 → 20 120`, a Bézier curve from `(30, 30)` to `(70, 30)`, a line at `y = 60` under a
`0 0 50 50 re W n` clip, a line at `y = 70` under a `0 0 80 80` clip, three filled rects. `make_fixtures.py` writes it
with the shared `build_pdf`; rerunning the script rewrites `password_aes256.pdf` and `password_raw.pdf` with fresh
random bytes (pypdf's AES), so those two were restored and only the new file is committed.

The rows (tolerance 0.001, the rounding of 7.28.0's `_bbox_tuple`; boxes in drawing order, as all four runners compare):

| args (page, horizontal, vertical, tolerance) | expected |
|---|---|
| `1 1 1 0.001` | `10 10 110 10, 20 20 20 120, 10 70 80 70` |
| `1 1 0 0.001` | `10 10 110 10, 10 70 80 70` |
| `1 0 1 0.001` | `20 20 20 120` |

**Against 7.28.0** (`2c1d106:tests/test_regression_threaded_parse.py:591-612`): its test asserts the three boxes are in
the both-directions result, that `10 60 110 60` and any box from `x = 30` to `70` are not, that the horizontal result
has `10 10 110 10` and not the vertical line, and the vertical result the other way round. docling-pdf's first run gave
exactly the rows above; every 7.28.0 assertion holds on them, and they are exact (7.28.0 checks membership, the rows
also fix the count). No difference.

### Each behaviour fails its rows

A throwaway copy of the source (`/tmp/step5c3/neg-3`, not the tree) switched one step of
`page_storage::get_shape_lines` off at a time, by an environment variable, and the C runner ran the committed rows:

| Switched off | Failing rows |
|---|---|
| none (the throwaway build itself) | 0 of 1,229 |
| the clip (every segment kept uncut) | both directions and horizontal only (box count: the `y = 60` line appears) |
| curve exclusion (a curve counted as the line between its ends) | both directions and horizontal only (box count: `30 30 70 30` appears) |
| the direction filter | horizontal only and vertical only, and the existing `content.pdf 1 1 0` row |
| fill exclusion (filled shapes' edges counted as strokes) | all three (the rects' edges appear) |

The cut at `x = 80` hides behind the box count in the clip control, so one more: the committed binaries against a copy
of `tests/conformance` with `10 70 110 70` (the uncut line) in the both-directions row fail that row
("80.000000, expected 110.000000"). None of this is committed.

### What ran

Build dir `/tmp/step5c3/build-3` (fresh: Release, C API, threaded tests, Python module).

| Check | Result |
|---|---|
| build | ok (one linker notice, `-single_module is obsolete`) |
| ctest (`-j1`, B110) | 14/14 |
| C runner, its comma-locale run (`de_DE.UTF-8`), C++ runner | 1,229 rows, 0 failures each (1,226 before) |
| `cargo test` 1.100.1 | 27 passed |
| `test_unit_native_conformance.py` on `/tmp/step5c3/pkg-3` (`PYTHONPATH`, `--import-mode=append`) | 1,255 passed (10 `shape_lines` rows) |
| `pre-commit run --files` on the commit's files | clean |

### Notes

- The #357 test is dropped (L231 (3), Q81): master 3.12's row is not ported, MinGW stays unsupported; this part has no
  such test to add.
- The comparator's cell columns, rendering mode and text direction, are in (`329d594`, Q82).

## Agent 4 — the spec (scoping §3; L194, L195 (6), L197, L202, L236)

### Commit

| Commit | Content |
|---|---|
| (this commit) `docs(api)` | `docs/api/spec.md`: scoping §3's items, the render rule of L236, the stale lines; this section |

Only `docs/api/spec.md` changes outside `docs/plans`. Nothing built; each statement checked against the code at
`fb20722` (headers, stubs, Rust crate, `src/capi/docling_pdf.cpp`, the decoders). The corner order was probed with
the in-tree Python module on `slice.pdf` page 2 and `tests/data/regression/right_to_left_01.pdf` page 1.

### Where each item lives now

| Item | Spec section |
|---|---|
| Frames, converters, `Rect` (L197, L202) | new **§1.11 Coordinates**: the page frame and PDF user space defined once; one table of which values are in which frame (destination points on the crop box, the editor in user space, `rect_*` as stored); the converters (rects and points, ordered results, **no matrix is exposed**, the 1e-13 round trip, the 180/270 float noise); the `Rect` type and which outputs are ordered. §7's "Frames" paragraph now points to it; §8.13's `x0` … `y1` row pointed to §4 (Source), now §1.11 |
| Corner order, baseline edge, axis box (L195 (6)) | **§8.1 "The corners"**: `r0 → r1` the bottom edge at the font's descent in the glyph advance direction, `r0 → r3` up to the ascent, the angle `atan2(r_y1 − r_y0, r_x1 − r_x0)`, the height `‖r3 − r0‖`; word and line cells keep the order; `/Rotate` keeps it (probe: on `slice.pdf` p. 2 `r0 → r1` points down, `r0 → r3` right). The advance direction is not the reading direction: the right-to-left words of the probe have `r0` on their left |
| Lazy-field table | **§1.4 "What a page computes on access"**: one row per accessor (when computed, what is kept, view or copy), with `crop`, `decoded_image`, `to_pil` and Python's per-call `list[str]`; "none of it needs the document" |
| Text folds | **§6.1 "Text folds"** and the `char_normalization` row (from `src/parse/pdf_sanitators/constants.h`, `src/parse/page_item_sanitators/cells.h:2193-2222`) |
| What a crop costs and holds (L194, Q72) | reviewed: §1.4's thread and memory text and §7's crop row are right; its row is in the §1.4 table |
| The render rule (L236) | **§7 "Same pixels on every route"** (the contract, the 7.28.0 difference of L236 (3)); §6.1's eager row (D-N7 superseded, "a finer render" now "another scale, finer or coarser"); §1.4's one-page bullet; §10's `render_after_eager` row (both `equal`) and the fixture list (`jpx.pdf`) |
| Stale lines | §6.1 "Not exposed" drops `do_thread_safe`; §6.1's "as the renderer engine does" and §8.6's "as the legacy renderer engine reports them" go; §7's `dpdf_page_text` row names `pdf_text_layout` (`src/edit/text_layout.h`) instead of the deleted `extract_text` |

**Pending Q93:** §7's sentence "The canvas form (a config without a scale: a canvas size, or neither) decodes these
images at full resolution on every route" describes the code at `46f05a1`, not an owner decision.

### Found wrong against the code, not fixed

1. **The eager-image reuse matches by canvas size, not by form** (`src/capi/docling_pdf.cpp:522-528`, `is_eager`;
   b4). The canvas form decodes at full resolution (`src/render/blend2d_renderer.h:3809`;
   `src/capi/docling_pdf.cpp:1823` sets the eager target only for a scale). So with an eager render in the canvas
   form whose size equals a scale's (or with neither, which renders at scale 1), `render(s)` returns that eager
   image, decoded at full resolution, where a lazy page decodes reduced; and the other way round for a canvas render
   after an eager render at a scale of the same size. The fix's route matrix used a 1.5 × canvas, which matches no
   scale, so it did not meet this. Also `render(RenderConfig())` (scale 1) and `render(1.0)` differ inside such
   images on a lazy page. Written into §7 as it is; part of Q93.
2. Scoping §3's line numbers were stale (the spec had grown); nothing else.

### Hand-over for the idiom check (agents 5a, 5b)

The finished API's spec is `docs/api/spec.md`: conventions and the four bindings' idioms in §1.8 (C++), §1.9
(Python), §1.10 (Rust), with §1.2 (ownership), §1.3 (errors), §1.4 (threads, blocking, the lazy table), §1.11
(frames); the per-call rows, one column per language, in §2–§9 and §11 (editor); §10 the conformance verbs. The
C header and the stubs are the ground truth where a row and the code disagree.

## Agent 7a — Q84's numbered constants in the C ABI and C++ (L244, L245)

### Commits

- `4ec1167` feat(api): numbered constants for the editor's eight value sets (Q84, L244)
- the docs commit with this section

### What changed

- **C header.** Each of the eight value sets is a typedef'd `int32_t` with explicit, documented `DPDF_` numbers,
  in a new block "editor value sets" after `DPDF_PERMIT_*`: `dpdf_page_layout` (`DPDF_PAGE_LAYOUT_NONE` 0 … 6),
  `dpdf_page_mode` (`NONE` 0, `USE_NONE` 1 … 6), `dpdf_label_style` (`NONE` 0, `DECIMAL` 1 … `ALPHA_LOWER` 5),
  `dpdf_object_streams` (1 … 3), `dpdf_page_size_name` (`NONE` 0, `A3` 1 … `LEGAL` 5), `dpdf_colorspace` (1 … 3,
  the numbers of `DPDF_COLOR_MODEL_*`), `dpdf_standard_font` (`DPDF_FONT_*` 1 … 12). The box reuses `DPDF_BOX_*`
  under a new `typedef int32_t dpdf_box`, also on `dpdf_page_box`, `dpdf_page_view_box` and
  `dpdf_request_set_page_boundary` (same ABI). `_NONE` (0) stands for Python's None where a call had `_or_null`:
  `layout_or_null`, `mode_or_null`, `style_or_null` and `page_size_name_or_null` are now `layout`, `mode`,
  `style`, `page_size_name`. `dpdf_picture_t.colorspace` is a `dpdf_colorspace` (offsets unchanged: the `int32_t`
  sits in the slot the pointer had, before the 8-aligned `data`).
- **IC4, the category chosen:** a number outside its set is `DPDF_ERR_INVALID_ARGUMENT`, as an unknown `DPDF_BOX_*`
  is for `dpdf_page_box`, and it is checked before the edit, after the read-only and page-number checks
  (`value_name` in `src/capi/docling_pdf.cpp`, one table of engine names per set; the engine is unchanged).
  Consequence in the rows: the refused draw_text, set_page_layout, set_page_mode and set_page_label of an unknown
  value now leave `is_modified` 0 (the engine's refusal had set it). The table of contents checks the font after
  the no-outline return and the size checks, where the engine checked it.
- **The 14 standard fonts** of the header's `draw_text` comment were 12: the engine writes no Symbol or
  ZapfDingbats (`src/edit/page_ops.h:666-672`). `DPDF_FONT_*` lists the 12; the header and C++ comments say so.
- **C++** (`include/docling_pdf.hpp`): `enum class PageBox`, `PageLayout`, `PageMode`, `PageLabelStyle`,
  `ObjectStreams`, `StandardFont` (lower-case enumerators as `PageBoundary`, values the C numbers); `set_page_box`,
  `set_page_layout`, `set_page_mode` (`std::optional<…>`, nullopt removes), `set_page_label` (style
  `std::optional<PageLabelStyle>`), `set_output_options`, `draw_text` and `add_table_of_contents` take them, with
  the old defaults. **Not typed yet:** `Picture::colorspace` and the name in `PageSize` stay strings (mapped to the
  numbers in `add_images` and `page_size_args`), because `native.cpp` builds a `Picture` by aggregate
  initialisation with a `std::string` and takes `std::optional<dp::PageSize>` as a nanobind argument; typing
  them would change `native.cpp`. 7b types both with it.
- **Rust:** `rust/docling-pdf-sys/src/bindings.rs` by hand in bindgen's order (the 44 constants after
  `DPDF_PERMIT_ALL`, the 8 type aliases after `dpdf_status`, the parameter types and names). The public API of
  `rust/docling-pdf` is unchanged; `editor.rs` maps the strings to the numbers (`set_value`, `catalog_name_value`,
  `FONT_NAMES`; an unknown name is -1, so `InvalidArgument`).
- **Runners and rows:** `c_consumer.c` (`set_value`, the name tables) and `test_sdk_conformance.cpp` (`set_value`,
  `font`) map a row's name to the number; `#n` passes the number n. The 9 unknown-name rows (`editor.tsv` 58, 213,
  226, 340, 341, 346; `editor4f.tsv` 317, 341, 343, now shifted) expect `invalid_argument` and, where it changed,
  `is_modified` 0. 14 new rows pass `#n` outside each set (past the end for all eight; 0 where 0 is not in the
  set). No output row changed: every digest, text, geometry and info row passed unchanged on the first run.
- **Python:** `native.cpp` and `docling_pdf/` unchanged; the stub regenerates equal. An unknown string now raises
  `InvalidArgumentError` (was `InvalidEditError`), through the C++ string forms, with a message naming the number
  (`unknown page layout -1`), not the name. Two tests asserted the old category and now assert the new one
  (`test_unit_pdf_editor.py::test_viewer_settings`, `test_unit_native_editor.py::test_images_take_prepared_pictures`).
- **Public functions:** 206 `DPDF_API` declarations in the header before and after (+1 private); no symbol added
  or removed, `.exp` / `.map` unchanged (`check_exports` passes).

### What ran

Build dir `/tmp/step5c3/build-7a` (fresh: Release, C API, threaded tests, Python module), package copy
`/tmp/step5c3/pkg-7a` (`/tmp/step5c3/pkg-7a.sh <repo>`), cargo target `/tmp/step5c3/cargo-target-7a`.

| Check | Commit 1 |
|---|---|
| build | ok, no warning |
| ctest (`-j1`, B110) | 14/14 |
| C runner, its comma-locale run, C++ runner | **1,249 rows, 0 failures each** (1,235 before) |
| `cargo test` 1.100.1 | 27 passed |
| `test_unit_native_conformance.py` on `pkg-7a` (`PYTHONPATH`, `--import-mode=append`) | **1,275 passed** (1,261 before) |
| Python editor tests (`test_unit_native_editor`, `test_unit_pdf_editor`, `_navigation`, `_safety`, `test_unit_python_editor`, `test_unit_pdf_compat`) | 235 passed, 3 failed: the three `_safety` subprocess tests, which fail the same way on `pkg-q93` (backlog 1 of agent 2b) |
| stub regenerated (`nanobind.stubgen`), equal to the committed one | yes |
| `pre-commit run --files` on the commit's files | clean |

**Fails without the change:** with `value_name`'s category set back to `DPDF_ERR_INVALID_EDIT` (the old category),
21 of the 23 value-set rows fail in both the C and the C++ runner (`status invalid_edit, expected
invalid_argument`); the other two, a page size `#6`, are checked by `page_size_arg`'s own range.

### Backlog candidates (L42: not fixed)

1. `cargo clippy --all-targets` warns twice in `rust/docling-pdf/tests/conformance.rs` (negated comparisons on
   floats); not touched here.
2. B43 stands for the other draw_text refusals (size, colour): `is_modified` still turns 1.

### Hand-over for agent 7b

**C++ string forms kept** (`include/docling_pdf.hpp`, each commented "Q84: agent 7b removes"), all used by
`src/python/native.cpp` only (the C++ runner and tests use the typed calls):

| String form | Typed call |
|---|---|
| `set_output_options(bool, const std::string&, bool)` | `set_output_options(bool = true, ObjectStreams = preserve, bool = false)` |
| `set_page_box(int, const std::string&, const Rect&)` | `set_page_box(int, PageBox, const Rect&)` |
| `draw_text(int, const std::string&, double, double, double, const std::string& font, const std::array<double, 3>&)` | `draw_text(…, StandardFont = helvetica, …)` |
| `set_page_layout(const std::optional<std::string>&)`, `set_page_mode(…)` ("/" optional, "" removes) | `set_page_layout(std::optional<PageLayout>)`, `set_page_mode(std::optional<PageMode>)` |
| `set_page_label(int, int, const std::optional<std::string>&, const std::optional<std::string>&, std::optional<int>)` | `set_page_label(int, int, std::optional<PageLabelStyle> = nullopt, …)` |
| `add_table_of_contents(int, const std::string&, const std::string& font, double, std::optional<int>, const std::optional<PageSize>&)` | `add_table_of_contents(…, StandardFont = helvetica, …)` |

With them go `detail::value_of` and `PdfEditor::font_of`. Still strings, to type together with `native.cpp`:
`Picture::colorspace` (add `enum class Colorspace` on `DPDF_COLORSPACE_*`) and `PageSize`'s `std::string`
alternative (add `enum class PageSizeName` on `DPDF_PAGE_SIZE_*`; `page_size_args` lower-cases the name now);
then the C++ runner's `picture()` and page-size token in `test_sdk_conformance.cpp` move to them. While both
forms exist, `set_page_layout(std::nullopt)`, `set_page_mode(std::nullopt)` and a five-argument `set_page_label`
with a literal `std::nullopt` style are ambiguous in C++; removing the string forms ends that.

**Python call sites** (`src/python/native.cpp`): `Picture.__init__` 1413-1428 (colorspace `std::string`),
`set_output_options` 1487-1491, `set_page_box` 1524-1526, `draw_text` 1579-1582, `set_page_layout` /
`set_page_mode` 1640-1645, `set_page_label` 1652-1657, `add_table_of_contents` 1912-1917, `add_images` 1923-1926
(`dp::PageSize`). Python layer: `docling_pdf/pdf_editor.py` 196-209 (`draw_text`), 307-325
(`add_table_of_contents`), 350-357 (`add_image`'s pictures); `docling_pdf/_pdf_images.py` 28, 89-92, 133-136
(`Picture.colorspace`); `docling_pdf/compat/pypdf/_page.py` 367 (`set_page_box`); `docling_pdf/compat/pypdf/_compat.py`
696-707 (`set_page_layout`, `set_page_label`); the stub `docling_pdf/_native.pyi`; the runner
`tests/test_unit_native_conformance.py`; the two tests above.

**Rust call sites** (`rust/docling-pdf/src/editor.rs`): `PageSize::Name(&str)`, `Picture::colorspace: &str`,
`set_output_options(object_streams: &str)`, `set_page_box(box_name: &str)`, `draw_text(font: &str)`,
`set_page_layout(Option<&str>)`, `set_page_mode(Option<&str>)`, `set_page_label(style: Option<&str>)`,
`add_table_of_contents(font: &str, …)`, `add_images` (page size, colorspace), and the helpers `set_value`,
`catalog_name_value`, `FONT_NAMES`, `page_size_args`; the doc comment of `draw_text` still says "14 standard
fonts". Runner `rust/docling-pdf/tests/conformance.rs` 937, 994, 1015, 1050, 1074-1078, 1234, 1252, 1449-1460,
1817; `lib.rs` 75 re-exports `PageSize`.

**The `#n` rows** (14, in `editor.tsv` and `editor4f.tsv`) pass a number outside a set. Python and Rust pass them
today as an unknown name (-1, `InvalidArgument`); with typed enums neither binding can hold the number, so 7b
decides how its runners read them (skip them, or expect the binding's own refusal) and says so in the rows'
comment.

**Spec** (`docs/api/spec.md` §11, 7b's enum tables): the rows still show strings and `INVALID_EDIT` for an
unknown value, e.g. `set_output_options` (:1285), `set_page_box` (:1308), `draw_text` (:1315, "14 standard
fonts"), and the layout, mode, label, contents and images rows; §1.3's "an option value it does not know" is now
`INVALID_ARGUMENT` for every value set.

## Agent 9a — IPY1, IPY2, IPY4, IRS1, Q90's README note, Q91 (L244, L245)

### Commits

- `de35eb0` feat(python): Rect inputs, positional obvious arguments, typed to_pil (IPY1, IPY2, IPY4, L244)
- `84d1285` feat(rust): From<&Error> for Error, so r.page()? compiles (IRS1, L244)
- `4ec0fdd` fix(app): run_scaling's page error names the file again; README notes the CSV shifts (Q90, Q91, L244)
- the docs commit with this section

### What changed

- **IPY1** (`src/python/native.cpp`, `docling_pdf/pdf_editor.py`). One `rect_arg` (`std::variant<dp::Rect,
  std::array<double, 4>>`, by value, so it is read without the GIL) and `rect_of` serve every editor rect input:
  `set_page_box`'s `bounds`, `add_link`, `add_text_field`, `add_checkbox`, `add_choice_field`, `add_signature_field`,
  `add_radio_group`'s buttons and `update_form_field`'s `rect`; the Python layer's `add_uri` turns a `Rect` into its
  four numbers. The stub reads `Rect | Sequence[float]`. `add_radio_group`'s `buttons` is typed
  `Mapping[str, Rect | Sequence[float]]` (a `nb::mapping` iterated by `items()`): with `dict[...]` the union made
  the conformance runner's typed `dict[str, Sequence[float]]` fail `mypy` (dict is invariant), and a typed
  `dict[str, list[float]]` failed already before. A list or a `str` for `buttons` stays a `TypeError` (one check,
  as the `dict` parameter refused them). Additive.
- **IPY2**, the 20 calls whose one or two obvious arguments are now positional or keyword (the rest stays
  keyword-only): `rotate_page(page_no, angle)`, `set_page_rotation(page_no, angle)`, `add_page(page)`,
  `add_annotation(page_no, annotation)`, `remove_annotations(subtypes=None)`, `get_object(object_id, *, depth)`,
  `add_metadata(infos)`, `set_xmp_metadata(packet)`, `set_page_layout(layout)`, `set_page_mode(mode)`,
  `set_viewer_preferences(preferences)`, `remove_outline_item(item_id)`, `update_form_field_values(fields, *,
  flatten)`, `remove_form_field(name)`, `add_attachment(filename, data, *, …)`, `get_attachment(name)`,
  `remove_attachment(name)`, `add_js(javascript, *, name)`, `encrypt(user_password, owner_password=None, *, …)`
  (native and the Python layer) and `write_to_path(path)`. Spec §1.9's keyword-only sentence lists them and the
  rect rule; `get_object`, `set_xmp_metadata`, `encrypt`, `set_viewer_preferences`, `add_annotation` and
  `write_to_path` in the same bullet are written positionally; `add_uri`'s rect in the Python-editor bullet.
  `pdf_editor.py`'s example is `rotate_page(1, 90)`. The existing test that asserted `rotate_page(1, 90)` is a
  `TypeError` now asserts it for `set_page_label`'s style.
- **IPY4.** `nb::sig("def to_pil(self) -> PIL.Image.Image")`; the stub gains `import PIL.Image`.
- **IRS1** (`rust/docling-pdf/src/error.rs`). `impl From<&Error> for Error` (a clone) and a unit test that
  propagates a borrowed error with `?`. Spec §1.10's Run bullet says so. The crate's example keeps its `match`
  (it prints the page error and goes on).
- **Q90 (a).** `scripts/benchmarking/README.md`: schema 2 stays; the two shifts inside their stages (the decode and
  cell steps are the decoder's own timer; `render_page_s` includes the canvas copy) and a failed page's
  `make_page_decoder_s` of 0. `update_performance_docs.py --check` covers `docs/performance_benchmarks/` only
  (74 files, byte count unchanged by the edit), so no `publication.json` hash changed.
- **Q91 (a)** (`app/run_scaling.cpp`). The message is rebuilt in the engine's form: the SDK's prefix
  `Error decoding page N of <id>: ` is dropped and `Error decoding page N of <file>: ` (parse modes) or
  `Error rendering page N of <file>: ` (render modes, as the old renderer wrote) put in front of the rest.
  Before (`928a236` … this commit's parent), render mode: `Error decoding page 2 of 1: form XObject `/Fm0` draws
  itself`; after: `Error rendering page 2 of /tmp/step5c3/rs-corpus/form_cycle.pdf: form XObject `/Fm0` draws
  itself`, the same line as the pre-port binary (`895e201`).

### What ran

Build dir `/tmp/step5c3/build-9a` (fresh: Release, C API, threaded tests, Python module, the venv's Python and
nanobind), package copy `/tmp/step5c3/pkg-9a` (`/tmp/step5c3/pkg-9a.sh <repo>`), cargo target
`/tmp/step5c3/cargo-target-9a`. Python tests ran from `/tmp` with `PYTHONPATH=/tmp/step5c3/pkg-9a`,
`--import-mode=append` and `--rootdir <repo>` (the three `_safety` subprocess tests then pass).

| Check | Result |
|---|---|
| build | ok, no warning |
| stub regenerated (`nanobind.stubgen` on `pkg-9a`), committed; regenerated again after the last edit | equal |
| `test_unit_native_conformance.py` | 1,275 passed |
| editor tests (`test_unit_native_editor`, `test_unit_pdf_editor`, `_navigation`, `_safety`, `_render`, `test_unit_python_editor`, `test_unit_pdf_compat`) with the conformance runner | 1,524 passed |
| the two new Python tests on `pkg-7a` (the parent's binding) | both fail (`TypeError`: `rotate_page`, `set_page_box`) |
| `mypy --strict` on a probe (a `Rect` into `add_link`, `set_page_box`, `add_text_field`, `add_radio_group` mixed and as `dict[str, list[float]]`, `update_form_field`, `add_uri`; `rotate_page(1, 90)`, `write_to_path("x")`, `encrypt("pw")`; `to_pil().save`) | 0 errors in the probe; on `pkg-7a` 10 (`incompatible type "Rect"`, `Too many positional arguments`, `"object" has no attribute "save"`) |
| `cargo test` 1.100.1 | 28 passed (27 + 1); without the impl the unit test does not compile (E0277) |
| `cargo fmt --check`, `cargo clippy` | clean but the two known warnings in `tests/conformance.rs` |
| `run_scaling` on `/tmp/step5c3/rs-corpus` (agent 1b's four forms plus the cap form, `rs-run.sh`) against `rs-old` (`895e201`) | `rs-compare.py`: EQUAL; every failed page's `error_message` byte-equal to the old binary's in all five forms (18, 0, 6, 6, 11 pages); against `rs-new` (1b) they differ |
| `update_performance_docs.py --check` | OK, 74 files |
| `pre-commit run --files` on each commit's files | clean |
| ctest | not run: no C ABI, C++ header or engine change |

### Backlog candidates (L42: not fixed)

1. More editor calls have an obvious argument that stays keyword-only: `insert_page(page)`, `get_page_no(page)`,
   `get_pages_showing_field(name)`, `add_named_destination(title, page_no)`, `set_need_appearances_writer(state)`,
   `move_outline_item(item_id)`, `set_page_box(page_no, box, bounds)`. Additive whenever wanted.
2. `docling_pdf.compat.pypdf`'s `add_uri` and annotation rects take sequences only (pypdf's shapes; not the
   editor's `Rect`).
3. The stub itself fails `mypy --strict` when checked as source (28 errors: untyped parameters, bare
   `PathLike` and `dict`), before and after; a consumer's own strict check is not affected.
4. `run_scaling` reads the SDK's page-error prefix by its text (`Error decoding page N of `); if the SDK's wording
   changes, the whole SDK message follows the engine's prefix instead (no crash, a doubled prefix).

### Hand-over for agent 7b

- `native.cpp`'s value-set parameters are untouched (still the C++ string overloads 7a listed); line numbers moved
  by about +10 from 7a's table (`rect_arg` near the top, the `to_pil` sig). The positional changes do not touch a
  value-set argument except `set_page_layout(layout)` and `set_page_mode(mode)`: they keep the positional form with
  the typed enum.
- `add_radio_group` now takes `const nb::mapping&` and iterates `items()`; `rect_of(const rect_arg&)` is the one
  rect conversion.
- The stub is current at `de35eb0`; regenerate it after the enums (`python -m nanobind.stubgen -q -m
  docling_pdf._native -o docling_pdf/_native.pyi` on the package copy, then copy it back). Spec §1.9's Editor bullet
  was edited here (the IPY2 list, the rect rule); 7b's enum tables are in §11, not touched.
- Rust: only `error.rs` changed (the `From` impl and a `#[cfg(test)] mod tests`, the crate's first unit test).

## Agent 7b — Q84's typed value sets in C++, Python and Rust (L244, L245, L247)

### Commits

- `bb0b724` feat(api): typed value sets in C++ and Python; the string overloads go (Q84, L244)
- `a68bc0b` feat(rust): typed value sets for the editor (Q84, L244)
- the docs commit with the spec's value-set tables and this section

### What changed

- **C++** (`include/docling_pdf.hpp`). `enum class PageSizeName` (`DPDF_PAGE_SIZE_*`) and `enum class Colorspace`
  (`DPDF_COLORSPACE_*`) type the last two sets: `PageSize = std::variant<PageSizeName, std::array<double, 2>>`,
  `Picture::colorspace = Colorspace::rgb`. The six string overloads 7a kept, `detail::value_of`, `font_of` and the
  then unused `<cctype>` are gone; the `std::nullopt` ambiguity 7a noted ends with them. The C++ runner
  maps its page size token (any case, as `c_consumer.c`) and colorspace token to the enums.
- **Python** (`src/python/native.cpp`). The eight enums are bound as `nb::enum_` in `PageBoundary`'s style
  (`PageBox`, `PageLayout`, `PageMode`, `PageLabelStyle`, `ObjectStreams`, `PageSizeName`, `Colorspace`,
  `StandardFont`; lower-case members, the C numbers) and re-exported lazily by `docling_pdf`. **Enum only, no
  string:** the module's typed-enum parameters (`page_boundary`, `encrypt`'s `algorithm`, `text(mode=)`) take the
  enum only and the compat layer maps `encrypt`'s algorithm names, so the editor calls follow them; a `str` is a
  `TypeError` (nanobind also takes an `int` that is a member's number). Stub regenerated and committed.
  `docling_pdf.PdfEditor` (`draw_text`'s font, the page sizes; `_page_size` passes a `PageSizeName` through, a
  `str` to the native refusal) and `_pdf_images` (`Colorspace`) pass the enums. The pypdf compat writer maps
  pypdf's names: `set_page_layout` (the `/` optional, as the old native call), `set_page_label`'s style, the box
  setters (`PageBox[name]`); an unknown one raises `InvalidArgumentError("unknown page layout '/Sideways'")`, the
  value named (L247 (2)). The editor guides (`docs/editing/*.md`) use the enums.
- **Rust** (`rust/docling-pdf`). The eight `pub enum`s (`#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]`,
  `#[repr(i32)]`, the C numbers; CamelCase, `PageMode::UseOc`) in `editor.rs`, re-exported; `set_output_options`,
  `set_page_box(page_no, page_box: PageBox, …)`, `draw_text`, `set_page_layout` / `set_page_mode` (`Option`),
  `set_page_label` (`Option<PageLabelStyle>`), `add_table_of_contents`, `PageSize::Name(PageSizeName)` (so
  `PageSize` loses its lifetime) and `Picture::colorspace` take them; `set_value`, `catalog_name_value`,
  `FONT_NAMES` and the "14 standard fonts" comment are gone. No `#[non_exhaustive]` (Q94, agent 8).
- **Runners** (L247 (1)). Python (`_VALUE_SETS`, `_value`, `_typed`) and Rust (`member`, the name tables) map a
  row's engine name to the member. A token naming no member, an unknown name or `#n`, marks the row C and C++ only:
  there was no per-language mark in the rows, so the token itself is the mark. Python checks that the binding
  refuses it (`TypeError`) and skips the row (`pytest.skip`, visible in the summary); Rust counts it and does not
  compare its result (`OUTSIDE_ENUM`; the summary line prints the count). 26 rows: the 14 `#n` rows and 12
  unknown-name rows (`editor.tsv` 61, 218, 233, 349, 351, 357; `editor4f.tsv` 308, 314, 318, 336, 345, 349). One of
  them, `editor4f.tsv` 308 (`b5` on a document without an outline, `ok 0 0`: the size is not checked), could not
  have used the old rule "the row must expect `invalid_argument`", which is why the unknown names join the `#n`
  rows rather than Python's `_BindingRefused`. `editor.tsv`'s Q84 comment says so.
- **Spec.** §11 "Value sets": one table (enum, C type and prefix, numbers with the C++ and Python names and the
  PDF name, the spelling rule per language); the eight affected §11 rows (C, C++ and Rust signatures, the error
  column: a value outside its set is `INVALID_ARGUMENT`, no longer `INVALID_EDIT`); `dpdf_page_box` and
  `dpdf_page_view_box` take `dpdf_box`; §1.3 rows 10 and 20; §1.9 (the enums, `Picture`'s default, the Python
  editor's page size, the compat mapping); §1.10 Inputs; §10 the C-and-C++-only rule, and Rust's count of
  refused inputs, which was 6 before this change (the spec said 5).
- **No output changed:** every digest, text, geometry and info row passed unchanged in all four runners.

### What ran

Build dir `/tmp/step5c3/build-7b` (fresh, 9a's flags), package copy `/tmp/step5c3/pkg-7b` (`pkg-7b.sh <repo>`),
cargo targets `/tmp/step5c3/cargo-target-7b` and `-7b-175`. Python tests from `/tmp` with `PYTHONPATH`,
`--import-mode=append`, `--rootdir <repo>`.

| Check | Result |
|---|---|
| build | ok, no compiler warning |
| ctest (`-j1`, B110) | 14/14 |
| C runner, comma-locale C runner, C++ runner | 1,249 rows, 0 failures each |
| `test_unit_native_conformance.py` | 1,249 passed, 26 skipped (C and C++ only; 1,275 before) |
| editor and compat tests (`test_unit_python_editor`, `test_unit_pdf_editor`, `_navigation`, `_safety`, `_render`, `test_unit_native_editor`, `test_unit_pdf_compat`) | 250 passed (249 + 1 new) |
| the new compat test with the old compat layer | fails (`TypeError` from the typed `set_page_layout`) |
| stub regenerated after the last edit | equal to the committed one |
| `cargo test` 1.100.1 and 1.75 | 28 passed each; the runner prints 1,249 rows, 0 failures, 6 refused inputs, 26 rows C and C++ only |
| `cargo fmt --check`, `cargo clippy --all-targets` | clean but the two known warnings in `tests/conformance.rs` |
| `pre-commit run --files` on the changed files | clean |
| the guides' snippets (imports and calls) on `pkg-7b` | run |

### Backlog candidates (L42: not fixed)

1. nanobind accepts an `int` that is a member's number for an enum parameter (`set_page_layout(2)`), for the
   older enums too (`page_boundary=1`); the stub says enum only. Harmless; say so in §1.9 or refuse it.
2. `test_unit_pdf_editor_safety.py::test_rejected_contents_page_leaves_page_tree_and_handles_unchanged[font]`
   now meets a `TypeError` before the native call (a font outside the enum cannot be passed), so that case checks
   nothing beyond the binding; the `label` case still exercises the engine's refusal.
3. `docling_pdf.compat.pypdf`'s writer has no `set_page_mode` (pypdf has one); not added here.

### Hand-over for agent 8

- Q85 `struct_size`, IC1's flags word, ICPP1, IC8: no overlap with this change; the three editor input structs are
  untouched (`dpdf_picture_t.colorspace` is a `dpdf_colorspace` since 7a, its slot unchanged).
- Q94 (unknown *output* values): the eight input enums here are plain (`#[non_exhaustive]` not added; they are
  inputs, the library never returns them). Rust's output enums are in `page.rs`, `info.rs`; Python's in
  `native.cpp` next to the new ones.
- Spec: §11's "Value sets" paragraph and table are new (before the first editor table); agent 10 owns the spec
  next.
- Commits carry `Signed-off-by` only: the owner's standing rule (no co-author trailer) overrides the brief's
  `--trailer`.

## Agent 8 — Q85's `struct_size`, IC1, Q94's newer output values, ICPP1, IC8 (L244, L245)

### Commits

- `4181979` fix(api): a clear glyph cache message; page() on a temporary result (IC8, ICPP1, L244)
- `a2f825a` feat(api): overlay flags and struct_size in the editor input structs (IC1, Q85, L244)
- the last commit: Q94 in C++, Python and Rust, and this section

### What changed

- **IC8** (`src/render/glyph_bbox_cache.h`). The cache's `reserve` failure (`std::length_error` "vector" past the
  vector's limit, `std::bad_alloc` below it) is rethrown as `glyph_bbox_cache::capacity_error`, a `std::bad_alloc`
  whose message is `glyph_bbox_cache_capacity <n> is too large: cannot reserve the cache`. The category stays
  `INTERNAL` on the C route (`guarded`) and, as a `bad_alloc`, on the page-error route too (`page_error.h` maps it
  to `INTERNAL`; a `length_error` went to `UNKNOWN` there before). `slice.tsv`'s row at 2^61 checks the status
  only and is unchanged. The C++ runner's new `cache_message_case` checks the category and the message.
- **ICPP1** (`include/docling_pdf.hpp`). `PageResult::page()` and `error()` return a copy (`Page`, a retain;
  `std::optional<Error>`), not a reference. **Not the brief's `&&`-deleted overload:** the finding's own shape,
  `const Page& p = run.next()->page();`, calls `page()` on an lvalue (`std::optional::operator->` has no
  ref-qualified form), so a deleted `const&&` overload compiles it unchanged (probed); only a by-value return
  removes the dangling reference there (lifetime extension). `error()` loses `noexcept` (copying the message can
  throw). Every existing caller compiles unchanged (`app/run_scaling.cpp:881`, `native.cpp`, the runners). Two
  `static_assert`s in the C++ runner (`test_sdk_conformance.cpp:40-41`) are the compile check.
- **IC1** (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`). `dpdf_editor_overlay_page(editor, page_no,
  source_page, uint32_t flags, ctm_or_null, err)` with `DPDF_OVERLAY_UNDER 0x1`, `_FIT 0x2`, `_CROP 0x4`,
  `_EXPAND 0x8`. **Choice:** the bit is UNDER, not OVER, so 0 is the bindings' defaults (over, no fit, no crop, no
  expand), as C callers write 0 for "nothing special"; the owner may prefer OVER (one line per binding). An unknown
  bit is `INVALID_ARGUMENT` before the edit. C++ `OverlayOptions`, Python's keywords and Rust's `OverlayOptions`
  are unchanged and build the word inside. The C runner's row grammar is unchanged.
- **Q85 (a)** (`include/docling_pdf.h`, `src/capi/docling_pdf.cpp`). `uint32_t struct_size` first in
  `dpdf_outline_item_t`, `dpdf_field_changes_t`, `dpdf_picture_t`. The ABI had no size-checked struct, so the usual
  pattern: a size below `sizeof` is `INVALID_ARGUMENT` (`"item->struct_size is 0, less than sizeof (72)"`); a larger
  one is read up to the members known, and `add_images` walks its array at the first picture's `struct_size`
  (each picture must have the same). The new member fills padding: only `fields` (outline, field changes) and
  `width`… (picture) move by 4, no struct's size changes. The C++ SDK and the Rust crate set it (`sizeof`,
  `size_of`); Python goes through the C++ SDK. `bindings.rs` edited by hand (the three structs, their layout
  tests from a C `offsetof` probe, the overlay signature, four `DPDF_OVERLAY_*` constants).
- **Q94.** C++ (`docling_pdf.hpp`): no change needed: the four `enum class`es have `std::int32_t` as their
  underlying type, the getters `static_cast`, and the SDK has no `switch` or `to_string` over them (the C++
  runner's name maps are runner-only); a `static_assert` holds it. Python (`native.cpp`): the four enums get a
  `_missing_` that makes one pseudo-member per unknown int (`ImageFormat(99)`: name `unrecognized_99`, value 99,
  the same object each time, not in `list(ImageFormat)`); the six getters (`Image.format`,
  `EncodedImage.format`, `.color_model`, `Encryption.stream_method`, `.string_method`, `.file_method`) convert
  through the enum (`output_enum`) instead of nanobind's caster, which raised `ValueError`; the stub is
  unchanged. Rust: `PixelFormat`, `ImageFormat`, `ColorModel`, `EncryptionMethod` are `#[non_exhaustive]` with
  `Unrecognized(i32)` (`Unknown` and `Other` are taken by C values); `from_code` per enum replaces the four
  `panic!`s; `PixelFormat::code()` (the render config passes it) and `EncryptionMethod::code()` (the runner
  printed `as i32`, no longer allowed) are public. The Rust runner now runs `format=2` as
  `PixelFormat::Unrecognized(2)` (the C check refuses it, as the row expects).
- **No document output changed:** every row passed unchanged in the four runners.

### What ran

Build dir `/tmp/step5c3/build-8` (fresh: Release, C API, threaded tests, Python module, `nanobind_DIR`), package
copy `/tmp/step5c3/pkg-8` (`pkg-8.sh <repo>`), cargo targets `/tmp/step5c3/cargo-target-8` and `-8-175`. Python
from `/tmp` with `PYTHONPATH`, `--import-mode=append`, `--rootdir <repo>`.

| Check | Commit 1 | Commit 2 | Commit 3 |
|---|---|---|---|
| build | ok, no warning | ok, no warning | ok, no warning |
| ctest (`-j1`, B110) | 14/14 | 14/14 | 14/14 |
| C, comma-locale C, C++ runners | 1,249 rows, 0 failures each | same | same |
| `test_unit_native_conformance.py` | 1,249 passed, 26 skipped | same | 1,250 passed, 26 skipped (+1 new) |
| Python editor tests (`native_editor`, `pdf_editor`, `_navigation`, `_render`, `python_editor`, `pdf_compat`; `editor_parity` in 3) | — | 217 passed | with the conformance file: 1,435 passed, 27 skipped |
| `cargo test` 1.100.1 | 28 | 28 | 30 (+2 unit tests); the runner: 1,249 rows, 0 failures, 6 refused inputs, 26 C and C++ only |
| `cargo test` 1.75 | — | — | 30 |
| `cargo fmt --check`, `clippy --all-targets` | — | clean but the two known runner warnings | same |
| stub regenerated | equal | equal | equal |
| `pre-commit run --files` | clean | clean | clean |
| public `dpdf_*` functions | 206 + 1 private | 206 + 1 private | 206 + 1 private |

**Fails without the change:** IC8: the old cache header gives `FAIL (slice.pdf glyph cache message): got: vector`.
ICPP1: the runner does not compile against the old header (both `static_assert`s). IC1 and Q85: with the overlay
bit check, the `struct_size` check and the stride turned off, the C runner's typed spec case fails five times
(`status ok, expected invalid_argument` for the overlay bit, `add_outline_item`, `update_form_field`,
`add_images`; `invalid_edit` for `update_outline_item`) and "a refused typed spec modified the document"; with
only the stride off, `add_images, a larger struct_size: invalid_argument: pictures->struct_size is 0`. Q94: with
the `panic!` arms back, both Rust unit tests fail; the Python test on `pkg-7b` fails with `ValueError: 99 is not a
valid PixelFormat`. The C++ `static_assert` for Q94 holds without a change (none was needed).

### Backlog candidates (L42: not fixed)

1. `PixelFormat` is an input too (`RenderConfig.format`): Rust users can now pass `Unrecognized(n)`, refused by
   the C check as `INVALID_ARGUMENT`; Python's `RenderConfig(format=PixelFormat(99))` is a nanobind `TypeError`.
   Both are refusals; noted for §7's wording.
2. The C++ runner's `encoded` maps (`formats.at`, `models.at`) would throw `std::out_of_range` on a newer value:
   runner only, the library has none today.
3. `glyph_bbox_cache` still reserves 8 bytes per entry before the first glyph (B109's other part, unchanged).

### Hand-over for agent 10

The spec must describe (all in agent 10's files; header comments of these declarations are done):
- `include/docling_pdf.h:753-766`: `DPDF_OVERLAY_UNDER/_FIT/_CROP/_EXPAND` and the new
  `dpdf_editor_overlay_page(…, uint32_t flags, const double* ctm_or_null, err)`; spec §11's row
  (`spec.md:1361`) still shows the four booleans; its error column gains "an unknown `DPDF_OVERLAY_*` bit".
- `include/docling_pdf.h:819`, `:884`, `:919`: `struct_size` in the three structs, the rule (less than `sizeof`:
  `INVALID_ARGUMENT`; more: read up to the known members; `add_images`' stride), and in the spec rows that list
  the struct members (`spec.md:1433` for `dpdf_picture_t`, the outline and field-change rows); §1.6's "the only
  public structs" sentence is out of date (it already was).
- `include/docling_pdf.hpp:1479`, `:1484`: `Page page() const`, `std::optional<Error> error() const` (by value;
  §1.8's borrow rule can say why: a `const&` bound to `run.next()->page()` is now safe).
- Q94's §1.6 sentence and the per-binding behaviour: C++ keeps the number; Python
  `ImageFormat(99)` is `ImageFormat.unrecognized_99` (`native.cpp:66-84`, `:810-815`); Rust
  `Unrecognized(i32)` on the four `#[non_exhaustive]` enums (`page.rs:771-796`, `:1013-1038`, `:1041-1066`,
  `info.rs:47-85`), `PixelFormat::code()`, `EncryptionMethod::code()`; spec:623's Rust variant list.
- `spec.md:1196` and `:1266`: Rust now runs `format=2` (as `PixelFormat::Unrecognized(2)`).
- IC8's message (§7 or §1.3, if the spec names render messages):
  `glyph_bbox_cache_capacity <n> is too large: cannot reserve the cache`, category `INTERNAL`.

## Agent 10 — the spec and header text for IC2, IC7, IC10, Q85, Q86, Q94 and agent 8's changes (L244, L245, L250)

### Commits

- `fdf12cd` docs(api): JSON read tables, struct_size, output enum growth (Q85, Q86, Q94, L244)
- the docs commit with this section

Text only: `docs/api/spec.md`, comments in `include/docling_pdf.h` and `include/docling_pdf.hpp`. Each statement was
checked against the code at `72d7821` (the code of `25dc0f7`).

### Where each item lives

| Item | Place |
|---|---|
| IC2 (the C rect forms) | spec §1.11 "`Rect`": the parser's four arguments (values in, pointers out), the editor's `double[4]` in and out, `set_page_box`'s four arguments |
| IC7 (the count for `decoded_image`) | header `dpdf_page_encoded_image_count` and `dpdf_page_decoded_image` comments; C++ `Page::decoded_image` comment; spec §7 encoded-image row, §9 `decoded_image` row (the count in each language) |
| IC10 | spec §1.2 first bullet (the two builders and `dpdf_error_t` have no retain); §1.3 (`dpdf_run_next`'s `OK` with `*err`); §1.8 wrapper list (`AnnotationTable`, `PdfEditorAnnotationTable`, `PdfEditorPage`); header: the handles' heading and `dpdf_error_t`'s comment |
| Q85 `struct_size` | spec §1.6 (the rule once: caller sets `sizeof`, smaller `INVALID_ARGUMENT`, larger read up to the known members, `add_images`' stride); §11 typed-spec paragraph, the three struct listings and their error columns |
| Q86 (b) the four JSON reads | spec §5.1 after the encryption-method table: "The JSON reads" (the common rules), `viewer_preferences`, the bounded view of a PDF value (shared with annotations), `structure_tree` (top level, element, kid); §11 after the editor reads table: `get_fields`; after the page views table: a view's `annotations`. Each row points to its table |
| Q94 | spec §1.6 "Output value sets may grow" (C, C++, Python `unrecognized_<n>`, Rust `#[non_exhaustive]` with `Unrecognized(i32)`, the two `code()`s); §1.9 Names; §5.1 encryption row's Rust variant list |
| IC1 overlay flags (Q96: UNDER kept) | spec §11 `overlay_page` row: the C signature, the four bits, 0 as every binding's default, the unknown-bit error |
| ICPP1 (Q95) | spec §1.8 Run bullet: `page()` and `error()` return a copy, and why |
| IC8 | spec §7 `glyph_bbox_cache_capacity` row: the message, category `INTERNAL` on both routes |
| Rust `format=2` | spec §10 (both sentences); §7 render config: Rust's `PixelFormat::Unrecognized(n)` is refused by the C check, Python's `PixelFormat(99)` is a `TypeError` (agent 8's backlog 1) |
| Stale lines | §1.6 "the only public structs" (stale since 4f.2); §7 "a format outside `PixelFormat` cannot be expressed" |

**The JSON tables against real output.** Keys from the writers: `pdf_catalog_ops::read_settings`
(`src/edit/catalog_ops.h:164-186`) and `pdf_object_json` (`src/edit/object_json.h:82-143`); `pdf_structure`
(`src/parse/qpdf/structure.h:115-410`); `pdf_form_ops::read` (`src/edit/form_ops.h:365-430`) with
`dpdf_editor_get_fields` (`src/capi/docling_pdf.cpp:3630`); `pdf_annotation_ops::read`
(`src/edit/annotation_ops.h:60-105`) with `dpdf_page_view_annotations` (`:3796`). Checked on agent 8's package copy
(`/tmp/step5c3/pkg-8`, a probe in `/tmp/step5c3/probe-10`): `docinfo.pdf` `info().viewer_preferences` and
`structure_tree`; `editor.pdf` `get_fields()` (also after `add_text_field` and `add_checkbox`); `slice.pdf`
`get_fields()` (`{}`) and `add_annotation`'s result; `destinations.pdf`, `annotations.pdf` and `content.pdf`
`get_page(1).annotations`. Each output equals its example and uses only the keys and types of its table
(`annotations.pdf` shows the `index` gap of a non-dictionary entry and a string kept inside `/Rect`). The structure
tree's rarer keys were sampled on the first 400 files of `tests/data/regression` (62 with a tree): every key and
type seen (`namespaces`, `bbox`, `ref`, `objref` kids, `attributes`, …) is in the tables; `expansion` is from the
code only. Q94's Python behaviour probed on the same copy (`ImageFormat(99)`, `EncryptionMethod(7)`, the
`RenderConfig` refusal).

### What ran

| Check | Result |
|---|---|
| build (`/tmp/step5c3/build-8` reused, incremental after the header comments) | ok, no warning |
| `pre-commit run --files` on the three files, then this file | clean |
| tests | none (text only) |

### Found wrong against the code (L42: not fixed in code)

1. The spec text fixed above: §1.6's struct list, §7's Rust format sentence, the `structure_tree` row
   (`role_map_ns` only when a namespace maps a role), the view `annotations` row (`"page"` on any annotation with a
   destination, not links only).
2. `get_fields` keeps the later of two fields with one fully qualified name, silently (`by_name[name] = …`, today's
   Python dict); written into the table. Backlog candidate if a duplicate name should be reported.
3. `pdf_annotation_ops::read`'s comment (`src/edit/annotation_ops.h:32-36`) lists the left-out keys without `/IRT`,
   which the code leaves out too; internal comment only.
4. Nothing contradicted a ledger decision.

### Hand-over for agent 6 (the freeze list)

- The four JSON reads now have a specified shape (§5.1, §11): freezing `get_fields`, `page_view_annotations` and
  the `DocumentInfo` reads freezes these keys. `add_annotation`'s returned JSON has the annotations shape; the raw
  objects (`get_object`, `trailer`, `root_object`) have no table (provisional in scoping §5.2 (3)).
- §1.6: the three input structs grow by appended members under `struct_size`, so the provisional ones
  (`update_outline_item`'s use, `dpdf_field_changes_t`, `dpdf_picture_t`) can be frozen later without a new struct;
  `dpdf_outline_item_t` is in the frozen `add_outline_item`.
- §1.6: the four **output** value sets are open within ABI 1. The spec says nothing on whether an **input** set
  (§11's eight, `PageBoundary`, `TextMode`, `LogLevel`, `DPDF_OVERLAY_*`) may gain a value within ABI 1 (an older
  library refuses it as `INVALID_ARGUMENT`); the freeze list may need a line or an owner question.
- Frozen as they stand: the two C rect forms (§1.11), the three handles without retain (§1.2), `dpdf_run_next`'s
  `OK` with `*err` (§1.3), `overlay_page`'s flags word, C++ `PageResult::page()` / `error()` by value.

## Agent 6 — the freeze list (L187 D2, L244 Q88, Q89, L245)

### Commit

- the docs commit with `review/step5c-part3-freeze-list.md` and this section (no code change)

### How the list was checked

The list covers the API at `340c1ba`: 206 public functions (148 core, 27 shim, 31 prov.) and the private export,
5 structs, 13 handle types, 10 typedefs, 27 constant sets (164 constants) and 2 macros. A script
(`/tmp/step5c3/freeze/check.py <repo> <list>`) compares the list's names with the header's declarations (every
`DPDF_API` line of `include/docling_pdf.h` and `src/capi/docling_pdf_private.h`, every `typedef` and every
`#define DPDF_…` with its number), the class counts with the summary, and each C++, Python and Rust name with the
three bindings' sources: none missing, none extra, no number different, every binding name found. The constant
table is generated from the header; the struct offsets come from an `offsetof` probe. The editor classes were
checked against a `git grep` of each name in `docling_pdf/compat/pypdf/`: every shim function of the inventory is
called there, no provisional one is.

Nothing in the code contradicts a ledger decision (Q84, Q85, Q86, Q88, Q89, Q94, Q95, Q96 are as decided).

### Open points

Section 7 of the list, each with facts and a recommendation: **Q97** input value sets growing within ABI 1
(recommended: yes, an old library refuses a new value as `INVALID_ARGUMENT`; Rust's input enums `#[non_exhaustive]`
before publication); **Q98** the output sets Q94 did not name (status codes may grow; run states, dtypes and
destination kinds closed; Rust's log-level fallback to `Fatal` to the backlog); **Q99** a table gaining a field, a
JSON read a key (yes, by addition only; `dpdf_column_t.reserved` stays 0); **Q100** `TIMINGS` names (only the six
the spec names are frozen); **Q101** marking provisional items (a header, spec and docs marker; a provisional C
function changes its parameters only under a new name); **Q102** the classes the owner has not seen
(`dpdf_text_release`, `dpdf_bytes_release` shim; all parser functions core; types and constants with their
functions: accept); **Q103** error message texts (not frozen).

## Agent 12 — the freeze rules and the provisional marks (Q97–Q103, L252, L253)

### Commits

- `546a2c1` feat(rust): input enums may grow (Q97, L252)
- the docs commit with this section: the freeze rules and the provisional marks (Q97–Q103, L252, L253)

### What changed

- **Q97 (a)** spec §1.6 "Input value sets may grow": every input set may gain values within ABI 1, an older library
  refuses a new one as `INVALID_ARGUMENT` before any change. Rust: `#[non_exhaustive]` on the eight editor enums,
  `PageBoundary`, `TextMode`, `LogLevel`, and also on the three other input enums `EncryptionAlgorithm`
  (`DPDF_ENCRYPT_*`), `CellKind` (`DPDF_TABLE_*` 1–3) and `Password` (`DPDF_PASSWORD_*`), which Q97's decision
  covers ("Rust's input enums") though the brief named eleven. No `match` needed a change (inside the crate a
  `match` stays exhaustive; the tests and the runner match on none). C++ (`enum class`) and Python (`enum.Enum`)
  need no change: a new member is source-compatible. Spec §1.10 "Inputs" says so.
- **Q98 (a)** spec §1.6 "The other output sets": status codes may grow (each binding's base error); run states,
  dtypes, destination kinds closed; the callback's log level as the input sets.
- **Q99 (a)** spec §1.6 "Tables and JSON reads grow by addition"; `dpdf_column_t.reserved` stays 0.
- **Q100 (a)** spec §8.6 and the `DPDF_TABLE_TIMINGS` header comment: the six step names frozen, the rest diagnostic.
- **Q103 (a)** spec §1.3: message texts are not frozen.
- **Q101 (a)** `PROVISIONAL` before each of the 31 provisional declarations of `docling_pdf.h`, in the comments of
  the two structs, the five value sets and the `DPDF_FIELD_*` bits, and one sentence in the header's top comment;
  spec §1.6 "Classes" (core, shim, provisional; the new-name rule; the release note; the baseline) and §11
  "Classes" (the provisional and shim lists, core the rest); C++ `// PROVISIONAL:` on the 31 methods and seven types;
  Python docstrings on the 30 `_native.PdfEditor` methods (`set_xmp_metadata` serves two C calls), `Picture` and the
  five enums (stub regenerated), and on the three `docling_pdf.PdfEditor` overrides (`draw_text`,
  `update_outline_item`, `add_table_of_contents`); Rust `/// Provisional:` on the 31 methods and seven types.
- Freeze list: §0, §1 (the baseline sentence), §2's rows, §5's last column, §7 (each question answered with its row).
- No document output changed: comments, docstrings and the Rust attribute only.

### What ran

Build dir `/tmp/step5c3/build-8` reused (it builds this tree), package copy `/tmp/step5c3/pkg-12`
(`pkg-12.sh <repo>`, the q93 recipe on build-8), cargo targets `/tmp/step5c3/cargo-target-12` and `-12-175`.

| Check | Commit 1 | Commit 2 |
|---|---|---|
| build | up to date (no C or C++ change) | ok, no warning (the header comments compile) |
| `cargo test` 1.100.1 | 30; the runner: 1,249 rows, 0 failures, 6 refused inputs, 26 C and C++ only | 30 |
| `cargo test` 1.75 | 30 | — |
| `cargo fmt --check`, `clippy --all-targets` | clean but the two known runner warnings | same |
| stub regenerated | — | equal to the committed one (twice) |
| `test_unit_native_conformance.py` | — | 1,250 passed, 26 skipped |
| `pre-commit run --files` | clean | clean |
| provisional marks (`/tmp/step5c3/agent12/check_provisional.py <repo>`) | — | OK |
| agent 6's `/tmp/step5c3/freeze/check.py` on the edited list | — | OK (206 + 1, classes 148/27/31) |

The marks check reads the freeze list's provisional set (31 functions, 7 types, 37 constants) and compares it, by
name, with what is marked in each place: the header (31, 7, 37), spec §11 (31, 7, the sets naming 37), C++ (31
methods, 7 types), the Python stub (30 methods, 6 classes; `FieldChanges` is keywords in Python), the
`pdf_editor.py` overrides of provisional methods (3), Rust (31, 7): none missing, none extra. A negative run (one
mark dropped in five places, one added in the header) reports each of the six.

### Backlog candidates (L42: not fixed)

1. Rust's log callback reports an unknown level as `LogLevel::Fatal` (`lib.rs`, the `_ => LogLevel::Fatal` arm of
   `log_trampoline`): a wrong level rather than the number; map it to the nearest known level or carry the number.
2. Python's log callback with an unknown level was not probed (no library sends one).
3. The binding-only `docling_pdf.PdfEditor.add_image` and `from_images` stand on the provisional `add_images` and
   are not marked (freeze list §1: binding-only items follow the package version); mark them if the owner prefers.

### Hand-over for agent 11 (the gate)

- Q97–Q103 are landed; nothing of L252 or L253 is open. The full suite runs at the gate; the marks check and agent
  6's check both pass on this tree.
- For the owner: the three extra `#[non_exhaustive]` enums (`EncryptionAlgorithm`, `CellKind`, `Password`) above.
- The ABI baseline (4.9) is 5d's; freeze list §1 now says it holds all 206 with their class and fails only on a
  change to a core or shim item.

## Gate (agent 11, the exit of part 3)

macOS arm64, Apple clang 21, the in-tree `.venv` (CPython 3.15), Rust 1.100.1 and 1.75. A fresh build at
`ec749bf` (no source change after it; the gate's only commit before this one is the README fix `96dc33c`) in
`/tmp/step5c3/build-11` (Release, C API, Python, threaded tests; the flags of `build-8`), a second fresh build with
the memory probe switch in `/tmp/step5c3/build-11p`, the package copy `/tmp/step5c3/pkg-11`, cargo targets
`/tmp/step5c3/cargo-target-11-*`. Scratch and logs under `/tmp/step5c3/gate-11/`.

### Parity with 7.28.0 (on the tip)

`parity.py` as part 2's gate: docling-parse 7.28.0 (PyPI), docling-core 2.110.0 and the tip's package copy in a
CPython 3.15 venv (`/tmp/step5c3/fix/venv-both`, the lazy-render report's). **Self-checks first, all passed:**
regression `10003567098752154021-14.pdf` p. 1: 21 perturbations caught; `offset_crop.pdf` p. 2 (mapped): 19;
`annotations.pdf` p. 1: 10; `images.pdf` p. 1: 7 (part 2's numbers). Then (A) render, regression `--threads 8
--decoded-images` (634 s, peak 4.1 GB); (B) defaults, regression `--threads 4`; (A) render, the bo767 sample
`--threads 4`; the two class-4 documents with `DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`; `link_check.py` on the
documents with a link difference. Render mode includes the lazy route (L236): one request without an eager render
per document, `render(1)`, `crop(<whole page>, 1)` and `render(2)` on the scale-2 pages, against the eager page.

| | Regression render (A) | Regression defaults (B) | bo767 sample (A) |
|---|---|---|---|
| documents / pages | 466 / 4,686 | 466 / 4,686 | 39 / 1,779 |
| load failures, page errors (new), page counts | none, none, equal | none, none, equal | none, none, equal |
| char / word / line rows | 8,988,360 / 1,604,971 / 305,404: identical | the same: identical | 2,252,957 / 370,612 / 99,228: identical |
| shapes, images, widgets, links (rows) | 596,313 / 18,740 / 316 / 3,197: identical but class 2 | identical but class 2 | 59,774 / 3,440 / 1 / 561: identical but class 2 |
| shape lines, connected bounds, marked, intersects, geometry (mapped) | identical; 153 pages mapped | the same | identical; 219 mapped |
| outline points / destination points / annotation table | 2,569 + 33 after the shift / 8,817, 0 defects / 11,361 rows, 0 defects | the same | 116 + 2 / 129, 0 defects / 562 rows, 0 defects |
| render scale 1, crop, scale 2 every 7th | 4,685 pages identical (the 4,686th: class 4) | not run (parse only) | 1,778 identical (+1: class 4) |
| `page.crop` at scale 1 and 2 | 552 pages, no difference | not run | 240 pages, no difference |
| **lazy against eager (L236)** | **1,781 pages, no difference** | not run | **404 pages, no difference** |

The class-4 documents with the limit raised: `ga-drivers-manual-2023-2024.pdf` (16 pages; lazy 16 pages) and bo767
`1165395.pdf` (326 pages; lazy 16 pages) identical in every table, pixel and crop but classes 1, 2 and 5.
`link_check.py`: **1,650 of 1,650** (11 regression documents) and **165 of 165** (4 bo767 documents) equal after the
old model's URL type. Decoded images (regression, 18,740 placements): 1,744 without a 7.28.0 Pillow image, 2,040
equal, 14,937 in part 2's six colour classes, 18 of another size and 1 refused (part 2's findings 1 and 2): the class
table is line for line part 2's.

**Every difference is in a class accepted before part 3, with part 2's counts:** class 1 (raw XMP, L87: 156
regression documents, 32 bo767), class 2 (raw link URIs, L141: 38 rows in 11 documents, 70 in 4), class 3 (4 pages,
99 placements `old_none_new_px`), class 4 (L3, the two documents above), class 5 (`geometry.rotation`, L195 (2): 43
regression pages, 28 bo767), the page frame (L197, L202, Q73), the annotation table (L195 (4), L199) and the
decoded-image colours (L195 (5)). The parity summaries equal part 2's in every count; nothing new.

### The render routes (Q93, L242, L243)

The Q93 route matrix (`/tmp/step5c3/q93/scripts/mnew.py`) on the tip: `2206.01062.pdf` pp. 1, 4, 5, 9, `images.pdf`,
`jpx.pdf`; scales 0.5, 1, 1.5, 2 and the canvas of each size; a lazy page, eager-scale pages at each scale and
eager-canvas pages at each size; the scale and canvas forms, whole-page crops in both forms and
`render(RenderConfig())` at 1, each against eager at s. **1,043 pairs, 0 mismatched.** Against 7.28.0 (its renders
from the Q93 run, `m728.py`): eager at a scale, rendered at that scale, **0 on every page**; the 364 compared values
equal `lazy-render.md` §7's one for one, so A–D are exactly the classes and counts the owner accepted in L242
(worst page p. 9: A 112,227 pixels at 2 → 1.5; B only for a canvas coarser than the eager scale, A's counts; C and D
26,651 / 97,892 / 205,606 / 341,122 at 0.5 / 1 / 1.5 / 2). **No difference outside L231's and L242's classes.**

### Full results (once, at the tip, fresh binaries swapped in; after the parity runs, not beside them)

| Check | Result | Against part 2's gate |
|---|---|---|
| `uv run --no-sync pytest tests -p no:cacheprovider -q -rfE` (`DOCLING_PDF_RESOURCES` set) | **2,636 passed / 3 failed / 30 skipped of 2,669**, 8 min 30 s; with the harness artifact below rerun: **2,637 / 2 / 30** | part 2's baseline 2,601 / 2 / 4: +36 passed (the conformance file 1,250 rows, +12, and part 3's new tests), +26 skipped (the 26 rows that run in C and C++ only, L247 (1)) |
| the failures | the two known launcher-cache tests in `test_unit_performance_report.py` (`[compatible-…]`, `[after-sync-…]`; environment); and `test_unit_resource_lookup.py::test_assets_beside_the_native_module`, **a harness artifact**: the module swapped in for the suite still carried the build folder's rpath before `@loader_path`, so it loaded the build folder's library, which looked for its assets beside itself; with that rpath removed (as in the shipped module) the file passes, 2 of 2 | the two are part 2's; the third is the gate's own setup, not the tree |
| ctest (serial, B110) | **14/14**; with `DOCLING_PDF_BUILD_MEMORY_PROBE=ON` **17/17** | 14 |
| C runner, comma-locale C runner, C++ runner | **1,249 rows, 0 failures** each (C++ "+ closed") | 1,212 |
| Rust conformance (`cargo test`) | **1,249 rows, 0 failures**; 6 inputs Rust's types refuse; 26 rows C and C++ only | 1,212 |
| Python conformance (`test_unit_native_conformance.py`, in the suite) | **1,250 passed, 26 skipped** | 1,238 |
| `cargo test --locked` 1.100.1 / 1.75 | **30 passed** / **30 passed** | 27 |
| freeze list check (`/tmp/step5c3/freeze/check.py`), provisional marks (`/tmp/step5c3/agent12/check_provisional.py`) | both `RESULT: OK` on the tip | — |
| `DPDF_API` in `include/docling_pdf.h` | **206** (+ the private `dpdf_private_page_render_export`) | 205 + 1 |
| `pre-commit run --all-files` (`UV_NO_SYNC=1`) | all hooks pass, no file changed | — |

### Bindgen drift

bindgen 0.66.1 in a new arm64 `ubuntu:noble` container (`--memory 2g`; the header and `bindgen.sh` sent in on
stdin, the output read back on stdout, since the container runtime does not share `/tmp`): the output is
**byte-identical** to `rust/docling-pdf-sys/src/bindings.rs` (2,300 lines, `cmp`). Agent 1a's and the later hand
edits are what bindgen writes; nothing to regenerate. Container removed (`--rm`).

### Windows (`windows-vm`, through `utmctl`)

Route (L254): `utmctl exec` runs PowerShell scripts as `nt authority\system`, `utmctl file push` / `file pull` move
the sources, scripts and logs; no SSH, no computer use. **User-account behaviour is not covered** (ownership,
permissions, the `write_path` DACL case as an ordinary user). Sources: `git archive ec749bf` of `CMakeLists.txt
cmake include src app docling_pdf tests/{cpp,c,conformance}` plus the six corpus files `page_finalization` reads
(32 MB tar), unpacked into a work folder in the VM user's profile. Toolchain: VS 2022 Build Tools, MSVC 19.44.35230
(`Hostarm64/arm64`), generator `Visual Studio 17 2022 -A ARM64`, zlib-ng 2.3.3 arm64 (the 2e.2 copy); the no-Python
configure of the earlier passes. Disk on C: 9.01 GB free at the start, 7.51 GB at the lowest, 9.07 GB after the
cleanup.

| What | Result |
|---|---|
| configure / build ALL (Release, `/m:4`) | exit 0 (0.7 min) / exit 0 (9.9 min) |
| `ctest -C Release -j 1` | 14 tests: **10 passed**; `c_consumer` and `sdk_conformance` **end with 0xC00000FD (stack overflow)**; `c_consumer_comma_locale` skipped (UCRT ignores `LC_ALL`, as every Windows pass); `page_finalization` skipped in the first run (one of its six files was missing from the copy), then **passed** |
| the C and C++ runners, a VM-only copy that names each row on stderr and skips the rows listed in `DPDF_SKIP` (nothing committed; the VM copy deleted) | each crash at a deep form chain: `slice.tsv` 99, 102, 103 (`form_deep`, `form_appearance_deep`, `form_smask_deep` p. 2, `over_limit`) and `editor.tsv` 41, 42, 44, 45, 46 (the same files through the editor, p. 1 `ok` and p. 2 `over_limit`; `form_appearance_deep` p. 1, row 43, passes) |
| both runners with those 8 rows skipped | **1,249 rows, 3 failures** each, all `slice.tsv:394` (B51's pixel row, the old `:294`); every part 3 row passes (value sets, overlay flags, `struct_size`, the canvas rows, `jpx.pdf`, `shape_lines`) |
| Python tests | not run (the earlier no-Python route; the last Windows Python run was 2e.2's wheel) |
| cleanup | the work folder and every `C:\Windows\Temp\step5c3-*` file removed (checked: `exists: False`, none left) |

**Finding W5c3-1, for the owner (Q104):** on Windows ARM64 / MSVC a chain of about 32 nested form XObjects overflows
the stack and ends the process, in the parser (worker threads) and in the editor (the caller's thread), through the C
and the C++ API (Python and Rust use the same library; not run there). The guard of 5c part 1 (`459e6d0`, L188 (1),
L205 (2)) refuses a chain deeper than 32 levels as `over_limit`; on macOS the 32 levels fit (Linux not run here), on
Windows, with the 1 MB default stack of its programs and threads, they do not, even for page 1 (32 levels, expected
`ok`). Not introduced by part 3: the rows came in with `459e6d0` after the last Windows pass (4f fix-up, `28fe195`),
and this is the first Windows run since. Not fixed here (L42; the fix is more than a few lines and changes behaviour).
The options: a lower cap (an output change: pages nesting between the new cap and 32 levels would fail as
`over_limit`), smaller stack frames on the form path, or larger worker stacks (which do not reach the editor, which
runs on the caller's thread). Every other row passes there.

### README (L209)

Each statement part 3's API changes touch, checked against the tip (the snippets run on the tip's package copy):
- the value-set enums (Q84), the overlay flags (IC1), `struct_size` (Q85), the newer output values (Q94) and the
  provisional marks (Q101): the README names none of them (its API section states "unfrozen until docling-pdf v1",
  still true); nothing false;
- `PdfEditor(source, password=, strict=, read_only=, preserve_page_labels=)`, `page(1)`, `page.text(TextMode.layout)`,
  `rotate_page(1, angle=90)`, `write(...)`, `info()`, `source()`, `Parser` / `PageRequest.all` /
  `cells(CellKind.word_cells)`, `set_log_level(LogLevel.info)`: run;
- **false:** "Its page numbers are one-based, by position or keyword; other arguments are named": since IPY2
  (`027ae79`) the one or two obvious arguments of about 20 editor calls are positional too (spec §1.9;
  `rotate_page(1, 90)` runs). Fixed in `96dc33c` (4 lines).

### Binaries, containers, scratch

`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` were swapped for the suite and are back to the
originals (sha1 `da3f5aba…`, `8cfd01fb…`); the bindgen container is removed; nothing in the VM is left; no scratch
outside `/tmp/step5c3/`.

### Backlog candidates (L42: not fixed)

- The C and C++ runners print nothing before a crash (stdout is buffered and the row is not named), so a crash on a
  new platform needs a patched copy to find its row; a row trace on stderr behind an environment switch would do.
- Windows Python tests have not run since 2e.2; the deep-form test (`tests/test_unit_form_recursion.py`) would meet
  Q104 there.

### Hand-over (for the external review, L208)

- **Review range:** `11c323d..<tip>` (one review, L254: 3,691 added lines outside `docs/plans` at `09bb256`, under
  3,722).
- **Open for the owner:** Q104 (above); agent 12's three extra `#[non_exhaustive]` Rust enums (`EncryptionAlgorithm`,
  `CellKind`, `Password`, taken as within Q97 (a) by the host, L254).
- **Rerun:** `/tmp/step5c3/gate-11/parity.sh` (self-checks, the three parity runs, the class-4 runs, the route
  matrix); `link_check.py` with `/tmp/step5c3/gate-11/parity/*.linkdocs.txt`; the Windows scripts in
  `/tmp/step5c3/gate-11/win/` (`gate.ps1`, `rows.ps1`, `skip2.ps1`, `clean.ps1`).

## Fix-up after the external review (F1–F3, Q104, Q105, L255)

macOS arm64, the tree of the gate plus the fix-up commits; build folder `/tmp/step5c3/build-fixup` (Release, C API,
Python, threaded tests; `build-11`'s flags), package copy `/tmp/step5c3/pkg-fixup` (`/tmp/step5c3/pkg-fixup.sh
<repo> [build] [pkg]`, the gate's recipe), cargo targets `/tmp/step5c3/cargo-target-fixup` and `-fixup-175`.
Scratch, scripts and logs under `/tmp/step5c3/fixup/` (`checks.sh` the per-commit checks, `parity.sh` the gate's
render part, `win.ps1` / `winclean.ps1` the Windows pass).

### Commits

- `5e9577d` fix(render): eager reuse by decode scale; pattern images at the page scale (F1, F2, L255)
- `5992699` fix(python): an unknown status code keeps its error (F3, L255)
- `07e2d24` fix(engine): the form-nesting cap is 8 (Q104, L255)
- the docs commit with this section

### What changed

- **F1** (`src/capi/docling_pdf.cpp` `is_eager`): the eager image is reused only for the same canvas size, the same
  scale the render decodes images for (the scale, or the canvas size over the page size) and the same options. The
  validation's prototype, unchanged in substance. Test: `fractional.pdf` (`make_fixtures.py fractional_pdf`) and
  three `render_after_eager` rows (`1 2.001 2.0001`, `1 401x401 2.0001`, `1 2.0001 401x401`) in `slice.tsv`, read by
  all four runners: each fails on the old build (C, C++ and Python checked: 3 failures each), passes after.
- **F2** (`src/render/blend2d_renderer.h`): `decode_scale()` (the scale a render decodes for, no coarser than
  `decode_floor_`); a tile renderer's floor is the page's scale at every depth (as committed in `5e9577d` it was the
  parent's `decode_scale()`, so a tile in a magnified tile decoded for the outer tile's scale: corrected in the second
  fix-up, P1, L257). Test: `pattern_image.pdf` (`pattern_image_pdf`: the validation's `pat_0.5` with `images.pdf`'s
  noise) and `tests/test_unit_pattern_image_render.py`, eager 1 → 1 and 2 → 2 against the SHA-256 of 7.28.0's RGBA
  pixels (made with docling-parse 7.28.0, `RenderConfig.scale = s`, `get_image(scale=s)`; the regression's render
  references live in the external dataset, so a new reference there could not be committed): both fail on the old
  build (10,754 and 47,283 pixels), pass after; four route rows (`eager 1 1.0`, `eager 1 2.0`,
  `render_after_eager 1 1 2`, `1 2 1`) as the guard (pass before and after).
- **Class E (Q105)**: `pattern_image.pdf` eager 1 → 2 differs from 7.28.0 in 47,283 of 160,000 pixels (mean 1.24,
  at most 9 of 255); eager 2 → 1 (class A) 7,393. Recorded in spec §7 and `step5c-part3-lazy-render.md` §8 with the
  validation's counts.
- **F3** (`src/python/native.cpp`): `ErrorCategory` gets the open-enum `_missing_` (Q94), `make_error` converts
  through `output_enum`, the `category` getter returns the stored member (`nb::sig` keeps the stub's `->
  ErrorCategory`; the regenerated stub equals the committed one). Test:
  `test_a_newer_status_code_keeps_its_error` (fails before: `ValueError`). End to end with the validation's
  status-99 probe library and the new module: `Error('could not open file: …')`, `category`
  `ErrorCategory.unrecognized_99`, an instance of `docling_pdf.Error`. Spec §1.6's Q98 sentence names it.
- **Spec §7's two sentences**: "one output size gives one image, whatever the form" now reads "one output size and
  one scale drawn at", with `fractional.pdf`'s example; "an eager render at a scale, rendered at that scale, is
  unchanged" is true again (F2) and the pattern rule is stated; §10's `render_after_eager` row names the
  fractional rows.
- **Q104** (`src/parse/pdf_decoders/stream.h` `form_level::max_depth` 32 → 8): `make_fixtures.py` `FORM_CAP = 8`;
  `form_deep.pdf`, `form_appearance_deep.pdf`, `form_smask_deep.pdf` regenerated at 8 and 9 levels (every other
  fixture byte-identical but the two randomly encrypted password files, restored); their 9 `page_error` /
  `editor_page` rows keep their expected results; the 6 page-2 rows fail on the old cap (9 failure lines in the C
  runner), the 3 page-1 rows pass on both; the
  `slice.tsv` comments, `tests/test_unit_form_recursion.py`, spec §1.3 (lines 86, 124) name 8. No other output
  changed (parity below).

### What ran

| Check | `5e9577d` | `5992699` | `07e2d24` |
|---|---|---|---|
| build | ok, no warning | ok | ok |
| ctest (serial) | 14/14 | 14/14 | 14/14 |
| C, comma-locale C, C++ runners | 1,256 rows, 0 failures each (C++ "+ closed") | the same | the same |
| Rust (`cargo test` 1.100.1) | 30 passed; 1,256 rows, 0 failures | the same | the same; 1.75: 30, 1,256 rows |
| Python conformance, lazy-render, rerender, pattern tests | 1,276 passed, 26 skipped | 1,277 / 26 | 1,280 / 26 (with `test_unit_form_recursion.py`) |
| render tests incl. `test_rendered_pages_match_groundtruth` | 24 passed | 24 | 24 |
| stub drift | — | none | — |
| `pre-commit run --files` | clean | clean | clean |

**Once at the end** (on `07e2d24`'s build, `pkg-fixup`; scripts `/tmp/step5c3/fixup/parity.sh`, the gate's
`parity.sh` without the self-checks and the defaults run, which parse only):

| Run | Result against the gate's |
|---|---|
| regression render (A), `--threads 8 --decoded-images` (606 s) | summary **identical line for line**: 466 / 4,686 pages, every table, the render at 1, crop, scale 2 every 7th (4,685 pages identical, the 4,686th class 4), `page.crop` 552 pages, lazy against eager 1,781 pages, the decoded-image class table |
| bo767 sample render (A), `--threads 4` (153 s) | identical: 1,778 render pages (+1 class 4), `page.crop` 240, lazy 404 |
| the two class-4 documents with the limit raised | identical (`ga-drivers-manual-2023-2024.pdf` 16 pages, bo767 `1165395.pdf`) |
| Q93 route matrix (`mnew.py`) | **1,043 pairs, 0 mismatched**; the 364 values against 7.28.0 equal the gate's one for one (eager at a scale, rendered at that scale: 0 on every page; A–D unchanged) |

The fixes change no corpus output: no corpus page renders a fractional scale through the reuse (F1), the 45 corpus
pages with an image in a pattern were already equal at the eager scale (L255), and no corpus document nests deeper
than 4 forms (Q104).

### Windows (`windows-vm`, through `utmctl`)

`utmctl exec` runs the scripts as `nt authority\system` (user-account behaviour is not covered); `utmctl file push`
/ `file pull` move the sources (the tracked `CMakeLists.txt cmake include src app docling_pdf tests/{cpp,c,
conformance}` at `07e2d24` plus `page_finalization`'s six corpus files, 33 MB) and the logs. The gate's toolchain
and configure (VS 2022 Build Tools, MSVC 19.44, ARM64, zlib-ng 2.3.3, no Python). C: 8.94 GB free at the start,
7.37 GB at the lowest, 8.93 GB after the cleanup.

| What | Result |
|---|---|
| configure / build ALL | exit 0 (0.3 min) / exit 0 (8.5 min) |
| `ctest -C Release -j 1` | 14 tests: 11 passed, `c_consumer_comma_locale` skipped (UCRT), `c_consumer` and `sdk_conformance` fail only B51's row |
| C runner, C++ runner | **1,256 rows, 3 failures** each, all `slice.tsv:394` (B51's pixel row); no crash; every deep-form row passes (`slice.tsv` 99–103 and `editor.tsv` 41–46: page 1 `ok`, page 2 `over_limit`, parser and editor) |
| cleanup | the work folder and every `C:\Windows\Temp\step5c3-*` file removed (checked) |

W5c3-1 (the gate's stack overflow at 32 levels) is closed by the cap. Not run on Windows: Python and Rust; the
worst case the Q104 report §5 estimates (8 form levels with 8 Type 3 glyph and 4 tiling levels inside) has no
fixture.

### Full results (once, at `07e2d24`, after the parity runs)

| Check | Result | Against the gate |
|---|---|---|
| `uv run --no-sync pytest tests -p no:cacheprovider -q -rfE` (`DOCLING_PDF_RESOURCES` set; `build-fixup`'s binaries swapped into `docling_pdf/` with the build-folder rpath removed) | **2,647 passed / 2 failed / 30 skipped**, 8 min 20 s | 2,637 / 2 / 30: +10 (7 conformance rows, the 2 pattern tests, the F3 test) |
| the failures | the two known launcher-cache tests in `test_unit_performance_report.py` (environment) | the same two |
| `pre-commit run --all-files` | all hooks pass, no file changed | the same |

The swapped binaries are back to the originals (sha1 `da3f5aba…`, `8cfd01fb…`).

### Backlog candidates (L42: not fixed)

1. `tests/cpp/run_memory_on_lines.py` and `test_memory_on_lines.cpp` accept a generated form depth up to 32 (their
   own range, from #459); above 8 the generated page now fails as `over_limit`. Lower the range to 8 if the probe is
   used with deep forms.
2. The validation's status-99 probe is not in CI: a test hook that makes the library report an unknown status would
   cover the conversion end to end (test-only API; not recommended by the validation).
3. Q104 §6: no fixture combines 8 form levels with Type 3 glyphs and tiling cells inside; the cap's safety there
   rests on the report's frame estimate.

## Second fix-up after the fix-up check (L257)

The read-only check of the fix-up (`review/step5c-part3-fixup-external-review-codex.md`) found two defects, both
reproduced by its validation (`…-validation.md`); the host decided to fix both now (L257). The validation's
prototypes were applied unchanged. macOS arm64; the build folder, package copy and cargo target of the fix-up
(`/tmp/step5c3/build-fixup`, `pkg-fixup`, `cargo-target-fixup`), rebuilt incrementally; scratch and logs under
`/tmp/step5c3/fixup2/`.

### Commits

- `9aa2de1` fix(render): every tile decodes for the page's scale (P1, L257)
- `4faf6c8` fix(python): a newer log level keeps its number (P2, L257)
- the docs commit with this section

### What changed

- **P1** (`src/render/blend2d_renderer.h` `rasterize_tile`): a tile renderer's floor is the page's decode scale at
  every depth (`decode_floor_` if set, else this renderer's `decode_scale()`), no longer its parent's
  `decode_scale()`; a tile in a magnified tile decoded its images for the outer tile's scale, finer than 7.28.0 at
  the eager scale. Fixture `pattern_nested.pdf` (`make_fixtures.py pattern_nested_pdf`: `pattern_image.pdf`'s
  pattern inside an outer 80-unit cell under `/Matrix [2 0 0 2 0 0]`; equal byte for byte to the validation's
  prototype fixture; every other fixture regenerated byte-identical but the two randomly encrypted password files,
  restored). `tests/test_unit_pattern_image_render.py` is parametrized over (fixture, scale) with 7.28.0's SHA-256
  for the nested fixture at eager 1 and 2 (the validation's values). Four route rows for `pattern_nested.pdf` in
  `slice.tsv` (`eager 1 1.0`, `eager 1 2.0`, `render_after_eager 1 1 2`, `1 2 1`), read by all four runners. The
  F2 bullet above and `step5c-part3-lazy-render.md` §8 state the corrected rule; spec §7's sentence ("decodes for
  the scale the page draws at, or for the tile's when finer") was already the corrected rule and is unchanged.
- **P2** (`src/python/native.cpp`): `LogLevel` takes the open-enum `_missing_` of Q94's output enums, and the log
  drain converts the level through `output_enum`. Test: `dp.LogLevel` in
  `test_a_newer_output_value_keeps_its_number`. The regenerated stub equals the committed one.

### What ran

| Check | `9aa2de1` | `4faf6c8` |
|---|---|---|
| build (incremental) | ok, no warning | ok, no warning |
| fail before / pass after | `[pattern_nested.pdf-1.0]` fails on `07e2d24`'s build, the other three pass; all 4 pass after | `test_a_newer_output_value_keeps_its_number` fails on `9aa2de1`'s build (`ValueError: 99 is not a valid LogLevel`), passes after |
| C, C++ runners | 1,260 rows, 0 failures each (C++ "+ closed") | — |
| Python | pattern, lazy-render, rerender tests: 21 passed | `test_unit_native_conformance.py` (and `test_unit_rtl_logical_order.py`): 1,265 passed, 26 skipped |
| other | — | stub: no drift; the validation's log probe (an interposed library emitting level 1 and 99): `(LogLevel.warning, 'known warning')`, `(LogLevel.unrecognized_99, 'newer level')` |
| `pre-commit run --files` | clean | clean |

The nested fixture against 7.28.0's same call on the final build (the validation's arrays and `cmp.py`): eager
1 → 1, 2 → 2 and 1 → 2: 0; lazy against eager at 1 and 2: 0; eager 2 → 1: 11,801 pixels, at most 9 of 255, class A
in kind (L242; the nested case the fix-up's class list did not count).

**Once at the end** (on `4faf6c8`'s build):

| Check | Result |
|---|---|
| ctest (serial) | 14/14 |
| C, comma-locale C, C++ runners | **1,260 rows, 0 failures** each (1,256 + the 4 new rows; C++ "+ closed") |
| Rust (`cargo test` 1.100.1) | 30 passed, 0 failed; 1,260 rows, 0 failures |
| Python conformance, lazy-render, rerender, pattern tests | 1,283 passed, 26 skipped |
| render tests incl. `test_rendered_pages_match_groundtruth` | 24 passed |
| Q93 route matrix (`mnew.py`) | **1,043 pairs, 0 mismatched**; the 364 values against 7.28.0 equal the fix-up's one for one |
| `uv run --no-sync pytest tests -p no:cacheprovider -q -rfE` (`DOCLING_PDF_RESOURCES` set; `build-fixup`'s binaries swapped into `docling_pdf/` with the build-folder rpath removed) | **2,653 passed / 2 failed / 30 skipped**, 8 min 20 s; against the fix-up's 2,647 / 2 / 30: +6 (the 4 new conformance rows, the 2 nested pattern tests); the failures are the two known launcher-cache tests in `test_unit_performance_report.py` (environment) |
| `pre-commit run --files` (this section's files) | clean |

The swapped binaries are back to the originals (sha1 `da3f5aba…`, `8cfd01fb…`).

Not run (L40, by the brief): Windows, the corpus parity runs (the validation showed the 45 pattern-image pages
byte-equal before and after the P1 fix and found no regression document nesting one tiling pattern in another),
Rust 1.75.

## Third fix-up after the second fix-up check (L258)

The read-only check of the second fix-up (`review/step5c-part3-fixup2-external-review-codex.md`) found two defects,
both reproduced by its validation (`…-validation.md`). The owner answered Q106 with fix B and set the render rule
(L258): in case of doubt, closer to pdfium, and (a) rendering ahead or later and (b) rendering at a canvas size or
at a scale of the same size make no difference. The host decided to fix the log overflow now (L258 (4)). macOS
arm64; a fresh Release build `/tmp/step5c3/fixup3/build` (the fix-up's flags), package copy `/tmp/step5c3/fixup3/pkg`,
cargo target `/tmp/step5c3/fixup3/cargo-target`; scratch and logs under `/tmp/step5c3/fixup3/`. "Before" is the
second fix-up's build (`build-fixup`, `pkg-fixup`, the same code as `a394faf`).

### Commits

- `938b296` fix(render): a shifted copy of a pattern cell keeps the re-decoder (Q106, L258)
- `1e5e6a3` fix(python): an overflow summary keeps a negative level (L258)
- the docs commit with this section

### What changed

- **Q106, fix B** (`src/parse/page_items/render_instructions.h` `translated()`): the copy of a cell shifted by a step
  keeps the re-decoder (`copy.redecode_ = redecode_`), so it decodes as the cell itself on every route. The
  validation's fix A without its two `wrap_copy_` parts. Fixtures `pattern_overlap.pdf` and
  `pattern_overlap_magnified.pdf` (`make_fixtures.py`, byte-identical to the validation's `ov_single` and
  `ov_magnify`; every other fixture regenerated byte-identical but the two randomly encrypted password files,
  restored). `slice.tsv`: the 8 route rows of the two files (`eager 1 1.0`, `eager 1 2.0`,
  `render_after_eager 1 1 2`, `1 2 1`), and for rule (b), which no pattern row covered, `render_after_eager
  1 1 200x200` and `1 400x400 2` for `pattern_image.pdf`, `pattern_nested.pdf` and the two new files (8 rows).
  `tests/test_unit_pattern_image_render.py`: `pattern_overlap.pdf` against 7.28.0's SHA-256 at eager 1 and 2 (B
  equals 7.28.0 there); `pattern_overlap_magnified.pdf` against B's own SHA-256 and, with pypdfium2 (a dev
  dependency, 5.14.0), a summed absolute channel difference from pdfium below 7.28.0's (1,480,059 at 1, 12,521,973
  at 2; B: 53,808 and 0).
- **Log overflow** (`src/python/native.cpp`): the validation's `proto-log.diff` unchanged (+1 / −1): the first dropped
  record sets the summary level, later ones take the maximum.
- **Docs**: spec §7 states the shifted-copy rule, the magnified cell's difference from 7.28.0 by the owner's choice
  (17,940 pixels, at most 109 of 255, at 1; 72,241, at most 182, at 2) and the owner's render rule (a), (b) and
  "closer to pdfium in case of doubt"; `step5c-part3-lazy-render.md` §8 records Q106 with the counts below. Spec §7's
  "same pixels on every route" now holds for the overlapping cells too (every route row passes; the four fixtures'
  lazy, eager 1 and eager 2 renders are equal at 1 and at 2).

### What ran

| Check | `938b296` | `1e5e6a3` |
|---|---|---|
| build | fresh, ok, no warning of ours (one `ld` warning in a bundled external) | incremental, ok, no warning |
| fail before / pass after | C and C++ runners on the old build: 1,276 rows, 17 failure lines each, on 10 rows: 7 of the 8 route rows (`slice.tsv` 461, 463–468; 462 passes) and 3 of the 8 canvas rows (474, 476, 477; the `pattern_image.pdf` and `pattern_nested.pdf` rows pass); Python the same 10 rows and both magnified-cell tests; all pass after (C, C++ 1,276 rows, 0 failures) | the validation's probe (`fixup2val/probe/p3.py`, an interposer built against the new package): before `LogLevel.info` for −1 × 6, −3/−1/−2 and −2³¹; after `unrecognized_-1`, `unrecognized_-1`, `unrecognized_-2147483648`; mixed and named cases unchanged; output equal to the validation's `p3-a.log` |
| tests | ctest 14/14; Python conformance, lazy-render, rerender, pattern tests 1,303 passed, 26 skipped (+20) | `test_unit_native_conformance.py`, `test_unit_load_failure_reason.py`: pass |
| `pre-commit run --files` | clean | clean |

Measured on the new build with the validation's `routes.py` and `cmp.py` (differing pixels / largest channel
difference): every route equal on both new fixtures at 1 and 2; against 7.28.0's same call `pattern_overlap.pdf`
eager 1 → 1 and 2 → 2: 0, 2 → 1: 7,091 / 2, 1 → 2: 45,614 / 9; `pattern_overlap_magnified.pdf` 1 → 1: 17,940 / 109,
2 → 2: 72,241 / 182, 2 → 1: 0, 1 → 2: 72,259 / 170; against pdfium the magnified cell's renders differ by 15,004 / 9
at 1 and 0 at 2 (7.28.0: 23,291 / 109 and 72,241 / 182). `pattern_image.pdf` and `pattern_nested.pdf`: all 12
renders equal the old build's. One correction to the validation's table: on the old build, `pattern_overlap_magnified`
at 2, lazy against eager 2 is 72,241 / 182 (72,259 / 170 is lazy against eager 1).

**Once at the end** (on `1e5e6a3`'s build):

| Check | Result |
|---|---|
| ctest (serial) | 14/14 |
| C, comma-locale C, C++ runners | **1,276 rows, 0 failures** each (1,260 + the 16 new rows; C++ "+ closed") |
| Rust (`cargo test` 1.100.1) | 30 passed, 0 failed; 1,276 rows, 0 failures |
| Python conformance, lazy-render, rerender, pattern tests | 1,303 passed, 26 skipped |
| Q93 route matrix (`mnew.py`) | **1,043 pairs, 0 mismatched**; the 364 values against 7.28.0 equal the second fix-up's (`fixup2/route.json`) one for one |
| the 45 corpus pattern-image pages (the validation's `corpus.py`; lazy, eager 1, eager 2, each at 1 and 2) | 270 renders, all equal to the old build's; every route equal; the 135 eager renders equal the first validation's (equal to 7.28.0) |
| `uv run --no-sync pytest tests -p no:cacheprovider -q -rfE` (`DOCLING_PDF_RESOURCES` set; the new build's binaries swapped into `docling_pdf/` with the build-folder rpath removed) | **2,673 passed / 2 failed / 30 skipped**, 8 min 25 s; against the second fix-up's 2,653 / 2 / 30: +20 (the 16 new conformance rows, the 4 new pattern tests); the failures are the two known launcher-cache tests in `test_unit_performance_report.py` (environment) |
| `pre-commit run --files` (this section's file) | clean |

The swapped binaries are back to the originals (sha1 `da3f5aba…`, `8cfd01fb…`).

Not run (L40, by the brief): Windows, the corpus parity runs (none of the 213 tiling patterns of the regression
corpus overlaps, per the validation), Rust 1.75, the stub regeneration (no binding changed).
