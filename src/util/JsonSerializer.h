#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <tuple>

#include "algos/SearchStatistics.h"
#include "algos/sp/SetPartitioning.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/ExecutionParameters.h"

/**
 * @brief Serializes a solution to JSON format and writes it to a file
 * @param solution The solution to serialize
 * @param execTime Total execution time in seconds
 * @param ilsCost Cost at the end of ILS
 * @param ilsTime Time at the end of ILS in seconds
 * @param set Instance set name
 * @param name Instance name
 * @param params Execution parameters
 * @param outputFile Path to the output file
 */

using namespace nlohmann;

struct JsonSerializer {
    static ordered_json result(
        const SolutionHistory& solutionHistory,
        const ExecutionParameters& params,
        int execTime,
        const RoutePools& routePools,
        const SPResult& spResult,
        const SearchStatistics& statistics = {}
    ) {
        ordered_json j;

        // Extract instance set and name from path
        auto path = std::filesystem::path(params.instancePath);
        j["set"] = path.parent_path().filename().string();
        j["name"] = path.stem().string();

        j["execution_time"] = execTime;

        // Parameters
        j["params"] = {
            {"seed", params.seed},
            {"max_iterations", params.nbRestarts},
            {"max_no_improvement_iterations", params.maxNoImprovementIterations},
            {"time_limit", params.timeLimit},
            {"related_vertex_ratio", params.relatedVertexRatio},
            {"random_route_ratio", params.randomRouteRatio},
            {"biased_vertex_ratio", params.biasedVertexRatio},
            {"close_satellite_probability", params.closeSatelliteProbability},
            {"grace_period_threshold", params.gracePeriodThreshold},
            {"use_related_destroy", params.useRelatedDestroy},
            {"use_biased_destroy", params.useBiasedDestroy}
        };

        j["sp_result"] = {
            {"status", spResult.terminationStatus},
            {"execution_time", spResult.executionTime},
            {"nb_fe_routes", routePools.fe.routes.size()},
            {"nb_se_routes", routePools.se.routes.size()},
            {"incumbents", ordered_json::array()}
        };
        for (const auto& incumbent : spResult.incumbents) {
            j["sp_result"]["incumbents"].push_back(
                {{"time", incumbent.time}, {"cost", incumbent.cost}, {"improved_cost", incumbent.improvedCost}}
            );
        }

        j["search_statistics"] = JsonSerializer::searchStatistics(statistics);

        ordered_json moveNames;
        moveNames["intra"] = MoveStatistics::moveNames.at(MoveType::Intra);
        moveNames["inter"] = MoveStatistics::moveNames.at(MoveType::Inter);
        j["move_names"] = moveNames;

        j["solutions"] = ordered_json::array();
        for (const auto& solution : solutionHistory) {
            ordered_json solutions;
            solutions["algo"] = solution.algo;
            solutions["time"] = solution.time;
            solutions["solution"] = JsonSerializer::solution(solution.solution);

            if (solution.stats != nullptr) {
                solutions["move_statistics"] = {
                    {"fe", JsonSerializer::applyCount(solution.stats->feApplyCount)},
                    {"se", JsonSerializer::applyCount(solution.stats->seApplyCount)}
                };
            }
            j["solutions"].push_back(solutions);
        }

        if (params.saveRoutePools) {
            j["route_pools"] = {
                {"fe", JsonSerializer::routePool(routePools.fe)},
                {"se", JsonSerializer::routePool(routePools.se)}
            };
        }

        return j;
    }

    /**
     * @brief Serializes the statistics of the search.
     *
     * Times are in milliseconds. The times of the neighborhoods are estimates from a sample of their calls and are
     * part of the two descent phases. Neighborhoods that were never called on an echelon are omitted there.
     *
     * @param statistics Statistics collected at the end of the ILS.
     * @return JSON object with the phase times, restarts, memos, ruin operators and neighborhoods.
     */
    static ordered_json searchStatistics(const SearchStatistics& statistics) {
        const auto memo = [](const MemoStatistics& m) {
            return ordered_json{{"lookups", m.lookups}, {"hits", m.hits}};
        };

        ordered_json j;
        j["time"] = {
            {"se_descent", statistics.phaseMs(SearchPhase::SecondEchelonDescent)},
            {"fe_rebuild", statistics.phaseMs(SearchPhase::FirstEchelonRebuild)},
            {"fe_descent", statistics.phaseMs(SearchPhase::FirstEchelonDescent)},
            {"perturbation", statistics.phaseMs(SearchPhase::Perturbation)}
        };

        j["restarts"] = ordered_json::array();
        for (const auto& restart : statistics.restarts) {
            j["restarts"].push_back(
                {{"start", restart.startMs},
                 {"end", restart.endMs},
                 {"best_found", restart.bestMs},
                 {"best_cost", restart.bestCost},
                 {"iterations", restart.iterations},
                 {"accepted", restart.accepted},
                 {"new_bests", restart.newBests},
                 {"resets", restart.resets}}
            );
        }

        j["memos"] = {
            {"fe_plans", memo(statistics.firstEchelonPlans)},
            {"route_pairs", memo(statistics.cleanPairs)},
            {"intra_routes", memo(statistics.cleanRoutes)}
        };

        j["ruins"] = ordered_json::array();
        for (const auto& ruin : statistics.ruins) {
            j["ruins"].push_back(
                {{"name", ruin.name}, {"uses", ruin.uses}, {"accepted", ruin.accepted}, {"new_bests", ruin.newBests}}
            );
        }

        const auto neighborhoods = [&statistics](CallStatistics EchelonCallStatistics::* echelon) {
            ordered_json list = ordered_json::array();
            for (const auto& neighborhood : statistics.neighborhoods) {
                const CallStatistics& calls = neighborhood.calls.*echelon;
                if (calls.calls == 0) continue;
                list.push_back(
                    {{"name", neighborhood.name},
                     {"calls", calls.calls},
                     {"successes", calls.successes},
                     {"time", calls.estimatedMs()}}
                );
            }
            return list;
        };
        j["neighborhoods"] = {
            {"fe", neighborhoods(&EchelonCallStatistics::fe)}, {"se", neighborhoods(&EchelonCallStatistics::se)}
        };
        return j;
    }

    /**
     * @brief Serializes a route pool to a deterministically ordered JSON array.
     *
     * Routes are sorted by (source, routeCost, vertices) so output does not depend
     * on hash-map iteration order. Each entry records the route geometry together
     * with its load, route cost, and best enclosing solution cost.
     *
     * @tparam V Vertex type of the pool (`FeVertex` for first echelon, `int` for second).
     * @param pool Route pool collected during the search.
     * @return JSON array of serialized pool routes.
     */
    template <typename V>
    static ordered_json routePool(const RoutePool<V>& pool) {
        auto routes = pool.getRoutes();
        std::sort(routes.begin(), routes.end(), [](const PoolRoute& a, const PoolRoute& b) {
            return std::tie(a.source, a.routeCost, a.vertices) < std::tie(b.source, b.routeCost, b.vertices);
        });

        ordered_json arr = ordered_json::array();
        for (const auto& route : routes) {
            ordered_json routeJson;
            routeJson["source"] = route.source;
            routeJson["vertices"] = route.vertices;
            routeJson["load"] = route.load;
            routeJson["route_cost"] = route.routeCost;
            routeJson["solution_cost"] = route.solutionCost;
            arr.push_back(std::move(routeJson));
        }

        return arr;
    }

    static ordered_json solution(const Solution& solution) {
        ordered_json j;
        j["cost"] = solution.costViol.cost;

        // First echelon routes
        j["fe_routes"] = ordered_json::array();
        for (const auto& route : solution.fe) {
            ordered_json routeJson;
            routeJson["source"] = route.source;

            std::vector<int> vertices;
            std::vector<int> deliveredDemands;
            vertices.reserve(route.size());
            deliveredDemands.reserve(route.size());
            for (const FeVertex& vertex : route) {
                vertices.push_back(vertex.id);
                deliveredDemands.push_back(vertex.demand);
            }
            routeJson["vertices"] = vertices;
            routeJson["demands"] = deliveredDemands;

            j["fe_routes"].push_back(routeJson);
        }

        // Sort second echelon routes by source for consistent output
        auto seSolution = solution.se;
        std::sort(seSolution.begin(), seSolution.end(), [](const auto& a, const auto& b) {
            return a.source < b.source;
        });

        // Second echelon routes
        j["se_routes"] = ordered_json::array();
        for (const auto& route : seSolution) {
            ordered_json routeJson;
            routeJson["source"] = route.source;

            std::vector<int> vertices;
            vertices.reserve(route.size());
            for (size_t i = 0; i < route.size(); ++i) {
                vertices.push_back(route.id(i));
            }
            routeJson["vertices"] = vertices;

            j["se_routes"].push_back(routeJson);
        }

        return j;
    }

    static ordered_json applyCount(
        const std::unordered_map<MoveType, std::unordered_map<std::string, size_t> >& applyCount
    ) {
        ordered_json j;
        j["intra"] = applyCount.at(MoveType::Intra);
        j["inter"] = applyCount.at(MoveType::Inter);
        return j;
    }
};
