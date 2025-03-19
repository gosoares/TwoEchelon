#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/inter/InterTwoOptNeigh.h"

class InterTwoOptNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    InterTwoOptNeighTest()
        : data(
              1,      // nbSources (depot)
              10,     // nbDestinations (2 satellites + 8 customers)
              5,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances
                  std::vector<std::vector<double>> dist(11, std::vector<double>(11, 1000.0));
                  // Create a grid network with customers 3-10
                  dist[3][4] = dist[4][3] = 5.0;  // horizontal edges row 1
                  dist[5][6] = dist[6][5] = 5.0;
                  dist[7][8] = dist[8][7] = 5.0;
                  dist[9][10] = dist[10][9] = 5.0;
                  dist[3][5] = dist[5][3] = 8.0;  // vertical edges
                  dist[5][7] = dist[7][5] = 8.0;
                  dist[7][9] = dist[9][7] = 8.0;
                  dist[4][6] = dist[6][4] = 8.0;
                  dist[6][8] = dist[8][6] = 8.0;
                  dist[8][10] = dist[10][8] = 8.0;
                  return dist;
              }(),
              {0, 0, 0, 20, 30, 25, 15, 10, 20, 15, 25},  // Demands
              std::views::iota(1, 3),                     // sources range (satellites)
              std::views::iota(3, 11)                     // destinations range (customers)
          ) {}

    void verifyRouteSequence(const Route<int>& route, const std::vector<int>& expected, const std::string& msg = "") {
        ASSERT_EQ(route.size(), expected.size()) << msg << " Route size mismatch";
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]) << msg << " Mismatch at position " << i;
        }
    }

    void verifyRouteCosts(
        const Route<int>& route1, const Route<int>& route2, const CostViol& expectedCost, const std::string& msg = ""
    ) {
        CostViol actualCost = route1.costViol + route2.costViol;
        EXPECT_EQ(actualCost, expectedCost) << msg;
    }

    double calculateTotalDistance(const Route<int>& route) {
        double dist = 0;
        for (size_t i = 0; i < route.size() - 1; i++) {
            dist += data.distance(route[i], route[i + 1]);
        }
        return dist;
    }
};

// Test forward move with 5-vertex routes
TEST_F(InterTwoOptNeighTest, ForwardMoveWithLargeRoutes) {
    // Initial routes:
    // Route1: 3 -> 5 -> 7 -> 9 -> 4
    // Route2: 6 -> 8 -> 10
    Route<int> route1(1, {3, 5, 7, 9, 4});
    route1.syncStats(data);

    Route<int> route2(1, {6, 8, 10});
    route2.syncStats(data);

    CostViol beforeCost = route1.costViol + route2.costViol;
    double beforeDist = calculateTotalDistance(route1) + calculateTotalDistance(route2);

    InterTwoOptNeigh neigh;
    auto [evalCost, crossed] = neigh.evaluate(data, route1, route2, 1, 1);
    EXPECT_FALSE(crossed) << "Should choose forward move for better cost";

    neigh.apply(data, route1, route2, 1, 1, false);

    // After forward move at position 1:
    // Route1: 3 -> 5 -> 10           (first part of route1 + end of route2)
    // Route2: 6 -> 8 -> 7 -> 9 -> 4  (first part of route2 + end of route1)
    verifyRouteSequence(route1, {3, 5, 10}, "Route1 after forward move");
    verifyRouteSequence(route2, {6, 8, 7, 9, 4}, "Route2 after forward move");

    // Verify evaluated cost matches actual cost
    CostViol actualCost = route1.costViol + route2.costViol;
    EXPECT_EQ(actualCost, evalCost) << "Actual cost should match evaluated cost";

    // Verify distance change matches cost change
    double afterDist = calculateTotalDistance(route1) + calculateTotalDistance(route2);
    EXPECT_EQ(afterDist - beforeDist, evalCost.cost - beforeCost.cost) << "Distance change should match cost change";
}

// Test crossed move with 5-vertex routes
TEST_F(InterTwoOptNeighTest, CrossedMoveWithLargeRoutes) {
    // Initial routes:
    // Route1: 3 -> 5 -> 7 -> 9 -> 4
    // Route2: 6 -> 8 -> 10
    Route<int> route1(1, {3, 5, 7, 9, 4});
    route1.syncStats(data);

    Route<int> route2(1, {6, 8, 10});
    route2.syncStats(data);

    CostViol beforeCost = route1.costViol + route2.costViol;
    double beforeDist = calculateTotalDistance(route1) + calculateTotalDistance(route2);

    InterTwoOptNeigh neigh;
    auto [evalCost, crossed] = neigh.evaluate(data, route1, route2, 2, 1);

    neigh.apply(data, route1, route2, 2, 1, true);

    // After crossed move at position 2,1:
    // For route1: Keep [3,5,7], add reversed [8,6]
    // For route2: Add reversed [9,4], keep [10]
    verifyRouteSequence(route1, {3, 5, 7, 8, 6}, "Route1 after crossed move");
    verifyRouteSequence(route2, {4, 9, 10}, "Route2 after crossed move");

    // Verify evaluated cost matches actual cost
    CostViol actualCost = route1.costViol + route2.costViol;
    EXPECT_EQ(actualCost, evalCost) << "Actual cost should match evaluated cost";

    // Verify distance change matches cost change
    double afterDist = calculateTotalDistance(route1) + calculateTotalDistance(route2);
    EXPECT_EQ(afterDist - beforeDist, evalCost.cost - beforeCost.cost) << "Distance change should match cost change";
}

// Test capacity constraints
TEST_F(InterTwoOptNeighTest, CapacityWithLargeRoutes) {
    // Create routes with carefully distributed loads
    Route<int> route1(1, {3, 5, 7, 9, 4});  // Total: 20 + 25 + 10 + 15 + 30 = 100 (at capacity)
    route1.syncStats(data);

    Route<int> route2(1, {6, 8, 10});  // Total: 15 + 20 + 25 = 60
    route2.syncStats(data);

    InterTwoOptNeigh neigh;
    auto [evalCost, crossed] = neigh.evaluate(data, route1, route2, 2, 1);

    neigh.apply(data, route1, route2, 2, 1, crossed);

    // Verify that the actual violation matches the evaluated violation
    CostViol actualCost = route1.costViol + route2.costViol;
    EXPECT_EQ(actualCost.violation, evalCost.violation) << "Actual violation should match evaluated violation";

    // Verify cost components
    EXPECT_EQ(actualCost.cost, evalCost.cost) << "Actual cost should match evaluated cost";
}

TEST_F(InterTwoOptNeighTest, EmptyRoutes) {
    Route<int> route1(1);
    route1.syncStats(data);

    Route<int> route2(1);
    route2.syncStats(data);

    InterTwoOptNeigh neigh;
    bool improved = neigh.explore(data, route1, route2);

    EXPECT_FALSE(improved);
    EXPECT_EQ(route1.size(), 0);
    EXPECT_EQ(route2.size(), 0);
}

TEST_F(InterTwoOptNeighTest, OptimalSolution) {
    Route<int> route1(1, {3, 4});
    route1.syncStats(data);

    Route<int> route2(1, {5});
    route2.syncStats(data);

    InterTwoOptNeigh neigh;
    bool improved = neigh.explore(data, route1, route2);

    EXPECT_FALSE(improved) << "Should not improve optimal solution";
    verifyRouteSequence(route1, {3, 4});
    verifyRouteSequence(route2, {5});
}
