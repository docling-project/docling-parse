# Docs round: validation of the external review

Date: 2026-12-11. Review: `review/docs-round-external-review-codex.md` (13 findings, REQUEST CHANGES). Prompt:
`review/docs-round-external-review-prompt.md`. Yardstick: `readme-requirements.md`, ledger L313, L314, L317.
Every claim was checked against the code, the headers, the stubs, the spec or a run, trusting neither side.

## Summary

| # | Finding | Class | Origin | Action |
|---|---|---|---|---|
| 1 | C quick start ignores a page error | LEGITIMATE | introduced (`c573905`) | fixed in the docs |
| 2 | Native build commands fail with Visual Studio | LEGITIMATE | pre-existing (old README), carried in | fixed in the docs; B135 proposed |
| 3 | Encoded images described as the stored bytes | LEGITIMATE | introduced | fixed in the docs |
| 4 | C `check()` helper depends on argument order | LEGITIMATE-MINOR | introduced | fixed in the docs |
| 5 | Migration map misses two load-error classes | LEGITIMATE-MINOR | pre-existing, carried in | fixed in the docs |
| 6 | `dimension.rect` and `has_*` mapped wrongly | LEGITIMATE-MINOR | pre-existing, carried in | fixed in the docs |
| 7 | Fallback variables do not make renders identical | LEGITIMATE-MINOR | pre-existing claim, carried in | fixed in the docs |
| 8 | `renderable` is not always the second argument | LEGITIMATE-MINOR | introduced | fixed in the docs |
| 9 | The install does not install `run_scaling.exe` | LEGITIMATE-MINOR | introduced | fixed in the docs |
| 10 | "Everything else is quick" contradicts §1.4 | LEGITIMATE-MINOR | introduced | fixed in the docs |
| 11 | Not-final markers missing | partly LEGITIMATE-MINOR, partly OVER-CAUTIOUS | introduced | markers added where a passage states CLI behaviour, packaging facts or a version promise |
| 12 | Build-cache workaround not marked | LEGITIMATE-MINOR | introduced (the build behaviour is pre-existing) | warning box and marker added; B136 proposed |
| 13 | Tool acronyms in prose (CRB, EPEL, CI) | LEGITIMATE-MINOR | introduced | fixed in the docs |

No finding is WRONG or NOISE. No code was changed (rule 7).

## Per finding

### 1. The C quick start silently succeeds after a page fails — LEGITIMATE, introduced

Evidence: `include/docling_pdf.h:501-503`: a failed page is `DPDF_RUN_PAGE_ERROR` with status `DPDF_OK`, `*err`
set to a new error the caller releases, and the run goes on. The first C example broke out of its loop on any state
other than `DPDF_RUN_PAGE`, so a failed page ended the loop, skipped the pages after it, leaked the error and
returned 0. The other two only ran their body on `DPDF_RUN_PAGE` and returned 0 otherwise. Reproduced: the first
example on `tests/conformance/damaged_page.pdf` (page 2 is damaged) printed page 1 only, exit 0, before the fix.

Action: the loop example reports the failed page, releases the error, goes on with the other pages and returns 1
at the end; the two single-page examples report the error and exit 1. Re-run on `damaged_page.pdf`: the loop
prints `page 2 failed: Error decoding page 2 of 1: ...` and page 1, exit 1; the single-page ones on page 2 print the
same message, exit 1. On `report.pdf` the output is unchanged (checker: 15/15).

### 2. The native build commands fail with the Visual Studio generator — LEGITIMATE, pre-existing

Evidence: `CMakeLists.txt:83` sets `CMAKE_CONFIGURATION_TYPES` to `Release` only for MSVC. CMake 4.2.0's
`Source/cmGlobalVisualStudio10Generator.cxx:1235` builds with
`/p:Configuration=` + `(config.empty() ? "Debug" : config)`, so a `cmake --build` without `--config` asks for a
Debug configuration the solution does not have. The comment above `CMakeLists.txt:83` says the opposite ("so a
config-less `cmake --build` cannot fall back to a Debug build"); `local_build.py:126` always passes
`--config Release`, which is why the wheels build. Windows was not run here.

`--config Release` on a single-config generator: a small CMake project with Unix Makefiles accepted
`cmake --build b --config Release --parallel`, `cmake --install b --config Release --prefix p` and
`ctest --test-dir b -C Release` (with and without `CMAKE_BUILD_TYPE`). The project's install rules have no
`CONFIGURATIONS` restriction (`CMakeLists.txt:330-371`), so `--config Release` installs the same files.

Action: `--config Release` on every `cmake --build` and `cmake --install`, `-C Release` on the `ctest` line
(installation, usage C, C++, Rust and CLI, developer building and testing), and one sentence in the installation
page on why. The documented commands were re-run on a clean export of `HEAD` (see "Runs").

Backlog (proposed B135): a config-less `cmake --build` fails with Visual Studio, and the comment at
`CMakeLists.txt:76-83` claims it does not. Pre-existing. Fix the comment; optionally make the default work.

### 3. Encoded images described as the bytes the PDF stores — LEGITIMATE, introduced

Evidence: spec §9 format table: `JPEG` is a `/DCTDecode` stream as stored, "or corrected (re-encoded)" when needed,
"also a Flate-only image, whose defiltered samples are encoded as JPEG"; `RAW` is the defiltered samples. Reproduced
on `tests/conformance/images.pdf`: page 2 `/Im2` comes back `ImageFormat.jpeg`, `ffd8ffe0`, while the file has one
`/DCTDecode` image (page 1) and a `/FlateDecode` one; `/Im3` and `/Im5` are `raw`.

Action: `concepts/rendering.md` says which images keep their stored bytes and which are encoded again (Flate as
JPEG, with loss); `concepts/documents-and-pages.md`, `usage/python.md` and `usage/cli.md` say "encoded bytes", not
always the stored ones, and link there. The behaviour itself is the spec's (legacy parity), not a bug.

### 4. The C `check()` helper depends on argument evaluation order — LEGITIMATE-MINOR, introduced

Evidence: in `check(f(..., &err), err)` the read of `err` and the call `f` are indeterminately sequenced (C11
6.5.2.2p10); compilers that evaluate arguments right to left read the old `NULL`, and
`dpdf_error_message(NULL)` returns `""` (`src/capi/docling_pdf.cpp:1292`). Error path only, so minor.

Action: `check` takes `dpdf_error_t**` and reads `*err` inside; the 29 calls pass `&err`. Re-run: a missing file
prints `error 4: could not open file: missing.pdf`, exit 1. `usage/c.md` does not use the pattern.

### 5. The migration map omits two load-error categories — LEGITIMATE-MINOR, pre-existing

Evidence: `git show 2c1d106:docling_parse/pdf_errors.py`: `PdfLoadErrorCategory` has `PASSWORD`, `DAMAGED`,
`UNSUPPORTED`, `IO`, `UNKNOWN`; `docling_pdf/_native.pyi:284`, `:290` define `UnsupportedError` and `UnknownError`.

Action: the row lists all five classes. The page already says to catch `docling_pdf.Error` for all.

### 6. Two migration-table rows change the old meaning — LEGITIMATE-MINOR, pre-existing

Evidence: `2c1d106:docling_parse/pdf_parser.py:554-578`: `rect` is the media box when `boundary_type` is
`MEDIA_BOX`, else the crop box; `:856`, `:878`, `:884`: `has_chars`, `has_words`, `has_lines` are
`len(cells) > 0`. Probe: `offset_crop.pdf` with `page_boundary=media` gives `geometry.media` 0 0 612 792 and
`geometry.crop` 50 60 550 700; `len(page.cells(...))` works (`Table.__len__`).

Action: `dimension.rect` maps to `geometry.crop`, or `geometry.media` with `page_boundary` `media`; the flags map to
`len(page.cells(kind)) > 0`, with `MissingContentError` for a table the request switched off.

### 7. The fallback variables do not make renders identical — LEGITIMATE-MINOR, pre-existing claim

Evidence: `src/render/blend2d_font_resolver.h:349-372`: with `resolve_fonts` on, a name match among the installed
fonts is returned before any fallback; the override variables are read only for the fallback lists (`:671`, `:787`,
`:1150`). Spec §7: `resolve_fonts` off uses the fallback font.

Action: `installation.md` (system fonts) and `faq.md` say the variables choose only the substituted font, and that
the same font everywhere needs the same installed fonts too or `resolve_fonts` off. No promise of identical renders.

### 8. `renderable` is not always the second positional argument — LEGITIMATE-MINOR, introduced

Evidence: `docling_pdf/_native.pyi:2068`, `:2072`, `:2076`: second, third and fourth position.

Action: the aside is removed; the table already says these are keyword arguments.

### 9. The install does not install `run_scaling.exe` — LEGITIMATE-MINOR, introduced

Evidence: `CMakeLists.txt:347` adds `run_scaling.exe`, with no `install()` for it; the install tree of the docs
round (`prefix/bin`) holds only `docling-pdf`.

Action: `development/building.md` lists what the install holds and says the benchmark stays in the build folder.

### 10. "Everything else is quick" contradicts spec §1.4 — LEGITIMATE-MINOR, introduced

Evidence: spec §1.4: `shape_lines` and `connected_shape_bounds` walk the shapes on every call (the connected
bounds quadratic), `encoded_image` builds its bytes on every call (a JPEG encode for Flate), `document_info` builds
its whole snapshot, and the editor's open, page and write calls take time.

Action: `concepts/threads-errors-memory.md` names these calls before "the other calls are quick".

### 11. Not-final markers missing — partly LEGITIMATE-MINOR, partly OVER-CAUTIOUS, introduced

The requirement is a marker on "every passage about" the command line, packaging or versioning, so a later agent
finds what to update. Rule applied: a passage gets a marker when it states something about these topics that can
change before 1.0 (a CLI behaviour or option, an install layout, a supported Python, a version promise). A passage
that only names the command line or links to its page, or a navigation row, does not: nothing in it changes when
the topic does, and a marker there only adds noise to `grep -rn "not-final:"`.

Added (LEGITIMATE-MINOR):

| Topic | Where |
|---|---|
| `cli` | `README.md` stability note ("the command line is experimental"); `concepts/threads-errors-memory.md` (exit status = status codes); `faq.md` (`--password`; page numbers on the command line); `migration/docling-parse.md` (the `page` command's JSON names); `getting_started/installation.md` (the package installs the experimental command) |
| `packaging` | `migration/docling-parse.md` "The package" (package name, Python versions, system-library target); `development/building.md` (where the Python build puts its files; what the native install holds); `reference/c.md`, `reference/cpp.md` (where the install puts the headers) |
| `versioning` | `reference/c.md` ("the stable interface", `PROVISIONAL` after 1.0); `development/releasing.md` (how the version is chosen and written) |

Not added (OVER-CAUTIOUS): `README.md:8`, `:23`; `docs/index.md:3`, `:7`, `:36`, `:38`, `:42`;
`concepts/index.md:5`; `usage/index.md:13`; `reference/index.md:14`; `installation.md:41`, `:65` (already under the
install-tree packaging marker); `development/building.md:4`. These name the command line or link to a page that
carries its own marker.

### 12. The Python build-cache workaround lacks its markings — LEGITIMATE-MINOR, introduced

Evidence: L317 (1) requires a visible warning box and a `not-final` marker for every workaround in the docs. The
framework report ("Found on the way") describes removing `build/` as the remedy for a build that keeps the old
Python. Not reproduced here (it needs a second Python build); the writer's report is the evidence.

Action: a `!!! warning "Workaround"` box with a `not-final: packaging` marker in `development/building.md`.

Backlog (proposed B136): the Python build reuses a `build/` folder configured for another Python and builds the
module for the old one, which then does not import. Pre-existing (`local_build.py`, the CMake cache). Fix: detect
the switch (compare `Python_EXECUTABLE` in the cache) and reconfigure.

### 13. Tool acronyms in prose — LEGITIMATE-MINOR, introduced

Evidence: `installation.md:117` "CRB and EPEL"; "CI" in `development/building.md:38`, `:72` and
`development/testing.md:22`, `:29`, `:53` (the last two not named by the review).

Action: the RHEL repositories are named and explained (CodeReady Builder, Extra Packages for Enterprise Linux,
which hold the development packages); "CI" became "the automated checks". `crb` stays as the command's argument.

## Runs

- Examples: the round's checker (outside the repository) on every changed page with examples: quick start 15/15;
  README, `usage/python.md`, `cli.md`, `c.md`, `cpp.md`, `rust.md`, `migration/docling-parse.md`,
  `concepts/documents-and-pages.md`, `rendering.md`, `threads-errors-memory.md`, `installation.md`, `faq.md`,
  `development/building.md`, `testing.md`: 58/58. No output block changed.
- The three C quick-start programs on `damaged_page.pdf` and on a missing file: as in findings 1 and 4.
- The native commands as now documented, on a clean `git archive HEAD` (macOS, Unix Makefiles):
  `cmake --build build-native --config Release --parallel` and
  `cmake --install build-native --config Release --prefix <prefix>` exit 0, the install tree is the one the
  installation page lists (`bin/docling-pdf`, both headers, `lib/libdocling_pdf.dylib`, `lib/pdf_resources`), and
  `docling-pdf --version` prints `docling-pdf 0.1.0 (ABI 0)`; the testing page's three commands with
  `--config Release` and `ctest ... -C Release`: 19 of 19 tests passed.
- Site: `zensical build -f mkdocs.yml`: 3 issues, the 3 known warnings in existing pages; the new anchors
  (`rendering.md#images-in-a-page`, `#fonts`) exist; the warning box renders on the building page.

Not run: anything on Windows or Linux, so the `--config Release` behaviour on Visual Studio rests on CMake's source;
the RHEL command block.

## For the owner

- Finding 11: the marker rule above (behaviour, layout and promises, not mere mentions). If every mention should
  carry a marker, that is a small follow-up.
- B135 and B136 for the backlog.
