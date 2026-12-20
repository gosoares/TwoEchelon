#pragma once

#include <ilcplex/ilocplex.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/Solution.h"

/** @brief A first-echelon truck route over a set of satellites, with the optimal visiting order. */
struct FeRoutePath {
    unsigned mask;                 ///< Bit `s - 1` is set when satellite `s` is on the route
    std::vector<int> satellites;   ///< Satellites in visiting order (depot to depot)
    double cost;                   ///< Length of the tour depot, satellites in order, depot
};

/**
 * @brief Enumerates every set of at most `maxSize` satellites with its shortest tour from and to the depot.
 *
 * Dynamic programming over subsets (Held-Karp): `tour[mask][last]` is the shortest path that leaves the depot,
 * visits exactly the satellites of `mask` and ends at `last`. The tour of a set is the best `last` plus the
 * way back to the depot.
 *
 * @param data Problem data (first-echelon distances)
 * @param maxSize Largest number of satellites on one route
 * @return One entry per non-empty set with at most `maxSize` satellites, ordered by mask
 */
inline std::vector<FeRoutePath> enumerateFeRoutes(const Data& data, int maxSize) {
    const int n = data.nbSatellites;
    const size_t nbMasks = size_t(1) << n;
    const double inf = std::numeric_limits<double>::infinity();

    std::vector<double> tour(nbMasks * n, inf);
    std::vector<signed char> previous(nbMasks * n, -1);
    for (int i = 0; i < n; ++i) {
        tour[(size_t(1) << i) * n + i] = data.fe.distance(0, i + 1);
    }

    for (size_t mask = 1; mask < nbMasks; ++mask) {
        if (std::popcount(mask) >= maxSize) continue;  // sets of the maximum size are not extended
        for (int last = 0; last < n; ++last) {
            const double base = tour[mask * n + last];
            if (base == inf) continue;
            for (int next = 0; next < n; ++next) {
                if (mask & (size_t(1) << next)) continue;
                const size_t extended = mask | (size_t(1) << next);
                const double candidate = base + data.fe.distance(last + 1, next + 1);
                if (candidate < tour[extended * n + next]) {
                    tour[extended * n + next] = candidate;
                    previous[extended * n + next] = static_cast<signed char>(last);
                }
            }
        }
    }

    std::vector<FeRoutePath> paths;
    for (size_t mask = 1; mask < nbMasks; ++mask) {
        if (std::popcount(mask) > maxSize) continue;
        int bestLast = -1;
        double bestCost = inf;
        for (int last = 0; last < n; ++last) {
            const double base = tour[mask * n + last];
            if (base == inf) continue;
            const double total = base + data.fe.distance(last + 1, 0);
            if (total < bestCost) {
                bestCost = total;
                bestLast = last;
            }
        }

        // Walk the predecessors back from the last satellite to rebuild the order
        std::vector<int> order;
        size_t current = mask;
        int last = bestLast;
        while (last != -1) {
            order.push_back(last + 1);
            const int before = previous[current * n + last];
            current &= ~(size_t(1) << last);
            last = before;
        }
        std::reverse(order.begin(), order.end());
        paths.push_back({static_cast<unsigned>(mask), std::move(order), bestCost});
    }
    return paths;
}

/** @brief Figures of one model test (formulation, bound and size), written to the replay result file. */
struct ModelTestResult {
    std::string status;         ///< "Optimal", "TimeLimit:Feasible" or "TimeLimit:NoSolution"
    double objective = std::numeric_limits<double>::quiet_NaN();
    double bestBound = std::numeric_limits<double>::quiet_NaN();
    double gap = std::numeric_limits<double>::quiet_NaN();  ///< relative MIP gap at the end (fraction)
    double solveSeconds = 0;    ///< wall-clock time of the MIP solve (the root LP solve is not included)
    double rootLpBound = std::numeric_limits<double>::quiet_NaN();  ///< bound of the plain LP relaxation
    int rows = 0;               ///< constraints of the extracted model
    int columns = 0;            ///< variables of the extracted model
    int feRoutes = 0;           ///< first-echelon route variables (route-based model only)
};

/**
 * @brief Set-partitioning model whose first echelon is described by truck routes instead of arc flows.
 *
 * Second echelon: as in `SetPartitioning`, one binary `y` per pool route, every customer covered once, at most
 * `maxVehiclesPerSource` routes per satellite and `nbVehicles` routes in total.
 *
 * First echelon: one integer `lambda[p]` per satellite set (number of trucks that drive the shortest tour of
 * the set) and one continuous `q[p][s]` per satellite of the set (demand delivered there by those trucks).
 *  - the load delivered by the trucks of a route does not exceed `lambda[p] * vehicleCapacity`;
 *  - the demand delivered to a satellite over all routes equals the load of the selected second-echelon
 *    routes that leave it;
 *  - at most `fe.nbVehicles` trucks in total, and (optional cut) at least total demand over capacity, rounded up.
 * Objective: tour lengths times trucks plus the cost of the selected pool routes. With every satellite set
 * this model has the same optimum as the arc-flow model; a size limit gives a restriction of it.
 *
 * Solver setup matches `SetPartitioning` (one thread, RINS and local branching, polishing at 55% of the
 * limit) but without callbacks: the model is tested on its own.
 */
struct SetPartitioningFeRoutes {
    const Data& data;
    IloEnv env;
    IloModel model;
    IloCplex cplex;

    std::vector<PoolRoute> seRoutes;   ///< Snapshot of the second-echelon pool; seRoutes[r] <-> y[r]
    std::vector<size_t> seHashes;      ///< Hash of each snapshot route
    std::vector<FeRoutePath> feRoutes; ///< Enumerated truck routes; feRoutes[p] <-> lambda[p], q[p]

    IloBoolVarArray y;
    IloNumVarArray lambda;
    IloArray<IloNumVarArray> q;

    /**
     * @brief Builds the model.
     *
     * @param data Problem data
     * @param pool Second-echelon route pool; its routes become the `y` variables
     * @param maxSatellitesPerRoute Largest number of satellites on an enumerated truck route
     * @param minTrucksCut adds the lower bound on the number of trucks (total demand over truck capacity, rounded up)
     */
    SetPartitioningFeRoutes(
        const Data& data, const RoutePool<int>& pool, int maxSatellitesPerRoute, bool minTrucksCut = true
    )
        : data(data)
        , env()
        , model(env)
        , cplex(model)
        , feRoutes(enumerateFeRoutes(data, maxSatellitesPerRoute))
        , lambda(env)
        , q(env) {
        for (const auto& [hash, route] : pool.routes) {
            seRoutes.push_back(route);
            seHashes.push_back(hash);
        }
        y = IloBoolVarArray(env, seRoutes.size());
        model.add(y);

        cplex.setOut(env.getNullStream());
        cplex.setParam(IloCplex::Param::Threads, 1);
        cplex.setParam(IloCplex::Param::MIP::Strategy::RINSHeur, 30);
        cplex.setParam(IloCplex::Param::MIP::Strategy::LBHeur, true);

        // First echelon variables
        const double feCap = static_cast<double>(data.fe.vehicleCapacity);
        lambda = IloNumVarArray(env, feRoutes.size(), 0, data.fe.nbVehicles, ILOINT);
        model.add(lambda);
        q = IloArray<IloNumVarArray>(env, feRoutes.size());
        for (size_t p = 0; p < feRoutes.size(); ++p) {
            q[p] = IloNumVarArray(env, feRoutes[p].satellites.size(), 0, feCap, ILOFLOAT);
            model.add(q[p]);
        }

        // Objective
        IloExpr obj(env);
        for (size_t p = 0; p < feRoutes.size(); ++p) obj += feRoutes[p].cost * lambda[p];
        for (size_t r = 0; r < seRoutes.size(); ++r) obj += seRoutes[r].routeCost * y[r];
        model.add(IloMinimize(env, obj));
        obj.end();

        // Truck capacity: the load delivered on a route fits in its trucks
        for (size_t p = 0; p < feRoutes.size(); ++p) {
            IloExpr load(env);
            for (size_t k = 0; k < feRoutes[p].satellites.size(); ++k) load += q[p][k];
            model.add(load <= feCap * lambda[p]);
            load.end();
        }

        // At most fe.nbVehicles trucks in total
        {
            IloExpr trucks(env);
            for (size_t p = 0; p < feRoutes.size(); ++p) trucks += lambda[p];
            model.add(trucks <= data.fe.nbVehicles);
            if (minTrucksCut) {
                // Every truck carries at most the capacity and all demand leaves the depot (same cut as the arc-flow model)
                double totalDemand = 0;
                for (int c : data.customers) totalDemand += static_cast<double>(data.se.getDeliveredDemand(c));
                const double minTrucks = std::ceil(totalDemand / feCap - 1e-9);
                if (minTrucks > 0) {
                    IloExpr count(env);
                    for (size_t p = 0; p < feRoutes.size(); ++p) count += lambda[p];
                    model.add(count >= minTrucks);
                    count.end();
                }
            }
            trucks.end();
        }

        // Demand delivered to each satellite equals the load of the second-echelon routes that leave it
        std::vector<IloExpr> delivered;
        delivered.reserve(data.nbSatellites + 1);
        for (int s = 0; s <= data.nbSatellites; ++s) delivered.emplace_back(env);
        for (size_t p = 0; p < feRoutes.size(); ++p) {
            for (size_t k = 0; k < feRoutes[p].satellites.size(); ++k) {
                delivered[feRoutes[p].satellites[k]] += q[p][k];
            }
        }
        std::vector<IloExpr> picked;
        picked.reserve(data.nbSatellites + 1);
        for (int s = 0; s <= data.nbSatellites; ++s) picked.emplace_back(env);
        for (size_t r = 0; r < seRoutes.size(); ++r) {
            picked[seRoutes[r].source] += seRoutes[r].load * y[r];
        }
        for (int s : data.satellites) {
            model.add(delivered[s] == picked[s]);
        }
        for (auto& expr : delivered) expr.end();
        for (auto& expr : picked) expr.end();

        // Second echelon: each customer once, route limits per satellite and in total
        std::vector<IloExpr> cover;
        cover.reserve(data.customers.back() + 1);
        for (int c = 0; c <= data.customers.back(); ++c) cover.emplace_back(env);
        std::vector<IloExpr> perSatellite;
        perSatellite.reserve(data.nbSatellites + 1);
        for (int s = 0; s <= data.nbSatellites; ++s) perSatellite.emplace_back(env);
        IloExpr totalRoutes(env);
        for (size_t r = 0; r < seRoutes.size(); ++r) {
            for (int c : seRoutes[r].vertices) cover[c] += y[r];
            perSatellite[seRoutes[r].source] += y[r];
            totalRoutes += y[r];
        }
        for (int c : data.customers) model.add(cover[c] == 1);
        for (int s : data.satellites) model.add(perSatellite[s] <= data.se.maxVehiclesPerSource);
        model.add(totalRoutes <= data.se.nbVehicles);
        for (auto& expr : cover) expr.end();
        for (auto& expr : perSatellite) expr.end();
        totalRoutes.end();
    }

    /**
     * @brief Solves the LP relaxation, then the MIP warm started with `start`.
     *
     * @param start Feasible solution used as MIP start (its second-echelon routes must be in the pool)
     * @param timeLimit MIP wall-clock limit, in seconds
     * @param lpTimeLimit Wall-clock limit of the LP relaxation solve, in seconds
     * @return Status, objective, bound, gap, timing and model size
     */
    ModelTestResult run(const Solution& start, int timeLimit, int lpTimeLimit) {
        ModelTestResult result;
        result.feRoutes = static_cast<int>(feRoutes.size());

        // Root LP bound: relax y and lambda, solve, restore
        {
            IloNumVarArray discrete(env);
            for (size_t r = 0; r < seRoutes.size(); ++r) discrete.add(y[r]);
            discrete.add(lambda);
            IloConversion relax(env, discrete, ILOFLOAT);
            model.add(relax);
            cplex.setParam(IloCplex::Param::TimeLimit, lpTimeLimit);
            if (cplex.solve()) result.rootLpBound = cplex.getObjValue();
            result.rows = cplex.getNrows();
            model.remove(relax);
            relax.end();
            discrete.end();
        }

        addMipStart(start);
        cplex.setParam(IloCplex::Param::TimeLimit, timeLimit);
        cplex.setParam(IloCplex::Param::MIP::PolishAfter::Time, 0.55 * static_cast<double>(timeLimit));
        cplex.solve();

        result.columns = cplex.getNcols();
        result.solveSeconds = cplex.getTime();
        const auto status = cplex.getStatus();
        if (status == IloAlgorithm::Optimal) {
            result.status = "Optimal";
        } else if (status == IloAlgorithm::Feasible) {
            result.status = "TimeLimit:Feasible";
        } else {
            result.status = "TimeLimit:NoSolution";
        }
        if (status == IloAlgorithm::Optimal || status == IloAlgorithm::Feasible) {
            result.objective = cplex.getObjValue();
            result.gap = cplex.getMIPRelativeGap();
        }
        result.bestBound = cplex.getBestObjValue();
        return result;
    }

    /**
     * @brief Registers `solution` as a MIP start.
     *
     * Selects the pool routes of the solution; for each truck of the solution adds one truck on the route over
     * its satellite set and the demand delivered there. Trucks whose satellite set is not enumerated (a size
     * limit) are left out and CPLEX completes the start.
     *
     * @param solution Feasible solution to warm start from
     */
    void addMipStart(const Solution& solution) {
        std::unordered_map<size_t, int> posByHash;
        for (size_t r = 0; r < seRoutes.size(); ++r) posByHash[seHashes[r]] = static_cast<int>(r);
        std::unordered_map<unsigned, int> posByMask;
        for (size_t p = 0; p < feRoutes.size(); ++p) posByMask[feRoutes[p].mask] = static_cast<int>(p);

        IloNumVarArray vars(env);
        IloNumArray vals(env);
        auto hasher = std::hash<Route<int>>();
        for (const auto& route : solution.se) {
            vars.add(y[posByHash.at(hasher(route))]);
            vals.add(1);
        }

        std::vector<double> trucks(feRoutes.size(), 0);
        std::vector<std::vector<double>> delivered(feRoutes.size());
        for (const auto& truck : solution.fe) {
            if (truck.size() == 0) continue;
            unsigned mask = 0;
            for (size_t i = 0; i < truck.size(); ++i) mask |= 1u << (truck.id(i) - 1);
            auto it = posByMask.find(mask);
            if (it == posByMask.end()) continue;
            const int p = it->second;
            trucks[p] += 1;
            if (delivered[p].empty()) delivered[p].assign(feRoutes[p].satellites.size(), 0.0);
            for (size_t i = 0; i < truck.size(); ++i) {
                const auto& sats = feRoutes[p].satellites;
                const size_t k = std::find(sats.begin(), sats.end(), truck.id(i)) - sats.begin();
                delivered[p][k] += truck.demand(i, data.fe);
            }
        }
        for (size_t p = 0; p < feRoutes.size(); ++p) {
            if (trucks[p] == 0) continue;
            vars.add(lambda[p]);
            vals.add(trucks[p]);
            for (size_t k = 0; k < delivered[p].size(); ++k) {
                vars.add(q[p][k]);
                vals.add(delivered[p][k]);
            }
        }
        cplex.addMIPStart(vars, vals);
        vars.end();
        vals.end();
    }
};
