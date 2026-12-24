#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/inter/InterSwapStarNeigh.h"
#include "local_search/inter_moves/InterSwapMove.h"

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

// Reusing the same neighbourhood after a third route changes its customer sequence
// (keeping size, load and cost identical) must invalidate the cached third-route
// insertions and discover a newly improving cyclic exchange while (r1, r2) stay unchanged.
TEST(InterSwapStarNeighTest, RefreshCacheAfterThirdRouteChangeFindsCyclicMove) {
    // Satellite 1, customers 3..8, uniform demand 10, capacity 20.
    // Routes: r1 = [3, 4] (cost 35), r2 = [5, 6] (cost 35), r3 = [8] (cost 10).
    // Direct exchanges between r1 and r2 are worse because 3 and 6 are far apart.
    // Moving 4 into r2 in place of 6 saves cost on r1 + r2, and relocating 6 into r3
    // is expensive when r3 = [8] but cheap once r3 is replaced by [7].
    std::vector<std::vector<double>> dist(9, std::vector<double>(9, 100.0));
    for (int i = 0; i < 9; ++i) dist[i][i] = 0.0;

    dist[1][3] = dist[3][1] = 5.0;
    dist[3][4] = dist[4][3] = 15.0;
    dist[4][1] = dist[1][4] = 15.0;

    dist[1][5] = dist[5][1] = 5.0;
    dist[5][6] = dist[6][5] = 15.0;
    dist[6][1] = dist[1][6] = 15.0;

    dist[4][5] = dist[5][4] = 1.0;

    dist[1][7] = dist[7][1] = 5.0;
    dist[1][8] = dist[8][1] = 5.0;
    dist[6][7] = dist[7][6] = 1.0;

    const EchelonData data(
        1, 6, 4, 4, 20, dist, std::vector<int>(9, 10), std::views::iota(1, 2), std::views::iota(3, 9)
    );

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
    r3.push_back(8);
    r3.syncStats(data);
    solution.syncStats();

    SearchContext context(std::views::iota(1, 2), 50);
    InterSwapStarNeigh neigh;
    // First call caches direct failure for (r1, r2) and populates cached insertions into r3 = [8].
    EXPECT_FALSE(neigh.explore(data, context, solution.se, 0, 1));

    // Replace r3's customer without changing its size, load or cost; r1 and r2 stay unchanged.
    solution.se[2][0] = 7;
    solution.se[2].syncStats(data);
    solution.syncStats();

    const double before = totalCost(solution.se);
    ASSERT_TRUE(neigh.explore(data, context, solution.se, 0, 1));
    EXPECT_LT(totalCost(solution.se), before);
    for (const auto& route : solution.se) EXPECT_LE(route.load(), 20);
}

namespace {
// Random points in a square: depot 0, satellites 1..2, customers 3..14. Capacities are tight enough that some
// routes are overloaded.
EchelonData randomData(std::mt19937& gen, bool firstEchelon) {
    std::uniform_real_distribution<double> coordinate(0.0, 100.0);
    std::uniform_int_distribution<int> demand(1, 20);
    constexpr int N = 15;
    std::vector<double> x(N), y(N);
    std::vector<int> demands(N);
    for (int i = 0; i < N; ++i) {
        x[i] = coordinate(gen);
        y[i] = coordinate(gen);
        demands[i] = demand(gen);
    }
    std::vector<std::vector<double>> dist(N, std::vector<double>(N));
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) dist[i][j] = std::hypot(x[i] - x[j], y[i] - y[j]);

    if (firstEchelon) {
        return EchelonData(1, 14, 4, 4, 55, dist, demands, std::views::iota(0, 1), std::views::iota(1, 15));
    }
    return EchelonData(2, 12, 4, 4, 55, dist, demands, std::views::iota(1, 3), std::views::iota(3, 15));
}

// Tries every in-place exchange of B1 consecutive vertices of r1 with B2 of r2 and tells whether one improves.
template <size_t B1, size_t B2, typename V>
bool anySwapImproves(const EchelonData& data, const Route<V>& r1, const Route<V>& r2) {
    for (size_t i = 0; i + B1 <= r1.size(); ++i) {
        for (size_t j = 0; j + B2 <= r2.size(); ++j) {
            InterSwapMove<B1, B2> move(i, j);
            if (move.evaluate(data, r1, r2) < r1.costViol + r2.costViol) return true;
        }
    }
    return false;
}
}  // namespace

// The descent has no plain swap neighborhood. Where SWAP* finds nothing, no short in-place swap may improve either:
// 1-1, 1-2 and 2-2 swaps on customer routes, 1-1 swaps on supply routes.
TEST(InterSwapStarNeighTest, CoversTheShortSwaps) {
    std::mt19937 gen(7);
    int customerOptima = 0, supplyOptima = 0;

    for (int trial = 0; trial < 3000; ++trial) {
        const bool firstEchelon = trial % 2 == 0;
        const EchelonData data = randomData(gen, firstEchelon);
        const SearchContext context(data.sources, 50);
        const InterSwapStarNeigh swapStar;
        std::vector<int> ids(data.destinations.begin(), data.destinations.end());
        std::shuffle(ids.begin(), ids.end(), gen);
        const int sizeA = 1 + static_cast<int>(gen() % 6), sizeB = 1 + static_cast<int>(gen() % 6);

        if (firstEchelon) {
            EchelonSolution<FeVertex> sol;
            auto& a = sol.newRoute(0);
            for (int i = 0; i < sizeA; ++i) a.push_back(FeVertex{ids[i], data.demands[ids[i]]});
            a.syncStats(data);
            auto& b = sol.newRoute(0);
            // Split deliveries: the second route may visit satellites of the first one again
            for (int i = 0; i < sizeB; ++i) b.push_back(FeVertex{ids[i + sizeA / 2], 1 + static_cast<int>(gen() % 20)});
            b.syncStats(data);

            while (swapStar.explore(data, context, sol, 0, 1)) {
            }
            ++supplyOptima;
            EXPECT_FALSE((anySwapImproves<1, 1>(data, sol[0], sol[1]))) << "trial " << trial;
        } else {
            EchelonSolution<int> sol;
            auto& a = sol.newRoute(1);
            for (int i = 0; i < sizeA; ++i) a.push_back(ids[i]);
            a.syncStats(data);
            auto& b = sol.newRoute(2);
            for (int i = 0; i < sizeB; ++i) b.push_back(ids[sizeA + i]);
            b.syncStats(data);

            while (swapStar.explore(data, context, sol, 0, 1)) {
            }
            ++customerOptima;
            EXPECT_FALSE((anySwapImproves<1, 1>(data, sol[0], sol[1]))) << "trial " << trial;
            EXPECT_FALSE((anySwapImproves<1, 2>(data, sol[0], sol[1]))) << "trial " << trial;
            EXPECT_FALSE((anySwapImproves<1, 2>(data, sol[1], sol[0]))) << "trial " << trial;
            EXPECT_FALSE((anySwapImproves<2, 2>(data, sol[0], sol[1]))) << "trial " << trial;
        }
    }
    EXPECT_EQ(customerOptima, 1500);
    EXPECT_EQ(supplyOptima, 1500);
}

namespace {
EchelonData randomEuclideanData(std::mt19937& gen, bool firstEchelon, bool markMetric, int capacity = 55) {
    std::uniform_real_distribution<double> coordinate(0.0, 100.0);
    std::uniform_int_distribution<int> demand(1, 20);
    constexpr int N = 15;
    std::vector<double> x(N), y(N);
    std::vector<int> demands(N);
    for (int i = 0; i < N; ++i) {
        x[i] = coordinate(gen);
        y[i] = coordinate(gen);
        demands[i] = demand(gen);
    }
    std::vector<std::vector<double>> dist(N, std::vector<double>(N));
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) dist[i][j] = std::hypot(x[i] - x[j], y[i] - y[j]);

    if (firstEchelon) {
        return EchelonData(
            1, 14, 4, 4, capacity, dist, demands, std::views::iota(0, 1), std::views::iota(1, 15), 0, markMetric
        );
    }
    return EchelonData(
        2, 12, 4, 4, capacity, dist, demands, std::views::iota(1, 3), std::views::iota(3, 15), 0, markMetric
    );
}
}  // namespace

// On Euclidean inputs, the metric floor-pruned fast path (metricDistances = true) must match the
// unpruned fallback (metricDistances = false) on both first-echelon and multi-route second-echelon
// solutions (covering swapStar, blockSwap, cyclic, three-route, and capacity-blocked moves).
TEST(InterSwapStarNeighTest, MetricFastPathMatchesUnprunedReference) {
    std::mt19937 gen(42);
    int seImproved = 0, feImproved = 0;

    for (int trial = 0; trial < 400; ++trial) {
        const bool firstEchelon = trial % 4 == 0;
        std::mt19937 genCopy = gen;
        const EchelonData metricData = randomEuclideanData(gen, firstEchelon, true, 50);
        const EchelonData refData = randomEuclideanData(genCopy, firstEchelon, false, 50);
        const SearchContext context(metricData.sources, 50);
        const InterSwapStarNeigh fastNeigh;
        const InterSwapStarNeigh refNeigh;

        std::vector<int> ids(metricData.destinations.begin(), metricData.destinations.end());
        std::shuffle(ids.begin(), ids.end(), gen);

        if (firstEchelon) {
            EchelonSolution<FeVertex> fastSol, refSol;
            auto fillFe = [&](EchelonSolution<FeVertex>& sol, const EchelonData& d) {
                auto& a = sol.newRoute(0);
                for (int i = 0; i < 4; ++i) a.push_back(FeVertex{ids[i], d.demands[ids[i]]});
                a.syncStats(d);
                auto& b = sol.newRoute(0);
                for (int i = 4; i < 8; ++i) b.push_back(FeVertex{ids[i], d.demands[ids[i]]});
                b.syncStats(d);
            };
            fillFe(fastSol, metricData);
            fillFe(refSol, refData);

            const bool fRes = fastNeigh.explore(metricData, context, fastSol, 0, 1);
            const bool rRes = refNeigh.explore(refData, context, refSol, 0, 1);
            ASSERT_EQ(fRes, rRes) << "FE trial " << trial;
            if (fRes) ++feImproved;
            for (size_t r = 0; r < fastSol.size(); ++r) {
                EXPECT_NEAR(fastSol[r].costViol.cost, refSol[r].costViol.cost, 1e-9) << "FE trial " << trial;
                EXPECT_EQ(fastSol[r].costViol.violation, refSol[r].costViol.violation) << "FE trial " << trial;
                ASSERT_EQ(fastSol[r].size(), refSol[r].size());
                for (size_t k = 0; k < fastSol[r].size(); ++k) {
                    EXPECT_EQ(fastSol[r][k].id, refSol[r][k].id);
                }
            }
        } else {
            // Partition all 12 customers across 3 routes so compound moves (cycles + blocked) are active.
            EchelonSolution<int> fastSol, refSol;
            auto fillSe = [&](EchelonSolution<int>& sol, const EchelonData& d) {
                const int cuts[4] = {0, 4, 8, 12};
                for (int r = 0; r < 3; ++r) {
                    auto& rt = sol.newRoute(1 + (r % 2));
                    for (int i = cuts[r]; i < cuts[r + 1]; ++i) rt.push_back(ids[i]);
                    rt.syncStats(d);
                }
            };
            fillSe(fastSol, metricData);
            fillSe(refSol, refData);

            const bool fRes = fastNeigh.explore(metricData, context, fastSol, 0, 1);
            const bool rRes = refNeigh.explore(refData, context, refSol, 0, 1);
            ASSERT_EQ(fRes, rRes) << "SE trial " << trial;
            if (fRes) ++seImproved;
            for (size_t r = 0; r < fastSol.size(); ++r) {
                EXPECT_NEAR(fastSol[r].costViol.cost, refSol[r].costViol.cost, 1e-9) << "SE trial " << trial;
                EXPECT_EQ(fastSol[r].costViol.violation, refSol[r].costViol.violation) << "SE trial " << trial;
                ASSERT_EQ(fastSol[r].size(), refSol[r].size());
                for (size_t k = 0; k < fastSol[r].size(); ++k) {
                    EXPECT_EQ(fastSol[r][k], refSol[r][k]);
                }
            }
        }
    }
    EXPECT_GT(seImproved, 50);
    EXPECT_GT(feImproved, 10);
}

// Non-metric regression: when triangle inequality is violated, setting metricDistances = false
// must take the safe unpruned path and still discover an improving exchange that metric anchor
// floors would reject.
TEST(InterSwapStarNeighTest, NonMetricFallbackFindsImprovingExchangeWhenTriangleInequalityFails) {
    // 1 satellite (1), 6 customers (3..8), 2 routes of 3 customers: r1=[3,4,5], r2=[6,7,8].
    // Construct large source distances to anchors so d(1, x) + d(x, anchor) + d(anchor, 1) >> len,
    // while swapping 4 and 7 creates two cheap shortcut arcs (violating triangle inequality).
    std::vector<std::vector<double>> dist(9, std::vector<double>(9, 50.0));
    for (int i = 0; i < 9; ++i) dist[i][i] = 0.0;

    // Initial routes: 1-3-4-5-1 (cost 40), 1-6-7-8-1 (cost 40).
    dist[1][3] = dist[3][1] = 10.0;
    dist[3][4] = dist[4][3] = 10.0;
    dist[4][5] = dist[5][4] = 10.0;
    dist[5][1] = dist[1][5] = 10.0;

    dist[1][6] = dist[6][1] = 10.0;
    dist[6][7] = dist[7][6] = 10.0;
    dist[7][8] = dist[8][7] = 10.0;
    dist[8][1] = dist[1][8] = 10.0;

    // Make anchor distances huge (violating triangle inequality: d(1,4) = 100 > d(1,3)+d(3,4) = 20).
    dist[1][4] = dist[4][1] = 100.0;
    dist[1][7] = dist[7][1] = 100.0;

    // Swapping 4 and 7 gives 1-3-7-5-1 (cost 22) and 1-6-4-8-1 (cost 22): massive improvement (-36).
    dist[3][7] = dist[7][3] = 1.0;
    dist[7][5] = dist[5][7] = 1.0;
    dist[6][4] = dist[4][6] = 1.0;
    dist[4][8] = dist[8][4] = 1.0;

    const EchelonData nonMetric(
        1, 6, 4, 4, 100, dist, std::vector<int>(9, 10), std::views::iota(1, 2), std::views::iota(3, 9), 0, false
    );

    EchelonSolution<int> sol;
    auto& r1 = sol.newRoute(1);
    r1.push_back(3);
    r1.push_back(4);
    r1.push_back(5);
    r1.syncStats(nonMetric);
    auto& r2 = sol.newRoute(1);
    r2.push_back(6);
    r2.push_back(7);
    r2.push_back(8);
    r2.syncStats(nonMetric);

    const double before = totalCost(sol);
    const SearchContext context(nonMetric.sources, 50);
    const InterSwapStarNeigh neigh;
    ASSERT_TRUE(neigh.explore(nonMetric, context, sol, 0, 1));
    EXPECT_LT(totalCost(sol), before - 30.0);
}

// Interleaving two independent solutions through one shared InterSwapStarNeigh instance must
// produce bit-for-bit identical outcomes to running each solution on its own dedicated instance
// (verifies stale location hints self-validate with zero cross-context leakage).
TEST(InterSwapStarNeighTest, InterleavedSolutionsMatchDedicatedInstances) {
    std::mt19937 gen(123);
    const EchelonData data = randomEuclideanData(gen, false, true, 50);
    const SearchContext context(data.sources, 50);

    auto makeSol = [&](std::mt19937& rng) {
        std::vector<int> ids(data.destinations.begin(), data.destinations.end());
        std::shuffle(ids.begin(), ids.end(), rng);
        EchelonSolution<int> sol;
        for (int r = 0; r < 3; ++r) {
            auto& rt = sol.newRoute(1 + (r % 2));
            for (int i = r * 4; i < (r + 1) * 4; ++i) rt.push_back(ids[i]);
            rt.syncStats(data);
        }
        return sol;
    };

    EchelonSolution<int> sharedA = makeSol(gen);
    EchelonSolution<int> sharedB = makeSol(gen);
    EchelonSolution<int> isolatedA = sharedA;
    EchelonSolution<int> isolatedB = sharedB;

    const InterSwapStarNeigh sharedNeigh;
    const InterSwapStarNeigh neighA;
    const InterSwapStarNeigh neighB;

    for (int step = 0; step < 30; ++step) {
        const size_t r1 = static_cast<size_t>(step % 3);
        const size_t r2 = static_cast<size_t>((step + 1) % 3);
        const bool sA = sharedNeigh.explore(data, context, sharedA, r1, r2);
        const bool iA = neighA.explore(data, context, isolatedA, r1, r2);
        ASSERT_EQ(sA, iA) << "A step " << step;

        const bool sB = sharedNeigh.explore(data, context, sharedB, r1, r2);
        const bool iB = neighB.explore(data, context, isolatedB, r1, r2);
        ASSERT_EQ(sB, iB) << "B step " << step;
    }

    EXPECT_DOUBLE_EQ(totalCost(sharedA), totalCost(isolatedA));
    EXPECT_DOUBLE_EQ(totalCost(sharedB), totalCost(isolatedB));
}

namespace {
// 1 satellite (id 1), customers 3..7. Diagonal zero, unlisted pairs 1000.
EchelonData chainTestData() {
    std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
    for (int i = 0; i < 8; ++i) dist[i][i] = 0.0;
    dist[1][3] = dist[3][1] = 5.0;  // satellite -> u
    dist[1][4] = dist[4][1] = 4.0;
    dist[4][5] = dist[5][4] = 4.0;
    dist[1][5] = dist[5][1] = 4.0;
    dist[3][5] = dist[5][3] = 9.0;  // u fits in front of customer 5, but not better than staying
    dist[1][7] = dist[7][1] = 2.0;
    dist[7][4] = dist[4][7] = 1.0;  // v fits in front of customer 7
    return EchelonData(1, 5, 3, 3, 100, dist, std::vector<int>(8, 10), std::views::iota(1, 2), std::views::iota(3, 8));
}
}  // namespace

// No direct exchange improves, but u: r1 -> r2 together with v: r2 -> r3 does: the cyclic
// compound move must find and apply it.
TEST(InterSwapStarNeighChainTest, EjectsIntoThirdRoute) {
    const auto data = chainTestData();
    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(4);
    r2.push_back(5);
    r2.syncStats(data);
    auto& r3 = solution.se.newRoute(1);
    r3.push_back(7);
    r3.syncStats(data);
    solution.syncStats();

    const auto totalCost = [](const EchelonSolution<int>& sol) {
        double total = 0.0;
        for (const auto& route : sol) total += route.costViol.cost;
        return total;
    };
    const double before = totalCost(solution.se);
    SearchContext context(std::views::iota(1, 2), 50);
    InterSwapStarNeigh neigh;
    ASSERT_TRUE(neigh.explore(data, context, solution.se, 0, 1));

    EXPECT_TRUE(solution.se[0].empty());   // u left its route
    ASSERT_EQ(solution.se[1].size(), 2u);  // u in, v out
    EXPECT_EQ(solution.se[1][0], 3);
    EXPECT_EQ(solution.se[1][1], 5);
    ASSERT_EQ(solution.se[2].size(), 2u);  // v joined the third route
    EXPECT_EQ(solution.se[2][0], 4);
    EXPECT_EQ(solution.se[2][1], 7);
    EXPECT_LT(totalCost(solution.se), before);  // total cost dropped
}
