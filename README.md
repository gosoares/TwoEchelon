# 2ECVRP

A research solver for the **Two-Echelon Capacitated Vehicle Routing Problem (2E-CVRP)**: freight is
delivered from a central depot to intermediate facilities (**satellites**) by first-echelon vehicles,
then from satellites to customers by second-echelon vehicles. The objective is to minimize total
routing cost while respecting vehicle capacities and fleet sizes per echelon.

The solution method is a **hybrid matheuristic**:

1. **Iterated Local Search (ILS)** with SISR-style destroy & repair perturbation and a two-level RVND
   local search (inter-route + intra-route neighborhoods), including satellite open/close
   diversification governed by a grace-period mechanism.
2. **Set Partitioning (SP)** with IBM CPLEX over a pool of feasible routes collected during ILS —
   an exact post-optimization over the heuristic's route pool.

Solutions are validated (capacity, satellite demand, duplicate visits) before being written to a
JSON output that records the full solution history, parameters, route pools, the SP result, and search
statistics (time per component, operator success, memo hits, progress of each restart).

## Repository layout

| Path | Contents |
|---|---|
| `src/` | C++23 solver: `data/` (Data, Route, Solution, RoutePool, SearchContext), `algos/` (ILS, destroy/repair operators, perturbation, set partitioning), `local_search/` (moves + RVND neighborhoods), `util/` (RNG, Validators, JsonSerializer, Logger) |
| `instances/` | Benchmark sets 2a–c, 3, 4a/b, 5, 6a/b, 7 (up to 300 customers) and `bks.csv` with best-known solutions |
| `scripts/` | Python batch runner: executes all instances with N repetitions, thread pool, per-instance time limits, resumable (skips existing outputs) |
| `tests/` | GoogleTest unit suite mirroring `src/` (moves, neighborhoods, operators, validators, RNG, JSON) + `perf` profiling workflow |
| `viz/` | Dash/Mantine dashboard to explore solutions, gaps vs BKS, convergence, and literature results |
| `cmake/` | `FindCPLEX.cmake` |

## Requirements

- **C++23 compiler**: GCC 14 (`g++-14`, forced by CMake on Linux) or Clang (macOS)
- **CMake ≥ 3.25** (presets in `CMakePresets.json`)
- **IBM ILOG CPLEX Optimization Studio** (C++ libraries, e.g. 22.1) — the SP phase links against
  `ilocplex`, `cplex`, and `concert`. The academic version is free of size limits (see IBM Academic
  Initiative). `FindCPLEX.cmake` auto-detects installations under `/opt/ibm/ILOG` or honors
  `CPLEX_HOME`/`CPLEX_DIR`.
  - Note for recent Linux distros (e.g. Debian 13 / glibc ≥ 2.41): the official `.bin` installer
    crashes (`cannot enable executable stack`) because its embedded JRE is incompatible — the
    product itself is fine. If the installer fails, the payload can be extracted manually (the `.bin`
    is a self-extractor that opens with `unzip`; unpack the studio delivery jar to the install dir).

## Build

```bash
cmake --preset release        # configure (FetchContent pulls argparse, nlohmann_json, fmt, spdlog)
cmake --build --preset release
# binary: out/build/release/2ECVRP
```

Presets: `release` (O3, solution validation on), `debug` (ASan/UBSan + validation), `profile`
(RelWithDebInfo + perf/flamegraph targets). Building tests: `cmake --workflow --preset test`.

## Run

```bash
./out/build/release/2ECVRP [options] <instance.dat>
# -t, --time-limit <s>   wall-clock limit (ILS gets ~80%, SP the remainder)
# -s, --seed <n>         RNG seed (reproducible)
# -o, --output <file>    result JSON (solution history, params, pools, SP result, search statistics)
```

## Test

```bash
cmake --workflow --preset test   # configure + build + ctest (debug config, ASan/UBSan)
```

Known state: a portion of the move tests carry stale expectations written against older move
semantics (the suite was not built during late refactors); core behavior tests all pass.

## Benchmarking

```bash
python3 scripts/executor.py <output_folder> [n_threads] [--set all] [--executions 5]
```

Runs every instance (Set6b excluded — the solver does not support satellite handling costs) with the
literature time limits (60 s for ≤50 customers, else 900 s), records the git commit, writes one JSON
per instance/execution and **resumes automatically** (existing outputs are skipped).

`instances/bks.csv` holds the best-known solutions from the final published results of
Marques et al. (2020), *An improved branch-cut-and-price algorithm for the two-echelon capacitated
vehicle routing problem*, Computers & Operations Research 114:104833. Set7 contains instances for
which no feasible solution is known yet (absent rows in the csv).

## Visualization

```bash
cd viz && uv run viz     # Python managed by uv (see .python-version); app on :8052
```

The dashboard shows a summary table with gaps vs BKS, per-instance route visualizations, convergence
plots, and a literature comparison. It reads solver outputs from `viz/solutions/heuristic/` (symlink
or copy your runs there) and BKS route files already bundled under `viz/solutions/bks/`. Docker
(`docker-compose up`) is still available for containerized deployment with Redis caching.

## References

- Marques, Sadykov, Deschamps, Dupas (2020). *An improved branch-cut-and-price algorithm for the
  two-echelon capacitated vehicle routing problem.* C&OR 114:104833. (BKS source; introduces Set7.)
- Sluijk, Florio, Kinable, Dellaert, Van Woensel (2023). *Two-echelon vehicle routing problems: A
  literature review.* EJOR 304(3):865-886.
