#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "algos/destroy/AdjacentStringRemoval.h"
#include "data/EchelonData.h"
#include "data/Solution.h"
#include "util/RNG.h"

// With strings of a single customer, a route of three customers can only vanish through
// whole-route removal, which must be able to remove two adjacent routes at once.
TEST(AdjacentStringRemoval, WholeRouteRemovalCanRemoveTwoRoutes) {
    constexpr int nbCustomers = 12;
    constexpr int firstCustomer = 2;
    constexpr int nbVertices = firstCustomer + nbCustomers;

    std::vector<std::vector<double>> distances(nbVertices, std::vector<double>(nbVertices, 0));
    for (int i = 0; i < nbVertices; i++) {
        for (int j = 0; j < nbVertices; j++) distances[i][j] = std::abs(i - j);
    }
    std::vector<int> demands(nbVertices, 1);
    demands[0] = demands[1] = 0;

    EchelonData data(
        1, nbCustomers, 4, 4, 3, distances, demands, std::views::iota(1, firstCustomer),
        std::views::iota(firstCustomer, nbVertices), 4
    );

    EchelonSolution<int> initial;
    initial.newRoute(1, {2, 3, 4});
    initial.newRoute(1, {5, 6, 7});
    initial.newRoute(1, {8, 9, 10});
    initial.newRoute(1, {11, 12, 13});

    RNG rng(42);
    AdjacentStringRemoval remover(rng, 1, 2, 0.5);

    int pairsRemoved = 0;
    for (int trial = 0; trial < 1000; trial++) {
        auto solution = initial;
        const auto removed = remover.destroy(data, solution);
        if (solution.size() == 2) {
            EXPECT_EQ(removed.size(), 6);
            pairsRemoved++;
        }
    }
    EXPECT_GT(pairsRemoved, 0);
}
