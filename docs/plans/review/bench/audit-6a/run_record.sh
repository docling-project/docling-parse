#!/bin/bash
# Restartable: each run skips the documents already marked "done" in its output.
set -euo pipefail
S="$(cd "$(dirname "$0")" && pwd)"
BO=~/.cache/huggingface/hub/datasets--docling-project--performance-dataset-bo767/snapshots/221c19e716d6ede5d18fd1560bc938ab19cc1a70/pdf
PY=${PY:-<dev>/docling_release/.venv/bin/python}
cd /tmp
"$PY" "$S/record_calls.py" "$BO" "$S/sample-docs.txt" 20 "$S/calls-default.jsonl"
"$PY" "$S/record_calls.py" "$BO" "$S/sample-docs.txt" 20 "$S/calls-serve.jsonl" serve
