#include <gtest/gtest.h>

#include <memory>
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
