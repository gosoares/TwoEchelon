#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra_moves/IntraReinsertionMove.h"

class IntraReinsertionMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    IntraReinsertionMoveTest()
        : data(
              1,      // nbSources (depot)
              5,      // nbDestinations (2 satellites + 3 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  // Uniform distances among the satellite and its customers: every route
                  // permutation has the same cost, so all moves exercised below are
                  // cost-neutral and pass the MOVES_CHECKS guard in IMove::apply (debug),
                  // which rejects worsening moves. These tests target move mechanics
                  // (sequence, load, reversibility), not optimization behavior.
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

// Test forward reinsertion of single vertex
TEST_F(IntraReinsertionMoveTest, ForwardSingleVertex) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];  // 3->4->5

    // Move vertex 3 to position 2 (after 4)
    IntraReinsertionMove<1> move(0, 2);
    const auto eval = move.evaluate(data, route);

    // Apply move and verify results
    move.apply(data, solution.se, 0);

    // Route should now be: 4->3->5
    verifyRouteSequence(solution.se[0], {4, 3, 5});
    EXPECT_EQ(solution.se[0].costViol, eval);
}

// Test backward reinsertion of single vertex
TEST_F(IntraReinsertionMoveTest, BackwardSingleVertex) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];  // 3->4->5

    // Move vertex 5 to position 1 (between 3 and 4)
    IntraReinsertionMove<1> move(2, 1);
    const auto eval = move.evaluate(data, route);

    // Apply move and verify results
    move.apply(data, solution.se, 0);

    // Route should now be: 3->5->4
    verifyRouteSequence(solution.se[0], {3, 5, 4});
    EXPECT_EQ(solution.se[0].costViol, eval);
}

// Test reinsertion of block
TEST_F(IntraReinsertionMoveTest, BlockReinsertion) {
    auto solution = createTestSolution();
    const auto& route = solution.se[0];  // 3->4->5

    // Move block [3,4] to end of route
    IntraReinsertionMove<2> move(0, 3);
    const auto eval = move.evaluate(data, route);

    // Apply move and verify results
    move.apply(data, solution.se, 0);

    // Route should now be: 5->3->4
    verifyRouteSequence(solution.se[0], {5, 3, 4});
    EXPECT_EQ(solution.se[0].costViol, eval);
}

// Test that the move maintains load
TEST_F(IntraReinsertionMoveTest, MaintainsLoad) {
    auto solution = createTestSolution();
    const auto initialLoad = solution.se[0].load();

    // Non-degenerate block move (production never generates j == i+B, the
    // neighborhood skips the current position; see IntraReinsertionNeigh)
    IntraReinsertionMove<2> move(1, 0);
    move.apply(data, solution.se, 0);

    // Load should remain unchanged
    EXPECT_EQ(solution.se[0].load(), initialLoad);
}

// Test move reversibility
TEST_F(IntraReinsertionMoveTest, Reversibility) {
    auto solution = createTestSolution();
    std::vector<int> originalSequence;
    for (const auto& v : solution.se[0]) originalSequence.push_back(v);

    // Apply forward move (non-degenerate: j != i+B)
    IntraReinsertionMove<2> move1(0, 3);
    move1.apply(data, solution.se, 0);
    verifyRouteSequence(solution.se[0], {5, 3, 4});

    // Apply reverse move: move [5] to the end, restoring the original sequence
    IntraReinsertionMove<1> move2(0, 3);
    move2.apply(data, solution.se, 0);

    // Verify sequence is restored
    verifyRouteSequence(solution.se[0], originalSequence);
}
