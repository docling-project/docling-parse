#!/bin/sh
# check_release_archive.sh <archive>: unpacks it into a fresh folder and runs its CLI from there with no resource
# override (L291 (1)): --version and one text call. With CHECK_IMAGE set, the CLI runs in that container, offline.
set -eu
archive=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
rm -rf archive-check && mkdir archive-check
(cd archive-check && cmake -E tar xf "$archive")
cp tests/conformance/slice.pdf archive-check/
root=$(basename "$archive"); root=${root%.tar.xz}; root=${root%.zip}
run='set -eu; unset DOCLING_PDF_RESOURCES; cd "$1"; ./'$root'/bin/docling-pdf --version;
     ./'$root'/bin/docling-pdf text slice.pdf > "${TMPDIR:-/tmp}/slice.txt"; test -s "${TMPDIR:-/tmp}/slice.txt";
     echo "archive check passed"'
if [ -n "${CHECK_IMAGE:-}" ]; then
  docker run --rm --network none -v "$PWD/archive-check:/check:ro" "$CHECK_IMAGE" sh -c "$run" sh /check
else
  sh -c "$run" sh "$PWD/archive-check"
fi
