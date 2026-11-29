#include <gtest/gtest.h>

#include "algos/destroy/RelatedVertexRemoval.h"
#include "data/Data.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "util/RNG.h"

class RelatedVertexRemovalTest : public ::testing::Test {
   protected:
    // Initialize test data in the constructor
    RelatedVertexRemovalTest()
        : data(initData())
        , rng(42)  // Fixed seed for reproducibility
        , context(std::ranges::iota_view{1, 3}, 50) {}

    static EchelonData initData() {
        // Setup a small problem with 1 depot (0), 2 satellites (1-2), and 3 customers (3-5)
        const int nbSources = 1;       // depot
        const int nbDestinations = 5;  // 2 satellites + 3 customers
        const int nbVehicles = 3;
        const int maxVehiclesPerSource = 2;
        const int vehicleCapacity = 100;

        // Setup distance matrix where closest neighbors are sequential
        std::vector<std::vector<double>> distances(6, std::vector<double>(6, 100.0));
        for (int i = 0; i < 6; ++i) {
            for (int j = 0; j < 6; ++j) {
                if (i != j) {
                    // Set distance proportional to difference in indices
                    distances[i][j] = std::abs(i - j);
                }
            }
        }

        // Setup demands (0 for depot and satellites, 10 for customers)
        std::vector<int> demands(6, 0);
        demands[3] = demands[4] = demands[5] = 10;  // customers

        // Create sources and destinations ranges
        auto sources = std::views::iota(0, nbSources);
        auto destinations = std::views::iota(1, nbDestinations + 1);  // vertices 1 to 5

        return EchelonData(
            nbSources,
            nbDestinations,
            nbVehicles,
            maxVehiclesPerSource,
            vehicleCapacity,
            std::move(distances),
            std::move(demands),
            sources,
            destinations
        );
    }

    const EchelonData data;
    RNG rng;
    SearchContext context;
};

TEST_F(RelatedVertexRemovalTest, ConstructorValidation) {
    EXPECT_NO_THROW(RelatedVertexRemoval(rng, 0.1));
    EXPECT_NO_THROW(RelatedVertexRemoval(rng, 1.0));
    EXPECT_THROW(RelatedVertexRemoval(rng, 0.0), std::invalid_argument);
    EXPECT_THROW(RelatedVertexRemoval(rng, -0.1), std::invalid_argument);
    EXPECT_THROW(RelatedVertexRemoval(rng, 1.1), std::invalid_argument);
}

TEST_F(RelatedVertexRemovalTest, EmptySolution) {
    RelatedVertexRemoval algo(rng, 0.4);  // Should try to remove 2 vertices (ceil(0.4 * 5))
    EchelonSolution<int> solution;

    auto removed = algo.destroy(data, context, solution);
    EXPECT_TRUE(removed.empty());
    EXPECT_TRUE(solution.empty());
}

TEST_F(RelatedVertexRemovalTest, RemoveVerticesFromSolution) {
    RelatedVertexRemoval algo(rng, 0.4);  // Should try to remove 2 vertices (ceil(0.4 * 5))

    // Create a solution with two routes
    // Route 1: source(1) -> 3 -> 4
    // Route 2: source(2) -> 5
    std::vector<Route<int>> routes;

    Route<int> route1(1);  // source vertex 1
    route1.push_back(3);
    route1.push_back(4);

    Route<int> route2(2);  // source vertex 2
    route2.push_back(5);

    routes.push_back(std::move(route1));
    routes.push_back(std::move(route2));

    EchelonSolution<int> solution(std::move(routes));

    auto initialSize1 = solution[0].size();
    auto initialSize2 = solution[1].size();

    auto removed = algo.destroy(data, context, solution);

    // Verify that we removed vertices that were in the solution
    EXPECT_FALSE(removed.empty());
    EXPECT_LE(removed.size(), 2);  // Should remove up to 2 vertices

    // Verify that the removed vertices were actually in the original solution
    for (int v : removed) {
        bool wasInSolution = false;
        if (v == 3 || v == 4) wasInSolution = true;
        if (v == 5) wasInSolution = true;
        EXPECT_TRUE(wasInSolution);
    }

    // Verify that the solution size has decreased appropriately
    int totalRemoved = 0;
    if (!solution.empty()) {
        if (solution.size() > 0) totalRemoved += initialSize1 - solution[0].size();
        if (solution.size() > 1) totalRemoved += initialSize2 - solution[1].size();
    }
    EXPECT_EQ(totalRemoved, removed.size());
}

TEST_F(RelatedVertexRemovalTest, SkipVerticesNotInSolution) {
    RelatedVertexRemoval algo(rng, 0.4);  // Should try to remove 2 vertices (ceil(0.4 * 5))

    // Create a solution with one route
    // Route 1: source(1) -> 4  (vertices 2, 3, 5 not in solution)
    std::vector<Route<int>> routes;

    Route<int> route1(1);  // source vertex 1
    route1.push_back(4);

    routes.push_back(std::move(route1));

    EchelonSolution<int> solution(std::move(routes));

    auto removed = algo.destroy(data, context, solution);

    // Verify that we only removed vertices that were in the solution
    for (int v : removed) {
        EXPECT_TRUE(v == 4);  // only vertex 4 is in the solution
    }
}

TEST_F(RelatedVertexRemovalTest, EmptyRoutesRemoval) {
    RelatedVertexRemoval algo(rng, 0.8);  // Should try to remove 4 vertices (ceil(0.8 * 5))

    // Create a solution with two routes
    // Route 1: source(1) -> 3
    // Route 2: source(2) -> 4
    std::vector<Route<int>> routes;

    Route<int> route1(1);  // source vertex 1
    route1.push_back(3);

    Route<int> route2(2);  // source vertex 2
    route2.push_back(4);

    routes.push_back(std::move(route1));
    routes.push_back(std::move(route2));

    EchelonSolution<int> solution(std::move(routes));

    auto removed = algo.destroy(data, context, solution);

    // If all vertices from a route were removed, that route should be removed from the solution
    for (const auto& route : solution) {
        EXPECT_FALSE(route.empty());
    }
}
