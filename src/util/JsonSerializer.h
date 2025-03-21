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
struct JsonSerializer {
    static void solution(
        const Solution& solution, const ExecutionParameters& params, int execTime, double ilsCost, int ilsTime
    ) {
        nlohmann::ordered_json j;

        // Extract instance set and name from path
        auto path = std::filesystem::path(params.instancePath);
        j["set"] = path.parent_path().filename().string();
        j["name"] = path.stem().string();

        // Algorithm results
        j["cost"] = solution.costViol.cost;
        j["execution_time"] = execTime;
        j["ils_cost"] = ilsCost;
        j["ils_time"] = ilsTime;

        // Parameters
        j["params"] = {
            {"seed", params.seed},
            {"maxIterations", params.maxIterations},
            {"maxNoImprovementIterations", params.maxNoImprovementIterations}
        };

        // First echelon routes
        j["fe_routes"] = nlohmann::ordered_json::array();
        for (const auto& route : solution.fe) {
            nlohmann::ordered_json routeJson;
            routeJson["source"] = route.source;

            std::vector<int> vertices;
            vertices.reserve(route.size());
            for (size_t i = 0; i < route.size(); ++i) {
                vertices.push_back(route.id(i));
            }
            routeJson["vertices"] = vertices;

            j["fe_routes"].push_back(routeJson);
        }

        // Sort second echelon routes by source for consistent output
        auto seSolution = solution.se;
        std::sort(seSolution.begin(), seSolution.end(), [](const auto& a, const auto& b) {
            return a.source < b.source;
        });

        // Second echelon routes
        j["se_routes"] = nlohmann::ordered_json::array();
        for (const auto& route : seSolution) {
            nlohmann::ordered_json routeJson;
            routeJson["source"] = route.source;

            std::vector<int> vertices;
            vertices.reserve(route.size());
            for (size_t i = 0; i < route.size(); ++i) {
                vertices.push_back(route.id(i));
            }
            routeJson["vertices"] = vertices;

            j["se_routes"].push_back(routeJson);
        }

        // Write to file with indentation
        std::ofstream output(params.outputFile);
        if (!output.is_open()) {
            throw std::runtime_error("Failed to open output file: " + params.outputFile.string());
        }
        output << j.dump(2);
        output.close();
    }
};
