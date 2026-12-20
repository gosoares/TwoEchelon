#!/usr/bin/env python3
"""Runs set-partitioning replays: the solver solves only the SP phase over a pool saved by an earlier run.

Each job of the jobs file names an instance, the output file of an earlier run (saved with
--save-route-pools), the starting solution ("ils" or a solution file), an SP time limit in seconds and an
optional pool cap. Jobs run in parallel (one core each); the summary lists, per job, the final cost, the SP
status, the time of the first and of the last improving incumbent and the full incumbent trace.

Jobs file (JSON list), paths relative to --base-dir:
  [{"id": "...", "instance": "Set7/2e-300-10-3a", "pool": "pools/x.json", "start": "ils" | "bks/x.json",
    "sp_time": 180, "cap": 0, "bks": 1234.5, "model": "callbacks" | "arcflow" | "routes" | "routes6"}]
"""
import argparse
import json
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime
from pathlib import Path

LINE = re.compile(r"^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\] \[\w+\] (.*)$")


def parse_trace(log_file: Path) -> list[list[float]]:
    """Returns [[seconds since the SP start, incumbent cost], ...] from the solver log."""
    start = None
    trace: list[list[float]] = []
    if not log_file.exists():
        return trace
    for raw in log_file.read_text(errors="replace").splitlines():
        match = LINE.match(raw)
        if not match:
            continue
        stamp = datetime.strptime(match.group(1), "%Y-%m-%d %H:%M:%S").timestamp()
        text = match.group(2)
        if text.startswith("Starting set partitioning"):
            start = stamp
        elif text.startswith("SP: New incumbent:") and start is not None:
            trace.append([stamp - start, float(text.rsplit(":", 1)[1])])
    return trace


def run_job(job: dict, binary: Path, instances_dir: Path, base_dir: Path, out_dir: Path) -> dict:
    out_json = out_dir / f"{job['id']}.json"
    out_log = out_dir / f"{job['id']}.log"
    instance = instances_dir / f"{job['instance']}.dat"
    start = "ils" if job["start"] == "ils" else str(base_dir / job["start"])
    cmd = [
        str(binary), str(instance),
        "--replay-pool", str(base_dir / job["pool"]),
        "--replay-start", start,
        "--replay-sp-time", str(job["sp_time"]),
        "--replay-pool-cap", str(job.get("cap", 0)),
        "--replay-model", job.get("model", "callbacks"),
        "-s", "1", "-o", str(out_json),
    ]
    began = time.time()
    row = {"id": job["id"], "instance": job["instance"], "start": job["start"],
           "sp_time_limit_s": job["sp_time"], "cap": job.get("cap", 0), "bks": job.get("bks"),
           "model": job.get("model", "callbacks"), "nb_satellites": job.get("nb_satellites")}
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=job["sp_time"] + 900)
        row["rc"] = proc.returncode
        if proc.returncode != 0:
            row["error"] = (proc.stderr or proc.stdout)[-600:]
    except subprocess.TimeoutExpired:
        row["rc"] = 124
        row["error"] = "timeout"
    row["wall_s"] = round(time.time() - began, 1)
    if out_json.exists():
        result = json.loads(out_json.read_text())
        for key in ("pool_saved_routes", "pool_used_routes", "start_cost", "sp_status", "sp_time_ms", "final_cost"):
            row[key] = result.get(key)
        row["figures"] = result.get("figures")
    trace = parse_trace(out_log)
    row["trace"] = trace
    row["first_improving_incumbent_s"] = trace[0][0] if trace else None
    row["last_improving_incumbent_s"] = trace[-1][0] if trace else None
    return row


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True)
    parser.add_argument("--instances-dir", required=True)
    parser.add_argument("--base-dir", required=True, help="directory with the jobs file, pools and start solutions")
    parser.add_argument("--jobs", required=True)
    parser.add_argument("--out-dir", required=True)
    parser.add_argument("--summary-out", required=True)
    parser.add_argument("--workers", type=int, default=12)
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    jobs = json.loads(Path(args.jobs).read_text())
    began = time.time()
    with ThreadPoolExecutor(max_workers=min(args.workers, 12)) as pool:
        rows = list(pool.map(
            lambda job: run_job(job, Path(args.binary), Path(args.instances_dir), Path(args.base_dir), out_dir),
            jobs,
        ))
    summary = {
        "n_jobs": len(rows),
        "n_failed": sum(1 for row in rows if row["rc"] != 0),
        "wall_time_s": round(time.time() - began, 1),
        "jobs": rows,
    }
    tmp = Path(args.summary_out + ".tmp")
    tmp.write_text(json.dumps(summary, indent=1))
    tmp.replace(args.summary_out)
    return 0 if summary["n_failed"] == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
