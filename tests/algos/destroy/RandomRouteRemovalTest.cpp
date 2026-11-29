#include <gtest/gtest.h>

#include "algos/destroy/RandomRouteRemoval.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/RNG.h"

TEST(RandomRouteRemoval, ValidatesConstructorArguments) {
    RNG rng(42);
    EXPECT_THROW(RandomRouteRemoval(rng, -0.1), std::invalid_argument);
    EXPECT_THROW(RandomRouteRemoval(rng, 1.1), std::invalid_argument);
    EXPECT_NO_THROW(RandomRouteRemoval(rng, 0.5));
}

TEST(RandomRouteRemoval, RemovesFirstEchelonRoutes) {
    RNG rng(42);
    RandomRouteRemoval remover(rng, 0.5);

    // Setup first echelon data
    EchelonData data(
        1,
        2,
        2,
        2,
        10,
        {{0, 2, 3}, {2, 0, 4}, {3, 4, 0}},
        {0, 4, 6},
        std::views::iota(0, 1),
        std::views::iota(1, 3),
        2  // minNbRoutes
    );

    // Create solution with first echelon routes
    auto solution = EchelonSolution<FeVertex>();
    solution.newRoute(0, {FeVertex{1, 4}});
    solution.newRoute(0, {FeVertex{2, 6}});
    solution.newRoute(0, {FeVertex{1, 2}, FeVertex{2, 2}});

    SearchContext context(std::ranges::iota_view{1, 3}, 50);
    remover.destroy(data, context, solution);

    // Should remove 1 route (0.5 * minNbRoutes = 1)
    EXPECT_EQ(solution.size(), 2);
}

TEST(RandomRouteRemoval, RemovesSecondEchelonRoutes) {
    RNG rng(42);
    RandomRouteRemoval remover(rng, 1.0);

    // Setup second echelon data
    EchelonData data(
        2,
        2,
        2,
        1,
        10,
        {{0, 0, 0, 0}, {0, 0, 0, 2, 3}, {0, 0, 0, 4, 2}, {0, 2, 4, 0, 5}, {0, 3, 2, 5, 0}},
        {0, 0, 0, 3, 4},
        std::views::iota(1, 3),
        std::views::iota(3, 5),
        1  // minNbRoutes
    );

    // Create solution with second echelon routes
    auto solution = EchelonSolution<int>();
    solution.newRoute(1, {3});
    solution.newRoute(2, {4});
    solution.newRoute(1, {3, 4});

    SearchContext context(std::ranges::iota_view{1, 3}, 50);
    remover.destroy(data, context, solution);

    // Should remove 1 route (1.0 * minNbRoutes = 1)
    EXPECT_EQ(solution.size(), 2);
}

TEST(RandomRouteRemoval, HandlesEdgeCases) {
    RNG rng(42);
    EchelonData data(1, 1, 1, 1, 10, {{0, 1}, {1, 0}}, {0, 5}, std::views::iota(0, 1), std::views::iota(1, 2), 1);

    // Empty solution
    auto emptySolution = EchelonSolution<int>();
    SearchContext context(std::ranges::iota_view{1, 2}, 50);
    RandomRouteRemoval(rng, 0.5).destroy(data, context, emptySolution);
    EXPECT_EQ(emptySolution.size(), 0);

    // Zero routes to remove
    auto zeroRemoval = EchelonSolution<int>();
    zeroRemoval.newRoute(0, {1});
    RandomRouteRemoval(rng, 0.0).destroy(data, context, zeroRemoval);
    EXPECT_EQ(zeroRemoval.size(), 1);
}
