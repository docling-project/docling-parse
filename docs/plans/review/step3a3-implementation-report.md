# Step 3a.3 (closure proof, closure audit, O5): implementation report

- Scope: ledger L44 (B5, B6, B7), L47 (3a.2's open items), L40, L42; scoping report §3, §4, §5, §6 "3a.3"; 3a.2 report §8; plan §8 (all of it), §14 "3a" exit, §13.5 (container route).
- Base: `5b9ff3b` on `main`. Commits `b52c1e0..93f2258` plus this report, as Christoph Auer with sign-off. Nothing pushed; no branch or worktree; `LEDGER.md` and the plan not edited; no library code changed (`src/`, `app/`, the Python API and the C ABI untouched).
- Verdict: **done; the 3a exit is met.** The plan §8 item 5 proof for the parser path passes under ASan/UBSan in an arm64 Linux container. A finished page is decoded, finalized, and everything else is destroyed (decoder, resources, QPDF handles, one-page QPDF and buffer, document, source bytes, and on the engine route the renderer engine). Its first renders (scale 1 and 2, including the JPEG redecoder) and every query then equal a reference taken with everything alive. There are no sanitizer reports in our code. The bite check fails as it should (heap-use-after-free). "Results equal today's on the regression corpus" was shown in 3a.2, and the whole pytest run here equals the baseline. All §8 items 1–3 that the parser path reaches are certified. What remains is the render caches (item 2) for 4c, and the editor path and `text()` for 4b/4e (§5).

## 1. Commits

| Commit | What |
|---|---|
| `b52c1e0` | `tests/test_unit_performance_report.py`: the launcher's fixture repository gets a `uv.lock`, and the test checks `uv_lock_sha256` (§7). |
| `f496d98` | `tests/cpp/test_page_finalization.cpp` and its ctest case `page_finalization` under `DOCLING_PDF_BUILD_THREADED_TESTS` (so it also builds in the no-Python build). |
| `ec74de9` | `.github/workflows/checks.yml`: the no-Python job builds `page_finalization` too. That job runs every registered ctest case, so an unbuilt target would fail it; without the dataset the case skips (77). |
| `93f2258` | The test also requires the §8 item-1 buffer kinds (palette, soft mask, shading, tiling pattern); the fourth slice page is replaced (§2.1); logged warnings are compared with the reference instead of required to be zero (§2.2). |
| this report | `docs/plans/review/step3a3-implementation-report.md` |

## 2. The finalization proof (`page_finalization`)

### 2.1 Slice pages

Page 1 of each, from the gitignored regression dataset (`tests/data`); the test returns 77 (ctest skip) when one is missing.

| Page | Brings (as the test reads it from the finished storage) |
|---|---|
| `regression/14445963425523837694-2.pdf` | text, shapes, a reduced DCT JPEG, clipping, embedded fonts, marked content, an indexed palette, a shading |
| `errors/4858995.pdf` | text, shapes, clipping, embedded and **Type3** fonts, marked content, a **widget**, a soft mask |
| `regression/71fcd26c-8105-4690-8958-cf10be9b9787-2.pdf` | the **reduced JPEG** (its redecoder runs), a **Separation image** (`tint_colorspace`), an indexed palette, a shading, soft masks |
| `regression/14911938403731335361-1.pdf` | a **tiling pattern** (`tiling_paint` with its decoded cell instructions), text, shapes, clipping, embedded fonts, marked content |

**Deviation from the scoping report (§3):** its fourth page, `cases/case_10.pdf`, does not have a tiling pattern. Its page `/Resources /Pattern` is an empty dictionary (object 41 in `qpdf --qdf`), which the scoping report's pypdf key scan counted. The decoded storage had no tiling paint, so the coverage check failed. `regression/14911938403731335361-1.pdf` replaces it; it was found by grepping the corpus for `/PatternType 1` and checking the decoded instructions. `case_10.pdf` brought nothing else that the other three pages lack, and it is a 94 MB file. The JPEG **is** reduced at scale 1 (the coverage check calls `redecoded_for(2.0)` and gets new samples), so the eager scale stays 1 and the 0.5 fallback of the scoping report is not needed.

### 2.2 What the test does

Every page goes through three runs (`tests/cpp/test_page_finalization.cpp`):

1. **Reference, with everything alive.** `pdf_decoder<DOCUMENT>` from the bytes, `make_thread_safe_page_decoder(0)`, `decode_page`, word and line cells, `finalize()`; the document and the decoder stay in scope while the storage is read. It is read twice and the second read is kept: the first warms the process-wide font resolver, whose one-time "Blend2D cannot read this font file" warnings are not the page's.
2. **Direct route.** The same decode and `finalize()` inside a scope that holds the source bytes, the document and the decoder. After the scope, `weak_ptr`s to the decoder and to the source bytes **must be expired**, so the decoder (its resources, its QPDF handles, its one-page QPDF and buffer) and the document are destroyed. Only then is the storage read for the first time.
3. **Engine route.** `docling_threaded_renderer` (1 thread, eager render at scale 1) loads the bytes, decodes, renders and finalizes in its worker, exactly as in production. The test takes `result.page` and the eager image, then calls `unload_all_documents()` and destroys the engine (workers joined, document freed; the source bytes are freed too) before the first read of the storage.

A read ("snapshot") is everything the storage exposes. `page_storage::get()` covers the dimension, char cells, shapes, images, widgets and links; the snapshot adds word cells, line cells, `get_marked_content()`, `get_shape_lines()`, `get_connected_shape_bounding_boxes(1.0)`, `to_page_frame_point`, and `intersects_with` on a 4×4 grid of the crop box for chars, shapes and bitmaps separately. It also hashes every byte of every retained image buffer (raw, codec, decoded stream; JBIG2 globals; soft mask; palette). Finally it renders at scale 1 and at scale 2 with a fresh `renderer<BLEND2D>(config)`, the re-render path of `PageParseResult.get_image()`. The scale-2 render reaches the bitmap redecoder, so the encoded bytes it captured are decoded again after the destruction, and it also draws the Separation image through `tint_colorspace`, the soft masks, the shadings, the tiling cell and the embedded and Type3 fonts. The snapshot also records how many warnings loguru delivered while the reads ran (a callback at WARNING, whatever the stderr level).

The test requires:
- the direct and engine snapshots to equal the reference byte for byte (values, both render hashes, the warning count);
- the engine's eager image to equal the reference's scale-1 render;
- no exception (QPDF throws on a handle of a destroyed `QPDF`, scoping §4 item 3);
- the four pages together to cover text, shapes, a reduced JPEG, clipping, embedded and Type3 fonts, marked content, a widget, a tint colour space, an indexed palette, a soft mask, a shading and a tiling pattern.

Before the change in `93f2258` it required zero warnings during the late reads. That holds on the slice pages, but rendering logs on its own (`build_clip_mask: skipping invalid clip path`, 244 times on `regression/3763025099401294496-2.pdf`, in the reference as much as after destruction), so zero is not the claim; equality with the reference is.

### 2.3 Build wiring

ctest `page_finalization` with the dataset path `${CMAKE_CURRENT_SOURCE_DIR}/tests/data`, `SKIP_RETURN_CODE 77`, `TIMEOUT 600`, the `DOCLING_PDF_RESOURCES` environment of its neighbours, and `docling_pdf_core` as its only link dependency. It sits next to `worker_containment` under `DOCLING_PDF_BUILD_THREADED_TESTS`, which the no-Python build of `checks.yml` enables. Plain macOS Release: 4 s.

## 3. Sanitizer route and results

**Route (L44 B7, plan §13.5).** Rancher Desktop, `ubuntu:noble` `linux/arm64` with `g++ make cmake git ca-certificates zlib1g-dev pkg-config file binutils` (image `docling-pdf-asan:3a3`): GCC 13.3.0, CMake 3.28.3, libasan 8, libubsan 1. Started as `docker run -d --platform linux/arm64 --memory 12g --memory-swap 12g -v tests/data:/src/tests/data:ro`. The source went in with `git archive HEAD`; the edited test file was later copied in with `docker cp`. The bundled dependencies were cloned and built inside the container. Configure: Release, `DOCLING_PDF_BUILD_PYTHON=OFF`, `DOCLING_PDF_BUILD_THREADED_TESTS=ON`, `CMAKE_CXX_FLAGS`/`CMAKE_C_FLAGS` = `-fsanitize=address,undefined -fno-sanitize-address-use-after-scope -fno-omit-frame-pointer -g` (CMake appends `-O3`), `CMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined`. Targets: the five `checks.yml` tests plus `page_finalization`. `ldd page_finalization` shows `libasan.so.8` and `libubsan.so.1`. Run options: `ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0`, `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1:suppressions=ubsan.supp`. Afterwards the logs were copied out with `docker cp` (`/tmp/step3a3/docker/out/`), and the container and the image were removed (`docker ps -a` empty, no `asan` image left).

**How it got there.** Three findings came up on the way, all in Blend2D or asmjit or the toolchain, and all already in the **reference** reads, before anything was destroyed:

| Run | Finding | Class | What changed |
|---|---|---|---|
| 1 (`-fno-sanitize-recover=undefined`) | ASan **stack-use-after-scope** in asmjit's JIT compiler (`asmjit/core/operand.h:1227`, `Reg::signature_of`, called from Blend2D's `FillAnalyticPart::compile`). The address lies inside the **global** `signature_table` (`operand.h:1217`), so this is GCC's scope poisoning misfiring, not a stack access. The runtime flag `detect_stack_use_after_scope=0` did not help, because GCC poisons inline. | upstream (toolchain false positive) | rebuilt with `-fno-sanitize-address-use-after-scope` |
| 2 | UBSan **signed integer overflow** in `arm_neon.h:310` (`vaddq_s8`), from Blend2D's `simd_add_i8` (`blend2d/simd/simdarm_p.h:1432`) in its TrueType glyph-outline SIMD code (`otglyfsimdimpl_p.h:144,374,452,674-685`); 7 sites. GCC's `arm_neon.h` implements the intrinsic with C `+` on `int8x16_t`, so UBSan checks a lane-wise wraparound that the intrinsic defines. | upstream (toolchain/Blend2D) | rebuilt with recoverable UBSan; `halt_on_error=1` plus the one-line suppressions file `signed-integer-overflow:arm_neon.h` |
| 3 | No report, but page 2's reference render did not finish in 9 minutes (macOS Release: under 1 s). A stack taken through ASan's SEGV handler showed `__asan_stack_malloc` (the use-after-return fake stack) in the per-pixel lambda of `renderer::build_bitmap_image` (`blend2d_renderer.h:2746`). | not a bug (sanitizer cost) | `detect_stack_use_after_return=0` |

The report-all run (`halt_on_error=0`, no suppressions) listed exactly the 7 `arm_neon.h` sites and nothing else, with `rc=0` and ASan silent.

**Final result.** `page_finalization` under ASan/UBSan: **all four pages pass on both routes, 18 s, no ASan or UBSan report** (strict run: `halt_on_error=1`, suppressions as above). ctest in the sanitizer build: **5 passed, 1 skipped of 6** (`threaded_cancellation`, `worker_containment`, `page_finalization`, `resource_lookup_env`, `resource_lookup_library` pass; `locale_numeric` skips because the container has no comma-decimal locale, as in 2b).

What is excluded, and why it does not weaken the claim: heap use-after-free, heap overflow and every UBSan check except signed overflow inside `arm_neon.h` stay on. Freed decoder, QPDF, buffer and document memory is heap memory. Stack use-after-scope and use-after-return are off; the destroyed objects are not on the stack. Leak detection is off (scoping §6: LSan needs ptrace, and leaks are not the claim). The bundled libraries built by their own build systems (qpdf, libjpeg-turbo, OpenJPEG, lcms2, FreeType) are not instrumented, but ASan replaces the allocator process-wide, so any access from our code to freed memory is still caught. Blend2D and asmjit are built in the tree and are instrumented.

## 4. Bite check

The claim: if finalization leaves a field in the decoder and the storage reads it there, the proof fails. The patch (applied only inside the container, never in the repository, `/tmp/step3a3/docker/bite.py`) changes two lines. `finalize()` no longer moves `instructions` into the storage; it sets `page->bite_source = &instructions`. `page_storage::get_instructions()` returns `*bite_source` when it is set. Result, run once:

```
==21590==ERROR: AddressSanitizer: heap-use-after-free on address 0x51a000012450
READ of size 8 at 0x51a000012450 thread T0
    #0 in pdflib::renderer<0>::set_size(pdflib::size_instruction&) src/render/blend2d_renderer.h:2185
    #1 in pdf_render_instructions::iterate_over_instructions<renderer<0>>  src/parse/page_items/render_instructions.h
    #2 in render tests/cpp/test_page_finalization.cpp:101
    #4 in counted_snapshot tests/cpp/test_page_finalization.cpp:250
    #5 in main tests/cpp/test_page_finalization.cpp:362          <- direct route, first read
freed by thread T0 here:
    #0 in operator delete(void*, unsigned long)
    #5 in _Sp_counted_ptr_inplace<pdflib::pdf_decoder<PAGE>>::_M_destroy()
    #9 in __weak_ptr<pdflib::pdf_decoder<PAGE>>::~__weak_ptr()
```

`rc=1` after 1 s. The reference (decoder alive) passed, and the first read after destruction on the direct route failed. The memory was freed when the test's own `weak_ptr` to the decoder was released: the decoder comes from `make_shared`, so its block lives until the last weak reference goes. The test therefore keeps that `weak_ptr` inside the route's scope, not in the caller.

## 5. Closure audit (plan §8, parser path)

Status per item: **certified (3a)** with evidence, or **deferred** with the reason and where. "Proof" means the §2 test under ASan/UBSan (§3).

| §8 item | Part | Status | Evidence |
|---|---|---|---|
| 1 | `page_image` stream buffers (`raw_stream_data`, `codec_stream_data`, `decoded_stream_data`, `jbig2_globals_data`) | **certified** | `shared_ptr<Buffer>` members (`src/parse/page_items/page_image.h:85,91,93,123`). Filled by `getRawStreamData()` / `getStreamData()` (`src/parse/pdf_resources/page_xobject_image.h:1126,1140,1038,1051`), which return `Buffer`s that own their memory, or by `stream_filters::apply_filters` (`:1178`, a new owned `Buffer`). Our two `make_shared<Buffer>` own their data (`stream.h:987` moves a string in; `page_xobject_image.h:1835` allocates). No `Buffer(unsigned char*, size)` over QPDF memory. Proof: every byte hashed and both renders after destruction, equal to the reference. |
| 1 | soft masks | **certified** | Image masks: `soft_mask_data` is a `shared_ptr<vector<uint8_t>>` (`page_image.h:94`). ExtGState masks: `soft_mask_instruction` owns its decoded group `pdf_render_instructions group_` and transfer bytes (`src/parse/page_items/soft_mask_instruction.h:78-88`). Proof: soft masks on pages 2 and 3, drawn after destruction. |
| 1 | palettes | **certified** | `indexed_palette` is a `shared_ptr<vector<uint8_t>>` (`page_image.h:116`). Proof: pages 1 and 3, hashed and drawn. |
| 1 | `tint_colorspace` (3a.2 open item) | **certified** | `shared_ptr<pdf_resource<PAGE_COLORSPACE>>` (`page_image.h:110`). Its members are decoded values only: family, component count, base and alternate spaces (same type), `lookup_` bytes, colorant names and a `shared_ptr<pdf_function>` (`src/parse/pdf_resources/page_colorspace.h:78-94`). `pdf_function` holds vectors and child functions (`pdf_function.h:138-159`). `QPDFObjectHandle` appears only as a parameter of the parse methods (`page_colorspace.h:22,58,60,64`), never as a member. Proof: the Separation image of page 3 is drawn through it after destruction. |
| 1 | bitmap redecoder captures (`bitmap.h:653-665`, 3a.2 open item) | **certified** | The lambda captures `image` (a `page_item<PAGE_IMAGE>`) **by value** and an `int` (`src/parse/pdf_states/bitmap.h:653-666`). The copy shares the `shared_ptr<Buffer>` stream data above (heap-owned) and holds no QPDF handle (row 1). `decode_samples` reads only that copy (`:666`). Proof: the scale-2 render after destruction runs the redecoder of page 3's reduced JPEG and matches the reference. |
| 1 | Type3 programs | **certified** | CharProcs run during decode. The QPDF handles in `type3_procedure` (`src/parse/pdf_states/text.h:104-112`) are transient stream-decoder state, emptied after each show-string; what reaches the page is decoded text, shape and bitmap instructions. Proof: page 2's Type3 glyphs drawn after destruction. |
| 1 | patterns | **certified** | `tiling_paint` holds `shared_ptr<pdf_render_instructions> cell_` with decoded instructions, a matrix, steps and a box (`src/parse/page_items/render_instructions.h:1132-1137`). The destroyed `pdf_resource<PAGE_PATTERN>` cached the same `shared_ptr`; destroying the cache leaves the page's reference. Proof: page 4's tiling pattern drawn after destruction. |
| 1 | shadings | **certified** | `shading_instruction` holds decoded geometry, coordinates, matrix and stops by value (`render_instructions.h:1371-1379`). Proof: pages 1 and 3. |
| 1 | `marked_content_artifact` | **certified** | `shared_ptr<const marked_content_artifact>` of two strings (`src/parse/page_items/page_cell.h:14,150`). Proof: `get_marked_content()` after destruction, equal to the reference (pages 1, 2, 4). |
| 1 | embedded font programs | **certified** | `embedded_font_blob` holds `shared_ptr<const vector<uint8_t>> bytes` (`src/parse/page_items/embedded_font_blob.h:104`), shared by the page's text instructions. Proof: embedded fonts drawn after destruction (pages 1, 2). |
| 1 | the storage itself | **certified** | `page_storage` holds no QPDF object, handle or source buffer (`src/parse/pdf_decoders/page_storage.h:95-126`); `page_items/*.h`, `render_instructions.h` and `soft_mask_instruction.h` have no QPDF member (only `page_dimension.h` names QPDF types, in decode-time methods). Proof: `weak_ptr`s to the decoder and the source bytes expire before the first read. |
| 1 | editor-path buffers | **deferred → 4e** | Editor finalization is 4e (plan §14); the editor decodes through its own path (`src/engine/docling_editor.h`). |
| 2 | tables and queries | **certified** | `page_storage`'s getters and queries read only its own members (`page_storage.h:31-85`, definitions `:128-615`). Proof: every query after destruction equals the reference. |
| 2 | eager image | **certified** | `get_canvas()` returns a heap copy, not the worker's canvas pool (`src/render/blend2d_renderer.h:138`; scoping §1.1). Proof: the engine route compares the eager image after the engine is destroyed. |
| 2 | worker-scoped render caches (font resolver, embedded font cache, FreeType cache, glyph-box cache, canvas pool; `src/engine/docling_threaded_renderer.h:86-95`) | **certified (not owned by the page)** | The eager render's renderer is a local of the worker loop (`docling_threaded_renderer.h:147-170`); nothing of it is stored in the page. Proof: the engine route reads and re-renders after the engine (and with it every worker cache) is destroyed. |
| 2 | process-wide font cache `freetype_font_cache::default_cache()` and `blend2d_font_resolver::default_resolver()` | **deferred → 4c** | Not owned or referenced by the page, but the re-render path builds `renderer<BLEND2D>(config)` over them (`app/pybind_parse.cpp:807`; `src/render/freetype_font_cache.h:72,209`; `src/render/blend2d_font_resolver.h:46,307`; `src/render/blend2d_renderer.h:297`). They are process-wide mutable state, so a finished page's render depends on them. Plan §14 puts the cache ownership fixes of §8 item 2 and `RenderContext` in 4c. |
| 2 | `thread_local` CMYK memo | **deferred → 4c** | `cmyk_bytes_to_rgb` memoises in `thread_local` arrays (`src/render/blend2d_renderer.h:1665-1672`), used by every render, eager or re-render. It is a pure-function cache (a hit equals recomputing), so it cannot change a pixel, but it is `thread_local` state a finished page's render reads. 4c (`RenderContext`). |
| 3 | no lazy QPDF access from render, tables, queries (parser path) | **certified** | No reader in `page_storage.h` names a QPDF type; the redecoder reads only its own copy (item 1). Proof: everything after destruction, with no exception and the same warnings as the reference. `text(mode)` does not exist on the parser path yet. |
| 3 | `Page::text` and editor reads | **deferred → 4b / 4e** | Not on the parser path yet (scoping §4). |
| 4 | worker containment | **certified (unchanged)** | Finalization is inside the per-page `try` (`src/engine/docling_threaded_parser.h:89-92`, `src/engine/docling_threaded_renderer.h:177-180`, 3a.2). `worker_containment` passes in all three builds (§6), under ASan/UBSan too. |
| 5 | ASan/UBSan proof, parser path | **certified** | §2–§4: four slice pages, two routes, ASan/UBSan clean in our code, bite check fails with heap-use-after-free. |
| 5 | editor path (decode → finalize → edit → equal) | **deferred → 4e** | Plan §8 item 5, §14 4e. |

## 6. O5

**Option (a), as decided in L44 B5: keep both representations and drop the dead copies.** 3a.2 did this (`b252cb4`). `page_shapes` keeps the flattened per-subpath table that `get_page_shapes()` returns, and the shape instructions keep the render geometry the renderer and the three shape queries read. The duplicate `char_cells`, the sanitized `shapes`/`images` and the per-shape segment track are no longer produced. On the 3a.1 bo767 sample (2,190 pages), retained memory fell from 9.47 MB to 7.09 MB per page, and **`page_shapes` is 41 KB of it, 0.6 %** (3a.2 report §7, L47 (3)). Option (b) (derive `shapes()` from the instructions) would save at most that 0.6 % and would need a new equality proof, so it has no memory case and is not pursued. The larger share, decoded bitmap samples kept for re-rendering (48 %), is a render-closure question for 4c (L47 (3)), not O5. No new measurement was made.

## 7. Benchmark-tooling fix

`test_launcher_downloads_selected_repository_and_checks_snapshot_counts` had 6 of its 12 cases failing since 3a.1's `7835189`: the launcher's metadata block hashes `uv.lock` (`scripts/benchmarking/refresh_performance_benchmarks.sh:392`), and the fake repository the test builds had none (`FileNotFoundError: 'uv.lock'`; the 6 `default_snapshot=True` cases exit earlier, at the count check). The fixture now writes a `uv.lock`, and the non-default cases check that `metadata["uv_lock_sha256"]` is its SHA-256. The launcher is unchanged. All 12 cases pass.

## 8. Final checks (once, at the end, L40)

macOS 27, Apple M3 Max, at `93f2258` (the report adds no code). Checkpoint commits got only a build and the directly affected test.

| Check | Result | Baseline (L47, 3a.2) |
|---|---|---|
| `uv run pytest tests` (whole suite, 1309 collected) | **1292 passed / 2 failed / 15 skipped** (25 min) | 1292 / 2 / 15 (since 3a.1: 1286 / 8 / 15) |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]` and `[after-sync-…]`, the known environment-dependent ones | same 2 |
| ctest, normal build (fresh `/tmp/step3a3/build-py`, Python on, threaded/structure/memory-probe/Blend2D tests) | **14/14** (`page_finalization` 3.6 s) | 13/13 + the new case |
| ctest, `build-native` (fresh `/tmp/step3a3/build-native`, the `checks.yml` configure and target list, Python off) | **6/6** | 5/5 + the new case |
| `uv run pre-commit run --all-files` | **green** | green |
| ctest in the ASan/UBSan container build (§3) | 5 passed, 1 skipped (`locale_numeric`, no comma locale) | — |

The 6 launcher cases that failed since `7835189` pass (§7). Everything else equals the baseline.

## 9. Not verified

- **The Python binding under ASan.** The test calls the C++ storage directly. Its re-render function is the body of pybind's `render_image` (`app/pybind_parse.cpp:804-822`), but the pybind11 module itself was not built or run with sanitizers.
- **Other toolchains and platforms under sanitizers.** No clang ASan, no macOS ASan (scoping §6: Apple's runtime deadlocked before `main` on an earlier macOS), no x86_64, no Windows. One GCC 13 aarch64 run.
- **Leaks, stack use-after-scope and use-after-return** were not checked (§3). TSan was not run; no concurrency claim is made.
- **Pages beyond the four.** The proof holds for these pages and the item kinds they contain. Other buffer kinds that are reachable but not on them, such as JBIG2 globals, CCITT and JPX, are certified by code reading only (§5 row 1).
- **The `checks.yml` change** never ran on GitHub (Q16). Whether CI has `tests/data` at that step decides between a run and a skip; both pass.
- The engine route uses one worker thread; multi-worker publication was certified in 2c and was not rerun under sanitizers.

## 10. Backlog candidates (L42)

None of these is critical, and none was introduced by 3a.2 or 3a.3.

| Item | Class |
|---|---|
| A GCC 13 ASan build reports asmjit's global `signature_table` (`asmjit/core/operand.h:1217-1227`) as stack-use-after-scope. Sanitizer builds need `-fno-sanitize-address-use-after-scope` (or clang); worth recording in any future sanitizer CI job. | upstream (toolchain false positive, asmjit) |
| GCC 13 UBSan flags `vaddq_s8` wraparound in Blend2D's TrueType SIMD outline code (`blend2d/simd/simdarm_p.h:1432` via `arm_neon.h:310`). The intrinsic defines the wrap, so a sanitizer job needs the one-line suppression `signed-integer-overflow:arm_neon.h`. | upstream (toolchain/Blend2D) |
| The scoping report's slice-page table (§3) lists `cases/case_10.pdf` as the tiling-pattern page; its `/Pattern` resource is an empty dictionary. This is a documentation error, corrected by this step's page choice (§2.1). | pre-existing (doc) |
