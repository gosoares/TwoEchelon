#include <gtest/gtest.h>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/NewRouteReinsertionNeigh.h"
#include "local_search/intra_moves/NewRouteReinsertionMove.h"

class NewRouteReinsertionNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    NewRouteReinsertionNeighTest()
        : data(
              2,      // nbSources (2 satellites)
              3,      // nbDestinations (3 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(6, std::vector<double>(6, 1000.0));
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
          )
        , context(std::ranges::iota_view{1, 3}, 50) {}

    SearchContext context;

    // Helper method to create a solution with a single route
    EchelonSolution<int> createSolutionWithRoute(int source, const std::vector<int>& vertices) {
        Route<int> route(source, vertices);
        route.syncStats(data);
        return EchelonSolution<int>({std::move(route)});
    }

    // Helper method to verify route sequence
    void verifyRouteSequence(
        const EchelonSolution<int>& solution, size_t routeIndex, const std::vector<int>& expected
    ) {
        const auto& route = solution[routeIndex];
        ASSERT_EQ(route.size(), expected.size());
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]);
        }
    }
};

TEST_F(NewRouteReinsertionNeighTest, SingleCustomerRoute) {
    auto solution = createSolutionWithRoute(1, {3});
    solution[0].syncStats(data);

    NewRouteReinsertionNeigh<1> neigh;
    bool improved = neigh.explore(data, context, solution, 0);

    EXPECT_FALSE(improved);  // Should not improve single customer route
    EXPECT_EQ(solution.size(), 1);
    verifyRouteSequence(solution, 0, {3});
}

TEST_F(NewRouteReinsertionNeighTest, EmptyRoute) {
    auto solution = createSolutionWithRoute(1, {});
    solution[0].syncStats(data);

    NewRouteReinsertionNeigh<1> neigh;
    bool improved = neigh.explore(data, context, solution, 0);

    EXPECT_FALSE(improved);
    EXPECT_EQ(solution.size(), 1);
    EXPECT_EQ(solution[0].size(), 0);
}

TEST_F(NewRouteReinsertionNeighTest, MaxVehiclesReached) {
    auto solution = createSolutionWithRoute(1, {3, 4, 5});
    solution[0].syncStats(data);

    // Add routes until max vehicles reached.
    // NOTE: access routes by index after the newRoute() calls — EchelonSolution
    // stores its routes in a std::vector, so a newRoute() can reallocate it and
    // invalidate any previously obtained route reference (heap-use-after-free).
    solution.newRoute(1);
    solution.newRoute(2);
    solution[1].syncStats(data);
    solution[2].syncStats(data);

    NewRouteReinsertionNeigh<1> neigh;
    bool improved = neigh.explore(data, context, solution, 0);

    EXPECT_FALSE(improved);
    EXPECT_EQ(solution.size(), 3);
    verifyRouteSequence(solution, 0, {3, 4, 5});  // Original route unchanged
}
