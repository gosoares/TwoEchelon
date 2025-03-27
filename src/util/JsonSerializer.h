#pragma once

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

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
        const Solution& solution,
        const ExecutionParameters& params,
        int execTime,
        const RoutePools& routePools,
        const std::vector<IlsImprovedSolution>& ilsSolutions
    ) {
        ordered_json j;

        // Extract instance set and name from path
        auto path = std::filesystem::path(params.instancePath);
        j["set"] = path.parent_path().filename().string();
        j["name"] = path.stem().string();

        j["execution_time"] = execTime;

        j["solution"] = JsonSerializer::solution(solution);

        // Parameters
        j["params"] = {
            {"seed", params.seed},
            {"max_iterations", params.maxIterations},
            {"max_no_improvement_iterations", params.maxNoImprovementIterations}
        };

        j["nb_route_pool"] = {{"fe", routePools.fe.routes.size()}, {"se", routePools.se.routes.size()}};

        ordered_json moveNames;
        moveNames["intra"] = MoveStatistics::moveNames.at(MoveType::Intra);
        moveNames["inter"] = MoveStatistics::moveNames.at(MoveType::Inter);
        j["move_names"] = moveNames;

        j["ils_solutions"] = ordered_json::array();
        for (const auto& ilsSolution : ilsSolutions) {
            ordered_json ilsJson;
            ilsJson["iteration"] = ilsSolution.iteration;
            ilsJson["time"] = ilsSolution.time;
            ilsJson["solution"] = JsonSerializer::solution(ilsSolution.solution);

            ordered_json moveStatistics;
            moveStatistics["fe"] = JsonSerializer::applyCount(ilsSolution.stats.feApplyCount);
            moveStatistics["se"] = JsonSerializer::applyCount(ilsSolution.stats.seApplyCount);
            ilsJson["move_statistics"] = moveStatistics;
            j["ils_solutions"].push_back(ilsJson);
        }

        return j;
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
