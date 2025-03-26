#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/inter_moves/InterSwapMove.h"

class InterSwapMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    InterSwapMoveTest()
        : data(
              1,      // nbSources (depot)
              7,      // nbDestinations (2 satellites + 5 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
                  // Customers in route 1 (3,4)
                  dist[3][4] = dist[4][3] = 5.0;  // c1 <-> c2
                  // Customers in route 2 (5,6,7)
                  dist[5][6] = dist[6][5] = 8.0;   // c3 <-> c4
                  dist[6][7] = dist[7][6] = 4.0;   // c4 <-> c5
                  dist[5][7] = dist[7][5] = 10.0;  // c3 <-> c5
                  // Inter-route distances
                  dist[4][5] = dist[5][4] = 15.0;  // c2 <-> c3
                  return dist;
              }(),
              std::vector<int>(8, 10),  // demands
              std::views::iota(1, 3),   // sources range (satellites)
              std::views::iota(3, 8)    // destinations range (customers)
          ) {}

    Solution createTestSolution() {
        Solution solution(2);  // 2 satellites

        // Create route 1 with customers 3,4
        auto& route1 = solution.se.newRoute(1);  // from satellite 1
        route1.push_back(3);                     // customer1
        route1.push_back(4);                     // customer2
        route1.syncStats(data);

        // Create route 2 with customers 5,6,7
        auto& route2 = solution.se.newRoute(1);  // also from satellite 1
        route2.push_back(5);                     // customer3
        route2.push_back(6);                     // customer4
        route2.push_back(7);                     // customer5
        route2.syncStats(data);

        solution.syncStats();
        return solution;
    }

    void verifyRouteSequence(const Route<int>& route, const std::vector<int>& expected) {
        ASSERT_EQ(route.size(), expected.size());
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]);
        }
    }
};

// Test evaluate() with equal block sizes
TEST_F(InterSwapMoveTest, EvaluateEqualBlocks) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];
    const auto& route2 = solution.se[1];

    InterSwapMove<1, 1> move(0, 0);  // Swap first vertices of both routes
    const auto eval = move.evaluate(data, route1, route2);

    // Apply the move and verify evaluation
    move.apply(data, solution.se, 0, 1);  // Apply to routes 0 and 1
    EXPECT_EQ(solution.se[0].costViol + solution.se[1].costViol, eval);

    // Verify sequences after swap
    verifyRouteSequence(solution.se[0], {5, 4});
    verifyRouteSequence(solution.se[1], {3, 6, 7});
}

// Test evaluate() with different block sizes
TEST_F(InterSwapMoveTest, EvaluateDifferentBlocks) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];
    const auto& route2 = solution.se[1];

    InterSwapMove<1, 2> move(0, 0);  // Swap first vertex of route1 with first two vertices of route2
    const auto eval = move.evaluate(data, route1, route2);

    // Apply the move and verify evaluation
    move.apply(data, solution.se, 0, 1);
    EXPECT_EQ(solution.se[0].costViol + solution.se[1].costViol, eval);

    // Verify sequences after swap
    verifyRouteSequence(solution.se[0], {5, 6, 4});
    verifyRouteSequence(solution.se[1], {3, 7});
}

// Test capacity constraints
TEST_F(InterSwapMoveTest, RespectCapacityConstraints) {
    auto solution = createTestSolution();
    const auto initLoad1 = solution.se[0].load();
    const auto initLoad2 = solution.se[1].load();

    InterSwapMove<1, 1> move(0, 0);
    const auto eval = move.evaluate(data, solution.se[0], solution.se[1]);

    // Apply move and verify load changes
    move.apply(data, solution.se, 0, 1);

    // Total load across both routes should remain the same
    EXPECT_EQ(solution.se[0].load() + solution.se[1].load(), initLoad1 + initLoad2);

    // Check capacity violations are correctly reflected in evaluation
    const auto totalViol = std::max<int>(0, solution.se[0].load() - data.vehicleCapacity) +
                           std::max<int>(0, solution.se[1].load() - data.vehicleCapacity);
    EXPECT_EQ(eval.violation, totalViol);
}

// Test block size boundaries
TEST_F(InterSwapMoveTest, BlockSizeBoundaries) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];
    const auto& route2 = solution.se[1];

    // Swap entire first route with part of second route
    InterSwapMove<2, 2> move(0, 0);
    const auto eval = move.evaluate(data, route1, route2);

    // Apply move and verify both routes maintain valid sizes
    move.apply(data, solution.se, 0, 1);
    EXPECT_EQ(solution.se[0].size(), 2);
    EXPECT_EQ(solution.se[1].size(), 3);

    // Verify route consistency
    verifyRouteSequence(solution.se[0], {5, 6});
    verifyRouteSequence(solution.se[1], {3, 4, 7});
}

// Test route consistency after moves
TEST_F(InterSwapMoveTest, MaintainsRouteConsistency) {
    auto solution = createTestSolution();
    const auto totalSize = solution.se[0].size() + solution.se[1].size();
    const auto totalLoad = solution.se[0].load() + solution.se[1].load();

    InterSwapMove<2, 1> move(0, 1);  // Swap first two vertices of route1 with second vertex of route2
    move.apply(data, solution.se, 0, 1);

    // Verify total vertices and load remain the same
    EXPECT_EQ(solution.se[0].size() + solution.se[1].size(), totalSize);
    EXPECT_EQ(solution.se[0].load() + solution.se[1].load(), totalLoad);
}
