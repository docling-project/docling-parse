# Step 3b.1 (C ABI, shared library, plain-C consumer): implementation report

- Scope: ledger L52 (overrides the scoping report where they differ; no log callback, it moves to 4a), L51, L6, L7, L9,
  L24, L29, L35, L40, L42; `review/step3b-scoping.md` §1, §2, §4, §5, §6, §7, §8 "3b.1", §9 b1–b15; plan §3 rules 1–5,
  §4, §9.1, §14 "3b" and the migration rule (the pybind11 module is untouched apart from the engine's constructor type).
- Base: `4e72d4f` on `main`. Commits below, as Christoph Auer with sign-off. Nothing pushed; no branch or worktree;
  `LEDGER.md` and the plan not edited.
- Verdict: **done.** The C boundary exists and a C99 program uses it. `c_consumer` compiles as C99 with
  `-Wall -Wextra -Wpedantic -Werror` against `include/` only, links `libdocling_pdf`, and passes all 49 rows of
  `tests/conformance/slice.tsv` on macOS, also under a comma-decimal locale. `check_exports` passes: 36 `_dpdf_*`
  symbols, nothing else. The pybind11 module builds and its affected tests pass.

## 1. Commits

| Commit | What |
|---|---|
| `d5ddd0e` | Engine (§3): `load_document_from_buffer`, the optional constructor log level, the font-table mutex and `is_initialised`, the "startup only" note on `resource_utils::set_resources_dir`. 5 files. |
| `ec2a02f` | `include/docling_pdf.h`, `src/capi/docling_pdf.cpp` (one TU), `src/capi/docling_pdf.{exp,map}`, the CMake block, `tests/c/c_consumer.c`, `tests/c/check_exports.cmake`, `tests/conformance/` (`slice.pdf`, `not_a_pdf.bin`, `make_fixtures.py`, `slice.tsv`), two `.gitignore` exceptions. |
| `02750f2` | `docs/api/spec.md` (C column) and the `checks.yml` step. |
| this commit | this report. |

About 1,800 new lines: TU 691, C runner 610, header 197, spec 286, CMake 57, export check 49, engine +55/−8.

## 2. The surface as built

All of scoping §1.2's functions, with its signatures, ownership and error columns: `lib` (`abi_version`,
`set_log_level`, `set_resources_dir`), `error` (`category`, `message`, `page_number`, `release`), `source`
(`from_file`, `from_bytes`, retain/release), `parser` (`create`, `load`, `page_count`, retain/release), `run`
(`create`, `total`, `next`, retain/release), `page` (`number`, `is_renderable`, `table`, `render`, `intersects`,
retain/release), `table` (`row_count`, `column`, retain/release), `image` (`info`, `pixels`, retain/release).
No log callback (L52 A2). The conventions of §1.1 hold: `int32_t` status with every category of rule 3 reserved
(numbers as in §1.1), the optional `dpdf_error_t** err` last, one `try`/`catch(...)` around every entry
(`guarded()` in the TU), the four exempt families, atomic reference counts, the 0→1-based conversion only in
`dpdf_run_next`, `dpdf_page_number` and the page error, UTF-8 `{ptr, len}` text.

Columns (scoping §2): the cell columns are strided views over the stored `page_item<PAGE_CELL>` array (`r_x0` …
`r_y3` F64, `rendering_mode` I32, `left_to_right` U8; stride = `sizeof(page_item<PAGE_CELL>)`, `static_assert`ed a
multiple of 8); `text`, shape `x`/`y` are span arrays the table builds when it is created. The table co-owns the
page storage. The ABI never calls `page_storage::get()` or `page_item<PAGE_SHAPE>::get()` (B7).

**Deviations from the scoping report, and why:**

| # | Report | Built | Why |
|---|---|---|---|
| D1 | descriptor structs `dpdf_column`, `dpdf_span` | `dpdf_column_t`, `dpdf_span_t` | plan §2 names C types `dpdf_*_t` (`dpdf_page_t`); one rule for handles and structs. Same layout. |
| D2 | enumerator values unspecified | table kinds, run states, dtypes start at 1; log levels 0–3; content bits 1/2/4 | 0 is never a valid kind or state, so an unset variable is caught. |
| D3 | `dpdf_set_resources_dir`: `IO` for a non-directory, `INVALID_ARGUMENT` for a late call | same, the directory is checked first | a late call with a bad path reports `IO`; the order is in the spec. |
| D4 | `dpdf_parser_create`: `IO` because `page_font.h` throws | `IO` from a pre-check of the asset folder before the engine is built | the engine throws `std::logic_error`, which the catch-all would map to `INTERNAL`; a pre-check gives the right category with a message naming both overrides. |
| D5 | `DPDF_RUN_FATAL` with "error FATAL" | `state = DPDF_RUN_FATAL` **and** status `DPDF_ERR_FATAL`, `*err` set | both, so a caller testing only the status stops too. |
| D6 | rows of §6.1 | 49 rows over 20 verbs (spec §10); `stride` folded into `column` (multi-row, non-unit stride, every value); added `source_bytes` (`from_bytes` copies: the caller's buffer is zeroed before the load), `bad_field`, `log_level`, a second `parser_create` (`max_pending_results = 0`) and the success case | each covers a documented error or promise of the slice. |
| D7 | §5.3: the comma-locale run "optional" | adopted: `c_consumer_comma_locale` (ctest, `LC_ALL=de_DE.UTF-8`, skip 77) | ~15 lines; it is the B4 evidence L35 asked 3b for (§4). |
| D8 | §4.3 installs `docling_pdf.hpp` too | only `docling_pdf.h` | the SDK header is 3b.2's; its install line comes with it. |
| D9 | — | `c_consumer` clears its `INCLUDE_DIRECTORIES` | the top-level `CMakeLists.txt` adds `src/` and every subfolder directory-wide (`include_directories`); without the reset the C test would see the core headers. It now sees `include/` only, through `docling_pdf`'s `PUBLIC` include. |
| D10 | — | `.gitignore`: `!/include/` and `!tests/conformance/*.pdf` | the VirtualEnv template ignores `[Ii]nclude`, and `*.pdf` is ignored. |

Unchanged from the report: one TU (b2), table handle as column owner (b3), one run per parser over every loaded
document (b4), `renderable` as a parser option and `render(scale)` only (b5), `DPDF_ABI_VERSION 0` (b12), page errors
`UNKNOWN` with a 1-based number and the engine's 0-based message (b13; in the spec §1.3).

**Decode config.** `pdflib::decode_config()` defaults (word and line cells created) with `extract_font_programs =
renderable`. Rendering is the body of pybind's `render_image`: a `renderer<BLEND2D>` with `render_config::scale` over
`get_instructions()`; no shared font resolver or embedded-font cache (as in Python today).

## 3. Engine changes (L52 b6, b7)

| Change | Where | Note |
|---|---|---|
| Shared-buffer load | `docling_threaded_base.h`: new `load_document_from_buffer(key, shared_ptr<std::string>, …)`; `load_document_from_bytesio` copies once and calls it | `dpdf_source_from_bytes` copies once, `dpdf_parser_load` shares the source's buffer with the decoder (`process_document_from_bytesio` only reads it, `buffer->c_str()`). The copy in the span overload now happens before `queue_mutex` is taken, so a load refused by `validate_load_state` copies for nothing (rare; harmless). |
| No global log-level write | engine constructors take `std::optional<std::string> loglevel`; the write happens only with a value | The C ABI passes `std::nullopt` (rule 5). pybind11's `init<const std::string&, …>`, `run_scaling` and the C++ tests pass strings, which convert implicitly: their behaviour is unchanged. |
| Font-table mutex (L29) | `page_font.h`: `initialise` runs under a function-local static mutex; a `tables_initialised` flag is set at its end; `is_initialised()` reads it under the same mutex | A second constructor waits and then finds every table initialised. The TSan proof with its bite is 3b.2's (L52). |
| Setter refuses late or invalid calls (L24) | `dpdf_set_resources_dir` (C ABI): NULL → `INVALID_ARGUMENT`, not a directory → `IO`, `is_initialised()` → `INVALID_ARGUMENT`; `resource_utils::set_resources_dir` gets a "startup only" comment | The internal setter is unchanged (it still stores first and returns `exists`); `test_resource_lookup` keeps using it. |
| `threads ≥ 1`, `max_pending_results ≥ 1` | `dpdf_parser_create` | validated at the ABI; the engine is unchanged. |

## 4. Export list and its check

- `src/capi/docling_pdf.exp` (macOS, `-exported_symbols_list`): `_dpdf_*`. `src/capi/docling_pdf.map` (Linux,
  `--version-script`): `{ global: dpdf_*; local: *; };`. Both are `LINK_DEPENDS`. Plus
  `C/CXX_VISIBILITY_PRESET hidden`, `VISIBILITY_INLINES_HIDDEN`, `VERSION 8.0.0`, `SOVERSION 0`
  (`libdocling_pdf.0.dylib`, install name `@rpath/libdocling_pdf.0.dylib`).
- `check_exports` (`cmake -P tests/c/check_exports.cmake`, `nm -gU` on macOS, `nm -D --defined-only` on Linux with
  the linker-symbol allowlist of the report) output on macOS:

  ```
  -- 36 _dpdf_* symbols exported, 0 other
  ```

  The 36 are exactly the header's functions.
- Bite (once, by hand): the same script on the `c_consumer` executable fails with
  `exported symbols outside _dpdf_*: __mh_execute_header, _main`. It first failed on `IN_LIST` (policy CMP0057 is
  unset in `-P` mode); `cmake_minimum_required(VERSION 3.12)` in the script fixed it. The library build itself had
  passed, because the faulty branch only runs for a foreign symbol.
- The Linux version script is not exercised yet (3b.2, container).

## 5. Conformance rows and the Python cross-check

`tests/conformance/slice.pdf` (927 bytes, generated by `make_fixtures.py` through `tests/pdf_builder.py`): page 1 has
"Hello world" in Helvetica 12 at (72, 700), a black filled rectangle (100, 500, 200 × 100) and a 2-pt stroked line
(100, 400)–(400, 400); page 2 has `/Rotate 90` and "Rotated". `not_a_pdf.bin` is 18 bytes of text.
Regenerating the PDF reproduces it byte for byte.

The expected values were taken from the C ABI, then compared once against today's Python path
(`tests/pdf_builder.py::parse_page` and `parse_results` on the same bytes; the pybind11 `PdfPageDecoder` for
`intersects_with` and `render_image`), at `ec2a02f`'s engine:

| Row group | C ABI (TSV) | Python path | |
|---|---|---|---|
| page count, run total, order (`threads = 1`) | 2; 2; 1, 2 | 2 pages | = |
| page 1 char / word / line rows | 11 / 2 / 1 | 11 / 2 / 1 | = |
| word text | `Hello`, `world`; line `Hello world` | same | = |
| word 0 `r_x0, r_y0, r_x2, r_y2`; word 1 `r_x0`; line `r_x1` | 72.0, 697.516, 99.336, 708.616; 102.672; 131.34 | same | = |
| char `r_x0` column (11 rows, stride > 8) | 72.0 … 124.668 | same 11 values | = |
| char 0 `rendering_mode`, `left_to_right` | −1, 1 | `UNKNOWN` (−1), `LEFT_TO_RIGHT` | = |
| shapes | 2 rows: x 100,300,300,100,100 / y 500,500,600,600,500; x 100,400 / y 400,400 | same points | = |
| `intersects` chars over the text / an empty area; shapes over the line / over the text | 1 / 0; 1 / 0 | True / False; True / False | = |
| render page 1 at 1.0 | 612 × 792, stride 2448 | shape [792, 612, 4] | = |
| pixel (200, 242) / (500, 50) | 0 0 0 255 / 255 255 255 255 | same | = |
| page 2 word, `r_x0`, `r_y0`; render | `Rotated`, 697.516, 540.0; 792 × 612 | same; shape [612, 792, 4] | = |

Rows without a Python counterpart in this form (validated against the spec instead): `abi_version`, `log_level 9 →
invalid_argument`, `resources_dir` (`no_such_dir → io`, `late → invalid_argument`), `parser_create` (0,1 and 1,0 →
`invalid_argument`; 1,1 → `ok`), `load_error not_a_pdf.bin → damaged`, `source_bytes`, `bad_field` (word and shapes),
`render_unrenderable → missing_content`, `view_after_release` (page, run, parser and source released, then the word
`r_x0` column and the text span read: 72.0, `Hello`).

The −1 rendering mode is the engine's: `pdf_states/text.h:137` starts at −1 and the content stream sets no `Tr`.
The spec documents it (§8.1); see backlog candidate C1.

## 6. Test results

macOS 27.0.1, Apple M3 Max, Apple clang 21, CMake 3.31.1.

| Check | Result | Baseline |
|---|---|---|
| ctest, Python-on build (fresh `/tmp/step3b1/build-py`, Release; Python, threaded, structure, memory-probe, Blend2D tests and the C API on) | **17/17** (the 14, plus `c_consumer`, `c_consumer_comma_locale`, `check_exports`) | 14/14 |
| ctest, Python-off build (fresh `/tmp/step3b1/build-native`, the `checks.yml` configure plus `-DDOCLING_PDF_BUILD_C_API=ON`) | **9/9** (the 6 plus the 3) | 6/6 |
| `checks.yml` step, local replay (§7, Debug, fresh directory) | **9/9** | 6/6 |
| `uv run pytest tests/test_unit_threaded_*.py tests/test_unit_resource_lookup.py tests/test_unit_page_count.py tests/test_unit_load_failure*.py` (module from the Python-on build) | **64 passed** | — |
| `uv run pre-commit run --all-files` | **green** (ruff, mypy, uv-lock, locale lint) | green |
| `c_consumer.c` with Homebrew GCC 16, `-std=c99 -Wall -Wextra -Wpedantic -Werror -O2 -c` | clean | — |
| `docling_pdf.h` alone as C99 (GCC 16) and as C++20 (`clang++ -Wpedantic -Werror`) | clean | — |
| full `uv run pytest tests` | not run (3b.2, L52) | 1292 passed / 2 failed / 15 skipped of 1309 |

The comma-decimal run is the B4 evidence: every row gives the same result under `de_DE.UTF-8` (decimal point
`,`), and the locale is unchanged afterwards. So `dpdf_parser_load` and `dpdf_parser_page_count` on the caller's
thread need no guard on this fixture; B4 stays in the backlog unchanged (L35, scoping §5.3).

The in-tree module `docling_pdf/pdf_parsers.cpython-315-darwin.so` was refreshed by copying the Python-on build's
module (the repository's `build/` directory was configured by a uv build environment whose CMake is gone). It is an
untracked build artifact.

## 7. `checks.yml`

The no-Python step is renamed "Test the native core and the C ABI without Python", gains
`-DDOCLING_PDF_BUILD_C_API=ON`, and `docling_pdf c_consumer` in its `--target` list; its `ctest` runs every
registered case, so the three new ones run there (the comma-locale one too: the job runs `locale-gen de_DE.UTF-8`).
CI has never run (Q16). Local replay of the step's three commands, verbatim except the build directory
(`/tmp/step3b1/replay/build-native` instead of `build-native`), with `CMAKE_BUILD_TYPE=Debug` exported as the
workflow's `env` does, from a fresh directory: **configure and build clean, ctest 9/9** (`threaded_cancellation`,
`worker_containment`, `locale_numeric`, `page_finalization`, `resource_lookup_env`, `resource_lookup_library`,
`c_consumer`, `c_consumer_comma_locale`, `check_exports`). This is the Debug build of the C ABI too. A first replay attempt died in the bundled FreeType
`git clone` (network: "Failed to clone repository", 3 attempts); the rerun used a new empty directory.

## 8. Left for 3b.2

- `include/docling_pdf.hpp`, `docling_pdf_sdk`, its install line, the spec's C++ column, `test_sdk_conformance.cpp`
  over the same TSV (the verbs are spec §10; numbers must be read before any `setlocale`, as in the C runner).
- `test_font_init_concurrency.cpp` through `dpdf_parser_create` under TSan, with the bite (remove the mutex in
  `pdf_resource<PAGE_FONT>::initialise`).
- The container session: the Linux build of `libdocling_pdf`, `check_exports` with the version script (the allowlist
  may need adjusting), `c_consumer` and the SDK conformance under ASan/UBSan, the release-then-view bite.
- The full suite once, ctest in both builds, pre-commit.
- What 3b.2 should know:
  - Until `dpdf_set_log_level` is called, loguru's default (INFO, to stderr) applies. The C runner sets `FATAL`
    first; the SDK tests should too.
  - Each `c_consumer` row builds its own source, parser and run (cheap: the font tables load once per process).
  - `c_consumer` takes `<conformance dir> <asset dir> [locale]`; with `DOCLING_PDF_RESOURCES` cleared it proves the
    public setter.

## 9. Not verified

- Linux and Windows: no GCC 13 / glibc build, no version-script export check, no MSVC (`dllexport`, `cl` C mode)
  (L52 A1; 3b.2 and 3c).
- No sanitizer run; the font-table mutex is not proven under TSan yet.
- No concurrent use of the C ABI from several threads (thread rules are documented, not tested).
- Page errors (`DPDF_RUN_PAGE_ERROR`) and the fatal state through the ABI: no fixture produces them; the code paths
  are three lines each over the engine's tested contract.
- The full pytest suite, the regression suites, `uv build` (the option is OFF by default, so the wheel build compiles
  nothing new).

## 10. Backlog candidates

| # | Item | Class | Evidence |
|---|---|---|---|
| C1 | `rendering_mode` is −1 for text drawn without a `Tr` operator; the PDF default is 0 (fill). Python shows it as `PdfCellRenderingMode.UNKNOWN`. | pre-existing | `src/parse/pdf_states/text.h:137`; conformance row `i32 1 char 0 rendering_mode → -1` |
| C2 | With no log level set, a C consumer gets every INFO message on stderr (loguru's default), including the per-construction WARNING of B9. Decide the library's default level with the logging work in 4a. | introduced by rule 5 (the constructor no longer sets `fatal`) | spec §1.7 |
| C3 | `resource_utils::get_resources_dir` is read by the engine constructor outside the font mutex, so `dpdf_set_resources_dir` racing with a first `dpdf_parser_create` is a data race on the path. Documented as "startup only". | introduced surface over a pre-existing internal API | spec §1.7, §2 |
