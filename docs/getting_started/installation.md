# Installation

## Python

<!-- not-final: packaging | the first release (0.1.0) is not on PyPI yet, and the wheel platform list may change with the packaging step (Q150); recheck the command, the table and this note when 0.1.0 is published -->

```sh
pip install docling-pdf
```

`pip install "docling-pdf[pil]"` also installs Pillow, which `to_pil()` and the image import of `PdfEditor` need.

<!-- not-final: packaging | workaround: install from a checkout until 0.1.0 is on PyPI; remove this note when it is published -->
!!! warning "Workaround"
    The first release, `0.1.0`, is not published on PyPI yet, so `pip install docling-pdf` does not work today.
    Until it is, [install from a checkout](#from-a-checkout).

The wheels need no compiler and bring everything with them: the library, its bundled libraries and its assets.
They are built for CPython 3.11, 3.12, 3.13, 3.14 and 3.15 on:

| System | Processors |
|---|---|
| Linux (glibc) | x86-64, ARM64 |
| macOS 14 or newer | Apple silicon (ARM64) |
| Windows | x86-64, ARM64 |

<!-- not-final: cli | the package installs the experimental command; recheck the command and its status when it is declared stable (1.0) -->

The package also puts the experimental `docling-pdf` command on `PATH` (see [the command line](../usage/cli.md)).

### From a checkout

In a clone of the repository:

```sh
pip install .
```

`pip install ".[pil]"` also installs Pillow, for `to_pil()` and saving images.

This builds the library from source, so it needs what the [native build](#native-build-with-cmake) needs: a C++20
compiler, git and network access. pip fetches CMake and the other build tools itself. The build takes a few
minutes.

## Native build with CMake

The library, the C and C++ headers and the `docling-pdf` command build without Python. You need:

- CMake 3.27 or newer (4.2 or newer on Windows),
- a C++20 compiler: Clang, GCC, or Visual Studio (MSVC) on Windows,
- git and network access: the first configure fetches the bundled libraries at pinned versions. The source
  release `docling-pdf-<version>.tar.xz` of each GitHub release carries them (GitHub's archives, unmodified,
  checked by SHA-256 in `cmake/vendor.cmake`), so a build from it needs neither git nor network,
- zlib with its headers (on Linux, for example `zlib1g-dev` or `zlib-ng-compat-devel`; macOS has it).

On Windows the build also needs the NASM assembler on `PATH`, and CMake must find zlib (for example with
`-DZLIB_ROOT=<zlib folder>`). The [developer setup](../development/index.md#windows) has the details.

In a clone of the repository:

```sh
cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF
cmake --build build-native --config Release --parallel
cmake --install build-native --config Release --prefix <prefix>
```

`--config Release` matters with Visual Studio: the project builds only the Release configuration there, and
without the option CMake asks Visual Studio for Debug. Single-configuration generators, such as Unix Makefiles and
Ninja, ignore it.

The install puts these files under `<prefix>`:

| Path | What it is |
|---|---|
| `bin/docling-pdf` | the command-line tool (experimental) |
| `include/docling_pdf.h` | the C header |
| `include/docling_pdf.hpp` | the C++ SDK, header-only |
| `lib/libdocling_pdf.so.0.1.0` (Linux), `lib/libdocling_pdf.0.1.0.dylib` (macOS) | the library, with the links `libdocling_pdf.so.0.1` and `libdocling_pdf.so` (macOS: `libdocling_pdf.0.1.dylib`, `libdocling_pdf.dylib`) |
| `lib/cmake/DoclingPdf/` | the CMake package: `find_package(DoclingPdf)` gives `DoclingPdf::docling_pdf` (C) and `DoclingPdf::sdk` (C++20) |
| `lib/pkgconfig/docling-pdf.pc` | the pkg-config file (`pkg-config --cflags --libs docling-pdf`) |
| `share/docling-pdf/pdf_resources/` | the library's assets: font metrics, character maps, encodings |
| `share/doc/docling-pdf/` | `LICENSE`, `licenses.md` and the bundled libraries' licence files |

`lib` is the system's library folder, for example `lib64` on RHEL and Fedora; `-DCMAKE_INSTALL_LIBDIR=lib` picks
`lib` everywhere. On Windows, the library is `bin/docling_pdf-0.1.dll` with the import library `lib/docling_pdf.lib`.

The library file is named per minor version, so a program built against 0.1 does not load a library of 0.2
([stability](../stability.md)). The library finds `share/docling-pdf/pdf_resources` from its own folder, also after
the prefix is moved. To keep the assets elsewhere, set `DOCLING_PDF_RESOURCES` to their folder.

To check the install, build a small C++ program against it:

```cpp
#include <docling_pdf.hpp>
#include <iostream>

int main() {
    std::cout << "docling-pdf " << docling_pdf::version() << "\n";
}
```

```sh
$ c++ -std=c++20 hello.cpp -I<prefix>/include -L<prefix>/lib -ldocling_pdf -Wl,-rpath,<prefix>/lib -o hello
$ ./hello
docling-pdf 0.1.0
```

A C program builds the same way with `cc` and `#include <docling_pdf.h>`.

## Build against the system libraries

By default the build compiles its own copy of each library it uses. On a system that ships them, it can link the
system's copy instead, one library at a time. This is how a Linux distribution package is built. The target is
RHEL 10 (and CentOS Stream 10 with EPEL 10, the Extra Packages for Enterprise Linux).

Each switch is a CMake option; `USE_SYSTEM_DEPS=ON` turns them all on at the first configure of a build folder.

| Option | Library | Minimum version |
|---|---|---|
| `DOCLING_PDF_SYSTEM_QPDF` | qpdf | 11.8.0 |
| `DOCLING_PDF_SYSTEM_JPEG` | libjpeg-turbo | 3.0.2 |
| `DOCLING_PDF_SYSTEM_OPENJPEG` | OpenJPEG | 2.5.2 |
| `DOCLING_PDF_SYSTEM_LCMS2` | Little CMS | 2.16 |
| `DOCLING_PDF_SYSTEM_FREETYPE` | FreeType | 2.13.2 |
| `DOCLING_PDF_SYSTEM_JSON` | nlohmann/json | 3.11.3 |
| `DOCLING_PDF_SYSTEM_UTF8CPP` | UTF8-CPP | 4.0.4 |
| `DOCLING_PDF_SYSTEM_CXXOPTS` | cxxopts | 3.3.1 |
| `DOCLING_PDF_SYSTEM_LOGURU` | loguru | 2.1.0 |
| `DOCLING_PDF_SYSTEM_UTF8PROC` | utf8proc | 2.7.0 |

Blend2D (the renderer, a patched copy) and the JBIG2 decoder are always bundled. zlib always comes from the system.

On RHEL 10, enable two more package repositories, CodeReady Builder (`crb`) and EPEL, which hold the libraries'
development packages. Then install the libraries and configure with every switch on:

```sh
dnf -y install dnf-plugins-core epel-release
dnf config-manager --set-enabled crb
dnf -y install gcc-c++ make cmake git pkgconf-pkg-config \
  zlib-ng-compat-devel qpdf-devel libjpeg-turbo-devel openjpeg2-devel lcms2-devel freetype-devel \
  json-devel utf8cpp-devel cxxopts-devel loguru-devel utf8proc-devel
cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DUSE_SYSTEM_DEPS=ON
cmake --build build-native --config Release --parallel
```

The Python package builds the same way: the environment variables `USE_SYSTEM_DEPS=ON` or
`DOCLING_PDF_SYSTEM_<NAME>=ON` are passed on to CMake.

## Rust

<!-- not-final: packaging | the crates are not on crates.io yet (publish = false) and need DOCLING_PDF_LIB_DIR; recheck when they are published (Q150) -->

The Rust crates are in `rust/` of the repository: `docling-pdf` (the safe API) and `docling-pdf-sys` (the raw C
bindings). They are not on crates.io yet. They need Rust 1.75 or newer and link a library you built with the
[native build](#native-build-with-cmake).

Depend on the crate by its path in a checkout:

```toml
[dependencies]
docling-pdf = { path = "<repo>/rust/docling-pdf" }
```

Point `DOCLING_PDF_LIB_DIR` at the folder that holds the library, as an absolute path. The build fails with a clear message when it is
not set.

```rust
fn main() {
    println!("docling-pdf {}", docling_pdf::version());
}
```

<!-- not-final: packaging | workaround: the rpath in RUSTFLAGS, because the binding records the library's folder only for its own tests (rust/docling-pdf/build.rs); remove it when the crates find the library themselves (packaging step) -->
!!! warning "Workaround"
    The binding does not yet record where the library is for your program, so on Linux and macOS give it an rpath
    when you build (or use a `build.rs`, see [Rust](../usage/rust.md#build-and-link)):

    ```sh
    $ export DOCLING_PDF_LIB_DIR=<prefix>/lib
    $ RUSTFLAGS="-C link-arg=-Wl,-rpath,$DOCLING_PDF_LIB_DIR" cargo run -q
    docling-pdf 0.1.0
    ```

On Windows, put the folder that holds `docling_pdf-0.1.dll` on `PATH` instead.

## System fonts

A PDF may name a font without embedding it. There is then nothing in the file to draw with, and the renderer
puts a font installed on the machine in its place. That is why the same document can render differently on two
machines, and why a container with no fonts in it renders text as empty boxes.

Install the usual desktop font packages for text, plus a font for Chinese, Japanese and Korean (CJK) documents:

| System | Packages |
|---|---|
| Debian, Ubuntu | `fonts-dejavu-core fonts-liberation2 fonts-freefont-ttf fonts-urw-base35 fonts-noto-core fonts-noto-cjk` |
| Fedora, RHEL | `dejavu-sans-fonts liberation-sans-fonts urw-base35-fonts google-noto-sans-fonts google-noto-sans-cjk-fonts` |

On Fedora and RHEL take the packages **without** `-vf-` in the name. The variable-font builds use an outline format
(CFF2) that the renderer's main font engine cannot read. Such a font is still drawn, through FreeType and without
text shaping, but the static build gives the better result.

Three environment variables choose the font that is put in place. Each names a font **file** (`.ttf`, `.otf`,
`.ttc`). It is tried before the built-in list of candidates. A path that does not exist, or that cannot be opened,
is skipped; it is not an error.

| Variable | Used for |
|---|---|
| `DOCLING_PDF_FALLBACK_FONT` | the general fallback, when a font name finds no font |
| `DOCLING_PDF_CJK_FALLBACK_FONT` | requests for a CJK font family (`/Batang`, `/SimSun`, `/MS Gothic`, ...) |
| `DOCLING_PDF_ARABIC_FALLBACK_FONT` | runs of Arabic script |

They choose only the font that is put in place. Before that, the renderer looks the font's name up among the
installed fonts, and a match there wins. So the same font file on every machine makes the substituted font the
same everywhere only when the machines have the same installed fonts too, or when the render option
`resolve_fonts` is off, which skips the name lookup ([rendering](../concepts/rendering.md#fonts)).

To see which file was chosen for each font, set the log level to info, for example
`docling_pdf.set_log_level(docling_pdf.LogLevel.info)` in Python.
