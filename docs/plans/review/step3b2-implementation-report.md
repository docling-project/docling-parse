# Step 3b.2 (C++ SDK, C++ conformance, sanitizer proofs, final checks): implementation report

- Scope: ledger L52 and L53 (they override the scoping report), L51, L29, L40, L42, L48; `review/step3b-scoping.md`
  §1, §2, §3, §4.2, §5.1, §6, §8 "3b.2"; `review/step3b1-implementation-report.md` §8; plan §3 rules 1–5, §4, §9.2,
  §14 "3b", §15.1.
- Base: `5dbf97a` on `main`. Commits below, as Christoph Auer with sign-off. Nothing pushed; no branch or worktree;
  `LEDGER.md`, the plan, `src/`, the Python package and the pybind11 module not touched.
- Verdict: **done; the 3b exit is met.** The C test compiles as C and passes (3b.1). Conformance passes through C
  and C++ on macOS and on Linux (arm64 container). Explicit release followed by view use passes under ASan/UBSan
  in C and C++, and both bites fail with `heap-use-after-free`. TSan is clean on concurrent first
  `dpdf_parser_create` on macOS, and its bite (the mutex removed in a scratch copy) reports the race in
  `pdf_resource<PAGE_FONT>::initialise`. The Linux export check passes with the version script (36 `dpdf_*`,
  nothing else); its bite exports 2,884 foreign symbols and fails. The final checks equal the baseline.

## 1. Commits

| Commit | What |
|---|---|
| `70269c2` | `include/docling_pdf.hpp`; `tests/cpp/test_sdk_conformance.cpp`; `tests/cpp/test_font_init_concurrency.cpp`; CMake: the `.hpp` install line, the `docling_pdf_sdk` INTERFACE target, the ctest cases `sdk_conformance` and `font_init_concurrency`; `checks.yml`: both targets in the no-Python step's `--target` list. |
| `17279aa` | `docs/api/spec.md`: the C++ column (every entry of §2–§9), §1.8 "C++ SDK", the C++ error mapping in §1.3, the C++ `view_after_release` and `closed` in §10. |
| this commit | this report. |

About 1,180 new lines: SDK 648, C++ conformance 471, TSan test 55; CMake +20, spec +94/−63.

## 2. The SDK

`include/docling_pdf.hpp`, namespace `docling_pdf`, C++20, includes only `docling_pdf.h` and the standard
library. The CMake target `docling_pdf_sdk` links `docling_pdf`; the two tests clear their `INCLUDE_DIRECTORIES`
(as 3b.1's C test does), so they see `include/` and nothing of the core.

| Plan §4 / scoping §3 | Built |
|---|---|
| RAII | `detail::handle<T, retain, release>`: copy = retain, destructor = release, `close()` drops this wrapper's reference and any later call throws `Error(closed)`; a moved-from wrapper is closed too. `Source`, `Page`, `Table` (`CellTable`, `ShapeTable`), `Image` are copyable; `Parser`, `Run` move-only (plan §9.3). |
| exceptions | one `Error : std::exception` with `category()` (`ErrorCategory`, the C codes), `what()`, `std::optional<int> page_number()`. `detail::check` turns every non-OK status into an `Error` on the SDK's side and releases the C error. |
| ABI check | `detail::require_abi()` (a function-local static) in every factory and process-state setter: `dpdf_abi_version() == DPDF_ABI_VERSION`, else `Error(internal)`. |
| owning views | `Column<T>` for `double`, `std::int32_t`, `std::uint8_t`; `TextColumn = Column<std::string_view>`; `SpanColumn<double> = Column<std::span<const double>>`. Each view holds a `std::shared_ptr<const void>` over **one retained C reference** to its owner (the table, or the image for pixels), released when the last copy of the view goes. Indexed (`[i]`, `at(i)`), `size()`, `stride()`, and a random-access iterator that advances by `stride` bytes (`static_assert(std::random_access_iterator<…>)` in the test). |
| `std::span` only when contiguous | `is_contiguous()` is `stride == sizeof(T)`; `as_span()` exists only for scalar `T` (a `requires` clause) and throws `invalid_argument` on a strided column. The cell columns are strided (stride = one stored cell), so `as_span()` throws there; image pixels are contiguous. Per-row `string_view` and `span<const double>` are honest because each row is contiguous in itself. |
| run iteration | `Run::next()` → `std::optional<PageResult>` (empty at `DONE`); `begin()`/`end()` give an input iterator, so `for (const PageResult& r : run)`. A fatal run throws `Error(fatal)` from `next()` and the increment. `PageResult`: `explicit operator bool`, `page()` (throws the page error), `error()`, `document()` (`enum class DocumentId : std::uint64_t`), `page_number()` (1-based). The page-error path does not use `check`: it comes with status OK and `*err` set. |
| the rest of §3 | `Parser(ParserOptions{threads, max_pending_results, renderable})`, `load`, `page_count`, `run`; `Source::from_file`/`from_bytes` (password optional); `Page::number`, `is_renderable`, `cells(CellKind)`, `shapes()`, `render(double)`, `intersects(Rect, ContentMask)`; the typed table accessors (`r_x0()` … `r_y3()`, `rendering_mode()`, `left_to_right()`, `text()`; `x()`, `y()`) and a generic `column<T>(field)` that checks the dtype; `Image::width/height/stride/format/pixels`; free `abi_version`, `set_log_level(LogLevel)`, `set_resources_dir`. |

No STL type or exception crosses the library boundary: the C ABI is the only thing called, every SDK function is
inline in the consumer, and nothing in the slice calls back into the consumer.

Strict compile of the header alone and of both tests: Apple clang 21 and Homebrew GCC 16 with
`-std=c++20 -Wall -Wextra -Wpedantic -Werror`, clean; GCC 13.3 (container) builds them without warnings.

## 3. Conformance

`sdk_conformance` reads `tests/conformance/slice.tsv` with `std::from_chars` (locale-independent), calls
`set_log_level(fatal)` first (L53), takes the assets only through `set_resources_dir` (`DOCLING_PDF_RESOURCES`
cleared in ctest), and runs all 49 rows through the SDK. The `column` row also checks `!is_contiguous()`, that
`as_span()` throws `invalid_argument`, range-for and index access, and the iterator distance. Then the C++-only
`closed` case: after `page.close()`, `number`, `cells`, `render` and `intersects` throw `closed` while a copy
still works; a closed table and image throw `closed`; a moved-from `Parser` throws `closed` and the moved-to one
works; a closed `Run`'s `next()` throws `closed`.

Its C++ `view_after_release` (scoping §6.3): take `col = cells(word).column<double>("r_x0")`, `text`, and
`px = page.render(1.0).pixels()` (the image is a temporary), record their contents, then `page.close()`
(`number()` now throws `closed`), close the table, and destroy the pages, run, parser and source; then read
every element of all three and compare.

Sanity bite (once): four expected values changed in a scratch copy of the TSV gave exactly four `FAIL` lines.

| Route | `c_consumer` (C) | `sdk_conformance` (C++) |
|---|---|---|
| macOS, Python-on build (Release, Apple clang 21) | 49 rows, 0 failures | 49 rows + `closed`, 0 failures |
| macOS, Python-off build with the C API | pass | pass |
| Linux arm64 container, plain Release (GCC 13.3) | pass | pass |
| Linux arm64 container, ASan/UBSan (§4) | pass, no report | pass, no report |

`c_consumer_comma_locale` passes on macOS and skips in the container (no comma-decimal locale, as in 2b/3a.3).

## 4. Sanitizer and export proofs

### 4.1 Container session (L48 settings)

Rancher Desktop, `ubuntu:noble` `linux/arm64` with `g++ make cmake git ca-certificates zlib1g-dev pkg-config file
binutils` (image `docling-pdf-asan:3b2`; GCC 13.3.0, CMake 3.28.3), `docker run -d --platform linux/arm64
--memory 12g --memory-swap 12g`. Source by `git archive 5dbf97a`, the three new files and `CMakeLists.txt`
by `docker cp` (checksums compared). The bundled dependencies were cloned and built inside (one FreeType/utf8
submodule clone failed on the network the first time; the rerun went through). Wall time: ASan build 15 min,
plain build 10 min. Afterwards the logs were copied out (`/tmp/step3b2/docker/`), and the container and the
image were removed (`docker ps -a` empty, no `asan` image).

- **ASan/UBSan build** (`/build-asan`): Release, `DOCLING_PDF_BUILD_PYTHON=OFF`, `DOCLING_PDF_BUILD_C_API=ON`,
  `CMAKE_C_FLAGS`/`CMAKE_CXX_FLAGS` = `-fsanitize=address,undefined -fno-sanitize-address-use-after-scope
  -fno-omit-frame-pointer -g`, exe and shared linker flags `-fsanitize=address,undefined`; so `libdocling_pdf.so`
  itself is instrumented. `ldd sdk_conformance`: `libasan.so.8`, `libubsan.so.1`. Run options
  `ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0`,
  `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1:suppressions=ubsan.supp`
  (`signed-integer-overflow:arm_neon.h`, B6).
- **Plain build** (`/build-plain`): Release, no sanitizer, the same options: the shipped form of the library.

### 4.2 Release-then-view (plan §14 3b exit)

| Run | Result |
|---|---|
| ctest in the ASan build: `c_consumer`, `sdk_conformance`, `font_init_concurrency`, `check_exports` | **4 passed, 1 skipped** (`c_consumer_comma_locale`); no ASan or UBSan report |
| **C bite** (scratch copy of `c_consumer.c`: `view_after_release` releases the table, the last reference, before the read) | `rc=1`: `ERROR: AddressSanitizer: heap-use-after-free`, READ of size 8 in `run_row` at the column read; freed by `~vector<page_item<PAGE_CELL>>` (the cell storage), allocated by a worker thread |
| **C++ bite** (scratch copy of the header: `handle::share()` neither retains nor releases, so no view holds its owner) | `rc=1`: `heap-use-after-free`, already at the `text` row: `cells(word).text()` on a temporary table reads the table's freed `dpdf_span_t` array (`column_traits<string_view>::read`) |
| C++ bite, `view_after_release` row alone | `rc=1`: `heap-use-after-free` in `column_traits<unsigned char>::read` under `checksum(px)`: the pixels of the temporary image, freed by its release. The unpatched SDK passes the same one-row fixture. |

So a view is valid while its owner is retained, and a read after the last release is caught, in both languages.
The C++ bite also shows that the ordinary chain `page.cells(kind).text()` is safe only because the view retains.

### 4.3 Linux export check (scoping §4.2)

| Library | `nm -D --defined-only` | `check_exports` |
|---|---|---|
| plain Release `libdocling_pdf.so.8.0.0` (SONAME `libdocling_pdf.so.0`) | 36 `dpdf_*`, nothing else | **pass**: `36 dpdf_* symbols exported, 0 other` |
| ASan/UBSan build | 36 `dpdf_*`, nothing else | pass |
| **bite**: the plain link command rerun without `--version-script` | 2,920 symbols, 725 of them qpdf | **fails**: `36 dpdf_* symbols exported, 2884 other` |

GCC 13 / binutils leave none of the allowlisted linker symbols (`_init`, `_fini`, `_edata`, `_end`, `__bss_start`)
in the dynamic table, so the allowlist is not exercised; it stays as a guard for other toolchains.

### 4.4 TSan for L29

Route: **macOS first, and it worked** (Apple clang 21, `libclang_rt.tsan_osx_dynamic.dylib`); no container
fallback needed. Not a CMake option (no sanitizer CI job, Q16/L48): `/tmp/step3b2/tsan/build.sh <src root> <out>`
compiles `src/capi/docling_pdf.cpp` with the `docling_pdf` target's own defines and includes plus
`-fsanitize=thread -g -O1`, links it as `libdocling_pdf.dylib` with the export list and the bundled static
libraries of the existing build, and builds `test_font_init_concurrency.cpp` with `-fsanitize=thread` against it.
The bundled libraries (qpdf and the rest, loguru) are not instrumented; the claim's path (the engine constructor
and `initialise`) is in the instrumented TU.

The test: 8 threads behind a `std::barrier` each call `dpdf_parser_create(1, 1, false, …)` and release it, the first
parsers of the process; afterwards `dpdf_set_resources_dir` must be refused (the tables are loaded).

| Run | Result |
|---|---|
| tree source, `TSAN_OPTIONS=halt_on_error=1`, 10 runs | **clean**: no report, `rc=0` every time |
| **bite**: a scratch copy of `src/` with only the `lock_guard` line of `pdf_resource<PAGE_FONT>::initialise` removed (`page_font.h:386`), one run | `rc=134`: `WARNING: ThreadSanitizer: data race`, write/write of size 8 in `font_glyphs::initialise` (`glyphs.h:147`) ← `pdf_resource<PAGE_FONT>::initialise` ← `docling_threaded_base` constructor (`docling_threaded_base.h:255`) ← `dpdf_parser_create` (`docling_pdf.cpp:349`), on two of the threads |

The tree's `src/` was never edited for the bite (`diff -r` showed the one line).

## 5. Final checks (once, at the end; L40)

| Check | Result | Baseline |
|---|---|---|
| `uv run pytest tests` (whole suite) | **1292 passed / 2 failed / 15 skipped of 1309** (25.5 min); the 2 are the baseline's `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building` cases | 1292 passed / 2 failed / 15 skipped of 1309 |
| ctest, Python-on build (`/tmp/step3b1/build-py`, Release, Python, threaded, structure, memory-probe, Blend2D tests and the C API on; all targets rebuilt) | **19/19** (3b.1's 17 + `sdk_conformance`, `font_init_concurrency`) | 17/17 |
| ctest, Python-off build with the C API (`/tmp/step3b1/build-native`, the `checks.yml` configure; built with the step's new `--target` list) | **11/11** (3b.1's 9 + the two) | 9/9 |
| `uv run pre-commit run --all-files` | **green** (ruff format, ruff lint, mypy, uv-lock, locale lint) | green |

The pytest run used the in-tree module `docling_pdf/pdf_parsers.cpython-315-darwin.so` that 3b.1 left (built at
10:32 from the tree whose `src/` and `app/` are unchanged since; 3b.2 changes neither). Refreshing it from the new
build was refused by the session's permission check (it is a file in the Python package), so it was left as is.

## 6. Deviations

| # | Scoping report / brief | Built | Why |
|---|---|---|---|
| D1 | `close()` on `Page` | on every wrapper (one base template), and moved-from wrappers are closed | plan §3 rule 2 says "a wrapper"; it costs nothing in the shared base, and a moved-from `Parser` then throws `closed` instead of passing NULL. |
| D2 | `Image::pixels()` → `std::span<const std::uint8_t>` | an owning, contiguous `Column<std::uint8_t>`; `as_span()` gives the span | a bare span of `page.render(1.0).pixels()` (scoping §6.3 step 1) dangles at once; the C++ bite shows exactly that read. |
| D3 | `TextColumn`, `SpanColumn<T>` as their own classes | aliases of the one `Column<T>` template | one iterator and one owner rule; the row type is the only difference. |
| D4 | `CellKind` CHAR \| WORD \| LINE | `CellKind::char_cells`, `word_cells`, `line_cells` | `char` is a keyword; `CHAR` and `WORD` are Windows typedefs; mirrors `DPDF_TABLE_*_CELLS`. |
| D5 | no defaults for `ParserOptions` | `threads = 4`, `max_pending_results = 32`, `renderable = false` | today's Python defaults (`ThreadedPdfParserConfig`, no render config); in the spec. |
| D6 | `Source::from_file(std::string_view, …)` | `const std::string&` | the C call needs a NUL-terminated path. |
| D7 | `closed` as a conformance row | a C++-only case in the runner, not a TSV row | C has no `close()`; the C runner would have to skip it. Spec §10 says so. |
| D8 | the TSan target built "with `-fsanitize=thread`" | a scratch build script outside CMake; the ctest case runs uninstrumented as a smoke test | no sanitizer CI job exists (L48); the script needs no new option in the tree. |
| D9 | the container session runs one build | two: ASan/UBSan and plain Release | the export check belongs on the shipped (uninstrumented) library; it was run on both. |

## 7. Not verified

- Windows (L52 A1, 3c): no MSVC build of the SDK or the C ABI, no `dumpbin` export check.
- x86_64, clang ASan, macOS ASan, GCC TSan: one GCC 13 aarch64 ASan/UBSan run, one Apple clang TSan route.
- TSan covers concurrent **creation** only. Concurrent use of pages, tables and images from several threads (spec
  §1.4) and cancel/destroy are not run under TSan (cancel/destroy is 4a's exit).
- The page-error and fatal paths of the SDK (`PageResult` with an error, `Error(fatal)` from the run): no fixture
  produces them, as for C in 3b.1; they are a few lines each over the C states.
- The installed tree: the `.hpp` install line is in place, but no `cmake --install` plus an out-of-tree consumer
  was run (5c, with the CMake package).
- CI has never run (Q16): the `checks.yml` change is verified by building its exact `--target` list in the
  existing Python-off build directory, not by a fresh replay of the step.
- The sanitizer runs and the bites are not in CI or ctest (as in 3a.3).

## 8. Backlog candidates

No sanitizer finding in our code, and none introduced. Nothing was fixed in this step.

| # | Item | Class | Evidence |
|---|---|---|---|
| E1 | A sanitizer CI job (ASan/UBSan and TSan) is still missing; 3a.3 and 3b.2 proofs are local runs with scratch patches. Plan §15.1 asks for ASan/UBSan of the C ABI and TSan of the queues. | gap (pre-existing, Q16/L48) | §4; L48 (2) |
| E2 | `Column<T>::iterator` and `Run::iterator` point at the view or run object they came from, like container iterators: they must not outlive it (the data they read is retained by the view). | introduced, by design | `include/docling_pdf.hpp` |
| E3 | The arm64 container has no comma-decimal locale, so `c_consumer_comma_locale` skips on Linux (as `locale_numeric`); the Linux C-locale guard evidence comes from macOS only. | gap (pre-existing) | §3 |
