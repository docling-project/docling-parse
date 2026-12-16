# Licenses

docling-pdf is licensed under the [MIT license](https://github.com/docling-project/docling-pdf/blob/main/LICENSE).

## Bundled libraries

A default build compiles these libraries from pinned sources and links them into the library. They ship inside the
Python wheels and the native install. The [system-library build](getting_started/installation.md#build-against-the-system-libraries)
links the system's copy instead, one library at a time; Blend2D, AsmJit and the PDFium JBIG2 decoder are always
bundled.

<!-- not-final: packaging | the pinned versions and the bundled set; recheck with the packaging step and at each version bump in cmake/vendor.cmake -->

| Library | Version | Used for | License |
|---|---|---|---|
| [qpdf](https://github.com/qpdf/qpdf) | 12.4.2 | reading and writing the PDF structure | Apache License 2.0 |
| [Blend2D](https://github.com/blend2d/blend2d) (patched copy) | commit `408cec0` | rendering | zlib License |
| [AsmJit](https://github.com/asmjit/asmjit) | commit `0bd5787` | Blend2D's code generator | zlib License |
| [FreeType](https://freetype.org) | 2.14.3 | fonts | FreeType License (FTL), or GPL 2.0 at your choice |
| [libjpeg-turbo](https://libjpeg-turbo.org) | 3.1.1 | JPEG images | IJG License, BSD 3-Clause and zlib License |
| [OpenJPEG](https://github.com/uclouvain/openjpeg) | commit `d33cbec` (after 2.5.4) | JPEG 2000 images | BSD 2-Clause |
| [Little CMS](https://github.com/mm2/Little-CMS) | 2.19.1 | colour management | MIT |
| JBIG2 decoder from [PDFium](https://pdfium.googlesource.com/pdfium/) | vendored in `src/third_party/pdfium_jbig2` | JBIG2 images | PDFium's `LICENSE`: the BSD 3-Clause text followed by the Apache 2.0 text |
| [utf8proc](https://github.com/JuliaStrings/utf8proc) | 2.11.3 | Unicode normalization of text and passwords | MIT, with Unicode data under the Unicode license |
| [UTF8-CPP](https://github.com/nemtrif/utfcpp) | 4.0.6 | UTF-8 handling | Boost Software License 1.0 |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | JSON | MIT |
| [loguru](https://github.com/emilk/loguru) | commit `4adaa18` (after 2.1.0) | logging | Public domain (Unlicense) |
| [cxxopts](https://github.com/jarro2783/cxxopts) | 3.3.1 | the command line's option parsing | MIT |

zlib is not bundled: the build links the system's zlib. The Windows wheels link
[zlib-ng](https://github.com/zlib-ng/zlib-ng) 2.3.3 statically, under the zlib License.

The Python module adds [nanobind](https://github.com/wjakob/nanobind) 3.1.0 (BSD 3-Clause), with its bundled
`robin_map` (MIT). The Windows wheels also carry Microsoft's C++ runtime `MSVCP140.dll`, under the Visual C++
redistributable terms.

The one optional Python dependency, [Pillow](https://python-pillow.github.io) in the extra `pil`, is installed by
pip and is not bundled (MIT-CMU license).

Portions of this software are copyright © The FreeType Project (https://freetype.org). All rights reserved.

The native install puts the license files in `share/doc/docling-pdf/`: `LICENSE`, this page as `licenses.md`, and
each bundled library's own files from its source tree in `licenses/<library>/` (the PDFium JBIG2 decoder's is
PDFium's `LICENSE`, kept unmodified beside the vendored code in `src/third_party/pdfium_jbig2/`). The Python wheels
put the same files in the package's `licenses/` folder, each library's in `licenses/<library>/`, and add those of
nanobind and its `robin_map`.

## Bundled data

The library ships an asset folder, `pdf_resources`, beside it (in the native install, in `share/docling-pdf/`):

| Data | Source | License |
|---|---|---|
| `cmap-resources` | [Adobe CMap resources](https://github.com/adobe-type-tools/cmap-resources) | BSD 3-Clause (its `LICENSE.md`) |
| `glyphs/standard/glyphlist.dat` | the Adobe Glyph List | BSD 3-Clause (the file's header) |
| `fonts` | font metrics (`.afm`) of the standard 14 PDF fonts and of other common fonts | each file's own copyright notice |
| `fonts/custom/TeX` | font metrics of the American Mathematical Society's Type 1 fonts ([AMSFonts](https://ctan.org/pkg/amsfonts)) | SIL Open Font License 1.1 (`fonts/custom/TeX-OFL.txt`, AMSFonts' own `OFL.txt`) |
