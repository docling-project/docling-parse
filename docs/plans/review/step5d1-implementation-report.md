# Step 5d part 1: implementation report

## Agent B: licences

Plan item 4.3 with the owner's answers to Q155 (L356 (5)), scoping `review/step5d1-scoping.md` §2. Base `253284a`.

### Commits

1. `build: PDFium's licence beside the JBIG2 code, the OFL beside the AMS font metrics (Q155)`:
   `src/third_party/pdfium_jbig2/LICENSE`, `docling_pdf/pdf_resources/fonts/custom/TeX-OFL.txt`, one
   `dpdf_install_license(pdfium-jbig2 …)` line in `CMakeLists.txt`, `tests/install/check_install.cmake` (checks both
   new files), `docs/licenses.md`.
2. `build: the wheels carry the licence files of the bundled libraries (4.3)`: `CMakeLists.txt` (the licence
   install rules run in the wheel build too; nanobind and robin_map), `pyproject.toml` (package-data),
   `.gitignore`, `MANIFEST.in` (`prune docling_pdf/licenses`), `docs/licenses.md`, this report.

### Where each text comes from

- **PDFium** (`src/third_party/pdfium_jbig2/LICENSE`): `https://pdfium.googlesource.com/pdfium/+/refs/heads/main/LICENSE?format=TEXT`
  (base64), fetched 2026-12-14, decoded, unmodified; SHA-256
  `1fe9dea718fbd75cf149adaf4d8a22a4335604d964ddb76d1b45383dec8668c9`. The file is PDFium's BSD 3-Clause text
  ("Copyright 2014 The PDFium Authors") followed by the full Apache License 2.0 text, as PDFium ships it. The
  vendored revision is not recorded (scoping §2), so the file is today's `main`; the newest vendored file says
  "Copyright 2025".
- **AMS fonts** (`docling_pdf/pdf_resources/fonts/custom/TeX-OFL.txt`): AMSFonts' own `OFL.txt` from CTAN
  (`https://mirrors.ctan.org/fonts/amsfonts/doc/OFL.txt`), fetched 2026-12-14, unmodified; SHA-256
  `aa783fdd47e92743bafe79277ac4067d20339344dc5b64a09c2d0f869b2999dc`. It is the AMS copyright line, the Reserved Font
  Names and the SIL Open Font License 1.1. Its 143 Reserved Font Names are exactly the 143 files of `custom/TeX/`.
- **nanobind** (wheel only): its `LICENSE` from the pip package's `nanobind-*.dist-info/licenses/`, found beside
  `NB_DIR`; the build stops if it is missing.
- **robin_map** (wheel only): nanobind's copy has no licence file, so the build writes the MIT notice from the first
  comment of `ext/robin_map/include/tsl/robin_map.h` to `licenses/robin_map/LICENSE`.

### What each licence requires, and where its text now ships

| Licence | Requires | Install tree | Wheel | sdist |
|---|---|---|---|---|
| PDFium (BSD 3-Clause) | the notice in the documentation of binaries | `share/doc/docling-pdf/licenses/pdfium-jbig2/LICENSE` | `docling_pdf/licenses/pdfium-jbig2/LICENSE` | `src/third_party/pdfium_jbig2/LICENSE` |
| SIL OFL 1.1 (AMS metrics) | the copyright notice and the licence with every copy | `share/docling-pdf/pdf_resources/fonts/custom/TeX-OFL.txt` | `docling_pdf/pdf_resources/fonts/custom/TeX-OFL.txt` | same path |
| The other bundled libraries (qpdf with `NOTICE.md`, Blend2D, AsmJit, FreeType, libjpeg-turbo with `README.ijg`, OpenJPEG, Little CMS, utf8proc, UTF8-CPP, nlohmann/json, loguru, cxxopts) | their licence text with binaries (FTL and IJG also a credit line, in `licenses.md`) | `share/doc/docling-pdf/licenses/<library>/` (unchanged) | `docling_pdf/licenses/<library>/` (new) | not needed: their sources are not in the sdist, the build fetches them |
| nanobind (BSD 3-Clause), robin_map (MIT) | the notice with binaries | not linked | `docling_pdf/licenses/nanobind/`, `…/robin_map/` (new) | not in the sdist |
| docling-pdf (MIT), `licenses.md` | — | `share/doc/docling-pdf/` (unchanged) | `docling_pdf/licenses/` (new) and `LICENSE` in the metadata as before | top level and `docs/` (unchanged) |

Adobe's permission file for the 14 standard metric files is not added (the owner's answer). Every font file is kept
as it was; nothing is deleted.

### Deviations

- **The OFL text sits beside `custom/TeX/`, not inside it.** `base_fonts::initialise`
  (`src/parse/pdf_resources/page_font/base_fonts.h:223`) reads every regular file of `custom/TeX/` as a font
  metric file, so a text file there would be loaded as a font (the AppleDouble `._*.afm` failure of the packaging
  report is the same mechanism). `fonts/custom/` itself is not listed; `cli_installed_text` passes with the file
  installed.
- **nanobind and robin_map** are added to the wheels: they are compiled into `_native` and their licences ask for
  the notice; the scoping's list (§2) names them, its proposal did not.
- **`MANIFEST.in`**: `prune docling_pdf/licenses`. An in-tree build (`uv sync`, `uv build`) writes
  `docling_pdf/licenses/`, and package-data would otherwise put those build outputs into a later sdist (seen in the
  first sdist check). The other build outputs (`*.so`, the CLI) still go in: B13, agent A's.

### Checks (macOS arm64, a detached worktree at `253284a` in `/tmp/step5d1-b/`)

- Commit 1: `cmake -S wt -B native -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_THREADED_TESTS=ON`, build,
  `ctest -R 'cli_install|install_consumers'`: 4 of 4 passed (`cli_install`, `cli_installed_text`,
  `cli_installed_override`, `install_consumers`); the prefix holds `licenses/pdfium-jbig2/LICENSE` and
  `pdf_resources/fonts/custom/TeX-OFL.txt`.
- Commit 2: the same build folder rebuilt, the same ctests 4 of 4; `share/doc/docling-pdf` holds the same 19 files.
- Commit 2: `uv build --wheel` (CPython 3.15, `cp312-abi3-macosx_27_0_arm64`); `unzip -l`: `docling_pdf/licenses/`
  with `LICENSE`, `licenses.md` and 19 library files (asmjit, blend2d, cxxopts, freetype ×3, lcms2, libjpeg-turbo
  ×2, loguru, nanobind, nlohmann-json, openjpeg, pdfium-jbig2, qpdf ×2, robin_map, utf8proc, utfcpp), plus
  `pdf_resources/cmap-resources/LICENSE.md`, `pdf_resources/fonts/custom/TeX-OFL.txt` and the metadata's `LICENSE`.
  The robin_map file reads as the plain MIT text.
- Commit 2: `uv build --sdist`; `tar tzf`: `LICENSE`, `docs/licenses.md`, `src/third_party/pdfium_jbig2/LICENSE`,
  `docling_pdf/pdf_resources/cmap-resources/LICENSE.md`, `docling_pdf/pdf_resources/fonts/custom/TeX-OFL.txt`; no
  `docling_pdf/licenses/` (before the `prune` line it had them).
- `pre-commit run --files` on the changed files: passed.
- Not run: the Linux and Windows wheels (CI after the host's push); a wheel built from the sdist.

### Open points

- The vendored PDFium revision is still unrecorded; `build/build_config.h` and `build/buildflag.h` are "Copyright
  The Chromium Authors" and point to Chromium's `LICENSE` (also BSD 3-Clause), which is not added. Proposed backlog
  (pre-existing, upstream #252): record the PDFium revision in `src/third_party/pdfium_jbig2/` and decide whether
  Chromium's licence file is added for those two headers.
- The Windows wheels' `MSVCP140.dll` and zlib-ng need no licence file (the Visual C++ redistributable terms, the zlib
  License); not changed.
- `docs/licenses.md`'s PDFium row still says "BSD-style (the PDFium license)"; PDFium's file now also carries the
  Apache License 2.0 text. Left as is; the vendored files name only the BSD-style licence.

## Agent A: test and packaging cleanup

Plan item 4.1 with the owner's answers Q174 and Q158 (L356 (4), (8)), and B13; scoping §1, §3, §8. Base `15ffccc`;
worked in the checkout while the test audit edits other test files there (none of theirs touched).

### Commits

1. `5ef3dc4` `test: the reference converter, the dataset builder and pydantic go (4.1, Q174)` (points 1 and 2 in one
   commit, both rewrite `tests/groundtruth_page.py`): `scripts/tools/build_docling_pdf_dataset.py` (deleted),
   `tests/groundtruth_page.py`, `tests/test_unit_groundtruth_page.py`, `tests/README.md`, `tests/data_utils.py`,
   `pyproject.toml`, `uv.lock`.
2. `55ca7d0` `build: a local sdist leaves out built binaries and Python caches (B13)`: `MANIFEST.in`.
3. `__all__`: `docling_pdf/__init__.py`, `tests/test_unit_public_names.py` (new), this section.

### Deletions and their reasons

- **`scripts/tools/build_docling_pdf_dataset.py`**: it built the one format-2 revision `26e7646` from `f6556eca` and
  refuses any other source, so it can never run again. `tests/README.md` keeps one sentence ("converted once from the
  dataset at `f6556eca`, see the dataset card"); the `tests/data_utils.py` comment says the same.
- **The converter in `tests/groundtruth_page.py`** (`ConversionError`, `_axis_box`, `order_annotation_boxes`,
  `_absent_string`, `convert_page`, and the tables only it read: `OLD_KEYS`, `RGBA_DEFAULT`, `TEXT_DIRECTION`,
  `CELL_FIELDS`; the docstring's conversion paragraphs): its only input, the old `.py.json.gz` files, left the pinned
  revision (L354). No other caller (the builder was the only one).
- **Converter tests** (22 of the unit file's 92: `test_convert_round_trip`, 19 `test_convert_refuses` cases,
  `test_convert_lists_every_problem`, `test_order_annotation_boxes`) and their old-format fixture (`_rect`, `_cell`,
  `_old_page`, `_set`, `REFUSALS`): they test the deleted code. The write/load half of the round trip stays as
  `test_write_load_round_trip` (rounding and uri normalisation on write).
- **The fixture:** `_record()` was `convert_page(_old_page())[0]`; it is now a literal record. Checked before the
  deletion: the literal equals the old converter's output (`==` and the sorted JSON dump, the old files taken from
  `HEAD` into a scratch folder).
- **pydantic** (dev group, `uv.lock` with `pydantic-core`, `annotated-types`, `typing-inspection`, which nothing else
  needed): replaced by the tests' own `normalize_uri` (Q174).

### The link-address tidying (Q174)

`normalize_uri` follows the WHATWG URL rules pydantic-core applies, as far as link addresses need them: strip C0
controls and spaces at the ends and tabs and newlines inside; lower-case the scheme; for http, https, ws, wss, ftp:
skip the slashes, lower-case the host, drop the default port and leading zeros of the port, `/` for an empty path,
`\` as `/`, dot segments, and the path, query and fragment percent-encode sets; for other schemes (mailto,
javascript, tel) an opaque path with only controls and non-ASCII encoded. Where pydantic refuses an address (no
scheme, empty host, a forbidden host character, a bad port) the string stays as it is, as before. What it does not
model raises `ValueError` (a `shortcut:` note in the docstring): user names, IPv6, non-ASCII or percent-encoded
hosts, numeric hosts that are not a plain dotted quad, `file:` and non-special `scheme://` addresses. None is in the
dataset.

**Equality check** (one-off scripts in `/tmp/step5d1-a/`, not committed; pydantic 2.14.1 still installed):
`collect_uris.py` reads every `hyperlinks.uri` of the 1,076 records in `tests/data` (revision `26e7646`);
`collect_raw.py` parses the same pages with the native module (`keep_glyphs=True`) and keeps the raw addresses
docling-pdf reports, which is what the comparator normalises; `equality_check.py` compares `str(AnyUrl(u))` (the
string where it raises) with `normalize_uri(u)` for each:

```text
PYTHONPATH=$PWD uv run --no-sync python /tmp/step5d1-a/equality_check.py stored.json raw.json probes.json
stored.json: 982 addresses, 317 distinct
raw.json: 982 addresses, 317 distinct
probes.json: 56 addresses, 56 distinct
checked 2020 addresses; 0 differences
```

The dataset's 1,964 addresses (325 distinct over both lists: http 164, https 148, mailto 11, 2 with no scheme) differ from pydantic's form
in 0 cases. pydantic changes 8 distinct ones: a `/` before a query or for an empty path, a space in the path to `%20`,
a NUL at the end of a mailto address dropped; these three are new rows of
`test_comparator_normalises_the_predicted_uri`. The 56 hand-written probes (the encode sets, ports, dot segments,
backslashes, case, controls, mailto, refused addresses) also match; 25 of them, with pydantic's results as the
expected values, are `test_normalize_uri`, and 4 refusals `test_normalize_uri_refuses_what_it_does_not_model`. One
later probe, `http://300.1.1.1/`, is refused by `normalize_uri` and kept by pydantic: a refusal, not a different
answer.

### The sdist (B13)

`MANIFEST.in`: the `recursive-include docling_pdf *.so *.pyd *.dll` line goes; `global-exclude *.so *.pyd *.dll
*.dylib *.py[cod] .DS_Store` and `exclude docling_pdf/docling-pdf docling_pdf/docling-pdf.exe` (the package-data
list still names these for the wheel, so the exclusions must come from `MANIFEST.in`).

- Before (`uv build --sdist` from the checkout, with `_native.abi3t.so`, `libdocling_pdf.dylib`, `docling-pdf` and
  `__pycache__` folders present): 987 files, of them 16 build outputs: `docling_pdf/_native.abi3t.so`,
  `docling_pdf/libdocling_pdf.dylib`, `docling_pdf/docling-pdf` and 13 `.pyc` files under `tests/__pycache__/`,
  `tests/conformance/__pycache__/`, `tests/cpp/__pycache__/`.
- After: 971 files, exactly those 16 fewer; `tar tzf | grep -E '\.(so|dylib|dll|pyd|pyc)$|/docling-pdf$|__pycache__'`
  is empty. Every file not tracked by git is setuptools' own (`PKG-INFO`, `setup.cfg`, `docling_pdf.egg-info/`).
- Wheel from that sdist: `uv build --wheel --out-dir /tmp/step5d1-a/dist /tmp/step5d1-a/dist/docling_pdf-0.1.0.tar.gz`
  (a full native build, CPython 3.12): `docling_pdf-0.1.0-cp312-abi3-macosx_27_0_arm64.whl`, 541 files, with
  `_native.abi3.so`, `libdocling_pdf.dylib`, `docling-pdf`, `_native.pyi`, `py.typed`, 499 `pdf_resources/` files and
  `licenses/` (21 files, as agent B's list). Installed in a fresh venv with `DOCLING_PDF_RESOURCES` unset:
  `docling-pdf --version` prints `docling-pdf 0.1.0 (ABI 0)`, `docling-pdf text tests/conformance/slice.pdf` prints
  `Hello world` / `Rotated`, and `import docling_pdf` loads the wheel's `_native.abi3.so`.

### `__all__` (Q158)

`__all__ = ["PdfEditor", *_NATIVE_EXPORTS]` (87 names, the keys of `_LAZY_EXPORTS`), so `from docling_pdf import *`
loads them through the module's `__getattr__`. `tests/test_unit_public_names.py`: every name resolves, no duplicate,
and the sorted names equal the `::: docling_pdf.<name>` lines of `docs/reference/python.md` (87; the
`compat.pypdf` lines are not matched).

### Checks

- `uv run --no-sync pytest -q tests/test_unit_groundtruth_page.py tests/test_unit_missing_reference.py`: 105 passed
  (the unit file has 103 tests, was 92).
- `tests/test_regression_parse.py` once after the removal, with pydantic unimportable (`sys.modules["pydantic"] =
  None` before `pytest.main`; the shared venv still has the package installed, so this proves no test code imports
  it), `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources`, the checkout's native module: **9 passed**, 45 s.
- `tests/test_unit_public_names.py`: 2 passed.
- `uv run pre-commit run --files` on each commit's files: passed (ruff format reformatted one line of
  `tests/groundtruth_page.py` on the first run).
- The sdist and wheel checks above.

### Deviations

- Commits (1) and (2) of the brief are one commit (the brief allows it): both rewrite `tests/groundtruth_page.py`.
- The equality check ran on two lists, not one: the stored addresses and the raw addresses docling-pdf reports for
  the same pages, since the comparator normalises the raw ones.
- Pre-commit's hooks run `uv run` (without `--no-sync`), which reinstalls the editable package after the
  `pyproject.toml` change and so rebuilt the binaries in `docling_pdf/` in place from the checkout. Not avoidable
  with the repository's hooks.

### Open points

- `uv run` does an inexact sync, so a local venv keeps pydantic until `uv sync`; nothing in the tests imports it.
- `normalize_uri` refuses the address kinds listed above. A future reference with one of them fails loudly in
  `write_page_record` or the comparator, and the function gets that case then.

## Agent C1: blank-glyph log lines, ABI record

Q159 with the owner's answer "yes, now" (L356 (8)) and 4.9's ABI record (L290), scoping `review/step5d1-scoping.md`
§7, §8. Base `436434b`.

### Commits

1. `b58476f` `fix(log): a code with no Unicode warns; the error comes only for a lost visible glyph (Q159)`:
   `src/parse/pdf_resources/page_font.h`, `src/parse/pdf_states/text.h`, `tests/test_unit_unmapped_glyph_log.py`
   (new).
2. `docs(api): the ABI record of 0.1, and how to compare a later build with it (L290)`: `docs/api/abi/` (new),
   `docs/api/spec.md`, `docs/development/releasing.md`, this report.
3. `fix(log): only the first lost glyph of a font on a page logs an error (Q180)`: `src/parse/pdf_states/text.h`,
   `src/parse/page_items/page_cells.h`, `tests/test_unit_unmapped_glyph_log.py`, this section.

### The log calls

| Place | Old | New | Message |
|---|---|---|---|
| `page_font.h:856` (Identity-H/V, no mapping) | ERROR | WARNING | "could not decode character with value=…" |
| `page_font.h:897` (CMap encoding, no mapping) | ERROR | WARNING | same |
| `page_font.h:908` (unknown encoding) | ERROR | WARNING | same |
| `page_font.h:1196` (code not in the encoding) | ERROR | WARNING | "Symbol not found: …" |
| `text.h:782` (new, in `add_cell`, after the Type 3 and embedded-glyph blank checks; `:786` after commit 3) | — | ERROR for the first loss of a font on a page, WARNING for the rest (Q180, commit 3) | "a visible character with no Unicode is lost (code=…, font=…): emitting U+FFFD" (the ERROR adds "; further losses of this font on this page log a warning") |

The new call fires when `text_is_suppressed_glyph` is still true after the blank checks, i.e. exactly where the
default output keeps U+FFFD. Commit 3 (the owner's answer Q180, L361) splits it: the page's cell container
(`page_item<PAGE_CELLS>`, owned by the page's own decoder) gets a set of the fonts (key and name) that have logged a
lost glyph; the first insert logs ERROR, later ones WARNING. Each page has its own decoder and container
(`make_thread_safe_page_decoder`), so no state is shared across pages or threads; the form XObjects of a page
decode into the same container, while an annotation's appearance stream and a soft mask decode into temporary
containers of their own, so each of those can log its own first ERROR. Nothing else changes: the text of every case below is byte-identical before and after.

**`case_14.pdf`** (`.references/tests-data.f6556eca/cases/case_14.pdf`; the CLI's `text --log-level error`, HEAD
`436434b` against `b58476f`, both built in `/tmp/step5d1-c1/`):

| | Before | After |
|---|---|---|
| ERROR lines | 10: 9 × `page_font.h:856` (code 1, JansonText, blank glyphs that become spaces), 1 × `page_font.h:3021` "Unknown CIDSystemInfo … Identity" | **230**: 1 × `page_font.h:3021`, **229** × `text.h:782` (codes 2–35 of `HelveticaNeueLTCom-Roman`) |
| U+FFFD in the text | 228 | 228 |
| lines at `--log-level warning` | 1,478 | 1,707 |

After commit 3: **2 ERROR lines** (`page_font.h:3021` and the first `text.h:786` loss); at `--log-level warning`
1,707 lines, of them 228 "is lost" warnings and the same 2 errors. The text is still byte-identical with HEAD
`436434b`'s, and so is the text of the other 17 cases.

So the nine blank-glyph lines are gone as intended, but the file also has **228 visible characters that were
already lost, silently**: `HelveticaNeueLTCom-Roman` names its glyphs `/g12`-style in `/Differences` with no
`/ToUnicode`, so they come out as `GLYPH<name:g…>` markers (`page_font.h:3226`), which log nothing, and then as
U+FFFD. The log-levels report (L321) counted `case_14`'s one real loss as the CIDSystemInfo line and missed these.
The new ERROR now reports each of them, one line per glyph (229 lines for 228 U+FFFD in the text: one lost glyph does
not reach the text output; not looked into). The other 17 cases print no error line, before and after.

### The ABI record (`docs/api/abi/`)

| File | Size | Made by |
|---|---|---|
| `README.md` | 3,302 bytes | how it was made and how to compare |
| `docling_pdf-0.1.abi` | 279,297 bytes | `abidw --suppressions docling_pdf.suppr --no-corpus-path --no-show-locs --no-comp-dir-path` over `libdocling_pdf.so.0.1` (Ubuntu 24.04 arm64 container, GCC 13.3, abigail-tools 2.4, `RelWithDebInfo` = `-O2 -g`, target `docling_pdf`), then `sed` makes the 165 `path=` attributes relative |
| `docling_pdf.suppr` | 221 bytes | the suppressions: types not defined in `include/docling_pdf.h`, functions and variables not named `dpdf_*` |
| `exports-0.1.txt` | 8,125 bytes | `nm` (Linux and macOS, the macOS one from the Python build's `libdocling_pdf.dylib`, give the same 208 names), each with its class from the header's `PROVISIONAL` comments: 176 `core-or-shim`, 31 `provisional` (spec §11 says 31), 1 `private` |

- Without the suppressions `abidw` wrote 30 MB: the opaque handles' C++ bodies pull in the whole engine, and
  `--headers-dir` with `--drop-private-types` did not shrink it (34 MB).
- The dump keeps the 208 ELF symbols, 199 `dpdf_*` declarations and the layouts of the public structs
  (`dpdf_column_t`, `dpdf_span_t`, `dpdf_picture_t`, `dpdf_outline_item_t`, `dpdf_field_changes_t`). Nine exports
  (eight `*_retain`, `dpdf_bytes_release`) have no declaration, most likely folded by GCC with an identical export.
- About 690 declarations of bundled code (asmjit, std) stay as residue; `abidiff` compares only what the exported
  symbols reach, so they do not matter.
- No build path: a grep for `/src`, `/build`, `/root`, `/usr`, `/home`, `/Users`, `/tmp` in the dump finds none.
- The header has **207** `DPDF_API` functions; the spec's "206" (`docs/api/spec.md:308`) now says 207, and that the
  record is a record during 0.x. Its sentence on `dpdf_private_page_render_export` (":319", "the baseline dump
  leaves out `dpdf_private_*`") now says the record lists it, marked `private`.
- `docs/development/releasing.md` has the comparison step. `DPDF_ABI_VERSION` is unchanged (`0`).

### Checks

After commit 3: `tests/test_unit_unmapped_glyph_log.py` 3 passed (the new test: two losses of one font on one page
give one ERROR and one WARNING); `tests/test_regression_parse.py` 12 passed (9 before the test audit's commit
`51495b1`); pytest `-k log` 6 passed; ctest `c_consumer`, `sdk_conformance`, `check_exports`,
`threaded_cancellation` 4 of 4; pre-commit on the three files: ruff passed, MyPy fails on two files this commit does
not touch (`tests/test_regression_embedded_fonts.py:170`, `tests/test_regression_parse.py:216`, from the test
audit's work). All against the scratch build; the module in `docling_pdf/` is older than `b58476f` and fails the
new tests until it is rebuilt.

Before commit 3:

- `tests/test_unit_unmapped_glyph_log.py`: 2 passed. Its two PDFs through the HEAD CLI: each prints a
  `page_font.h:856` ERROR (so the blank-glyph test fails before the change); after: the blank one prints no
  character error, the visible one prints the `text.h:782` line.
- ctest `c_consumer`, `sdk_conformance`, `check_exports` (the C and C++ log rows): 3 of 3 passed.
- pytest `tests/test_unit_cli.py tests/test_unit_native_conformance.py -k log`: 6 passed (L321 had 7; both files
  carry the test audit's uncommitted changes).
- `tests/test_regression_parse.py` with `DOCLING_PDF_RESOURCES`: 9 passed.
- The 18 cases' text: byte-identical before and after.
- The record: made again from the same build, it is byte-identical; `abidiff` record against the new dump: exit 0;
  the record against itself: exit 0; a copy with `dpdf_span_t` made 192 bits: exit 4 (the change is seen). The
  export list's names equal `nm`'s.
- `uv run pre-commit run --files` on each commit's files: passed. The containers are removed.

### Deviations

- `abidiff` with `--suppressions`, or a dump against the library file, does not work with this record
  (libabigail 2.4 stops on an assertion in its XML reader, or reports all 196 functions changed). The README's
  comparison is dump against dump, made the same way.
- The scoping named `abidw --headers-dir include`; it does not shrink the dump here, so the suppressions file
  replaces it.
- The test's error filter keeps only character errors: an Identity-H font without `/ToUnicode` also logs
  `page_font.h:3021` "Unknown CIDSystemInfo … Identity" at ERROR (B160 below).
- With `keep_glyphs` the marker is kept, not replaced, so the new ERROR does not fire; the code logs only the
  WARNING.

### Open points

- _(answered: Q180, commit 3)_ **For the owner: the new ERROR fires once per lost glyph.** Rule-conformant (a visible character is lost) and
  the text is unchanged, but `case_14` goes from 10 to 230 error lines at the default level, and any PDF whose
  glyph names carry no Unicode now prints one error line per character where it printed nothing. Options: keep it
  (an error per loss, as `page_font.h:856` already did per code); or log the first loss per font and page at ERROR
  and the rest at WARNING (a small change in `add_cell`).
- **B160** (pre-existing, proposed): `page_font.h:3021` logs "Unknown CIDSystemInfo … supplement: 0
  max-supplement: -1" at ERROR for every `Adobe-Identity-0` descendant font without `/ToUnicode`. Identity is a
  known ordering with no predefined Unicode CMap; the line is cautious, and now that a lost character logs its own
  error it could be WARNING.

## Agent C2: leak, race and fuzz runs

Plan 4.6 and the rest of 4.4 (scoping §3, §4; L356 (6) Q175, (7) Q176; L291 (3)). Base `f1fd9e6`. Sources for
every build: `git archive` of the base plus this agent's files, in `/tmp/step5d1-c2/`.

### Commits

1. `b6781cf` `test(fuzz): a libFuzzer program on the C interface, behind an off switch (Q175)`:
   `tests/fuzz/fuzz_c_api.c` (new), `CMakeLists.txt` (`DOCLING_PDF_BUILD_FUZZERS`, off), `docs/development/testing.md`
   (the recipe: leak build, race build, CLI batch, fuzz run).
2. `63d051f` `fix(jpeg): a libjpeg error during the scan no longer leaks the pixel buffer`:
   `src/parse/utils/jpeg/jpeg_utils.h`, `tests/cpp/test_jpeg_decode_error.cpp` (new ctest `jpeg_decode_error`),
   `CMakeLists.txt`.
3. This section.

### Builds

| Build | Where | Flags |
|---|---|---|
| race | macOS 27.2 arm64, Apple clang 21 | `RelWithDebInfo`, C/C++ `-fsanitize=thread -g -O1`, linker `-fsanitize=thread`, Python off, threaded tests on |
| memory, leak, undefined behaviour, fuzz | `ubuntu:noble` arm64 container, `--memory 12g --memory-swap 12g`, clang 18.1.3 | `RelWithDebInfo`, Ninja, C/C++ `-fsanitize=address,undefined,fuzzer-no-link -fno-omit-frame-pointer -g`; exe linker `-fsanitize=address,undefined -fsanitize-link-c++-runtime -lstdc++`, shared linker `-fsanitize=address,undefined`; Python off, threaded tests and fuzzers on |
| plain, for Rust | macOS, Apple clang 21 | `Release`, Python off, `cmake --install` to a scratch prefix |

Run options in the container: `ASAN_OPTIONS=detect_leaks=1`, `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1`
with the suppressions `pointer-overflow:*/blend2d/*` and `function:*/blend2d/*` (findings 2, 3). A leak bite in the
container: a plain `malloc` that is never freed, and the growth loop with one `dpdf_page_release` left out (18
pages, "Direct leak"), both reported. Build notes: at 8 jobs the build filled the 12 GiB cap and thrashed (about 2
GiB per instrumented compile of the C interface); 3 jobs work (about 7 min). The C programs (`c_consumer`, the fuzz
program) did not link until the two extra exe linker flags pulled in the C++ part of the undefined-behaviour runtime.

### Runs and results

| Run | Command | Time | Result |
|---|---|---|---|
| race: ctest | `ctest -j4` | 28 s | 20 passed, 1 skipped (`page_finalization`: no `tests/data` in the scratch tree); no report |
| race: cycles | `run_lifecycle <conformance> <assets> 200` | 140 s | "200 iterations, 0 failures"; no report |
| race: CLI batch (L291) | `docling-pdf text tests/conformance --recursive --threads 2 -o …`, the same with `render`; then both over a 48-file folder (the conformance PDFs and 16 small regression PDFs) | under 1 s; 5 s, 7 s | exit 2 each (damaged and locked files, as expected); 28 / 46 and 44 / 73 output files; no report |
| leak: ctest | `ctest -j3` | 23–29 s | after the fix: 18 passed, 3 skipped (`page_finalization`; `locale_numeric`, `c_consumer_comma_locale`: no comma locale), `install_consumers` failed (its consumers are built without the sanitizer flags: a property of this build). Before the system fonts were installed, 12 pixel rows of `c_consumer` and `sdk_conformance` failed (33 or 45 for 0): environment, passed with the fonts of `installation.md`. No report |
| leak: cycles | `run_lifecycle … 200` | 146 s | "200 iterations, 0 failures"; no report |
| leak: growth loops | scratch C program over the C ABI, the six fixtures of audit 5 §3.4: (a) a 2-thread parser, all six loaded, one renderable run with an eager render at scale 1, every page rendered again; (b) per fixture: editor open, `page(1)`, rotate 90, `to_bytes` | 7 s, 2 s (100 iterations each) | no leak report; the live heap (`__sanitizer_get_current_allocated_bytes`) at iterations 10 / 50 / 100: (a) 2,445,274 / 2,449,370 / 2,449,370 bytes, (b) 2,105,674 / 2,109,770 / 2,109,770 |
| leak: CLI batch (L291) | the four batch commands above | 0–4 s | `text`: exit 2, no report. `render` over the 48 files: findings 2 and 3 (upstream); with them suppressed, exit 2, 73 files, no report |
| fuzz, run 1 | `fuzz_c_api <corpus> -max_total_time=1200 -rss_limit_mb=4096 -timeout=60 -max_len=262144`, corpus the 48 files | 16 s | stopped on finding 1 (a leak), 96 inputs, peak 815 MB |
| fuzz, run 2 | the same, after the fix, corpus 48 files plus run 1's 23 new inputs | 1,204 s | 7,467 inputs (6 per second), 1,235 new, coverage 56,940 edges, peak 1,135 MB; no crash, leak, timeout or sanitizer report |
| Rust, installed prefix (§3) | `DOCLING_PDF_LIB_DIR=<prefix>/lib cargo test --locked` (stable 1.88), `DOCLING_PDF_RESOURCES` unset | 6 s | 30 passed (3 + 2 + 1 + 6 + 5 + 13); the test binaries' `@rpath/libdocling_pdf.0.1.dylib` resolves to `<prefix>/lib` |
| Rust quick start | `docs/usage/rust.md`'s "Parse a document" with that page's `build.rs`, built against the prefix, run with no `DOCLING_PDF_RESOURCES` on `pages.pdf` as `report.pdf` | — | "5 pages" and one line per page; the library found its assets in `<prefix>/share/docling-pdf` |

The race and leak runs other than ctest and fuzz run 2 ran before the fix; it changes only the JPEG error path.

**The audit's growth (audit 5 §3.4).** Neither loop leaks, and neither grows the live heap after warm-up through
the C ABI (4 KiB between iterations 10 and 50, none after). So the 41 KiB and 69 KiB per iteration that audit 5
measured as Python RSS are not a leak or a cache of the library's heap; most likely the system allocator keeping
freed memory, or the Python layer (not looked into).

### Findings

| # | Finding | Class | Done |
|---|---|---|---|
| 1 | **Leak of a JPEG's pixel buffer** (fuzz run 1, input `leak-eb05da7…`, 83,562 bytes: an unknown marker `FF 09` inside a JPEG's scan). libjpeg's error longjmps back to the setjmp armed before the header; `decode_jpeg_to_raw_pixels` makes its result after it, so the jump skipped its destructor (507,528 bytes per failed decode, twice: both colour-space attempts). Reading the code found the same pattern in `write_corrected_jpeg_from_memory` and `write_corrected_jpeg_to_memory`. | pre-existing (docling-parse, 2026-04) | fixed in `63d051f` (before the owner's new rule; see Open points): `read_jpeg_scanlines` reads the rows and arms its own setjmp, with nothing destructible in its frame. A first try (the result moved to the enclosing function) still leaked under clang, which inlines the lambda: the result was then a local changed after the setjmp. The new test leaks on the old code for both decoders (bite) and passes after; the input runs clean |
| 2 | UBSan "applying non-zero offset to null pointer", `blend2d/raster/edgebuilder_p.h:190` (`_cmd_end - 2` on an empty path's null command pointer), from a glyph run in `render_text` | upstream (Blend2D) | suppressed for the runs; B161 |
| 3 | UBSan "call to function through pointer to incorrect function type", `blend2d/core/path.cpp:1845` (`bl_matrix2d_map_pointd_array_scale` through a `const void*` signature), from `freetype_font_cache::emit_glyph_run` | upstream (Blend2D) | suppressed for the runs; B161 |

No use of freed memory, no out-of-bounds access and no data race was reported anywhere.

### Proposed backlog

- **B161** (upstream, Blend2D): two undefined-behaviour reports (findings 2 and 3), both benign on the supported
  compilers: report them to Blend2D with the patches of the pinned fork; until then a sanitizer build needs the two
  suppressions of `docs/development/testing.md`.

### Deviations

- Scoping §4 named `review/step5d1-checks-report.md`; this section is the report, as the brief asked.
- One fuzz target with both routes, 20 minutes per run, not two targets of 30 minutes (L40).
- The race CLI batch and ctest ran on macOS as the scoping says; the container ran only the address, leak and
  undefined-behaviour build.
- The Python tests were not run with the fix (no Python module was built; the in-tree binaries were not touched).
  The C and C++ conformance rows with JPEG images and the render batch over 48 files pass on the fixed library in
  the leak build; the full suite at the end of the part covers the rest.

### Open points

- **For the owner: commit `63d051f` (finding 1's fix).** It was made under Q176 (a real leak is fixed now). The
  owner's later rule makes every finding of these runs information only; `63d051f` stays as committed, not
  reverted, for the owner to keep or revert. Without it, a PDF with a JPEG whose scan breaks off leaks the decoded
  pixel buffer (about 0.5 MB per image and attempt in the fuzz input), in long-lived processes too.
- Not run: no new long runs after the host's budget note; no fuzz of the CLI's options (L291 (3)).
- The scratch folders `/tmp/step5d1-c2/` stay until the host removes them; the container is removed.

## Agent D: AGENTS.md, links, PyPI text

Plan item 4.7's `AGENTS.md`, the owner's answers Q177 (links) and Q178 (PyPI text) of L356, and L358's licence
wording; scoping §5, §6, §9. Base `78f1815`; worked in the checkout while the dataset-revert session has uncommitted
changes there (none of its files touched).

### Commits

1. `1f2631b` `docs: AGENTS.md, a short guide for coding agents (4.7)`: `AGENTS.md` (new, 72 lines). From audit 5
   §4's outline, cut to what holds today: the layers (core, the C interface as the one stable boundary, the C++
   SDK, Python on the SDK, Rust on the C interface), the build and test commands of `docs/development/` and
   `checks.yml` (no new ones), the generated files (stubs, `bindings.rs`), the conventions (1-based pages except
   `compat.pypdf`, spec §1.6, every API change in all four languages with the conformance cases, untrusted input,
   output fidelity, a failing test per fix), sign-off and staging by name. Not in it: the ledger's process, L42.
2. The links, the PyPI text, the licence wording and this section: the files below.

### Links changed to `github.com/docling-project/docling-pdf` (Q177)

- `README.md`: the 10 links and the licence badge; its `not-final` marker (`:4`) now says the links work after the
  rename (L353).
- `mkdocs.yml`: `repo_name`, `repo_url`, the social link; the marker (`:3`) reworded the same way.
- `docs/development/index.md`: the `CONTRIBUTING.md` link, the clone command (`git clone …/docling-pdf.git`,
  `cd docling-pdf`), its marker (`:37`).
- `docs/development/testing.md`, `docs/development/benchmarking.md`, `docs/editing.md`, `docs/licenses.md`,
  `docs/performance_benchmarks.md`, `docs/quality_benchmarks.md`: one link each.
- `cmake/docling-pdf.pc.in`: `URL:`.

Already docling-pdf (scoping §9, unchanged): `pyproject.toml` `[project.urls]`, `rust/Cargo.toml`,
`CONTRIBUTING.md`, `.github/SECURITY.md`, the schema `$id`. The workflows, the CLI, the headers and the Rust crates
name no repository.

### Links left as they are

Issue and pull request references of docling-parse, which stay with the old history (the rename redirects them):
`app/run_scaling.cpp:14` (pull 248), `src/parse/pdf_resources/page_font.h:3109,3151` (#394, #238), four
`tests/test_unit_*.py` docstrings (#160, #238, #394, #343), `docs/development/releasing.md:3` (the marker naming
#513), `CHANGELOG.md` (349: releases, issues and commits of docling-parse's history), the completed plans in
`.plans/` and `docs/plans/` (internal records). Not touched: the Hugging Face dataset name (L354).

### PyPI text (Q178) and the licence wording (L358)

- `docling_pdf/__init__.py:1`: the module docstring is now the summary line, "Parse PDFs, render pages to images and
  edit PDFs, from Python, C, C++ and Rust." (85 characters, inside ruff's 88).
- `docs/licenses.md:23`: PDFium's licence, was "BSD-style (the PDFium license)", now "PDFium's `LICENSE`: the BSD
  3-Clause text followed by the Apache 2.0 text", as the file beside the vendored code holds.
- `pyproject.toml` has the dataset-revert session's uncommitted changes, so it is **left for the host**; its one
  line: `:4` `description = "Parse PDFs, render pages to images and edit PDFs, from Python, C, C++ and Rust."`. The
  classifier `"Development Status :: 5 - Production/Stable"` stays (Q178). `tests/README.md` needs no change.

### Checks

- The docs job's command, `uv run --no-sync zensical build` (`.github/workflows/docs.yml`; without its `uv sync
  --only-group docs`, which would strip the shared environment), on a copy of `HEAD` before the change and on a
  copy of the changed tree, each in a scratch folder under `/tmp`: both "No issues found", exit 0. The built site
  has 159 links to `github.com/docling-project/docling-pdf` and none to `docling-parse` (before: the reverse).
- `git grep 'docling-project/docling-parse'` outside `CHANGELOG.md` and the plans: only the issue and pull request
  references listed above.
- `uv run pre-commit run --files` on each commit's files: passed.

### Open points

- The host applies the `pyproject.toml` line above.
- The links 404 until the owner renames the repository (L353); intended.
- No bug seen; no backlog entry.
