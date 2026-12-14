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
