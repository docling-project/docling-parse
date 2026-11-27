# Step 2e.1 (RHEL 10 system-library build): implementation report

- Scope: ledger L37 (2e.1 only), L11, L12 D1/D2, Q13, L26, L34; plan §13.4, §13.5, §14 "2e".
- Base: `2f4540a` on `main`. Commits `b1ea679..55a8a0d` plus this report: `b1ea679` build (switches), `603e879` fix (qpdf 11.8: destinations, form appearances, trailer skip), `91feb08` ci (job), `dadf273` fix (outline cycles on qpdf 11), `29923a0`, `a003c2a`, `55a8a0d` ci (lock deps and fonts, one regression file per process, dynamic-symbol check). Code is final at `dadf273`; the last three change only `checks.yml`. Nothing pushed; no branch, worktree or config edit; `LEDGER.md` and `HOST-PROMPT.md` not edited.
- Verdict: **done except one open decision (§6 D1).** The per-library switches are in, the default build is unchanged, and the wheel builds against every RHEL 10 system library including qpdf 11.8.0. In the arm64 CentOS Stream 10 container the unit tests pass and the parse regression passes on every document but two (`annots_01.pdf`, `annots_02.pdf`), where qpdf 11.8 finds a link annotation that qpdf 12 drops. How to treat those two is a user decision. Along the way, builds against qpdf 11 had a memory-exhaustion bug on cyclic outlines; it is fixed (§2).

## 1. Switches and defaults

`CMakeLists.txt` declares one option per bundled library. Each is **OFF by default** (bundled), so the default build is the same as before.

| Option | Library | Floor | Found with | RHEL 10 package (CentOS Stream 10 arm64, 2026-11-27) |
|---|---|---|---|---|
| `DOCLING_PDF_SYSTEM_QPDF` | qpdf | 11.8.0 | `pkg_check_modules(libqpdf>=11.8.0)` | `qpdf-devel-11.8.0-5.el10` (CRB) |
| `DOCLING_PDF_SYSTEM_JPEG` | libjpeg-turbo | 3.0.2 | `pkg_check_modules(libjpeg>=3.0.2)` | `libjpeg-turbo-devel-3.0.2-4.el10` |
| `DOCLING_PDF_SYSTEM_OPENJPEG` | openjpeg2 | 2.5.2 | `pkg_check_modules(libopenjp2>=2.5.2)` | `openjpeg2-devel-2.5.2-5.el10` (CRB) |
| `DOCLING_PDF_SYSTEM_LCMS2` | lcms2 | 2.16 | `pkg_check_modules(lcms2>=2.16)` | `lcms2-devel-2.16-6.el10` |
| `DOCLING_PDF_SYSTEM_FREETYPE` | FreeType | 2.13.2 | `find_package(Freetype 2.13.2)` ¹ | `freetype-devel-2.13.2-8.el10` |
| `DOCLING_PDF_SYSTEM_JSON` | nlohmann_json | 3.11.3 | `find_package(nlohmann_json 3.11.3 CONFIG)` | `json-devel-3.11.3-2.el10_0` (EPEL) |
| `DOCLING_PDF_SYSTEM_UTF8CPP` | utf8cpp | 4.0.4 ² | `find_package(utf8cpp 4.0.4 CONFIG)` | `utf8cpp-devel-4.0.5-1.el10_0` (EPEL) |
| `DOCLING_PDF_SYSTEM_CXXOPTS` | cxxopts | 3.3.1 | `pkg_check_modules(cxxopts>=3.3.1)` | `cxxopts-devel-3.3.1-1.el10_4` (EPEL) |
| `DOCLING_PDF_SYSTEM_LOGURU` | loguru | 2.1.0 ² | `find_package(loguru 2.1.0 CONFIG)` | `loguru-devel-2.2.0^20230406git4adaa18-5.el10_0` (EPEL) |

¹ FindFreetype reads the release from `freetype.h`; the `.pc` file reports the libtool version (26.1.20).
² The package's CMake config file reports an older version than the package: utf8cpp 4.0.5 says 4.0.4, the loguru snapshot (the same commit as the bundled pin) says 2.1.0. The floor is what the config file reports, so RHEL 10's packages are accepted.

- **Always bundled:** Blend2D with asmjit and pdfium_jbig2. The Blend2D system branch (`find_package(blend2d)`) is deleted; the rest of `extlib_blend2d.cmake` is unchanged apart from one indent level (`git diff -w`: 1 line added, 9 removed).
- **zlib has no switch:** there is no bundled zlib. `os_opts.cmake` has always taken it from the system on every platform (RHEL 10: `zlib-ng-compat` 2.2.3). No floor was added: the macOS SDK has zlib 1.2.12 (CMake: `found version "1.2.12"`), so a RHEL-derived floor (1.3.1) would break the default build there.
- **`USE_SYSTEM_DEPS` stays, as the default of every switch** (one `option()` line). `USE_SYSTEM_DEPS=ON` turns every switch on, and any single switch can still be turned off. Kept because `local_build.py` and `scripts/benchmarking/refresh_performance_benchmarks.sh` pass it, the CI job uses it, and it is the existing name for "all system libraries". Like any `option()` default, it applies on the first configure of a build directory. The old declaration had its arguments swapped (`option(USE_SYSTEM_DEPS OFF "<text>")`); that is fixed.
- **Mixing is supported:** with bundled qpdf and system libjpeg, qpdf is built against the system library (`extlib_qpdf_v12.cmake`); this was the only cross-dependency between the bundled libraries. That combination was not built (§7).
- **`local_build.py`** forwards every `DOCLING_PDF_SYSTEM_*` environment variable as `-D<name>=<value>`, as it already does for `USE_SYSTEM_DEPS`.
- **Fixes the system branches needed:** json and utf8cpp only added a target *dependency* on the system package, so the include path came from nowhere (utf8cpp's headers sit in `/usr/include/utf8cpp`); both are now `ALIAS` targets. lcms2's `find_library` fallback, which skipped any version check, is gone; pkg-config is `REQUIRED`.
- **`CMAKE_POSITION_INDEPENDENT_CODE ON`** is now set once in `CMakeLists.txt`. It was set as a side effect of the bundled loguru branch only, so with system loguru the static Blend2D was built without `-fPIC` and the extension failed to link (`R_AARCH64_ADR_PREL_PG_HI21 against stderr`).

## 2. qpdf 11.8 changes

The code compiled against qpdf 11.8.0 unchanged; there was no API gap. qpdf 11.8 and 12.4.2 behave differently in four places that the tests found:

| Behaviour | qpdf 11.8 | Change |
|---|---|---|
| A named destination whose value is `<< /D [...] >>` | `resolveNamedDest` returns the dictionary; qpdf 12 returns `/D` | `object_json.h` (editor) and `outline.h` (parser) take `/D` of a dictionary. A no-op on qpdf 12. Fixed `test_named_targets_are_resolved_for_inspection_import_and_removal`. |
| Form field appearance (`generateAppearance`) | writes the value through a token filter on the stream, which `copyStream` drops, so flattened fields came out empty; qpdf 12 replaces the stream data | `form_ops.h`, under `#if QPDF_MAJOR_VERSION < 12`: the generated appearance is copied into a new stream with the filtered data. Fixed 4 form tests (`test_flatten_form_into_page_content`, `test_created_fields_render_and_flatten`, `test_combo_uses_export_value_and_displays_label`, `test_form_flatten_generates_missing_prefilled_appearance_and_retains_square`). |
| An outline with a `/Next` cycle below the top level | `QPDFOutlineDocumentHelper`'s constructor follows it forever and grows until the process is killed (15 GB, OOM in the container). qpdf 12 added loop detection after 11.9.1 | New `src/parse/qpdf/outline_helper.h`: `make_outline_helper(qpdf)`, used at all 8 places that construct the helper (parser outline, editor outline, navigation, annotations, catalog). Under `#if QPDF_MAJOR_VERSION < 12` it cuts each `/Next` that leads back into its own sibling list while qpdf reads the outline (where qpdf 12 stops the list) and restores it afterwards (RAII). Fixes `test_regression_parse.py::test_outline_survives_malformed_entries` on qpdf 11. New test `test_unit_pdf_editor_navigation.py::test_cyclic_outline_is_read_and_left_unchanged`: the editor reads that outline and the written file still has the cycle. **This was a denial-of-service on any build against qpdf < 12**: one crafted PDF exhausted memory. |
| Recovery of a file cut before its trailer | `unable to find trailer dictionary while recovering damaged file`; qpdf 12 rebuilds the trailer | No code change. The 12 `test_unit_damaged_pages.py` cases skip with "qpdf < 12 does not recover a file without a trailer" when `load` raises exactly that message. On qpdf 12 they run as before. |

Not changed (open, §6 D1): `annots_01.pdf` and `annots_02.pdf` reference their link annotation as object 200001 in a 100 KB / 257 KB file whose trailer says `/Size 17` / `/Size 15`. qpdf 12 ignores object ids above file size / 3 ("impossibly large object id", added after 11.9.1), so the bundled build reports 0 hyperlinks, which is the groundtruth. qpdf 11.8 resolves the object and the parser reports the link (`https://riverpublishers.com`) that the page shows.

## 3. Container verification (CentOS Stream 10, arm64)

- Route (§13.5): Rancher Desktop, `docker run --platform linux/arm64 quay.io/centos/centos:stream10` (image architecture `arm64`, `uname -m` `aarch64`, CentOS Stream 10 "Coughlan"), CRB and EPEL 10 enabled. Toolchain: gcc-c++ 14.4.1, cmake 3.31.8, system python3 3.12.16. Every package of §13.4 at the expected version (table in §1; zlib-ng-compat-devel 2.2.3-3).
- Container `d2e1-sys`. The source went in as `git archive` of a `git stash create` snapshot of the tree under test. The pinned corpus (`.hf_revision` = `HF_DATASET_REVISION`) was mounted read-only from the Mac (`-v tests/data:/data:ro`). The container was committed once to a local arm64 image to add that mount. Container and image are removed (§3.4).
- Fonts installed for the renderer-based unit tests: dejavu, liberation, urw-base35, google-noto-sans, google-noto-sans-cjk (`DOCLING_PDF_CJK_FALLBACK_FONT=/usr/share/fonts/google-noto-sans-cjk-fonts/NotoSansCJK-Regular.ttc`); `glibc-langpack-de` for the locale tests. Test dependencies: `uv export --frozen --all-extras --no-emit-project` from `uv.lock`, installed with pip into a fresh venv.
- Tests run **out of tree**: a copy of the checkout without its `docling_pdf/` package, so `import docling_pdf` resolves to the installed wheel (`.../site-packages/docling_pdf/__init__.py`).

### 3.1 System libraries (`USE_SYSTEM_DEPS=ON`)

`USE_SYSTEM_DEPS=ON BUILD_THREADS=8 pip wheel -v --no-build-isolation --no-deps -w dist .`, then `pip install dist/*.whl`. `CMakeCache.txt` has all nine `DOCLING_PDF_SYSTEM_*:BOOL=ON`; `externals/` holds no file; the only fetched sources are Blend2D and asmjit (`build/_deps`).

| Check | Result |
|---|---|
| `pytest -n 8 tests/test_unit_*.py` | **1159 passed, 26 skipped, 0 failed**. Skips: the 12 `test_unit_damaged_pages.py` cases (qpdf < 12, §2) and the 14 the platform skips anyway (9 docling-core `clip_bbox`, 3 ACL cases for macOS / `setfacl` / Windows, 1 Arabic fallback face, 1 MinGW TLS) |
| `pytest tests/test_regression_threaded_parse.py` | 14 passed, **1 failed**: `annots_01.pdf` and `annots_02.pdf` page 1, `len(true_hyperlinks)==len(pred_hyperlinks) => 0 == 1` (§6 D1); every other page PASS. Peak RSS 14.5 GB, 184 s |
| `pytest tests/test_regression_parse.py` | 18 passed, 1 skipped (as on macOS: no annotations groundtruth in the pinned dataset), **1 failed**: the same two documents, char/word/line. Peak RSS 2.0 GB, 767 s |

Before the outline fix (`dadf273`), `test_outline_survives_malformed_entries` grew to 15.4 GB and was killed (rc 137, `oom_kill` in the container's cgroup); the first full-file run with `-n 8` lost two xdist workers the same way. Before the form and destination fixes, the unit run had 40 failures: 16 that need `cryptography` for AES and 7 font-dependent cases (environment, gone once `uv.lock`'s dependencies and the fonts were installed), the 12 trailer cases, and the 5 qpdf cases of §2.

`ldd` on the installed `pdf_parsers.cpython-312-aarch64-linux-gnu.so` (system and toolchain lines only):

```
libqpdf.so.29 => /lib64/libqpdf.so.29
libjpeg.so.62 => /lib64/libjpeg.so.62
libopenjp2.so.7 => /lib64/libopenjp2.so.7
liblcms2.so.2 => /lib64/liblcms2.so.2
libloguru.so.2 => /lib64/libloguru.so.2
libfreetype.so.6 => /lib64/libfreetype.so.6
libz.so.1 => /lib64/libz.so.1
libresolv.so.2, libstdc++.so.6, libm.so.6, libc.so.6, libgcc_s.so.1, ld-linux-aarch64.so.1
(+ FreeType's and qpdf's own dependencies: libbz2, libpng16, libharfbuzz, libbrotlidec, libgnutls, ...)
```

Nothing is bundled: the wheel holds one shared object (the extension module). Dynamic symbols of the module: 0 defined / 250 undefined `QPDF*` (the 2 defined are `typeinfo for QPDFExc` and its name, emitted for the `catch`), and 0 defined `jpeg_*`, `opj_*`, `cmsCreate*`, `FT_Init_FreeType`, `loguru`, `inflate`. json, utf8cpp and cxxopts are header-only; they were not fetched and `externals/include` is empty, so their headers came from `/usr/include`.

### 3.2 Bundled (no switch set)

`BUILD_THREADS=8 pip wheel -v --no-build-isolation --no-deps -w dist .` with no switch in the environment, same container, same out-of-tree test run.

- `CMakeCache.txt`: `USE_SYSTEM_DEPS` and all nine `DOCLING_PDF_SYSTEM_*` are `OFF`. `externals/lib` holds the bundled `libqpdf.a` (12.4.2), `libjpeg.a`, `libopenjp2.a`, `liblcms2.a`, `libfreetype.a` (plus the `.so` files qpdf's and libjpeg-turbo's own builds install, which are not linked).
- `ldd` on the module: only `libz.so.1`, `libresolv`, `libstdc++`, `libm`, `libc`, `libgcc_s`, `ld-linux-aarch64`.
- Unit tests **1171 passed, 14 skipped** (the 12 damaged-file cases run and pass with qpdf 12). `test_regression_threaded_parse.py` **15 passed** (14.6 GB). `test_regression_parse.py` **19 passed, 1 skipped** (1.9 GB). So `annots_01/02` pass on Linux with the bundled qpdf: the difference is qpdf's, not the platform's.
- The CI job's bundling check is discriminating: `nm -D --defined-only -C` finds 92 `QPDF::` symbols in this module and 0 in the system one. (The first version of the check used the static symbol table, which the wheel build strips: 0 in both. Fixed in `55a8a0d`.)

### 3.3 The CI job, replayed

`/tmp/step2e1/ci-in/ci-job.sh` is generated from `checks.yml` at `55a8a0d`: every `run:` step of `rhel10-system-deps`, verbatim and with its `env:`, each under `bash -e`; `actions/checkout` is replaced by `git archive HEAD`, and the corpus is mounted read-only at `tests/data` (the job would download it). It ran in a fresh `quay.io/centos/centos:stream10` arm64 container (`d2e1-ci`, inputs copied in with `docker cp`).

| Step | Result |
|---|---|
| Install the system libraries | ok |
| Build and install the wheel (`USE_SYSTEM_DEPS=ON`, `BUILD_THREADS` default 4, `uv.lock` deps) | ok; `CMakeCache.txt` all nine switches `ON`, `externals/include` empty; the compile line's system include dirs are `/usr/include/{freetype2,loguru,openjpeg-2.5,utf8cpp,python3.12}` (json and qpdf from `/usr/include` itself) |
| Check that the system libraries are linked | ok: all seven libraries in `ldd` from `/lib64`, no `QPDF::` dynamic symbol defined |
| Unit tests | **1159 passed, 26 skipped** (21.8 s, one process) |
| Threaded parse regression | **1 failed, 14 passed** (181 s): only `annots_01.pdf` and `annots_02.pdf` page 1 fail, so the step stops here, as it would in CI. `test_regression_parse.py` therefore did not run in the replay; §3.1 has its result on the same code |

So the job is correct as far as it goes and fails exactly on §6 D1.

### 3.4 Clean-up

`d2e1-sys` and its committed image `d2e1-base:local` were removed after §3.2 (`docker rm -f`, `docker rmi`); `d2e1-ci` was removed after §3.3. `docker ps -a` is empty; the only images are the ones that were there before (`quay.io/centos/centos:stream10` was already pulled).

## 4. CI job

`checks.yml` job `rhel10-system-deps` (runs on `ubuntu-24.04` in `container: quay.io/centos/centos:stream10`, so it is x86_64 there): enable CRB and EPEL, install the toolchain, the system libraries, the fonts and the German locale; check out; build the wheel with `USE_SYSTEM_DEPS=ON` and install it with the `uv.lock` test dependencies; delete the in-tree `docling_pdf/` so the tests use the wheel; check with `ldd` that libqpdf, libjpeg, libopenjp2, liblcms2, libfreetype, libz and libloguru are linked and with `nm` that no `QPDF::` symbol is defined in the module; run `tests/test_unit_*.py`, then the two parse regressions, one file per process and without `-n 2` (the threaded one alone peaks at 14.3 GB RSS on macOS and 14.5 GB in the container; GitHub's Linux runners have 16 GB). It downloads the corpus like the other jobs (`pytest_sessionstart`). It has not run on GitHub (no push, Q16/L34); §3.3 replays it locally on arm64. As committed it fails on `annots_01/02` until D1 is decided.

## 5. macOS (bundled, default)

Same host and commands as the 2d reports: macOS 27.0 arm64, Apple clang, CPython 3.15 from `uv.lock`, bundled dependencies. `/tmp/step2e1/check2.sh` (the 2d `check.sh`): `rm -rf build externals docling_pdf/*.so *.egg-info && BUILD_THREADS=14 uv sync --frozen --all-extras --reinstall-package docling-pdf`; a fresh CMake build with the threaded, structure, memory-probe and Blend2D tests and `ctest --no-tests=error`; `pytest tests/ -n 8 --dist loadfile`; `pre-commit run --all-files`. `native2.sh`: `git archive` of the tree, no Python on `PATH`, `-DDOCLING_PDF_BUILD_PYTHON=OFF` with Python/pybind11 discovery disabled.

| Check | Baseline | Final code (`dadf273`) |
|---|---|---|
| clean build | ok | ok |
| ctest (normal) | 13/13 | **13/13** |
| pytest | 1290 / 2 / 15 | **1291 passed, 2 failed, 15 skipped** (578 s); the `SKIPPED`/`FAILED` lines are identical to 2d's (`diff` empty), the 2 failures are the known `test_unit_performance_report` cases; +1 is the new outline test |
| pre-commit | green | **green** |
| `build-native` (Python off) | 5/5 | **5/5**, 0 libpython links |

The same checks on the tree before the outline fix (`91feb08` content) gave 13/13, 1290 / 2 / 15 (identical lines), green, 5/5. Peak RSS on macOS (bundled, `/usr/bin/time -l`): `test_regression_threaded_parse.py` 14.3 GB (15 passed), `test_regression_parse.py` 3.2 GB (19 passed, 1 skipped).

## 6. Decisions for the user

- **D1: `annots_01.pdf` / `annots_02.pdf` on qpdf < 12.** Options: (a) [recommended] accept the qpdf 11.8 result as a known difference of the system-library build: the parse regressions tolerate a hyperlink count of 1 for exactly these two documents when the module links qpdf < 12. That needs the qpdf version in Python, e.g. a read-only `qpdf_version` in the extension module (`QPDF::QPDFVersion()`), which is new API surface; (b) make the parser drop annotation objects whose id exceeds file size / 3, as qpdf 12 does, so both builds agree with the groundtruth; this copies a qpdf heuristic into the parser and drops a link a viewer shows; (c) leave the two failures and do not gate the CI job on them. Nothing was implemented.

## 7. Deviations, open items, not verified

- Deviation: the parse regression ran in the container with one pytest process per file, not `-n 2`: the threaded regression alone needs 14.5 GB of the VM's 16 GB.
- Deviation: test-only skip for the 12 damaged-file cases on qpdf < 12 (§2), not a code change.
- Observation, not changed: the **bundled** Linux module exports the bundled libraries' symbols (`nm -D --defined-only`: 754 `QPDF*`, 87 `jpeg_*`, 231 `opj_*`, 31 `cmsCreate*`, 123 `loguru`), although §13.2 says they stay hidden. This predates 2e.1 and belongs to the bundled-build artifact checks (5c).
- The render regression was not run (§13.4: its byte comparison is not a gate for this build).
- Not verified: x86_64 (native only via CI, Q16); the CI job itself (no push); mixed switches other than all on and all off (e.g. bundled qpdf with system libjpeg); UBI 10 / RHEL 10 proper; the C++ tests (ctest) against system libraries.

## 8. Logs

`/tmp/step2e1/` on the Mac: `inside-sys.sh`, `inside-test.sh`, `inside-parse.sh`, `inside-bundled.sh`, `ci-job.sh`, `run-sys*.log`, `test-sys*.log`, `test-bundled.log`, `parse-sys.log`, `mac/`, `mac2/`.

## 9. Fix-up: known qpdf 11 difference (L38, option d)

Commits `64dd37c` (the exception and the CI variable) and `a9537d6` (the exact URIs: the first commit expected `https://riverpublishers.com` for both documents, and the strict check failed it in the container, see below). Test-only; no API or parser change.

- `tests/test_regression_parse.py`: `verify_SegmentedPdfPage`, used by both parse regressions, calls `_expected_qpdf11_hyperlinks`. Only when `DOCLING_PDF_TEST_SYSTEM_QPDF=11` **and** the page belongs to `annots_01.pdf` or `annots_02.pdf` (`QPDF11_EXTRA_HYPERLINK`), it asserts that the parser found exactly one hyperlink more than the groundtruth, with the expected URI (`https://riverpublishers.com/`, `http://laurainthekitchen.com/`; the model normalizes a bare host with a trailing `/`), and then compares the rest against the groundtruth as usual. Any other outcome fails, like `xfail(strict=True)` scoped to those two documents. Every other document and every other field stay gated. The comment gives the reason (qpdf 11.8 keeps object 200001, which qpdf 12 drops as an "impossibly large object id").
- `checks.yml`, job `rhel10-system-deps`, test step: `DOCLING_PDF_TEST_SYSTEM_QPDF: "11"`.

Verification:

| Run | Result |
|---|---|
| Fresh arm64 `quay.io/centos/centos:stream10` container `d2e1-fix`, the CI job replayed at `64dd37c` (as §3.3) | install, build (all switches `ON`), link check ok; unit **1159 passed, 26 skipped**; threaded regression failed on the two documents with `expected the known qpdf 11 difference (one extra hyperlink https://riverpublishers.com), got ['https://riverpublishers.com/']` (and `http://laurainthekitchen.com/` for `annots_02`): the strict check caught my wrong expectation |
| Same container, `a9537d6` test file, `DOCLING_PDF_TEST_SYSTEM_QPDF=11` | `test_regression_threaded_parse.py` **15 passed**; `test_regression_parse.py` **19 passed, 1 skipped** |
| Same container, variable unset | threaded regression **fails**, only `annots_01/02`: `0 == 1` |
| macOS bundled (qpdf 12), variable unset | threaded **15 passed**, parse **19 passed, 1 skipped**: unchanged, the two documents pass normally |
| macOS bundled, `DOCLING_PDF_TEST_SYSTEM_QPDF=11` (difference absent) | threaded **fails**, only `annots_01/02`: `expected the known qpdf 11 difference (...), got []` |

`pre-commit` on the changed files: green. `d2e1-fix` removed; `docker ps -a` empty. Logs: `/tmp/step2e1/fix/`. Not verified: x86_64 and the job on GitHub (Q16).
