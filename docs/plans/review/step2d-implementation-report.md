# Step 2d implementation report: locale

Scope: ledger L33 (plan §13.3, §14 2d; rev 2 D-K9, D-N11, C12). Verdict: **done on macOS arm64**; Windows, Linux and CI not verified.

## Commits

`67969df..6fc6317` on `main` (on top of the host's `7f2e072`), then this report. Each one is `git commit -s` as the configured user with the `Co-Authored-By` trailer.

| Commit | Content |
| --- | --- |
| `67969df` fix(locale): route numeric parsing through utils/numeric.h and lint raw calls | step (1): every own site through `utils/numeric.h`, new `locale_safe_rectangle`/`locale_safe_matrix`, pre-commit `pygrep` lint |
| `82a71ae` fix(locale): run workers and editor calls with a per-thread C numeric locale | step (2): `c_numeric_locale_scope` (POSIX `uselocale`, Windows `_configthreadlocale` + `setlocale`) at worker entry and in the editor |
| `4f05aea` test(locale): comma-locale gate tests for the C++ core and the Python editor | step (3): `tests/cpp/test_locale.cpp` (ctest `locale_numeric`, also in the no-Python `checks.yml` step), Python editor test, `locale-gen de_DE.UTF-8` in `checks.yml` |
| `6fc6317` fix(locale)!: stop changing LC_NUMERIC when docling_pdf is imported | step (4): `setlocale` and `_ensure_safe_numeric_locale` deleted from `docling_pdf/__init__.py`, import test adapted, README v7→v8 note |

20 files, +521/−104 (code, tests, CI; this report excluded). `82a71ae` and `4f05aea` were amended before the next commit (a lint hit on two comments; a test that skipped instead of failing, see Bite checks); neither was pushed.

## 1. Inventory and fate of every site

The lint (`.pre-commit-config.yaml`, hook `locale-safe-numbers`, `pygrep` over `src/` and `app/`, excluding `src/third_party/` and `numeric.h`) flags `.getNumericValue(`, `.getValueAsNumber(`, `.getArrayAsRectangle(`, `.getArrayAsMatrix(`, `.getRect(` and `stod`/`stof`/`stold`/`atof`/`strtod`/`strtof`/`strtold`/`sscanf(`. At `09bcaa3` it listed exactly these 31 lines; at `67969df` it passes.

| Site | What | Fate |
| --- | --- | --- |
| `parse/pdf_decoders/stream.h:1258` | image `/Decode` | `locale_safe_numeric_value` |
| `parse/pdf_resources/page_font.h:3396` | Type3 `/FontMatrix` | same |
| `parse/pdf_resources/page_pattern.h:160,175,182,186` | pattern `/Matrix`, `/BBox`, `/XStep`, `/YStep` | same |
| `parse/pdf_resources/page_shading.h:205,206,230,345` | shading `/Domain`, `/BBox`, `/Coords` | same |
| `parse/pdf_resources/pdf_function.h:228,483` | function arrays, exponent `/N` | same |
| `parse/pdf_resources/page_font/base_font.h:422-425` | AFM glyph `B` bbox, `std::stod` | `locale_safe_stod` |
| `parse/pdf_resources/pdf_function.h:734` | Type-4 literal, `std::stod(token, &consumed)` | `locale_safe_stod(token, &consumed)`; the existing `consumed == token.size()` full-token check stays |
| `edit/form_ops.h:626` | choice widths | `locale_safe_numeric_value` |
| `edit/object_json.h:85` | real values in object JSON | same |
| `edit/page_ops.h:240` | `/UserUnit` | same |
| `edit/page_ops.h:374` (2 calls) | transformed points | same |
| `edit/page_ops.h:206,348,475,575,576,601` | QPDF `getArrayAsRectangle()` (page boxes, transformed rectangles, rotation, overlay expand/fit) | `locale_safe_rectangle` |
| `edit/page_ops.h:390` | QPDF `getArrayAsMatrix()` (appearance `/Matrix`) | `locale_safe_matrix` |
| `edit/form_ops.h:410,668,935` | `QPDFAnnotationObjectHelper::getRect()` (= `/Rect` `getArrayAsRectangle()`) | `locale_safe_rectangle` of the `/Rect` key |
| `parse/pdf_resources/page_font/cmap.h:233`, `base_font.h` `std::stoi` | integers | unchanged (no decimal point) |
| `std::istringstream >>` in `page_font.h`, `blend2d_font_resolver.h`, `app/run_scaling.cpp` | streams use the global C++ locale, which is classic: nothing calls `std::locale::global` | unchanged |

`numeric.h` changes: `locale_safe_numeric_value` takes the handle by value (it now also binds the temporaries of `getKey()`/`getArrayItem()`; the stale "non-const reference" comment in `page_grph.h` went); `locale_safe_stod` takes an optional `consumed` like `std::stod`; `locale_safe_numbers`, `locale_safe_rectangle`, `locale_safe_matrix` mirror QPDF 12.4.2 (`QPDF_Array.cc:434-468`: exactly 4 or 6 numbers, normalized corners, all zeros otherwise).

**QPDF-internal reads we cannot patch** (QPDF 12.4.2): `QPDFObjectHandle::getNumericValue()` is `atof(getRealValue())` (`QPDFObjectHandle.cc:825`), used by `getArrayAsRectangle`/`getArrayAsMatrix`, and through them by `QPDFAnnotationObjectHelper::getRect`/`getPageContentForAppearance`, `QPDFPageObjectHelper::placeFormXObject`/`getFormXObjectForPage`, `QPDFAcroFormDocumentHelper::transformAnnotations` (called by `fixCopiedAnnotations`), and real equivalence; `QPDFFormFieldObjectHelper` reads the `/DA` font size with `strtod` (`:812`, `:855`). These are what the guard covers.

**Output side** (`src/edit`, `src/engine`): every real written into a PDF goes through `QUtil::double_to_string` (classic-imbued `ostringstream`, `QUtil.cc:362-363`), via `pdf_page_ops::number` (`page_ops.h:645`) and `outline_ops.h:519,551`; `QPDFObjectHandle::newReal(double)` uses the same function. `std::to_string` is only applied to integers; nlohmann's double serializer is locale-independent. Nothing to fix. (The hazard is real: the first draft of the new C++ test used `std::to_string(double)` and failed under `de_DE` with `1,500000`.)

## 2. Guard evaluation

Measured with `tests/cpp/test_locale.cpp` (process `LC_NUMERIC` = `de_DE.UTF-8`, no Python) and the same binary run over the corpus (486 files: `tests/data/regression`, `cases`, `forms`; every page parsed under `"C"` and under `de_DE`, page JSON without timings plus widgets and hyperlinks compared):

| State | Synthetic PDF | Corpus |
| --- | --- | --- |
| `09bcaa3` (Python `setlocale` irrelevant: no Python) | parse differs (Type3 glyph boxes collapse, `/FontMatrix` 0.001 read as 0); edit throws `cannot place the appearance of field 'name'` | not run with the final harness |
| routing only (`67969df`) | edit still throws (QPDF `getPageContentForAppearance` reads the appearance `/Matrix` `0.75` as 0); with the two-page PDF the parse also differs | **43 / 486 files differ**, e.g. `2206.01062.pdf`: hyperlink `x0` 52.802 → 52.0 |
| routing + guard (`82a71ae`) | identical | **0 / 486** |

Cause of the corpus differences: for a multi-page document every worker copies its page into a one-page PDF and calls `fixCopiedAnnotations` (`document.h:420-424`), whose `transformAnnotations` rewrites each `/Rect` through `getArrayAsRectangle()`; under a comma locale every annotation rectangle is truncated on the worker thread. One-page documents skip that copy, which is why the first single-page fixture did not show it; the fixture now has two pages and a link.

Decision, per L33 "kept only if a test shows it is needed": the guard is installed **at worker entry** (`docling_threaded_base::start_workers()`, inside the 2c catch-all so a failure stays contained; it covers the parser and the renderer) **and in the editor** (`docling_editor::guarded()`, which every inspection and edit method goes through, and `load_buffer`, which every `open_*` goes through). It is **not** installed at the parser's caller-thread entries (`load_document*`, `number_of_pages`, `get_number_of_pages*`, `get_structure`, `get_annotations`): they read page trees, outlines and annotation JSON through our own, now routed code, and no test or corpus file showed a difference there. Adding it there is one line per entry if wanted. The guard changes only `LC_NUMERIC` of the calling thread (POSIX: `newlocale(LC_NUMERIC_MASK, "C", duplocale(current))`; Windows: per-thread mode, then `setlocale(LC_NUMERIC, "C")`) and restores the previous thread locale and mode on exit, so it nests and leaves `LC_CTYPE` alone. If `duplocale`/`newlocale` fails it does nothing.

## 3. Tests

- **C++** `tests/cpp/test_locale.cpp`, ctest `locale_numeric` (in the `DOCLING_PDF_BUILD_THREADED_TESTS` block, `SKIP_RETURN_CODE 77`, `DOCLING_PDF_RESOURCES` set), added to the `checks.yml` no-Python target list. It builds a two-page PDF with reals in boxes, `/UserUnit`, a Type3 `/FontMatrix`, text state, a widget `/Rect` and `/DA` size and a link `/Rect`; parses it with `docling_threaded_parser` (2 workers) and runs editor reads and edits (`page_info`, `form`, `set_form_values`, `overlay_page` with fit, `scale_page`, `flatten_annotations`, `write_to_memory` with `/ID` masked); first under `"C"`, then under the first installed of `de_DE`/`fr_FR`/`pt_BR`/`es_ES` (UTF-8 spellings), and compares. It asserts the process `LC_NUMERIC` and decimal point are unchanged afterwards and that the calling thread is back on the global locale (`uselocale(0) == LC_GLOBAL_LOCALE`; on Windows `_configthreadlocale(0) == _DISABLE_PER_THREAD_LOCALE`), both before choosing the comma locale and at the end. Without a comma locale it prints `SKIPPED: no comma-decimal locale installed (tried de_DE, fr_FR, pt_BR, es_ES)` and ctest reports it skipped. Given PDF paths it also compares their parse (the corpus mode above).
- **Python** `TestEditorUnderCommaLocale` in `tests/test_regression_locale_safety.py`: the same PDF and edits through `PdfEditor`, under the module's existing `hostile_locale()`, compared with the `"C"` result; asserts `locale.setlocale(LC_NUMERIC)` and the decimal point are unchanged inside the block.
- **Import** `TestImportKeepsLocale` replaces `TestPythonLocaleGuard` (whose two tests called the deleted `_ensure_safe_numeric_locale`): a subprocess sets the comma locale, imports `docling_pdf` and `docling_pdf.pdf_parser`, and prints the locale, which must be unchanged.

Installed locales here: `de_DE.UTF-8` and `fr_FR.UTF-8` (macOS). CI: `checks.yml` now runs `sudo locale-gen de_DE.UTF-8` after the font install, so the tests should run rather than skip on `ubuntu-24.04`; not verified (no push).

## 4. Commands and results

| Check | Baseline | Result |
| --- | --- | --- |
| Clean build `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf` (tree = `6fc6317`) | ok | ok |
| Fresh CMake build `/tmp/step2d/build-final` (2c flags: threaded, structure, memory-probe and Blend2D tests on), `ctest --no-tests=error --output-on-failure` | 12/12 | **13/13** (re-run after the `4f05aea` amend: 13/13) |
| `uv run --no-sync pytest tests/ -q -n 8 --dist loadfile -p no:cacheprovider -rfEs` | 1290 / 2 / 15 | **1290 passed, 2 failed, 15 skipped** (570 s); the failure and skip lines are identical to the 2c run (the 2 `test_unit_performance_report` launcher cases) |
| `uv run --no-sync pre-commit run --all-files` | green | **green** (including the new lint) |
| No-Python build (`git archive 6fc6317`, no Python on `PATH`, `-DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON -DCMAKE_DISABLE_FIND_PACKAGE_{Python,Python3,pybind11}=ON`, the `checks.yml` targets plus `locale_numeric`) | 4/4 | **5/5**, 0 libpython links |
| 48-way parallel loop, `locale_numeric` from the no-Python build, 30 s alarm | – | **1000/1000 rc=0** (47 s) |
| Corpus, 486 files under `de_DE` | – | 0 differ (43 without the guard) |

Intermediate commits: `67969df` and `82a71ae` each built with all CMake targets and passed ctest 12/12 and pre-commit; `67969df` also passed the locale, editor and function subset of pytest (203 tests, `-k "locale or editor or function or postscript or type4 or shading"`) against a module built from that tree. `4f05aea`: ctest 13/13, the locale module 14/14, pre-commit green. The full checks above ran on the final tree.

## 5. Bite checks

C++ (no-Python build of `4f05aea` with the final test, one variant at a time; `/tmp/step2d/bite.sh`):

| Variant | Result |
| --- | --- |
| full fix | pass |
| no fix (`src` of `09bcaa3`) | **fail**: link `/Rect` 72.5 → 72.0 in the parse |
| routing only (guard reverted) | **fail**: same |
| guard only (routing reverted) | pass |
| no worker guard | **fail**: link `/Rect` truncated |
| no editor guard | **fail**: `cannot place the appearance of field 'name'` |
| guard does not restore the thread locale | **fail**: `the thread locale was not restored` |

The first run of this matrix showed the restore variant exiting 77 (skip): the leaked thread locale hid the comma locale from `localeconv()`. The test now checks the thread locale before looking for a comma locale (amended into `4f05aea`).

Python: the editor test fails against the module built from `09bcaa3` (`PdfUnsupportedError: cannot place the appearance of field 'name'`; that build still has the import-time `setlocale`, which the test overrides after import) and against a module of the final tree with the editor guard removed (same error). The import test fails with the old `__init__.py` restored (`assert 'C' == 'fr_FR.UTF-8'`).

**Routing alone is not bitten.** With the guard in place, every routed site runs on a guarded thread (workers or editor), so the "guard only" variant passes, and no public entry reaches a routed site outside a guard. Step (1) is kept as L33 requires, for defence in depth and the lint, but no test proves it today.

## 6. Deviations

- `checks.yml` also generates `de_DE.UTF-8` (one line), so that the gate runs in CI instead of skipping. Not in the L33 text.
- The Type-4 parser now rejects tokens `std::stod` accepted but PostScript does not have (`0x10`, `inf`, `nan`), because the classic-locale stream does not read them. `locale_safe_numeric_value` throws where `atof` returned a value on reals out of `double` range (an all-digit real over ~309 digits); the parse core already behaved this way at its 46 existing call sites. In the editor's object JSON that becomes a `pdf_edit_error` rather than a `null`.
- The existing `test_widgets_and_hyperlinks_under_comma_locale` only checks that coordinates lie in ±10000, so it passed while the parser truncated every annotation rectangle under a comma locale (after import). Left unchanged; the new C++ test catches that case exactly.

## 7. Open items

- Caller-thread parser entries are unguarded (see §2). 3b's C ABI must install the guard at its entries itself, as plan §13.3 says ("the C ABI inherits it").
- `app/run_scaling.cpp` runs page decoders on its own threads without the guard; it never calls `setlocale`, so it always runs in `"C"`.
- The renderer was not compared under a comma locale (its workers have the guard; it reads numbers through the same decoder).
- The Windows branch of the guard and of the test's restore check is uncompiled; 2e compiles it first.

## Not verified

Windows (MSVC), Linux (glibc: `newlocale`/`uselocale`, `locale-gen` in CI), the RHEL 10 system-library build (QPDF 11.8 headers: the helpers take handles by value, so they do not depend on `const` accessors), and CI (no push).
