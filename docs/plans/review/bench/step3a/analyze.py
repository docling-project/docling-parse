"""Summarise the step 3a.1 baseline: gate ratio, RSS, O1 and the probe."""
import csv, json, re, statistics, sys
from pathlib import Path

bundle = Path(sys.argv[1]); extras = Path("/tmp/step3a1/extras")
PAGES = 54730

def med_range(v):
    return statistics.median(v), min(v), max(v)

def fmt(name, v, unit=""):
    m, lo, hi = med_range(v)
    return f"{name}: median {m:.3f}{unit} (range {lo:.3f}-{hi:.3f}); raw {', '.join(f'{x:.3f}' for x in v)}"

def rss(path):
    return json.loads(path.read_text())["peak_rss_bytes"] / 2**30

out = {}
native, replay, nrss, rrss, ronly, ronly_rss = {}, {}, {}, {}, {}, {}
for r in (1, 2, 3):
    for prof, wall, mem in (("render-with-text", native, nrss), ("render-only", ronly, ronly_rss)):
        log = (bundle / f"native/{prof}/r{r}/t12.log").read_text()
        wall[r] = float(re.search(r"wall_s: ([\d.]+)", log)[1])
        mem[r] = rss(bundle / f"native/{prof}/r{r}/t12.memory.json")
    rep = json.loads((bundle / f"replay/r{r}/t12/report.json").read_text())
    docs = rep["runs"][0]["documents"]
    assert sum(d["pages"] for d in docs) == PAGES
    replay[r] = sum(d["total_s"] for d in docs)
    rrss[r] = rss(bundle / f"replay/r{r}/t12.memory.json")

lines = []
lines.append(fmt("C++ render-with-text wall_s", list(native.values()), " s"))
lines.append(fmt("C++ render-only wall_s", list(ronly.values()), " s"))
lines.append(fmt("Python replay wall_s", list(replay.values()), " s"))
lines.append(fmt("C++ render-with-text pages/s", [PAGES / v for v in native.values()]))
lines.append(fmt("Python replay pages/s", [PAGES / v for v in replay.values()]))
ratios = [native[r] / replay[r] for r in (1, 2, 3)]
lines.append(fmt("Python/C++ throughput ratio (paired by repetition)", ratios))
lines.append(f"ratio of medians: {statistics.median(native.values()) / statistics.median(replay.values()):.3f}")
lines.append(fmt("C++ render-with-text peak RSS", list(nrss.values()), " GiB"))
lines.append(fmt("C++ render-only peak RSS", list(ronly_rss.values()), " GiB"))
lines.append(fmt("Python replay peak RSS", list(rrss.values()), " GiB"))

for shapes in ("true", "false"):
    walls, mems = [], []
    for r in (1, 2, 3):
        d = extras / f"o1/keep-shapes-{shapes}/r{r}"
        walls.append(float(re.search(r"threads=12: ([\d.]+)s", (d / "run.log").read_text())[1]))
        mems.append(rss(d / "memory.json"))
    lines.append(fmt(f"O1 parse keep-shapes={shapes} wall_s", walls, " s"))
    lines.append(fmt(f"O1 parse keep-shapes={shapes} peak RSS", mems, " GiB"))
probe = (extras / "probe/probe.log").read_text().strip().splitlines()[-1]
lines.append("probe: " + probe)
print("\n".join(lines))
