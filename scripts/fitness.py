#!/usr/bin/env python3
"""Fast fitness evaluator for the 2ECVRP solver (cascade tiers H/S/ref, holdout X).

Turns a solver variant into a scalar score plus per-instance diagnostics.
Deterministic contract: fixed screening set,
fixed seeds and flags. The screening list and weights below ARE the Tier
contract: changing them requires recalibration (see calibrate.py).

Levels:
  H   heuristic-only tier: fast flags + --no-sp (for changes to ILS components)
  S   SP tier: fast flags with SP enabled (for SP-affecting changes); adds
      SP status/time and RSS peak to the diagnostics
  ref reference profile: standard literature limits (60s small / 900s large),
      SP on, solver defaults (used by calibration and final validation)
  L   large instances with the real search configuration (default restarts and
      stagnation limit, set partitioning on) but a shortened time limit: the
      regime of the standard-limit runs on 200-300 customers, where the H and S
      profiles (3 restarts, stagnation 100) behave differently
  X   holdout: the S profile on 40 instances that are NOT in the screening set
      (a fixed stratified sample of the other sets, equal weights), to check
      that a change generalises beyond the 18 screening instances
"""
from __future__ import annotations

import argparse
import csv
import json
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, asdict, field
from datetime import datetime
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BINARY = PROJECT_ROOT / "out" / "build" / "release" / "2ECVRP"
INSTANCES_DIR = PROJECT_ROOT / "instances"
BKS_CSV = INSTANCES_DIR / "bks.csv"

# --- Screening set (Tier contract v1) -----------------------------------------
# Discriminating instances (where the current solver has gap vs bks.csv) plus
# two small sanity gates (a variant that regresses where today is near-perfect
# is bad even if it wins on the hard sets). Weights follow the loop targets:
# Set7 (main target) > Set5 > Set6a > Set4 > sanity.
SCREENING: list[tuple[str, str, float]] = [
    ("Set2a", "E-n33-k4-s4-5", 1.0),   # sanity gate
    ("Set3", "E-n51-k5-s40-41", 1.0),  # sanity gate
    ("Set4a", "Instance50-45", 1.0),   # current worst case (1.25%)
    ("Set4a", "Instance50-29", 1.0),
    ("Set4b", "Instance50-27", 1.0),   # current worst case (1.10%)
    ("Set5", "100-10-1", 2.0),
    ("Set5", "100-10-1b", 2.0),
    ("Set5", "200-10-1", 2.0),
    ("Set5", "200-10-3", 2.0),
    ("Set6a", "C-n76-6", 1.5),
    ("Set6a", "A-n101-4", 1.5),
    ("Set6a", "B-n76-5", 1.5),
    ("Set7", "2e-100-5-1c", 3.0),
    ("Set7", "2e-100-10-1c", 3.0),
    ("Set7", "2e-100-10-4a", 3.0),
    ("Set7", "2e-200-15-1a", 3.0),
    ("Set7", "2e-200-15-2a", 3.0),
    ("Set7", "2e-200-15-4a", 3.0),
]
# --- Holdout set (level X) ------------------------------------------------------
# Fixed stratified sample (random.Random(2026) per set, sorted names) of instances
# outside SCREENING and outside Set6b; equal weights. Used only to check that a
# change generalises; never to select among variants.
HOLDOUT: list[tuple[str, str, float]] = [
    ("Set2a", "E-n22-k4-s11-12", 1.0),
    ("Set2a", "E-n22-k4-s9-19", 1.0),
    ("Set2b", "E-n51-k5-s11-19-27-47", 1.0),
    ("Set2b", "E-n51-k5-s6-12", 1.0),
    ("Set2b", "E-n51-k5-s6-12-32-37", 1.0),
    ("Set2c", "E-n51-k5-s4-46", 1.0),
    ("Set2c", "E-n51-k5-s6-12", 1.0),
    ("Set2c", "E-n51-k5-s6-12-32-37", 1.0),
    ("Set3", "E-n51-k5-s12-43", 1.0),
    ("Set3", "E-n51-k5-s13-19", 1.0),
    ("Set3", "E-n51-k5-s13-44", 1.0),
    ("Set3", "E-n51-k5-s39-41", 1.0),
    ("Set4a", "Instance50-1", 1.0),
    ("Set4a", "Instance50-14", 1.0),
    ("Set4a", "Instance50-16", 1.0),
    ("Set4a", "Instance50-23", 1.0),
    ("Set4a", "Instance50-47", 1.0),
    ("Set4b", "Instance50-1", 1.0),
    ("Set4b", "Instance50-15", 1.0),
    ("Set4b", "Instance50-26", 1.0),
    ("Set4b", "Instance50-36", 1.0),
    ("Set4b", "Instance50-9", 1.0),
    ("Set5", "100-5-1b", 1.0),
    ("Set5", "100-5-2b", 1.0),
    ("Set5", "200-10-1b", 1.0),
    ("Set5", "200-10-2b", 1.0),
    ("Set5", "200-10-3b", 1.0),
    ("Set6a", "A-n76-5", 1.0),
    ("Set6a", "B-n101-4", 1.0),
    ("Set6a", "B-n51-4", 1.0),
    ("Set6a", "B-n51-5", 1.0),
    ("Set7", "2e-100-5-3c", 1.0),
    ("Set7", "2e-100-5-4a", 1.0),
    ("Set7", "2e-300-10-1a", 1.0),
    ("Set7", "2e-300-10-1b", 1.0),
    ("Set7", "2e-300-10-2a", 1.0),
    ("Set7", "2e-300-10-4c", 1.0),
    ("Set7", "2e-300-15-1b", 1.0),
    ("Set7", "2e-300-15-1c", 1.0),
    ("Set7", "2e-300-15-3b", 1.0),
]
# --- Large set (level L) -----------------------------------------------------------
# 200-300 customer instances: 5 from the screening set plus 4 Set7 instances with
# 300 customers that are in neither SCREENING nor HOLDOUT. Equal weights.
LARGE: list[tuple[str, str, float]] = [
    ("Set5", "200-10-1", 1.0),
    ("Set5", "200-10-3", 1.0),
    ("Set7", "2e-200-15-1a", 1.0),
    ("Set7", "2e-200-15-2a", 1.0),
    ("Set7", "2e-200-15-4a", 1.0),
    ("Set7", "2e-300-10-1c", 1.0),
    ("Set7", "2e-300-10-2b", 1.0),
    ("Set7", "2e-300-10-3a", 1.0),
    ("Set7", "2e-300-15-4a", 1.0),
]
LARGE_SETS = {"Set5", "Set6a", "Set7"}  # standard limit 900s, others 60s
SANITY_SETS = {"Set2a", "Set2b", "Set2c", "Set3"}
SANITY_GATE_GAP = 3.0  # % — flag if a sanity instance's MEAN gap regresses beyond this
SANITY_GATE_MAX_SEED = 6.0  # % — catastrophic guard: any single seed beyond this flags
# (v3, 2026-12-02: per-seed 3.0% was a hair-trigger — Set3/E-n51-k5-s40-41 sits at
# ~2.3% mean at Tier H with seeds near 3.0%, so the per-seed rule rejected 6/6
# improving changes in an early batch on seed noise alone.
# Mean-based gate keeps genuine regressions and catastrophic seeds flagged.
# History: raised from 0.5% on 2026-11-30; per-seed 3.0% until 2026-12-02.)
FAILED_GAP = 25.0     # % — gap assigned to crashed/invalid/timeout instances

PROFILES = {
    "H": {
        "flags": ["-t", "30", "-m", "3", "-n", "100", "--no-sp"],
        "workers": 8,       # light: no CPLEX in the process
        "timeout_margin": 45,
    },
    "S": {
        "flags": ["-t", "60", "-m", "3", "-n", "100"],
        "workers": 3,       # memory-bound: SP over pools from ~48s ILS
        "timeout_margin": 90,
    },
    "L": {
        "flags": ["-t", "150"],  # default restarts (80) and stagnation limit (800)
        "workers": 3,
        "timeout_margin": 120,
        "instances": "LARGE",
    },
    "X": {
        "flags": ["-t", "60", "-m", "3", "-n", "100"],
        "workers": 3,
        "timeout_margin": 90,
        "instances": "HOLDOUT",
    },
    "ref": {
        "flags": [],        # standard limits per size, SP on, solver defaults
        "per_size_limit": True,
        "workers": 3,       # memory-bound (SP on 900s instances)
        "timeout_margin": 180,
    },
}


def load_bks() -> dict[tuple[str, str], float]:
    bks: dict[tuple[str, str], float] = {}
    with BKS_CSV.open() as f:
        for row in csv.DictReader(f):
            bks[(row["set"], row["name"])] = float(row["bks"])
    return bks


def instance_path(sol_set: str, name: str) -> Path:
    return INSTANCES_DIR / sol_set / f"{name}.dat"


@dataclass
class InstanceResult:
    sol_set: str
    name: str
    weight: float
    seed: int
    cost: float | None
    bks: float
    gap: float           # %, FAILED_GAP on failure
    failed: bool
    failure_reason: str | None
    sp_status: str | None
    sp_time_ms: int | None
    exec_ms: int | None
    peak_rss_mb: float | None


def run_solver_once(
    binary: Path, args: list[str], out_file: Path, timeout_s: int
) -> tuple[bool, str | None, dict | None, float | None]:
    """Runs the solver once. Returns (ok, failure_reason, result_json, peak_rss_mb)."""
    cmd = [str(binary)] + args + ["-o", str(out_file)]
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    peak_kb = 0

    def sample_rss():
        nonlocal peak_kb
        while proc.poll() is None:
            try:
                with open(f"/proc/{proc.pid}/status") as f:
                    for line in f:
                        if line.startswith("VmRSS:"):
                            peak_kb = max(peak_kb, int(line.split()[1]))
                            break
            except (FileNotFoundError, ProcessLookupError):
                break
            time.sleep(0.15)

    sampler = threading.Thread(target=sample_rss, daemon=True)
    sampler.start()
    try:
        rc = proc.wait(timeout=timeout_s)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
        return False, "timeout", None, peak_kb / 1024
    sampler.join(timeout=2)

    if rc != 0:
        return False, f"exit_{rc}", None, peak_kb / 1024
    try:
        with out_file.open() as f:
            data = json.load(f)
    except (json.JSONDecodeError, FileNotFoundError):
        return False, "invalid_output", None, peak_kb / 1024

    # validators run inside the solver (release builds with VALIDATE_SOLUTIONS);
    # a successful exit means every solution in the history is feasible.
    cost = data["solutions"][-1]["solution"]["cost"]
    return True, None, data, peak_kb / 1024


def evaluate_instance(
    binary: Path, sol_set: str, name: str, weight: float, seed: int,
    base_flags: list[str], variant_args: list[str], timeout_s: int, tmp_dir: Path,
) -> InstanceResult:
    tmp_dir.mkdir(parents=True, exist_ok=True)
    out_file = tmp_dir / f"{sol_set}_{name}_{seed}.json"
    inst_path = instance_path(sol_set, name)
    ok, reason, data, peak_mb = run_solver_once(
        binary, base_flags + variant_args + ["-s", str(seed), str(inst_path)],
        out_file, timeout_s,
    )
    bks = load_bks_cache.get((sol_set, name), float("inf"))

    if not ok:
        return InstanceResult(sol_set, name, weight, seed, None, bks, FAILED_GAP,
                               True, reason, None, None, None, peak_mb)

    cost = data["solutions"][-1]["solution"]["cost"]
    gap = (cost - bks) / bks * 100 if bks not in (float("inf"), 0) else FAILED_GAP
    sp = data.get("sp_result", {})
    return InstanceResult(
        sol_set, name, weight, seed, cost, bks, gap, False, None,
        sp.get("status"), sp.get("execution_time"), data.get("execution_time"), peak_mb,
    )


load_bks_cache: dict[tuple[str, str], float] = {}


def evaluate(
    binary: Path, level: str, variant_args: list[str], seeds: list[int],
    workers: int | None, out_dir: Path, run_id: str,
) -> dict:
    profile = PROFILES[level]
    nb_workers = workers or profile["workers"]
    load_bks_cache.update(load_bks())

    instance_list = {"HOLDOUT": HOLDOUT, "LARGE": LARGE}.get(profile.get("instances"), SCREENING)
    jobs = []
    for sol_set, name, weight in instance_list:
        base_flags = list(profile["flags"])
        if profile.get("per_size_limit"):
            t = 900 if sol_set in LARGE_SETS else 60
            base_flags = ["-t", str(t)]
        timeout_s = 30
        for i, flag in enumerate(base_flags):
            if flag == "-t":
                timeout_s = int(base_flags[i + 1])
        timeout_s += profile["timeout_margin"]
        for seed in seeds:
            jobs.append((binary, sol_set, name, weight, seed, base_flags,
                         variant_args, timeout_s, out_dir))

    start = time.time()
    results: list[InstanceResult] = []
    with ThreadPoolExecutor(max_workers=nb_workers) as pool:
        futures = [pool.submit(evaluate_instance, *job) for job in jobs]
        for fut in futures:
            results.append(fut.result())

    # aggregate: per instance, mean gap across seeds; score = weighted mean
    per_instance = {}
    for r in results:
        key = (r.sol_set, r.name)
        per_instance.setdefault(key, {"gaps": [], "weight": r.weight, "failed": False})
        per_instance[key]["gaps"].append(r.gap)
        per_instance[key]["failed"] |= r.failed

    weighted_sum, weight_total = 0.0, 0.0
    for (sol_set, name), info in per_instance.items():
        mean_gap = sum(info["gaps"]) / len(info["gaps"])
        weighted_sum += info["weight"] * mean_gap
        weight_total += info["weight"]
    score = weighted_sum / weight_total

    sanity_regression = [
        (sol_set, name)
        for (sol_set, name), info in per_instance.items()
        if sol_set in SANITY_SETS
        and not info["failed"]
        and (sum(info["gaps"]) / len(info["gaps"]) > SANITY_GATE_GAP
             or max(info["gaps"]) > SANITY_GATE_MAX_SEED)
    ]
    failed = [asdict(r) for r in results if r.failed]
    peak_rss = max((r.peak_rss_mb or 0) for r in results)

    report = {
        "run_id": run_id,
        "level": level,
        "variant_args": variant_args,
        "seeds": seeds,
        "binary": str(binary),
        "score": score,                       # weighted mean gap % (lower = better)
        "nb_instances": len(instance_list),
        "nb_failed": len(failed),
        "peak_rss_mb": peak_rss,
        "sanity_regression": sanity_regression,  # non-empty => review before trusting
        "failed_detail": failed,
        "per_instance": [
            {"set": k[0], "name": k[1], "weight": v["weight"],
             "mean_gap": sum(v["gaps"]) / len(v["gaps"]), "failed": v["failed"]}
            for k, v in per_instance.items()
        ],
        "results_raw": [asdict(r) for r in results],
        "wall_time_s": time.time() - start,
        "timestamp": datetime.now().isoformat(timespec="seconds"),
    }
    out_file = out_dir / f"{run_id}.json"
    out_file.parent.mkdir(parents=True, exist_ok=True)
    out_file.write_text(json.dumps(report, indent=1))

    print(f"[fitness] {run_id} | level={level} | score={score:.4f}% | "
          f"failed={len(failed)} | peak_rss={peak_rss:.0f}MB | "
          f"sanity_reg={len(sanity_regression)} | wall={report['wall_time_s']:.0f}s")
    for row in sorted(report["per_instance"],
                      key=lambda p: (p["set"], p["name"])):
        flag = " <-- FAIL" if row["failed"] else ""
        print(f"  {row['set']:<6} {row['name']:<16} w={row['weight']:.1f} "
              f"gap={row['mean_gap']:8.3f}%{flag}")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--level", choices=PROFILES.keys(), default="H")
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY)
    parser.add_argument("--seed", type=int, nargs="+", default=None,
                        help="seeds; default: [1..10] for level H (multi-seed is part of the "
                             "Tier contract — single-seed scores are noise-dominated, "
                             "measured 2026-11-30), [42] otherwise")
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--out", type=Path, default=PROJECT_ROOT / "out" / "fitness")
    parser.add_argument("--run-id", default=None)
    args, unknown = parser.parse_known_args()

    # unknown args = solver flags defining the variant (e.g. --close-prob 0.5)
    variant_args = unknown
    # strip any leading "--" separator if present
    if variant_args and variant_args[0] == "--":
        variant_args = variant_args[1:]

    seeds = args.seed if args.seed is not None else (
        list(range(1, 11)) if args.level == "H" else [42]
    )

    run_id = args.run_id or f"{args.level}_{datetime.now().strftime('%Y%m%d_%H%M%S')}"
    evaluate(args.binary, args.level, variant_args, seeds,
             args.workers, args.out, run_id)


if __name__ == "__main__":
    main()
