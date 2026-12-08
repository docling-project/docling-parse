"""Run the throughput matrix: each configuration in a fresh process, order rotated per repetition.

Before each run it waits (up to --max-wait s) until the 1-minute load average is below --load-max and records it;
a run whose starting load was above the limit is repeated once.

  run_perf.py --out results.jsonl --reps 3 --threads 1,4,8,12 --workloads parse,render \
      --clients py-old=<python>:old,py-new-col=<python>:new-col,cpp=<binary> ...
"""

import argparse
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
STRAY = re.compile(r"python|Python|client|run_scaling|perf|bench|clang|/ld\b|cargo|rustc|pytest|make|cmake|ctest|node")


def busy_processes(min_cpu=30.0):
    """Other processes using CPU now (stray benchmark clients, builds), excluding this orchestrator."""
    out = subprocess.run(["ps", "-axo", "pid=,pcpu=,command="], capture_output=True, text=True).stdout
    busy = []
    for line in out.splitlines():
        pid, cpu, cmd = line.strip().split(None, 2)
        # system daemons (opendirectoryd, the endpoint agent, WindowServer) are always there; flag the work
        # another process could start: interpreters, benchmark clients, compilers, builds, tests
        if int(pid) != os.getpid() and float(cpu) >= min_cpu and STRAY.search(cmd):
            busy.append(f"{pid} {cpu}% {cmd[:120]}")
    return busy


def wait_quiet(load_max, max_wait):
    t0 = time.time()
    while (os.getloadavg()[0] > load_max or busy_processes()) and time.time() - t0 < max_wait:
        time.sleep(5)
    return os.getloadavg()[0]


def command(spec, workload, threads, a):
    if spec["kind"] == "cpp":
        return [spec["exe"], workload, str(threads), a.pdf_dir, a.files, a.schedule]
    cmd = [spec["python"], str(HERE / "perf_client.py"), "--impl", spec["impl"], "--workload", workload,
           "--threads", str(threads), "--pdf-dir", a.pdf_dir, "--files", a.files, "--schedule", a.schedule]
    if spec["impl"] == "old":
        cmd += ["--release", str(spec.get("release", 128))]
    return cmd


def parse_clients(s):
    out = {}
    for item in s.split(","):
        name, val = item.split("=", 1)
        if val.endswith(".exe") or "/perf_client_cpp" in val or val.endswith("perf_client"):
            out[name] = {"kind": "cpp", "exe": val}
        else:
            py, impl = val.rsplit(":", 1)
            rel = None
            if "@" in impl:
                impl, rel = impl.split("@")
            out[name] = {"kind": "py", "python": py, "impl": impl, **({"release": int(rel)} if rel else {})}
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--clients", required=True)
    ap.add_argument("--threads", default="1,4,8,12")
    ap.add_argument("--workloads", default="parse,render")
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--pdf-dir", required=True)
    ap.add_argument("--files", required=True)
    ap.add_argument("--schedule", default="perdoc")
    ap.add_argument("--load-max", type=float, default=3.0)
    ap.add_argument("--max-wait", type=float, default=120)
    a = ap.parse_args()
    clients = parse_clients(a.clients)
    configs = [(c, w, int(t)) for w in a.workloads.split(",") for t in a.threads.split(",") for c in clients]
    with open(a.out, "a") as out:
        for rep in range(a.reps):
            k = rep * max(1, len(clients) - 1)
            order = configs[k % len(configs):] + configs[:k % len(configs)]
            for name, w, t in order:
                for attempt in range(2):
                    load = wait_quiet(a.load_max, a.max_wait)
                    busy = busy_processes()
                    cmd = command(clients[name], w, t, a)
                    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
                    p = subprocess.run(cmd, capture_output=True, text=True, env=env)
                    line = (p.stdout.strip().splitlines() or ["{}"])[-1]
                    try:
                        rec = json.loads(line)
                    except json.JSONDecodeError:
                        rec = {"error": p.stderr[-2000:]}
                    rec.update(name=name, rep=rep, attempt=attempt, load_before=round(load, 2), rc=p.returncode,
                               busy_before=busy)
                    if p.returncode:
                        rec["stderr"] = p.stderr[-1500:]
                    out.write(json.dumps(rec) + "\n")
                    out.flush()
                    print(json.dumps({k: rec.get(k) for k in ("name", "workload", "threads", "rep", "pages",
                                                              "wall_s", "pages_per_s", "cpu_s", "peak_rss_mib",
                                                              "load_before", "rc")}), flush=True)
                    if load <= a.load_max and not busy:
                        break


if __name__ == "__main__":
    main()
