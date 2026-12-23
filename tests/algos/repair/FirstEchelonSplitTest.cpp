#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>

#include "algos/repair/FirstEchelonSplit.h"

namespace {

/** First echelon: depot 0 and satellites 1..n at the given points. */
EchelonData makeData(const std::vector<std::pair<double, double>>& points, int capacity, int vehicles) {
    const int n = static_cast<int>(points.size());
    std::vector<std::vector<double>> distances(n, std::vector<double>(n, 0));
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            distances[i][j] = std::hypot(points[i].first - points[j].first, points[i].second - points[j].second);
        }
    }
    return EchelonData(
        1, n - 1, vehicles, vehicles, capacity, distances, std::vector<int>(n, 0), std::views::iota(0, 1),
        std::views::iota(1, n)
    );
}

double cost(const EchelonData& data, const FirstEchelonSplit::Plan& plan) {
    double total = 0;
    for (const auto& route : plan) {
        int previous = 0;
        for (const auto& stop : route) {
            total += data.distance(previous, stop.id);
            previous = stop.id;
        }
        total += data.distance(previous, 0);
    }
    return total;
}

void expectValid(const EchelonData& data, const std::vector<int>& demands, const FirstEchelonSplit::Plan& plan) {
    EXPECT_LE(static_cast<int>(plan.size()), data.nbVehicles);
    std::vector<int> delivered(demands.size(), 0);
    for (const auto& route : plan) {
        int load = 0;
        for (const auto& stop : route) {
            EXPECT_GT(stop.demand, 0);
            delivered[stop.id] += stop.demand;
            load += stop.demand;
        }
        EXPECT_LE(load, data.vehicleCapacity);
    }
    for (int satellite : data.destinations) EXPECT_EQ(delivered[satellite], demands[satellite]);
}

/**
 * Cheapest cost over all visiting orders when a route may start and stop after any single unit of
 * demand, with at most `data.nbVehicles` routes. Exhaustive, for small cases only.
 */
double exhaustiveCost(const EchelonData& data, const std::vector<int>& demands) {
    const double inf = std::numeric_limits<double>::max();
    std::vector<int> order(demands.size() - 1);
    std::iota(order.begin(), order.end(), 1);
    double cheapest = inf;
    do {
        std::vector<int> units;  // satellite of each unit of demand along the order
        for (int satellite : order) units.insert(units.end(), demands[satellite], satellite);
        const size_t n = units.size();

        std::vector<double> best(n + 1, inf);  // cheapest way to deliver the first units with the routes so far
        best[0] = 0;
        for (int route = 0; route < data.nbVehicles; ++route) {
            std::vector<double> next = best;
            for (size_t from = 0; from < n; ++from) {
                if (best[from] == inf) continue;
                double length = data.distance(0, units[from]);
                const size_t last = std::min(n, from + data.vehicleCapacity);
                for (size_t to = from + 1; to <= last; ++to) {
                    if (to > from + 1) length += data.distance(units[to - 2], units[to - 1]);
                    next[to] = std::min(next[to], best[from] + length + data.distance(units[to - 1], 0));
                }
            }
            best = std::move(next);
        }
        cheapest = std::min(cheapest, best[n]);
    } while (std::next_permutation(order.begin(), order.end()));
    return cheapest;
}

}  // namespace

TEST(FirstEchelonSplit, NoDemandGivesNoRoutes) {
    const auto data = makeData({{0, 0}, {1, 0}, {2, 0}}, 10, 3);
    FirstEchelonSplit split;
    EXPECT_TRUE(split.solve(data, {0, 0, 0}).empty());
}

TEST(FirstEchelonSplit, CountsThePlansAnsweredFromTheMemo) {
    const auto data = makeData({{0, 0}, {1, 0}, {2, 0}}, 10, 3);
    FirstEchelonSplit split;
    split.solve(data, {0, 4, 4});
    split.solve(data, {0, 4, 5});
    split.solve(data, {0, 4, 4});
    EXPECT_EQ(split.statistics().lookups, 3);
    EXPECT_EQ(split.statistics().hits, 1);
}

TEST(FirstEchelonSplit, SplitsADeliveryWhenTheFleetRequiresIt) {
    // 18 units in two vehicles of 9 is only possible by splitting one satellite of demand 6
    const auto data = makeData({{0, 0}, {10, 0}, {10, 1}, {10, 2}}, 9, 2);
    const std::vector<int> demands{0, 6, 6, 6};
    FirstEchelonSplit split;
    const auto& plan = split.solve(data, demands);
    EXPECT_EQ(plan.size(), 2);
    expectValid(data, demands, plan);
}

TEST(FirstEchelonSplit, ServesDemandAboveTheVehicleCapacity) {
    const auto data = makeData({{0, 0}, {5, 0}, {0, 5}}, 10, 4);
    const std::vector<int> demands{0, 25, 5};
    FirstEchelonSplit split;
    const auto& plan = split.solve(data, demands);
    expectValid(data, demands, plan);
    // two full round trips to satellite 1 (10 each), then one vehicle takes both remainders: 10 + sqrt(50)
    EXPECT_NEAR(cost(data, plan), 30.0 + std::sqrt(50.0), 1e-9);
}

TEST(FirstEchelonSplit, JoinsSatellitesOnTheSameWay) {
    const auto data = makeData({{0, 0}, {5, 0}, {10, 0}}, 10, 2);
    const std::vector<int> demands{0, 4, 4};
    FirstEchelonSplit split;
    const auto& plan = split.solve(data, demands);
    expectValid(data, demands, plan);
    EXPECT_EQ(plan.size(), 1);
    EXPECT_NEAR(cost(data, plan), 20.0, 1e-9);
}

TEST(FirstEchelonSplit, StaysValidOnRandomInstancesAndNeverCostsMoreThanSeparateTrips) {
    std::mt19937 gen(7);
    std::uniform_real_distribution<double> coordinate(0, 100);
    FirstEchelonSplit split;
    for (int trial = 0; trial < 200; ++trial) {
        const int satellites = 2 + trial % 11;  // covers enumeration and local search
        std::vector<std::pair<double, double>> points;
        for (int i = 0; i <= satellites; ++i) points.emplace_back(coordinate(gen), coordinate(gen));
        std::vector<int> demands(satellites + 1, 0);
        int total = 0;
        for (int i = 1; i <= satellites; ++i) total += demands[i] = static_cast<int>(gen() % 40);
        const int capacity = 25;
        const auto data = makeData(points, capacity, (total + capacity - 1) / capacity + trial % 3);
        const auto& plan = split.solve(data, demands);
        expectValid(data, demands, plan);

        int trips = 0;
        double separate = 0;
        for (int i = 1; i <= satellites; ++i) {
            const int needed = (demands[i] + capacity - 1) / capacity;
            trips += needed;
            separate += needed * 2 * data.distance(0, i);
        }
        if (trips <= data.nbVehicles) EXPECT_LE(cost(data, plan), separate + 1e-6);
    }
}

TEST(FirstEchelonSplit, MatchesTheExhaustiveOptimumWithLooseAndTightFleets) {
    std::mt19937 gen(11);
    std::uniform_real_distribution<double> coordinate(0, 100);
    FirstEchelonSplit split;
    int bindingFleets = 0;
    for (int trial = 0; trial < 200; ++trial) {
        const int satellites = 2 + trial % 4;  // few enough for all visiting orders to be enumerated
        std::vector<std::pair<double, double>> points;
        for (int i = 0; i <= satellites; ++i) points.emplace_back(coordinate(gen), coordinate(gen));
        std::vector<int> demands(satellites + 1, 0);
        for (int i = 1; i <= satellites; ++i) demands[i] = 1 + static_cast<int>(gen() % 11);
        const int total = std::accumulate(demands.begin(), demands.end(), 0);
        const int capacity = 7;
        const int fewest = (total + capacity - 1) / capacity;

        const auto tight = makeData(points, capacity, fewest);
        const auto tightPlan = split.solve(tight, demands);
        expectValid(tight, demands, tightPlan);
        EXPECT_NEAR(cost(tight, tightPlan), exhaustiveCost(tight, demands), 1e-6);

        const auto loose = makeData(points, capacity, 2 * fewest);
        const auto loosePlan = split.solve(loose, demands);
        expectValid(loose, demands, loosePlan);
        EXPECT_NEAR(cost(loose, loosePlan), exhaustiveCost(loose, demands), 1e-6);

        if (cost(loose, loosePlan) < cost(tight, tightPlan) - 1e-6) ++bindingFleets;
    }
    EXPECT_GT(bindingFleets, 0);  // the fleet limit must have mattered in some trials
}

TEST(FirstEchelonSplit, HandlesExactCapacityMultiplesAndCollinearSatellites) {
    // Collinear satellites with demands equal to multiples of capacity force exact boundary ties
    const auto data = makeData({{0, 0}, {5, 0}, {10, 0}, {-5, 0}, {-10, 0}}, 10, 8);
    const std::vector<int> demands{0, 10, 10, 20, 10};
    FirstEchelonSplit split;
    const auto& plan = split.solve(data, demands);
    expectValid(data, demands, plan);
    EXPECT_NEAR(cost(data, plan), exhaustiveCost(data, demands), 1e-6);
}

TEST(FirstEchelonSplit, SubsetDpMatchesExhaustiveOptimumAtSevenSatellites) {
    std::mt19937 gen(23);
    std::uniform_real_distribution<double> coordinate(0, 100);
    FirstEchelonSplit split;
    for (int trial = 0; trial < 8; ++trial) {
        const int satellites = 7;  // inside MAX_SUBSET_DP, exercises both unconstrained and tight-fleet DP
        std::vector<std::pair<double, double>> points;
        for (int i = 0; i <= satellites; ++i) points.emplace_back(coordinate(gen), coordinate(gen));
        std::vector<int> demands(satellites + 1, 0);
        for (int i = 1; i <= satellites; ++i) demands[i] = 1 + static_cast<int>(gen() % 9);
        const int total = std::accumulate(demands.begin(), demands.end(), 0);
        const int capacity = 11;
        const int fewest = (total + capacity - 1) / capacity;

        const auto tight = makeData(points, capacity, fewest);
        const auto tightPlan = split.solve(tight, demands);
        expectValid(tight, demands, tightPlan);
        EXPECT_NEAR(cost(tight, tightPlan), exhaustiveCost(tight, demands), 1e-6);

        const auto loose = makeData(points, capacity, 2 * fewest);
        const auto loosePlan = split.solve(loose, demands);
        expectValid(loose, demands, loosePlan);
        EXPECT_NEAR(cost(loose, loosePlan), exhaustiveCost(loose, demands), 1e-6);
    }

    // Deterministic binding-fleet 7-satellite geometry: 4 outer satellites at 90 degrees (demand 6
    // each) plus 3 near-depot satellites (demand 1 each), capacity 9 (total 27 -> fewest = 3).
    // With 4 vehicles each outer satellite takes a single round trip (~80); with 3 vehicles at
    // least one outer satellite must be split across two routes (~88.8).
    const std::vector<std::pair<double, double>> compass = {
        {0, 0}, {10, 0}, {0, 10}, {-10, 0}, {0, -10}, {0.5, 0}, {0, 0.5}, {-0.5, 0}
    };
    const std::vector<int> compassDemands = {0, 6, 6, 6, 6, 1, 1, 1};
    const auto tightCompass = makeData(compass, 9, 3);
    const auto looseCompass = makeData(compass, 9, 4);
    const auto tightPlan = split.solve(tightCompass, compassDemands);
    const auto loosePlan = split.solve(looseCompass, compassDemands);
    expectValid(tightCompass, compassDemands, tightPlan);
    expectValid(looseCompass, compassDemands, loosePlan);
    EXPECT_NEAR(cost(tightCompass, tightPlan), exhaustiveCost(tightCompass, compassDemands), 1e-6);
    EXPECT_NEAR(cost(looseCompass, loosePlan), exhaustiveCost(looseCompass, compassDemands), 1e-6);
    EXPECT_LT(cost(looseCompass, loosePlan), cost(tightCompass, tightPlan) - 1e-6);
}

TEST(FirstEchelonSplit, CutoffBoundaryAtElevenAndTwelveSatellitesWithBindingFleets) {
    std::mt19937 gen(41);
    std::uniform_real_distribution<double> coordinate(0, 100);
    FirstEchelonSplit split;
    for (const int satellites : {11, 12}) {
        for (int trial = 0; trial < 15; ++trial) {
            std::vector<std::pair<double, double>> points;
            for (int i = 0; i <= satellites; ++i) points.emplace_back(coordinate(gen), coordinate(gen));
            std::vector<int> demands(satellites + 1, 0);
            int total = 0;
            // Include multi-truck satellite demands (> capacity) to stress extra-route indexing.
            for (int i = 1; i <= satellites; ++i) total += demands[i] = 1 + static_cast<int>(gen() % 45);
            const int capacity = 15;
            const int fewest = (total + capacity - 1) / capacity;

            const auto tight = makeData(points, capacity, fewest);
            const auto tightPlan = split.solve(tight, demands);
            expectValid(tight, demands, tightPlan);

            const auto slack = makeData(points, capacity, fewest + 1);
            const auto slackPlan = split.solve(slack, demands);
            expectValid(slack, demands, slackPlan);

            const auto loose = makeData(points, capacity, 2 * fewest);
            const auto loosePlan = split.solve(loose, demands);
            expectValid(loose, demands, loosePlan);

            // For m <= MAX_SUBSET_DP (11), the DP is exact over split giant tours so loosening
            // the fleet can never increase optimal cost.
            if (satellites <= FirstEchelonSplit::MAX_SUBSET_DP) {
                EXPECT_LE(cost(slack, slackPlan), cost(tight, tightPlan) + 1e-6);
                EXPECT_LE(cost(loose, loosePlan), cost(slack, slackPlan) + 1e-6);
            }
        }
    }
}

TEST(FirstEchelonSplit, LargeOrderSearchRespectsConstraintsAndRemainsPure) {
    std::mt19937 gen(37);
    std::uniform_real_distribution<double> coordinate(0, 100);
    FirstEchelonSplit reused;
    for (int trial = 0; trial < 40; ++trial) {
        const int satellites = 12 + trial % 4;  // 12..15 satellites: exercises order search above MAX_SUBSET_DP
        std::vector<std::pair<double, double>> points;
        for (int i = 0; i <= satellites; ++i) points.emplace_back(coordinate(gen), coordinate(gen));
        std::vector<int> demands(satellites + 1, 0);
        int total = 0;
        for (int i = 1; i <= satellites; ++i) total += demands[i] = 1 + static_cast<int>(gen() % 35);
        const int capacity = 25;
        const int fewest = (total + capacity - 1) / capacity;
        const auto data = makeData(points, capacity, fewest + trial % 3);

        const auto reusedPlan = reused.solve(data, demands);
        expectValid(data, demands, reusedPlan);

        // Fresh solver must produce the exact same plan (pure function of demands)
        FirstEchelonSplit fresh;
        const auto freshPlan = fresh.solve(data, demands);
        EXPECT_EQ(reusedPlan, freshPlan);

        int trips = 0;
        double separate = 0;
        for (int i = 1; i <= satellites; ++i) {
            const int needed = (demands[i] + capacity - 1) / capacity;
            trips += needed;
            separate += needed * 2 * data.distance(0, i);
        }
        if (trips <= data.nbVehicles) EXPECT_LE(cost(data, reusedPlan), separate + 1e-6);
    }
}
