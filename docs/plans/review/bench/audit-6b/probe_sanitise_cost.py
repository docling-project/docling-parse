"""HEAD: share of decode time spent in sanitise_contents (the line-cell build do_sanitization switches on),
also when the caller did not ask for line cells. venv-both python, -I."""
import json, pathlib
from collections import Counter
import docling_pdf._native as n
REG = pathlib.Path("<repo>/.references/docling-pdf-dataset/regression")
files = sorted(REG.glob("*.pdf"))[::5][:60]
for lines in (True, False):
    tot = Counter()
    with n.Parser(threads=4) as p:
        reqs = []
        for f in files:
            try:
                d = p.load(n.Source.from_file(str(f)))
            except Exception:
                continue
            reqs.append(n.PageRequest.range(d, 1, min(3, p.page_count(d)), create_line_cells=lines))
        with p.run(reqs) as run:
            for r in run:
                if not r: continue
                tm = r.page.timings()
                for k, s in zip(tm.key(), tm.seconds):
                    if k in ("decode_page", "sanitise_contents", "create_line_cells", "create_word_cells"):
                        tot[k] += s
                tot["pages"] += 1
    print(json.dumps({"create_line_cells": lines, **{k: round(v, 3) for k, v in tot.items()}}))
