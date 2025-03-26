#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/IntraReinsertionNeigh.h"

class IntraReinsertionNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    IntraReinsertionNeighTest()
        : data(
              1,      // nbSources (depot)
              5,      // nbDestinations (2 satellites + 3 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
                  dist[3][4] = dist[4][3] = 10.0;  // customer1 <-> customer2
                  dist[4][5] = dist[5][4] = 10.0;  // customer2 <-> customer3
                  dist[3][5] = dist[5][3] = 5.0;   // customer1 <-> customer3 (better direct connection)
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

// Test single vertex reinsertion improvement
TEST_F(IntraReinsertionNeighTest, SingleVertexImprovement) {
    auto solution = createTestSolution();
    const auto initialCost = solution.se[0].costViol;
    IntraReinsertionNeigh<1> neigh;

    // Explore neighborhood
    const bool improved = neigh.explore(data, solution.se, 0);

    // Should find improvement
    EXPECT_TRUE(improved);
    EXPECT_LT(solution.se[0].costViol, initialCost);
}

// Test block reinsertion improvement
TEST_F(IntraReinsertionNeighTest, BlockImprovement) {
    auto solution = createTestSolution();
    const auto initialCost = solution.se[0].costViol;
    IntraReinsertionNeigh<2> neigh;

    // Explore neighborhood
    const bool improved = neigh.explore(data, solution.se, 0);

    // Should find improvement
    EXPECT_TRUE(improved);
    EXPECT_LT(solution.se[0].costViol, initialCost);
}

// Test that moves maintain route size
TEST_F(IntraReinsertionNeighTest, MaintainsSize) {
    auto solution = createTestSolution();
    const auto initialSize = solution.se[0].size();
    IntraReinsertionNeigh<2> neigh;

    neigh.explore(data, solution.se, 0);

    EXPECT_EQ(solution.se[0].size(), initialSize);
}

// Test that moves preserve all vertices
TEST_F(IntraReinsertionNeighTest, PreservesVertices) {
    auto solution = createTestSolution();
    std::vector<int> originalVertices;
    for (const auto& v : solution.se[0]) {
        originalVertices.push_back(v);
    }
    std::sort(originalVertices.begin(), originalVertices.end());

    IntraReinsertionNeigh<2> neigh;
    neigh.explore(data, solution.se, 0);

    std::vector<int> newVertices;
    for (const auto& v : solution.se[0]) {
        newVertices.push_back(v);
    }
    std::sort(newVertices.begin(), newVertices.end());

    EXPECT_EQ(originalVertices, newVertices);
}

// Test that no improvement is found in optimal route
TEST_F(IntraReinsertionNeighTest, NoImprovementWhenOptimal) {
    auto solution = createTestSolution();
    IntraReinsertionNeigh<1> neigh;

    // First find best arrangement
    neigh.explore(data, solution.se, 0);

    // Try to improve again
    const bool improved = neigh.explore(data, solution.se, 0);

    // Should not find further improvement
    EXPECT_FALSE(improved);
}
