#include <gtest/gtest.h>

#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "util/Validators.h"

TEST(ValidatorsTest, ValidateEmptyRouteThrowsError) {
    std::vector<std::vector<double>> distances = {{0, 10}, {10, 0}};
    std::vector<int> demands = {0, 20};
    EchelonData data(100, 2, 0, 2, 2, distances, demands, std::views::iota(0, 2), std::views::iota(0, 2));

    Route<int> route(0);

    EXPECT_THROW(Validators::validateRoute(route, data), std::runtime_error);
}

TEST(ValidatorsTest, ValidateRouteWithInvalidCost) {
    std::vector<std::vector<double>> distances = {{0, 10}, {10, 0}};
    std::vector<int> demands = {0, 20};
    EchelonData data(100, 2, 0, 2, 2, distances, demands, std::views::iota(0, 2), std::views::iota(0, 2));

    Route<int> route(0);
    route.push_back(1);
    route.syncStats(data);     // This will set the correct load
    route.costViol.cost = 15;  // Should be 20 (10 + 10)

    EXPECT_THROW(Validators::validateRoute(route, data), std::runtime_error);
}

TEST(ValidatorsTest, ValidateRouteWithInvalidLoad) {
    std::vector<std::vector<double>> distances = {{0, 10}, {10, 0}};
    std::vector<int> demands = {0, 20};
    EchelonData data(100, 2, 0, 2, 2, distances, demands, std::views::iota(0, 2), std::views::iota(0, 2));

    Route<int> route(0);
    route.push_back(1);
    route.costViol.cost = 20;
    route.syncStats(data);         // This will set load to 20
    route.cumulativeLoad[1] = 30;  // Corrupt the load value to test validation

    EXPECT_THROW(Validators::validateRoute(route, data), std::runtime_error);
}

TEST(ValidatorsTest, ValidateRouteWithCapacityViolation) {
    std::vector<std::vector<double>> distances = {{0, 10}, {10, 0}};
    std::vector<int> demands = {0, 20};
    EchelonData data(
        10, 2, 0, 2, 2, distances, demands, std::views::iota(0, 2), std::views::iota(0, 2)
    );  // Capacity = 10

    Route<int> route(0);
    route.push_back(1);
    route.costViol.cost = 20;
    route.cumulativeLoad.back() = 20;
    route.costViol.violation = 0;  // Should be 10 (20 - 10)

    EXPECT_THROW(Validators::validateRoute(route, data), std::runtime_error);
}

TEST(ValidatorsTest, ValidateSolutionWithDuplicateCustomer) {
    // Setup second echelon data
    std::vector<std::vector<double>> seDistances = {{0, 1, 1, 1}, {1, 0, 1, 1}, {1, 1, 0, 1}, {1, 1, 1, 0}};
    std::vector<int> seDemands = {0, 0, 10, 10};
    EchelonData seData(100, 4, 1, 2, 2, seDistances, seDemands, std::views::iota(0, 4), std::views::iota(2, 4));

    // Setup first echelon data
    std::vector<std::vector<double>> feDistances = {{0, 1}, {1, 0}};
    std::vector<int> feDemands = {0, 0};
    EchelonData feData(100, 2, 0, 1, 2, feDistances, feDemands, std::views::iota(0, 2), std::views::iota(1, 2));

    Data data(feData, seData);

    Solution solution(1);
    Route<int> route1(1), route2(1);
    route1.push_back(2);
    route2.push_back(2);       // Customer 2 appears twice
    route1.costViol = {2, 0};  // Cost = 2 (1 + 1)
    route2.costViol = {2, 0};  // Cost = 2 (1 + 1)
    route1.cumulativeLoad.back() = 10;
    route2.cumulativeLoad.back() = 10;

    solution.se = EchelonSolution<int>({route1, route2});
    solution.satelliteDemands = {0, 20};

    EXPECT_THROW(Validators::validateSolution(solution, data), std::runtime_error);
}

TEST(ValidatorsTest, ValidateSolutionWithInvalidSatelliteDemand) {
    // Setup second echelon data
    std::vector<std::vector<double>> seDistances = {{0, 1, 1, 1}, {1, 0, 1, 1}, {1, 1, 0, 1}, {1, 1, 1, 0}};
    std::vector<int> seDemands = {0, 0, 10, 10};
    EchelonData seData(100, 4, 1, 2, 2, seDistances, seDemands, std::views::iota(0, 4), std::views::iota(2, 4));

    // Setup first echelon data
    std::vector<std::vector<double>> feDistances = {{0, 1}, {1, 0}};
    std::vector<int> feDemands = {0, 0};
    EchelonData feData(100, 2, 0, 1, 2, feDistances, feDemands, std::views::iota(0, 2), std::views::iota(1, 2));

    Data data(feData, seData);

    Solution solution(1);
    Route<int> route(1);
    route.push_back(2);
    route.costViol = {2, 0};  // Cost = 2 (1 + 1)
    route.cumulativeLoad.back() = 10;

    solution.se = EchelonSolution<int>({route});
    solution.satelliteDemands = {0, 15};  // Should be 10

    EXPECT_THROW(Validators::validateSolution(solution, data), std::runtime_error);
}

TEST(ValidatorsTest, ValidateValidSolution) {
    // Problem parameters
    const int nbSatellites = 2;  // Satellites are vertices 1,2
    const int nbCustomers = 2;   // Customers are vertices 3,4

    // Setup second echelon data
    std::vector<std::vector<double>> seDistances = {
        {0, 1, 1, 1, 1},  // depot    -> [depot,sat1,sat2,cust1,cust2]
        {1, 0, 1, 1, 1},  // sat1     -> [depot,sat1,sat2,cust1,cust2]
        {1, 1, 0, 1, 1},  // sat2     -> [depot,sat1,sat2,cust1,cust2]
        {1, 1, 1, 0, 1},  // cust1    -> [depot,sat1,sat2,cust1,cust2]
        {1, 1, 1, 1, 0}   // cust2    -> [depot,sat1,sat2,cust1,cust2]
    };
    std::vector<int> seDemands = {0, 0, 0, 10, 10};  // [depot,sat1,sat2,cust1,cust2]
    EchelonData seData(
        12,
        seDistances.size(),
        nbSatellites,
        nbCustomers,
        2,
        seDistances,
        seDemands,
        std::views::iota(1, 3),  // satellites: 1,2
        std::views::iota(3, 5)   // customers: 3,4
    );

    // Setup first echelon data (must have same distances between satellites)
    std::vector<std::vector<double>> feDistances = {
        {0, 1, 1},  // depot  -> [depot,sat1,sat2]
        {1, 0, 1},  // sat1   -> [depot,sat1,sat2]
        {1, 1, 0}   // sat2   -> [depot,sat1,sat2]
    };
    std::vector<int> feDemands = {0, 0, 0};  // [depot,sat1,sat2]
    EchelonData feData(
        1,
        nbSatellites,
        2,
        2,
        2,
        feDistances,
        feDemands,
        std::views::iota(0, 1),  // depot: 0
        std::views::iota(1, 3)   // satellites: 1,2
    );

    Data data(feData, seData);

    Solution solution(nbSatellites);

    // Create second echelon routes
    Route<FeVertex> feRoute(0, {{1, 10}, {2, 10}});  // From depot
    Route<int> seRoute1(1, {3}), seRoute2(2, {4});
    feRoute.syncStats(feData);
    seRoute1.syncStats(seData), seRoute2.syncStats(seData);

    // Create EchelonSolutions and add routes
    solution.fe = EchelonSolution<FeVertex>({feRoute});
    solution.se = EchelonSolution<int>({seRoute1, seRoute2});
    solution.syncStats();

    EXPECT_NO_THROW(Validators::validateSolution(solution, data));
    EXPECT_TRUE(Validators::validateSolution(solution, data));
}
