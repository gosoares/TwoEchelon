# AGENTS.md

Guidance for AI coding agents working in this repository. Read `README.md` for the human-facing
overview. If the basic-memory MCP server is available, the project's research knowledge base is
reachable only through it: discover the project with `bm_project(command='list')` (project
`2ecvrp`) and read the state document **first** — it holds the current project state, running
experiments, and decisions (note title:
"Project State — 2E-VRP Research Loop", permalink `2ecvrp/project-state`).

## What this is

A C++23 research solver for the 2E-CVRP (two-echelon vehicle routing): ILS with SISR-style
destroy/repair + RVND local search, followed by a CPLEX set-partitioning phase over collected
routes. Benchmarked against `instances/bks.csv` (best-known solutions from Marques et al. 2020,
final published values). See `src/main.cpp` for the exact wiring.

## Knowledge base (when the basic-memory MCP server is available)

The research knowledge base is a Basic Memory project reachable **only through the MCP tools**
(`bm_search`, `bm_read`, `bm_write`, `bm_edit`, `bm_context`) — never by reading or editing its
files on disk, with no exceptions (including the state document). Discover it with
`bm_project(command='list')` (project `2ecvrp`); conventions live in its `home` note:
`lit/` per-paper memos (the retrievable unit of literature knowledge), `log/` the experiment
journal, `decisions/` ADRs, `proposals/` method hypotheses. The state document (note "Project
State — 2E-VRP Research Loop") holds consolidated project state.

Session protocol: (1) start by `bm_read` of the state document and `bm_search` for the task's
topic; (2) write reusable knowledge (experiment results, paper syntheses, decisions) to the KB
via `bm_write` as you produce it — raw outputs stay in `out/`, the KB holds syntheses and
pointers; (3) end by appending to the changelog (note `log/project-changelog`) via `bm_edit`, updating the
state document when the current state changes and, for substantive work, adding a `log/` note.

## Commands

```bash
# build (g++-14 is forced by CMakeLists on Linux; CPLEX required)
cmake --preset release && cmake --build --preset release    # -> out/build/release/2ECVRP

# full test suite (debug config, ASan/UBSan)
cmake --workflow --preset test

# solver
./out/build/release/2ECVRP -t 60 -s 42 -o out.json instances/Set2a/E-n22-k4-s6-17.dat

# benchmark batch (resumable: skips existing outputs; Set6b excluded by design)
python3 scripts/executor.py <out_folder> <n_threads> [-e <executions>]

# viz dashboard (uv project; Python managed by uv, never system python)
cd viz && uv run viz      # http://localhost:8052
```

**Long jobs (minutes+): never run as children of your session/terminal.** Detach with
`setsid nohup <cmd> > <log> 2>&1 < /dev/null &` and monitor via the log/output files — the batch
runner and the viz app are resumable/restartable by design.

## Critical conventions

- **Vertex indexing** (everywhere: distances, demands, routes):
  depot = `0`; satellites = `1..nbSatellites`; customers = `nbSatellites+1..`.
- **Two vertex types**: `int` (second echelon, plain vertex id) and `FeVertex{id, demand}`
  (first echelon, supports split satellite deliveries). Use `VertexTraits<V>` for uniform access.
  `FeVertex` has no implicit int conversion (deleted on purpose) and equality compares id+demand.
- **Objective = `CostViol`** (lexicographic: minimize violation first, then cost).
- **Feasible-only route pool**: `RoutePools` stores routes by hash; SP selects among them.
- **SearchContext** tracks closed/available satellites and grace-period counters; destroy/repair
  operators must respect `isSourceAvailable<V>()` and `inGracePeriod()`.
- **Keep algorithms and search state apart**: a component that runs a search step (descent,
  neighborhood, repair, destroy) holds its configuration, not what it learned in earlier calls. Put
  that in a separate state object that the caller owns and passes in, one per context whose histories
  must not mix. Example: `InterRVND` is the algorithm; the ILS owns one `DescentState` per echelon and
  passes it to `improve()`. When both echelons shared that state inside `InterRVND`, each
  first-echelon descent overwrote what was known about the customer routes.
  - Check stored knowledge against route contents, never route indices or the identity of a solution:
    the ILS rolls back, resets and restarts solutions between calls.
  - A component may keep scratch buffers that carry no meaning between calls, call counters
    (`CallStatistics`), and pure caches, whose entries depend only on their key and so can change the
    speed but never the result (`FirstEchelonSplit`). The statistics of a memo live next to the memo.
  - What differs between echelons is configuration: list it where the solver is wired
    (`src/main.cpp`), not in type checks inside the algorithm.
- Naming: `camelCase` functions/variables, `PascalCase` types, `UPPER_SNAKE_CASE` constants.
- **Comments**: every class and function has a doc block (`/** @brief ... */`) saying what it does in
  routing terms, with `@param`/`@return`; non-obvious steps, constants and invariants get a short
  comment; blank lines separate logical blocks. Comments describe the code as it is now: when you
  change code, fix or delete the comments it made wrong (a stale comment is worse than none), and
  do not strip existing useful comments from code you only touch in passing.
- **New source files must be added to the CMake target lists** in `CMakeLists.txt` (`DATA`,
  `ALGORITHMS`, `MOVES`, `NEIGHBORHOODS`, `UTILS`) and to the matching test target when applicable —
  otherwise they are silently not built.

## Constraints and gotchas

- CPLEX is required at configure time. Expected at `/opt/ibm/ILOG/CPLEX_Studio*` (auto-detected)
  or via `CPLEX_HOME`/`CPLEX_DIR`. The installed academic build is unrestricted (do not "fix"
  license errors — there are none).
- Release builds define `VALIDATE_SOLUTIONS`: every solution in the output history passes through
  `Validators::validateSolution` — code paths that produce solutions must keep it green.
- **Set6b is excluded from all runs** on purpose: those instances have satellite handling costs
  (3-column coordinates) which the data parser does not support (`Data.cpp` asserts 2 values per
  coordinate). Do not "fix" this by parsing the third column without implementing handling costs in
  the cost model.
- `instances/bks.csv` holds the **best-known solutions from the literature only** — published
  values (Marques et al. 2020 final; Zamal et al. 2025 supp. for the Set7 instances Marques' BCP
  could not solve), with the `source` column tracking which publication each value came from.
  **Never add our own solver results to bks.csv** (they live in `out/` and appear in the viz as
  the heuristic category); when a paper publishes a better value, update the row and its source.
  When the paywalled MF 2021 / VFFK 2022 per-instance values become available, cross-check and
  update.
- Tests mirror `src/` structure; when changing solver APIs (signatures taking `SearchContext`,
  `EchelonSolution::newRoute`, etc.), update the test call sites in the same change.
- `viz/` is an independent uv project (`uv run viz`); never use system Python or pip there.
  Redis is only required in the Docker deployment; local runs use the built-in SimpleCache.
