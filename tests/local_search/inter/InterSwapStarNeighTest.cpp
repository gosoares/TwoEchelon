#include <gtest/gtest.h>

#include <functional>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/inter/InterSwapStarNeigh.h"

namespace {
// 1 satellite (id 1), customers 3..7, demands 10 unless stated, capacity 100.
// The matrix is filled by each test before the data is constructed.
EchelonData swapStarData(const std::function<void(std::vector<std::vector<double>>&)>& fill, int capacity = 100) {
    std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
    for (int i = 0; i < 8; ++i) dist[i][i] = 0.0;
    fill(dist);
    return EchelonData(
        1, 5, 4, 4, capacity, dist, std::vector<int>(8, 10), std::views::iota(1, 2), std::views::iota(3, 8)
    );
}
double totalCost(const EchelonSolution<int>& sol) {
    double total = 0.0;
    for (const auto& route : sol) total += route.costViol.cost;
    return total;
}
}  // namespace

// Exchanging u and v between the two routes improves, so the neighbourhood applies it.
TEST(InterSwapStarNeighTest, AppliesImprovingExchange) {
    const auto data = swapStarData([](auto& d) {
        // route 1: 1-3-4-1 (cost 42); route 2: 1-5-6-1 (cost 42)
        d[1][3] = d[3][1] = 20.0;
        d[3][4] = d[4][3] = 2.0;
        d[4][1] = d[1][4] = 20.0;
        d[1][5] = d[5][1] = 20.0;
        d[5][6] = d[6][5] = 2.0;
        d[6][1] = d[1][6] = 20.0;
        // exchanging 4 and 6: 1-3-6-1 and 1-5-4-1 both cost 41
        d[3][6] = d[6][3] = 1.0;
        d[5][4] = d[4][5] = 1.0;
    });

    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.push_back(4);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(5);
    r2.push_back(6);
    r2.syncStats(data);
    solution.syncStats();

    const double before = totalCost(solution.se);
    SearchContext context(std::views::iota(1, 2), 50);
    InterSwapStarNeigh neigh;
    EXPECT_TRUE(neigh.explore(data, context, solution.se, 0, 1));
    EXPECT_LT(totalCost(solution.se), before);
    // every customer is still routed exactly once
    std::vector<int> customers;
    for (const auto& route : solution.se)
        for (int c : route) customers.push_back(c);
    ASSERT_EQ(customers.size(), 4u);
}

// With no improving compound move the pair reports no improvement and stays put.
TEST(InterSwapStarNeighTest, NoImprovementMeansNoMove) {
    const auto data = swapStarData([](auto& d) {
        d[1][3] = d[3][1] = 1.0;
        d[3][4] = d[4][3] = 1.0;
        d[4][1] = d[1][4] = 1.0;
        d[1][5] = d[5][1] = 1.0;
        d[5][6] = d[6][5] = 1.0;
        d[6][1] = d[1][6] = 1.0;
    });

    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.push_back(4);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(5);
    r2.push_back(6);
    r2.syncStats(data);
    solution.syncStats();

    SearchContext context(std::views::iota(1, 2), 50);
    InterSwapStarNeigh neigh;
    const double before = totalCost(solution.se);
    EXPECT_FALSE(neigh.explore(data, context, solution.se, 0, 1));
    EXPECT_DOUBLE_EQ(totalCost(solution.se), before);
}

// The compound move machinery is exercised on a feasible three-route solution:
// whatever is applied must keep every customer and lower the total cost.
TEST(InterSwapStarNeighTest, ThreeRouteMoveKeepsCustomersAndImproves) {
    const auto data = swapStarData([](auto& d) {
        d[1][3] = d[3][1] = 20.0;
        d[3][4] = d[4][3] = 2.0;
        d[4][1] = d[1][4] = 20.0;
        d[1][5] = d[5][1] = 20.0;
        d[5][6] = d[6][5] = 2.0;
        d[6][1] = d[1][6] = 20.0;
        d[1][7] = d[7][1] = 4.0;
        d[3][6] = d[6][3] = 1.0;
        d[5][4] = d[4][5] = 1.0;
        d[7][4] = d[4][7] = 1.0;
        d[7][5] = d[5][7] = 1.0;
    });

    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.push_back(4);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(5);
    r2.push_back(6);
    r2.syncStats(data);
    auto& r3 = solution.se.newRoute(1);
    r3.push_back(7);
    r3.syncStats(data);
    solution.syncStats();

    const double before = totalCost(solution.se);
    SearchContext context(std::views::iota(1, 2), 50);
    InterSwapStarNeigh neigh;
    EXPECT_TRUE(neigh.explore(data, context, solution.se, 0, 1));
    EXPECT_LT(totalCost(solution.se), before);

    std::vector<int> customers;
    for (const auto& route : solution.se)
        for (int c : route) customers.push_back(c);
    ASSERT_EQ(customers.size(), 5u);
    for (const auto& route : solution.se) EXPECT_LE(route.load(), 100);
}
