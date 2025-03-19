#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/intra/IntraSwapNeigh.h"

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

    // Helper method to verify route sequence
    template <typename V>
    void verifyRouteSequence(const Route<V>& route, const std::vector<V>& expected) {
        ASSERT_EQ(route.size(), expected.size());
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]);
        }
    }
};

// Test evaluate() with non-adjacent blocks
TEST_F(IntraSwapNeighTest, EvaluateNonAdjacentBlocks) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    auto costViol = neigh.evaluate<1, 1>(data, route, 0, 2);  // Swap customer1 with customer3

    // Expected cost change:
    // Old: dist(prev3, 3) + dist(3, 4) + dist(4, 5) + dist(5, next5)
    // New: dist(prev3, 5) + dist(5, 4) + dist(4, 3) + dist(3, next5)
    // Delta = (1000 + 5 + 8 + 1000) - (1000 + 8 + 5 + 1000) = 0
    EXPECT_EQ(costViol.cost, route.costViol.cost);
}

// Test evaluate() with adjacent blocks
TEST_F(IntraSwapNeighTest, EvaluateAdjacentBlocks) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    auto costViol = neigh.evaluate<1, 1>(data, route, 0, 1);  // Swap customer1 with customer2

    // Expected cost change:
    // Old: dist(prev3, 3) + dist(3, 4) + dist(4, 5)
    // New: dist(prev3, 4) + dist(4, 3) + dist(3, 5)
    // For adjacent vertices 3 and 4:
    // Current: prev -> 3 -> 4 -> 5 = 1000 + 5 + 8 = 1013
    // New: prev -> 4 -> 3 -> 5 = 1000 + 5 + 15 = 1020
    // Delta = 1020 - 1013 = 7
    EXPECT_EQ(costViol.cost, route.costViol.cost + 7);
}

// Test evaluate() with different block sizes
TEST_F(IntraSwapNeighTest, EvaluateDifferentBlockSizes) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<2, 1> neigh;
    auto costViol = neigh.evaluate<2, 1>(data, route, 0, 2);  // Swap (customer1,customer2) with customer3

    // Cost change calculation is more complex with different block sizes
    // Verify the evaluation returns a valid cost
    EXPECT_NE(costViol.cost, route.costViol.cost);  // Should be different from current cost
}

// Test apply() with equal size blocks
TEST_F(IntraSwapNeighTest, ApplyEqualSizeBlocks) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    neigh.apply<1, 1>(data, route, 0, 2);  // Swap customer1 with customer3

    verifyRouteSequence(route, {5, 4, 3});
}

// Test apply() with B1 > B2
TEST_F(IntraSwapNeighTest, ApplyLargerFirstBlock) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<2, 1> neigh;
    neigh.apply<2, 1>(data, route, 0, 2);  // Swap (customer1,customer2) with customer3

    verifyRouteSequence(route, {5, 3, 4});
}

// Test apply() with B2 > B1
TEST_F(IntraSwapNeighTest, ApplyLargerSecondBlock) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<1, 2> neigh;
    neigh.apply<1, 2>(data, route, 0, 1);  // Swap customer1 with (customer2,customer3)

    verifyRouteSequence(route, {4, 5, 3});
}

// Test apply() with adjacent blocks
TEST_F(IntraSwapNeighTest, ApplyAdjacentBlocks) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    neigh.apply<1, 1>(data, route, 0, 1);  // Swap adjacent customers 1 and 2

    verifyRouteSequence(route, {4, 3, 5});
}

// Test swapping single vertices (B1=1, B2=1)
TEST_F(IntraSwapNeighTest, SingleVertexSwap) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.push_back(5);   // customer3
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, route);

    // Should not improve since we set optimal distances
    EXPECT_FALSE(improved);

    verifyRouteSequence(route, {3, 4, 5});
}

// Test with small routes
TEST_F(IntraSwapNeighTest, SmallRoute) {
    Route<int> route(1);  // Source at satellite 1
    route.push_back(3);   // customer1
    route.push_back(4);   // customer2
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, route);

    // Should not improve with just two vertices
    EXPECT_FALSE(improved);

    verifyRouteSequence(route, {3, 4});
}

// Test with empty route
TEST_F(IntraSwapNeighTest, EmptyRoute) {
    Route<int> route(1);  // Source at satellite 1
    route.syncStats(data);

    IntraSwapNeigh<1, 1> neigh;
    bool improved = neigh.explore(data, route);

    // Should not improve (and should not crash)
    EXPECT_FALSE(improved);
    EXPECT_EQ(route.size(), 0);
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
