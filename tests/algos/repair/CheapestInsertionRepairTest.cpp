#include <gtest/gtest.h>

#include <ranges>
#include <vector>

#include "algos/repair/CheapestInsertionRepair.h"
#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/RNG.h"

class CheapestInsertionRepairTest : public ::testing::Test {
   protected:
    RNG rng;
    const EchelonData feData;
    const EchelonData seData;
    Data data;
    SearchContext context;

    CheapestInsertionRepairTest()
        : rng(42)  // Fixed seed for reproducibility
        , feData(
              1,   // nbSources (1 depot)
              2,   // nbDestinations (2 satellites)
              2,   // nbVehicles
              2,   // maxVehiclesPerSource
              10,  // vehicleCapacity
              std::vector<std::vector<double>>{
                  // distances
                  {0, 1, 2},  // depot distances to: [depot, sat1, sat2]
                  {1, 0, 3},  // sat1 distances to:  [depot, sat1, sat2]
                  {2, 3, 0},  // sat2 distances to:  [depot, sat1, sat2]
              },
              std::vector<int>{0, 0, 0},     // demands: [depot, sat1, sat2] - all 0
              std::ranges::iota_view{0, 1},  // sources (just depot 0)
              std::ranges::iota_view{1, 3}   // destinations (satellites 1-2)
          )
        , seData(
              2,  // nbSources (2 satellites)
              3,  // nbDestinations (3 customers)
              4,  // nbVehicles
              2,  // maxVehiclesPerSource
              5,  // vehicleCapacity
              std::vector<std::vector<double>>{
                  // distances
                  {0, 0, 0, 0, 0, 0},  // depot distances (not used)
                  {0, 0, 3, 2, 3, 2},  // sat1 distances to: [depot, sat1, sat2, cust3, cust4, cust5]
                  {0, 3, 0, 3, 2, 2},  // sat2 distances to: [depot, sat1, sat2, cust3, cust4, cust5]
                  {0, 2, 3, 0, 2, 3},  // cust3 distances to: [depot, sat1, sat2, cust3, cust4, cust5]
                  {0, 3, 2, 2, 0, 2},  // cust4 distances to: [depot, sat1, sat2, cust3, cust4, cust5]
                  {0, 2, 2, 3, 2, 0},  // cust5 distances to: [depot, sat1, sat2, cust3, cust4, cust5]
              },
              std::vector<int>{0, 0, 0, 2, 1, 2},  // demands: [depot, sat1, sat2, cust3, cust4, cust5]
              std::ranges::iota_view{1, 3},        // sources (satellites 1-2)
              std::ranges::iota_view{3, 6}         // destinations (customers 3-5)
          )
        , data(feData, seData)
        , context(std::ranges::iota_view{1, 3}, 50) {}
};

TEST_F(CheapestInsertionRepairTest, ConstructEmptySolution) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution = repair.construct(this->data, this->context);

    // All customers should be visited
    std::vector<bool> visited(6, false);
    for (const auto& route : solution.se) {
        for (const auto& vertex : route) {
            visited[vertex] = true;
        }
    }

    EXPECT_TRUE(visited[3]) << "Customer 3 was not visited";
    EXPECT_TRUE(visited[4]) << "Customer 4 was not visited";
    EXPECT_TRUE(visited[5]) << "Customer 5 was not visited";
}

TEST_F(CheapestInsertionRepairTest, RepairSecondEchelon) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution(this->data.nbSatellites);

    // Create one route with customer 3 missing
    solution.se.newRoute(1, {4, 5});  // Route from satellite 1
    repair.completeRepair(solution, this->data, this->context);

    // All customers should be visited
    std::vector<bool> visited(6, false);
    for (const auto& route : solution.se) {
        for (const auto& vertex : route) {
            visited[vertex] = true;
        }
    }

    EXPECT_TRUE(visited[3]) << "Missing customer 3 was not inserted";
    EXPECT_TRUE(visited[4]) << "Customer 4 got removed";
    EXPECT_TRUE(visited[5]) << "Customer 5 got removed";
}

TEST_F(CheapestInsertionRepairTest, RespectVehicleCapacity) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution = repair.construct(this->data, this->context);

    // Check that no route exceeds vehicle capacity
    for (const auto& route : solution.se) {
        EXPECT_LE(route.load(), this->seData.vehicleCapacity)
            << "Route load " << route.load() << " exceeds vehicle capacity " << this->seData.vehicleCapacity;
    }

    for (const auto& route : solution.fe) {
        EXPECT_LE(route.load(), this->feData.vehicleCapacity)
            << "Route load " << route.load() << " exceeds vehicle capacity " << this->feData.vehicleCapacity;
    }
}

TEST_F(CheapestInsertionRepairTest, RespectVehicleLimits) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution = repair.construct(this->data, this->context);

    // Check the number of routes per echelon
    EXPECT_LE(solution.se.size(), this->seData.nbVehicles) << "Number of second echelon routes exceeds limit";
    EXPECT_LE(solution.fe.size(), this->feData.nbVehicles) << "Number of first echelon routes exceeds limit";

    // Check vehicles per satellite limit
    for (int satellite : this->data.satellites) {
        int seCount = 0;
        for (const auto& route : solution.se) {
            if (route.source == satellite) seCount++;
        }
        EXPECT_LE(seCount, this->seData.maxVehiclesPerSource)
            << "Number of second echelon routes from satellite " << satellite << " exceeds limit";

        int feCount = 0;
        for (const auto& route : solution.fe) {
            if (route.source == 0 && route[0].id == satellite) feCount++;
        }
        EXPECT_LE(feCount, this->feData.maxVehiclesPerSource)
            << "Number of first echelon routes to satellite " << satellite << " exceeds limit";
    }
}

TEST_F(CheapestInsertionRepairTest, SyncSatelliteDemands) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution = repair.construct(this->data, this->context);

    // Calculate expected satellite demands from second echelon routes
    std::vector<int> expectedDemands(this->data.nbSatellites, 0);
    for (const auto& route : solution.se) {
        expectedDemands[route.source - 1] += route.load();  // -1 because satellites start at 1
    }

    // Check that first echelon satisfies these demands
    std::vector<int> actualDemands(this->data.nbSatellites, 0);
    for (const auto& route : solution.fe) {
        for (const auto& vertex : route) {
            actualDemands[vertex.id - 1] += vertex.demand;  // -1 because satellites start at 1
        }
    }

    for (size_t i = 0; i < expectedDemands.size(); i++) {
        EXPECT_GE(actualDemands[i], expectedDemands[i])
            << "First echelon doesn't satisfy demand for satellite " << (i + 1);
    }
}

TEST_F(CheapestInsertionRepairTest, UnvisitedInFirstEchelonBasedOnDemand) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution(this->data.nbSatellites);

    // Create first echelon route that only partially satisfies satellite 1's demand
    solution.se.newRoute(1, {4});  // Route from satellite 1 with demand 1
    solution.se.back().syncStats(this->data.se);
    solution.se.newRoute(1, {5});  // Another route from satellite 1 with demand 2
    solution.se.back().syncStats(this->data.se);
    solution.syncSatelliteDemands();  // Total demand for satellite 1 is now 3

    solution.fe.newRoute(0, {FeVertex{1, 2}});  // Only deliver 2 units
    repair.reconstructFirstEchelon(solution, this->data, this->context);

    // Check that first echelon routes now satisfy the full demand
    int totalDeliveredToSat1 = 0;
    for (const auto& route : solution.fe) {
        for (const auto& vertex : route) {
            if (vertex.id == 1) {
                totalDeliveredToSat1 += vertex.demand;
            }
        }
    }
    EXPECT_GE(totalDeliveredToSat1, 3) << "First echelon should deliver full demand to satellite 1";
}

TEST_F(CheapestInsertionRepairTest, UnvisitedInSecondEchelonBasedOnMissingVertices) {
    CheapestInsertionRepair repair(this->rng);
    Solution solution(this->data.nbSatellites);

    // Create second echelon route missing customer 4
    solution.se.newRoute(1, {3, 5});  // Route from satellite 1
    repair.repair(solution.se, this->seData, this->context, this->seData.demands);

    // All customers should be visited
    std::vector<bool> visited(6, false);
    for (const auto& route : solution.se) {
        for (const auto& vertex : route) {
            visited[vertex] = true;
        }
    }

    EXPECT_TRUE(visited[4]) << "Customer 4 was not added despite being unvisited";
    EXPECT_TRUE(visited[3]) << "Customer 3 was removed";
    EXPECT_TRUE(visited[5]) << "Customer 5 was removed";
}
