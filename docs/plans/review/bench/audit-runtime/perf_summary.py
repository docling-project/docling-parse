"""Medians per (client, workload, threads) from run_perf.py output, and the ratios the audit reports."""

import json
import sys
from collections import defaultdict
from statistics import median


def main(paths):
    rows = [json.loads(l) for p in paths for l in open(p) if l.strip()]
    bad = [r for r in rows if r.get("rc") or "pages" not in r]
    for r in bad:
        print("FAILED RUN:", r.get("name"), r.get("workload"), r.get("threads"), (r.get("stderr") or "")[-300:])
    # keep the quiet attempt of each repetition (the last attempt run)
    last = {}
    for r in rows:
        if r.get("rc") or "pages" not in r:
            continue
        last[(r["name"], r["workload"], r["threads"], r.get("schedule"), r["rep"])] = r
    g = defaultdict(list)
    for (name, w, t, sch, rep), r in last.items():
        g[(name, w, t, sch)].append(r)
    med = {}
    print(f"{'client':26} {'wl':6} {'thr':>3} {'sch':6} {'n':>2} {'pages':>5} {'pages/s':>8} {'(min-max)':>15} "
          f"{'wall s':>7} {'cpu s':>7} {'cpu/wall':>8} {'main cpu':>8} {'wait':>6} {'RSS MiB':>8} {'load':>5}")
    for k in sorted(g, key=lambda k: (k[1], k[3] or "", k[2], k[0])):
        rs = g[k]
        pps = [r["pages_per_s"] for r in rs]
        m = {f: median(r[f] for r in rs) for f in ("pages_per_s", "wall_s", "cpu_s", "peak_rss_mib")}
        m["main"] = median(r.get("main_thread_cpu_s", float("nan")) for r in rs)
        m["wait"] = median(r.get("wait_s", float("nan")) for r in rs)
        med[k] = m
        print(f"{k[0]:26} {k[1]:6} {k[2]:>3} {k[3] or '':6} {len(rs):>2} {rs[0]['pages']:>5} {m['pages_per_s']:>8.1f} "
              f"{min(pps):>7.1f}-{max(pps):<7.1f} {m['wall_s']:>7.2f} {m['cpu_s']:>7.1f} "
              f"{m['cpu_s'] / m['wall_s']:>8.2f} {m['main']:>8.2f} {m['wait']:>6.2f} {m['peak_rss_mib']:>8.0f} "
              f"{max(r['load_before'] for r in rs):>5.1f}")
    print("\nratios of median pages/s")
    for (name, w, t, sch), m in sorted(med.items(), key=lambda kv: (kv[0][1], kv[0][3] or "", kv[0][2], kv[0][0])):
        if name not in ("py-new-col", "py-new-row"):
            continue
        old = med.get(("py-old", w, t, sch))
        cpp = med.get(("cpp", w, t, sch))
        s = f"{name:12} {w:6} t={t:<2} {sch or '':6}"
        if old:
            s += f"  new/old-py = {m['pages_per_s'] / old['pages_per_s']:.2f}x"
        if cpp:
            s += f"  new-py/cpp = {m['pages_per_s'] / cpp['pages_per_s']:.1%}"
        print(s)
    for (name, w, t, sch), m in sorted(med.items()):
        if name == "cpp":
            old = med.get(("py-old", w, t, sch))
            if old:
                print(f"cpp          {w:6} t={t:<2} {sch or '':6}  cpp/old-py = {m['pages_per_s'] / old['pages_per_s']:.2f}x")


if __name__ == "__main__" and "--md" not in sys.argv:
    main(sys.argv[1:])


def markdown(paths):
    """The headline table: median pages/s (min-max), CPU s, peak RSS per client and thread count."""
    rows = [json.loads(l) for p in paths for l in open(p) if l.strip()]
    last = {}
    for r in rows:
        if not r.get("rc") and "pages" in r:
            last[(r["name"], r["workload"], r["threads"], r.get("schedule"), r["rep"])] = r
    g = defaultdict(list)
    for (name, w, t, sch, rep), r in last.items():
        g[(name, w, t)].append(r)
    names = [n for n in ("py-old", "py-new-col", "py-new-row", "cpp") if any(k[0] == n for k in g)]
    for w in ("parse", "render"):
        print(f"\n**{w}** — median pages/s (min–max), CPU s, peak RSS MiB; n = runs\n")
        print("| threads | " + " | ".join(names) + " | new-col / old | new-col / C++ | new-row / C++ |")
        print("|---" * (len(names) + 4) + "|")
        for t in sorted({k[2] for k in g if k[1] == w}):
            cells, med = [], {}
            for n in names:
                rs = g.get((n, w, t), [])
                if not rs:
                    cells.append("–")
                    continue
                pps = [r["pages_per_s"] for r in rs]
                med[n] = median(pps)
                cells.append(f"{med[n]:.0f} ({min(pps):.0f}–{max(pps):.0f}), {median(r['cpu_s'] for r in rs):.0f} s, "
                             f"{median(r['peak_rss_mib'] for r in rs):.0f} MiB, n={len(rs)}")
            ratio = lambda a, b: f"{med[a] / med[b]:.2f}x" if a in med and b in med else "–"  # noqa: E731
            pct = lambda a, b: f"{med[a] / med[b]:.1%}" if a in med and b in med else "–"  # noqa: E731
            print(f"| {t} | " + " | ".join(cells) + f" | {ratio('py-new-col', 'py-old')} | "
                  f"{pct('py-new-col', 'cpp')} | {pct('py-new-row', 'cpp')} |")


if __name__ == "__main__" and "--md" in sys.argv:
    markdown([a for a in sys.argv[1:] if a != "--md"])
