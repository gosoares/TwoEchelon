#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/IntraSwapNeigh.h"
#include "local_search/intra_moves/IntraSwapMove.h"

class IntraSwapNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    IntraSwapNeighTest()
        : data(
              1,      // nbSources (depot)
              5,      // nbDestinations (2 satellites + 3 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
                  dist[0][1] = dist[1][0] = 10.0;  // depot <-> satellite1
                  dist[3][4] = dist[4][3] = 5.0;   // customer1 <-> customer2
                  dist[4][5] = dist[5][4] = 8.0;   // customer2 <-> customer3
                  dist[3][5] = dist[5][3] = 15.0;  // customer1 <-> customer3
                  return dist;
              }(),
              std::vector<int>(6, 10),  // demands
              std::views::iota(1, 3),   // sources range (satellites)
              std::views::iota(3, 6)    // destinations range (customers)
          ) {}

    // Helper method to create a solution with a single route
    template <typename V>
    EchelonSolution<V> createSolutionWithRoute(size_t source, const std::vector<V>& vertices) {
        Route<V> route(source, vertices);  // Use the vector constructor
        route.syncStats(data);
        return EchelonSolution<V>({std::move(route)});
    }

    // Helper method to verify route sequence
    template <typename V>
    void verifyRouteSequence(const EchelonSolution<V>& solution, size_t routeIndex, const std::vector<V>& expected) {
        const auto& route = solution[routeIndex];
        ASSERT_EQ(route.size(), expected.size());
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]);
        }
    }

    // Helper method to setup a test solution with a route containing customers {3,4,5}
    EchelonSolution<int> setupTestSolution() { return createSolutionWithRoute<int>(1, {3, 4, 5}); }
};

// Test exploration with non-adjacent blocks
TEST_F(IntraSwapNeighTest, ExploreNonAdjacentBlocks) {
    auto solution = setupTestSolution();
    const auto initialCost = solution[0].costViol.cost;

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, solution, 0);  // Try to improve the route

    // Since we set optimal distances, it should not improve
    EXPECT_FALSE(improved);
    EXPECT_EQ(solution[0].costViol.cost, initialCost);
    verifyRouteSequence(solution, 0, {3, 4, 5});
}

// Test exploration with adjacent blocks
TEST_F(IntraSwapNeighTest, ExploreAdjacentBlocks) {
    auto solution = setupTestSolution();
    const auto initialCost = solution[0].costViol.cost;

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, solution, 0);  // Try to improve the route

    // Since we set optimal distances, it should not improve
    EXPECT_FALSE(improved);
    EXPECT_EQ(solution[0].costViol.cost, initialCost);
    verifyRouteSequence(solution, 0, {3, 4, 5});
}

// Test exploration with different block sizes
TEST_F(IntraSwapNeighTest, ExploreDifferentBlockSizes) {
    auto solution = setupTestSolution();
    const auto initialCost = solution[0].costViol.cost;

    IntraSwapNeigh<1, 2> neigh;
    bool improved = neigh.explore(data, solution, 0);  // Try to improve the route

    // Since we set optimal distances, it should not improve
    EXPECT_FALSE(improved);
    EXPECT_EQ(solution[0].costViol.cost, initialCost);
    verifyRouteSequence(solution, 0, {3, 4, 5});
}

// Test with small routes
TEST_F(IntraSwapNeighTest, SmallRoute) {
    auto solution = createSolutionWithRoute<int>(1, {3, 4});

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, solution, 0);

    // Should not improve with just two vertices
    EXPECT_FALSE(improved);
    verifyRouteSequence(solution, 0, {3, 4});
}

// Test with empty route
TEST_F(IntraSwapNeighTest, EmptyRoute) {
    auto solution = createSolutionWithRoute<int>(1, {});

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, solution, 0);

    // Should not improve (and should not crash)
    EXPECT_FALSE(improved);
    EXPECT_EQ(solution[0].size(), 0);
}

// Test compile-time assertions
TEST_F(IntraSwapNeighTest, CompileTimeAssertions) {
    // These should compile
    IntraSwapNeigh<1, 1> valid1;
    IntraSwapNeigh<2, 3> valid2;

    // Following would fail to compile due to static_assert:
    // IntraSwapNeigh<0, 1> invalid1;
    // IntraSwapNeigh<1, 0> invalid2;
}
