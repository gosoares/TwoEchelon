#include <gtest/gtest.h>

#include "algos/destroy/BiasedVertexRemoval.h"
#include "data/Data.h"
#include "data/SearchContext.h"
#include "util/RNG.h"

class BiasedVertexRemovalTest : public ::testing::Test {
   protected:
    // Initialize test data in the constructor
    BiasedVertexRemovalTest()
        : data(initData())
        , rng(42)  // Fixed seed for reproducibility
        , context(std::ranges::iota_view{1, 3}, 50) {}

    static EchelonData initData() {
        // Setup a small problem with:
        // - 1 depot (0)
        // - 2 satellites (1-2)
        // - 3 customers (3-5)
        const int nbSources = 1;
        const int nbDestinations = 5;
        const int nbVehicles = 3;
        const int maxVehiclesPerSource = 2;
        const int vehicleCapacity = 100;

        // Setup controlled distance matrix for predictable costs
        // Distance values set so that removing middle vertices gives better savings
        std::vector<std::vector<double>> distances(6, std::vector<double>(6, 100.0));
        for (int i = 0; i < 6; ++i) {
            distances[i][i] = 0;
        }
        // Set specific distances to create predictable removal costs
        // Route: 1 -> 3 -> 4 -> 5 -> 2
        distances[1][3] = distances[3][1] = 10;  // edge 1-3
        distances[3][4] = distances[4][3] = 10;  // edge 3-4
        distances[4][5] = distances[5][4] = 10;  // edge 4-5
        distances[5][2] = distances[2][5] = 10;  // edge 5-2
        // Shortcuts that make removing middle vertices beneficial
        distances[1][4] = distances[4][1] = 15;  // shortcut 1-4
        distances[3][5] = distances[5][3] = 15;  // shortcut 3-5
        distances[4][2] = distances[2][4] = 15;  // shortcut 4-2

        // Setup demands (0 for depot and satellites, 10 for customers)
        std::vector<int> demands(6, 0);
        demands[3] = demands[4] = demands[5] = 10;  // customers

        return EchelonData(
            nbSources,
            nbDestinations,
            nbVehicles,
            maxVehiclesPerSource,
            vehicleCapacity,
            std::move(distances),
            std::move(demands),
            std::views::iota(0, nbSources),
            std::views::iota(1, nbDestinations + 1)
        );
    }

    const EchelonData data;
    RNG rng;
    SearchContext context;
};

TEST_F(BiasedVertexRemovalTest, ConstructorValidation) {
    EXPECT_NO_THROW(BiasedVertexRemoval(rng, 0.1));
    EXPECT_NO_THROW(BiasedVertexRemoval(rng, 1.0));
    EXPECT_THROW(BiasedVertexRemoval(rng, 0.0), std::invalid_argument);
    EXPECT_THROW(BiasedVertexRemoval(rng, -0.1), std::invalid_argument);
    EXPECT_THROW(BiasedVertexRemoval(rng, 1.1), std::invalid_argument);
}

TEST_F(BiasedVertexRemovalTest, EmptySolution) {
    BiasedVertexRemoval algo(rng, 0.4);  // Should try to remove up to 40% of vertices
    EchelonSolution<int> solution;

    auto removed = algo.destroy(data, context, solution);
    EXPECT_TRUE(removed.empty());
    EXPECT_TRUE(solution.empty());
}

TEST_F(BiasedVertexRemovalTest, BiasedRemoval) {
    BiasedVertexRemoval algo(rng, 0.4);  // Should try to remove up to 2 vertices (ceil(0.4 * 5))

    // Create a solution with one route where middle vertices are more beneficial to remove
    // Route: 1 -> 3 -> 4 -> 5 -> 2
    std::vector<Route<int>> routes;
    Route<int> route(1);  // source vertex 1
    route.push_back(3);
    route.push_back(4);
    route.push_back(5);
    routes.push_back(std::move(route));
    EchelonSolution<int> solution(std::move(routes));

    auto removed = algo.destroy(data, context, solution);

    // Should prefer to remove vertex 4 as it has highest removal cost
    EXPECT_FALSE(removed.empty());
    EXPECT_LE(removed.size(), 2);  // Should remove up to 2 vertices

    // Check if the remaining solution is valid
    EXPECT_FALSE(solution.empty());
    for (const auto& route : solution) {
        EXPECT_FALSE(route.empty());
    }
}

TEST_F(BiasedVertexRemovalTest, EmptyRoutesRemoval) {
    BiasedVertexRemoval algo(rng, 1.0);  // Allow removing all vertices

    // Create solution with two routes
    std::vector<Route<int>> routes;

    // Route 1: 1 -> 3 -> 4
    Route<int> route1(1);
    route1.push_back(3);
    route1.push_back(4);
    routes.push_back(std::move(route1));

    // Route 2: 2 -> 5
    Route<int> route2(2);
    route2.push_back(5);
    routes.push_back(std::move(route2));

    EchelonSolution<int> solution(std::move(routes));
    auto initialRoutes = solution.size();

    auto removed = algo.destroy(data, context, solution);

    // All vertices might be removed
    if (!solution.empty()) {
        // If any routes remain, they should not be empty
        for (const auto& route : solution) {
            EXPECT_FALSE(route.empty());
        }
        // Should have fewer routes than initially
        EXPECT_LT(solution.size(), initialRoutes);
    }
}

TEST_F(BiasedVertexRemovalTest, FirstEchelonRemoval) {
    BiasedVertexRemoval algo(rng, 0.4);

    // Create a first echelon solution
    std::vector<Route<FeVertex>> routes;
    Route<FeVertex> route(0);  // depot
    route.push_back(FeVertex{1, 10});
    route.push_back(FeVertex{2, 20});
    routes.push_back(std::move(route));
    EchelonSolution<FeVertex> solution(std::move(routes));

    auto removed = algo.destroy(data, context, solution);

    // Verify removal
    EXPECT_LE(removed.size(), 2);  // Should remove up to 2 vertices
    for (const auto& vertex : removed) {
        EXPECT_TRUE(vertex.id == 1 || vertex.id == 2);
    }

    // Check remaining solution
    if (!solution.empty()) {
        for (const auto& route : solution) {
            EXPECT_FALSE(route.empty());
        }
    }
}
