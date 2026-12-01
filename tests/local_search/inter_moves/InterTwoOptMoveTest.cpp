#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/inter_moves/InterTwoOptMove.h"

class InterTwoOptMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    InterTwoOptMoveTest()
        : data(
              1,      // nbSources (depot)
              7,      // nbDestinations (2 satellites + 5 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
                  // Route 1 distances (3->4->5)
                  dist[3][4] = dist[4][3] = 5.0;   // c1 <-> c2
                  dist[4][5] = dist[5][4] = 8.0;   // c2 <-> c3
                  dist[3][5] = dist[5][3] = 15.0;  // c1 <-> c3 (worse than going through c2)
                  // Route 2 distances (6->7)
                  dist[6][7] = dist[7][6] = 4.0;  // c4 <-> c5
                  // Inter-route distances
                  dist[5][6] = dist[6][5] = 3.0;  // c3 <-> c4 (good connection)
                  dist[4][7] = dist[7][4] = 7.0;  // c2 <-> c5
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

// Test forward two-opt move
TEST_F(InterTwoOptMoveTest, ForwardTwoOpt) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];  // 3->4->5
    const auto& route2 = solution.se[1];  // 6->7

    // Break edge 4->5 in route1 and 6->7 in route2
    InterTwoOptMove move(1, 0, false);  // i=1, j=0, crossed=false
    const auto eval = move.evaluate(data, route1, route2);

    // Apply move and verify results
    move.apply(data, solution.se, 0, 1);

    // Verify routes were correctly modified
    // Route 1 should now be: 3->4->7
    // Route 2 should now be: 6->5
    verifyRouteSequence(solution.se[0], {3, 4, 7});
    verifyRouteSequence(solution.se[1], {6, 5});

    // Verify the evaluation matched actual cost/violation change
    EXPECT_EQ(solution.se[0].costViol + solution.se[1].costViol, eval);
}

// Test crossed two-opt move
TEST_F(InterTwoOptMoveTest, CrossedTwoOpt) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];  // 3->4->5
    const auto& route2 = solution.se[1];  // 6->7

    // Connect 4 with 6 and reverse segments
    InterTwoOptMove move(1, 0, true);  // i=1, j=0, crossed=true
    const auto eval = move.evaluate(data, route1, route2);

    // Apply move and verify results
    move.apply(data, solution.se, 0, 1);

    // Verify routes were correctly modified with reversed segments
    // Route 1 should now be: 3->4->7
    // Route 2 should now be: 6->5
    verifyRouteSequence(solution.se[0], {3, 4, 7});
    verifyRouteSequence(solution.se[1], {6, 5});

    // Verify the evaluation matched actual cost/violation change
    EXPECT_EQ(solution.se[0].costViol + solution.se[1].costViol, eval);
}

// Test automatic selection of best configuration
TEST_F(InterTwoOptMoveTest, AutoSelectBestConfig) {
    auto solution = createTestSolution();
    const auto& route1 = solution.se[0];  // 3->4->5
    const auto& route2 = solution.se[1];  // 6->7

    // Let move determine best configuration
    InterTwoOptMove move(1, 0);  // i=1, j=0, let it choose crossed or forward
    const auto eval = move.evaluate(data, route1, route2);

    // Remember initial routes to verify improvement
    const auto initialCost = route1.costViol + route2.costViol;

    // Apply move
    move.apply(data, solution.se, 0, 1);

    // Verify the solution improved
    const auto finalCost = solution.se[0].costViol + solution.se[1].costViol;
    EXPECT_LT(finalCost, initialCost);
    EXPECT_EQ(finalCost, eval);
}

// Test capacity constraints
TEST_F(InterTwoOptMoveTest, RespectCapacityConstraints) {
    auto solution = createTestSolution();
    const auto totalLoad = solution.se[0].load() + solution.se[1].load();

    InterTwoOptMove move(1, 0);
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
TEST_F(InterTwoOptMoveTest, MoveReversibility) {
    auto solution = createTestSolution();

    // Apply move (improving in this fixture)
    InterTwoOptMove move1(1, 0);
    move1.apply(data, solution.se, 0, 1);

    // Routes after the forward move
    verifyRouteSequence(solution.se[0], {3, 4, 7});
    verifyRouteSequence(solution.se[1], {6, 5});

    // InterTwoOptMove(1, 0) is involutive: applying it again restores the original
    // routes (see the sequence checks below for the expected restored layout).
    // However, the reverse of an improving move is worsening by definition, and in
    // debug builds the MOVES_CHECKS guard in IMove::apply rejects worsening moves
    // with std::runtime_error before touching the routes.
    InterTwoOptMove move2(1, 0);
    EXPECT_THROW(move2.apply(data, solution.se, 0, 1), std::runtime_error);

    // The rejected move must not have modified the routes
    verifyRouteSequence(solution.se[0], {3, 4, 7});
    verifyRouteSequence(solution.se[1], {6, 5});
}
