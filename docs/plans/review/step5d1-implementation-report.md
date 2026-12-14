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
