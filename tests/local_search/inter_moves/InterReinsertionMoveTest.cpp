#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/inter_moves/InterReinsertionMove.h"

class InterReinsertionMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    InterReinsertionMoveTest()
        : data(
              1,      // nbSources (depot)
              7,      // nbDestinations (2 satellites + 5 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  // Uniform distances among the satellite and all customers: any route
                  // configuration over the same vertex multiset has the same cost, so the
                  // reinsertion moves exercised below are cost-neutral and pass the
                  // MOVES_CHECKS guard in IMove::apply (debug), which rejects worsening
                  // moves. This also lets the reversibility test apply the reverse move
                  // (which restores the original, cost-equal routes). These tests target
                  // move mechanics (sequences, loads), not optimization behavior.
                  std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
                  for (const auto v : {1, 3, 4, 5, 6, 7}) {
                      for (const auto w : {1, 3, 4, 5, 6, 7}) {
                          if (v != w) dist[v][w] = 10.0;  // satellite1 <-> customers
                      }
                  }
                  return dist;
              }(),
              std::vector<int>(8, 10),  // demands
              std::views::iota(1, 3),   // sources range (satellites)
              std::views::iota(3, 8)    // destinations range (customers)
          ) {}

    Solution createTestSolution() {
        Solution solution(2);  // 2 satellites

        // Create route 1: 3->4->5
        auto& route1 = solution.se.newRoute(1);  // from satellite 1
        route1.push_back(3);                     // customer1
        route1.push_back(4);                     // customer2
        route1.push_back(5);                     // customer3
        route1.syncStats(data);

        // Create route 2: 6->7
        auto& route2 = solution.se.newRoute(1);  // also from satellite 1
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

// Test moving a single customer
TEST_F(InterReinsertionMoveTest, SingleCustomerMove) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];  // 3->4->5
    const auto& route2 = solution.se[1];  // 6->7

    // Move customer 5 from route1 to beginning of route2
    InterReinsertionMove<1> move(2, 0);  // From pos 2 (vertex 5) to pos 0
    const auto eval = move.evaluate(data, route1, route2);

    // Apply move and verify results
    move.apply(data, solution.se, 0, 1);

    // Route 1 should now be: 3->4
    // Route 2 should now be: 5->6->7
    verifyRouteSequence(solution.se[0], {3, 4});
    verifyRouteSequence(solution.se[1], {5, 6, 7});

    // Verify the evaluation matched actual cost/violation change
    EXPECT_EQ(solution.se[0].costViol + solution.se[1].costViol, eval);
}

// Test moving a block of customers
TEST_F(InterReinsertionMoveTest, BlockMove) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];  // 3->4->5
    const auto& route2 = solution.se[1];  // 6->7

    // Move block [4,5] from route1 to beginning of route2
    InterReinsertionMove<2> move(1, 0);  // From pos 1 (vertices 4,5) to pos 0
    const auto eval = move.evaluate(data, route1, route2);

    // Apply move and verify results
    move.apply(data, solution.se, 0, 1);

    // Route 1 should now be: 3
    // Route 2 should now be: 4->5->6->7
    verifyRouteSequence(solution.se[0], {3});
    verifyRouteSequence(solution.se[1], {4, 5, 6, 7});

    // Verify the evaluation matched actual cost/violation change
    EXPECT_EQ(solution.se[0].costViol + solution.se[1].costViol, eval);
}

// Test capacity constraints
TEST_F(InterReinsertionMoveTest, RespectCapacityConstraints) {
    auto solution = createTestSolution();
    const auto totalLoad = solution.se[0].load() + solution.se[1].load();

    InterReinsertionMove<2> move(1, 0);  // Move block [4,5] to start of route2
    const auto eval = move.evaluate(data, solution.se[0], solution.se[1]);

    // Apply move and verify total load is preserved
    move.apply(data, solution.se, 0, 1);
    EXPECT_EQ(solution.se[0].load() + solution.se[1].load(), totalLoad);

    // Check capacity violations are correctly reflected in evaluation
    const auto totalViol = std::max<int>(0, solution.se[0].load() - data.vehicleCapacity) +
                           std::max<int>(0, solution.se[1].load() - data.vehicleCapacity);
    EXPECT_EQ(eval.violation, totalViol);
}

// Test move reversibility
TEST_F(InterReinsertionMoveTest, MoveReversibility) {
    auto solution = createTestSolution();
    std::vector<int> origRoute1, origRoute2;

    // Store original routes
    for (const auto& v : solution.se[0]) origRoute1.push_back(v);
    for (const auto& v : solution.se[1]) origRoute2.push_back(v);

    // Apply forward move
    InterReinsertionMove<2> move1(1, 0);  // Move [4,5] to start of route2
    move1.apply(data, solution.se, 0, 1);

    // Apply reverse move
    InterReinsertionMove<2> move2(0, 1);  // Move [4,5] back to route1
    move2.apply(data, solution.se, 1, 0);

    // Verify routes are back to original state
    verifyRouteSequence(solution.se[0], origRoute1);
    verifyRouteSequence(solution.se[1], origRoute2);
}
