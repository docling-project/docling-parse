"""Per-page backend image requests recorded by record_calls.py."""
import collections, json, sys
calls = collections.defaultdict(list); pages = set(); fail = []
for l in open(sys.argv[1]):
    r = json.loads(l)
    if r["kind"] == "call": calls[(r["doc"], r["page"])].append((r["scale"], r["crop"] is not None))
    elif r["kind"] == "page": pages.add((r["doc"], r["page"]))
    elif r["kind"] == "done" and "SUCCESS" not in r["status"]: fail.append(r)
kinds = collections.Counter(); per_page = collections.Counter(); crop_pages = 0; crops = 0; scaled_full = collections.Counter()
for k in pages:
    c = calls.get(k, [])
    kinds.update(c)
    n = sum(1 for s, cr in c if cr); crops += n; crop_pages += n > 0
    per_page[n] += 1
print("pages", len(pages), "docs not SUCCESS", len(fail))
print("calls by (scale, cropped):", dict(kinds))
print("pages with >=1 crop:", crop_pages, "crops total:", crops, "crops per page (all pages): %.2f" % (crops / len(pages)),
      "per cropped page: %.2f" % (crops / max(crop_pages, 1)))
print("histogram crops/page:", dict(sorted(per_page.items())))
