#!/usr/bin/env python3
"""One-time proxy calibration for the fitness evaluator (project-state 4.3).

Question it answers: does the fast proxy ranking (Tier H) agree with the
reference ranking (standard limits, SP on)? If yes, the evolutionary loop can
trust the proxy to select candidates; if not, the screening profile needs
adjustment before any campaign starts.

Method: run a small set of genuinely different solver variants (parameter
changes that alter search trajectories, not profile knobs) in both modes and
compute the Spearman rank correlation of the resulting scores.

Usage:
  python3 scripts/calibrate.py --phase proxy          # cheap, run anytime
  python3 scripts/calibrate.py --phase ref            # heavy (SP, standard limits)
  python3 scripts/calibrate.py --phase ref --wait-for-baseline
      poll until no executor.py is running (baseline e2-5 finished), then run
  python3 scripts/calibrate.py --phase report         # needs both, writes report
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).parent))
import fitness  # noqa: E402

CALIB_DIR = fitness.PROJECT_ROOT / "out" / "fitness" / "calibration"

# Variants must alter search behavior WITHOUT touching profile knobs (-t/-m/-n):
# those define the evaluation profile itself and would confound the comparison.
# NOTE (2026-11-30): --biased-ratio and --related-ratio are parsed but NOT wired
# into the destroy mix (src/main.cpp builds only {randomRouteRemoval,
# closeSatellite, openSatellites, adjacentStringRemoval}) — testing them measures
# a no-op. Variants below use only wired knobs.
VARIANTS = [
    ("default", []),
    ("random-route-05", ["--random-route-ratio", "0.5"]),
    ("close-prob-05", ["--close-prob", "0.5"]),
    ("close-prob-01", ["--close-prob", "0.1"]),
]


def wait_for_baseline(poll_s: int = 300) -> None:
    print("[calibrate] waiting for baseline executor to finish ...", flush=True)
    while True:
        r = subprocess.run(["pgrep", "-f", "scripts/executor.py"],
                          capture_output=True)
        if r.returncode != 0:  # no match
            return
        time.sleep(poll_s)


LEVEL_MAP = {"proxy": "H", "ref": "ref"}  # calibrate phase -> fitness level

def run_phase(phase: str, binary: Path, workers: int | None) -> dict[str, dict]:
    level = LEVEL_MAP[phase]
    results = {}
    for name, vargs in VARIANTS:
        run_id = f"calib_{phase}_{name}"
        report = fitness.evaluate(
            binary=binary, level=level, variant_args=vargs,
            seeds=[42], workers=workers, out_dir=CALIB_DIR, run_id=run_id,
        )
        results[name] = report
    return results


def load_phase(phase: str) -> dict[str, dict]:
    out = {}
    for name, _ in VARIANTS:
        # prefer multi-seed runs (mean over seeds) when available; fall back
        # to the single-seed files
        for fname in (f"calib_{phase}_multi_{name}.json", f"calib_{phase}_{name}.json"):
            f = CALIB_DIR / fname
            if f.exists():
                out[name] = json.loads(f.read_text())
                break
    return out


def spearman(xs: list[float], ys: list[float]) -> float:
    def ranks(v: list[float]) -> list[float]:
        order = sorted(range(len(v)), key=lambda i: v[i])
        rk = [0.0] * len(v)
        i = 0
        while i < len(order):
            j = i
            while j + 1 < len(order) and v[order[j + 1]] == v[order[i]]:
                j += 1
            avg = (i + j) / 2 + 1
            for k in range(i, j + 1):
                rk[order[k]] = avg
            i = j + 1
        return rk

    rx, ry = ranks(xs), ranks(ys)
    mx, my = sum(rx) / len(rx), sum(ry) / len(ry)
    num = sum((a - mx) * (b - my) for a, b in zip(rx, ry))
    den = (sum((a - mx) ** 2 for a in rx) * sum((b - my) ** 2 for b in ry)) ** 0.5
    return num / den if den else 1.0


def make_report() -> dict:
    proxy, ref = load_phase("proxy"), load_phase("ref")
    missing = [n for n, _ in VARIANTS if n not in proxy or n not in ref]
    if missing:
        print(f"[calibrate] missing runs for variants: {missing}; "
              f"run both phases first.")
        sys.exit(1)

    names = [n for n, _ in VARIANTS]
    proxy_scores = [proxy[n]["score"] for n in names]
    ref_scores = [ref[n]["score"] for n in names]
    rho = spearman(proxy_scores, ref_scores)

    report = {
        "spearman": rho,
        "verdict": "proxy_ok" if rho >= 0.95 else "proxy_needs_adjustment",
        "variants": [
            {"name": n, "proxy_score": proxy[n]["score"], "ref_score": ref[n]["score"],
             "proxy_failed": proxy[n]["nb_failed"], "ref_failed": ref[n]["nb_failed"],
             "ref_peak_rss_mb": ref[n]["peak_rss_mb"],
             "variant_args": dict(VARIANTS)[n]}
            for n in names
        ],
        "interpretation": (
            f"Spearman rho = {rho:.3f}. "
            + ("Proxy ranking matches the reference ranking: the fast tier is "
               "valid for candidate selection." if rho >= 0.95 else
               "Rankings disagree: adjust screening profile (more instances, "
               "seeds, or time) and recalibrate before starting campaigns.")
        ),
    }
    out = CALIB_DIR / "report.json"
    out.write_text(json.dumps(report, indent=1))
    print(f"[calibrate] Spearman rho = {rho:.3f} -> {report['verdict']}")
    for v in report["variants"]:
        print(f"  {v['name']:<16} proxy={v['proxy_score']:.4f}%  "
              f"ref={v['ref_score']:.4f}%  ref_rss={v['ref_peak_rss_mb']:.0f}MB")
    print(f"[calibrate] report written to {out}")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--phase", choices=["proxy", "ref", "report"], required=True)
    parser.add_argument("--binary", type=Path, default=fitness.DEFAULT_BINARY)
    parser.add_argument("--workers", type=int, default=None)
    parser.add_argument("--wait-for-baseline", action="store_true",
                        help="poll until no executor.py runs (baseline done)")
    args = parser.parse_args()

    CALIB_DIR.mkdir(parents=True, exist_ok=True)

    if args.phase == "proxy":
        run_phase("proxy", args.binary, args.workers or 8)
    elif args.phase == "ref":
        if args.wait_for_baseline:
            wait_for_baseline()
        # memory-bound: 3 workers of 900s+SP instances fit in 8GB (see OOM lessons)
        run_phase("ref", args.binary, args.workers or 3)
    elif args.phase == "report":
        make_report()


if __name__ == "__main__":
    main()
