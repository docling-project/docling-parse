Audit 6c probes (rotated text cells). Environments from bench/audit-runtime/run_all.sh, under /tmp/audit-runtime:
venv-new = docling-pdf wheel built from 80969cf (no code change since c002716, so equal to HEAD's code);
venv-both = that wheel + PyPI docling-parse 7.28.0 + docling-core 2.110.0.
  venv-new/bin/python -I scan_rotated.py  tests/data/regression > scan-regression.txt   # word baseline angles, unordered boxes
  venv-new/bin/python -I rotate_pages.py  tests/data/regression > rotate-pages.txt      # unordered x0..y1 per /Rotate
  venv-new/bin/python -I unordered_probe.py <pdf>...            > unordered-probe.txt
  venv-new/bin/python -I find_idx.py <pdf> <n>                                           # pick rotated word indices
  venv-both/bin/python -I side_by_side.py <pdf> <page> <char|word|line> <index>  > side-by-side.txt
