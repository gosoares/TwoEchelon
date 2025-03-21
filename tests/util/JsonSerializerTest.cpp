#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "data/CostViol.h"
#include "data/Route.h"
#include "data/RoutePool.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/ExecutionParameters.h"
#include "util/JsonSerializer.h"

namespace fs = std::filesystem;

TEST(JsonSerializerTest, SerializeResultToJson) {
    // Create test solution
    Solution solution(2);  // 2 satellites

    // Add a first echelon route
    auto& feRoute = solution.fe.newRoute(0);  // From depot
    feRoute.push_back(FeVertex{1, 0});        // id, demand
    feRoute.push_back(FeVertex{2, 0});

    // Add a second echelon route
    auto& seRoute = solution.se.newRoute(1);  // From satellite 1
    seRoute.push_back(10);
    seRoute.push_back(11);
    seRoute.push_back(12);

    // Set cost
    solution.costViol.cost = 100.5;

    // Create test parameters
    ExecutionParameters params;
    params.seed = 42;
    params.maxIterations = 80;
    params.maxNoImprovementIterations = 200;
    params.instancePath = "instances/Set2a/E-n22-k4-s6-17.dat";
    params.outputFile = "test_output.json";
    params.logLevel = spdlog::level::info;

    // Create test route pools and add solution
    RoutePools routePools;
    routePools.push(solution);

    // Create test ILS solutions
    std::vector<IlsImprovedSolution> ilsSolutions;
    ilsSolutions.push_back({solution, 1, 5});
    ilsSolutions.push_back({solution, 2, 10});

    // Execute serialization
    auto result = JsonSerializer::result(
        solution,
        params,
        15,    // execTime
        95.5,  // ilsCost
        12,    // ilsTime
        routePools,
        ilsSolutions
    );

    // Write result to file
    std::ofstream output(params.outputFile);
    ASSERT_TRUE(output.is_open());
    output << result.dump(2);
    output.close();

    // Verify file exists
    ASSERT_TRUE(fs::exists(params.outputFile));

    // Read and parse JSON
    std::ifstream input(params.outputFile);
    ASSERT_TRUE(input.is_open());
    nlohmann::json j;
    input >> j;
    input.close();

    // Verify instance information
    EXPECT_EQ(j["set"], "Set2a");
    EXPECT_EQ(j["name"], "E-n22-k4-s6-17");

    // Verify execution results
    EXPECT_DOUBLE_EQ(j["execution_time"], 15);

    // Verify solution details
    EXPECT_DOUBLE_EQ(j["solution"]["cost"], 100.5);

    // Verify parameters
    EXPECT_EQ(j["params"]["seed"], 42);
    EXPECT_EQ(j["params"]["maxIterations"], 80);
    EXPECT_EQ(j["params"]["maxNoImprovementIterations"], 200);

    // Verify route pools
    EXPECT_EQ(j["nb_route_pool"]["fe"], 1);
    EXPECT_EQ(j["nb_route_pool"]["se"], 1);

    // Verify ILS solutions
    ASSERT_EQ(j["ils_solutions"].size(), 2);
    EXPECT_EQ(j["ils_solutions"][0]["iteration"], 1);
    EXPECT_EQ(j["ils_solutions"][0]["time"], 5);
    EXPECT_DOUBLE_EQ(j["ils_solutions"][0]["solution"]["cost"], 100.5);
    EXPECT_EQ(j["ils_solutions"][1]["iteration"], 2);
    EXPECT_EQ(j["ils_solutions"][1]["time"], 10);
    EXPECT_DOUBLE_EQ(j["ils_solutions"][1]["solution"]["cost"], 100.5);

    // Verify first echelon routes
    ASSERT_EQ(j["solution"]["fe_routes"].size(), 1);
    EXPECT_EQ(j["solution"]["fe_routes"][0]["source"], 0);
    ASSERT_EQ(j["solution"]["fe_routes"][0]["vertices"].size(), 2);
    EXPECT_EQ(j["solution"]["fe_routes"][0]["vertices"][0], 1);
    EXPECT_EQ(j["solution"]["fe_routes"][0]["vertices"][1], 2);

    // Verify second echelon routes
    ASSERT_EQ(j["solution"]["se_routes"].size(), 1);
    EXPECT_EQ(j["solution"]["se_routes"][0]["source"], 1);
    ASSERT_EQ(j["solution"]["se_routes"][0]["vertices"].size(), 3);
    EXPECT_EQ(j["solution"]["se_routes"][0]["vertices"][0], 10);
    EXPECT_EQ(j["solution"]["se_routes"][0]["vertices"][1], 11);
    EXPECT_EQ(j["solution"]["se_routes"][0]["vertices"][2], 12);

    // Cleanup
    fs::remove(params.outputFile);
}
