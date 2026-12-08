# Step 5b.1 implementation report: the structure tree in DocumentInfo (L159) and the private render export (L158)

Base `b36fd8a` (branch `main`, tree clean). Inputs: `LEDGER.md` (L6, L7, U1, L40, L42, L60, L62 (3), L70, L89, L91,
L96, L97, L139, L158, L159, L166, L167), `review/step5b-scoping.md` §1.1, §3 (a), (b), §4, §5, §6, §9, the 4d.1–4d.4
reports, `review/step4f-fixup-report.md`, `review/step4f7-implementation-report.md`. Route: macOS arm64, Apple clang;
fresh builds in `/tmp/step5b1/build` (C ABI and C++ tests, no Python) and `/tmp/step5b1/build-py` (Python, memory
probe, structure, threaded and Blend2D tests); Rust 1.100.1 and 1.75.0 (Homebrew rustup); one short `ubuntu:noble`
arm64 container for bindgen only. No VM, no RHEL, no full pytest suite (5b.6), no load loop (no concurrency claim
is made). **MSVC: not verified.**

**Verdict: done.** The structure tree is in `DocumentInfo` as one JSON text in all four languages; the private render
export exists as one C entry bound as one underscore function in `_native`; both are byte-equal to the pybind11
output on the whole corpus (0 differences); the pybind11 module now shares the export implementation. No user
decision is open.

## 1. Commits (`b36fd8a..`, this report last)

| Commit | Subject |
|---|---|
| `593adda` | feat(5b.1): the structure tree in DocumentInfo as one JSON text in the legacy get_structure shape, in C, C++, Python and Rust (L159) |
| `aa47fdb` | feat(5b.1): the private render export: dpdf_private_page_render_export and _native._page_render_export (L158) |
| `d83bbb6` | feat(5b.1): the one-time corpus proof that the structure tree and the private render export are byte-equal to the pybind11 output |
| `78f0841` | feat(5b.1): the pybind11 render exports use the shared implementation (L158) |
| (last) | docs(5b.1): implementation report |

All as the configured user, `-s`, with the `Co-Authored-By` trailer; nothing pushed, no branch. Each commit built and
passed its tests and pre-commit before it was made (§5). `git diff --shortstat b36fd8a 78f0841`: 18 files,
+844/−351:

- C ABI: `include/docling_pdf.h` +4, `src/capi/docling_pdf.cpp` +55, `src/capi/docling_pdf_private.h` +31 (new);
- shared export: `src/parse/page_items/render_instructions_export.h` +343 (new; the visitors moved from
  `app/pybind_parse.cpp`, −327/+17 there), `src/pybind/utils/pybind11_json.h` +8/−7;
- C++ SDK `include/docling_pdf.hpp` +2; nanobind `src/python/native.cpp` +36; stub `docling_pdf/_native.pyi` +6;
- Rust: `bindings.rs` +7 (generated), `info.rs` +5, `tests/conformance.rs` +8/−3;
- tests: `tests/conformance/docinfo.tsv` +4, `tests/c/c_consumer.c` +77/−3, `tests/cpp/test_sdk_conformance.cpp`
  +4/−3, `tests/test_unit_native_conformance.py` +3/−2, `tests/test_regression_native_export_equality.py` +228 (new);
- `docs/api/spec.md` +6/−6.

Not touched: the L60 items (`release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`, the renderer
engine, the parser/renderer split), the structure reader and every other engine file, the legacy Python tests,
helpers and scripts, reference data, `.references/`, `pyproject.toml`, `LEDGER.md`. Nothing deleted (the visitors
moved; the pybind11 module's behaviour is unchanged, §4).

## 2. C functions

**198 public `dpdf_*` functions** (197 + `dpdf_document_info_structure_tree`), equal to `bindings.rs`'s 198
`pub fn dpdf_*`, plus **1 private** (`dpdf_private_page_render_export`): the library exports **199** `dpdf_*`
symbols (`nm -gU`; `check_exports` passes, the private name is inside the `dpdf_*` export list).

### 2.1 `dpdf_document_info_structure_tree` (L159)

`dpdf_status dpdf_document_info_structure_tree(const dpdf_document_info_t*, bool* has_structure, dpdf_span_t* json)`;
C++ `std::optional<std::string> structure_tree()`, Python `structure_tree: str | None`, Rust
`structure_tree(&self) -> Option<String>`. Built in the existing `structure` section of `build_document_info` from
the same `pdflib::pdf_structure(qpdf, pages).get()` that already gave `marked`, dumped compact
(`dump(-1, ' ', false, replace)`, as `viewer_preferences`); `has_structure` false without a `/StructTreeRoot`
dictionary. A reader failure still fails the whole call (L97). Same accessor pattern as its siblings
(`optional_text`, nothing throws).

**JSON shape:** today's exact shape, the one pybind11 `get_structure()` returned: an object with `elements` (each
element: `id`, `order`, `type`, optional `namespace`, `element_id`, text entries, `page_no` (1-based), `bbox`,
`attributes`, `ref`, `kids`, depth first), `marked`, `role_map` and, with `/Namespaces`, `namespaces` and
`role_map_ns`; keys sorted (nlohmann's default object). `docinfo.pdf`: 136 bytes,
`{"elements":[{"id":"18 0","kids":[{"kind":"mcid","mcid":0,"page_no":1}],"order":0,"page_no":1,"type":"/P"}],"marked":true,"role_map":{}}`.

**F1 (L91):** `marked` still comes from the structure reader, so each `document_info` call builds the whole tree, but
that is now the cost of a field `DocumentInfo` carries, not waste: F1 is closed by L159, nothing to optimise.
Measured once (466 corpus files, one thread, the machine under load from a parallel build): total 1.96 s → 2.11 s,
worst file `PDF32000_2008.pdf` 1.15 s → 1.22 s (the added cost is the dump); its tree is 17.1 MB of JSON text held
by each snapshot of that file.

### 2.2 `dpdf_private_page_render_export` (L158)

```c
DPDF_API dpdf_status dpdf_private_page_render_export(const dpdf_page_t* page, dpdf_span_t* instructions,
                                                     dpdf_span_t* bitmaps, const dpdf_span_t** buffers,
                                                     int64_t* buffer_count, dpdf_error_t** err);
```

Contract: `instructions` is the legacy `export_render_instructions_json` as compact JSON text; `bitmaps` the legacy
`export_bitmap_artifacts` as a JSON array whose rows hold `"raw_data": null` and `"encoded_data": null` at the
legacy key positions; row i's bytes are `buffers[2 i]` (decoded samples) and `buffers[2 i + 1]` (PNG/JPEG/raw
encoding), so `buffer_count` is twice the rows. Built on the first call under a `once_flag` (as `dpdf_page_text`),
owned by the page, valid while the page is retained (it outlives the run, parser and source).
`MISSING_CONTENT` for a page without `renderable`; `INVALID_ARGUMENT` for NULL; text that is not UTF-8 makes the
dump throw, which `guarded` reports as `INTERNAL` (the legacy export raised too; none on the corpus). Key order is
the visitors' (`nlohmann::ordered_json`).

Python: `_native._page_render_export(page) -> tuple[str, str, list[bytes]]` (GIL released while it builds). The
harness's `render_export()` turns it into the legacy shapes (`json.loads`, then the bytes into the null
placeholders); 5b.3 moves that three-line helper into `tests/rendering_regression.py`. **No C++ SDK or Rust wrapper**:
none is required (the only consumers are the tree's Python tests and `scripts/inspect_rendering.py`).

**One implementation:** the two visitors moved, line for line, from pybind11 dicts to `nlohmann::ordered_json` in
`src/parse/page_items/render_instructions_export.h` (`export_render_instructions`, `export_bitmap_artifacts`). The
pybind11 module uses it since `78f0841`: it converts the JSON to the same Python objects (`pyjson::from_json`, now a
template over `nlohmann::basic_json`) and puts the bytes where the rows hold null. The switch came after the proof
run (§3) on purpose: proving the shared code against itself would prove nothing, so run 1 compared it with the old
visitors, and run 2 shows the switch changed nothing.

## 3. The corpus proof (L139)

`tests/test_regression_native_export_equality.py`, opt-in:

```sh
DOCLING_PDF_TEST_NATIVE_EXPORT_EQUALITY=1 DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources \
  /usr/bin/time -l .venv/bin/python -m pytest -s -q -p no:cacheprovider tests/test_regression_native_export_equality.py
```

Run in the background, one document at a time, waited on by PID. "Byte-equal": both sides go through one serialiser
(`json.dumps`: floats round-trip, `1`/`1.0`/`true` differ, NaN is not `null`, key order kept) and the texts must be
equal; every bitmap's raw and encoded bytes must be equal; page sets and failed pages must agree. Nothing normalised
or tolerated. Render route: legacy `DoclingThreadedPdfParser` with the render regression's decode config
(`do_sanitization`, `keep_glyphs`) and scale 2, over `REGRESSION_PAGE_SELECTION`; native a renderable `keep_glyphs`
request with an eager render at scale 2 (which sets the same image decode resolution as the renderer engine).
Structure: every corpus file, `document_info().structure_tree` against `_parser.get_structure()` (raw JSON).

| Run | Family | Compared | Bytes | Differences |
|---|---|---:|---:|---:|
| 1: against the old pybind11 visitors (`aa47fdb` + harness); **249 s, 2.08 GB peak resident** | structure tree | 69 documents (397 without a tree on both sides; 466 total) | 36,399,039 | **0** |
| | render instructions | 1021 pages | 1,959,079,373 | **0** |
| | bitmap metadata | 1021 pages | 9,699,106 | **0** |
| | bitmap raw bytes | 21,105 bitmaps | 2,043,841,205 | **0** |
| | bitmap encoded bytes | 21,105 bitmaps | 879,185,435 | **0** |
| 2: render part only, against the switched module (`78f0841`); 271 s, 2.14 GB peak | the four render families | as above | as above | **0** |

1021 pages = the render reference count. No page failed on either side; no document failed to load.

## 4. Error containment and MSVC

Both new `extern "C"` functions follow the existing pattern exactly: `dpdf_document_info_structure_tree` is the
no-throw `optional_text` accessor of its siblings; `dpdf_private_page_render_export` returns `guarded(err, [&] {...})`
like every throwing entry, with all throwing code (including the `call_once` body) inside the lambda, and the try/catch
in `guarded`, a C++ helper outside the `extern "C"` blocks (the 4f W1 fix). No new helper sits inside an
`extern "C"` block. **Nothing changed is MSVC-specific** (no `/EHsc`-sensitive construct, no platform code);
not verified on MSVC.

## 5. Tests and checks

| Check | Result |
|---|---|
| bindgen 0.66.1 in `ubuntu:noble` (`bindgen.sh` unchanged) | `b36fd8a`'s header regenerates the committed `bindings.rs` byte for byte (`cmp`); the new header adds exactly `dpdf_document_info_structure_tree` (+7 lines); 198 `pub fn` = 198 `DPDF_API`. Container `--rm`, scratch removed |
| C `c_consumer` (build-py) | **1021 rows, 0 failures** (1019 + 2 new rows) and the private-entry check; that check caught a wrong expected size (bite, reverted) |
| C++ `sdk_conformance` | **1021 rows + closed, 0 failures** |
| Python `tests/test_unit_native_conformance.py` | **1043 passed** (1041 + 2) |
| Rust `cargo test --locked`, 1.100.1 | **27 passed**; `conformance_rows` 1021 rows, 0 failures, 5 inputs Rust's types refuse; `fmt --check`, `clippy --all-targets -D warnings` clean |
| Rust `cargo test --locked`, 1.75.0 | **27 passed** |
| Rust again against the native build's library (`DOCLING_PDF_LIB_DIR=/tmp/step5b1/build`), 1.100.1 and 1.75.0 | **27 passed** each |
| stub `nanobind.stubgen` | adds only `DocumentInfo.structure_tree`; `_page_render_export` is left out (stubgen skips underscore names) |
| ctest `build-py` | **22/22** |
| ctest `build` (native) | **14/14** |
| export-reading tests on the switched module (`test_unit_builtin_encoding`, `_runlength_images`, `_image_decode`, `_font_fallback`, `_vertical_writing`, `_type3_fonts`, `test_regression_embedded_fonts`) | **114 passed, 1 skipped** |
| corpus harness | §3 |
| ASan/UBSan | §5.1: clean |
| `uv run --no-sync pre-commit run --all-files` | all passed |

Rust and the C/C++ runners ran against `build-py`'s `libdocling_pdf` (the same sources as the native build).

### 5.1 Final native ctest and sanitizers

- Native build (`/tmp/step5b1/build`, no Python, threaded tests): ctest **14/14**; the library exports 199 `dpdf_*`.
- ASan/UBSan, once, by the 4f.3 route still working, adapted to this build (`/tmp/step5b1/san/build.sh`: the
  library as one instrumented translation unit plus the C and C++ runners; `-fsanitize=address,undefined
  -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g -O1`; `ASAN_OPTIONS=detect_container_overflow=0:halt_on_error=1`,
  `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; bundled static libraries not instrumented; `write_path` left
  out, it is not 5b.1's): `c_consumer` **1021 rows, 0 failures**, including the new `structure_tree` rows and the
  private-entry check (which reads the export after the run, parser, source and other pages are released);
  `sdk_conformance` **1021 rows + closed, 0 failures**. **No use of freed memory, no undefined behaviour reported.**
  The Python binding of the private entry ran only in the corpus harness (not instrumented).

## 6. Host decisions

- **H1 — the private-entry pattern** (no pattern existed): a `dpdf_private_` prefix (inside the `dpdf_*` export
  list and `check_exports`, so no export-map change) declared in `src/capi/docling_pdf_private.h`, a header that is
  not installed, not in the spec, not read by bindgen (so Rust and the drift check are unaffected), included by
  relative path from `native.cpp` and `c_consumer.c`. The review may override.
- **H2 — one entry for both exports**, built together and cached on the page, rather than a selector argument or
  two entries: every caller (the render regression) wants both; the cost for a unit test is one small page.
- **H3 — the bytes as spans with null placeholders** in the JSON: the JSON stays the legacy shape apart from the
  placeholders, and Python fills them in place so the key order is the legacy one.
- **H4 — the JSON rows check the structure tree by byte count and first 48 bytes** (the `xmp_text` row format; the C
  runner's token is 128 bytes): the whole text is checked by the corpus proof, and printed in the TSV comment.
- **H5 — two corpus runs**: run 1 against the old visitors (the proof), run 2 after the pybind11 switch (the switch
  changes nothing); only the render part ran twice.
- **H6 — strict UTF-8 in the render export** (as the legacy export, which raised), replacement in the structure
  tree (as `viewer_preferences`, so `document_info` does not fail on such a file).

## 7. User decisions

None.

## 8. Findings (L42)

- Introduced: none found (one wrong `strip` marker while splitting the first two commits; caught before any commit).
- Pre-existing: none new. Noted: `/tmp/step5b1/build` and `build-py` both install their dependencies into the
  in-tree `externals/` (`EXTERNALS_PREFIX_PATH`), so two builds must not configure at once; I stopped the first
  parallel attempt and built them one after the other.
- Upstream: none.

## 9. In-tree binaries

The tree's gitignored `docling_pdf/_native*.so`, `pdf_parsers*.so` and `libdocling_pdf.dylib` were from 4 December
(pre-5b.1). They were saved to `/tmp/step5b1/orig-modules/`, replaced by `build-py`'s copies for the runs above, and
**restored afterwards**, as 4f.7 did: `build-py`'s library finds its resources only through `DOCLING_PDF_RESOURCES`
(its built-in path is the build directory), so leaving it would break runs without the variable. 5b.2 onward needs
binaries built from `78f0841` or later (the old ones lack `structure_tree` and `_page_render_export`): rebuild them in
place (the normal local build), or copy `build-py`'s and set `DOCLING_PDF_RESOURCES`.

## 10. What 5b.2 onwards needs

- 5b.3: move `render_export()` from the harness into `tests/rendering_regression.py`
  (`page_bitmap_artifacts`, `normalized_render_instructions`, `write_renderer_groundtruth`), with the request the
  harness uses (renderable, `keep_glyphs`, eager scale 2), and port `scripts/inspect_rendering.py` (L163) and the
  unit tests that read the exports. The harness shows that route is byte-equal.
- 5b.4: the structure-tree tests port to `json.loads(info.structure_tree)` (L165).
- 5b.6: delete `tests/test_regression_native_export_equality.py` with the module; `pybind11_json.h` goes with
  `src/pybind/`; `render_instructions_export.h` stays (the private entry uses it).
