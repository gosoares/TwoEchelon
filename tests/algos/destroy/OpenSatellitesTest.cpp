#include <gtest/gtest.h>

#include <set>

#include "algos/destroy/OpenSatellites.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/RNG.h"

namespace {
// 2 satellites (1, 2), 4 customers (3..6). Distances make satellite 1 the natural
// home of customers 3, 4 and satellite 2 the natural home of 5, 6.
EchelonData satTestData() {
    std::vector<std::vector<double>> dist(7, std::vector<double>(7, 1000.0));
    for (int i = 0; i < 7; ++i) dist[i][i] = 0.0;
    dist[1][3] = dist[3][1] = 1.0;
    dist[1][4] = dist[4][1] = 2.0;
    dist[2][5] = dist[5][2] = 1.0;
    dist[2][6] = dist[6][2] = 2.0;
    return EchelonData(
        2, 4, 4, 4, 100, dist, std::vector<int>(7, 10), std::views::iota(1, 3), std::views::iota(3, 7)
    );
}
}  // namespace

// In the grace period the operator must not touch anything.
TEST(OpenSatellites, DoesNothingInGracePeriod) {
    RNG rng(42);
    OpenSatellites opener(rng, 0.5);
    auto data = satTestData();

    SearchContext context(std::ranges::iota_view{1, 3}, 50);
    context.closeSatellite(2);  // still counts as closed, but we are in grace
    EchelonSolution<int> solution;
    solution.newRoute(1, {3, 4});
    solution.newRoute(1, {5, 6});
    for (auto& route : solution) route.syncStats(data);

    const auto removed = opener.destroy(data, context, solution);
    EXPECT_TRUE(removed.empty());
    EXPECT_FALSE(context.getAvailableSources<int>().empty());
}

// A closed satellite is reopened after its tenure expires, and the customers that
// gain the most from being served from it are returned for reinsertion.
TEST(OpenSatellites, ReopensClosedSatelliteAfterTenure) {
    RNG rng(7);
    OpenSatellites opener(rng, 0.0);  // no opportunistic seeding: only tenure reopenings
    auto data = satTestData();

    SearchContext context(std::ranges::iota_view{1, 3}, 50);
    context.closeSatellite(2);
    EchelonSolution<int> solution;
    solution.newRoute(1, {3, 4, 5, 6});
    for (auto& route : solution) route.syncStats(data);

    // Tenures are 15..60 iterations: keep calling outside the grace period until it reopens.
    bool reopened = false;
    for (int call = 0; call < 70 && !reopened; ++call) {
        // simulate iterations without improvement, as the ILS does
        context.iterationsWithoutImprovement++;
        const auto removed = opener.destroy(data, context, solution);
        if (!removed.empty()) {
            reopened = true;
            // the satellite is available again
            EXPECT_TRUE(context.isSourceAvailable<int>(2));
            // removed customers are out of the routes (the repair reinserts them);
            // every other customer is still routed
            std::set<int> stillRouted;
            for (const auto& route : solution)
                for (int c : route) stillRouted.insert(c);
            for (int c : removed) EXPECT_EQ(stillRouted.count(c), 0u);
            EXPECT_EQ(stillRouted.size() + removed.size(), 4u);
            // removal bookkeeping: no duplicate customer in the returned list
            EXPECT_EQ(static_cast<std::set<int>>(std::set<int>(removed.begin(), removed.end())).size(),
                      removed.size());
        }
    }
    EXPECT_TRUE(reopened);
    EXPECT_TRUE(context.isSourceAvailable<int>(2));
}

// With every satellite available and no seeding probability, the operator is a no-op.
TEST(OpenSatellites, NoopWhenEverythingIsOpen) {
    RNG rng(42);
    OpenSatellites opener(rng, 0.0);
    auto data = satTestData();

    SearchContext context(std::ranges::iota_view{1, 3}, 50);
    EchelonSolution<int> solution;
    solution.newRoute(1, {3, 4});
    for (auto& route : solution) route.syncStats(data);

    for (int call = 0; call < 100; ++call) {
        const auto removed = opener.destroy(data, context, solution);
        EXPECT_TRUE(removed.empty());
    }
}
