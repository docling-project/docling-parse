"""Median (min-max) ms/page of the image requests per (call set, impl) from replay.tsv."""
import collections, json, statistics, sys
rows = collections.defaultdict(list)
for l in open(sys.argv[1]):
    s, rep, impl, js = l.rstrip("\n").split("\t", 3)
    rows[(s, impl)].append(json.loads(js))
for (s, impl), rs in sorted(rows.items()):
    tot = [r["ms_per_page_total"] for r in rs]
    kinds = sorted(rs[0]["ms_per_page_by_kind"])
    per = {k: statistics.median(r["ms_per_request_by_kind"][k] for r in rs) for k in kinds}
    perpage = {k: statistics.median(r["ms_per_page_by_kind"][k] for r in rs) for k in kinds}
    print(f"{s:8} {impl:10} n={len(rs)} ms/page {statistics.median(tot):6.2f} ({min(tot):.2f}-{max(tot):.2f})  "
          f"per-page by kind {perpage}  per-request {per}  requests {rs[0]['requests']} pages {rs[0]['pages']}")
