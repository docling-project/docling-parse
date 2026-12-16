#!/bin/bash
# Every declared docling-pdf version must equal pyproject.toml's (release.sh writes them all).
set -euo pipefail
v=$(sed -n 's/^version = "\(.*\)"$/\1/p' pyproject.toml | head -n 1)
bad=0
need() { grep -qxF "$2" "$1" || { echo "$1: no line '$2'" >&2; bad=1; }; }
need CMakeLists.txt "project(docling_pdf VERSION $v LANGUAGES CXX C)"
need rust/Cargo.toml "version = \"$v\""
need rust/docling-pdf/Cargo.toml "docling-pdf-sys = { path = \"../docling-pdf-sys\", version = \"$v\" }"
n=$(grep -A1 -E '^name = "docling-pdf(-sys)?"$' rust/Cargo.lock | grep -cxF "version = \"$v\"" || true)
[ "$n" = 2 ] || { echo "rust/Cargo.lock: $n of 2 workspace packages at $v" >&2; bad=1; }
n=$(grep -A1 -xF 'name = "docling-pdf"' uv.lock | grep -cxF "version = \"$v\"" || true)
[ "$n" = 1 ] || { echo "uv.lock: docling-pdf is not at $v" >&2; bad=1; }
[ "$bad" = 0 ] && echo "all versions are $v"
exit "$bad"
