#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/inter/InterReinsertionNeigh.h"

class InterReinsertionNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    InterReinsertionNeighTest()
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

        // Create route 3: from different satellite (should be ignored)
        auto& route3 = solution.se.newRoute(2);
        route3.push_back(3);
        route3.syncStats(data);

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

// Test that neighborhood only considers routes from the same source
TEST_F(InterReinsertionNeighTest, ConsidersSameSourceOnly) {
    auto solution = createTestSolution();
    InterReinsertionNeigh<1> neigh;

    // Try to explore route from satellite 1 with route from satellite 2
    const bool improved = neigh.explore(data, solution.se, 0, 2);

    // Should not improve since routes are from different satellites
    EXPECT_FALSE(improved);
}

// Test single customer reinsertion finds improvement
TEST_F(InterReinsertionNeighTest, FindsImprovementSingleCustomer) {
    auto solution = createTestSolution();
    const CostViol initialCost = solution.se[0].costViol + solution.se[1].costViol;
    InterReinsertionNeigh<1> neigh;

    // Explore routes from same satellite
    const bool improved = neigh.explore(data, solution.se, 0, 1);

    // Should find an improvement
    EXPECT_TRUE(improved);

    // Cost should be better after move
    const CostViol finalCost = solution.se[0].costViol + solution.se[1].costViol;
    EXPECT_LT(finalCost, initialCost);
}

// Test block reinsertion finds improvement
TEST_F(InterReinsertionNeighTest, FindsImprovementBlock) {
    auto solution = createTestSolution();
    const CostViol initialCost = solution.se[0].costViol + solution.se[1].costViol;
    InterReinsertionNeigh<2> neigh;

    // Explore routes from same satellite
    const bool improved = neigh.explore(data, solution.se, 0, 1);

    // Should find an improvement
    EXPECT_TRUE(improved);

    // Cost should be better after move
    const CostViol finalCost = solution.se[0].costViol + solution.se[1].costViol;
    EXPECT_LT(finalCost, initialCost);
}

// Test maintains feasibility
TEST_F(InterReinsertionNeighTest, MaintainsFeasibility) {
    auto solution = createTestSolution();
    InterReinsertionNeigh<2> neigh;

    // Get initial feasibility status
    const bool initiallyFeasible = solution.isFeasible();

    // Apply neighborhood exploration
    neigh.explore(data, solution.se, 0, 1);

    // Solution should maintain its feasibility status
    EXPECT_EQ(solution.isFeasible(), initiallyFeasible);
}

// Test all vertices preserved after move
TEST_F(InterReinsertionNeighTest, PreservesAllVertices) {
    auto solution = createTestSolution();
    InterReinsertionNeigh<2> neigh;

    // Store all vertices before move
    std::vector<int> vertices;
    for (const auto& route : solution.se) {
        vertices.insert(vertices.end(), route.begin(), route.end());
    }
    std::sort(vertices.begin(), vertices.end());

    // Apply neighborhood exploration
    neigh.explore(data, solution.se, 0, 1);

    // Collect vertices after move
    std::vector<int> verticesAfter;
    for (const auto& route : solution.se) {
        verticesAfter.insert(verticesAfter.end(), route.begin(), route.end());
    }
    std::sort(verticesAfter.begin(), verticesAfter.end());

    // All vertices should still be present
    EXPECT_EQ(vertices, verticesAfter);
}

namespace {
// 1 satellite (id 1), customers 3..7. Diagonal zero, unlisted pairs 1000.
EchelonData chainTestData() {
    std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
    for (int i = 0; i < 8; ++i) dist[i][i] = 0.0;
    dist[1][3] = dist[3][1] = 5.0;    // satellite -> u
    dist[1][4] = dist[4][1] = 4.0;
    dist[4][5] = dist[5][4] = 4.0;
    dist[1][5] = dist[5][1] = 4.0;
    dist[3][5] = dist[5][3] = 9.0;    // u fits in front of customer 5, but not better than staying
    dist[1][7] = dist[7][1] = 2.0;
    dist[7][4] = dist[4][7] = 1.0;    // v fits in front of customer 7
    return EchelonData(
        1, 5, 3, 3, 100, dist, std::vector<int>(8, 10), std::views::iota(1, 2), std::views::iota(3, 8)
    );
}
}  // namespace

// No direct relocation of u into route 2 improves, but u: r1 -> r2 together with
// v: r2 -> r3 does: the ejection chain must find and apply it.
TEST(InterReinsertionNeighChainTest, EjectsWhenNoRelocationImproves) {
    const auto data = chainTestData();
    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(4);
    r2.push_back(5);
    r2.syncStats(data);
    auto& r3 = solution.se.newRoute(1);
    r3.push_back(7);
    r3.syncStats(data);
    solution.syncStats();

    const auto totalCost = [](const EchelonSolution<int>& sol) {
        double total = 0.0;
        for (const auto& route : sol) total += route.costViol.cost;
        return total;
    };
    const double before = totalCost(solution.se);
    SearchContext context(std::views::iota(1, 2), 50);
    InterReinsertionNeigh<1> neigh;
    ASSERT_TRUE(neigh.explore(data, context, solution.se, 0, 1));

    EXPECT_TRUE(solution.se[0].empty());           // u left its route
    ASSERT_EQ(solution.se[1].size(), 2u);           // u in, v out
    EXPECT_EQ(solution.se[1][0], 3);
    EXPECT_EQ(solution.se[1][1], 5);
    ASSERT_EQ(solution.se[2].size(), 2u);           // v joined the third route
    EXPECT_EQ(solution.se[2][0], 4);
    EXPECT_EQ(solution.se[2][1], 7);
    EXPECT_LT(totalCost(solution.se), before);   // total cost dropped
}

namespace {
EchelonData reversedTestData() {
    std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
    for (int i = 0; i < 8; ++i) dist[i][i] = 0.0;
    dist[1][3] = dist[3][1] = 10.0;
    dist[3][4] = dist[4][3] = 1.0;
    dist[4][1] = dist[1][4] = 10.0;
    dist[1][6] = dist[6][1] = 1.0;
    dist[6][5] = dist[5][6] = 1.0;
    dist[5][1] = dist[1][5] = 1.0;
    dist[5][4] = dist[4][5] = 1.0;   // reversed block fits after customer 5
    dist[5][3] = dist[3][5] = 100.0; // forward block does not
    return EchelonData(
        1, 5, 3, 3, 100, dist, std::vector<int>(8, 10), std::views::iota(1, 2), std::views::iota(3, 8)
    );
}
}  // namespace

// The block only fits in the destination route when inserted in reverse order.
TEST(InterReinsertionNeighReversedTest, InsertsBlockInReverseWhenCheaper) {
    const auto data = reversedTestData();
    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.push_back(4);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(6);
    r2.push_back(5);
    r2.syncStats(data);
    solution.syncStats();

    const auto totalCost = [](const EchelonSolution<int>& sol) {
        double total = 0.0;
        for (const auto& route : sol) total += route.costViol.cost;
        return total;
    };
    const double before = totalCost(solution.se);
    SearchContext context(std::views::iota(1, 2), 50);
    InterReinsertionNeigh<2> neigh;
    ASSERT_TRUE(neigh.explore(data, context, solution.se, 0, 1));

    EXPECT_TRUE(solution.se[0].empty());
    ASSERT_EQ(solution.se[1].size(), 4u);
    EXPECT_EQ(solution.se[1][0], 6);
    EXPECT_EQ(solution.se[1][1], 5);
    EXPECT_EQ(solution.se[1][2], 4);  // block landed reversed
    EXPECT_EQ(solution.se[1][3], 3);
    EXPECT_LT(totalCost(solution.se), before);
}
