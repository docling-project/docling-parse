# Step 5d part 1: scoping (read-only)

Read-only scoping of 5d part 1 (L355). Base: `docling-pdf` at `f5cd37f` (L354's row: the parallel dataset
`regression-dataset-for-docling-pdf` is deleted). The packaging gate ran in the same checkout at the same time, so
nothing was built, run or installed; every fact below is from the tree, the ledger, the reports and read-only git.
Claims marked "to confirm" need one small run by the writing agent.

Next free numbers when this was written (`HOST-PROMPT.md`): L356, Q174, B154. The question and backlog numbers
below are proposals; the host re-reads the free numbers before each row.

---

## 1. 4.1: cleanup after the dataset publication (L347, L354)

### Facts

- **The dataset builder** `scripts/tools/build_docling_pdf_dataset.py` (221 lines). Its own `SOURCE_REVISION`
  `f6556eca` (`:51`), refuses any other source. It imports `tests.groundtruth_io`, `tests.groundtruth_page`,
  `tests.constants.HF_DATASET_REPO_ID`, `tests.regression_page_selection` (`:44-48`).
  References outside `docs/plans/`: `tests/README.md:137-148` (how the format-2 revision was built, the command,
  "the script then exits 1"), `tests/data_utils.py:13-14` (comment). No CI, `pyproject.toml`, `mkdocs.yml` or docs
  page names it.
- **The reference converter** is the old-format part of `tests/groundtruth_page.py`: `ConversionError` (`:100-105`),
  `_axis_box` (`:215`), `order_annotation_boxes` (`:229`), `_absent_string` (`:249`), `convert_page` (`:259-365`),
  and the docstring paragraphs on the conversion and file names (`:20-37`). Callers: only the builder (`:144-149`)
  and `tests/test_unit_groundtruth_page.py`. In that test file the converter is also the **fixture**: `_record()`
  (`:73-74`) is `convert_page(_old_page())[0]`, and about 15 comparator tests build their records from it.
  Converter-only tests: `test_convert_round_trip` (`:80`, its write/load half tests `write_page_record` too),
  `REFUSALS` and `test_convert_refuses` (`:124-176`), `test_convert_lists_every_problem` (`:178`),
  `test_order_annotation_boxes` (`:358-381`). Audit 5 §4 already listed the converter tests as "dead after
  publication".
- **Stays** (not converter): `record_from_page` (`:128`, the `--update-groundtruth` writer), `write_page_record`,
  `load_page_record`, `export_textlines`, `verify_*`, `QPDF11_EXTRA_HYPERLINK`; `tests/groundtruth_io.py` (format
  agnostic); `scripts/tools/update_regression_dataset.py` (the contributor workflow that copies local references
  into a dataset clone: it matches `<doc>.page_no_<n>.*` names and does not depend on the builder or the old format).
  The manifest check in `tests/data_utils.py:58-76` reads only `manifest.json`'s `refused` and `not_at_revision`
  lists, which stay in the published revision; `tests/test_unit_missing_reference.py:54` tests that check. Keep both.
- **pydantic** is not converter-only. `normalize_uri` (`tests/groundtruth_page.py:108-118`, `from pydantic import
  AnyUrl` at `:47`) runs in the **comparator** (`verify_hyperlinks` `:586`, the qpdf 11 exception `:612`) and in the
  **writer** (`record_from_page` `:201`). The stored references hold the normalised form (docling-core's
  `PdfHyperlink.uri` validator: e.g. `https://example.com` becomes `https://example.com/`,
  `test_unit_groundtruth_page.py:303`), docling-pdf reports the raw form. So dropping pydantic needs either a
  stdlib copy of pydantic's URL normalisation (pydantic-core follows the WHATWG URL rules: lower-case scheme and
  host, `/` path for special schemes, percent-encoding, IDNA) proven over the corpus, or a new dataset revision with
  raw URIs (a reference change, owner's under L139). L141 (owner) and L166 H1 say **pydantic stays a test-only
  dependency**; the plan's 4.1 line ("then the converter, the dataset builder and the test-only pydantic go",
  `standalone-multilanguage-bindings.md:149-150`) and L355 say it goes. That conflict is the owner's (Q174 below).
- pydantic in the build: `pyproject.toml:75-76` (dev group, with its L141 comment); `uv.lock:2266` and its three
  dependencies (`pydantic-core`, `annotated-types`, `typing-inspection`), needed by nothing else in the lock.
  `tests/test_unit_pdf_editor.py:2599-2606` asserts the library imports no pydantic (stays either way).

### What removal needs

| Item | Reason it goes | Change | Check (L40) |
|---|---|---|---|
| `scripts/tools/build_docling_pdf_dataset.py` | It built the one format-2 revision `26e7646` from `f6556eca`; it refuses any other source, so it can never run again on new data. Git history keeps it. | Delete; drop `tests/README.md:137-148` down to one sentence ("built from `f6556eca`, see the dataset card"); fix the `tests/data_utils.py:13-14` comment | `ruff`/`mypy` through pre-commit at the end |
| Converter in `tests/groundtruth_page.py` | Its only input, the old `.py.json.gz` files, left the pinned revision (L354). | Delete the five functions and the docstring's conversion paragraphs | the unit file below |
| Converter tests | They test the deleted code. | Delete the four tests; replace `_record()` by a literal format-2 record. The literal is the current `convert_page(_old_page())[0]`, printed once before the deletion, so every comparator test keeps its input byte for byte | `uv run pytest tests/test_unit_groundtruth_page.py tests/test_unit_missing_reference.py -q` |
| pydantic | Only if the owner overrides L141 (Q174) | stdlib normaliser, `pyproject.toml`, `uv lock` | the unit table plus `tests/test_regression_parse.py` over the corpus (the only proof that the stored URIs still match) |

Nothing else depends on the builder: `--update-groundtruth` writes format 2 through `record_from_page`, and
`tests/README.md` "Updating Groundtruth" names no builder.

## 2. 4.3: licence notices in the wheel and the sdist (Q155)

### What ships now

- **Native install and release archives** (packaging W2, `CMakeLists.txt:385-412`, only when
  `DOCLING_PDF_BUILD_PYTHON` is OFF): `share/doc/docling-pdf/LICENSE`, `licenses.md`, and
  `licenses/<library>/` for qpdf (with `NOTICE.md`), Blend2D, AsmJit, FreeType (FTL, GPLv2), libjpeg-turbo (with
  `README.ijg`), OpenJPEG, Little CMS, utf8proc, UTF8-CPP, nlohmann/json, loguru, cxxopts. `install_consumers`
  checks `LICENSE` and `licenses.md` (`tests/install/check_install.cmake:21`).
- **Wheels:** only `LICENSE` (setuptools' default `license-files` patterns with `license = "MIT"`,
  `pyproject.toml:5`; no `license-files` key). The licence install rules are inside `if(NOT
  DOCLING_PDF_BUILD_PYTHON)`, so a wheel carries **no** bundled library's licence and not `docs/licenses.md`.
- **sdist** (`MANIFEST.in`): `LICENSE`, `docs/licenses.md`, `src/` (with the PDFium JBIG2 copy) and
  `docling_pdf/pdf_resources/` (with `cmap-resources/LICENSE.md`). The other libraries are not in the sdist (cloned
  at build time), so it needs none of their files.
- **Source release** (`cmake/source_release.cmake`): `LICENSE`, `docs/licenses.md`, the vendor archives with their
  own licence files.

### What the licences require, and the gaps

- Binary redistribution with a copy of the licence text: qpdf (Apache-2.0, with its `NOTICE`), BSD-2/3
  (OpenJPEG, libjpeg-turbo's BSD part, nanobind, the Adobe CMaps, PDFium), MIT (Little CMS, utf8proc, nlohmann/json,
  cxxopts, robin_map); FreeType's FTL wants the credit line in the documentation; the IJG licence wants "based in
  part on the work of the Independent JPEG Group" in the documentation; utf8proc's Unicode data licence wants its
  notice. zlib, BSL-1.0 (UTF8-CPP, for binaries) and the Unlicense need nothing. So **every wheel misses required
  notices** (pre-existing: docling-parse 7.x wheels carried the same libraries and only `LICENSE`). This is release
  blocking for 0.1.0 (it is 4.3 itself).
- **PDFium JBIG2** (`src/third_party/pdfium_jbig2`, 80 files from upstream #252): every file says "governed by a
  BSD-style license that can be found in the LICENSE file"; there is none. PDFium's `LICENSE` is BSD-3-Clause
  ("Copyright 2014 The PDFium Authors"); the vendored revision is not recorded.
- **Font metrics** (`docling_pdf/pdf_resources/fonts`, 269 files), per the `Notice` line of each file:
  - `standard/` (14, Adobe core 14): "Copyright … Adobe Systems Incorporated. All Rights Reserved." Adobe's
    published terms for these files (its `MustRead.html`) allow use, copying and distribution provided the notices
    are kept and **the AFM files are not distributed without that file**; the tree has no such file (to confirm
    against Adobe's published package).
  - `custom/TeX/` (143): "Copyright (c) … American Mathematical Society …, with Reserved Font Name …": the AMS fonts
    are under the SIL Open Font License 1.1, which wants the licence text with every copy; the tree has none.
  - `custom/Microsoft/` (25 read by the library, plus `duplicates/` 19 and `undefined/` 10 that
    `src/parse/pdf_resources/page_font/base_fonts.h:203` never lists): Monotype and Microsoft "All Rights Reserved"
    notices with no grant; four Silkscreen files carry a personal contact line instead of a licence.
  - `custom/AdvPSSym/` (2) and `custom/_unloaded/pdf2svg-misc/` (56 `.xml`, never read): no notice.
  All are pre-existing upstream data that every docling-parse wheel shipped.

### Proposal

1. Add PDFium's `LICENSE` as `src/third_party/pdfium_jbig2/LICENSE` (from pdfium.googlesource.com), install it with
   the existing `dpdf_install_license(pdfium-jbig2 "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/pdfium_jbig2"
   LICENSE)`, drop the "no license file yet" clause of `docs/licenses.md`.
2. Fonts per the owner's answer to Q155 (below): add Adobe's permission file and the OFL text next to the files they
   cover, list them in `docs/licenses.md`'s "Bundled data" table.
3. Wheels: reuse the same `dpdf_install_license` calls in the Python build with the destination
   `docling_pdf/licenses/<library>/` (plus `LICENSE` and `licenses.md`), add `licenses/*/*` and `licenses.md` to
   `[tool.setuptools.package-data]` (`pyproject.toml:110`), git-ignore `docling_pdf/licenses/`. `license-files`
   cannot pick them up: setuptools reads it at metadata time, before `build_py` runs the CMake build.
   Check: one macOS wheel build and `unzip -l` (the qpdf `NOTICE.md`, FreeType, PDFium present); CI's wheel jobs
   then build all ten.
4. Check for 1 and 2: `ctest -R install_consumers` on macOS, with `check_install.cmake` also asserting the PDFium
   file.

## 3. 4.4: final checks (installed layout, clean sdist, clean-prefix clients)

### Already proven (packaging step)

- Installed layout and clean-prefix C and C++ clients: ctests `cli_install`, `cli_installed_text`
  (`DOCLING_PDF_RESOURCES=` empty), `cli_installed_override`, `install_consumers` (C through pkg-config, C++ through
  `find_package(DoclingPdf)`, soname or install name, licence files; `CMakeLists.txt:533-568`). They run in CI's
  native job (Linux x86-64, `checks.yml:93-102`), on macOS (W2, the gate), CentOS Stream 10 `lib64` (W2), and in
  `windows-vm` (only the C++ consumer there: no pkg-config, `review/packaging-local-routes.md` run with ctest 19
  passed).
- CLI with no resource override from every artifact: the wheel test step (`pyproject.toml` `[tool.cibuildwheel]`,
  all ten wheels in CI), the release archives (`.github/scripts/check_release_archive.sh`, offline container on
  Linux), the offline source release (`source_release` job).
- CI at `98b516d` green except DCO (L351).

### Left

- **Rust against an installed prefix.** CI's Rust step links the build tree (`checks.yml:104-113`,
  `DOCLING_PDF_LIB_DIR=build-native`) and both Rust test files set the asset folder themselves
  (`rust/docling-pdf/tests/conformance.rs:92-107`, `threads.rs:25-35`). Proposal: one local run, `cargo test` with
  `DOCLING_PDF_LIB_DIR=<prefix>/lib` of a macOS install (the tests still set the assets; the claim is that the
  installed library links and loads), plus the docs' Rust quick start built against that prefix with no
  `DOCLING_PDF_RESOURCES` (the no-override claim). No new CI step. §14's "vendored builds" have no 0.1.0 artifact
  (crates are `publish = false`, Q150 (3)).
- **Clean sdist (B13): still true, and wider.** `MANIFEST.in:15` `recursive-include docling_pdf *.so *.pyd *.dll`
  packs local binaries; `include-package-data` plus the package-data list (`pyproject.toml:105-113`: `*.dylib`,
  `docling-pdf`, `docling-pdf.exe`) likely pack the rest, and `recursive-include tests *` packs `__pycache__`. This
  checkout has `docling_pdf/_native.abi3t.so`, `libdocling_pdf.dylib`, `docling-pdf` and five `__pycache__`
  folders that a local `uv build --sdist` would take (to confirm by listing). CI's sdist comes from a fresh
  checkout, so the published sdist is clean today; the bug is local only (pre-existing). Fix: drop `MANIFEST.in:15`,
  add `global-exclude *.so *.pyd *.dll *.dylib *.pyc` and `prune` of `__pycache__`, exclude the two CLI names.
  Check: in a scratch copy with the binaries present, `uv build` (sdist, then a wheel from it) and list both: no
  binary in the sdist, every binary in the wheel. CI's `build_sdist` job repeats it on Linux.
- **The installed layout against the docs:** the gate (in progress, `review/packaging-gate.md`) is the place; read
  its result before planning anything more here.
- Minor (introduced, W2): `check_install.cmake:56` only prints a status line when pkg-config is missing, so the C
  consumer silently did not run in `windows-vm`. Backlog **B154**.

## 4. 4.6: leak checks, a fuzz smoke run, and L291's CLI batch run

### What exists

- No sanitizer option, preset or CI job; no fuzz target (`LLVMFuzzerTestOneInput` nowhere); no `CMakePresets.json`;
  `docs/development/` says nothing on sanitizers. Blend2D's own `BLEND2D_SANITIZE` is commented out
  (`cmake/extlib_blend2d.cmake:36`).
- Recorded routes from earlier steps: **address + undefined-behaviour checks** in an arm64 Ubuntu 24.04 container
  (`review/step3a3-implementation-report.md` §route: GCC 13, `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined
  -fno-omit-frame-pointer -g"`, Python off), always with `detect_leaks=0` (audit 5 §3.1: leaks were never
  checked); **data-race checks** on macOS with Apple clang `-fsanitize=thread -g -O1` over scratch builds
  (`CMakeLists.txt:509,517`: `run_lifecycle` and `font_init_concurrency` are the earlier race proofs); the CLI's
  writer pool (`cli_writer`) ran 100 times under each (`review/cli-implementation-report.md:409-452`), but never a
  real batch command.
- `tests/cpp/test_run_lifecycle.cpp` is the open/run/cancel/close cycle driver: `run_lifecycle <conformance dir>
  <asset dir> [iterations] [case]` (cancel with empty and full queues, destroy with blocked producers, eager-render
  workers, editor pages after their editor is gone).
- The audit's open growth (audit 5 §3.4): about 41 KiB per load on the eager-render path and 69 KiB per editor
  open/page/rotate/write cycle, measured in Python; leaks or caches never told apart.
- Tools here: macOS has `leaks` but Apple clang has no leak checker on arm64 and no fuzzer runtime (no Homebrew
  LLVM installed). Linux arm64 containers have both (LeakSanitizer with the address check; libFuzzer with clang).

### Minimal plan (one agent, after the packaging gate, on a quiet machine)

1. **Leaks:** arm64 Ubuntu container, the no-Python CMake build with address + undefined checks, run with
   `ASAN_OPTIONS=detect_leaks=1`: `ctest` once, and `run_lifecycle` at about 200 iterations. Then repeat the audit's
   two growth loops once (eager render; editor cycle) in that build: a reported leak is a leak, a growth with no
   report is a cache (one line each in the report).
2. **CLI batch (L291 (3)):** the same build, and a macOS data-race build, each running one batch command over the
   conformance folder, e.g. `docling-pdf text tests/conformance --recursive -o <tmp>` and one `render` batch at two
   threads, so the writer pool and the second parser both run.
3. **Fuzz smoke:** one libFuzzer target on the C ABI (`dpdf_source_from_bytes` → parser load → every page with
   every table and a small render; and `dpdf_editor_open` → page 1 → write to bytes), seeded with
   `tests/conformance/*.pdf`, with the address + undefined checks, 30 minutes each, memory and time caps set. Where
   the harness lives is Q177.
4. **Report** in `review/step5d1-checks-report.md`: each finding with the input, the stack, and introduced /
   pre-existing / upstream. Per L42 only critical ones are fixed now (Q178).

## 5. 4.7: `AGENTS.md` and the migration notes

- **`AGENTS.md` does not exist** (nor a tracked `CLAUDE.md`; the local `.claude/CLAUDE.md` is excluded through
  `.git/info/exclude` and must stay out). Audit 5 §4 proposes about 60 lines: (1) the layers: core → C ABI (the
  only boundary) → header-only C++ SDK → nanobind Python, Rust on the C ABI, 1-based pages except
  `compat.pypdf`; (2) one way per operation, validate once at the C ABI, no copies at the boundary; (3) untrusted
  input: limit declared numbers before allocating or looping, each guard with a hostile fixture, a typed error
  instead of a crash; (4) tests: corpus references are the oracle, never regenerated or edited to pass, every fix
  with a test that fails without it; (5) commands: the no-Python CMake build and `ctest`, the conformance runners,
  `cargo test` (stable and 1.75), `pytest` (unit vs regression naming, `tests/README.md`), `pre-commit`, and the
  sanitizer and fuzz recipe of item 4; (6) plain short sentences, DCO sign-off, stage named files only, no local
  paths or private data in tracked files. Not in it: L42 (ends with the port). Write it last in the part, so (5)
  names the real commands.
- **Migration notes: done** by the docs round (L313 (3), L322): `docs/migration/docling-parse.md` (298 lines,
  Python only by L313) covers the package, imports, dropped dependencies, Python floor, environment variables,
  locale, log level, the parser, the editor, errors, side-by-side examples (run as written) and the
  `SegmentedPdfPage` name table, which `tests/test_unit_cli.py:519` keeps in step with the CLI. Left: nothing in
  part 1; its two `not-final` markers (`:8`, `:14`) are rechecked at publication (part 2). 7.x's developer
  programs `parse.exe`, `render.exe` (never installed) are not mentioned; by L313 (3) that is right.

## 6. The README rewrite (L209, L313, L291 (4))

Against the plan's list (`standalone-multilanguage-bindings.md:158-161`), with L313 superseding parts of it:

| Item | State |
|---|---|
| What docling-pdf is, key features | done (`README.md:8-26`) |
| Install | `pip install` plus a link to the installation guide for C, C++, Rust (done; the PyPI line works only after publication, part 2) |
| Examples | Python, C++, Rust, the CLI marked experimental (done); C only in the docs (L313 (1) supersedes the plan's C snippet) |
| Spec link, migration link, stability, licence, citation, LF AI & Data | done |

Left for part 1: only the repository links (item 9) and the PyPI metadata the project page shows with the README:
`pyproject.toml:4` "Simple package to extract text with coordinates from programmatic PDFs" (upstream's, stale:
no parse, render or edit), `:11` "Development Status :: 5 - Production/Stable" for a 0.x with an unfrozen ABI, and
the same old sentence in `docling_pdf/__init__.py:1`. Pre-existing; small; Q181 below. Several docs `not-final:
packaging` markers say "recheck with the packaging step" (`docs/usage/c.md:8`, `docs/usage/cpp.md:9`,
`docs/reference/c.md:4`, `docs/reference/cpp.md:3`, `docs/development/building.md:18`); their texts are still true
until the release archives are published, so they move to part 2's publication pass, with "There are no prebuilt C
packages yet" (`docs/usage/c.md:10`). L313 (12)'s evidence follow-up (benchmark links, the filled comparison) is not
in L355's list (Q182).

## 7. 4.9's ABI baseline dump as a record (L290)

- Exists: `check_exports` (`tests/c/check_exports.cmake`, ctest) checks that only `dpdf_*` is exported, by prefix,
  not against a list; the linker lists `src/capi/docling_pdf.map` and `.exp` are prefix globs. The header has
  **207** public `DPDF_API` functions and 39 `PROVISIONAL` markers; the spec says "The ABI baseline dump (4.9)
  holds all 206 public functions with their class and fails only on a change to a core or shim item"
  (`docs/api/spec.md:308-309`): the count is stale (introduced by a later addition; minor) and "fails" describes a
  check that L290 made a record for 0.x.
- Tools: macOS has `nm` only; no `abidw`, `abidiff` or `abi-dumper`. The arm64 Ubuntu container can install
  `abigail-tools` (`abidw`), which records functions, types and struct layouts from a `-g` build, and whose output
  `abidiff` compares at 1.0.0.
- Proposal: `docs/api/abi/` (outside the docs site nav) holding `docling_pdf-0.1.abi` (`abidw --headers-dir include`
  of `libdocling_pdf.so.0.1`, Linux arm64, `-g -O2`) and `exports-0.1.txt` (the sorted `dpdf_*` names from `nm` on
  macOS and Linux, each marked provisional or not from the header), plus three lines in
  `docs/development/releasing.md` on how to remake them. Fix the spec sentence: 207, "a record during 0.x; the
  check comes with the 1.0.0 freeze". No new test. If part 2's upstream port touches `include/docling_pdf.h`, the
  record is remade at the tag (part 2).

## 8. The open owner questions

- **Q150 (distribution).** Answered by L288: (1) the offline source release and (2) GitHub release archives, both
  done by packaging (W3b); (4)–(6) later. Open: (3) crates.io. Facts: both crates are `publish = false`
  (`rust/Cargo.toml:11`); `docling-pdf-sys` needs `DOCLING_PDF_LIB_DIR` (`rust/docling-pdf-sys/build.rs`); the
  install tree now has `docling-pdf.pc`. Recommendation: no crates.io in 0.1.0; Rust users point
  `DOCLING_PDF_LIB_DIR` at a release archive's `lib/`; a later 0.x reads pkg-config first and publishes the crates.
  Q150 closes for 0.1.0.
- **Q156 (docs tools in every `uv sync`).** `pyproject.toml:102` `default-groups = "all"`, as Docling. Recommendation:
  keep.
- **Q157 (docs example checker).** The docs round's checker still exists in a scratch folder under `/tmp` (7.7 KB,
  from 2026-12-11; a reboot may clear it); it hard-codes that scratch folder and a Rust toolchain path in the home
  folder. Recommendation: add it as `scripts/check_docs_examples.py` with those paths taken from arguments or the
  environment, run by hand, not in CI; run it once over the README and the migration guide after part 1's edits.
  Copy it out of `/tmp` before the machine restarts, whatever the answer.
- **Q158 (`__all__`).** `docling_pdf/__init__.py` has `_NATIVE_EXPORTS` and `_LAZY_EXPORTS` but no `__all__`.
  Recommendation: `__all__ = [*_NATIVE_EXPORTS, *_LAZY_EXPORTS]` and one unit test that every name resolves; the
  reference page stays as written (mkdocstrings lists names by hand either way).
- **Q159 (error lines for blank glyphs).** Unchanged: `src/parse/pdf_resources/page_font.h:856`, `:897`, `:908`,
  `:1196` log at ERROR; on `case_14.pdf` all 9 are blank glyphs that become correct spaces. L324 kept it open ("no
  quality fixes now"). Recommendation: do it now as one small commit (the four calls to WARNING, one ERROR where a
  visible glyph becomes U+FFFD after the blank-glyph check, `src/parse/pdf_states/text.h:745`), since every 0.1.0
  user sees these lines at the default level; check: `case_14.pdf` prints no error line, and a built PDF with a
  visible unmapped glyph still prints one. Otherwise backlog.

## 9. Repository URLs (L353, L305)

| Name used | Places |
|---|---|
| `docling-pdf` (works only after the rename) | `pyproject.toml:38-39` (`[project.urls]`), `rust/Cargo.toml:10`, `CONTRIBUTING.md` (6 links), `.github/SECURITY.md:33`, `docs/api/schemas/pdf-dictionary.v1.schema.json:3` (`$id`, raw.githubusercontent) |
| `docling-parse` (redirects after the rename) | `README.md` (11 links, marker `:4`), `mkdocs.yml:4-5,130` (`repo_name`, `repo_url`, social link; marker `:3`), `docs/development/index.md:6,30,37` (the clone command), `docs/development/testing.md:4`, `docs/development/benchmarking.md:8`, `docs/development/releasing.md:3`, `docs/licenses.md:3`, `docs/editing.md:126`, `docs/performance_benchmarks.md:139`, `docs/quality_benchmarks.md:81`, `cmake/docling-pdf.pc.in:9` (`URL:`) |
| Historical issue and PR references (keep) | `src/parse/pdf_resources/page_font.h:3109,3151`, four `tests/test_unit_*.py`, `app/run_scaling.cpp:14`, `CHANGELOG.md`, `#513` mentions |

The CLI's help and `--version` name no repository. Options: (a) **docling-pdf everywhere now**: one name; every
published artifact (PyPI page, crates later, docs site, tag) comes after the rename; links in the merged `main` 404
only between the merge and the rename. (b) docling-parse until the rename, then a sweep: after the merge that sweep
is a pull request to `main` during the lock window. (c) Mixed, as now. Recommendation: (a), keeping the historical
issue and PR references, and the `#513` mentions. Not touched: the Hugging Face dataset name
(`regression-dataset-for-docling-parse`, L354).

---

## 10. Proposed split (one writing agent at a time; small checkpoint commits)

Order A → B → C → D. Full suite and `uv run pre-commit run --all-files` once at the end of the part, then the
external review. Each agent runs only the checks named (L40).

| Agent | Commits | Files | Checks | Needs first |
|---|---|---|---|---|
| **A: test and packaging hygiene** | (1) the converter and the builder go (literal fixture first) | `scripts/tools/build_docling_pdf_dataset.py` (deleted), `tests/groundtruth_page.py`, `tests/test_unit_groundtruth_page.py`, `tests/README.md`, `tests/data_utils.py`; with Q174 "replace": `pyproject.toml`, `uv.lock` | the two unit files; with "replace" also `tests/test_regression_parse.py` | Q174 |
| | (2) clean sdist (B13) | `MANIFEST.in` | `uv build` in a scratch copy with binaries, list sdist and wheel | — |
| | (3) `__all__` | `docling_pdf/__init__.py`, one unit test | that test | Q158 |
| **B: licences** | (1) PDFium licence, font notices, `docs/licenses.md`, the install check | `src/third_party/pdfium_jbig2/LICENSE`, files under `docling_pdf/pdf_resources/fonts/`, `CMakeLists.txt`, `tests/install/check_install.cmake`, `docs/licenses.md` | `ctest -R 'cli_install\|install_consumers'` on macOS | Q155 |
| | (2) licence files in the wheels | `CMakeLists.txt`, `pyproject.toml`, `.gitignore`, `MANIFEST.in` if needed | one macOS wheel, `unzip -l` | — |
| **C: code answers, ABI record, release checks** (heavy; after the packaging gate) | (1) the blank-glyph log level | `src/parse/pdf_resources/page_font.h`, `src/parse/pdf_states/text.h`, one unit test | that test, `case_14.pdf` once | Q159 |
| | (2) the ABI record | `docs/api/abi/*`, `docs/api/spec.md:308-309`, `docs/development/releasing.md` | none beyond making it | — |
| | (3) fuzz target, sanitizer and fuzz recipe; the runs of item 4 and Rust against an installed prefix; report | `tests/fuzz/` and a CMake switch (if Q177 yes), `docs/development/testing.md`, `review/step5d1-checks-report.md` | the runs themselves | Q177, Q178 |
| **D: docs** | (1) `AGENTS.md` | `AGENTS.md` | none | — |
| | (2) repository links and PyPI metadata | the files of item 9, `pyproject.toml:4,11`, `docling_pdf/__init__.py:1` | `mkdocs` build warnings via the docs job's command; pre-commit | Q179, Q181 |
| | (3) the docs example checker, run once over README and migration guide | `scripts/check_docs_examples.py` | its run | Q157 |

Findings of C (3) that the owner rules critical go to a short fix agent before D.

## 11. Owner questions (batched)

- **Q174 (pydantic).** The tests still need pydantic to compare link addresses: the stored references hold the
  address in pydantic's tidied form, and docling-pdf gives the raw one. Your answer in L141 kept pydantic as a test
  tool; the plan's line says it goes. Keep it as a test tool (recommended: no risk, never shipped), or replace it
  with our own tidying code, checked over the whole corpus?
- **Q155 (bundled file licences; open since 2026-12-11).** (a) Add PDFium's licence file to the JBIG2 code: yes
  (recommended; required). (b) Add Adobe's permission file for the 14 standard font metric files (its terms say the
  files may not be shipped without it): recommended. (c) Add the Open Font License text for the 143 AMS metric files:
  recommended. (d) 54 Microsoft and Monotype metric files say "All Rights Reserved" with no grant; 29 of them, and
  56 other files, are never read by the library. Keep all as docling-parse shipped them, delete only the 85
  never-read files, or get a legal check before 0.1.0? Recommended: a legal check for the read files before
  publication; delete the 85 never-read files now.
- **Q177 (fuzz target).** Commit the small fuzz program for the C interface behind an off-by-default build switch,
  so later runs repeat it (recommended), or run it once from a scratch folder?
- **Q178 (findings of the leak, race and fuzz runs).** Recommended: fix now any use of freed memory, out-of-bounds
  write, data race or real leak; send hangs, out-of-memory on hostile files and caches that do not shrink to the
  backlog. Agree?
- **Q150 (Rust on crates.io).** Recommended: not in 0.1.0; Rust users link the library from a release archive;
  publish the crates in a later 0.x. This closes Q150 for 0.1.0.
- **Q156.** Keep the docs tools in every `uv sync`, as Docling does (recommended)?
- **Q157.** Add the docs example checker to `scripts/`, run by hand (recommended)?
- **Q158.** Add `__all__` to `docling_pdf` (recommended)?
- **Q159.** Lower the blank-glyph error lines now, keeping one error when a visible character is lost (recommended),
  or after 0.1.0?
- **Q179 (repository name in links).** Name docling-pdf in every link now, keeping old issue links (recommended), or
  keep docling-parse until the rename?
- **Q181 (PyPI summary and status).** Use "Parse PDFs, render pages to images and edit PDFs, from Python, C, C++ and
  Rust." (the docs site's line) and "Development Status :: 4 - Beta" (recommended), instead of upstream's
  "Simple package …" and "5 - Production/Stable"?
- **Q182 (two report-only items not in part 1's list).** The plan's §14 also names the Python-vs-C++ throughput
  investigation (L46, report only), and L313 (12) the evidence for the README's feature claims. Recommended: both
  after 0.1.0, as backlog items.

(Q175, Q176, Q180 are left free on purpose: the wheel licence files and the ABI record format are host decisions,
recorded with the rows.)

## 12. 5d part 2 (listed, not planned)

Lock of new pull requests (owner); a last upstream port if upstream moved (and remake the ABI record if the header
changes); the merge of #513 into docling-parse `main` with the DCO decision (Q165); the rename (L353); the PyPI
project-limit request (L332); the `v0.1.0` tag by hand; the 0.1.0 changelog and release notes (the release tool
would list some 920 commits); the publication (PyPI, GitHub release with archives and `SHA256SUMS`); the docs site
deploy and `site_url` (L314 (1)); the publication pass over the `not-final: packaging` markers (PyPI badges and
"not on PyPI yet" in `README.md:3,30`, `docs/getting_started/installation.md:5,11`, "no prebuilt C packages" in
`docs/usage/c.md:10`); L291 (1)'s artifact checks on the final platform list.

## 13. Bugs seen

| Bug | Class | Proposal |
|---|---|---|
| Wheels carry no bundled licence notices | pre-existing | fix now (4.3, agent B) |
| No PDFium licence file; Adobe and AMS font terms not shipped | pre-existing (upstream data) | fix now with Q155 |
| Local sdist packs binaries and `__pycache__` (B13, wider than recorded) | pre-existing | fix now (4.4, agent A) |
| Spec says 206 public functions; the header has 207 | introduced, docs only | fix with the ABI record |
| PyPI summary and status stale | pre-existing | Q181 |
| `check_install.cmake` skips the C consumer without pkg-config with only a status line | introduced (W2), minor | **B154** |
| The dataset's `manifest.json` goes stale after a contributor's reference update (the update tool does not rewrite it; the tests read only its error lists) | introduced (L354 design), minor | **B155** |

Not checked: nothing was built or run (the packaging gate held the machine); the sdist contents, Adobe's exact
terms and the Rust run against a prefix are marked "to confirm".
