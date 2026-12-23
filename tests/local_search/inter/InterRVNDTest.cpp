#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <random>
#include <set>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "local_search/inter/DescentState.h"
#include "local_search/inter/InterRVND.h"
#include "local_search/inter/InterReinsertionNeigh.h"
#include "local_search/inter/InterSwapNeigh.h"
#include "local_search/inter/InterSwapStarNeigh.h"
#include "local_search/inter/InterTwoOptNeigh.h"
#include "local_search/inter/RoutePairBounds.h"
#include "local_search/intra/IntraRVND.h"
#include "local_search/intra/IntraSwapNeigh.h"
#include "util/RNG.h"

namespace {
// 1 satellite (id 1), customers 3..6, demands 10, capacity 100. Customers 3, 4 lie close to each
// other, as do 5, 6, so the natural routes are {3,4} and {5,6}.
EchelonData rvndData() {
    std::vector<std::vector<double>> dist(7, std::vector<double>(7, 100.0));
    for (int i = 0; i < 7; ++i) dist[i][i] = 0.0;
    auto set = [&](int a, int b, double d) { dist[a][b] = dist[b][a] = d; };
    set(1, 3, 10);
    set(1, 4, 10);
    set(1, 5, 30);
    set(1, 6, 30);
    set(3, 4, 1);
    set(5, 6, 1);
    return EchelonData(
        1, 4, 4, 4, 100, dist, std::vector<int>(7, 10), std::views::iota(1, 2), std::views::iota(3, 7)
    );
}

// Swap and relocation of one vertex, in a single tier.
InterRVND::Neighborhoods basicNeighborhoods() {
    InterRVND::Neighborhoods neighborhoods;
    neighborhoods.core.emplace_back(std::make_unique<InterSwapNeigh<1, 1>>());
    neighborhoods.core.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    return neighborhoods;
}

// A descent with one state per echelon, as the ILS uses it.
struct Rvnd {
    RNG rng{42};
    std::unique_ptr<InterRVND> inter;
    std::unique_ptr<IntraRVND> intra;
    DescentState fe;
    DescentState se;
    Rvnd() {
        std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
        intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
        intra = std::make_unique<IntraRVND>(rng, intraNeighs);
        inter = std::make_unique<InterRVND>(rng, basicNeighborhoods(), basicNeighborhoods(), *intra);
    }

    // Calls made so far to the second-echelon neighborhoods.
    uint64_t seCalls() const {
        uint64_t calls = 0;
        for (const auto& n : inter->seNeighborhoods.core) calls += n->statistics.se.calls;
        return calls;
    }
};

// Routes {3,5} and {4,6} mix the two clusters: swapping 5 and 4 yields {3,4} and {5,6}.
void mixedRoutes(const EchelonData& data, EchelonSolution<int>& solution) {
    solution = EchelonSolution<int>();
    solution.newRoute(1, {3, 5}).syncStats(data);
    solution.newRoute(1, {4, 6}).syncStats(data);
}

double totalCost(const EchelonSolution<int>& sol) {
    double total = 0.0;
    for (const auto& route : sol) total += route.costViol.cost;
    return total;
}

std::multiset<int> served(const EchelonSolution<int>& sol) {
    std::multiset<int> out;
    for (const auto& route : sol)
        for (int c : route) out.insert(c);
    return out;
}
}  // namespace

TEST(InterRVND, ImprovesMixedRoutesAndKeepsEveryCustomerOnce) {
    const auto data = rvndData();
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 2), 50);
    EchelonSolution<int> solution;
    mixedRoutes(data, solution);

    const double before = totalCost(solution);
    EXPECT_TRUE(rvnd.inter->improve(data, context, solution, rvnd.se));
    EXPECT_LT(totalCost(solution), before);
    EXPECT_EQ(served(solution), (std::multiset<int>{3, 4, 5, 6}));
}

// Once the descent is exhausted, a second call finds nothing and leaves the routes untouched
// (the memo of clean pairs must not make it report phantom improvements).
TEST(InterRVND, SecondCallOnALocalOptimumIsANoop) {
    const auto data = rvndData();
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 2), 50);
    EchelonSolution<int> solution;
    mixedRoutes(data, solution);
    rvnd.inter->improve(data, context, solution, rvnd.se);

    const double cost = totalCost(solution);
    const auto customers = served(solution);
    for (int call = 0; call < 3; ++call) {
        EXPECT_FALSE(rvnd.inter->improve(data, context, solution, rvnd.se));
        EXPECT_DOUBLE_EQ(totalCost(solution), cost);
        EXPECT_EQ(served(solution), customers);
    }
}

// The memo is keyed by route contents: a perturbed solution whose routes were never seen
// at a local optimum must be improved again by the same object.
TEST(InterRVND, RecordsTheCallsOfItsNeighborhoods) {
    const EchelonData data = rvndData();
    const SearchContext context(std::views::iota(1, 2), 50);
    Rvnd rvnd;
    EchelonSolution<int> solution;
    mixedRoutes(data, solution);
    ASSERT_TRUE(rvnd.inter->improve(data, context, solution, rvnd.se));

    uint64_t calls = 0, successes = 0;
    for (const auto& neighborhood : rvnd.inter->seNeighborhoods.core) {
        calls += neighborhood->statistics.se.calls;
        successes += neighborhood->statistics.se.successes;
        EXPECT_EQ(neighborhood->statistics.fe.calls, 0);
    }
    EXPECT_GE(successes, 1);
    EXPECT_GT(calls, successes);  // the descent ends with calls that find nothing
    EXPECT_GT(rvnd.se.cleanPairStatistics.lookups, 0);
    EXPECT_GT(rvnd.se.intraCleanStatistics.lookups, 0);
}

TEST(InterRVND, ImprovesAgainAfterAPerturbation) {
    const auto data = rvndData();
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 2), 50);
    EchelonSolution<int> solution;
    mixedRoutes(data, solution);
    rvnd.inter->improve(data, context, solution, rvnd.se);

    mixedRoutes(data, solution);  // the same perturbation again
    const double perturbed = totalCost(solution);
    EXPECT_TRUE(rvnd.inter->improve(data, context, solution, rvnd.se));
    EXPECT_LT(totalCost(solution), perturbed);
    EXPECT_EQ(served(solution), (std::multiset<int>{3, 4, 5, 6}));
}

// First-echelon routes with the same stops but different delivered quantities are different
// routes: their signatures must differ, otherwise a memoized result could be reused wrongly.
TEST(InterRVND, SignatureSeparatesDeliveredQuantities) {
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
        2
    );
    Route<FeVertex> a(0, {FeVertex{1, 4}, FeVertex{2, 6}});
    Route<FeVertex> b(0, {FeVertex{1, 2}, FeVertex{2, 6}});
    Route<FeVertex> c(0, {FeVertex{1, 4}, FeVertex{2, 6}});
    EXPECT_NE(DescentState::routeSig(data, a), DescentState::routeSig(data, b));
    EXPECT_EQ(DescentState::routeSig(data, a), DescentState::routeSig(data, c));
}

// On solutions with >= COLD_GATE_MIN_R routes, Phase B defers geographically disjoint pairs
// until the periodic full sweep (every FULL_SWEEP_PERIOD descents) and never silently drops them.
TEST(InterRVND, ColdGatePeriodicFullSweepCertifiesDisjointRoutes) {
    // 2 satellites (1, 2), 32 customers (3..34), 16 routes of 2 customers each.
    // Customers 3..18 are near satellite 1 (x = 0..15); customers 19..34 are near satellite 2
    // (x = 1000..1015). Put customer 19 on a sat-1 route and customer 3 on a sat-2 route so
    // swapping them is a huge improvement across geographically disjoint routes.
    constexpr int nbSat = 2;
    constexpr int nbCust = 32;
    constexpr int N = 1 + nbSat + nbCust;
    std::vector<std::vector<double>> dist(N, std::vector<double>(N, 0.0));
    std::vector<double> pos(N, 0.0);
    pos[1] = 0.0;
    pos[2] = 1000.0;
    for (int i = 0; i < 16; ++i) pos[3 + i] = 1.0 + i * 0.1;
    for (int i = 0; i < 16; ++i) pos[19 + i] = 1001.0 + i * 0.1;
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) dist[i][j] = std::abs(pos[i] - pos[j]);

    EchelonData data(
        nbSat,
        nbCust,
        16,
        16,
        100,
        dist,
        std::vector<int>(N, 10),
        std::views::iota(1, 3),
        std::views::iota(3, 3 + nbCust)
    );
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 3), 50);

    EchelonSolution<int> solution;
    // Route 0 (sat 1) gets misplaced customer 19; route 8 (sat 2) gets misplaced customer 3.
    solution.newRoute(1, {19, 4}).syncStats(data);
    for (int r = 1; r < 8; ++r) {
        solution.newRoute(1, {3 + 2 * r, 4 + 2 * r}).syncStats(data);
    }
    solution.newRoute(2, {3, 20}).syncStats(data);
    for (int r = 1; r < 8; ++r) {
        solution.newRoute(2, {19 + 2 * r, 20 + 2 * r}).syncStats(data);
    }

    const double initialCost = totalCost(solution);
    bool improved = false;
    for (uint64_t step = 0; step < InterRVND::FULL_SWEEP_PERIOD; ++step) {
        if (rvnd.inter->improve(data, context, solution, rvnd.se)) improved = true;
    }

    EXPECT_TRUE(improved);
    EXPECT_LT(totalCost(solution), initialCost - 1000.0);
    std::multiset<int> expected;
    for (int c = 3; c < 3 + nbCust; ++c) expected.insert(c);
    EXPECT_EQ(served(solution), expected);
}

// Descents that alternate between the echelons through one InterRVND object (as in the ILS) keep the
// certification and the full-sweep period of each echelon, because each has its own state.
TEST(InterRVND, AlternatingEchelonsKeepIndependentCertificationAndSweepPeriod) {
    // 2 satellites (1, 2), 32 customers (3..34), 16 routes of 2 customers each (same disjoint setup).
    constexpr int nbSat = 2;
    constexpr int nbCust = 32;
    constexpr int N = 1 + nbSat + nbCust;
    std::vector<std::vector<double>> dist(N, std::vector<double>(N, 0.0));
    std::vector<double> pos(N, 0.0);
    pos[1] = 0.0;
    pos[2] = 1000.0;
    for (int i = 0; i < 16; ++i) pos[3 + i] = 1.0 + i * 0.1;
    for (int i = 0; i < 16; ++i) pos[19 + i] = 1001.0 + i * 0.1;
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) dist[i][j] = std::abs(pos[i] - pos[j]);

    EchelonData seData(
        nbSat,
        nbCust,
        16,
        16,
        100,
        dist,
        std::vector<int>(N, 10),
        std::views::iota(1, 3),
        std::views::iota(3, 3 + nbCust)
    );
    EchelonData feData(
        1,
        2,
        2,
        2,
        200,
        {{0, 10, 20}, {10, 0, 15}, {20, 15, 0}},
        {0, 100, 100},
        std::views::iota(0, 1),
        std::views::iota(1, 3),
        2
    );

    Rvnd rvnd;
    SearchContext seCtx(std::views::iota(1, 3), 50);
    SearchContext feCtx(std::views::iota(0, 1), 50);

    // Part A: FE descent must not invalidate SE's certified routes.
    const auto smallSeData = rvndData();
    SearchContext smallSeCtx(std::views::iota(1, 2), 50);
    EchelonSolution<int> smallSe;
    mixedRoutes(smallSeData, smallSe);
    ASSERT_TRUE(rvnd.inter->improve(smallSeData, smallSeCtx, smallSe, rvnd.se));

    EchelonSolution<FeVertex> feSol;
    feSol.newRoute(0, {FeVertex{1, 100}}).syncStats(feData);
    feSol.newRoute(0, {FeVertex{2, 100}}).syncStats(feData);
    rvnd.inter->improve(feData, feCtx, feSol, rvnd.fe);

    const uint64_t seCallsBefore = rvnd.seCalls();
    EXPECT_FALSE(rvnd.inter->improve(smallSeData, smallSeCtx, smallSe, rvnd.se));
    const uint64_t seCallsAfter = rvnd.seCalls();
    EXPECT_EQ(seCallsAfter, seCallsBefore);

    // Part B: 1-to-1 interleaved FE descents must not break SE's FULL_SWEEP_PERIOD parity.
    Rvnd rvndSweep;
    EchelonSolution<int> seSol;
    seSol.newRoute(1, {19, 4}).syncStats(seData);
    for (int r = 1; r < 8; ++r) seSol.newRoute(1, {3 + 2 * r, 4 + 2 * r}).syncStats(seData);
    seSol.newRoute(2, {3, 20}).syncStats(seData);
    for (int r = 1; r < 8; ++r) seSol.newRoute(2, {19 + 2 * r, 20 + 2 * r}).syncStats(seData);

    const double initialCost = totalCost(seSol);
    bool improved = false;
    for (uint64_t step = 0; step < InterRVND::FULL_SWEEP_PERIOD; ++step) {
        if (rvndSweep.inter->improve(seData, seCtx, seSol, rvndSweep.se)) improved = true;
        rvndSweep.inter->improve(feData, feCtx, feSol, rvndSweep.fe);
    }

    EXPECT_TRUE(improved);
    EXPECT_LT(totalCost(seSol), initialCost - 1000.0);
}

// Each echelon explores only its own neighborhoods, and the deferred tier only after the core tier fails.
TEST(InterRVND, ExploresTheNeighborhoodsOfTheEchelonTierByTier) {
    RNG rng{42};
    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    IntraRVND intra(rng, intraNeighs);

    InterRVND::Neighborhoods fe, se;
    fe.core.emplace_back(std::make_unique<InterSwapNeigh<1, 2>>());
    se.core.emplace_back(std::make_unique<InterSwapStarNeigh>());
    se.deferred.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    InterRVND inter(rng, std::move(fe), std::move(se), intra);

    const auto& feCalls = inter.feNeighborhoods.core[0]->statistics;
    const auto& coreCalls = inter.seNeighborhoods.core[0]->statistics;
    const auto& deferredCalls = inter.seNeighborhoods.deferred[0]->statistics;

    const auto seData = rvndData();
    SearchContext seCtx(std::views::iota(1, 2), 50);
    EchelonSolution<int> seSol;
    mixedRoutes(seData, seSol);
    DescentState seState;
    EXPECT_TRUE(inter.improve(seData, seCtx, seSol, seState));

    // Only pivots on which SWAP* failed reach the relocation, which explores both directions of a pair.
    EXPECT_GT(coreCalls.se.successes, 0);
    EXPECT_GT(deferredCalls.se.calls, 0);
    EXPECT_LE(deferredCalls.se.calls, 2 * (coreCalls.se.calls - coreCalls.se.successes));
    EXPECT_EQ(feCalls.se.calls, 0);

    EchelonData feData(
        1,
        2,
        2,
        2,
        200,
        {{0, 10, 20}, {10, 0, 15}, {20, 15, 0}},
        {0, 100, 100},
        std::views::iota(0, 1),
        std::views::iota(1, 3),
        2
    );
    SearchContext feCtx(std::views::iota(0, 1), 50);
    EchelonSolution<FeVertex> feSol;
    feSol.newRoute(0, {FeVertex{1, 100}}).syncStats(feData);
    feSol.newRoute(0, {FeVertex{2, 100}}).syncStats(feData);
    DescentState feState;
    inter.improve(feData, feCtx, feSol, feState);

    EXPECT_GT(feCalls.fe.calls, 0);
    EXPECT_EQ(coreCalls.fe.calls, 0);
    EXPECT_EQ(deferredCalls.fe.calls, 0);
}

// Above the size limit the memos keep what describes the current routes, so a local optimum is not explored again,
// and descents on the other echelon leave them alone.
TEST(InterRVND, OversizedMemosKeepTheEntriesOfTheirOwnEchelon) {
    const auto data = rvndData();
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 2), 50);
    EchelonSolution<int> solution;
    mixedRoutes(data, solution);
    ASSERT_TRUE(rvnd.inter->improve(data, context, solution, rvnd.se));

    // Entries of routes that no longer exist
    for (uint64_t i = 0; i <= DescentState::MAX_MEMO_SIZE; ++i) {
        rvnd.se.cleanPairs.insert(DescentState::mix64(i + 1));
        rvnd.se.intraClean.insert(DescentState::mix64(i + 1));
    }

    EchelonData feData(
        1, 1, 1, 1, 200, {{0, 10}, {10, 0}}, {0, 100}, std::views::iota(0, 1), std::views::iota(1, 2), 1
    );
    SearchContext feCtx(std::views::iota(0, 1), 50);
    EchelonSolution<FeVertex> feSol;
    feSol.newRoute(0, {FeVertex{1, 100}}).syncStats(feData);
    rvnd.inter->improve(feData, feCtx, feSol, rvnd.fe);
    EXPECT_GT(rvnd.se.cleanPairs.count, DescentState::MAX_MEMO_SIZE);

    rvnd.se.certified.clear();  // so that only the memos can tell that nothing is left to explore
    const uint64_t callsBefore = rvnd.seCalls();
    const uint64_t polishMisses = rvnd.se.intraCleanStatistics.lookups - rvnd.se.intraCleanStatistics.hits;
    EXPECT_FALSE(rvnd.inter->improve(data, context, solution, rvnd.se));
    EXPECT_EQ(rvnd.seCalls(), callsBefore);
    EXPECT_EQ(rvnd.se.intraCleanStatistics.lookups - rvnd.se.intraCleanStatistics.hits, polishMisses);
    EXPECT_LE(rvnd.se.cleanPairs.count, 1u);
    EXPECT_LE(rvnd.se.intraClean.count, solution.size());
}

// Emptying and removing a route keeps mirror alignment, serves all customers once, and converges cleanly.
TEST(InterRVND, PreservesSurvivingRouteStatesOnRouteRemoval) {
    const auto data = rvndData();
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 2), 50);
    EchelonSolution<int> solution;
    solution.newRoute(1, {3}).syncStats(data);
    solution.newRoute(1, {4}).syncStats(data);
    solution.newRoute(1, {5, 6}).syncStats(data);

    const double before = totalCost(solution);
    EXPECT_TRUE(rvnd.inter->improve(data, context, solution, rvnd.se));
    EXPECT_LT(solution.size(), 3u);
    EXPECT_LT(totalCost(solution), before);
    EXPECT_EQ(served(solution), (std::multiset<int>{3, 4, 5, 6}));

    const uint64_t callsBefore = rvnd.seCalls();
    EXPECT_FALSE(rvnd.inter->improve(data, context, solution, rvnd.se));
    const uint64_t callsAfter = rvnd.seCalls();
    EXPECT_EQ(callsAfter, callsBefore);
}

// On a metric multi-route instance, route-pair masks and shared 3-route chain deduplication must
// leave the solution at a true local optimum with zero missed improving moves across all eight SE
// neighborhoods, while skipping hopeless distant route pairs.
TEST(InterRVND, MetricRoutePairMasksLoseZeroMovesAndPruneDistantPairs) {
    constexpr int nbSat = 3;
    constexpr int nbCust = 36;
    constexpr int N = 1 + nbSat + nbCust;
    std::mt19937 gen(12345);
    std::uniform_real_distribution<double> jitter(-4.0, 4.0);
    std::uniform_int_distribution<int> demDist(5, 18);

    // Place 3 well-separated satellite clusters so many cross-cluster pairs are provably hopeless.
    std::vector<double> x(N, 0.0), y(N, 0.0);
    x[1] = 0.0;
    y[1] = 0.0;
    x[2] = 200.0;
    y[2] = 0.0;
    x[3] = 100.0;
    y[3] = 200.0;

    std::vector<int> demands(N, 0);
    for (int i = 0; i < nbCust; ++i) {
        const int sat = 1 + (i % nbSat);
        const int c = 1 + nbSat + i;
        x[c] = x[sat] + jitter(gen);
        y[c] = y[sat] + jitter(gen);
        demands[c] = demDist(gen);
    }

    std::vector<std::vector<double>> dist(N, std::vector<double>(N, 0.0));
    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < N; ++j) {
            dist[i][j] = std::hypot(x[i] - x[j], y[i] - y[j]);
        }
    }

    EchelonData data(
        nbSat,
        nbCust,
        12,
        12,
        55,
        dist,
        demands,
        std::views::iota(1, 1 + nbSat),
        std::views::iota(1 + nbSat, N),
        0,
        true
    );
    ASSERT_TRUE(data.metricDistances);

    auto makeFullSe = []() {
        InterRVND::Neighborhoods n;
        n.core.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
        n.core.emplace_back(std::make_unique<InterTwoOptNeigh>());
        n.core.emplace_back(std::make_unique<InterSwapStarNeigh>());
        n.deferred.emplace_back(std::make_unique<InterSwapNeigh<1, 3>>());
        n.deferred.emplace_back(std::make_unique<InterSwapNeigh<2, 3>>());
        n.deferred.emplace_back(std::make_unique<InterSwapNeigh<3, 3>>());
        n.deferred.emplace_back(std::make_unique<InterReinsertionNeigh<2>>());
        n.deferred.emplace_back(std::make_unique<InterReinsertionNeigh<3>>());
        return n;
    };

    RNG rng{77};
    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    IntraRVND intra(rng, intraNeighs);
    InterRVND inter(rng, basicNeighborhoods(), makeFullSe(), intra);
    DescentState state;
    SearchContext context(std::views::iota(1, 1 + nbSat), 50);

    // 12 routes of 3 customers each, intentionally mixing clusters on the first three routes.
    EchelonSolution<int> solution;
    for (int r = 0; r < 12; ++r) {
        const int sat = 1 + (r % nbSat);
        std::vector<int> stops;
        for (int k = 0; k < 3; ++k) stops.push_back(1 + nbSat + r * 3 + k);
        solution.newRoute(sat, std::move(stops)).syncStats(data);
    }

    // Run FULL_SWEEP_PERIOD descents so every route pair is certified (no cold-gated pairs left).
    for (uint64_t step = 0; step < InterRVND::FULL_SWEEP_PERIOD; ++step) {
        inter.improve(data, context, solution, state);
    }

    // Verify directly with unpruned pairwise neighborhood calls that zero improving moves remain.
    InterRVND::Neighborhoods ref = makeFullSe();
    for (const auto* tier : {&ref.core, &ref.deferred}) {
        for (const auto& nb : *tier) {
            for (size_t r1 = 0; r1 < solution.size(); ++r1) {
                for (size_t r2 = 0; r2 < solution.size(); ++r2) {
                    if (r1 == r2 || solution[r1].empty() || solution[r2].empty()) continue;
                    if (nb->symmetric() && r2 < r1) continue;
                    EchelonSolution<int> copy = solution;
                    EXPECT_FALSE(nb->explore(data, context, copy, r1, r2))
                        << "Missed improving move between routes " << r1 << " and " << r2;
                }
            }
        }
    }

    // Confirm route-pair masks actually pruned deferred calls on separated clusters.
    const uint64_t swap33Calls = inter.seNeighborhoods.deferred[2]->statistics.se.calls;
    const uint64_t swapStarCalls = inter.seNeighborhoods.core[2]->statistics.se.calls;
    EXPECT_LT(swap33Calls, swapStarCalls);
}

// On a non-metric graph reaching >= 10 routes (above GRANULAR_MIN_R and MIN_ROUTES_FOR_BOUNDS),
// metric route-pair bounds must stay disabled so moves violating triangle inequality are still found.
TEST(InterRVND, NonMetricLargeInstanceBypassesRoutePairBounds) {
    constexpr int nbSat = 2;
    constexpr int nbCust = 20;
    constexpr int N = 1 + nbSat + nbCust;
    // Start with all pairs at 1000 so a metric anchor floor sees huge satellite/anchor distances,
    // while giving routes short internal edges (cost 20) and one non-metric shortcut edge of cost 0.1.
    std::vector<std::vector<double>> dist(N, std::vector<double>(N, 1000.0));
    for (int i = 0; i < N; ++i) dist[i][i] = 0.0;

    // Route 0 (sat 1): [3, 4], Route 1 (sat 2): [5, 6], ..., 10 routes of 2 customers each.
    for (int r = 0; r < 10; ++r) {
        const int sat = (r < 5) ? 1 : 2;
        const int c0 = 3 + 2 * r;
        const int c1 = c0 + 1;
        dist[sat][c0] = dist[c0][sat] = 8.0;
        dist[c0][c1] = dist[c1][c0] = 4.0;
        dist[c1][sat] = dist[sat][c1] = 8.0;
    }
    // Non-metric violation: make customer 13 (sat 2, route 5) cheap to insert into route 0 (sat 1)
    // directly between 3 and 4, while keeping d(sat 1, 13) = 1000 so a metric bound would reject it.
    dist[3][13] = dist[13][3] = 0.1;
    dist[13][4] = dist[4][13] = 0.1;

    EchelonData data(
        nbSat,
        nbCust,
        10,
        10,
        100,
        dist,
        std::vector<int>(N, 10),
        std::views::iota(1, 1 + nbSat),
        std::views::iota(3, N)
    );
    ASSERT_FALSE(data.metricDistances);

    RNG rng{99};
    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    IntraRVND intra(rng, intraNeighs);

    InterRVND::Neighborhoods se;
    se.core.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    se.core.emplace_back(std::make_unique<InterSwapStarNeigh>());
    InterRVND inter(rng, basicNeighborhoods(), std::move(se), intra);
    DescentState state;
    SearchContext context(std::views::iota(1, 1 + nbSat), 50);

    EchelonSolution<int> solution;
    for (int r = 0; r < 10; ++r) {
        const int sat = (r < 5) ? 1 : 2;
        solution.newRoute(sat, {3 + 2 * r, 4 + 2 * r}).syncStats(data);
    }

    // Confirm metric RoutePairBounds would falsely reject (route 5 -> route 0) on this non-metric graph.
    RouteSummary s0, s5;
    s0.build(data, solution[0], 1);
    s5.build(data, solution[5], 2);
    ASSERT_EQ(RoutePairBounds::singles(data, s5, s0), 0u);

    const double before = totalCost(solution);
    bool improved = false;
    for (uint64_t step = 0; step < InterRVND::FULL_SWEEP_PERIOD; ++step) {
        if (inter.improve(data, context, solution, state)) improved = true;
    }

    EXPECT_TRUE(improved);
    EXPECT_LT(totalCost(solution), before - 7.0);
}

// Shared 3-route ejection chain deduplication must find improving chains regardless of whether
// InterReinsertion<1> or InterSwapStarNeigh runs first, and SWAP* stopping at close() must NOT
// suppress InterReinsertion<1>'s ejection chain.
TEST(InterRVND, SharedThreeRouteChainWorksInBothOrdersAndNonCloseFallback) {
    // Capacity 20; r0 = [3(20,0, dem 10), 4(0,20, dem 10)], r1 = [5(0,21, dem 5), 6(0,-40, dem 15)],
    // r2 = [7(0,-41, dem 5)]. Direct relocation 4 -> r1 overloads r1 and direct swap 4 <-> 6
    // overloads r0, so only the 3-route ejection chain (4: r0 -> r1, 6: r1 -> r2) improves.
    constexpr int N = 8;
    std::vector<double> x(N, 0.0), y(N, 0.0);
    x[1] = 0.0;
    y[1] = 0.0;  // satellite 1
    x[3] = 20.0;
    y[3] = 0.0;
    x[4] = 0.0;
    y[4] = 20.0;
    x[5] = 0.0;
    y[5] = 21.0;
    x[6] = 0.0;
    y[6] = -40.0;
    x[7] = 0.0;
    y[7] = -41.0;

    std::vector<std::vector<double>> dist(N, std::vector<double>(N, 0.0));
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) dist[i][j] = std::hypot(x[i] - x[j], y[i] - y[j]);

    const std::vector<int> demands = {0, 0, 0, 10, 10, 5, 15, 5};
    EchelonData data(1, 5, 3, 3, 20, dist, demands, std::views::iota(1, 2), std::views::iota(3, 8), 0, true);
    ASSERT_TRUE(data.metricDistances);
    SearchContext context(std::views::iota(1, 2), 50);

    for (const bool reinsFirst : {true, false}) {
        RNG rng{42};
        std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
        intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
        IntraRVND intra(rng, intraNeighs);

        InterRVND::Neighborhoods se;
        if (reinsFirst) {
            se.core.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
            se.deferred.emplace_back(std::make_unique<InterSwapStarNeigh>());
        } else {
            se.core.emplace_back(std::make_unique<InterSwapStarNeigh>());
            se.deferred.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
        }
        InterRVND inter(rng, basicNeighborhoods(), std::move(se), intra);
        DescentState state;

        EchelonSolution<int> sol;
        sol.newRoute(1, {3, 4}).syncStats(data);
        sol.newRoute(1, {5, 6}).syncStats(data);
        sol.newRoute(1, {7}).syncStats(data);

        const double before = totalCost(sol);
        EXPECT_TRUE(inter.improve(data, context, sol, state));
        EXPECT_LT(totalCost(sol), before - 50.0);
        EXPECT_EQ(served(sol), (std::multiset<int>{3, 4, 5, 6, 7}));
        for (const auto& route : sol) EXPECT_TRUE(route.isFeasible());
    }

    // Direct InterPairContext check: when SWAP* rejects at close() (not adjacent), searchedCycleExit stays false.
    {
        constexpr int M = 25;  // 1 satellite + 23 customers so two endpoints have > 10 closer neighbours
        std::vector<double> cx(M, 0.0);
        cx[1] = 0.0;
        // Cluster A around x=0..1 (12 customers: 3..14), Cluster B around x=100..101 (11 customers: 15..25? 15..24)
        for (int i = 3; i <= 14; ++i) cx[i] = 1.0 + 0.05 * (i - 3);
        for (int i = 15; i < M; ++i) cx[i] = 100.0 + 0.05 * (i - 15);
        std::vector<std::vector<double>> d2(M, std::vector<double>(M, 0.0));
        for (int i = 0; i < M; ++i)
            for (int j = 0; j < M; ++j) d2[i][j] = std::abs(cx[i] - cx[j]);
        EchelonData farData(
            1, M - 3, 4, 4, 100, d2, std::vector<int>(M, 10), std::views::iota(1, 2), std::views::iota(3, M), 0, true
        );
        EchelonSolution<int> farSol;
        farSol.newRoute(1, {3}).syncStats(farData);
        farSol.newRoute(1, {15}).syncStats(farData);
        farSol.newRoute(1, {4, 5}).syncStats(farData);

        InterSwapStarNeigh star;
        InterPairContext ctx;
        EXPECT_FALSE(star.exploreWithContext(farData, context, farSol, 0, 1, ctx));
        EXPECT_FALSE(ctx.searchedCycleExit);
    }
}

// Reusing one InterRVND instance across two different metric EchelonData objects with identical
// route ids/signatures must invalidate its RouteSummary cache and never reuse stale distances.
TEST(InterRVND, RouteSummaryCacheInvalidatesAcrossInstances) {
    auto buildMetric = [](double d35) {
        // 1 satellite (1), customers 3..6 on a line: 1 at 0, 3 & 4 at 10, 5 & 6 at d35.
        std::vector<double> pos = {0.0, 0.0, 0.0, 10.0, 10.5, d35, d35 + 0.5};
        std::vector<std::vector<double>> dist(7, std::vector<double>(7, 0.0));
        for (int i = 0; i < 7; ++i)
            for (int j = 0; j < 7; ++j) dist[i][j] = std::abs(pos[i] - pos[j]);
        return EchelonData(
            1, 4, 4, 4, 100, dist, std::vector<int>(7, 10), std::views::iota(1, 2), std::views::iota(3, 7), 0, true
        );
    };

    const EchelonData farData = buildMetric(1000.0);
    const EchelonData nearData = buildMetric(11.0);
    ASSERT_TRUE(farData.metricDistances);
    ASSERT_TRUE(nearData.metricDistances);

    RNG rng{7};
    std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
    intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
    IntraRVND intra(rng, intraNeighs);
    InterRVND::Neighborhoods se;
    se.core.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
    se.core.emplace_back(std::make_unique<InterSwapStarNeigh>());
    InterRVND inter(rng, basicNeighborhoods(), std::move(se), intra);
    SearchContext context(std::views::iota(1, 2), 50);

    // First run on farData warms RouteSummary for routes {3,4} and {5,6}.
    DescentState state1;
    EchelonSolution<int> sol1;
    sol1.newRoute(1, {3, 4}).syncStats(farData);
    sol1.newRoute(1, {5, 6}).syncStats(farData);
    inter.improve(farData, context, sol1, state1);

    // Second run on nearData with the exact same route signatures: merging {3,4} and {5,6} saves ~20.
    DescentState state2;
    EchelonSolution<int> sol2;
    sol2.newRoute(1, {3, 4}).syncStats(nearData);
    sol2.newRoute(1, {5, 6}).syncStats(nearData);
    const double before = totalCost(sol2);
    EXPECT_TRUE(inter.improve(nearData, context, sol2, state2));
    EXPECT_LT(totalCost(sol2), before - 15.0);
}
