#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export PYTHONPATH="$PWD/package"
export DOCLING_PDF_RESOURCES="$PWD/package/docling_pdf/pdf_resources"
export PYTHONDONTWRITEBYTECODE=1
benchmark_python=${BENCHMARK_PYTHON:-<dev>/docling_release/.venv/bin/python}
"$benchmark_python" -c 'from importlib.metadata import version; assert version("docling-parse") == "7.28.0"'
printf '%s\n' 'rep client profile threads seconds rss_bytes pages cells utf8 text_crc x_sum y_sum image_px sampled_r consumer_seconds' > measurements.txt

run_profile() {
  local rep=$1 threads=$2 profile=$3
  shift 3
  local runtime row
  for runtime in "$@"; do
    if [ "$runtime" = cpp ]; then
      row=$(./client "$threads" "$profile" manifest.tsv)
    else
      row=$("$benchmark_python" client.py "$runtime" "$threads" "$profile" manifest.tsv)
    fi
    printf '%s %s\n' "$rep" "$row" | tee -a measurements.txt
  done
}

run_profile 1 1 text old new cpp
run_profile 1 12 render old new cpp
run_profile 1 1 render old new cpp
run_profile 2 12 text new cpp old
run_profile 2 12 render new cpp old
run_profile 3 12 render cpp old new
run_profile 3 12 text cpp old new
run_profile 4 12 text old new cpp
