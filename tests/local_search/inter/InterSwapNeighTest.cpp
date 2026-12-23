#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <ranges>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/inter/InterSwapNeigh.h"
#include "local_search/inter_moves/InterSwapMove.h"

namespace {

/** @brief Brute-force reference implementation matching naive InterSwapMove scanning. */
template <size_t B1, size_t B2, typename V>
CostViol referenceBestSwap(const EchelonData& data, const Route<V>& r1, const Route<V>& r2, bool& improved) {
    CostViol best = r1.costViol + r2.costViol;
    improved = false;
    for (size_t i = 0; i + B1 <= r1.size(); ++i) {
        for (size_t j = 0; j + B2 <= r2.size(); ++j) {
            InterSwapMove<B1, B2> move(i, j);
            const CostViol eval = move.evaluate(data, r1, r2);
            if (eval < best) {
                best = eval;
                improved = true;
            }
        }
    }
    return best;
}

EchelonData makeEuclideanData(std::mt19937& rng, int nbSources, int nbCustomers, int capacity) {
    const int n = 1 + nbSources + nbCustomers;
    std::uniform_real_distribution<double> coord(0.0, 100.0);
    std::uniform_int_distribution<int> demDist(1, 20);
    std::vector<double> xs(n, 0.0), ys(n, 0.0);
    std::vector<int> demands(n, 0);
    for (int i = 1; i < n; ++i) {
        xs[i] = coord(rng);
        ys[i] = coord(rng);
        if (i > nbSources) demands[i] = demDist(rng);
    }
    std::vector<std::vector<double>> dist(n, std::vector<double>(n, 0.0));
    for (int i = 1; i < n; ++i) {
        for (int j = 1; j < n; ++j) {
            dist[i][j] = std::hypot(xs[i] - xs[j], ys[i] - ys[j]);
        }
    }
    return EchelonData(
        nbSources,
        nbCustomers,
        10,
        10,
        capacity,
        std::move(dist),
        std::move(demands),
        std::views::iota(1, 1 + nbSources),
        std::views::iota(1 + nbSources, n),
        1,
        true
    );
}

template <size_t B1, size_t B2>
void verifyExactOnRandomEuclidean(uint32_t seed, int trials) {
    std::mt19937 rng(seed);
    for (int t = 0; t < trials; ++t) {
        const int cap = (t % 3 == 0) ? 35 : 80;  // Mix tight/infeasible and feasible capacities
        EchelonData data = makeEuclideanData(rng, 3, 24, cap);
        std::uniform_int_distribution<int> srcDist(1, 3);
        std::uniform_int_distribution<int> lenDist(1, 9);

        std::vector<int> pool(24);
        std::iota(pool.begin(), pool.end(), 4);
        std::shuffle(pool.begin(), pool.end(), rng);

        const int len1 = lenDist(rng);
        const int len2 = lenDist(rng);
        EchelonSolution<int> sol;
        sol.newRoute(srcDist(rng));
        sol.newRoute(srcDist(rng));
        for (int i = 0; i < len1; ++i) sol[0].push_back(pool[i]);
        for (int i = 0; i < len2; ++i) sol[1].push_back(pool[len1 + i]);
        sol[0].syncStats(data);
        sol[1].syncStats(data);

        bool refImproved = false;
        const CostViol refBest = referenceBestSwap<B1, B2>(data, sol[0], sol[1], refImproved);

        SearchContext ctx(data.sources, 0);
        InterSwapNeigh<B1, B2> neigh;
        const bool gotImproved = neigh.explore(data, ctx, sol, 0, 1);

        EXPECT_EQ(gotImproved, refImproved) << "trial=" << t << " B1=" << B1 << " B2=" << B2;
        const CostViol gotCost = sol[0].costViol + sol[1].costViol;
        EXPECT_EQ(gotCost.violation, refBest.violation) << "trial=" << t;
        EXPECT_NEAR(gotCost.cost, refBest.cost, 1e-6) << "trial=" << t;
    }
}

}  // namespace

TEST(InterSwapNeighTest, ExactMatchOnEuclideanInstances) {
    verifyExactOnRandomEuclidean<1, 1>(101, 120);
    verifyExactOnRandomEuclidean<1, 2>(102, 120);
    verifyExactOnRandomEuclidean<1, 3>(103, 120);
    verifyExactOnRandomEuclidean<2, 3>(104, 120);
    verifyExactOnRandomEuclidean<3, 3>(105, 120);
}

TEST(InterSwapNeighTest, ExactMatchOnFirstEchelonFeVertex) {
    std::mt19937 rng(202);
    EchelonData data = makeEuclideanData(rng, 1, 12, 60);
    SearchContext ctx(data.sources, 0);

    for (int t = 0; t < 80; ++t) {
        EchelonSolution<FeVertex> sol;
        sol.newRoute(1);
        sol.newRoute(1);
        std::uniform_int_distribution<int> qty(5, 25);
        for (int i = 0; i < 5; ++i) sol[0].push_back(FeVertex{2 + i, qty(rng)});
        for (int i = 0; i < 5; ++i) sol[1].push_back(FeVertex{7 + i, qty(rng)});
        sol[0].syncStats(data);
        sol[1].syncStats(data);

        bool refImproved = false;
        const CostViol refBest = referenceBestSwap<2, 3>(data, sol[0], sol[1], refImproved);
        const bool gotImproved = InterSwapNeigh<2, 3>().explore(data, ctx, sol, 0, 1);
        EXPECT_EQ(gotImproved, refImproved) << "trial=" << t;
        const CostViol gotCost = sol[0].costViol + sol[1].costViol;
        EXPECT_EQ(gotCost.violation, refBest.violation);
        EXPECT_NEAR(gotCost.cost, refBest.cost, 1e-6);
    }
}

TEST(InterSwapNeighTest, SafeFallbackOnNonMetricDistances) {
    // Construct a matrix that strongly violates the triangle inequality:
    // Sources 1 and 2 are 1000 apart, routes cost 20 each (so 4*d(s1,s2) >> 3*(c1+c2)),
    // yet cross-route edges between customers 3 and 4 have cost 0.1 so swapping them improves strongly.
    const int n = 6;  // 0 unused, 1..2 sources, 3..5 customers
    std::vector<std::vector<double>> dist(n, std::vector<double>(n, 10.0));
    for (int i = 0; i < n; ++i) dist[i][i] = 0.0;
    dist[1][2] = dist[2][1] = 1000.0;
    // Route 0: 1 -> 3 -> 1 (cost 20). Route 1: 2 -> 4 -> 5 -> 2 (cost 30).
    // Swapping 3 and 4 uses edges 1->4, 4->1, 2->3, 3->5 (set them cheap = 0.5).
    dist[1][4] = dist[4][1] = 0.5;
    dist[2][3] = dist[3][5] = 0.5;
    std::vector<int> demands = {0, 0, 0, 5, 5, 5};

    // metricDistances defaults to false: geometric bounds must stay disabled.
    EchelonData data(
        2, 3, 4, 4, 20, std::move(dist), std::move(demands), std::views::iota(1, 3), std::views::iota(3, 6)
    );
    ASSERT_FALSE(data.metricDistances);

    EchelonSolution<int> sol;
    sol.newRoute(1);
    sol.newRoute(2);
    sol[0].push_back(3);
    sol[1].push_back(4);
    sol[1].push_back(5);
    sol[0].syncStats(data);
    sol[1].syncStats(data);

    bool refImproved = false;
    const CostViol refBest = referenceBestSwap<1, 1>(data, sol[0], sol[1], refImproved);
    ASSERT_TRUE(refImproved);

    SearchContext ctx(data.sources, 0);
    const bool gotImproved = InterSwapNeigh<1, 1>().explore(data, ctx, sol, 0, 1);
    EXPECT_TRUE(gotImproved);
    EXPECT_NEAR((sol[0].costViol + sol[1].costViol).cost, refBest.cost, 1e-6);
}

TEST(InterSwapNeighTest, HeapFallbackBeyondStackBlocks) {
    // Exercise routes longer than STACK_BLOCKS (64) to verify heap buffer path under ASan.
    std::mt19937 rng(303);
    const int nbCust = 140;
    EchelonData data = makeEuclideanData(rng, 2, nbCust, 5000);
    EchelonSolution<int> sol;
    sol.newRoute(1);
    sol.newRoute(2);
    for (int c = 3; c < 3 + 70; ++c) sol[0].push_back(c);
    for (int c = 3 + 70; c < 3 + 140; ++c) sol[1].push_back(c);
    sol[0].syncStats(data);
    sol[1].syncStats(data);

    bool refImproved = false;
    const CostViol refBest = referenceBestSwap<2, 3>(data, sol[0], sol[1], refImproved);
    SearchContext ctx(data.sources, 0);
    const bool gotImproved = InterSwapNeigh<2, 3>().explore(data, ctx, sol, 0, 1);
    EXPECT_EQ(gotImproved, refImproved);
    EXPECT_NEAR((sol[0].costViol + sol[1].costViol).cost, refBest.cost, 1e-6);
}
