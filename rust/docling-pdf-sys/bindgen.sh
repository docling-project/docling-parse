#!/bin/sh
# Regenerates src/bindings.rs from include/docling_pdf.h (scoping §4.2). The output is committed;
# the pinned generator is Ubuntu 24.04's bindgen 0.66.1, formatted by its rustfmt (apt: bindgen rustc rustfmt
# libclang-dev libc6-dev). Drift check: run it and `git diff --exit-code`.
set -e
here=$(cd "$(dirname "$0")" && pwd)
bindgen "$here/../../include/docling_pdf.h" \
  --rust-target 1.68 \
  --allowlist-function 'dpdf_.*' --allowlist-type 'dpdf_.*' --allowlist-var 'DPDF_.*' \
  --default-macro-constant-type signed \
  -o "$here/src/bindings.rs"
