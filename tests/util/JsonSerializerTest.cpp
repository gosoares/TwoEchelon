#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "algos/sp/SetPartitioning.h"
#include "data/CostViol.h"
#include "data/Route.h"
#include "data/RoutePool.h"
#include "data/Solution.h"
#include "data/SolutionHistory.h"
#include "data/Vertex.h"
#include "local_search/MoveStatistics.h"
#include "local_search/inter_moves/InterSwapMove.h"
#include "local_search/intra_moves/IntraSwapMove.h"
#include "util/ExecutionParameters.h"
#include "util/JsonSerializer.h"

namespace fs = std::filesystem;

TEST(JsonSerializerTest, SerializeResultToJson) {
    // Create test solution
    Solution solution(2);  // 2 satellites

    // Add a first echelon route
    auto& feRoute = solution.fe.newRoute(0);  // From depot
    feRoute.push_back(FeVertex{1, 15});       // id, demand
    feRoute.push_back(FeVertex{2, 25});
    feRoute.costViol.cost = 40.0;

    // Add a second echelon route
    auto& seRoute = solution.se.newRoute(1);  // From satellite 1
    seRoute.push_back(10);
    seRoute.push_back(11);
    seRoute.push_back(12);
    seRoute.costViol.cost = 60.5;

    // Set cost
    solution.costViol.cost = 100.5;

    // Create test parameters
    ExecutionParameters params;
    params.seed = 42;
    params.nbRestarts = 80;
    params.maxNoImprovementIterations = 200;
    params.instancePath = "instances/Set2a/E-n22-k4-s6-17.dat";
    params.outputFile = "test_output.json";
    params.logLevel = spdlog::level::info;

    // Create test route pools and add solution
    RoutePools routePools;
    routePools.push(solution);

    // Create test solution history
    SolutionHistory solutionHistory;
    solutionHistory.push_back(SolutionHistoryItem{solution, nullptr, "ILS", 5});
    solutionHistory.push_back(SolutionHistoryItem{solution, nullptr, "ILS", 10});

    // Create empty SP result (no set partitioning run)
    SPResult spResult;
    spResult.solution = nullptr;
    spResult.terminationStatus = "not_run";
    spResult.executionTime = 0;
    spResult.incumbents = {{12, 101.0, 100.5}};

    // Register one move of each type so that MoveStatistics::moveNames is populated
    // (the real algorithm registers moves during search; a standalone test must do it
    // explicitly, and JsonSerializer::result expects both Intra and Inter to exist)
    MoveStatistics::meet<IntraSwapMove<1, 1>>();
    MoveStatistics::meet<InterSwapMove<1, 1>>();

    // Execute serialization
    auto result = JsonSerializer::result(
        solutionHistory,
        params,
        15,  // execTime
        routePools,
        spResult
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

    // Verify parameters
    EXPECT_EQ(j["params"]["seed"], 42);
    EXPECT_EQ(j["params"]["max_iterations"], 80);
    EXPECT_EQ(j["params"]["max_no_improvement_iterations"], 200);

    // Verify SP result metadata
    EXPECT_EQ(j["sp_result"]["status"], "not_run");
    EXPECT_EQ(j["sp_result"]["nb_fe_routes"], 1);
    EXPECT_EQ(j["sp_result"]["nb_se_routes"], 1);
    ASSERT_EQ(j["sp_result"]["incumbents"].size(), 1);
    EXPECT_EQ(j["sp_result"]["incumbents"][0]["time"], 12);
    EXPECT_DOUBLE_EQ(j["sp_result"]["incumbents"][0]["improved_cost"], 100.5);

    // Verify move names are serialized from the registered moves
    EXPECT_FALSE(j["move_names"]["intra"].empty());

    // Verify solutions history
    ASSERT_EQ(j["solutions"].size(), 2);
    EXPECT_EQ(j["solutions"][0]["algo"], "ILS");
    EXPECT_EQ(j["solutions"][0]["time"], 5);
    EXPECT_DOUBLE_EQ(j["solutions"][0]["solution"]["cost"], 100.5);
    EXPECT_EQ(j["solutions"][1]["algo"], "ILS");
    EXPECT_EQ(j["solutions"][1]["time"], 10);
    EXPECT_DOUBLE_EQ(j["solutions"][1]["solution"]["cost"], 100.5);

    // Verify first echelon routes
    ASSERT_EQ(j["solutions"][0]["solution"]["fe_routes"].size(), 1);
    EXPECT_EQ(j["solutions"][0]["solution"]["fe_routes"][0]["source"], 0);
    ASSERT_EQ(j["solutions"][0]["solution"]["fe_routes"][0]["vertices"].size(), 2);
    EXPECT_EQ(j["solutions"][0]["solution"]["fe_routes"][0]["vertices"][0], 1);
    EXPECT_EQ(j["solutions"][0]["solution"]["fe_routes"][0]["vertices"][1], 2);

    // Verify second echelon routes
    ASSERT_EQ(j["solutions"][0]["solution"]["se_routes"].size(), 1);
    EXPECT_EQ(j["solutions"][0]["solution"]["se_routes"][0]["source"], 1);
    ASSERT_EQ(j["solutions"][0]["solution"]["se_routes"][0]["vertices"].size(), 3);
    EXPECT_EQ(j["solutions"][0]["solution"]["se_routes"][0]["vertices"][0], 10);
    EXPECT_EQ(j["solutions"][0]["solution"]["se_routes"][0]["vertices"][1], 11);
    EXPECT_EQ(j["solutions"][0]["solution"]["se_routes"][0]["vertices"][2], 12);

    // Verify route pools are omitted by default (saveRoutePools == false)
    EXPECT_FALSE(j.contains("route_pools"));

    // Verify route pools are serialized when saveRoutePools == true
    params.saveRoutePools = true;
    auto withPools = JsonSerializer::result(solutionHistory, params, 15, routePools, spResult);
    ASSERT_TRUE(withPools.contains("route_pools"));
    ASSERT_EQ(withPools["route_pools"]["fe"].size(), 1);
    EXPECT_EQ(withPools["route_pools"]["fe"][0]["source"], 0);
    EXPECT_EQ(withPools["route_pools"]["fe"][0]["vertices"], (nlohmann::json::array({1, 2})));
    EXPECT_EQ(withPools["route_pools"]["fe"][0]["load"], feRoute.load());
    EXPECT_DOUBLE_EQ(withPools["route_pools"]["fe"][0]["route_cost"], 40.0);
    EXPECT_DOUBLE_EQ(withPools["route_pools"]["fe"][0]["solution_cost"], 100.5);

    ASSERT_EQ(withPools["route_pools"]["se"].size(), 1);
    EXPECT_EQ(withPools["route_pools"]["se"][0]["source"], 1);
    EXPECT_EQ(withPools["route_pools"]["se"][0]["vertices"], (nlohmann::json::array({10, 11, 12})));
    EXPECT_EQ(withPools["route_pools"]["se"][0]["load"], seRoute.load());
    EXPECT_DOUBLE_EQ(withPools["route_pools"]["se"][0]["route_cost"], 60.5);
    EXPECT_DOUBLE_EQ(withPools["route_pools"]["se"][0]["solution_cost"], 100.5);

    // Cleanup
    fs::remove(params.outputFile);
}

TEST(JsonSerializerTest, SearchStatisticsToJson) {
    SearchStatistics statistics;
    statistics.phaseTime[static_cast<size_t>(SearchPhase::FirstEchelonRebuild)] = std::chrono::milliseconds(12);
    statistics.restarts.push_back(
        {.startMs = 5, .endMs = 90, .bestMs = 40, .iterations = 30, .accepted = 20, .newBests = 4, .resets = 1,
         .bestCost = 99.5}
    );
    statistics.ruins.push_back({"CloseSatellite", 7, 3, 1});
    statistics.firstEchelonPlans = {10, 6};

    // A neighborhood called only on the second echelon
    NeighborhoodStatistics neighborhood{"InterTwoOptNeigh", {}};
    neighborhood.calls.se = {.calls = 100, .successes = 9, .timedCalls = 2, .timed = std::chrono::milliseconds(4)};
    statistics.neighborhoods.push_back(neighborhood);

    const auto j = JsonSerializer::searchStatistics(statistics);
    EXPECT_DOUBLE_EQ(j["time"]["fe_rebuild"], 12.0);
    EXPECT_DOUBLE_EQ(j["time"]["se_descent"], 0.0);
    ASSERT_EQ(j["restarts"].size(), 1);
    EXPECT_EQ(j["restarts"][0]["best_found"], 40);
    EXPECT_EQ(j["restarts"][0]["accepted"], 20);
    EXPECT_DOUBLE_EQ(j["restarts"][0]["best_cost"], 99.5);
    EXPECT_EQ(j["memos"]["fe_plans"]["lookups"], 10);
    EXPECT_EQ(j["memos"]["fe_plans"]["hits"], 6);
    ASSERT_EQ(j["ruins"].size(), 1);
    EXPECT_EQ(j["ruins"][0]["name"], "CloseSatellite");
    EXPECT_EQ(j["ruins"][0]["new_bests"], 1);

    EXPECT_TRUE(j["neighborhoods"]["fe"].empty());
    ASSERT_EQ(j["neighborhoods"]["se"].size(), 1);
    EXPECT_EQ(j["neighborhoods"]["se"][0]["successes"], 9);
    EXPECT_DOUBLE_EQ(j["neighborhoods"]["se"][0]["time"], 200.0);  // 2 ms per timed call, 100 calls
}

TEST(JsonSerializerTest, RoutePoolSortedDeterministically) {
    RoutePool<int> pool;
    pool.routes[1] = PoolRoute{2, {20, 21}, 30, 50.0, 200.0};
    pool.routes[2] = PoolRoute{1, {12, 13}, 20, 45.0, 190.0};
    pool.routes[3] = PoolRoute{1, {10, 11}, 25, 30.0, 195.0};

    auto arr = JsonSerializer::routePool(pool);
    ASSERT_EQ(arr.size(), 3);

    // Ordered by (source, routeCost, vertices)
    EXPECT_EQ(arr[0]["source"], 1);
    EXPECT_DOUBLE_EQ(arr[0]["route_cost"], 30.0);
    EXPECT_EQ(arr[0]["vertices"], (nlohmann::json::array({10, 11})));
    EXPECT_EQ(arr[0]["load"], 25);
    EXPECT_DOUBLE_EQ(arr[0]["solution_cost"], 195.0);

    EXPECT_EQ(arr[1]["source"], 1);
    EXPECT_DOUBLE_EQ(arr[1]["route_cost"], 45.0);
    EXPECT_EQ(arr[1]["vertices"], (nlohmann::json::array({12, 13})));

    EXPECT_EQ(arr[2]["source"], 2);
    EXPECT_DOUBLE_EQ(arr[2]["route_cost"], 50.0);
    EXPECT_EQ(arr[2]["vertices"], (nlohmann::json::array({20, 21})));
}

TEST(JsonSerializerTest, SaveRoutePoolsFlagDefaultsOffAndParsesOn) {
    const char* argvDefault[] = {"2ECVRP", "instances/Set2a/E-n22-k4-s6-17.dat"};
    auto paramsDefault = ExecutionParameters::fromArgs(2, argvDefault);
    EXPECT_FALSE(paramsDefault.saveRoutePools);

    const char* argvEnabled[] = {"2ECVRP", "--save-route-pools", "instances/Set2a/E-n22-k4-s6-17.dat"};
    auto paramsEnabled = ExecutionParameters::fromArgs(3, argvEnabled);
    EXPECT_TRUE(paramsEnabled.saveRoutePools);
}
