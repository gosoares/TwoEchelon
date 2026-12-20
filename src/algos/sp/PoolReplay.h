#pragma once

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/Solution.h"

/**
 * @brief Loading of a saved second-echelon route pool and of a starting solution, used to re-run only the
 * set-partitioning phase on the pool of an earlier execution.
 *
 * The pool comes from the `route_pools.se` array of an output file written with `--save-route-pools`. The
 * starting solution comes either from the cheapest ILS entry of the same file or from a solution file with
 * `fe_routes` and `se_routes` arrays (a best known solution).
 */
namespace PoolReplay {

using Json = nlohmann::json;

/** @brief Reads and parses a JSON file; throws `std::runtime_error` when it cannot be opened. */
inline Json readJson(const std::string& path) {
    std::ifstream input(path);
    if (!input.is_open()) {
        throw std::runtime_error("Cannot open " + path);
    }
    return Json::parse(input);
}

/**
 * @brief Fills `pool` with the saved second-echelon routes.
 *
 * When `cap` is positive only the `cap` routes with the lowest `solution_cost` (cost of the best solution that
 * contained the route) are kept, ties broken by route cost. Route costs and loads are recomputed from the
 * instance, so the saved values are only used for the ranking.
 *
 * @param run Parsed output file of an earlier execution (needs `route_pools.se`)
 * @param data Problem data of the same instance
 * @param cap Maximum number of routes to keep; 0 keeps all of them
 * @param pool Pool to fill (pushed routes are stored by hash)
 * @return Number of routes in the saved pool before the cap
 */
inline size_t loadPool(const Json& run, const Data& data, size_t cap, RoutePool<int>& pool) {
    if (!run.contains("route_pools")) {
        throw std::runtime_error("The output file has no route_pools (run with --save-route-pools)");
    }
    const auto& saved = run.at("route_pools").at("se");

    std::vector<size_t> order(saved.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    if (cap > 0 && cap < order.size()) {
        std::stable_sort(order.begin(), order.end(), [&saved](size_t a, size_t b) {
            const double sa = saved[a].at("solution_cost").get<double>();
            const double sb = saved[b].at("solution_cost").get<double>();
            if (sa != sb) return sa < sb;
            return saved[a].at("route_cost").get<double>() < saved[b].at("route_cost").get<double>();
        });
        order.resize(cap);
    }

    for (size_t index : order) {
        const auto& entry = saved[index];
        Route<int> route(entry.at("source").get<int>(), entry.at("vertices").get<std::vector<int>>());
        route.syncStats(data.se);
        pool.push(route, entry.at("solution_cost").get<double>());
    }
    return saved.size();
}

/**
 * @brief Builds a solution from `fe_routes` / `se_routes` arrays.
 *
 * Second-echelon routes are taken as listed. First-echelon routes keep their satellite order; their delivered
 * demands are used when present and non-zero, otherwise they are recomputed: the demand of each satellite
 * (sum of the loads of the second-echelon routes leaving it) is spread over the first-echelon routes that
 * visit it, filling each vehicle up to its capacity in route order. The function throws when the demand does
 * not fit.
 *
 * @param node JSON object with `fe_routes` and `se_routes`
 * @param data Problem data of the same instance
 * @return The synchronized solution
 */
inline Solution buildSolution(const Json& node, const Data& data) {
    Solution solution(data.nbSatellites);

    for (const auto& entry : node.at("se_routes")) {
        auto& route =
            solution.se.newRoute(entry.at("source").get<int>(), entry.at("vertices").get<std::vector<int>>());
        route.syncStats(data.se);
    }
    solution.syncSatelliteDemands();

    // The saved demands are trusted only when every first-echelon route carries some load
    bool haveDemands = true;
    for (const auto& entry : node.at("fe_routes")) {
        int total = 0;
        if (entry.contains("demands")) {
            for (int demand : entry.at("demands").get<std::vector<int>>()) total += demand;
        }
        if (total == 0) haveDemands = false;
    }

    std::vector<int> remaining = solution.satelliteDemands;
    for (const auto& entry : node.at("fe_routes")) {
        const auto ids = entry.at("vertices").get<std::vector<int>>();
        std::vector<int> demands(ids.size(), 0);
        if (haveDemands) {
            demands = entry.at("demands").get<std::vector<int>>();
        }
        std::vector<FeVertex> vertices;
        for (size_t i = 0; i < ids.size(); ++i) {
            vertices.push_back(FeVertex{ids[i], demands[i]});
        }
        solution.fe.newRoute(entry.at("source").get<int>(), std::move(vertices));
    }

    if (!haveDemands) {
        // Spread each satellite demand over the first-echelon routes that visit it
        for (size_t k = 0; k < solution.fe.size(); ++k) {
            auto& route = solution.fe[k];
            int load = 0;
            for (size_t i = 0; i < route.size(); ++i) {
                const int satellite = route.id(i);
                const int room = data.fe.vehicleCapacity - load;
                const int take = std::min(room, remaining[satellite]);
                // FeVertex is stored by value in the route; rebuild it with the assigned demand
                route[i] = FeVertex{satellite, take};
                remaining[satellite] -= take;
                load += take;
            }
        }
        for (int satellite : data.satellites) {
            if (remaining[satellite] != 0) {
                throw std::runtime_error(
                    "First-echelon demand of satellite " + std::to_string(satellite) +
                    " does not fit in the listed vehicles"
                );
            }
        }
    }

    for (size_t k = 0; k < solution.fe.size(); ++k) {
        solution.fe[k].syncStats(data.fe);
    }
    solution.syncStats();
    return solution;
}

/** @brief Returns the cheapest solution among the entries whose algorithm is `algo` in the `solutions` array of `run`. */
inline const Json& cheapestSolutionOf(const Json& run, const std::string& algo) {
    const Json* found = nullptr;
    for (const auto& entry : run.at("solutions")) {
        if (entry.at("algo").get<std::string>() != algo) continue;
        const auto& candidate = entry.at("solution");
        if (found == nullptr || candidate.at("cost").get<double>() < found->at("cost").get<double>()) {
            found = &candidate;
        }
    }
    if (found == nullptr) {
        throw std::runtime_error("No " + algo + " solution in the output file");
    }
    return *found;
}

/** @brief Pushes the routes of `solution` into `pool` (the ILS does the same with its best solutions). */
inline void addSolutionRoutes(const Solution& solution, RoutePool<int>& pool) {
    pool.push(solution.se, solution.costViol.cost);
}

}  // namespace PoolReplay
