#!/bin/sh
# build_release_archive.sh <platform> <tar.xz|zip>: the native install (Release, lib/ layout, the CLI included)
# packed as release-archives/docling-pdf-<version>-<platform>.<format>. Extra configure flags come from CMAKE_ARGS.
set -eu
platform=$1
format=$2
version=$(sed -n 's/^project(docling_pdf VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
name=docling-pdf-$version-$platform
# shellcheck disable=SC2086  # CMAKE_ARGS holds several flags
cmake -S . -B build-archive -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib ${CMAKE_ARGS:-}
cmake --build build-archive --config Release --parallel "${JOBS:-4}"
rm -rf "archive-stage" && cmake --install build-archive --config Release --prefix "archive-stage/$name"
mkdir -p release-archives
if [ "$format" = zip ]; then
  (cd archive-stage && cmake -E tar cf "../release-archives/$name.zip" --format=zip "$name")
else
  (cd archive-stage && cmake -E tar cJf "../release-archives/$name.tar.xz" --format=gnutar "$name")
fi
ls -l release-archives
