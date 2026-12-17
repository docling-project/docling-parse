# Development

This section is for people who change docling-pdf itself. To use the library, see
[Installation](../getting_started/installation.md).

Read [CONTRIBUTING.md](https://github.com/docling-project/docling-pdf/blob/main/CONTRIBUTING.md) before you open a
pull request: it says what evidence a change needs and how to sign off your commits.

The pages in this section:

- [Building](building.md): the Python build, the native build and their options.
- [Testing](testing.md): the Python tests, the native tests, the Rust tests and the style checks.
- [Benchmarking](benchmarking.md): the speed and quality measurement tools.
- [Releasing](releasing.md): how a release is made.
- [Maintainers](maintainers.md): how maintainers update the regression references of a contributed pull request.
- The rules for changing the C API are in [the API specification, §1.6](../api/spec.md#16-abi-evolution).

## Set up a developer machine

Every system needs:

- [uv](https://docs.astral.sh/uv/getting-started/installation/), which installs Python and the Python tools,
- CMake 3.27 or newer (4.2 or newer on Windows),
- a C++20 compiler,
- git,
- for the Rust crates, a Rust toolchain from [rustup](https://rustup.rs): Rust 1.75 or newer.

Then clone the repository and build the package into a virtual environment, with every development tool:

```sh
git clone https://github.com/docling-project/docling-pdf.git
cd docling-pdf
uv sync
```

`uv sync` builds the native library, so the first run takes a few minutes.

<!-- not-final: packaging | the clone command names docling-pdf, which exists only after the owner renames docling-parse (L353); recheck it then -->

### macOS

Install the command line tools of Xcode, which bring Clang and git, and CMake, for example from Homebrew:

```sh
xcode-select --install
brew install cmake uv
```

### Linux

On Debian or Ubuntu:

```sh
sudo apt-get install build-essential cmake git zlib1g-dev
```

On Fedora or RHEL:

```sh
sudo dnf install gcc-c++ make cmake git zlib-ng-compat-devel
```

Install the [system fonts](../getting_started/installation.md#system-fonts) too: the render tests compare against
images made with them.

### Windows

Install Visual Studio with the "Desktop development with C++" workload, git and uv. The build also needs:

- the [NASM](https://www.nasm.us) assembler on `PATH` (for the JPEG library),
- zlib, which the build does not bundle. The release builds use the
  [zlib-ng](https://github.com/zlib-ng/zlib-ng/releases) "compat" package and pass it to CMake through
  `CMAKE_ARGS`, for example
  `-DZLIB_ROOT=C:/zlib-ng -DZLIB_LIBRARY=C:/zlib-ng/lib/zlibstatic.lib -DZLIB_INCLUDE_DIR=C:/zlib-ng/include`.

The steps that build the release wheels, in `.github/workflows/wheels.yml`, are the reference setup for Windows on
x86-64 and on ARM64.
