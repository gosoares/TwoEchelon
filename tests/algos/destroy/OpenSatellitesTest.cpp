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

// 3 satellites (1, 2, 3), 6 customers (4..9) with configurable vehicle limit per satellite.
EchelonData threeSatTestData(int maxVehiclesPerSource = 4, int minNbRoutes = 2) {
    std::vector<std::vector<double>> dist(10, std::vector<double>(10, 100.0));
    for (int i = 0; i < 10; ++i) dist[i][i] = 0.0;
    // Satellite 3 sits close to satellites 1 and 2 so inverse-distance swap favors it.
    dist[1][3] = dist[3][1] = 2.0;
    dist[2][3] = dist[3][2] = 2.0;
    dist[1][2] = dist[2][1] = 20.0;
    for (int c : {4, 5, 6}) {
        dist[1][c] = dist[c][1] = 3.0;
        dist[3][c] = dist[c][3] = 4.0;
    }
    for (int c : {7, 8, 9}) {
        dist[2][c] = dist[c][2] = 3.0;
        dist[3][c] = dist[c][3] = 4.0;
    }
    return EchelonData(
        3,
        6,
        6,
        maxVehiclesPerSource,
        100,
        dist,
        std::vector<int>(10, 10),
        std::views::iota(1, 4),
        std::views::iota(4, 10),
        minNbRoutes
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

// A closure is held during the grace period once the search has stagnated, and its tenure
// resumes counting down as soon as the grace period ends.
TEST(OpenSatellites, PausesTenureDuringStagnatedGracePeriod) {
    RNG rng(7);
    OpenSatellites opener(rng, 0.0);
    auto data = satTestData();

    SearchContext context(std::ranges::iota_view{1, 3}, 50);
    context.closeSatellite(2);
    EchelonSolution<int> solution;
    solution.newRoute(1, {3, 4, 5, 6});
    for (auto& route : solution) route.syncStats(data);

    // Longer than the maximum tenure (60 iterations): the closure must survive the grace period.
    context.iterationsWithoutImprovement = 200;
    ASSERT_TRUE(context.inGracePeriod());
    for (int call = 0; call < 100; ++call) {
        EXPECT_TRUE(opener.destroy(data, context, solution).empty());
        EXPECT_FALSE(context.isSourceAvailable<int>(2));
    }

    // Once the grace period is over the countdown resumes and the satellite is reopened.
    context.iterationsSinceGraceTrigger = 50;
    ASSERT_FALSE(context.inGracePeriod());
    for (int call = 0; call < 70 && !context.isSourceAvailable<int>(2); ++call) {
        opener.destroy(data, context, solution);
    }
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

// With 3+ satellites open outside the grace period and enough capacity to close one,
// the swap branch closes an active satellite, removes all its customers without duplicates,
// and resets the grace counter.
TEST(OpenSatellites, SwapsActiveSatelliteWhenCapacityAllows) {
    RNG rng(13);
    OpenSatellites opener(rng, 1.0);
    auto data = threeSatTestData(/*maxVehiclesPerSource=*/4, /*minNbRoutes=*/2);

    bool swapped = false;
    for (int trial = 0; trial < 30 && !swapped; ++trial) {
        SearchContext context(std::ranges::iota_view{1, 4}, 50);
        context.iterationsSinceGraceTrigger = 50;
        context.iterationsWithoutImprovement = 200;

        EchelonSolution<int> solution;
        solution.newRoute(1, {4, 5, 6});
        solution.newRoute(2, {7, 8, 9});
        for (auto& route : solution) route.syncStats(data);

        const auto removed = opener.destroy(data, context, solution);
        EXPECT_EQ(context.iterationsSinceGraceTrigger, 0);

        // Customer partition must stay exact: no lost or duplicated customers.
        std::set<int> stillRouted;
        for (const auto& route : solution)
            for (int c : route) stillRouted.insert(c);
        std::set<int> removedSet(removed.begin(), removed.end());
        EXPECT_EQ(removedSet.size(), removed.size());
        for (int c : removed) EXPECT_EQ(stillRouted.count(c), 0u);
        EXPECT_EQ(stillRouted.size() + removedSet.size(), 6u);

        if (context.getAvailableSources<int>().size() == 2u) {
            swapped = true;
            // The closed satellite must be one of the two previously active ones (1 or 2)
            // and must no longer serve any route in the solution.
            const int closedSat = !context.isSourceAvailable<int>(1) ? 1 : 2;
            EXPECT_FALSE(context.isSourceAvailable<int>(closedSat));
            EXPECT_TRUE(context.isSourceAvailable<int>(3));
            for (const auto& route : solution) EXPECT_NE(route.source, closedSat);
        }
    }
    EXPECT_TRUE(swapped);
}

// Never swap-close a satellite when closing would breach the 2-satellite floor or the
// vehicle-capacity bound on the remaining open satellites.
TEST(OpenSatellites, RespectsMinimumOpenAndCapacityGuard) {
    RNG rng(99);
    OpenSatellites opener(rng, 1.0);

    // Case 1: 2 satellites total -> closing one would leave fewer than MIN_OPEN_SATELLITES.
    {
        auto data = satTestData();
        for (int trial = 0; trial < 20; ++trial) {
            SearchContext context(std::ranges::iota_view{1, 3}, 50);
            context.iterationsSinceGraceTrigger = 50;
            EchelonSolution<int> solution;
            solution.newRoute(1, {3, 4});
            solution.newRoute(2, {5, 6});
            for (auto& route : solution) route.syncStats(data);

            const auto removed = opener.destroy(data, context, solution);
            EXPECT_FALSE(removed.empty());
            EXPECT_EQ(context.getAvailableSources<int>().size(), 2u);
        }
    }

    // Case 2: 3 satellites, maxVehiclesPerSource=2, minNbRoutes=5 -> needs all 3 open.
    {
        auto data = threeSatTestData(/*maxVehiclesPerSource=*/2, /*minNbRoutes=*/5);
        for (int trial = 0; trial < 20; ++trial) {
            SearchContext context(std::ranges::iota_view{1, 4}, 50);
            context.iterationsSinceGraceTrigger = 50;
            EchelonSolution<int> solution;
            solution.newRoute(1, {4, 5, 6});
            solution.newRoute(2, {7, 8, 9});
            for (auto& route : solution) route.syncStats(data);

            const auto removed = opener.destroy(data, context, solution);
            EXPECT_FALSE(removed.empty());
            EXPECT_EQ(context.getAvailableSources<int>().size(), 3u);
        }
    }
}
