#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra_moves/IntraTwoOptMove.h"

class IntraTwoOptMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    IntraTwoOptMoveTest()
        : data(
              1,      // nbSources (depot)
              5,      // nbDestinations (1 satellite + 4 customers)
              1,      // nbVehicles
              1,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  // Uniform distances among the satellite and its customers: every route
                  // permutation has the same cost, so the two-opt moves exercised below
                  // are cost-neutral and pass the MOVES_CHECKS guard in IMove::apply
                  // (debug), which rejects worsening moves. These tests target move
                  // mechanics (sequence, load, reversibility), not optimization behavior.
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
                  for (const auto v : {1, 2, 3, 4}) {
                      for (const auto w : {1, 2, 3, 4}) {
                          if (v != w) dist[v][w] = 10.0;  // s1 <-> customers
                      }
                  }
                  return dist;
              }(),
              std::vector<int>(6, 10),  // demands
              std::views::iota(1, 2),   // sources range (satellites)
              std::views::iota(2, 6)    // destinations range (customers)
          ) {}

    Solution createTestSolution() {
        Solution solution(1);                   // 1 satellite
        auto& route = solution.se.newRoute(1);  // from satellite 1
        route.push_back(2);                     // customer1
        route.push_back(3);                     // customer2
        route.push_back(4);                     // customer3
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

// Test forward two-opt move
TEST_F(IntraTwoOptMoveTest, ForwardTwoOpt) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];  // 2->3->4

    // Break edge 2->3 and 3->4
    IntraTwoOptMove move(0, 1);  // i=0, j=1
    const auto eval = move.evaluate(data, route);

    // Apply move and verify results
    move.apply(data, solution.se, 0);

    // Verify route was modified by the move (regardless of improvement)
    // The two-opt move at positions 0 and 1 should reverse the segment between them
    // Original: 2->3->4 becomes 3->2->4
    verifyRouteSequence(solution.se[0], {3, 2, 4});

    // Verify the evaluation matches the actual new cost
    EXPECT_EQ(solution.se[0].costViol, eval);
}

// Test maintains load
TEST_F(IntraTwoOptMoveTest, MaintainsLoad) {
    auto solution = createTestSolution();
    const auto initialLoad = solution.se[0].load();

    IntraTwoOptMove move(0, 1);
    move.apply(data, solution.se, 0);

    // Load should remain unchanged
    EXPECT_EQ(solution.se[0].load(), initialLoad);
}

// Test move reversibility
TEST_F(IntraTwoOptMoveTest, MoveReversibility) {
    auto solution = createTestSolution();
    std::vector<int> origRoute;
    for (const auto& v : solution.se[0]) origRoute.push_back(v);

    // Apply move
    IntraTwoOptMove move1(0, 1);
    move1.apply(data, solution.se, 0);

    // Apply reverse move
    IntraTwoOptMove move2(0, 1);
    move2.apply(data, solution.se, 0);

    // Verify route is back to original state
    verifyRouteSequence(solution.se[0], origRoute);
}
