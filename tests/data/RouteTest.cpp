#include <gtest/gtest.h>

#include "../../src/data/Block.h"
#include "../../src/data/EchelonData.h"
#include "../../src/data/Route.h"
#include "../../src/data/Vertex.h"

class RouteTest : public ::testing::Test {
   protected:
    // First echelon data (depot -> satellites)
    EchelonData fe_data{
        1,                                  // nbSources (1 depot)
        2,                                  // nbDestinations (2 satellites)
        2,                                  // nbVehicles
        2,                                  // maxVehiclesPerSource
        10,                                 // vehicleCapacity
        {{0, 2, 3}, {2, 0, 4}, {3, 4, 0}},  // distances
        {0, 4, 6},                          // demands
        std::views::iota(0, 1),             // sources (depot 0)
        std::views::iota(1, 3)              // destinations (satellites 1-2)
    };

    // Second echelon data (satellites -> customers)
    EchelonData se_data{
        2,   // nbSources (2 satellites)
        2,   // nbDestinations (2 customers)
        2,   // nbVehicles
        1,   // maxVehiclesPerSource
        10,  // vehicleCapacity
        {{0, 0, 0, 0}, {0, 0, 0, 2, 3}, {0, 0, 0, 4, 2}, {0, 2, 4, 0, 5}, {0, 3, 2, 5, 0}},  // distances
        {0, 0, 0, 3, 4},         // demands (0 for satellites)
        std::views::iota(1, 3),  // sources (satellites 1-2)
        std::views::iota(3, 5)   // destinations (customers 3-4)
    };
};

TEST_F(RouteTest, TestSecondEchelonRouteConstruction) {
    Route<int> route(1, {3, 4});

    EXPECT_EQ(route.size(), 2);
    EXPECT_EQ(route.source, 1);
    EXPECT_EQ(route[0], 3);
    EXPECT_EQ(route[1], 4);
}

TEST_F(RouteTest, TestFirstEchelonRouteConstruction) {
    Route<FeVertex> route(0, {FeVertex{1, 2}, FeVertex{2, 3}});

    EXPECT_EQ(route.size(), 2);
    EXPECT_EQ(route.source, 0);
    EXPECT_EQ(route[0].id, 1);
    EXPECT_EQ(route[0].demand, 2);
    EXPECT_EQ(route[1].id, 2);
    EXPECT_EQ(route[1].demand, 3);
}

TEST_F(RouteTest, TestSecondEchelonRouteSyncStats) {
    Route<int> route(1, {3, 4});
    route.syncStats(se_data);

    // Cost = distances[1][3] + distances[3][4] + distances[4][1] = 2 + 5 + 3 = 10
    // Load = demand[3] + demand[4] = 3 + 4 = 7
    // No violation since load (7) < capacity (10)
    EXPECT_DOUBLE_EQ(route.costViol.cost, 10.0);
    EXPECT_EQ(route.load(), 7);
    EXPECT_EQ(route.costViol.violation, 0);
    EXPECT_TRUE(route.isFeasible());

    // Test cumulative loads
    EXPECT_EQ(route.getBlockLoad(Block<1>{0}), 3);  // first vertex
    EXPECT_EQ(route.getBlockLoad(Block<1>{1}), 4);  // second vertex
    EXPECT_EQ(route.getBlockLoad(Block<2>{0}), 7);  // both vertices
}

TEST_F(RouteTest, TestFirstEchelonRouteSyncStats) {
    Route<FeVertex> route(0, {FeVertex{1, 8}, FeVertex{2, 4}});
    route.syncStats(fe_data);

    // Cost = distance[0][1] + distance[1][2] + distance[2][0] = 2 + 4 + 3 = 9
    // Load = 8 + 4 = 12
    // Violation = max(0, 12 - 10) = 2 since load > capacity
    EXPECT_DOUBLE_EQ(route.costViol.cost, 9.0);
    EXPECT_EQ(route.load(), 12);
    EXPECT_EQ(route.costViol.violation, 2);
    EXPECT_FALSE(route.isFeasible());

    // Test cumulative loads
    EXPECT_EQ(route.getBlockLoad(Block<1>{0}), 8);   // first vertex
    EXPECT_EQ(route.getBlockLoad(Block<1>{1}), 4);   // second vertex
    EXPECT_EQ(route.getBlockLoad(Block<2>{0}), 12);  // both vertices
}

TEST_F(RouteTest, TestVectorLikeInterface) {
    Route<int> route(1);

    // Test push_back and size
    route.push_back(3);
    EXPECT_EQ(route.size(), 1);
    route.syncStats(se_data);

    // Test operator[]
    EXPECT_EQ(route[0], 3);

    // Test pop_back
    route.pop_back();
    EXPECT_EQ(route.size(), 0);

    // Test insert
    auto it = route.insert(route.begin(), 4);
    EXPECT_EQ(*it, 4);
    EXPECT_EQ(route.size(), 1);

    // Test iterators
    int sum = 0;
    for (const auto& vertex : route) {
        sum += vertex;
    }
    EXPECT_EQ(sum, 4);
}

TEST_F(RouteTest, TestVertexRelatedMethods) {
    Route<int> route(1, {3, 4});

    // Test id method
    EXPECT_EQ(route.id(0), 3);
    EXPECT_EQ(route.id(1), 4);

    // Test getPrevId
    EXPECT_EQ(route.getPrevId(0), 1);  // source for first vertex
    EXPECT_EQ(route.getPrevId(1), 3);  // previous vertex for others

    // Test getNextId
    EXPECT_EQ(route.getNextId(0), 4);  // next vertex
    EXPECT_EQ(route.getNextId(1), 1);  // source for last vertex
}

TEST_F(RouteTest, TestEqualityOperator) {
    // Second Echelon Routes
    Route<int> route_se1(1, {3, 4});
    Route<int> route_se2(1, {3, 4});  // Identical to route_se1
    Route<int> route_se3(2, {3, 4});  // Different source
    Route<int> route_se4(1, {4, 3});  // Different vertex order
    Route<int> route_se5(1, {3});     // Different vertex content
    Route<int> route_se_empty1(1);
    Route<int> route_se_empty2(1);

    EXPECT_EQ(route_se1, route_se2);
    EXPECT_NE(route_se1, route_se3);
    EXPECT_NE(route_se1, route_se4);
    EXPECT_NE(route_se1, route_se5);
    EXPECT_EQ(route_se_empty1, route_se_empty2);
    EXPECT_NE(route_se1, route_se_empty1);

    // First Echelon Routes
    Route<FeVertex> route_fe1(0, {FeVertex{1, 5}, FeVertex{2, 10}});
    Route<FeVertex> route_fe2(0, {FeVertex{1, 5}, FeVertex{2, 10}});  // Identical
    Route<FeVertex> route_fe3(0, {FeVertex{1, 5}, FeVertex{2, 11}});  // Different demand in vertex
    Route<FeVertex> route_fe4(0, {FeVertex{2, 10}, FeVertex{1, 5}});  // Different order
    Route<FeVertex> route_fe_empty1(0);
    Route<FeVertex> route_fe_empty2(0);

    EXPECT_EQ(route_fe1, route_fe2);
    EXPECT_NE(route_fe1, route_fe3);  // FeVertex comparison includes demand
    EXPECT_NE(route_fe1, route_fe4);
    EXPECT_EQ(route_fe_empty1, route_fe_empty2);
    EXPECT_NE(route_fe1, route_fe_empty1);
}

TEST_F(RouteTest, TestNbFromSource) {
    std::vector<Route<int>> routes;

    Route<int> route1(1);
    routes.push_back(route1);

    Route<int> route2(1);
    routes.push_back(route2);

    Route<int> route3(2);
    routes.push_back(route3);

    EXPECT_EQ(Route<int>::nbFromSource(routes, 1), 2);
    EXPECT_EQ(Route<int>::nbFromSource(routes, 2), 1);
    EXPECT_EQ(Route<int>::nbFromSource(routes, 3), 0);
}

TEST_F(RouteTest, TestVertexTraits) {
    // Test int vertex traits
    EXPECT_EQ(VertexTraits<int>::id(5), 5);

    // Test FeVertex traits
    FeVertex vertex{2, 4};
    EXPECT_EQ(VertexTraits<FeVertex>::id(vertex), 2);
}
