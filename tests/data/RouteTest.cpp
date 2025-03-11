#include <gtest/gtest.h>

#include "../../src/data/EchelonData.h"
#include "../../src/data/FeVertex.h"
#include "../../src/data/Route.h"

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
    SeRoute route;
    route.source = 1;    // Satellite 1
    route.push_back(3);  // Customer 1
    route.push_back(4);  // Customer 2

    EXPECT_EQ(route.size(), 2);
    EXPECT_EQ(route.source, 1);
    EXPECT_EQ(route[0], 3);
    EXPECT_EQ(route[1], 4);
}

TEST_F(RouteTest, TestFirstEchelonRouteConstruction) {
    FeRoute route;
    route.source = 0;                 // Depot
    route.push_back(FeVertex{1, 2});  // Satellite 1 with split demand
    route.push_back(FeVertex{2, 3});  // Satellite 2 with split demand

    EXPECT_EQ(route.size(), 2);
    EXPECT_EQ(route.source, 0);
    EXPECT_EQ(route[0].id, 1);
    EXPECT_EQ(route[0].demand, 2);
    EXPECT_EQ(route[1].id, 2);
    EXPECT_EQ(route[1].demand, 3);
}

TEST_F(RouteTest, TestSecondEchelonRouteSyncStats) {
    SeRoute route;
    route.source = 1;    // Satellite 1
    route.push_back(3);  // Customer 1 (demand 3)
    route.push_back(4);  // Customer 2 (demand 4)
    route.syncStats(se_data);

    // Cost = distances[1][3] + distances[3][4] + distances[4][1] = 2 + 5 + 3 = 10
    // Load = demand[3] + demand[4] = 3 + 4 = 7
    // No violation since load (7) < capacity (10)
    EXPECT_DOUBLE_EQ(route.costViol.cost, 10.0);
    EXPECT_EQ(route.load, 7);
    EXPECT_EQ(route.costViol.violation, 0);
    EXPECT_TRUE(route.isFeasible());
}

TEST_F(RouteTest, TestFirstEchelonRouteSyncStats) {
    FeRoute route;
    route.source = 0;                 // Depot
    route.push_back(FeVertex{1, 8});  // Satellite 1 with split demand
    route.push_back(FeVertex{2, 4});  // Satellite 2 with split demand

    route.syncStats(fe_data);

    // Cost = distance[0][1] + distance[1][2] + distance[2][0] = 2 + 4 + 3 = 9
    // Load = 8 + 4 = 12
    // Violation = max(0, 12 - 10) = 2 since load > capacity
    EXPECT_DOUBLE_EQ(route.costViol.cost, 9.0);
    EXPECT_EQ(route.load, 12);
    EXPECT_EQ(route.costViol.violation, 2);
    EXPECT_FALSE(route.isFeasible());
}

TEST_F(RouteTest, TestVectorLikeInterface) {
    SeRoute route;
    route.source = 1;

    // Test push_back and size
    route.push_back(3);
    EXPECT_EQ(route.size(), 1);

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
    SeRoute route;
    route.source = 1;    // Satellite 1
    route.push_back(3);  // Customer 1
    route.push_back(4);  // Customer 2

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

TEST_F(RouteTest, TestNbFromSource) {
    std::vector<SeRoute> routes;

    SeRoute route1;
    route1.source = 1;
    routes.push_back(route1);

    SeRoute route2;
    route2.source = 1;
    routes.push_back(route2);

    SeRoute route3;
    route3.source = 2;
    routes.push_back(route3);

    EXPECT_EQ(SeRoute::nbFromSource(routes, 1), 2);
    EXPECT_EQ(SeRoute::nbFromSource(routes, 2), 1);
    EXPECT_EQ(SeRoute::nbFromSource(routes, 3), 0);
}

TEST_F(RouteTest, TestVertexTraits) {
    // Test int vertex traits
    EXPECT_EQ(VertexTraits<int>::id(5), 5);
    EXPECT_EQ(VertexTraits<int>::demand(4, se_data), 4);

    // Test FeVertex traits
    FeVertex vertex{2, 4};
    EXPECT_EQ(VertexTraits<FeVertex>::id(vertex), 2);
    EXPECT_EQ(VertexTraits<FeVertex>::demand(vertex, fe_data), 4);
}
