#!/usr/bin/env bash
# Step 3a.1 baseline: launcher bundle, then O1 and probe extras. Restart-safe:
# finished extras carry a done marker; a broken launcher bundle is resumed with RECOVER_FROM.
set -uo pipefail
REPO="<repo>"
STATE=/tmp/step3a1/state
mkdir -p "$STATE"
cd "$REPO"
export DOCLING_PDF_RESOURCES="$REPO/docling_pdf/pdf_resources"
PDF=$HOME/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf

if [[ ! -f $STATE/launcher.done ]]; then
  if [[ -f $STATE/launcher.out ]]; then
    prev=$(cat "$STATE/launcher.out")
    echo "Resuming from $prev"
    out="$REPO/scratch-performance-recovery-$(date +%Y%m%d-%H%M%S)-3a1"
    RECOVER_FROM="$prev" OUT="$out" BENCHMARK_OUTPUT=full \
      bash scripts/benchmarking/refresh_performance_benchmarks.sh
  else
    out="$REPO/scratch-performance-refresh-$(date +%Y%m%d-%H%M%S)-3a1"
    echo "$out" > "$STATE/launcher.out"
    BUILD_MODE=clean THREADS=12 REPEATS=3 RUN_COMPARISON=-1 BENCHMARK_OUTPUT=full DATASET=bo767 \
      OUT="$out" bash scripts/benchmarking/refresh_performance_benchmarks.sh --memory-mode profile
  fi
  status=$?
  echo "$out" > "$STATE/launcher.out"
  [[ $status == 0 ]] || { echo "LAUNCHER FAILED $status"; exit $status; }
  touch "$STATE/launcher.done"
fi

EXTRA=/tmp/step3a1/extras
for shapes in true false; do
  for r in 1 2 3; do
    dir=$EXTRA/o1/keep-shapes-$shapes/r$r
    [[ -f $dir/done ]] && continue
    rm -rf "$dir"; mkdir -p "$dir"
    echo "O1 keep-shapes=$shapes r$r"
    .venv/bin/python scripts/benchmarking/_performance_memory.py --memory-mode peak \
      --output "$dir/memory.json" -- ./build/run_scaling.exe "$PDF" --recursive \
      --mode parse-without-bitmaps --threads 12 --max-concurrent-results 32 --scale 1 \
      --create-word-cells=true --create-line-cells=true --keep-shapes=$shapes \
      > "$dir/run.log" 2> "$dir/run.err" || { echo "O1 FAILED $shapes r$r"; exit 1; }
    touch "$dir/done"
  done
done

dir=$EXTRA/probe
if [[ ! -f $dir/done ]]; then
  rm -rf "$dir"; mkdir -p "$dir"
  echo "probe"
  /tmp/step3a1/build-native/probe_retained_memory "$PDF" 25 12 > "$dir/probe.log" 2> "$dir/probe.err" \
    || { echo "PROBE FAILED"; exit 1; }
  touch "$dir/done"
fi
echo "ALL DONE"
