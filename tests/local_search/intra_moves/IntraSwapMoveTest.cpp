#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra_moves/IntraSwapMove.h"

class IntraSwapMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    IntraSwapMoveTest()
        : data(
              1,      // nbSources (depot)
              5,      // nbDestinations (2 satellites + 3 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  // Uniform distances among the satellite and its customers: every route
                  // permutation has the same cost, so the swap moves exercised below are
                  // cost-neutral and pass the MOVES_CHECKS guard in IMove::apply (debug),
                  // which rejects worsening moves. These tests target move mechanics
                  // (sequence, load, block handling), not optimization behavior.
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
                  for (const auto v : {1, 3, 4, 5}) {
                      for (const auto w : {1, 3, 4, 5}) {
                          if (v != w) dist[v][w] = 10.0;  // satellite1 <-> customers
                      }
                  }
                  return dist;
              }(),
              std::vector<int>(6, 10),  // demands
              std::views::iota(1, 3),   // sources range (satellites)
              std::views::iota(3, 6)    // destinations range (customers)
          ) {}

    Solution createTestSolution() {
        Solution solution(2);                   // 2 satellites
        auto& route = solution.se.newRoute(1);  // from satellite 1
        route.push_back(3);                     // customer1
        route.push_back(4);                     // customer2
        route.push_back(5);                     // customer3
        route.syncStats(data);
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

// Test evaluate() with non-adjacent blocks
TEST_F(IntraSwapMoveTest, EvaluateNonAdjacentBlocks) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];

    IntraSwapMove<1, 1> move(0, 2);  // Swap first and last vertices
    const auto eval = move.evaluate(data, route);

    // Keep initial sequence for comparison
    std::vector<int> initialSequence;
    for (const auto& v : route) initialSequence.push_back(v);

    // Apply the move and verify that evaluate() was correct
    move.apply(data, solution.se, 0);  // Apply to route 0 in second echelon
    EXPECT_EQ(solution.se[0].costViol, eval);

    // Verify non-overlapping blocks were swapped correctly
    verifyRouteSequence(solution.se[0], {5, 4, 3});
}

// Test evaluate() with adjacent blocks
TEST_F(IntraSwapMoveTest, EvaluateAdjacentBlocks) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];

    IntraSwapMove<1, 1> move(0, 1);  // Swap first two vertices
    const auto eval = move.evaluate(data, route);

    // Keep initial sequence for comparison
    std::vector<int> initialSequence;
    for (const auto& v : route) initialSequence.push_back(v);

    // Apply the move and verify that evaluate() was correct
    move.apply(data, solution.se, 0);  // Apply to route 0 in second echelon
    EXPECT_EQ(solution.se[0].costViol, eval);

    // Verify adjacent blocks were swapped correctly
    verifyRouteSequence(solution.se[0], {4, 3, 5});
}

// Test evaluate() with different block sizes
TEST_F(IntraSwapMoveTest, EvaluateDifferentBlockSizes) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];

    IntraSwapMove<1, 2> move(0, 1);  // Swap first vertex with next two
    const auto eval = move.evaluate(data, route);

    // Keep initial sequence for comparison
    std::vector<int> initialSequence;
    for (const auto& v : route) initialSequence.push_back(v);

    // Apply the move and verify that evaluate() was correct
    move.apply(data, solution.se, 0);  // Apply to route 0 in second echelon
    EXPECT_EQ(solution.se[0].costViol, eval);

    // Verify blocks of different sizes were swapped correctly
    verifyRouteSequence(solution.se[0], {4, 5, 3});
}

// Test that the move respects capacity constraints
TEST_F(IntraSwapMoveTest, RespectCapacityConstraints) {
    auto solution = createTestSolution();
    const auto initialLoad = solution.se[0].load();

    IntraSwapMove<1, 1> move(0, 2);    // Swap first and last vertices
    move.apply(data, solution.se, 0);  // Apply to route 0 in second echelon

    // After applying the move, loads should remain the same
    EXPECT_EQ(solution.se[0].load(), initialLoad);
}

// Test move validity and constraints
TEST_F(IntraSwapMoveTest, MoveValidation) {
    auto solution = createTestSolution();
    const auto size = solution.se[0].size();
    const auto totalLoad = solution.se[0].load();

    // Test non-overlapping blocks that maintain size and load
    IntraSwapMove<1, 2> move(0, 1);
    move.apply(data, solution.se, 0);  // Apply to route 0 in second echelon

    // After applying the move:
    // 1. Route size should remain the same
    // 2. Total load should remain the same
    EXPECT_EQ(solution.se[0].size(), size);
    EXPECT_EQ(solution.se[0].load(), totalLoad);
}
