#include <gtest/gtest.h>

#include <memory>
#include <set>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "local_search/inter/InterRVND.h"
#include "local_search/inter/InterReinsertionNeigh.h"
#include "local_search/inter/InterSwapNeigh.h"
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

struct Rvnd {
    RNG rng{42};
    std::unique_ptr<InterRVND> inter;
    std::unique_ptr<IntraRVND> intra;
    Rvnd() {
        std::vector<std::unique_ptr<IntraNeighborhood>> intraNeighs;
        intraNeighs.emplace_back(std::make_unique<IntraSwapNeigh<1, 1>>());
        intra = std::make_unique<IntraRVND>(rng, intraNeighs);
        std::vector<std::unique_ptr<InterNeighborhood>> interNeighs;
        interNeighs.emplace_back(std::make_unique<InterSwapNeigh<1, 1>>());
        interNeighs.emplace_back(std::make_unique<InterReinsertionNeigh<1>>());
        inter = std::make_unique<InterRVND>(rng, interNeighs, *intra);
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
    EXPECT_TRUE(rvnd.inter->improve(data, context, solution));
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
    rvnd.inter->improve(data, context, solution);

    const double cost = totalCost(solution);
    const auto customers = served(solution);
    for (int call = 0; call < 3; ++call) {
        EXPECT_FALSE(rvnd.inter->improve(data, context, solution));
        EXPECT_DOUBLE_EQ(totalCost(solution), cost);
        EXPECT_EQ(served(solution), customers);
    }
}

// The memo is keyed by route contents: a perturbed solution whose routes were never seen
// at a local optimum must be improved again by the same object.
TEST(InterRVND, ImprovesAgainAfterAPerturbation) {
    const auto data = rvndData();
    Rvnd rvnd;
    SearchContext context(std::views::iota(1, 2), 50);
    EchelonSolution<int> solution;
    mixedRoutes(data, solution);
    rvnd.inter->improve(data, context, solution);

    mixedRoutes(data, solution);  // the same perturbation again
    const double perturbed = totalCost(solution);
    EXPECT_TRUE(rvnd.inter->improve(data, context, solution));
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
    EXPECT_NE(InterRVND::routeSig(data, a), InterRVND::routeSig(data, b));
    EXPECT_EQ(InterRVND::routeSig(data, a), InterRVND::routeSig(data, c));
}
