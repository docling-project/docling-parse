# Audit 3 — legacy removal, one way of doing things, code delta, over-engineering

> **Note (2026-12-08, L185).** Later reports corrected or overruled parts of this report. The evidence below is
> unchanged; the current status and the open decisions are in the [master report](audit-0-master-report.md).
> - D1 (two Python editors): settled, one editor (L184 (2)).
> - §3.4 rank 2: `run_scaling` is ported onto the SDK, not deleted (the owner's L10 Q8; [6a §3.3](audit-6a-render-geometry-options.md#33-run_scaling-and-cxxopts)).
> - §4 "Knobs with no effect": `release_native_memory_every_n_pages` becomes a public option (L184 (3)).

Scope: HEAD `80969cf` against the fork point `2c1d106` (docling-parse v7.28.0). Read-only; no build, no
test run. Engine dead code (`src/parse`, `src/render`, `src/edit`, `src/engine`) is in
`audit-2-core-and-test-integrity.md` §2 and is only referenced here. Origin tags: **port** (introduced by
steps 1a–5b), **upstream** (already at `2c1d106`), **decision** (a recorded user decision; ledger id given).

## 0. Verdict in brief

- **Legacy removal is clean in the product.** No pybind11, pydantic, docling-core, `SegmentedPdfPage`,
  `DoclingThreadedPdfParser`, `ContentConfig`, `has_tasks`/`get_task`, `do_thread_safe` or
  `enforce_same_font` is left in code, build, packaging or CI. No `docling_parse` alias, no env var or flag
  switches to old behaviour, no test installs or imports old docling-parse. What remains is names in
  docs/comments and **one test backdoor in the shipped binary**: `dpdf_private_page_render_export` /
  `_native._page_render_export`, which produces the old render-instruction JSON so the old render references
  can still be compared (L158, user-approved).
- **One way of doing things: not met in Python.** The Python package has **two editor APIs**
  (`docling_pdf.PdfEditor`, a 2,900-line Python wrapper keeping the docling-parse v7 shapes, over
  `docling_pdf._native.PdfEditor`, the spec'd one) and **two exception hierarchies** (`docling_pdf.Error`
  family vs `docling_pdf.pdf_errors`). Plan §7.1 says "There is no second editor API"; plan §3 rule 3 says
  "one exception type per category". The wrapper converts page numbers 1→0→1 internally. Across C, C++ and
  Rust the API is mostly single-path; the remaining pairs are small and listed in §2.
- **Code delta:** of +47,671, about **19.6k are tests and fixtures (41%)**, **19.7k hand-written product
  code**, **4.4k committed generated code**, **2.0k docs**, the rest scripts/build. The C ABI + SDK +
  nanobind layering costs ~9.8k lines where the pybind11 module was 3.8k, for three languages instead of one.
- **Concrete deletion/simplification candidates: ≈5.8k lines** (§3.4), most of it behind user decisions
  (Python editor shape, write-path ACL handling, XMP text, `run_scaling`). A further ~5k is possible only by
  changing the "same fixtures in four languages" test design.

## 1. Legacy removal

### 1.1 Leftover grep (tracked files except `docs/plans`, `pdf_resources`)

Command: `git ls-files | grep -v '^docs/plans' | xargs grep -n <name>`.

| Name | Hits outside history/docs | Where / verdict |
|---|---|---|
| `pybind` | 0 in code/build/CI | `README.md:126` (migration note), `docs/performance_benchmarks/python-binding-gate.md:8,20` (marked historical), comments `src/parse/page_items/render_instructions_export.h:9`, `tests/test_unit_acroform_widgets.py:185`, `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py:1284` (stale comment: "pybind configuration objects"), `docs/api/spec.md:1160`. **Clean.** |
| `pydantic` | 1 import | `tests/groundtruth_page.py:43` (`AnyUrl`), dev dep `pyproject.toml:72-73`. See §1.4. |
| `docling_core` / `docling-core` | 0 imports | `tests/test_unit_pdf_editor.py:2621` (asserts it is *not* imported), docstrings. **Clean.** |
| `SegmentedPdfPage`, `PageParseResult` | 0 code | comparator docstrings `tests/groundtruth_page.py:4,232,346`; comments `src/parse/pdf_states/bitmap.h:638`, `tests/cpp/test_page_finalization.cpp:104`. **Clean.** |
| `ContentConfig`, `ContentLevel`, `DoclingThreadedPdfParser`, `has_tasks`, `get_task`, `do_thread_safe`, `enforce_same_font` | 0 code | README migration text, `docs/api/spec.md:560`, benchmark script comments. **Clean.** |
| `pdf_parser` | 0 (all `dpdf_parser`) | stale docstring `docling_pdf/_pdf_document.py:13-14` ("nothing imports `docling_pdf.pdf_parser`"). |
| `decode_config` | engine type, not the deprecated Python fields | `src/parse/config.h`; audit-2 §2.1 lists its dead fields (`do_sanitization`, `populate_json_objects`, `release_native_memory_every_n_pages`). |
| `docling_parse` | 0 imports | README migration, issue references `docling-parse#NNN`, HF dataset id `tests/constants.py:3`. **Clean.** |
| `legacy_` (L180) | 0 | `legacy_parse_results` removed in Part A (L180). |
| `PdfPageDecoder`, `ContentLevel` in code | 0 | — |

Build/CI/packaging: `CMakeLists.txt`, `cmake/`, `pyproject.toml`, `setup.py`, `MANIFEST.in`,
`local_build.py`, `.github/workflows/*`, `.pre-commit-config.yaml`: no pybind11, pydantic (runtime),
docling-core or legacy module (grep above, empty). `cmake/extlib_pybind11.cmake` and the qpdf 10/11
extlibs are gone.

**Upstream history docs with dead links:** `.plans/completed/*.md` (16 files, 9,929 lines, upstream)
link `src/pybind/*.h` and `app/pybind_parse.cpp`, which no longer exist. Not maintained code; keep or
move to an archive, but they are what a newcomer finds under `.plans/`.

### 1.2 Backdoors and private paths

| Item | Who uses it | Verdict |
|---|---|---|
| **`dpdf_private_page_render_export`** (`src/capi/docling_pdf_private.h:23`, impl `src/capi/docling_pdf.cpp:2010-2041`, page state `:259-264`) and `_native._page_render_export` (`src/python/native.cpp:1072-1096`); built on `src/parse/page_items/render_instructions_export.h` (343 lines, moved from the pybind11 visitors in `aa47fdb`) | `tests/rendering_regression.py:75-81` → 9 test files (embedded fonts, builtin encoding, font fallback, image decode, run-length images, type3 …); `scripts/inspect_rendering.py:95`; `tests/c/c_consumer.c:3137-3190` | **Port, decision L158** (user accepted "a bend of L7 by one private entry"). It is the one remaining path that emits a *legacy* shape: "`instructions` is the legacy export_render_instructions_json" (`docling_pdf_private.h:17`). It ships in every wheel's `libdocling_pdf` (exported as `dpdf_*`) and in `_native`. **Recommendation: move**, not delete: compile the export and the binding only in a test build (as `DPDF_WRITE_PATH_FAULTS` already does for `write_path.h:53`), or ask whether the render references can be re-baselined on what the public API gives (rendered pixels + `encoded_images()`). Cost in the shipped product: ~450 lines and a per-page `once_flag` + 5 members in every `dpdf_page_t` (`docling_pdf.cpp:259-264`). |
| `DPDF_WRITE_PATH_FAULTS` (`src/capi/write_path.h:53-60`) | `tests/cpp/test_write_path.cpp` only | Test-only, compiled out of the library. **Keep** (good pattern). |
| `DOCLING_PDF_STATE_LIFETIME_TESTING` (`src/parse/pdf_decoders/stream.h:95,517`, `page_pattern.h:88,97,219`) | `tests/cpp/test_stream_state_lifetimes.cpp` | Upstream; compiled out. Keep. |
| Env vars read by the library: `DOCLING_PDF_FALLBACK_FONT`, `_ARABIC_`, `_CJK_` (`src/render/blend2d_font_resolver.h:671,787,1150`), `DOCLING_PDF_RESOURCES` (`src/resources.h:100`) | users | Fonts: upstream, renamed. `DOCLING_PDF_RESOURCES`: **port** (2b.2, `0c6d11c`), a second way to do what `dpdf_set_resources_dir` does (`include/docling_pdf.h:211`). Small; ask whether both are needed. None switches to legacy behaviour. |
| Test env vars: `DOCLING_PDF_TEST_NATIVE_PARITY` (`tests/test_regression_editor_parity.py:30`), `DOCLING_PDF_GT_FORMAT`, `DOCLING_PDF_TEST_SYSTEM_QPDF`, `DOCLING_PDF_TEST_DATA_FORCE_DOWNLOAD` | tests | None compares with old docling-parse. The parity test compares the two *new* page paths (§2). Keep while both paths exist. |
| `app/run_scaling.cpp` (1,227 lines) | benchmarks (`scripts/benchmarking/README.md:103,381-387`) | **A private path to the core**: includes `engine/docling_threaded_parser.h` and `docling_threaded_renderer.h` (`app/run_scaling.cpp:7-8,1156`), bypassing the C ABI that plan §3 calls "the single stable boundary … No binding has a private path to the core (R5)". It is why audit-2 §2.1 found the renderer engine, load-time page selection and the memory-release knob still alive. It also keeps the **cxxopts** dependency (`CMakeLists.txt:124,141,155`, `cmake/extlib_cxxopts.cmake`, RHEL CI `checks.yml:126`) — its only user. And it benchmarks a setting the product cannot use ("`run_scaling` still releases every 128 pages", README:386). Upstream file, kept by 5b scoping. **Move** onto the C++ SDK (then the engine leftovers and cxxopts can go) or delete; needs a user decision (audit-2 §2.3 asks the same). |
| `DOCLING_PDF_NANOBIND_SPLIT` (`CMakeLists.txt:425-435`) | nobody ("Probe only … not shipped") | **Port.** A build mode kept from a probe (L56 A2). **Delete** (~15 lines). |
| Legacy groundtruth converter: `convert_page` + helpers (`tests/groundtruth_page.py:204-345`), its tests (`tests/test_unit_groundtruth_page.py:79-180`), `scripts/tools/build_docling_pdf_dataset.py` (207) | builds the new reference set from the old `SegmentedPdfPage` JSON | **Port.** A one-way migration tool. Needed until the dataset is published (L175: release prep). **Delete after publication** (~450 lines). |
| Python `PdfEditor(loglevel=...)` "accepted and ignored" (`docling_pdf/pdf_editor.py:131,139`) | old call sites | **Port** (kept for v7 callers). A knob that does nothing; delete or warn. |
| Other compat shims besides `compat.pypdf` | — | The whole Python `docling_pdf.PdfEditor` is in effect a **docling-parse v7 compat facade** that is not named as one (§2.1). `PdfImage` keeps v7's labels, including "CCITT → `raw`" and "other colour space → `RGB`" (`_pdf_document.py:339-352`, "as the editor always said (L82 D5)"); `PdfImage.to_pil()` then treats CCITT codec bytes as raw pixels (`:330-331`). |

### 1.3 The public C header still speaks of "legacy"

`include/docling_pdf.h:507` ("the legacy editor's bounded view"), `:510` ("in the legacy get_structure
shape"), `include/docling_pdf.hpp:1158`, `rust/docling-pdf/src/info.rs:231`, `_native.pyi:1588`. Several
reads return JSON text in "today's shape", i.e. the v7 Python dict shape, now frozen into the C ABI:
`dpdf_editor_get_fields` (`docling_pdf.h:854`), `dpdf_page_view_annotations` (`:885`),
`dpdf_document_info_structure_tree` (`:510`, L159), `dpdf_document_info_viewer_preferences`. A C or Rust
user gets a Python-era JSON shape with no schema (only the *input* dictionaries have
`docs/api/schemas/pdf-dictionary.v1.schema.json`). **Port**, by decision (L159, L99).

### 1.4 Why pydantic is still a test dependency

`tests/groundtruth_page.py:102-112` `normalize_uri`: the stored reference URIs were normalised by
docling-core's `AnyUrl` validator, so the comparator runs the raw URI of the page under test through
`pydantic.AnyUrl` too (`:193, :548, :574`). User decision **L141** (and L166 H1). Justified as a
*byte-exact* port of the old comparison. Cheaper alternative: write the references once with the raw URI
(the converter already rewrites every reference file, §1.2) and compare raw; then pydantic and 15 lines go.
Ask once more only if the dataset is regenerated anyway at release prep.

## 2. One way of doing things

### 2.1 Real duplications

| # | Two (or more) ways | Evidence | Class | Origin | Recommendation |
|---|---|---|---|---|---|
| D1 | **Two Python editors**: `docling_pdf.PdfEditor` (`pdf_editor.py` 1,135 + `_pdf_document.py` 1,657) and `docling_pdf._native.PdfEditor` (spec §11, `_native.pyi:1815`), same method names | `_native.PdfEditor` has 71 methods (`_native.pyi:1815ff`); the Python class forwards to them with v7 return types: dicts instead of JSON text, `PdfBox` instead of `Rect`, `PdfImage` instead of `EncodedImage`, `PdfExtractionMode.PLAIN` instead of `TextMode.plain` (`pdf_editor.py:61-65` vs `_native.pyi:64-67`) | duplication (or an unnamed compat facade) | port, decision L126/L127 ("today's names, parameters, return types and `pdf_errors`") | Pick one. Either `docling_pdf.PdfEditor = _native.PdfEditor` plus the allowed idioms (stream/bytes input, Pillow import, `to_pil`, write to a stream), or keep the v7 shapes but **name it a compat facade** (`docling_pdf.compat.docling_parse`) so the main package has one editor. |
| D2 | **Two exception hierarchies** in one package: `docling_pdf.PasswordError` etc. (`_native.pyi:139-190`, 15 classes) and `docling_pdf.pdf_errors.PdfLoadError/PdfPasswordError/PdfEditError/…` (`pdf_errors.py`, 116 lines, 2 more category enums) | `Parser` raises the first, `PdfEditor` the second; spec admits it: "They are not subclasses of `pdf_errors.PdfLoadError`…; `PdfEditor` raises those" (`docs/api/spec.md:109-111`). Translation layer `_pdf_document.py:104-167`. | duplication; contradicts plan §3 rule 3 | port (kept for v7 callers) | Goes with D1. |
| D3 | **Page numbers converted three times in Python**: native 1-based → `_PdfDocument` 0-based → `PdfEditor` 1-based (→ compat 0-based) | `_outline_tree` does `item.page - 1` (`_pdf_document.py:221`); `PdfEditor.outline` adds 1 back (`pdf_editor.py:81-85,306-308`); compat subtracts again (`compat/pypdf/_compat.py:142`). Edits: `add_text_field` → `_page_no_index` (−1, `pdf_editor.py:270-277`) → `_add_text_field` → `_add_field` → `_page_index(...) + 1` (`_pdf_document.py:1247-1250`). | over-layering | port: the 0-based middle layer existed for the old shared reader/writer base; since `e85d52b` (4f.7) compat uses the public `PdfEditor`, so the layer has no client | Merge `_PdfDocument`/`_PdfEditing` into `PdfEditor` (one subclass each). Plan rule 1: "converted **once**, at the C ABI". |
| D4 | **Document info read two ways on the editor**: `editor.metadata`, `.outline`, `.named_destinations`, `.open_destination`, `.attachment_info`, `.javascript`, `.encryption`, `.page_labels`, `.page_layout`, … (dicts) and `editor.info()` (tables) | `_pdf_document.py:606-756` builds each dict from `info()`; both documented in `docs/editing.md:59-104` | duplication | port (v7 shapes) | Goes with D1. |
| D5 | **Page content two ways on the editor**: `extract_text(page_no, extraction_mode)` / `render_page(page_no, scale)` → PIL / `get_page(n).images` → `PdfImage` and `editor.page(n, …).text()/render()/encoded_images()` | `pdf_editor.py:155-240`, `_pdf_document.py:433-470` | duplication (render_page→PIL alone would be an allowed idiom) | port | Keep `page(n)`; keep `to_pil()` as an idiom on `Image`/`EncodedImage`. |
| D6 | **Decoding a page: `Parser` run vs `PdfEditor.page(n)`** (and `Parser.load(editor.source())`) | README:129-130 tells v7 users to "inspect single pages with `PdfEditor`"; an opt-in corpus test exists only to keep the two equal and records two known differences: "a link's reversed /Rect, which the parser's one-page copy normalizes, and the AcroForm /DR font timing keys" (`tests/test_regression_editor_parity.py:8-11`) | plan-sanctioned (plan §7.1 example `ed.page(1, …)`); the parser has no random access by design | port | Keep, but fix or document the /Rect difference; the 260-line parity test is the cost of two doors. |
| D7 | **Password handling differs by entry point**: the parser and `dpdf_page_count` "pass the password to the PDF reader unchanged"; the editor SASLprep-prepares a text password and tries Latin-1 and raw UTF-8 | `docs/api/spec.md:462-468`; `src/capi/pdf_password.h` | inconsistency (same `Source`, same text password, opens in one, may fail in the other) | port | Apply the same preparation in `dpdf_parser_load`/`dpdf_page_count`, or not at all. |
| D8 | XMP as bytes and as text: `dpdf_document_info_xmp` + `dpdf_document_info_xmp_text`; `dpdf_editor_set_xmp_metadata` + `_set_xmp_metadata_text` | `include/docling_pdf.h` (list in §3.1); `src/capi/xmp_text.h` (316 lines replicating Python codec names and `errors="replace"`) | duplication | port, plan §7.2 row "XMP encoding detection → Native" | Bytes only; callers decode (Python `bytes.decode`, Rust `String::from_utf8_lossy`). §4. |
| D9 | Source constructors: `dpdf_source_from_file(path, password_or_null)` + `dpdf_source_from_file_with_password(path, kind, bytes, size)`, same for bytes | `include/docling_pdf.h:226-237` | duplication (4 functions for 2) | port (4f.1 added the typed pair rather than changing the unfrozen pair) | Keep only the typed pair (ABI is unfrozen). |
| D10 | Links: `add_link` (typed), `add_annotation({"/Subtype": "/Link", …})` (JSON), Python-only `add_uri` and `remove_links` | `_pdf_document.py:1454-1503` builds `add_uri` from the JSON path; no C/C++/Rust `add_uri` | Python adds a capability (plan §3: "A language may not add a capability") | upstream API, kept | Minor; either add `add_uri` natively or drop it. |
| D11 | Resources folder: `dpdf_set_resources_dir` and env `DOCLING_PDF_RESOURCES` | `include/docling_pdf.h:211`, `src/resources.h:100` | duplication | port (2b.2) | Minor; keep one. |
| D12 | Package exports listed twice | `docling_pdf/__init__.py`: 70 native names in the `TYPE_CHECKING` import (`:5-82`) and again in `_NATIVE_EXPORTS` (`:84-155`), plus a lazy `__getattr__` that saves nothing because `PdfEditor` imports `_native` anyway | duplication / over-engineering | port | `from docling_pdf._native import *` (with `__all__` set in the binding) + `from docling_pdf.pdf_editor import PdfEditor`: ~15 lines. |
| D13 | Three thread-scaling benchmarks: `app/run_scaling.cpp` (engine, bypasses the ABI), `scripts/benchmarking/run_performance_benchmarking.py` (native `Parser`), `run_performance_benchmarking_with_docling_settings.py` (Docling replay on `Parser`); two per-page-CSV analysers (`run_performance_eval.py`, `run_performance_analysis.py`) | headers of each script | duplication | **upstream** (13.8k lines of scripts at HEAD; the port changed +1,224/−1,160); L163: "ported, none deleted" | Out of scope per L60 unless the user asks; `run_scaling` is the one that matters (§1.2). |

### 2.2 Checked and fine (one way, or an allowed idiom)

- `images()`/IMAGES table vs `encoded_images()`: different data (placement vs bytes), not a duplicate.
- Eager render vs `page.render`: one read path (`render(config)` returns the eager image when the config
  matches, `docs/api/spec.md:166,952`); eager is a scheduling hint.
- `render(scale)` vs `render(config)` (`dpdf_page_render` / `_with_config`): a convenience overload; in C it
  costs one extra exported function. Acceptable.
- Write to buffer / path / stream: C has `to_bytes` and `write_to_path` only (no sink was built); Python adds
  stream output via `write_all` (`docling_pdf/_pdf_output.py`, 19 lines). Native `write_path.h` is the only
  safe-replace implementation; the 274-line Python one was deleted. **One way.**
- Password, XMP, PDF-syntax, TOC layout: the Python versions (`_pdf_password.py`, `_decode_xmp`,
  `_pdf_syntax`, `_add_table_of_contents` layout) were deleted (Q32–Q35, commits `9971c82`, `00c7fb7`,
  `a4f2321`); grep of `docling_pdf/` for `saslprep|nfkc|unicodedata|latin` is empty. **One way.**
- JSON specs vs typed calls: JSON only for the two open dictionaries (`add_annotation`,
  `set_viewer_preferences`), typed elsewhere. One way per operation, except D10.
- Outline: one native reader (L94/4d); the duplication left is the Python dict view (D4).
- Validation: the C ABI validates once (`docling_pdf.cpp:404,1543,1592,1615,1664,1985,3880,…`); the SDK and
  Rust do not repeat it (Rust only refuses NUL in strings, `rust/docling-pdf/src/lib.rs:123`, which C cannot
  see). The Python editor wrapper repeats page-number and scale checks (`pdf_editor.py:226-233,270-290`) and
  calls `page_count()` twice per edit (`_page_no_index` and `_page_index`).
- `compat.pypdf`: allowed facade; grep confirms it imports only the public `PdfEditor` (L130).

## 3. Code delta accounting

Method: `git diff --numstat 2c1d106 HEAD -- . ':!docs/plans'` (rename-aware, the headline +47,671 /
−22,615), bucketed by path (script in the session scratchpad). Sums match the headline exactly.

### 3.1 Buckets

| Bucket | + | − | Hand-written / generated | Notes |
|---|---:|---:|---|---|
| C ABI impl `src/capi/` | 5,548 | 0 | hand (227 of it generated: `stringprep_tables.h`) | `docling_pdf.cpp` 4,102 (~21 lines per public function), `write_path.h` 503, `xmp_text.h` 316, `pdf_syntax.h` 210, `pdf_password.h` 154, private header 31 |
| C header `include/docling_pdf.h` | 898 | 0 | hand | 198 functions |
| C++ SDK `include/docling_pdf.hpp` | 2,396 | 0 | hand | thin; no repeated validation |
| nanobind binding `src/python/native.cpp` | 1,848 | 0 | hand | incl. the private render export binding |
| `_native.pyi` | 2,055 | 0 | **generated** (`nanobind.stubgen`, drift-checked in `checks.yml:76-80`) | committed |
| Python package (`docling_pdf/*.py`) | 2,041 | 4,896 | hand | `_pdf_document.py` 1,657 (replaces 1,905), `__init__.py` 174; deleted `pdf_parser.py` 2,085, `visualize.py` 292, `_pdf_output.py` 274 → 19, `_pdf_password.py` 77 |
| pypdf compat | 722 | 168 | hand | allowed facade |
| Rust safe crate + sys glue | 3,941 | 0 | hand | `editor.rs` 1,496, `page.rs` 1,003, `run.rs` 595 |
| Rust `bindings.rs` | 2,146 | 0 | **generated** (bindgen 0.66.1, `bindgen.sh`) | committed by design (scoping §4.2) |
| Rust tests | 2,747 | 0 | hand | `conformance.rs` 2,404 |
| C tests `tests/c/` | 3,323 | 0 | hand | `c_consumer.c` (TSV runner + hand cases) |
| C++ tests `tests/cpp/` | 4,414 | 42 | hand | `test_sdk_conformance.cpp` 2,003, `test_write_path.cpp` 445, `test_run_lifecycle.cpp` 440, `test_page_finalization.cpp` 432, `test_locale.cpp` 339 |
| Conformance fixtures `tests/conformance/` | 2,209 | 0 | TSVs hand (1,230 rows), PDFs generated by `make_fixtures.py` (389) | |
| Python conformance runner | 2,579 | 0 | hand | |
| Python tests + helpers | 4,293 | 5,306 | hand | new: `groundtruth_page.py` 609, `test_unit_native_editor.py` 505, `test_unit_groundtruth_page.py` 342, `test_regression_editor_parity.py` 260; big deletions: `test_regression_parse.py` −1,387, `test_regression_threaded_parse.py` −623, `test_regression_threaded_render.py` −534 |
| `docs/api` | 1,338 | 0 | hand | `spec.md` 1,303 + one schema |
| Other docs | 701 | 361 | hand | README, `docs/editing*`, `docs/performance_benchmarks` +417 |
| Scripts | 1,224 | 1,160 | hand | `build_docling_pdf_dataset.py` +207 (one-off), `generate_stringprep_tables.py` +145, `export_dclx.py` −297 |
| Engine moved from `src/pybind` to `src/engine` | 593 | 206 | hand | audit-2 |
| Engine `src/parse|render|edit`, `src/*.h` | 1,755 | 2,048 | hand | audit-2 (incl. `render_instructions_export.h` +343) |
| pybind11 C++ deleted (`src/pybind/`) | 0 | 2,233 | | `edit_bindings.h` 1,034, `docling_parser.h` 635, … |
| `app/` | 233 | 3,839 | | `pybind_parse.cpp` −1,593, CLI apps −1,713, `run_scaling.cpp` +233/−533 |
| Build/CI/packaging | 611 | 695 | hand | |
| Lockfiles | 56 | 1,415 | generated | docling-core/pydantic tree gone from `uv.lock` |
| Upstream `.plans/` | 0 | 246 | | |
| **Total** | **47,671** | **22,615** | | |

Roll-up of the additions: **tests and fixtures 19,565 (41%)**; **hand-written product code ≈19,750**
(C ABI 5,321 + header 898 + SDK 2,396 + binding 1,848 + Python 2,763 + Rust 3,941 + engine 2,348 −
generated 227); **generated, committed 4,428** (`.pyi` 2,055, `bindings.rs` 2,146, stringprep 227);
**docs 2,039**; scripts/build/lock ≈1,900.

The layering itself: the old binding was pybind11 3,826 lines (`src/pybind` 2,233 + `pybind_parse.cpp`
1,593) for Python only. It is now C ABI 5,548 + SDK 2,396 + nanobind 1,848 + Rust 3,941 = 13.7k for three
languages plus C. Per language that is in line with the goal; what is avoidable is the extra Python layer
on top (D1–D4, ≈2.9k).

### 3.2 Duplication across language layers

- Validation: written once in C (§2.2). Good.
- Decode options are restated in every layer by design (13 C setters, SDK struct, binding factories, Rust),
  and **once more** in the Python wrapper: `PdfEditor.page()` re-lists all 14 keywords and
  `_DECODE_OPTIONS` (`pdf_editor.py:71-76,155-185`) on top of `_native.PdfEditor.page`.
- Error translation: C category → C++ exception → nanobind exception → `pdf_errors` exception
  (`_pdf_document.py:104-167`). The last hop exists only for D2.
- Legacy JSON shapes (§1.3) are produced in C and re-parsed into dicts in Python (`_json(...)` calls in
  `pdf_editor.py:249-260`).

### 3.3 Tests: self-validating or 4× without added coverage

- **Same TSV rows in four runners** (C 3,323 incl. hand cases, C++ 2,003, Python 2,579, Rust 2,404 ≈ 10.3k
  lines + 2.2k fixtures). Plan §3 requires it (T3), and each runner does test its own wrapper's mapping. But
  the engine claims in each row are checked four times; the extra three runners mainly re-check
  thin wrappers. Design question, not a bug (§5 Q4).
- **Two Python editor test suites for one native editor**: `tests/test_unit_native_editor.py` (505) says its
  tests "sit next to their legacy originals, which stay as they are until 4f moves the legacy class" (`:4-6`)
  — 4f is done, both now run the same native code through two wrappers (D1). Stale docstring too.
- **Write-path behaviour tested twice**: `tests/cpp/test_write_path.cpp` (permissions, links, hard links,
  folder, junction, failures, change, ACL; `:428-441`) and `tests/test_unit_pdf_output.py:49-123`
  (permissions, symlinks, hard links, macOS ACL, POSIX ACL) — the same native function.
- **Tests of test infrastructure**: `test_unit_groundtruth_page.py` (342; converter + comparator),
  `test_unit_missing_reference.py` (65). The converter half becomes dead after dataset publication.
- **Self-validating**: `test_pdf_syntax.cpp` (89) and `test_write_path.cpp` test code that is a "rule-for-rule
  port" whose oracle was the deleted Python; acceptable as unit tests, but they no longer compare against an
  independent implementation. The conformance TSVs are not self-validating: `editor4f.tsv` rows were pinned
  to the pybind11 editor before it went (`docs/api/spec.md:1160`).

### 3.4 Ranked deletion / simplification candidates

| Rank | Candidate | Lines | Needs |
|---|---|---:|---|
| 1 | One Python editor (D1–D5): `docling_pdf.PdfEditor` becomes `_native.PdfEditor` + ~300 lines of idioms; drop `pdf_errors.py`, the dict readers, the 0-based layer; merge `test_unit_native_editor.py` into `test_unit_pdf_editor.py`. Alternative if v7 shapes must stay: flatten `_PdfDocument`/`_PdfEditing` into `PdfEditor` (~800) and name it compat | ≈2,600 (+≈300 tests) or ≈800 | user (reverses L126/L127) |
| 2 | `app/run_scaling.cpp` onto the SDK or deleted; then cxxopts (`cmake/extlib_cxxopts.cmake` ~50, CMake/CI lines) and audit-2's engine leftovers (~650) go | ≈1,300 (+650 audit-2) | user (audit-2 §2.3) |
| 3 | `write_path.h` to temp file + fsync + rename (keep mode), drop ACL/owner/DACL copying, hard-link refusal, change detection; shrink its C++ test; drop the duplicate Python tests | ≈700 | user (upstream behaviour, plan §7.2 row) |
| 4 | Legacy groundtruth converter + `build_docling_pdf_dataset.py` after the dataset is published | ≈450 | release prep (L175) |
| 5 | XMP text pair (D8): `xmp_text.h` + 2 ABI functions + SDK/Rust/Python wrappers + rows | ≈400 | user (plan §7.2 row) |
| 6 | `__init__.py` double listing (D12) | ≈155 | none |
| 7 | Source `_with_password` pair folded into one pair (D9) | ≈100 | none (ABI unfrozen) |
| 8 | Duplicate Python write-path tests (if 3 is not done) | ≈75 | none |
| 9 | `DOCLING_PDF_NANOBIND_SPLIT` probe | ≈15 | none |
| — | Private render export out of the shipped library (move, not delete) | 0 (≈450 leave the product) | user (L158) |
| — | Conformance runners: full in C, a sample in C++/Python/Rust | up to ≈5,000 | user (plan T3) |

**Total of ranks 1–9: ≈5,800 lines** (≈12% of the additions), of which ≈350 need no decision (6, 7, 8, 9).

## 4. Over-engineering and over-protection

| Item | Protects against | Real user need? | Cost | Origin |
|---|---|---|---|---|
| `src/capi/write_path.h` (503) + `tests/cpp/test_write_path.cpp` (445) | losing the target's owner, mode, macOS extended ACL, Linux POSIX ACL, Windows DACL/owner; writing through a hard link; a target replaced between stat and rename; power loss (fsync file + dir) | Atomic replace and fsync: yes. ACL/owner copying on three OSes and hard-link refusal: rare for a PDF library (pypdf and pikepdf do neither) | ~950 lines, 3 OS branches, the only Windows-API code in the C ABI | upstream (`_pdf_output.py`, PR #467), ported by plan §7.2 |
| `src/capi/xmp_text.h` (316) | XMP packets in UTF-16/32 or declared ISO-8859-1, decoded exactly as Python's codecs with `errors="replace"` | Low: XMP is UTF-8 in practice; the bytes accessor already exists | 316 + 2 ABI functions + wrappers | port (plan §7.2) |
| SASLprep (`pdf_password.h` 154, `stringprep_tables.h` 227, `generate_stringprep_tables.py` 145, new vendored **utf8proc** `cmake/extlib_utf8proc.cmake` + system switch) and the Latin-1 / raw-UTF-8 retry candidates | non-ASCII passwords on AES-256 (R6 requires SASLprep) and old RC4 files | Real but niche; correct per ISO 32000-2. But applied only in the editor (D7), so the parser does not get it | ~530 lines + a dependency | upstream semantics (`_pdf_password.py`), port added utf8proc |
| Python `write_all` checks the stream's returned count type and range (`_pdf_output.py:10-19`) | a broken custom stream | No | 19 lines | upstream |
| Python wrapper re-validation: `bool` page numbers, negative indices in `_page_index`/`_position` that no public caller can pass (`_pdf_document.py:816-822,982-988`) | caller mistakes the C ABI already refuses | No | small; one extra locked `page_count()` per edit | port |
| Error categories nobody can act on | `CANCELLED` is "reserved … a cancelled run ends quietly with status OK" (`docs/api/spec.md:89`, table row 23) yet has a class in C++, Python, Rust; Rust `Closed` "never produced" (`:88`, row 22); three catch-alls `UNKNOWN`/`FATAL`/`INTERNAL`; Python editor folds `invalid_argument` into `invalid_edit` anyway (`_pdf_document.py:107-109`) | A user may write `except CancelledError` that never fires | small, but it is API surface in 4 languages | port |
| Knobs with no effect | `PdfEditor(loglevel=)` ignored; `release_native_memory_every_n_pages`, `do_sanitization` (audit-2) | No | small | port / upstream |
| Private render export per page state | five mutable members and a `once_flag` in every `dpdf_page_t` (`docling_pdf.cpp:259-264`) for a test hook | No (tests only) | memory per page, ~450 lines | port (L158) |
| `__init__.py` lazy loading | import cost of `_native` | No: `PdfEditor` imports `_native` itself | 160 lines | port |

## 5. User confusion

- **Two front doors in Python** (D1, D2): `dp.Parser` raises `dp.PasswordError`; `dp.PdfEditor` raises
  `docling_pdf.pdf_errors.PdfPasswordError`, which is *not* a `dp.Error`. Boxes are `Rect(x0,y0,x1,y1)` on
  one side and `PdfBox(left,bottom,right,top)` on the other; text modes are `TextMode.plain` and
  `PdfExtractionMode.PLAIN`.
- **Same password, different result** by entry point (D7).
- **Spec reads as a project log**: `docs/api/spec.md` has ~227 step ids (4c.1, 4f.4 …), 68 ledger ids and
  44 "legacy" mentions; §1.9 still says `docling_pdf` does "not yet" re-export `PdfEditor`, "whose names the
  legacy editor holds until 4f" (`:273-275`). The public headers carry ledger ids too (`docling_pdf.h` 8,
  `.hpp` 6); 57 source/test files hold 160 lines with ledger ids.
- **README:** "The native CLI option to preserve copies is `--do-remove-duplicate-cells=false`" (README:101-102)
  — the CLI apps were deleted in 1a; only the `run_scaling` benchmark has that flag. The v7→v8 notes name
  `docling_pdf.pdf_parser`, a module no released version had (v7 users know `docling_parse.pdf_parser`).
- `pdf_header` returns `"%PDF-" + version`, not the file's header line (`_pdf_document.py:606-608`).
- `PdfImage` calls CCITT data `raw` and unknown colour spaces `RGB`; `to_pil()` then misreads them (§1.2).
- C/Rust users receive v7 Python dict shapes as JSON (`get_fields`, `annotations`, structure tree) with no
  schema (§1.3).
- Stale comments: `tests/conformance/editor4f.tsv:4-5` and `docs/api/spec.md:464` point at the deleted
  `_pdf_password.py`; `_pdf_document.py:13-14` at the deleted `pdf_parser`.

### Questions the user did not ask (to keep docling-pdf a clean asset)

1. Should `docling_pdf.PdfEditor` keep the v7 shapes at all, and if so, should it be named a compat facade?
   (D1–D5; the largest single cut.)
2. Should test-only code ship in the wheel? (private render export; ask for a test-only build target.)
3. Should a benchmark be allowed to bypass the C ABI and use knobs the product lacks? (`run_scaling`.)
4. Is the "same TSV in four languages" design worth ~10k lines, or is "full in C, sample per binding" enough?
5. Which upstream behaviours are worth porting natively at all: ACL/owner-preserving writes, XMP codec
   emulation, SASLprep + Latin-1 retries? (Each was ported because Python had it, not because a C/Rust user
   asked.)
6. Should every entry point treat the same input the same way (passwords; /Rect normalisation in
   `editor.page` vs `Parser`)?
7. Should the public API return legacy JSON shapes, or typed tables/structs with a schema?
8. Is Pillow a hard runtime dependency or an extra (`docling-pdf[images]`)? It is imported only for
   `to_pil`, `render_page` and image import (`pyproject.toml:31-33`).
9. Should error types that are never raised (`CancelledError`, Rust `Closed`) exist?
10. Should user-facing docs and public headers carry ledger/step ids and "legacy" history at all?
11. When does the migration tooling (groundtruth converter, dataset builder, pydantic URI normalisation)
    get deleted — is that written down as a release-prep item?

## 6. Not checked / limits

- No build or test run (another agent was benchmarking). Line counts are `git diff --numstat` and `wc -l`.
- The ≈ estimates for ranks 1, 3 and 5 are from reading the files, not from a trial edit.
- I did not read the full C++ SDK or Rust crate line by line; checked for repeated validation and
  duplicate entry points only.
- Engine-internal dead code is audit-2's; only the parts that create a second way (run_scaling) are here.
