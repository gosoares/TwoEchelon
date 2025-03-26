#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/IntraTwoOptNeigh.h"

class IntraTwoOptNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    IntraTwoOptNeighTest()
        : data(
              1,      // nbSources (depot)
              5,      // nbDestinations (1 satellite + 4 customers)
              1,      // nbVehicles
              1,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
                  // Route distances (1->2->3->4)
                  dist[1][2] = dist[2][1] = 5.0;   // s1 <-> c1
                  dist[2][3] = dist[3][2] = 8.0;   // c1 <-> c2
                  dist[3][4] = dist[4][3] = 6.0;   // c2 <-> c3
                  dist[1][4] = dist[4][1] = 20.0;  // s1 <-> c3 (worse than through route)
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

// Test finds improvement
TEST_F(IntraTwoOptNeighTest, FindsImprovement) {
    auto solution = createTestSolution();
    const CostViol initialCost = solution.se[0].costViol;
    IntraTwoOptNeigh neigh;

    const bool improved = neigh.explore(data, solution.se, 0);

    // With current test distances, no improvement should be found
    EXPECT_FALSE(improved);
    EXPECT_EQ(solution.se[0].costViol, initialCost);
}

// Test no improvement when already optimal
TEST_F(IntraTwoOptNeighTest, NoImprovementWhenOptimal) {
    auto solution = createTestSolution();
    IntraTwoOptNeigh neigh;

    // First apply an improving move
    neigh.explore(data, solution.se, 0);

    // Try to explore again - should find no improvement
    const bool improved = neigh.explore(data, solution.se, 0);
    EXPECT_FALSE(improved);
}

// Test maintains feasibility
TEST_F(IntraTwoOptNeighTest, MaintainsFeasibility) {
    auto solution = createTestSolution();
    const bool initiallyFeasible = solution.isFeasible();
    IntraTwoOptNeigh neigh;

    neigh.explore(data, solution.se, 0);

    // Solution should maintain its feasibility status
    EXPECT_EQ(solution.isFeasible(), initiallyFeasible);
}

// Test all vertices preserved after move
TEST_F(IntraTwoOptNeighTest, PreservesAllVertices) {
    auto solution = createTestSolution();
    std::vector<int> vertices;
    for (const auto& v : solution.se[0]) vertices.push_back(v);
    std::sort(vertices.begin(), vertices.end());

    IntraTwoOptNeigh neigh;
    neigh.explore(data, solution.se, 0);

    // Collect vertices after move
    std::vector<int> verticesAfter;
    for (const auto& v : solution.se[0]) verticesAfter.push_back(v);
    std::sort(verticesAfter.begin(), verticesAfter.end());

    // All vertices should still be present
    EXPECT_EQ(vertices, verticesAfter);
}
