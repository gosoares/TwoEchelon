#include <gtest/gtest.h>

#include <cmath>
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
