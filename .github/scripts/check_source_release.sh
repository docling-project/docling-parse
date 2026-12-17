#!/bin/sh
# Builds the offline source release and checks it: check_source_release.sh <docling-pdf-<v>.tar.xz>
# Run it with no network and no Python (a container with only a C/C++ compiler, make, CMake and zlib, plus the
# system fonts and a German locale for the render and locale tests):
# configure, build, ctest serially, install, then the installed CLI's --version and one text call with no
# resource override, from another folder.
set -eu
tarball=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
work=${WORK:-/tmp/source-release-check}
rm -rf "$work" && mkdir -p "$work" && cd "$work"
if command -v python3 >/dev/null || command -v python >/dev/null; then echo "Python is installed"; exit 1; fi
cmake -E tar xf "$tarball"  # CMake reads .tar.xz itself: no xz tool needed
src=$(echo "$work"/docling-pdf-*)
cmake -S "$src" -B build -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_THREADED_TESTS=ON  # the ctests
cmake --build build --parallel "${JOBS:-4}"
ctest --test-dir build --no-tests=error --output-on-failure -j1
cmake --install build --prefix "$work/prefix"
cp "$src/tests/conformance/slice.pdf" "$work/slice.pdf"
rm -rf "$src" build
cd /
unset DOCLING_PDF_RESOURCES
"$work/prefix/bin/docling-pdf" --version
"$work/prefix/bin/docling-pdf" text "$work/slice.pdf" > "$work/slice.txt"
test -s "$work/slice.txt"
head -c 300 "$work/slice.txt"; echo
echo "source release check passed"
