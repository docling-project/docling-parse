# Packaging step: implementation report

## W1

Two commits on `docling-pdf`: `dcf2bee` (the CI fixes of scoping §1.1) and the B124–B128 commit with this report.
Builds and probes are in `/tmp/packaging/w1/`.

### Commit 1, `dcf2bee`: CI fixes

| Item | Change | Proof |
|---|---|---|
| macOS 14 wheels (`app/docling_pdf_cli.cpp`) | `number_list` no longer calls `std::from_chars` for a `double` (Apple's libc++: macOS 26 and newer). The token is scanned in from_chars' decimal syntax `-?(d+.?d*\|.d+)([eE][+-]?d+)?`, then converted by an `std::istringstream` with `std::locale::classic()`; the whole token must be read. | Built with `CMAKE_OSX_DEPLOYMENT_TARGET=14.0` (the binary's `minos` is 14.0). `tests/test_unit_cli.py` passed, ctest `cli_*` 3 of 3. A side-by-side probe of the old and the new parse on 46 inputs under `de_DE.UTF-8`, see below. |
| RHEL 10 (`cmake/extlib_utf8proc.cmake`, B101) | `pkg_check_modules` without a version; the 2.7 minimum is read from `UTF8PROC_VERSION_MAJOR`/`MINOR` in `utf8proc.h`. | arm64 CentOS Stream 10 container (`utf8proc-devel-2.7.0-9.el10`, `.pc` says 2.5.0): a small CMake project including the file passes the check (header 2.7), links and runs; HEAD's file fails there; a header edited to 2.6 stops with the new message. Only this file's check, not the full configure. Container removed. |
| `run-checks`, replay test | `test_analysis_replay_raises_refused_options_and_keeps_load_failures` reads `tests/conformance/slice.pdf` instead of the dataset's `font_01.pdf`; the asserts are unchanged. | 18 of 18 in `tests/test_unit_performance_runtime.py`. |
| `checks.yml` | The native step builds the default targets (`cmake --build build-native --parallel 4`), so the `cli_*` ctests have their executables; `fail-fast: false` for `run-checks`. | A local no-Python build like the step (`/tmp/packaging/w1/build-native`, macOS, no deployment target): all targets build, ctest 19 of 19 (with commit 2, under `-j8`). |

**The parse difference.** The probe agrees with `from_chars` on every input except `inf`, `infinity`, `nan` (any
case) and subnormal values (below about 2.2e-308, e.g. `4.9e-324`): these were read and are now "not a number"
(status 20). Every number option already refused `inf` and `nan` (the library's finite checks, the cutoff's
[0, 1]), so only their message changes. A subnormal was accepted where an option takes 0 or more
(`--min-visible-clip-extent`, `--min-stroke-width`, a crop coordinate); now refused. Hex, a leading space or `+`, a
bare `.`, `1e` and `1e+` are refused as before. Four of these cases are new rows of `test_syntax_errors`.

### `slice.tsv:394` (the rotated page's pixel): not changed, for the owner

Row: `slice.pdf pixel 2 - crop=690:530:760:560 12 21`, expected `14 14 14 255` ± 2. The pixel is the top edge of the
rotated "R" of the non-embedded Helvetica, so its value is the substitute face's coverage.

| Where | docling-pdf | 7.28.0 (PyPI) |
|---|---|---|
| macOS (the resolver takes `/System/Library/Fonts/Helvetica.ttc`) | 14 14 14 255 | 14 14 14 255 (same pixel of the scale-1 page) |
| Ubuntu noble arm64 container, CI's font packages (the CI wheel of run 49238446283, py3.12 aarch64) | 0 0 0 255 | 0 0 0 255 |
| the same container with macOS's Arial added and Liberation, FreeFont and URW hidden (as Windows' `arial.ttf`) | 0 0 0 255 | equal to docling-pdf |

CI x86-64 gives 0 0 0 255. In each environment docling-pdf's crop equals 7.28.0's scale-1 page pixel for pixel over
the crop, so this is the font, not a regression.

After L335 (move the probe), I searched all 2,100 pixels of the crop under the three faces. **No inked pixel agrees
within 4 across the three** (macOS and Linux agree only at (14,26), 26 and 24, which Arial gives 67). Pixels white
under all three faces exist inside the glyph's box, the R's counter: (16,24) is the middle of a white 2 × 3 block
under every face, with ink at x 14 and x 17. The proposed row is
`slice.pdf pixel 2 - crop=690:530:760:560 16 24 255 255 255 255 2`. The edit was blocked by the session's
permission check (a reference-row change), so it is **not in commit 2**; the host or the owner applies it. Note: a
white pixel passes whether or not the word is drawn, so the row would then prove only that the rotated crop renders
(row 393 still checks its size); no single pixel can prove the word's ink under every substitute at this scale.

### Commit 2: B124–B128

- **B124** `CMakeLists.txt`: `RESOURCE_LOCK dpdf-write-row` on `c_consumer`, `c_consumer_comma_locale`,
  `sdk_conformance`. Under `ctest -j8` the three ran one after another; 19 of 19 passed.
- **B125** `app/docling_pdf_cli.cpp` `batch_inputs`: in the `--recursive` walk, a directory that cannot be opened
  (not a link) is reported as `docling-pdf: io: cannot read the folder: <reason> (<path>)`, its recursion is
  disabled, and the walk goes on. A folder argument that cannot be read still stops the batch. The exit status is the
  first skipped sub-folder's, else the first failed file's (help text and `docs/usage/cli.md` say so). Test
  `test_batch_unreadable_sub_folder_skipped` (`chmod 0`, skips as root or off POSIX).
- **B126** `page --help`'s map now has `char_cells, word_cells -> char_cells, word_cells` as its own line (was a
  parenthesis), so its old names line up with the table in `docs/migration/docling-parse.md` (the README has no copy;
  the guide holds it). Test `test_page_help_names_match_migration_table` compares the old names row by row (19 rows)
  and the "new" row's fields. A one-line comment at `split_append`'s value-option set says an optional-value option
  would need its own rule.
- **B127** (Q163) `src/engine/docling_editor.h`: `writer.setDeterministicID(true)` in the unencrypted branch;
  encrypted output keeps qpdf's clock-based `/ID` (qpdf refuses the two together). Test
  `test_unencrypted_output_is_reproducible` (two edits 1.1 s apart give the same bytes). **No expected value
  changes:** every row and test that hashes written files drops the trailer `/ID` first (`tests/conformance`
  `digest`/`write_path` rows in the Python, C, comma-locale C and C++ runners, `tests/test_unit_cli.py`'s `digest`,
  `tests/test_regression_locale_safety.py`'s `/ID` regex), and the `/ID` keeps its length. The parser's internal
  one-page copy (`document.h`) is not editor output and is unchanged.
- **B128** `src/parse/pdf_decoders/document.h`: for the password category the load error is qpdf's
  `getMessageDetail()` ("invalid password"), not `what()` with "parsing of 1 from bytesio: "; the other categories
  keep `what()`. The log line keeps `what()`. Tests: the old text was only in `docs/usage/cli.md`'s example (updated);
  `tests/test_unit_load_failure_reason.py` now asserts the message equals `invalid password`.

### Commands and results (commit 2's tree)

- Builds: `/tmp/packaging/w1/build` (Release, Python on, C API and threaded tests, `CMAKE_OSX_DEPLOYMENT_TARGET=14.0`;
  `sdk_conformance` does not compile there, see the backlog item) and `/tmp/packaging/w1/build-native` (the CI native
  step's configure). Package copy `/tmp/packaging/w1/pkg` (`pkg.sh`, as in earlier steps); the in-tree
  `docling_pdf/` was not touched.
- pytest with `DOCLING_PDF_RESOURCES`, `PYTHONPATH=/tmp/packaging/w1/pkg`, `--import-mode=append`,
  `DOCLING_PDF_CLI=/tmp/packaging/w1/build/docling-pdf`: `tests/test_unit_cli.py` 178 passed;
  `test_unit_python_editor.py`, `test_unit_load_failure_reason.py`, `test_unit_native_editor.py`,
  `test_unit_pdf_editor*.py` 227 passed; `test_unit_native_conformance.py` and `test_regression_locale_safety.py`
  1305 passed, 26 skipped.
- ctest in `build-native`, `-j8`: 19 of 19. Rust (`cargo test`, stable, against `build-native`): 30 passed.
- `uv run pre-commit run --files <changed files>`: passed (ruff reformatted two test files once).

### Proposed backlog items (L42)

- `tests/cpp/test_sdk_conformance.cpp:85` also calls `std::from_chars` for a `double`, so the C++ runner does not
  compile for a macOS target below 26 (seen at 14.0). The wheels do not build it; a native macOS release build with
  tests would.

### Hand-over to W2

- HEAD is commit 2; nothing pushed by W1. Row 394 waits for the host or the owner (above).
- `build-native` is a ready no-Python configure for the install-tree work (`cmake --install` runs in ctest's
  `cli_install`).
- Build tests at macOS 14.0 only without `sdk_conformance` until the backlog item is fixed.
