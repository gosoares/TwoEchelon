#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/intra/NewRouteReinsertionNeigh.h"

class NewRouteReinsertionNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    NewRouteReinsertionNeighTest()
        : data(
              1,      // nbSources (depot)
              6,      // nbDestinations (3 satellites + 3 customers)
              4,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(7, std::vector<double>(7, 1000.0));
                  dist[0][1] = dist[1][0] = 10.0;  // depot <-> satellite1
                  dist[0][2] = dist[2][0] = 12.0;  // depot <-> satellite2
                  dist[0][3] = dist[3][0] = 15.0;  // depot <-> satellite3
                  dist[1][4] = dist[4][1] = 5.0;   // satellite1 <-> customer1
                  dist[2][5] = dist[5][2] = 6.0;   // satellite2 <-> customer2
                  dist[3][6] = dist[6][3] = 8.0;   // satellite3 <-> customer3
                  return dist;
              }(),
              std::vector<int>{0, 0, 0, 0, 20, 30, 40},  // demands: 0 for depot/satellites, values for customers
              std::views::iota(1, 4),                    // sources range (satellites)
              std::views::iota(4, 7)                     // destinations range (customers)
          ) {}

    // Helper method to verify route sequence
    template <typename V>
    void verifyRouteSequence(const Route<V>& route, const std::initializer_list<V>& expected) {
        std::vector<V> expectedVec(expected);
        ASSERT_EQ(route.size(), expectedVec.size());
        for (size_t i = 0; i < expectedVec.size(); i++) {
            EXPECT_EQ(route[i], expectedVec[i]);
        }
    }

    // Helper to set up a solution with one route
    template <typename V>
    EchelonSolution<V> createSolutionWithRoute(int source, const std::initializer_list<V>& vertices) {
        EchelonSolution<V> sol;
        auto& route = sol.newRoute(source);
        for (const auto& v : vertices) {
            route.push_back(v);
        }
        route.syncStats(data);
        return sol;
    }
};

// Test maximum vehicles limit
TEST_F(NewRouteReinsertionNeighTest, MaxVehiclesLimit) {
    auto sol = createSolutionWithRoute<int>(1, {4, 5, 6});  // Route from satellite 1
    sol.newRoute(2);                                        // Add 3 more routes to reach the limit
    sol.newRoute(2);
    sol.newRoute(3);

    NewRouteReinsertionNeigh<1> neigh;
    bool improved = neigh.explore(data, sol, 0);

    EXPECT_FALSE(improved);  // Should not improve as we're at vehicle limit
    EXPECT_EQ(sol.size(), 4);
}

// Test satellite vehicle limits
TEST_F(NewRouteReinsertionNeighTest, SatelliteVehicleLimit) {
    auto sol = createSolutionWithRoute<int>(1, {4, 5});
    sol.newRoute(1);  // Add another route from satellite 1, reaching its limit

    NewRouteReinsertionNeigh<1> neigh;
    bool improved = neigh.explore(data, sol, 0);

    // Should still be able to improve by using other satellites
    EXPECT_TRUE(improved);
    EXPECT_EQ(sol.size(), 3);
}

// Test evaluation with different block sizes
TEST_F(NewRouteReinsertionNeighTest, EvaluateDifferentBlockSizes) {
    Route<int> route(1);  // Route from satellite 1
    route.push_back(4);   // customer1
    route.push_back(5);   // customer2
    route.syncStats(data);

    // Test with block size 1
    NewRouteReinsertionNeigh<1> neigh1;
    auto eval1 = neigh1.evaluate(data, route, 0, 2);  // Move customer1 to satellite2

    // Test with block size 2
    NewRouteReinsertionNeigh<2> neigh2;
    auto eval2 = neigh2.evaluate(data, route, 0, 2);  // Move both customers to satellite2

    EXPECT_NE(eval1.cost, eval2.cost);  // Costs should be different
}

// Test successful move
TEST_F(NewRouteReinsertionNeighTest, SuccessfulMove) {
    auto sol = createSolutionWithRoute<int>(1, {4, 5});  // Route from satellite 1 with two customers

    NewRouteReinsertionNeigh<1> neigh;
    bool improved = neigh.explore(data, sol, 0);

    EXPECT_TRUE(improved);
    EXPECT_EQ(sol.size(), 2);  // Should now have two routes
}

// Test apply method
TEST_F(NewRouteReinsertionNeighTest, ApplyMethod) {
    auto sol = createSolutionWithRoute<int>(1, {4, 5, 6});

    NewRouteReinsertionNeigh<2> neigh;
    neigh.template apply<int>(data, sol, 0, 0, 2);  // Move first two customers to a new route from satellite 2

    EXPECT_EQ(sol.size(), 2);
    verifyRouteSequence<int>(sol[0], {6});     // Original route should only have customer3
    verifyRouteSequence<int>(sol[1], {4, 5});  // New route should have customer1 and customer2
    EXPECT_EQ(sol[1].source, 2);               // New route should be from satellite 2
}

// Test capacity violations
TEST_F(NewRouteReinsertionNeighTest, CapacityViolations) {
    Route<int> route(1);
    route.push_back(4);  // customer1 (demand 20)
    route.push_back(5);  // customer2 (demand 30)
    route.syncStats(data);

    NewRouteReinsertionNeigh<2> neigh;
    auto eval = neigh.evaluate(data, route, 0, 2);

    EXPECT_EQ(eval.violation, 0);  // Total demand 50 < capacity 100
}

// Test empty route handling
TEST_F(NewRouteReinsertionNeighTest, EmptyRouteHandling) {
    auto sol = createSolutionWithRoute<int>(1, {4});  // Route with single customer

    NewRouteReinsertionNeigh<1> neigh;
    neigh.template apply<int>(data, sol, 0, 0, 2);  // Move the only customer to a new route

    EXPECT_EQ(sol.size(), 1);     // Original empty route should be removed
    EXPECT_EQ(sol[0].source, 2);  // New route should be from satellite 2
    verifyRouteSequence<int>(sol[0], {4});
}

// Test compile-time assertions
TEST_F(NewRouteReinsertionNeighTest, CompileTimeAssertions) {
    // These should compile
    NewRouteReinsertionNeigh<1> valid1;
    NewRouteReinsertionNeigh<2> valid2;

    // Following would fail to compile due to static_assert:
    // NewRouteReinsertionNeigh<0> invalid;
}
