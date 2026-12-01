#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra_moves/NewRouteReinsertionMove.h"

// Forward declaration for test fixture
template <size_t BlockSize>
class NewRouteReinsertionMove;

class NewRouteReinsertionMoveTest : public ::testing::Test {
   protected:
    const EchelonData data;

    NewRouteReinsertionMoveTest()
        : data(
              2,      // nbSources (2 satellites)
              3,      // nbDestinations (3 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
                  // Real distance matrices have a zero diagonal; the block covering the
                  // whole route leaves a residual closing edge d(source, source) in
                  // NewRouteReinsertionMove::evaluateImpl, so it must be zero here too.
                  dist[1][1] = 0.0;
                  dist[2][2] = 0.0;
                  // Index 0 is depot (unused in second echelon)
                  // Satellites (1,2) to customers (3,4,5) distances
                  dist[1][3] = dist[3][1] = 15.0;  // sat1 <-> cust3
                  dist[1][4] = dist[4][1] = 5.0;   // sat1 <-> cust4
                  dist[1][5] = dist[5][1] = 20.0;  // sat1 <-> cust5
                  dist[2][3] = dist[3][2] = 5.0;   // sat2 <-> cust3
                  dist[2][4] = dist[4][2] = 3.0;   // sat2 <-> cust4
                  dist[2][5] = dist[5][2] = 18.0;  // sat2 <-> cust5
                  // Customer-customer distances
                  dist[3][4] = dist[4][3] = 5.0;   // cust3 <-> cust4
                  dist[4][5] = dist[5][4] = 15.0;  // cust4 <-> cust5
                  dist[3][5] = dist[5][3] = 15.0;  // cust3 <-> cust5
                  return dist;
              }(),
              std::vector<int>(6, 10),  // demands (including depot at index 0)
              std::views::iota(1, 3),   // sources are satellites {1,2}
              std::views::iota(3, 6)    // destinations are customers {3,4,5}
          ) {}

    // Helper method to create a solution with a single route
    template <typename V>
    EchelonSolution<V> createSolutionWithRoute(int source, const std::vector<V>& vertices) {
        Route<V> route(source, vertices);
        route.syncStats(data);
        return EchelonSolution<V>({std::move(route)});
    }

    void verifyRouteSequence(
        const EchelonSolution<int>& solution, size_t routeIndex, const std::vector<int>& expected
    ) {
        const auto& route = solution[routeIndex];
        ASSERT_EQ(route.size(), expected.size());
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]);
        }
    }

    // Helper method to setup a test solution with a route containing customers {3,4,5}
    EchelonSolution<int> setupTestSolution() { return createSolutionWithRoute<int>(1, {3, 4, 5}); }
};

TEST_F(NewRouteReinsertionMoveTest, CreatesNewRoute) {
    auto solution = setupTestSolution();
    const auto initialCost = solution[0].costViol.cost;

    NewRouteReinsertionMove<1> move(0, 2);  // Move first customer (3) to satellite 2

    const auto eval = move.evaluate(data, solution[0]);
    EXPECT_LT(eval.cost, initialCost);  // Should improve cost
    move.apply(data, solution, 0);

    // Should create new route at satellite 2
    EXPECT_EQ(solution.size(), 2);
    // Original route from satellite 1 should have customers {4,5}
    verifyRouteSequence(solution, 0, {4, 5});
    // New route from satellite 2 should have customer {3}
    verifyRouteSequence(solution, 1, {3});
    // Cost should match evaluation
    EXPECT_EQ(solution[0].costViol.cost + solution[1].costViol.cost, eval.cost);
    // Verify route sources
    EXPECT_EQ(solution[0].source, 1);
    EXPECT_EQ(solution[1].source, 2);
}

TEST_F(NewRouteReinsertionMoveTest, MoveBlockToNewRoute) {
    auto solution = setupTestSolution();
    solution[0].syncStats(data);
    const auto initialCost = solution[0].costViol.cost;

    NewRouteReinsertionMove<2> move(0, 2);  // Move customers {3,4} to satellite 2

    const auto eval = move.evaluate(data, solution[0]);
    EXPECT_LT(eval.cost, initialCost);  // Should improve cost
    move.apply(data, solution, 0);

    EXPECT_EQ(solution.size(), 2);
    verifyRouteSequence(solution, 0, {5});     // Original route keeps customer 5
    verifyRouteSequence(solution, 1, {3, 4});  // New route gets customers 3,4
    EXPECT_EQ(solution[0].costViol.cost + solution[1].costViol.cost, eval.cost);
    // Verify route sources
    EXPECT_EQ(solution[0].source, 1);
    EXPECT_EQ(solution[1].source, 2);
}

TEST_F(NewRouteReinsertionMoveTest, EmptySourceRouteRemoved) {
    auto solution = setupTestSolution();
    solution[0].syncStats(data);

    NewRouteReinsertionMove<3> move(0, 2);  // Move all customers to satellite 2

    const auto eval = move.evaluate(data, solution[0]);
    move.apply(data, solution, 0);

    // Original route should be removed, new route should contain all customers
    EXPECT_EQ(solution.size(), 1);
    verifyRouteSequence(solution, 0, {3, 4, 5});
    EXPECT_EQ(solution[0].source, 2);  // New route from satellite 2
}

TEST_F(NewRouteReinsertionMoveTest, RespectsCapacityConstraints) {
    auto solution = setupTestSolution();
    const auto initialTotalLoad = solution[0].load();

    NewRouteReinsertionMove<1> move(0, 2);
    const auto eval = move.evaluate(data, solution[0]);
    move.apply(data, solution, 0);

    // Total load should be preserved
    EXPECT_EQ(solution[0].load() + solution[1].load(), initialTotalLoad);
    // Both routes should respect capacity
    EXPECT_LE(solution[0].load(), data.vehicleCapacity);
    EXPECT_LE(solution[1].load(), data.vehicleCapacity);
}

TEST_F(NewRouteReinsertionMoveTest, MoveValidation) {
    auto solution = setupTestSolution();
    const auto initialCost = solution[0].costViol.cost;

    // Move valid block to new route
    NewRouteReinsertionMove<2> move(0, 2);  // Move first two customers to satellite 2
    const auto eval = move.evaluate(data, solution[0]);
    move.apply(data, solution, 0);

    // Verify the move maintains solution validity
    EXPECT_EQ(solution.size(), 2);
    verifyRouteSequence(solution, 0, {5});
    verifyRouteSequence(solution, 1, {3, 4});

    // Verify route sources
    EXPECT_EQ(solution[0].source, 1);
    EXPECT_EQ(solution[1].source, 2);

    // Cost and load validation
    EXPECT_LE(solution[0].load(), data.vehicleCapacity);
    EXPECT_LE(solution[1].load(), data.vehicleCapacity);
    EXPECT_EQ(solution[0].costViol.cost + solution[1].costViol.cost, eval.cost);
}
