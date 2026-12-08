#!/bin/bash
# Timed replay of the recorded Docling requests; 3 fresh processes per (call set, impl), order rotated.
# Restartable: rows already in replay.tsv are skipped. Uses HEAD f8ff92f's module as built by the through-5b
# audit (/tmp/docling-pdf-through-5b-perf/package, dylib sha256 adb8c298...) and the 7.28.0 wheel in
# docling_release's venv. Run nothing else meanwhile.
set -euo pipefail
S="$(cd "$(dirname "$0")" && pwd)"
BO=~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf
PY=${PY:-<dev>/docling_release/.venv/bin/python}
PKG=${PKG:-/tmp/docling-pdf-through-5b-perf/package}
export PYTHONPATH=$PKG DOCLING_PDF_RESOURCES=$PKG/docling_pdf/pdf_resources PYTHONDONTWRITEBYTECODE=1
OUT=$S/replay.tsv; touch "$OUT"
impls=(old new-crop new-slice new-np)
cd /tmp
for rep in 1 2 3; do
  for set in default serve; do
    for k in 0 1 2 3; do
      impl=${impls[$(( (k + rep) % 4 ))]}
      grep -q "^$set	$rep	$impl	" "$OUT" && continue
      row=$("$PY" "$S/replay_bench.py" --impl "$impl" --calls "$S/calls-$set.jsonl" --pdf-dir "$BO" --threads 4)
      printf '%s\t%s\t%s\t%s\n' "$set" "$rep" "$impl" "$row" >> "$OUT"
    done
  done
done
