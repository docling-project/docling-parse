#!/bin/bash
# The audit's runs, in the order they were made. Environments under /tmp/audit-runtime (report §1):
#   venv-old (7.28.0 wheel), venv-new (HEAD wheel), venv-both (both, + docling-core), venv-oldlocal (2c1d106 built
#   locally), cpp/perf_client (perf_client.cpp against the venv-new libdocling_pdf.dylib).
set -euo pipefail
A=/tmp/audit-runtime
S="$(cd "$(dirname "$0")" && pwd)"
REG="<repo>"/tests/data/regression
BO=~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf
PY_OLD=$A/venv-old/bin/python PY_NEW=$A/venv-new/bin/python PY_BOTH=$A/venv-both/bin/python
PY_OLDLOCAL=$A/venv-oldlocal/bin/python CPP=$A/cpp/perf_client

step=${1:-all}

# 1. output parity (differential, both libraries in one process); untimed, so it may run in parallel
if [[ $step == all || $step == parity ]]; then
  $PY_BOTH -I "$S/parity_selfcheck.py" "$REG/10003567098752154021-14.pdf"
  $PY_BOTH -I "$S/parity.py" --pdf-dir "$REG" --out $A/parity-regression-render.jsonl --mode render --threads 8
  $PY_BOTH -I "$S/parity.py" --pdf-dir "$REG" --out $A/parity-regression-defaults.jsonl --mode defaults --threads 4
  $PY_BOTH -I "$S/parity.py" --pdf-dir "$BO" --files "$S/bo767-parity.txt" --out $A/parity-bo767-render.jsonl \
    --mode render --threads 4
  for f in $A/parity-regression-render $A/parity-regression-defaults $A/parity-bo767-render; do
    $PY_BOTH -I "$S/parity_summary.py" "$f.jsonl" > "$f.summary.txt"
  done
  # the two pages docling-core's 20 MB guard refused, again with a larger limit
  echo ga-drivers-manual-2023-2024.pdf > $A/one2.txt; echo 1165395.pdf > $A/one.txt
  DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000 $PY_BOTH -I "$S/parity.py" --pdf-dir "$REG" --files $A/one2.txt \
    --out $A/parity-reg-ga.jsonl --mode render --threads 4 --max-pages 16
  DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000 $PY_BOTH -I "$S/parity.py" --pdf-dir "$BO" --files $A/one.txt \
    --out $A/parity-bo767-1165395.jsonl --mode render --threads 4
  # every hyperlink of the documents with a link difference, through the old model's URL type
  $PY_BOTH -I "$S/link_check.py" "$REG" $A/linkdocs-reg.txt
  $PY_BOTH -I "$S/link_check.py" "$BO" $A/linkdocs-bo.txt
fi

# 2. throughput matrix on the bo767 sample (38 documents, 3,683 pages), one parser per document as Docling does
if [[ $step == all || $step == perf ]]; then
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-main.jsonl --reps 3 --threads 1,4,8,12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --load-max 6 --max-wait 90 \
    --clients "py-old=$PY_OLD:old,py-new-col=$PY_NEW:new-col,py-new-row=$PY_NEW:new-row,cpp=$CPP"
  $PY_BOTH -I "$S/perf_summary.py" $A/perf-main.jsonl > $A/perf-main.summary.txt
fi

# 3. controls, the adapter, all documents in one run, at 12 threads; then the micro-measurements
if [[ $step == all || $step == controls ]]; then
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-controls.jsonl --reps 3 --threads 12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --load-max 6 --max-wait 90 \
    --clients "py-old-release0=$PY_OLD:old@0,py-oldlocal=$PY_OLDLOCAL:old,py-new-adapter=$PY_BOTH:new-adapter,py-new-adapter-construct=$PY_BOTH:new-adapter-construct"
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-alldocs.jsonl --reps 3 --threads 12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --schedule all --load-max 6 --max-wait 90 \
    --clients "py-old=$PY_OLD:old,py-new-col=$PY_NEW:new-col,cpp=$CPP"
  $PY_BOTH -I "$S/adapter_bench.py" --pdf-dir "$BO" --files "$S/bo767-sample.txt" --max-pages 1500 > $A/adapter-bench.json
  # the old client re-run with every import outside the timer, then the adapter (report §3.3, §4)
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-old-fixed.jsonl --reps 3 --threads 1,4,8,12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --load-max 6 --max-wait 90 --clients "py-old=$PY_OLD:old"
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-adapter-fixed.jsonl --reps 3 --threads 12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --load-max 6 --max-wait 90 \
    --clients "py-new-col=$PY_NEW:new-col,py-new-adapter=$PY_BOTH:new-adapter,py-new-adapter-construct=$PY_BOTH:new-adapter-construct,py-old-release0=$PY_OLD:old@0"
  # quiet re-run of the 12-thread headline (report §3.5)
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-quiet.jsonl --reps 3 --threads 12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --load-max 4.5 --max-wait 75 \
    --clients "py-old=$PY_OLD:old,py-new-col=$PY_NEW:new-col,py-new-row=$PY_NEW:new-row,cpp=$CPP,py-new-adapter=$PY_BOTH:new-adapter"
  $PY_BOTH -I "$S/run_perf.py" --out $A/perf-quiet-alldocs.jsonl --reps 3 --threads 12 --workloads parse,render \
    --pdf-dir "$BO" --files "$S/bo767-sample.txt" --schedule all --load-max 4.5 --max-wait 75 \
    --clients "py-old=$PY_OLD:old,py-new-col=$PY_NEW:new-col,cpp=$CPP"
  for sc in 2.0 3.0; do for impl in old new new-cached; do
    PY=$PY_NEW; [[ $impl == old ]] && PY=$PY_OLD
    $PY -I "$S/crop_bench.py" --impl $impl --pdf-dir "$BO" --files "$S/profile-sample.txt" --max-pages 150 --scale $sc
  done; done
  for impl in old new-col new-row; do
    PY=$PY_NEW; [[ $impl == old ]] && PY=$PY_OLD
    for w in parse render; do
      $PY -I "$S/perf_client.py" --impl $impl --workload $w --threads 12 --pdf-dir "$BO" \
        --files "$S/profile-sample.txt" --profile $A/prof-$impl-$w.pstats
      $PY -I "$S/profile_top.py" $A/prof-$impl-$w.pstats 20 > $A/prof-$impl-$w.txt
    done
  done
fi
