#!/usr/bin/env python3
"""Fast fitness evaluator for the 2ECVRP solver (cascade tiers H/S/L/ref, holdout X).

Turns a solver variant into scalar scores plus per-instance multi-criteria diagnostics:
  - post-SP final gap (`score`)
  - pre-SP heuristic gap (`ils_score`), so heuristic gains masked by SP remain visible
  - anytime primal integral (`auc_score`, time-weighted mean gap over [0, T]), capturing
    early convergence and CPU throughput together with solution quality
  - cross-seed standard deviation (`seed_std_pct`) and worst-seed gap for robustness
  - optional paired comparison and conservative two-stage statistical futility racing
    against a baseline report (`--baseline`, `--race`)

Jobs are scheduled heaviest-instance-first on the dynamic worker pool so short runs fill
the tail naturally under any core limit.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, asdict
from datetime import datetime
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BINARY = PROJECT_ROOT / "out" / "build" / "release" / "2ECVRP"
INSTANCES_DIR = PROJECT_ROOT / "instances"
BKS_CSV = INSTANCES_DIR / "bks.csv"

# --- Screening set (Tier contract v1) -----------------------------------------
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

# --- Holdout set (level X) ----------------------------------------------------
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

# --- Large holdout set (level XL: full-regime 150s check on unseen 200-300c) --
# Subset of HOLDOUT (3x Set5 200c + all 9 Set7 holdout = 12 instances, wave-aligned).
HOLDOUT_LARGE: list[tuple[str, str, float]] = [
    ("Set5", "200-10-1b", 1.0),
    ("Set5", "200-10-2b", 1.0),
    ("Set5", "200-10-3b", 1.0),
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

# --- Large set (level L) ------------------------------------------------------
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

# --- SOTA-gap targeted set (8 high-headroom targets + 4 cross-size anchors) ---
# Ranked from the 2026-12-17 258x5 full benchmark vs best published heuristic avg;
# zero overlap with HOLDOUT, sized to 12 instances for clean 12-worker waves.
SOTA_GAP: list[tuple[str, str, float]] = [
    # High-headroom non-holdout targets across Set7 (100c/200c/300c) and Set5
    ("Set7", "2e-100-10-3c", 1.0),
    ("Set7", "2e-200-15-1a", 1.0),
    ("Set7", "2e-100-5-1c", 1.0),
    ("Set7", "2e-100-5-2c", 1.0),
    ("Set7", "2e-300-10-4b", 1.0),
    ("Set7", "2e-200-15-1b", 1.0),
    ("Set5", "100-10-2", 1.0),
    ("Set7", "2e-300-15-4b", 1.0),
    # Cross-size regression-anchor canaries (50c, 75c, 200c, 300c)
    ("Set4b", "Instance50-27", 1.0),
    ("Set6a", "C-n76-6", 1.0),
    ("Set5", "200-10-1", 1.0),
    ("Set7", "2e-300-10-3b", 1.0),
]

PRESETS: dict[str, list[tuple[str, str, float]]] = {
    "screening": SCREENING,
    "large": LARGE,
    "holdout": HOLDOUT,
    "holdout-large": HOLDOUT_LARGE,
    "sota-gap": SOTA_GAP,
}
HOLDOUT_KEYS: frozenset[tuple[str, str]] = frozenset((s, n) for s, n, _ in HOLDOUT)
EXCLUDED_SETS: frozenset[str] = frozenset({"Set6b"})

LARGE_SETS = {"Set5", "Set6a", "Set7"}  # standard limit 900s, others 60s
SANITY_SETS = {"Set2a", "Set2b", "Set2c", "Set3"}
SANITY_GATE_GAP = 3.0       # % — flag if a sanity instance's MEAN gap regresses beyond this
SANITY_GATE_MAX_SEED = 6.0  # % — catastrophic guard: any single seed beyond this flags
FAILED_GAP = 25.0           # % — gap assigned to crashed/invalid/timeout instances
AUC_CAP_GAP = 10.0          # % — reference upper cap for primal integral before first trajectory
AUC_MIN_GAP = -5.0          # % — lower clamp for negative gaps vs heuristic literature BKS

PROFILES = {
    "H": {
        "flags": ["-t", "30", "-m", "3", "-n", "200", "--no-sp"],
        "workers": 8,
        "timeout_margin": 45,
    },
    "S": {
        "flags": ["-t", "60", "-m", "3", "-n", "200"],
        "workers": 3,
        "timeout_margin": 90,
    },
    "L": {
        "flags": ["-t", "150"],  # default restarts (80) and stagnation limit (1600)
        "custom_per_size_limit": True,  # 60s for <=75c / non-large sets, 150s for 100-300c
        "workers": 3,
        "timeout_margin": 120,
        "instances": "LARGE",
    },
    "X": {
        "flags": ["-t", "60", "-m", "3", "-n", "200"],
        "workers": 3,
        "timeout_margin": 90,
        "instances": "HOLDOUT",
    },
    "XL": {
        "flags": ["-t", "150"],  # full-regime large holdout (default -m 80 -n 1600, SP on)
        "custom_per_size_limit": True,
        "workers": 3,
        "timeout_margin": 120,
        "instances": "HOLDOUT_LARGE",
    },
    "ref": {
        "flags": [],        # standard limits per size, SP on, solver defaults
        "per_size_limit": True,
        "workers": 3,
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


def _parse_instance_token(token: str) -> tuple[str, str]:
    token = token.strip()
    if "/" not in token:
        raise ValueError(f"Invalid instance entry '{token}' (expected 'Set/Name').")
    sol_set, name = token.split("/", 1)
    sol_set, name = sol_set.strip(), name.strip()
    if not sol_set or not name or "/" in name:
        raise ValueError(f"Invalid instance entry '{token}' (expected 'Set/Name').")
    return sol_set, name


def resolve_instances(
    level: str,
    instances_spec: str | None = None,
    allow_holdout: bool = False,
    bks: dict[tuple[str, str], float] | None = None,
) -> tuple[str, list[tuple[str, str, float]]]:
    """Resolve an instance-set specification into (label, [(set, name, weight), ...]).

    When instances_spec is omitted or empty, returns the level's default set unchanged.
    Otherwise validates every entry against instances/ and bks.csv, rejects Set6b, and
    blocks HOLDOUT instances unless allow_holdout is True.
    """
    profile = PROFILES[level]
    if not instances_spec or not instances_spec.strip():
        default_name = profile.get("instances") or "SCREENING"
        default_list = {
            "HOLDOUT": HOLDOUT,
            "HOLDOUT_LARGE": HOLDOUT_LARGE,
            "LARGE": LARGE,
        }.get(default_name, SCREENING)
        return f"default:{default_name.lower()}", list(default_list)

    spec = instances_spec.strip()
    bks_map = bks if bks is not None else load_bks()

    if spec.lower() in PRESETS:
        label = spec.lower()
        resolved = list(PRESETS[label])
    elif spec.startswith("@"):
        list_path = Path(spec[1:])
        if not list_path.is_file():
            raise ValueError(f"Instance list file not found: '{list_path}'.")
        tokens: list[str] = []
        for raw_line in list_path.read_text().splitlines():
            line = raw_line.split("#", 1)[0].strip()
            if line:
                tokens.append(line)
        resolved = [(*_parse_instance_token(tok), 1.0) for tok in tokens]
        label = spec
    else:
        tokens = [tok.strip() for tok in spec.split(",") if tok.strip()]
        resolved = [(*_parse_instance_token(tok), 1.0) for tok in tokens]
        label = spec if len(spec) <= 120 else f"custom({len(resolved)})"

    if not resolved:
        raise ValueError(f"Instance specification '{spec}' resolved to an empty list.")

    seen: set[tuple[str, str]] = set()
    for sol_set, name, _ in resolved:
        if sol_set in EXCLUDED_SETS:
            raise ValueError(f"Excluded instance set '{sol_set}' in '{sol_set}/{name}'.")
        key = (sol_set, name)
        if key in seen:
            raise ValueError(f"Duplicate instance '{sol_set}/{name}' in instance specification.")
        seen.add(key)
        if not instance_path(sol_set, name).is_file():
            raise ValueError(f"Instance file not found: '{instance_path(sol_set, name)}'.")
        if key not in bks_map:
            raise ValueError(f"Instance '{sol_set}/{name}' is missing from '{BKS_CSV}'.")
        if key in HOLDOUT_KEYS and not allow_holdout:
            raise ValueError(
                f"Holdout instance '{sol_set}/{name}' is blocked by default; "
                "pass --allow-holdout to override."
            )

    return label, resolved


def _resolve_base_flags(
    profile: dict, sol_set: str, nb_customers: int, custom_instances: bool
) -> list[str]:
    """Return solver flags for one instance, applying per-size caps when configured."""
    base_flags = list(profile["flags"])
    if profile.get("per_size_limit"):
        t = 900 if sol_set in LARGE_SETS else 60
        return ["-t", str(t)]
    if custom_instances and profile.get("custom_per_size_limit"):
        t = 60 if (sol_set not in LARGE_SETS or nb_customers <= 75) else 150
        replaced = False
        for i, flag in enumerate(base_flags):
            if flag == "-t" and i + 1 < len(base_flags):
                base_flags[i + 1] = str(t)
                replaced = True
                break
        if not replaced:
            base_flags = ["-t", str(t)] + base_flags
    return base_flags


_dims_cache: dict[tuple[str, str], tuple[int, int]] = {}


def instance_dimensions(sol_set: str, name: str) -> tuple[int, int]:
    """Returns (nb_customers, nb_satellites) parsed from the .dat instance file."""
    key = (sol_set, name)
    if key in _dims_cache:
        return _dims_cache[key]
    p = instance_path(sol_set, name)
    try:
        lines = [l.strip() for l in p.read_text().splitlines() if l.strip() and not l.strip().startswith("!")]
        nb_sats = max(1, len(lines[2].split()) - 1)
        nb_custs = len(lines[3].split())
        dims = (nb_custs, nb_sats)
    except (OSError, IndexError):
        dims = (0, 0)
    _dims_cache[key] = dims
    return dims


def compute_primal_integral_gap(solutions: list[dict], bks: float, horizon_ms: int) -> float:
    """Time-weighted mean best-so-far gap (%) over [0, horizon_ms] (Berthold 2013).

    Rewards both faster convergence/CPU speed and lower solution costs in one metric.
    Before the first trajectory finishes, gap sits at AUC_CAP_GAP.
    """
    if horizon_ms <= 0 or bks in (float("inf"), 0) or not solutions:
        return AUC_CAP_GAP
    pts: list[tuple[int, float]] = []
    for entry in solutions:
        t = int(entry.get("time", horizon_ms))
        t = max(0, min(horizon_ms, t))
        c = entry.get("solution", {}).get("cost")
        if c is None:
            continue
        g = max(AUC_MIN_GAP, min(AUC_CAP_GAP, (float(c) - bks) / bks * 100.0))
        pts.append((t, g))
    if not pts:
        return AUC_CAP_GAP
    pts.sort(key=lambda x: x[0])

    area = 0.0
    prev_t = 0
    best_g = AUC_CAP_GAP
    for t, g in pts:
        if t > prev_t:
            area += (t - prev_t) * best_g
            prev_t = t
        if g < best_g:
            best_g = g
    if horizon_ms > prev_t:
        area += (horizon_ms - prev_t) * best_g
    return area / float(horizon_ms)


def count_ls_moves(solutions: list[dict]) -> int:
    total = 0
    for entry in solutions:
        ms = entry.get("move_statistics")
        if not isinstance(ms, dict):
            continue
        for ech in ("fe", "se"):
            counts = ms.get(ech)
            if isinstance(counts, dict):
                for v in counts.values():
                    if isinstance(v, (int, float)):
                        total += int(v)
                    elif isinstance(v, dict):
                        total += sum(int(x) for x in v.values() if isinstance(x, (int, float)))
            elif isinstance(counts, list):
                total += sum(int(v) for v in counts if isinstance(v, (int, float)))
    return total


@dataclass
class InstanceResult:
    sol_set: str
    name: str
    weight: float
    seed: int
    cost: float | None
    ils_cost: float | None
    bks: float
    gap: float               # post-SP final gap %, FAILED_GAP on failure
    ils_gap: float           # pre-SP heuristic gap %, FAILED_GAP on failure
    auc_gap: float           # anytime primal integral gap % over [0, time_limit]
    failed: bool
    failure_reason: str | None
    sp_status: str | None
    sp_time_ms: int | None
    exec_ms: int | None
    nb_restarts: int | None
    nb_se_routes: int | None
    ls_moves: int | None
    peak_rss_mb: float | None
    # Copied from the solver output; None for binaries that do not write them
    search_statistics: dict | None = None  # phase times, restarts, memos, ruin operators, neighborhoods
    sp_incumbents: list[dict] | None = None  # set-partitioning incumbents: time, cost, improved_cost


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

    _ = data["solutions"][-1]["solution"]["cost"]
    return True, None, data, peak_kb / 1024


def extract_instance_result(
    sol_set: str, name: str, weight: float, seed: int, bks: float,
    ok: bool, reason: str | None, data: dict | None, peak_mb: float | None,
    budget_ms: int,
) -> InstanceResult:
    if not ok or data is None:
        return InstanceResult(
            sol_set, name, weight, seed, None, None, bks,
            FAILED_GAP, FAILED_GAP, FAILED_GAP, True, reason,
            None, None, None, None, None, None, peak_mb,
        )

    solutions = data.get("solutions", [])
    cost = float(solutions[-1]["solution"]["cost"])
    ils_entries = [s for s in solutions if s.get("algo") == "ILS"]
    ils_cost = min((float(s["solution"]["cost"]) for s in ils_entries), default=cost)

    valid_bks = bks not in (float("inf"), 0)
    gap = (cost - bks) / bks * 100.0 if valid_bks else FAILED_GAP
    ils_gap = (ils_cost - bks) / bks * 100.0 if valid_bks else FAILED_GAP
    horizon_ms = int(data.get("params", {}).get("time_limit") or budget_ms)
    auc_gap = compute_primal_integral_gap(solutions, bks, horizon_ms) if valid_bks else FAILED_GAP

    sp = data.get("sp_result", {})
    return InstanceResult(
        sol_set, name, weight, seed, cost, ils_cost, bks,
        gap, ils_gap, auc_gap, False, None,
        sp.get("status"), sp.get("execution_time"), data.get("execution_time"),
        len(ils_entries), sp.get("nb_se_routes"), count_ls_moves(solutions), peak_mb,
        data.get("search_statistics"), sp.get("incumbents"),
    )


def evaluate_instance(
    binary: Path, sol_set: str, name: str, weight: float, seed: int,
    base_flags: list[str], variant_args: list[str], timeout_s: int,
    budget_ms: int, tmp_dir: Path,
) -> InstanceResult:
    tmp_dir.mkdir(parents=True, exist_ok=True)
    out_file = tmp_dir / f"{sol_set}_{name}_{seed}.json"
    inst_path = instance_path(sol_set, name)
    ok, reason, data, peak_mb = run_solver_once(
        binary, base_flags + variant_args + ["-s", str(seed), str(inst_path)],
        out_file, timeout_s,
    )
    bks = load_bks_cache.get((sol_set, name), float("inf"))
    return extract_instance_result(
        sol_set, name, weight, seed, bks, ok, reason, data, peak_mb, budget_ms
    )


load_bks_cache: dict[tuple[str, str], float] = {}


def _paired_summary(deltas: list[float]) -> dict:
    """Statistics of paired improvements (baseline - candidate; positive = improvement)."""
    n = len(deltas)
    if n == 0:
        return {"n": 0, "mean_pct": 0.0, "se_pct": 0.0, "lcb_1se_pct": 0.0, "t_stat": 0.0,
                "wins": 0, "ties": 0, "losses": 0}
    mean_d = sum(deltas) / n
    if n > 1:
        var_d = sum((x - mean_d) ** 2 for x in deltas) / (n - 1)
        se_d = math.sqrt(var_d / n)
    else:
        se_d = 0.0
    t_stat = mean_d / se_d if se_d > 1e-12 else 0.0
    wins = sum(1 for x in deltas if x > 1e-4)
    losses = sum(1 for x in deltas if x < -1e-4)
    return {
        "n": n,
        "mean_pct": round(mean_d, 5),
        "se_pct": round(se_d, 5),
        "lcb_1se_pct": round(mean_d - se_d, 5),
        "t_stat": round(t_stat, 3),
        "wins": wins,
        "ties": n - wins - losses,
        "losses": losses,
    }


def compute_paired_comparison(results: list[InstanceResult], baseline_report: dict) -> dict:
    """Computes paired (instance, seed) improvements and joint multi-criteria score."""
    base_raw = {
        (r["sol_set"], r["name"], int(r["seed"])): r
        for r in baseline_report.get("results_raw", [])
        if not r.get("failed")
    }
    final_d, ils_d, auc_d, joint_d = [], [], [], []
    move_ratios, restart_d = [], []
    for r in results:
        if r.failed:
            continue
        b = base_raw.get((r.sol_set, r.name, int(r.seed)))
        if b is None:
            continue
        df = float(b["gap"]) - r.gap
        b_ils = float(b.get("ils_gap", b["gap"]))
        di = b_ils - r.ils_gap
        b_auc = float(b.get("auc_gap", b["gap"]))
        da = b_auc - r.auc_gap
        # Joint per-run gap improvement: 65% post-SP final gap + 35% pre-SP heuristic gap
        # (both on the same % scale; avoids 1-restart AUC step artifacts on 300-customer runs)
        dj = 0.65 * df + 0.35 * di
        final_d.append(df)
        ils_d.append(di)
        auc_d.append(da)
        joint_d.append(dj)
        b_moves = b.get("ls_moves")
        if r.ls_moves and b_moves and int(b_moves) > 0:
            move_ratios.append(float(r.ls_moves) / float(b_moves))
        b_restarts = b.get("nb_restarts")
        if r.nb_restarts is not None and b_restarts is not None:
            restart_d.append(float(r.nb_restarts - int(b_restarts)))

    return {
        "baseline_run_id": baseline_report.get("run_id"),
        "baseline_score": baseline_report.get("score"),
        "baseline_ils_score": baseline_report.get("ils_score", baseline_report.get("score")),
        "final_gap": _paired_summary(final_d),
        "ils_gap": _paired_summary(ils_d),
        "auc_gap": _paired_summary(auc_d),
        "joint": _paired_summary(joint_d),
        "ls_moves_ratio": round(sum(move_ratios) / len(move_ratios), 4) if move_ratios else None,
        "restarts_delta": round(sum(restart_d) / len(restart_d), 3) if restart_d else None,
    }


def is_stage1_futile(stage1_results: list[InstanceResult], baseline_report: dict | None) -> tuple[bool, str]:
    """Conservative statistical futility check after Stage 1.

    Stops early ONLY when:
      1. Any Stage-1 run crashed, timed out, or produced invalid output; or
      2. A sanity-set run exceeded the catastrophic per-seed threshold; or
      3. Paired against baseline on >= 8 runs, BOTH final gap and joint score have
         mean improvement < -0.02% AND upper confidence bound (mean + 2*se) < 0.0%
         (verified at 0% false discards on 167 historical Level-L runs).
    """
    if any(r.failed for r in stage1_results):
        return True, "stage1_failed_run"
    for r in stage1_results:
        if r.sol_set in SANITY_SETS and r.gap > SANITY_GATE_MAX_SEED:
            return True, f"stage1_sanity_catastrophic:{r.sol_set}/{r.name}"
    if not baseline_report:
        return False, ""

    comp = compute_paired_comparison(stage1_results, baseline_report)
    fin = comp["final_gap"]
    jnt = comp["joint"]
    if fin["n"] < 8:
        return False, ""

    fin_ucb = fin["mean_pct"] + 2.00 * fin["se_pct"]
    jnt_ucb = jnt["mean_pct"] + 2.00 * jnt["se_pct"]
    if fin["mean_pct"] < -0.02 and fin_ucb < 0.0 and jnt["mean_pct"] < -0.02 and jnt_ucb < 0.0:
        return True, f"stage1_futile(mean={fin['mean_pct']:+.4f}%,ucb={fin_ucb:+.4f}%)"
    return False, ""


def evaluate(
    binary: Path, level: str, variant_args: list[str], seeds: list[int],
    workers: int | None, out_dir: Path, run_id: str,
    baseline_path: Path | None = None, race: bool = False,
    instances_spec: str | None = None, allow_holdout: bool = False,
) -> dict:
    profile = PROFILES[level]
    nb_workers = workers or profile["workers"]
    load_bks_cache.update(load_bks())

    custom_instances = bool(instances_spec and instances_spec.strip())
    instances_label, instance_list = resolve_instances(
        level, instances_spec, allow_holdout=allow_holdout, bks=load_bks_cache
    )
    resolved_instance_keys = [f"{s}/{n}" for s, n, _ in instance_list]
    current_instance_set = set(resolved_instance_keys)

    baseline_report = None
    if baseline_path and baseline_path.exists():
        try:
            cand_base = json.loads(baseline_path.read_text())
            if cand_base.get("level") == level:
                if isinstance(cand_base.get("instances"), list):
                    base_instance_set = set(cand_base["instances"])
                else:
                    base_instance_set = {
                        f"{r['set']}/{r['name']}" for r in cand_base.get("per_instance", [])
                    }
                if base_instance_set and base_instance_set != current_instance_set:
                    print(
                        f"[fitness] warning: ignoring baseline '{baseline_path}' "
                        f"(instance set mismatch: baseline has {len(base_instance_set)} "
                        f"instances vs current {len(current_instance_set)})",
                        file=sys.stderr,
                    )
                else:
                    baseline_report = cand_base
        except (OSError, json.JSONDecodeError):
            baseline_report = None

    # Build job list and sort heaviest instances first (LPT) so short jobs pack the tail
    # under any worker quota; interleave by seed first so Stage 1 covers distinct instances.
    raw_items = []
    for sol_set, name, weight in instance_list:
        dims = instance_dimensions(sol_set, name)
        base_flags = _resolve_base_flags(profile, sol_set, dims[0], custom_instances)
        limit_s = 30
        for i, flag in enumerate(base_flags):
            if flag == "-t":
                limit_s = int(base_flags[i + 1])
        timeout_s = limit_s + profile["timeout_margin"]
        budget_ms = limit_s * 1000
        for s_idx, seed in enumerate(seeds):
            raw_items.append((s_idx, limit_s, dims, (
                binary, sol_set, name, weight, seed, base_flags,
                variant_args, timeout_s, budget_ms, out_dir,
            )))

    if race and baseline_report is not None and len(raw_items) > 12 and len(raw_items) >= 2 * nb_workers:
        # Pair 2 seeds per instance on the heaviest instances first in Stage 1 (so single-seed
        # variance averages out), then run remaining seeds and lighter instances heaviest-first.
        raw_items.sort(key=lambda x: (x[0] // 2, -x[1], -x[2][0], -x[2][1], x[3][1], x[3][2], x[0]))
        stage1_n = min(max(nb_workers, 8), len(raw_items) // 2)
    else:
        # Pure heaviest-first ordering across all jobs to minimize dynamic-pool tail
        raw_items.sort(key=lambda x: (-x[1], -x[2][0], -x[2][1], x[3][1], x[3][2], x[0]))
        stage1_n = len(raw_items)

    jobs = [x[3] for x in raw_items]

    start = time.time()
    results: list[InstanceResult] = []
    early_stopped = False
    early_stop_reason = ""

    with ThreadPoolExecutor(max_workers=nb_workers) as pool:
        s1_futs = [pool.submit(evaluate_instance, *job) for job in jobs[:stage1_n]]
        for fut in s1_futs:
            results.append(fut.result())

        if stage1_n < len(jobs):
            futile, reason = is_stage1_futile(results, baseline_report)
            if futile:
                early_stopped = True
                early_stop_reason = reason
            else:
                s2_futs = [pool.submit(evaluate_instance, *job) for job in jobs[stage1_n:]]
                for fut in s2_futs:
                    results.append(fut.result())

    # Aggregate per evaluated instance
    per_instance: dict[tuple[str, str], dict] = {}
    sp_status_counts: dict[str, int] = {}
    for r in results:
        key = (r.sol_set, r.name)
        info = per_instance.setdefault(key, {
            "gaps": [], "ils_gaps": [], "auc_gaps": [], "restarts": [], "exec_ms": [],
            "weight": r.weight, "failed": False,
        })
        info["gaps"].append(r.gap)
        info["ils_gaps"].append(r.ils_gap)
        info["auc_gaps"].append(r.auc_gap)
        if r.nb_restarts is not None:
            info["restarts"].append(r.nb_restarts)
        if r.exec_ms is not None:
            info["exec_ms"].append(r.exec_ms)
        info["failed"] |= r.failed
        st = r.sp_status or "none"
        sp_status_counts[st] = sp_status_counts.get(st, 0) + 1

    w_gap, w_ils, w_auc, w_std, w_tot = 0.0, 0.0, 0.0, 0.0, 0.0
    per_instance_rows = []
    for (sol_set, name), info in per_instance.items():
        n_g = len(info["gaps"])
        mg = sum(info["gaps"]) / n_g
        mi = sum(info["ils_gaps"]) / n_g
        ma = sum(info["auc_gaps"]) / n_g
        sd = math.sqrt(sum((g - mg) ** 2 for g in info["gaps"]) / (n_g - 1)) if n_g > 1 else 0.0
        w = info["weight"]
        w_gap += w * mg
        w_ils += w * mi
        w_auc += w * ma
        w_std += w * sd
        w_tot += w
        per_instance_rows.append({
            "set": sol_set,
            "name": name,
            "weight": w,
            "mean_gap": mg,
            "mean_ils_gap": mi,
            "mean_auc_gap": ma,
            "seed_std": sd,
            "max_gap": max(info["gaps"]),
            "mean_restarts": (sum(info["restarts"]) / len(info["restarts"])) if info["restarts"] else None,
            "mean_exec_ms": (sum(info["exec_ms"]) / len(info["exec_ms"])) if info["exec_ms"] else None,
            "failed": info["failed"],
        })

    raw_score = w_gap / w_tot if w_tot > 0 else FAILED_GAP
    ils_score = w_ils / w_tot if w_tot > 0 else FAILED_GAP
    auc_score = w_auc / w_tot if w_tot > 0 else FAILED_GAP
    seed_std_pct = w_std / w_tot if w_tot > 0 else 0.0

    paired = compute_paired_comparison(results, baseline_report) if baseline_report else None

    # If early-stopped on a subset of instances, project full-set score from baseline minus paired delta
    if early_stopped and paired and baseline_report and baseline_report.get("score") is not None and not any(r.failed for r in results):
        score = float(baseline_report["score"]) - float(paired["final_gap"]["mean_pct"])
    else:
        score = raw_score

    sanity_regression = [
        (sol_set, name)
        for (sol_set, name), info in per_instance.items()
        if sol_set in SANITY_SETS
        and not info["failed"]
        and (sum(info["gaps"]) / len(info["gaps"]) > SANITY_GATE_GAP
             or max(info["gaps"]) > SANITY_GATE_MAX_SEED)
    ]
    failed = [asdict(r) for r in results if r.failed]
    peak_rss = max(((r.peak_rss_mb or 0.0) for r in results), default=0.0)

    report = {
        "run_id": run_id,
        "level": level,
        "instances_spec": instances_label,
        "instances": resolved_instance_keys,
        "variant_args": variant_args,
        "seeds": seeds,
        "binary": str(binary),
        "score": score,                       # post-SP weighted mean gap % (lower = better)
        "ils_score": ils_score,               # pre-SP heuristic weighted mean gap %
        "auc_score": auc_score,               # anytime primal integral weighted mean gap %
        "seed_std_pct": seed_std_pct,         # mean cross-seed standard deviation %
        "early_stopped": early_stopped,
        "early_stop_reason": early_stop_reason,
        "evaluated_jobs": len(results),
        "total_jobs": len(jobs),
        "sp_status_counts": sp_status_counts,
        "paired_vs_baseline": paired,
        "nb_instances": len(instance_list),
        "nb_failed": len(failed),
        "peak_rss_mb": peak_rss,
        "sanity_regression": sanity_regression,
        "failed_detail": failed,
        "per_instance": per_instance_rows,
        "results_raw": [asdict(r) for r in results],
        "wall_time_s": time.time() - start,
        "timestamp": datetime.now().isoformat(timespec="seconds"),
    }
    out_file = out_dir / f"{run_id}.json"
    out_file.parent.mkdir(parents=True, exist_ok=True)
    out_file.write_text(json.dumps(report, indent=1))

    stop_tag = f" | EARLY-STOP({early_stop_reason})" if early_stopped else ""
    print(f"[fitness] {run_id} | level={level} | score={score:.4f}% | ils={ils_score:.4f}% | "
          f"auc={auc_score:.4f}% | std={seed_std_pct:.4f}% | jobs={len(results)}/{len(jobs)} | "
          f"failed={len(failed)} | peak_rss={peak_rss:.0f}MB | wall={report['wall_time_s']:.0f}s{stop_tag}")
    for row in sorted(report["per_instance"], key=lambda p: (p["set"], p["name"])):
        flag = " <-- FAIL" if row["failed"] else ""
        print(f"  {row['set']:<6} {row['name']:<16} w={row['weight']:.1f} "
              f"gap={row['mean_gap']:7.3f}% ils={row['mean_ils_gap']:7.3f}% "
              f"auc={row['mean_auc_gap']:7.3f}% sd={row['seed_std']:6.3f}%{flag}")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--level", choices=PROFILES.keys(), default="H")
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY)
    parser.add_argument("--seed", type=int, nargs="+", default=None,
                        help="seeds; default: [1..10] for level H, [42] otherwise")
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--out", type=Path, default=PROJECT_ROOT / "out" / "fitness")
    parser.add_argument("--run-id", default=None)
    parser.add_argument("--baseline", type=Path, default=None,
                        help="optional baseline report JSON for paired deltas and racing")
    parser.add_argument("--race", action="store_true",
                        help="enable conservative two-stage statistical futility stopping")
    parser.add_argument("--instances", default=None,
                        help="instance set override: preset (screening, large, holdout, sota-gap), "
                             "comma-separated Set/Name list, or @<file>")
    parser.add_argument("--allow-holdout", action="store_true",
                        help="allow holdout (X) instances when specifying --instances")
    args, unknown = parser.parse_known_args()

    variant_args = unknown
    if variant_args and variant_args[0] == "--":
        variant_args = variant_args[1:]

    seeds = args.seed if args.seed is not None else (
        list(range(1, 11)) if args.level == "H" else [42]
    )

    run_id = args.run_id or f"{args.level}_{datetime.now().strftime('%Y%m%d_%H%M%S')}"
    try:
        evaluate(args.binary, args.level, variant_args, seeds,
                 args.workers, args.out, run_id,
                 baseline_path=args.baseline, race=args.race,
                 instances_spec=args.instances, allow_holdout=args.allow_holdout)
    except ValueError as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
