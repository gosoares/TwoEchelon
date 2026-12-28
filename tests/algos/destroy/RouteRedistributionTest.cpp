#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <set>
#include <vector>

#include "algos/destroy/RouteRedistribution.h"
#include "algos/repair/GreedyInsertionWithBlinks.h"
#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/RNG.h"

/**
 * Two satellites on a line, 1 at x = 0 and 2 at x = 100, and eight customers with demand 1: 3..8 near satellite 1, ever
 * closer to satellite 2, and 9 and 10 next to satellite 2. A vehicle takes two customers.
 */
class RouteRedistributionTest : public ::testing::Test {
   protected:
    static EchelonData makeData(int nbVehicles) {
        const std::vector<double> x = {50, 0, 100, 1, 2, 3, 4, 5, 60, 99, 101};
        std::vector<std::vector<double>> distances(x.size(), std::vector<double>(x.size()));
        for (std::size_t i = 0; i < x.size(); ++i) {
            for (std::size_t j = 0; j < x.size(); ++j) distances[i][j] = std::abs(x[i] - x[j]);
        }
        std::vector<int> demands(x.size(), 1);
        demands[0] = demands[1] = demands[2] = 0;
        return EchelonData(
            2,
            8,
            nbVehicles,
            10,
            2,
            std::move(distances),
            std::move(demands),
            std::views::iota(1, 3),
            std::views::iota(3, 11),
            4
        );
    }

    /// Four routes with two customers each: three from satellite 1 and one from satellite 2.
    static EchelonSolution<int> makeSolution(const EchelonData& data) {
        EchelonSolution<int> solution;
        solution.newRoute(1, {3, 4});
        solution.newRoute(1, {5, 6});
        solution.newRoute(2, {9, 10});
        solution.newRoute(1, {7, 8});
        for (auto& route : solution) route.syncStats(data);
        return solution;
    }

    RNG rng{7};
    SearchContext context{std::ranges::iota_view{1, 3}, 50};
};

TEST_F(RouteRedistributionTest, DoesNothingWithProbabilityZeroOrOneSatellite) {
    const EchelonData data = makeData(20);
    auto solution = makeSolution(data);
    EXPECT_TRUE(RouteRedistribution(rng, 0.0).destroy(data, context, solution).empty());
    EXPECT_EQ(solution.size(), 4);

    solution.removeRoute(2);  // only satellite 1 is left
    EXPECT_TRUE(RouteRedistribution(rng, 1.0).destroy(data, context, solution).empty());
    EXPECT_EQ(solution.size(), 3);
    EXPECT_EQ(context.barredSatellite, -1);
}

TEST_F(RouteRedistributionTest, RemovesWholeRoutesOfOneSatelliteNearestToTheOther) {
    const EchelonData data = makeData(20);
    RouteRedistribution redistribution(rng, 1.0);
    std::set<std::size_t> removedFromFirst;  // numbers of routes removed from satellite 1

    for (int trial = 0; trial < 200; ++trial) {
        auto solution = makeSolution(data);
        context.barredSatellite = -1;
        const std::vector<int> removed = redistribution.destroy(data, context, solution);

        const std::size_t routes = 4 - solution.size();
        ASSERT_EQ(removed.size(), 2 * routes);
        if (context.barredSatellite == 2) {
            EXPECT_EQ(removed, (std::vector<int>{9, 10}));
            continue;
        }
        ASSERT_EQ(context.barredSatellite, 1);
        removedFromFirst.insert(routes);
        // Customer 8 is much closer to satellite 2 than the others, whatever the noise: its route always goes
        EXPECT_TRUE(std::ranges::contains(removed, 7) && std::ranges::contains(removed, 8));
        EXPECT_EQ(solution.nbFromSource(2), 1);
    }
    EXPECT_EQ(removedFromFirst, (std::set<std::size_t>{1, 2, 3}));
}

TEST_F(RouteRedistributionTest, RemovedCustomersDoNotReturnToTheBarredSatellite) {
    const EchelonData data = makeData(20);
    GreedyInsertionWithBlinks repair(rng, 0.02);
    auto solution = makeSolution(data);
    solution.removeRoute(0);  // customers 3 and 4, next to satellite 1
    context.barredSatellite = 1;

    repair.repair(solution, data, context, data.demands);
    std::vector<int> atSecond;
    for (const auto& route : solution) {
        if (route.source == 2) atSecond.insert(atSecond.end(), route.begin(), route.end());
    }
    std::ranges::sort(atSecond);
    EXPECT_EQ(atSecond, (std::vector<int>{3, 4, 9, 10}));
}

TEST_F(RouteRedistributionTest, CustomerReturnsWhenNoOtherSatelliteHasRoom) {
    const EchelonData data = makeData(4);  // the four routes use the whole fleet
    GreedyInsertionWithBlinks repair(rng, 0.0);
    auto solution = makeSolution(data);
    solution[0].pop_back();  // customer 4; the only route of satellite 2 is full
    solution[0].syncStats(data);
    context.barredSatellite = 1;

    repair.repair(solution, data, context, data.demands);
    ASSERT_EQ(solution.size(), 4);
    EXPECT_EQ(solution[0].source, 1);
    EXPECT_EQ(solution[0].size(), 2);
}
