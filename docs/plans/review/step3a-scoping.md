# Step 3a scoping: baseline refresh and Page finalization (parser path)

Read-only investigation at `b84ba91` (branch `main`, tree clean). Inputs: `LEDGER.md` (L29, L38–L42, Post-v1 backlog), plan §4, §5, §6, §8, §14 (3a and the migration rule), §15.2, §16 (O1, O5), `review/step0-A-baseline-fidelity.md` §5–§6 (C5–C8). Nothing was built, run or downloaded. The only commands that ran were `git grep`, `ls`, `du`, `sysctl` and two short pypdf scans of the in-repo corpus, run from `/tmp` and since deleted. All line references are to `b84ba91`.

Short version: 3a fits in **three serial sub-steps** (baseline, finalization, closure proof), reviewed together. It needs **two user decisions**: the benchmark run with its dataset download, and the §15.2 gate definition. There is one methodology problem to fix before the baseline runs. The plan's "native throughput" reference uses a different timer and document structure from the replay, so the ≥85% gate cannot be met even if the boundary cost nothing (§2.4).

---

## 1. Current state

### 1.1 Where finalization plugs into the worker path

Both threaded engines build a `pdf_decoder<PAGE>` per page and publish **the decoder itself** in the result:

| Engine | Decode, words and lines | Eager render | Decoder handed to the result | Publish |
|---|---|---|---|---|
| Parser | `src/engine/docling_threaded_parser.h:62-87` | none | `:92` `result.page_decoder = page_decoder` | `:102` |
| Renderer | `src/engine/docling_threaded_renderer.h:120-145` | `:147-170` (renderer with per-worker caches `:89-95`) | `:160`; timings merged into the decoder afterwards at `:169` and `:175-177` | `:190` |

- The result type is `docling::page_task_result::page_decoder`, a `std::shared_ptr<pdflib::pdf_decoder<pdflib::PAGE>>` (`src/engine/docling_threaded_results.h:35`). The eager canvas is a separate heap copy (`:50`; `renderer<BLEND2D>::get_canvas()` copies into a fresh vector, `src/render/blend2d_renderer.h:5269-5300`), so it does not alias the worker's canvas pool.
- The page source is a one-page PDF. It is written under `thread_safe_buffer_mutex` with `QPDFWriter` and copied into a `std::string` (`src/parse/pdf_decoders/document.h:395-442`; factory `:491-497`). The page decoder then opens its **own `QPDF`** over that buffer (`page.h:270-321`). Nothing in the page decoder refers to the document-level QPDF.
- **Insertion point (3a):** after the last stage that touches the decoder, still inside the per-page `try`, so that a `bad_alloc` during finalization becomes a page error as decode errors do (D-R7, 2c). In the parser that is between `docling_threaded_parser.h:91` and `:92`. In the renderer it is after the timing merges (`:175-177`), before `total_s` (`:179`).
- **`app/run_scaling.cpp` has its own copy of the worker** (`:930-1047`, which keeps the decoder at `:1020`) and does not use `src/engine/`. It "mirrors the production worker" (A C5). It must get the same finalization in 3a, or the native benchmark stops measuring what the library does.

### 1.2 What `pdf_decoder<PAGE>` retains after decode (`src/parse/pdf_decoders/page.h:180-251`)

| Member | Needed after decode? | Note |
|---|---|---|
| `owned_buffer` (`:185`), `owned_qpdf_document` (`:186`), `qpdf_page` and `qpdf_resources…qpdf_xobjects` (`:188-199`) | **no** | The one-page PDF bytes plus a fully parsed QPDF per published page. Only `save_pdf_page` (`:767-780`, no caller) uses them. |
| `page_grphs`, `page_fonts`, `page_colorspaces`, `page_shadings`, `page_patterns`, `page_xobjects` (`:226-231`), `acroform_fonts` (`:237`) | **no** | Resource objects that hold `QPDFObjectHandle`s (e.g. `page_font.h:267-268`, `page_pattern.h:112-114`, `page_xobject_image.h:242-244`). |
| `json_page`, `json_annots` (`:202-203`) | no | Empty unless `populate_json_objects` (debug). |
| `page_cells` (`:207`) | yes | Base stream; `intersects_with(chars=true)` reads it (`:537`). |
| `char_cells` (`:208`) | yes (public chars) | A **full copy** of `page_cells` made at the end of `decode_page` (`:991-995`). One copy is enough. |
| `cells`, `shapes`, `images` (`:215-217`) | **no** | "Sanitized" copies made in `sanitise_contents` (`:2036-2077`: `shapes = page_shapes`, `images = page_images`, `cells` = line cells). Readers: only `get()` JSON (`:782-874`, no threaded caller) and line-cell reuse during decode (`:2125`). |
| `page_shapes` (`:209`) | yes | Flattened polylines plus style, in the page frame. Each `page_item<PAGE_SHAPE>` **also** keeps `seg_ops`/`seg_x`/`seg_y` (`page_shape.h:88-90`), whose only reader is the copy into the instruction at emission (`shape.h:836-842`). That data is dead after decode. |
| `page_images`, `page_widgets`, `page_hyperlinks`, `page_dimension`, `word_cells`, `line_cells` | yes | |
| `instructions` (`:239`) | yes | Render input, and the input of `intersects_with`, `get_shape_lines` and `get_connected_shape_bounding_boxes` (`:554`, `:636`). |
| `page_frame_angle/delta/origin` (`:247-249`), `timings` (`:251`), `has_marked_content` (`:112`) | yes | Frame of the queries. Timings include the merged render timings. |
| `page_config` (`:233`) | no | Used only by widget handlers during decode. |

So today one published page keeps its decoded content **plus** its own QPDF, its source bytes, every resource object and three or four duplicate copies of its content (chars, sanitized cells/shapes/images, shape segments). Up to `max_concurrent_results` (32) + threads + the consumer's pages are alive at once (queue bound at `docling_threaded_base.h:830`).

### 1.3 What the Python `PageParseResult` reads (the migration constraint)

`PageParseResult` (`docling_pdf/pdf_parser.py:998-1356`) keeps `raw_result.get()[0]`, the bound `PdfPageDecoder` (`app/pybind_parse.cpp:719-866`; `get` at `:932-941` and `:1229-1238`), and reads:

- **Tables:** `get_char_cells`, `get_page_dimension`, `get_page_images`, `get_page_shapes`, `get_page_widgets`, `get_page_hyperlinks`, `get_word_cells`, `get_line_cells` (`segmented_page_from_decoder`, `:832-884`); `get_marked_content` (`:887-897`); `get_timings`, `get_timings_raw` (`:920-925`); page size (`:928-931`).
- **Queries:** `intersects_with` (`:1175`), `get_shape_lines` (`:1196`), `get_connected_shape_bounding_boxes` (`:1215`).
- **Render:** the eager canvas through `raw.get_image()`/`image_shape` (`:1228`, `:1252`), plus a **re-render** at another scale or canvas size through `render_image` (`:1262-1290`). That re-render walks `instructions` with a fresh `renderer<BLEND2D>(config)` using the process-default caches (`pybind_parse.cpp:809-829`), and the bitmap redecoder (`render_instructions.h:936-974`, set at `pdf_states/bitmap.h:653-665`) re-decodes reduced JPEG/JPX images from captured encoded bytes.
- **Debug export:** `export_render_instructions_json` and `export_bitmap_artifacts` (`:1352-1356`; used by the render regression).
- **Private access that must keep working:** Docling, and the replay (`run_performance_benchmarking_with_docling_settings.py:1034`), call `_require_page_decoder().get_page_shapes()`.
- **Unused bindings:** `create_word_cells`/`create_line_cells` (`pybind_parse.cpp:789-794`) have no caller in `docling_pdf/`, `tests/` or `scripts/` (`git grep`). They mutate the page.

**Constraint for 3a (plan §14):** every read above keeps working with unchanged Python code until 5b. The cheapest way to meet it while still destroying the C++ decoder is to bind the same Python class and method names to the new page storage (§6, decision B1).

---

## 2. Baseline refresh

### 2.1 What the tooling measures today

- **Native:** `build/run_scaling.exe` (its own worker, §1.1). It **preloads every document** (`run_scaling.cpp:478-496`) and streams all pages of all documents through one pool. `wall_s` excludes the preload, but peak RSS includes it: 11 GB at one thread on bo767 is mostly the 767 loaded documents. The refresh script runs it with `--mode render --max-concurrent-results 32 --scale 1` in two profiles, without and with word and line cells (`refresh_performance_benchmarks.sh:463-476`). Native consumes no content and sets `release_native_memory_every_n_pages = 0` (`run_scaling.cpp:318`).
- **Replay:** `run_performance_benchmarking_with_docling_settings.py`. It processes **one document at a time, with a fresh `DoclingThreadedPdfParser` per document** (`measure`, `:1258-1345`). It consumes what Docling consumes (`consume`, `:1216-1250`): the eager image at scale 1 with RGB conversion (`:1057`), shape lines, connected shape bounds, the `SegmentedPdfPage` (words and lines materialized, chars and shapes computed but not materialized) and bitmap rectangles. It holds one page at a time, uses a queue of 32 and releases native memory every 128 pages (`:1112-1135`). The timer `total_s` covers construction and load, processing and unload, with the three parts recorded separately (`:1336-1344`). PDFium runs once as a reference row. `get_thin_shape_boxes` (`:1026-1046`) is defined but not part of the consumed trace.
- **Memory:** `_performance_memory.py` reports the OS peak RSS of the process (`wait4.ru_maxrss` on macOS) and optional 50 ms samples. **No tool measures live retained bytes per page**, although plan §15.2 asks for it.
- **Provenance** (`refresh_performance_benchmarks.sh:298-415`) already records the dataset repository, requested and resolved revision, ordered file-identity SHA-256, document and page counts, the native and extension SHA-256s, every script's SHA-256, packages, Python version, qpdf version, machine, queue bound, scale, native profiles and `native-flags.make`.

### 2.2 Where the published pages live

`docs/performance_benchmarks.md:10-12` indexes three setups. There is **no 7.28.0 page**.

| Page | Version | Machine | Matrix |
|---|---|---|---|
| `docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/` | **7.26.0** | x86_64 Linux | 1 rep; RSS "existing" |
| `docs/performance_benchmarks/bo767/apple-m3-max-64gib-macos-26-6-2-arm64-arm-64bit/` | 7.25.0 | M3 Max, 64 GiB | 3 reps × {1,4,8,12} + PDFium; profile 50 ms |
| `docs/performance_benchmarks/bo20/apple-m3-max-64gib-macos-26-6-2-arm64-arm-64bit/` | 7.25.0 | same | 3 reps |

Each holds `index.md`, `provenance.json`, `publication.json` (SHA-256 manifest, checked in CI by `scripts/tools/update_performance_docs.py`) and `assets/*.png`. The raw run directories (`scratch-performance-*`) are not in the repo.

**This Mac is the machine of the Apple pages:** Apple M3 Max, `hw.ncpu` 16 (12 performance and 4 efficiency cores), `hw.memsize` 68719476736 (64 GiB), now on macOS 27.0.1. The `.venv` runs **CPython 3.15.0**, where the published pages used 3.12.11. Replay numbers are therefore not comparable with the old pages, and only the fresh baseline counts.

**L29 finding 5:** the AMD 7.26.0 page **cannot be regenerated here**, because it needs that x86_64 machine. The 2b validation already found that its commands work at their own revision. Recommendation: leave it as a historical page and publish a new Apple page. macOS 27 produces a new setup directory, so the 7.25.0 Apple pages stay unless removed. A page regenerated by the generator gets the `DOCLING_PDF_RESOURCES` export line for free.

### 2.3 Dataset

The §15.2 corpus is **bo767**: `docling-project/performance-dataset-bo767` at `221c19e716d6ede5d18fd1560bc938ab19cc1a70`, 767 PDFs and 54,730 pages, ordered identity `2599f474…601a`.

- **It is not available locally.** `~/.cache/huggingface/hub` holds only the regression dataset and unrelated sets. `~/Downloads/bo767_subset` (15 PDFs, 64 MB) and `docling_release/scratch/bo767_threaded_debug` (80 MB) are not the pinned set.
- **Fetch:** the refresh script calls `huggingface_hub.snapshot_download(repo_type="dataset", revision=…)` and checks the counts (`:311-353`).
- **Size: estimated ~3–4 GB.** The 15-PDF subset averages 4.3 MB per file; the real size is unverified. 97 GiB are free on `/`.
- `uv sync --group build --group dev --group perf` (`:283`) may also need the network if a group is missing.

### 2.4 Methodology problem the frozen spec must fix

Plan §15.2 says "≥ 85% of native throughput". Today native and replay differ in four ways beyond what Python reads:

1. **Timer scope:** native excludes the preload; replay includes load and unload.
2. **Document structure:** native pipelines all documents through one queue; replay drains and rebuilds the pool per document. At 12 threads, every document ends with a tail where workers idle, and bo767 averages 71 pages per document.
3. **Memory release:** native never releases native memory; replay releases every 128 pages.
4. **Engine:** native uses its own copy of the worker, not `src/engine/`.

Measured on this machine at 7.25.0, 12 threads: native render-with-text took 106.0 s and replay 254.8 s (42%). At one thread the two were 1101 s and 1155 s (`apple…/index.md:31-38,128-134`). A good part of the 12-thread gap therefore comes from structure, not from the boundary (A C6 says the same: "a scaling gap, not a serial cost"). Against today's native reference, the 85% gate would fail even with a free boundary.

**Recommended fix (small):** add `--consume none` to the replay. The script, process, engine, document-serial structure, queue, memory release, eager render and timers all stay the same, and Python reads nothing but the result handle. This **null-consumer replay is the reference for the throughput gate.** The difference from the full replay is then exactly what Python reads and converts, which is what U2 is about. `run_scaling` stays the published native scaling curve, for continuity and context only. Cost: about 10 lines in the replay, plus 3 × ~3–5 min of runs. *(Rejected: a per-document mode in `run_scaling`. It is still not the production engine, and it is more code.)*

### 2.5 Frozen comparison spec (commit before any run, then run at that commit)

| Item (§14 3a) | Frozen value |
|---|---|
| **Same pages** | bo767 at `221c19e7…`, all 767 PDFs and 54,730 pages in dataset order, ordered identity `2599f474…`; no exclusions; every run records its page count, and a run with a different count is invalid. |
| **Eager render** | Scale 1.0 in every arm, with the default `RenderConfig` in both runners (they print their effective render and decode configs; the printouts are stored with the run). The replay's scale-1 image comes from the eager canvas (`pdf_parser.py:1312-1330`, `isclose` path), never from a re-render. |
| **Cell and shape consumption** | Full replay = today's `consume()` unchanged (script SHA-256 recorded): words and lines materialized, chars computed, shapes computed but not materialized, shape-line and connected-shape queries, bitmap rectangles, the RGB image. Null-consumer = the same decode and render options, nothing read. Native = render-with-text (words and lines created, nothing read). A later Python path (3c, 5c) must consume the **same list** through its own API: per-row word and line access, both shape queries, bitmap boxes, an RGB image at scale 1. |
| **Queue bound and retention** | `max_concurrent_results = 32` in every arm; the consumer holds ≤ 1 page; replay and null-consumer release native memory every 128 pages (as Docling does); native 0 (as published). |
| **Timer scope** | Gate throughput = pages / Σ document `total_s` (construction and load + processing + unload), the same in both replay arms. The three parts are reported separately. Native `wall_s` (excluding preload) is reported only as context, labelled as such. |
| **Threads** | 12 (the §15.2 point), with 3 fresh-process repetitions per arm; median and min-max reported. |
| **RSS reference** | Measured **at the pre-3a commit, before the legacy path changes**: replay t12 peak RSS (OS high-water mark, 50 ms profile), median of 3. This is the "today's replay" of §15.2. Also recorded: null-consumer t12 peak RSS (the engine's own floor) and native peak RSS (labelled: includes the preload of all 767 documents). |
| **Retained memory per page** | A new native probe. It drives `docling_threaded_renderer` over a fixed sample (proposed: every 25th page of bo767, about 2,200 pages, or the 466-file regression corpus), keeps every result, and reports (in-use heap after the results − after the loads) / pages. It uses `malloc_zone_statistics` on macOS and `mallinfo2` on glibc, with a coarse split into cells, page shapes, instructions and the rest. The same probe runs again after 3a.2 (the memory gate). Peak RAM stays below about 10 GB at today's retention. |
| **Hashes, flags, revision** | Everything listed in §2.1 that provenance already records, plus: source commit, the extension's build flags, `uv.lock` SHA-256, `DOCLING_*`/`OMP_*` environment, and the effective decode and render config dumps. |
| **RGB conversion** | Inside the timer (§2.6). |

### 2.6 RGB conversion (`run_performance_benchmarking_with_docling_settings.py:1057`)

**Recommendation: keep `.convert("RGB")` inside the timer, and freeze the end product rather than the call.** The consumer ends with an RGB `PIL.Image` at scale 1.0, and everything from the native canvas to that image is timed.

Reasoning:
- Docling's backend hands RGB page images on, so this is a cost Docling pays at the boundary, which is what U2 measures.
- Today's API makes it two full-page copies after the native one: `frombuffer(...).copy()` (`pdf_parser.py:1252-1257`), then `convert`. Excluding the conversion would hide part of exactly the cost the new `Image` (pixel-format enum, buffer protocol, `to_pil()`) is meant to remove.
- If a later API renders RGB natively or exposes a buffer Pillow can wrap, that path still ends at the same RGB image, so the comparison stays fair.
- Excluding it now and including it later (or the reverse) would bias the gate.

Separate timing of the conversion is not needed for the gate (L42). The null-consumer arm already isolates all Python-side work together.

### 2.7 Run cost on this Mac

Estimates from the 7.25.0 Apple page on the same hardware (wall time; Python 3.15 may differ):

| Option | Content | Wall | Peak RSS |
|---|---|---|---|
| **Recommended (reduced)** | refresh `THREADS=12 REPEATS=3 RUN_COMPARISON=-1 --memory-mode profile`: native both profiles (~3 × 210 s) + replay (~3 × 255 s); + null-consumer 3 × t12 (~10–15 min); + O1 native parse mode with shapes on and off, 2 × 3 × t12 (~6–8 min); + retained-memory probe (~5 min); setup and report (~10 min) | **≈ 50–70 min**, plus the download | native ≈ 15–16 GB (preload); replay ≈ 7 GB; probe ≤ 10 GB |
| Full matrix (as published) | 3 reps × {1,4,8,12} × native 2 profiles + replay + PDFium, plus the extras above | **≈ 6 h** (native ≈ 2.7 h, replay with PDFium ≈ 2.9 h) | same |
| Middle | `THREADS=1,12` (a one-thread anchor for the scaling claim) | ≈ 3.3 h | same |

The Mac may sleep (memory: resume after sleep). A run needs keep-awake for its whole length, and a stopped run cannot be resumed mid-series without the recovery script.

### 2.8 What the §15.2 thresholds need from the baseline

1. Full-replay and null-consumer throughput at t12 under the frozen scope (median and range). Their ratio is today's equivalent of the 85% figure; at 7.25.0 the full-replay-versus-native ratio was 42% at t12.
2. Replay t12 peak RSS (the 50% reference) and null-consumer t12 peak RSS. If the floor is already above 50% of the reference, the RSS gate is unreachable at a 32-page queue and must change (for example, measured at the same queue, or on live retained storage).
3. Retained bytes per page today, and what the queue bound implies: (32 + 12 + 1) × per-page bytes, the "live retained storage measured alongside RSS".
4. Variance from 3 repetitions, so the gates get a tolerance instead of point values.

The host proposes final numbers from these, and the user confirms (§7, decision A2).

---

## 3. Slice page

**No single page in the in-repo corpus covers every item.** Two pypdf scans over the 490 PDFs in `tests/data`, the pinned HF regression dataset, which is gitignored (`.gitignore:14`), found:

| Page | Covers |
|---|---|
| `regression/14445963425523837694-2.pdf` p1 | text, shapes, a DCT JPEG (328 kpx), clipping (`W n`), embedded fonts, marked content (MCID); also DeviceN, ICCBased, an Indexed palette, a shading, an ExtGState soft mask |
| `errors/4858995.pdf` p1 | text, **Type3 font**, embedded fonts, clipping, marked content, **widget**, an image soft mask (`qpdf --check`: no errors) |
| `regression/71fcd26c-8105-4690-8958-cf10be9b9787-2.pdf` p1 | the most likely **reduced JPEG** (2.55 Mpx), a **Separation** image (`tint_colorspace`), Indexed, a shading, soft masks |
| `cases/case_10.pdf` p1 | the only tiling **pattern** found, plus an image soft mask |

**Recommendation:** use the first two pages as "the slice page" (together they cover all eight listed features), and add the last two so the ASan run also reaches every §8 item-1 buffer type: patterns, shadings, soft masks, palettes, `tint_colorspace` and the redecoder. **No crafted fixture is needed.** A crafted one would also need a committed font program for the embedded-font case (the asset folder has only AFMs). Whether the JPEG is actually reduced must be checked once in 3a.2: the bitmap instruction must carry a redecoder at scale 1 (`bitmap.h:647-665`). If it does not, the test renders eagerly at scale 0.5 to force a reduction, which is cheaper than a fixture.

C++ tests today build their PDFs in memory (`test_locale.cpp:63`, `test_worker_containment.cpp:171`), and `tests/data` is not in git. The new ctest therefore takes its paths from the dataset directory and returns a skip code when the files are missing (as in the no-Python `checks.yml` job).

---

## 4. Closure audit items reachable in 3a

| §8 item | 3a (parser path) must certify | Belongs to 4c / 4e | Evidence and code |
|---|---|---|---|
| **1** retained buffers heap-owned and detached from QPDF | **All of it.** Every listed buffer is reachable from a published parser page: `page_image` stream buffers (`raw_stream_data` from `getRawStreamData`, `page_xobject_image.h:1126`; `jbig2_globals_data` `:1038,1051`; codec and decoded data: QPDF-owned `Buffer`s, which own their memory unless built over a caller pointer, `externals/include/qpdf/Buffer.hh:36-48`; our only `make_shared<Buffer>` moves owned data, `stream.h:987`), `soft_mask_data` and `soft_mask_instruction` (owns its decoded `group_`, `soft_mask_instruction.h:78-88`), `indexed_palette` (`page_image.h:116`), `tint_colorspace` (`page_image.h:110` → `pdf_resource<PAGE_COLORSPACE>` and `pdf_function` hold only decoded vectors, `page_colorspace.h:80-94`, `pdf_function.h:140-158`), the redecoder capture (`page_item<PAGE_IMAGE>` copied by value with an integer shift, `bitmap.h:653-665`), Type3 programs (CharProcs run during decode; `type3_procedure` handles are transient decode state, `pdf_states/text.h:104-112`), patterns (a `tiling_paint` owns decoded instructions, `render_instructions.h:1092-1133`), shadings (decoded stops, `:1375`), `marked_content_artifact` (`shared_ptr<const>` of strings, `page_cell.h:14,150`). `page_items/*.h` and `render_instructions.h` contain no `QPDF` member (only `page_dimension.h` uses QPDF types, in decode-time methods). | Editor-path buffers: 4e. | 3a: a code-audit table in the report plus the ASan run (item 5). |
| **2** nothing a finished Page reads is parser-, editor- or `thread_local`-scoped | **Tables and queries:** they read only page storage after finalization. **Eager image:** a heap copy (§1.1). | **Render:** the re-render path uses process-wide mutable caches (`freetype_font_cache::default_cache()`, `freetype_font_cache.h:72,209`; `default_resolver()`) and the `thread_local` CMYK memo (`blend2d_renderer.h:1656-1672`). Plan §14 puts "the cache ownership fixes of §8 item 2" and `RenderContext` in **4c**. 3a only records that a finished page does not *own* or dangle into them. | 3a: audit row; ASan run after the parser is destroyed. |
| **3** no lazy QPDF access from render, text, tables or queries | **All parser-path readers:** tables, `intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`, `get_marked_content`, eager render, re-render including the redecoder. `text(mode)` does not exist on the parser path yet (editor `extract_text`, 4e). | `Page::text` and editor reads: 4b and 4e. | Proof: QPDF, the buffer and the resources are destroyed before the readers run. QPDF 11/12 throws on handles of a destroyed `QPDF` rather than corrupting memory, so the test checks **both** ASan-clean and no exception or warning. |
| **4** worker containment | Already certified (2c). 3a must keep finalization **inside** the per-page `try` (§1.1). | — | `worker_containment` ctest stays green. |
| **5** ASan/UBSan proof | **Parser path:** decode → finalize → destroy everything else (unload the document, destroy the engine, `weak_ptr` to the decoder expired) → render (eager scale and a finer scale, to reach the redecoder) and run every query and table read, with results equal to values taken before the destruction. | **Editor path** (decode → finalize → edit the same page → results equal): **4e**. | §6 gives the route. |

---

## 5. O5 (how shapes and render instructions share storage) and O1

### 5.1 What the representations are today

- `page_shapes` holds one item per kept subpath: a flattened polyline in the page frame (rotated and boundary-translated), with style. Each item **also** holds the segment ops and points (`page_shape.h:83-90`).
- The shape instruction holds the same segments in unrotated user space, grouped per paint operator, with clip, paint mode, alpha, soft mask and tiling paint (`shape.h:813-940`). Render and all three shape queries read the instructions.
- The sanitized `shapes` is a third full copy (`page.h:2041`).
- The two are not the same data. Instructions skip unresolved-pattern fills that `page_shapes` keeps (`shape.h:897-907`), and `page_shapes` is flattened and per subpath.

### 5.2 Options

| Option | What it does | Risk | Gates |
|---|---|---|---|
| **a. Keep both, drop the dead copies** | Finalization drops sanitized `shapes`/`images`/`cells`, the `page_shape` segment vectors and the duplicate `char_cells`. `page_shapes` keeps the flattened per-subpath table that `shapes()` returns; instructions keep render geometry. | None for equality: dropped data has no reader. | Closure: same proof. Memory: the probe shows the drop and the remaining split between `page_shapes` and instructions. |
| b. Derive `shapes()` from instructions on demand | Instructions become canonical; flattening, the frame transform and the per-subpath split run at query time. | Must reproduce today's `page_shapes` exactly (flattening, `keep_shape`, boundary sanitizer, unresolved-pattern fills that have no instruction). The regression may change. | Needs a new equality proof on the corpus; saves only the flattened table. |
| c. `page_shapes` canonical, renderer reads them | — | Loses curves, clip and paint; the render regression changes. Rejected. | — |
| d. One point arena that both index into | Shared segment storage with per-view frame transforms. | A large redesign of two hot paths. | Over-engineered for 3a (L42). |

**Recommendation: (a) in 3a.** It meets the C7 rule ("not as independent full copies") at the level of what is retained: one flattened table for the public `shapes()` and one render geometry, no duplicate copy of either. It needs no algorithm change, so "results equal today's" holds by construction. The 3a.2 report records the probe's per-container bytes. Option (b) is revisited **only** if the probe shows `page_shapes` as a large share of retained bytes after (a); it then goes to 4b with O1, or to the backlog. What the gates must show: closure = the §4 item 5 run passes; memory = retained bytes per page after 3a.2 are **≤ the 3a.1 reference** on the same sample (expected far lower once QPDF, the buffer and resources go), with the split reported.

### 5.3 O1 measurement (recorded in 3a, decided in 4b)

`keep_shapes = false` suppresses both `page_shapes` and shape instructions (`shape.h:389-430`, `stream.h:1447,1509,1924`). It applies only to non-renderable decodes, because renderable implies shapes (plan §5). 3a.1 records, on bo767 at t12 with 3 repetitions each: `run_scaling --mode parse-without-bitmaps` with words and lines on and `--keep-shapes=true|false`, wall time and peak RSS. 3a.2 records the shape share of retained bytes from the probe. Together these replace A §6's synthetic −91% RSS / −31% time with a corpus figure.

---

## 6. Proposed split

Three serial sub-steps on `main`, one implementation agent each, reviewed together (as L17, L23, L37). The baseline must come first, because the RSS reference must predate any change to the legacy path. If 3a.2's agent has context left, 3a.2 and 3a.3 may merge.

### 3a.1 — Frozen spec and baseline (no library change)
- **Goal:** the 3a baseline of §2, measured with the comparison frozen first.
- **Scope:** (1) one commit with the frozen spec (§2.5, as a benchmark README section or `review/step3a1-baseline-spec.md`), the replay's `--consume none` flag and the retained-memory probe (`tests/cpp/`, behind the existing `DOCLING_PDF_BUILD_MEMORY_PROBE` option; no ctest). (2) Runs at that commit. (3) A results commit: the regenerated Apple M3 Max bo767 page (generator output, manifests intact), small text records of the null-consumer, O1 and probe runs under `review/bench/step3a/`, and the report with proposed §15.2 numbers. The host edits plan §15.2 after the user confirms them.
- **Exit:** the spec commit precedes the run commit; the baseline page and records are committed with the hashes, flags and revision of §2.5; the RSS reference is recorded; the §15.2 thresholds are proposed with evidence.
- **Verification (L40):** build the probe; smoke-run the probe and `--consume none` once on a couple of regression PDFs; pre-commit on the changed files. No test suite: no library code changes.
- **Cost:** small agent context; machine ≈ 1–1.5 h plus the download (reduced option).

### 3a.2 — Page finalization (parser path)
- **Goal:** immutable internal page storage built in the worker; decoder, QPDF, buffer and resources destroyed before publish.
- **Scope:**
  - A core-internal page-storage type (not public; the public `Page` comes in 3b) that receives the retained members of §1.2 by move.
  - The query methods move with it (`intersects_with`, `get_shape_lines`, `get_connected_shape_bounding_boxes`, `get_marked_content`, `to_page_frame_point`), along with timings and the frame fields.
  - `pdf_decoder<PAGE>::finalize()` returns the storage.
  - Called in both engine workers (§1.1) and in `run_scaling`'s mirror worker; `page_task_result` carries the storage.
  - Drop the dead copies (§5.2a).
  - Rebind pybind11 `PdfPageDecoder` and the results' `get()` to the storage with the same Python names. `PageParseResult` and Docling's private `get_page_shapes()` stay unchanged. Drop the two caller-less mutating bindings (`create_word_cells`/`create_line_cells`) and `save_pdf_page`.
  - The editor's own decode path (`docling_editor.h:1174-1190`) is untouched (4e).
- **Exit:** results equal today's on the regression corpus; the Python test suite is unchanged and green.
- **Verification:** checkpoint commits get a build and the directly affected tests (the PageParseResult, render-worker and rerender unit tests). End of sub-step, once: `uv run pytest tests/test_unit_*.py`, ctest (Python on and off), `test_regression_parse.py`, `test_regression_threaded_parse.py`, `test_regression_threaded_render.py`, pre-commit.
- **Cost:** medium-to-large context (`page.h` member moves, about 150 binding lines, 3 workers); machine ≈ 30–60 min of regression suites.

### 3a.3 — Closure proof, audit and O5
- **Goal:** plan §14 3a's exit proof and the decisions it feeds.
- **Scope:**
  - A `page_finalization` C++ test over the four pages of §3, following §4 item 5. Values before and after destruction must be equal; renders at the eager and a finer scale; every query and table read; skips without the dataset.
  - The closure-audit table (§4, items 1–3 and 5 certified for the parser path; item 2's render part handed to 4c; the editor path to 4e).
  - The O5 record (§5.2) and the O1 numbers.
  - The retained-memory probe rerun on the 3a.1 sample, which is the memory gate.
- **Exit:** the ASan/UBSan finalization proof passes for the slice page; the memory gate is met.
- **Verification:**
  - **ASan/UBSan route:** primary is an **arm64 Linux container** (Rancher Desktop, as in 2b and 2e: Ubuntu 24.04 or CentOS Stream 10 with `libasan`/`libubsan`, GCC 13/14). Build with Python off and `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g -fno-sanitize-recover=undefined"` plus the same linker flags (`CMakeLists.txt:98` appends `-O3` to `CMAKE_CXX_FLAGS`, which the in-tree subprojects inherit), with `tests/data` mounted read-only. Run `page_finalization`, plus `threaded_cancellation` and `worker_containment` (free in the same build), with `ASAN_OPTIONS=detect_leaks=0` unless the container gets `--cap-add=SYS_PTRACE` (LSan needs ptrace; leaks are not the claim).
  - **Why not macOS first:** Apple clang 21's runtime is present, but `.plans/completed/fix-runtime-errors.md:220-223` records it deadlocking before `main` on an earlier macOS. Homebrew LLVM is not installed. A macOS ASan run is optional extra evidence.
  - **Known limit:** Blend2D's JIT code and the bundled dependencies built outside the tree are not instrumented. Every access *from our code* to freed QPDF or decoder memory is still caught, because ASan replaces the allocator process-wide.
  - **After that:** the full suite once more only if 3a.3 changed library code (pre-commit regardless).
- **Cost:** small-to-medium context; machine ≈ 30–45 min for the first sanitizer build of the bundled dependencies, plus minutes of runs.

---

## 7. Decisions

### (a) Genuine user decisions

**A1. The benchmark run (machine time, dataset download, keep-awake).**
- Options:
  - (i) **reduced: t12 only, 3 repetitions, no PDFium, plus the null-consumer, O1 and probe runs**: ≈ 1–1.5 h;
  - (ii) the full published matrix: ≈ 6 h;
  - (iii) `THREADS=1,12`: ≈ 3.3 h.
- Each option includes downloading bo767 (≈ 3–4 GB, estimated, into `~/.cache/huggingface`) and keeping the Mac awake.
- **Recommendation: (i).** §15.2 is defined at 12 threads only; the full scaling curve is not a 3a or 5c gate (L42).

**A2. The §15.2 gate definition.**
- Options:
  - (i) **the throughput reference is the null-consumer replay** (same engine, process, document structure and timers, §2.4); the RSS reference is replay t12 peak RSS at the pre-3a commit, queue 32, one page held;
  - (ii) keep `run_scaling` as the reference, as written.
- **Recommendation: (i).** Under (ii) the 85% gate is unreachable by construction, because of the timer scope and per-document drain.
- The numbers (85% / 50% as proposed, or adjusted) are confirmed after 3a.1 from the measured baseline. The host brings them with a recommendation; the user only confirms.

### (b) Engineering and host decisions (recommended; the user may override)

- **B1. Finalization design:**
  - Chosen: move the content into a new internal page-storage type and rebind the existing pybind11 `PdfPageDecoder` names to it.
  - Rejected: keeping the decoder and finalizing it in place. It mixes lifecycle roles, and 3b would wrap a decoder-shaped object.
  - Rejected: publishing storage *and* decoder. That is two copies, and memory gets worse.
  - This meets the migration rule's intent (the Python `PageParseResult` contract is intact until 5b) without retaining the C++ decoder.
- **B2. Baseline commit:** the pre-3a.2 commit (current `main` plus the 3a.1 harness commit), labelled "8.0.0-dev at <sha>; implementation equal to 7.28.0 except steps 1a–2e". A rerun at `2c1d106` would need the pre-rename tooling, and the port steps since are performance-neutral by design. The baseline stays reproducible from its pinned commit even after 3a.2 lands, so a late review finding on the spec can be fixed by a rerun.
- **B3. Published pages:** add the new Apple bo767 page through the generator. Keep the 7.25.0 Apple pages and the 7.26.0 AMD page as history (the AMD page cannot be regenerated here; L29 finding 5 is answered by the new page's generator output).
- **B4. RGB conversion:** inside the timer, with the end product frozen (§2.6).
- **B5. O5:** option (a) (§5.2), revisited only on probe evidence.
- **B6. Slice pages:** four real corpus pages; no crafted fixture (§3).
- **B7. ASan/UBSan route:** an arm64 Linux container first (§6, 3a.3).
- **B8. Scope cuts (pushback, L42 and HOST-PROMPT rule 8):**
  - No allocator accounting beyond one in-use-heap probe.
  - No full scaling matrix.
  - No regeneration of the AMD page.
  - No shared shape and instruction arena.
  - No public `Page` in 3a (3b).
  - Editor-path finalization stays in 4e; render cache ownership and `RenderContext` in 4c.
  - The legacy `run_performance_benchmarking.py` is untouched.
  - Not cut: everything the 3a exit names, namely the frozen spec, the RSS reference first, the ASan/UBSan proof and results equal on the regression corpus.

### Bugs and gaps noticed (classification)

| Finding | Class | Action |
|---|---|---|
| Published pages compare native and replay under different timer scopes and document structures (§2.4). Native peak RSS includes the preload of all documents. | pre-existing (methodology) | Fixed by the frozen spec in 3a.1; no code bug. |
| Duplicate retained copies (`char_cells`, sanitized `cells`/`shapes`/`images`, `page_shape` segments) and a QPDF plus buffer per published page. | pre-existing (memory) | In 3a scope as part of finalization (§5.2a), not as a bug fix. |
| `page_item_sanitator<PAGE_DIMENSION>::sanitize(PAGE_SHAPES)` sets `is_contained_in_boundary = true` in both branches (`page_dimension.h:250-256`), so its filter never filters. | pre-existing, upstream | Has no effect on output. Not worth fixing; at most a backlog line. |
| The re-render path uses process-default caches (`pybind_parse.cpp:812`). | pre-existing | 4c (RenderContext), already planned. |

None of these is critical (L42).
