#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <random>

#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/inter/InterReinsertionNeigh.h"

class InterReinsertionNeighTest : public ::testing::Test {
   protected:
    const EchelonData data;

    InterReinsertionNeighTest()
        : data(
              1,      // nbSources (depot)
              7,      // nbDestinations (2 satellites + 5 customers)
              3,      // nbVehicles
              2,      // maxVehiclesPerSource
              100,    // vehicleCapacity
              []() {  // Initialize distances with a lambda
                  std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
                  // Route 1 distances (3->4->5)
                  dist[3][4] = dist[4][3] = 5.0;   // c1 <-> c2
                  dist[4][5] = dist[5][4] = 8.0;   // c2 <-> c3
                  dist[3][5] = dist[5][3] = 15.0;  // c1 <-> c3 (worse than going through c2)
                  // Route 2 distances (6->7)
                  dist[6][7] = dist[7][6] = 4.0;  // c4 <-> c5
                  // Inter-route distances
                  dist[5][6] = dist[6][5] = 3.0;  // c3 <-> c4 (good connection)
                  dist[4][7] = dist[7][4] = 7.0;  // c2 <-> c5
                  return dist;
              }(),
              std::vector<int>(8, 10),  // demands
              std::views::iota(1, 3),   // sources range (satellites)
              std::views::iota(3, 8)    // destinations range (customers)
          ) {}

    Solution createTestSolution() {
        Solution solution(2);  // 2 satellites

        // Create route 1: 3->4->5
        auto& route1 = solution.se.newRoute(1);  // from satellite 1
        route1.push_back(3);                     // customer1
        route1.push_back(4);                     // customer2
        route1.push_back(5);                     // customer3
        route1.syncStats(data);

        // Create route 2: 6->7
        auto& route2 = solution.se.newRoute(1);  // also from satellite 1
        route2.push_back(6);                     // customer4
        route2.push_back(7);                     // customer5
        route2.syncStats(data);

        // Create route 3: from different satellite (should be ignored)
        auto& route3 = solution.se.newRoute(2);
        route3.push_back(3);
        route3.syncStats(data);

        solution.syncStats();
        return solution;
    }

    void verifyRouteSequence(const Route<int>& route, const std::vector<int>& expected) {
        ASSERT_EQ(route.size(), expected.size());
        for (size_t i = 0; i < expected.size(); i++) {
            EXPECT_EQ(route[i], expected[i]);
        }
    }
};

// Test that neighborhood only considers routes from the same source
TEST_F(InterReinsertionNeighTest, ConsidersSameSourceOnly) {
    auto solution = createTestSolution();
    InterReinsertionNeigh<1> neigh;

    // Try to explore route from satellite 1 with route from satellite 2
    const bool improved = neigh.explore(data, solution.se, 0, 2);

    // Should not improve since routes are from different satellites
    EXPECT_FALSE(improved);
}

// Test single customer reinsertion finds improvement
TEST_F(InterReinsertionNeighTest, FindsImprovementSingleCustomer) {
    auto solution = createTestSolution();
    const CostViol initialCost = solution.se[0].costViol + solution.se[1].costViol;
    InterReinsertionNeigh<1> neigh;

    // Explore routes from same satellite
    const bool improved = neigh.explore(data, solution.se, 0, 1);

    // Should find an improvement
    EXPECT_TRUE(improved);

    // Cost should be better after move
    const CostViol finalCost = solution.se[0].costViol + solution.se[1].costViol;
    EXPECT_LT(finalCost, initialCost);
}

// Test block reinsertion finds improvement
TEST_F(InterReinsertionNeighTest, FindsImprovementBlock) {
    auto solution = createTestSolution();
    const CostViol initialCost = solution.se[0].costViol + solution.se[1].costViol;
    InterReinsertionNeigh<2> neigh;

    // Explore routes from same satellite
    const bool improved = neigh.explore(data, solution.se, 0, 1);

    // Should find an improvement
    EXPECT_TRUE(improved);

    // Cost should be better after move
    const CostViol finalCost = solution.se[0].costViol + solution.se[1].costViol;
    EXPECT_LT(finalCost, initialCost);
}

// Test maintains feasibility
TEST_F(InterReinsertionNeighTest, MaintainsFeasibility) {
    auto solution = createTestSolution();
    InterReinsertionNeigh<2> neigh;

    // Get initial feasibility status
    const bool initiallyFeasible = solution.isFeasible();

    // Apply neighborhood exploration
    neigh.explore(data, solution.se, 0, 1);

    // Solution should maintain its feasibility status
    EXPECT_EQ(solution.isFeasible(), initiallyFeasible);
}

// Test all vertices preserved after move
TEST_F(InterReinsertionNeighTest, PreservesAllVertices) {
    auto solution = createTestSolution();
    InterReinsertionNeigh<2> neigh;

    // Store all vertices before move
    std::vector<int> vertices;
    for (const auto& route : solution.se) {
        vertices.insert(vertices.end(), route.begin(), route.end());
    }
    std::sort(vertices.begin(), vertices.end());

    // Apply neighborhood exploration
    neigh.explore(data, solution.se, 0, 1);

    // Collect vertices after move
    std::vector<int> verticesAfter;
    for (const auto& route : solution.se) {
        verticesAfter.insert(verticesAfter.end(), route.begin(), route.end());
    }
    std::sort(verticesAfter.begin(), verticesAfter.end());

    // All vertices should still be present
    EXPECT_EQ(vertices, verticesAfter);
}

namespace {
// 1 satellite (id 1), customers 3..7. Diagonal zero, unlisted pairs 1000.
EchelonData chainTestData() {
    std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
    for (int i = 0; i < 8; ++i) dist[i][i] = 0.0;
    dist[1][3] = dist[3][1] = 5.0;    // satellite -> u
    dist[1][4] = dist[4][1] = 4.0;
    dist[4][5] = dist[5][4] = 4.0;
    dist[1][5] = dist[5][1] = 4.0;
    dist[3][5] = dist[5][3] = 9.0;    // u fits in front of customer 5, but not better than staying
    dist[1][7] = dist[7][1] = 2.0;
    dist[7][4] = dist[4][7] = 1.0;    // v fits in front of customer 7
    return EchelonData(
        1, 5, 3, 3, 100, dist, std::vector<int>(8, 10), std::views::iota(1, 2), std::views::iota(3, 8)
    );
}
}  // namespace

// No direct relocation of u into route 2 improves, but u: r1 -> r2 together with
// v: r2 -> r3 does: the ejection chain must find and apply it.
TEST(InterReinsertionNeighChainTest, EjectsWhenNoRelocationImproves) {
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
    InterReinsertionNeigh<1> neigh;
    ASSERT_TRUE(neigh.explore(data, context, solution.se, 0, 1));

    EXPECT_TRUE(solution.se[0].empty());           // u left its route
    ASSERT_EQ(solution.se[1].size(), 2u);           // u in, v out
    EXPECT_EQ(solution.se[1][0], 3);
    EXPECT_EQ(solution.se[1][1], 5);
    ASSERT_EQ(solution.se[2].size(), 2u);           // v joined the third route
    EXPECT_EQ(solution.se[2][0], 4);
    EXPECT_EQ(solution.se[2][1], 7);
    EXPECT_LT(totalCost(solution.se), before);   // total cost dropped
}

namespace {
EchelonData reversedTestData() {
    std::vector<std::vector<double>> dist(8, std::vector<double>(8, 1000.0));
    for (int i = 0; i < 8; ++i) dist[i][i] = 0.0;
    dist[1][3] = dist[3][1] = 10.0;
    dist[3][4] = dist[4][3] = 1.0;
    dist[4][1] = dist[1][4] = 10.0;
    dist[1][6] = dist[6][1] = 1.0;
    dist[6][5] = dist[5][6] = 1.0;
    dist[5][1] = dist[1][5] = 1.0;
    dist[5][4] = dist[4][5] = 1.0;   // reversed block fits after customer 5
    dist[5][3] = dist[3][5] = 100.0; // forward block does not
    return EchelonData(
        1, 5, 3, 3, 100, dist, std::vector<int>(8, 10), std::views::iota(1, 2), std::views::iota(3, 8)
    );
}
}  // namespace

// The block only fits in the destination route when inserted in reverse order.
TEST(InterReinsertionNeighReversedTest, InsertsBlockInReverseWhenCheaper) {
    const auto data = reversedTestData();
    Solution solution(1);
    auto& r1 = solution.se.newRoute(1);
    r1.push_back(3);
    r1.push_back(4);
    r1.syncStats(data);
    auto& r2 = solution.se.newRoute(1);
    r2.push_back(6);
    r2.push_back(5);
    r2.syncStats(data);
    solution.syncStats();

    const auto totalCost = [](const EchelonSolution<int>& sol) {
        double total = 0.0;
        for (const auto& route : sol) total += route.costViol.cost;
        return total;
    };
    const double before = totalCost(solution.se);
    SearchContext context(std::views::iota(1, 2), 50);
    InterReinsertionNeigh<2> neigh;
    ASSERT_TRUE(neigh.explore(data, context, solution.se, 0, 1));

    EXPECT_TRUE(solution.se[0].empty());
    ASSERT_EQ(solution.se[1].size(), 4u);
    EXPECT_EQ(solution.se[1][0], 6);
    EXPECT_EQ(solution.se[1][1], 5);
    EXPECT_EQ(solution.se[1][2], 4);  // block landed reversed
    EXPECT_EQ(solution.se[1][3], 3);
    EXPECT_LT(totalCost(solution.se), before);
}

namespace {
constexpr double REF_MIN_GAIN = 1e-6;

double refDetour(const EchelonData& data, int tail, int first, int last, int head) {
    return data.distance(tail, first) + data.distance(last, head) - data.distance(tail, head);
}

template <size_t B>
bool referenceExploreSE(const EchelonData& data, EchelonSolution<int>& sol, size_t r1, size_t r2) {
    if (sol[r1].size() < B) return false;
    const auto &route1 = sol[r1], &route2 = sol[r2];

    const int currentViol = route1.costViol.violation + route2.costViol.violation;
    int bestViol = currentViol;
    double bestDelta = std::numeric_limits<double>::max();
    InterReinsertionMove<B> bestMove(INVALID_INDEX, INVALID_INDEX);
    bool reversed = false;

    for (size_t i = 0; i + B <= route1.size(); ++i) {
        const int load = route1.getBlockLoad(i, i + B - 1);
        const int violation = std::max(0, route1.load() - load - data.vehicleCapacity) +
                              std::max(0, route2.load() + load - data.vehicleCapacity);
        if (violation > bestViol) continue;

        const int first = route1[i], last = route1[i + B - 1];
        const double removal = refDetour(data, route1.getPrevId(i), first, last, route1.getNextId(i + B - 1));
        int tail = route2.source;
        for (size_t pos = 0; pos <= route2.size(); ++pos) {
            const int head = pos == route2.size() ? route2.source : route2[pos];
            double insertion = refDetour(data, tail, first, last, head);
            bool flip = false;
            if constexpr (B > 1) {
                const double other = refDetour(data, tail, last, first, head);
                if (other < insertion) {
                    insertion = other;
                    flip = true;
                }
            }
            tail = head;
            const double delta = insertion - removal;
            if (violation == currentViol && delta >= -REF_MIN_GAIN) continue;
            if (violation < bestViol || delta < bestDelta) {
                bestViol = violation;
                bestDelta = delta;
                bestMove.srcBlock.pos = i;
                bestMove.dstPos = pos;
                reversed = flip;
            }
        }
    }

    if (bestMove.dstPos != INVALID_INDEX) {
        if constexpr (B > 1) {
            if (reversed) {
                auto& source = sol[r1];
                const auto segment = source.begin() + bestMove.srcBlock.pos;
                std::reverse(segment, segment + B);
                source.syncStats(data);
            }
        }
        bestMove.apply(data, sol, r1, r2);
        return true;
    }

    if constexpr (B == 1) {
        if (!route1.isFeasible() || !route2.isFeasible()) return false;
        double bestChain = -REF_MIN_GAIN;
        size_t bestU = INVALID_INDEX, bestV = 0, bestPosU = 0, bestR3 = 0, bestPosV = 0;
        for (size_t i = 0; i < route1.size(); ++i) {
            const int u = route1[i];
            const int demandU = data.getDeliveredDemand(u);
            const double removalU = refDetour(data, route1.getPrevId(i), u, u, route1.getNextId(i));
            for (size_t j = 0; j < route2.size(); ++j) {
                const int v = route2[j];
                const int demandV = data.getDeliveredDemand(v);
                if (route2.load() + demandU - demandV > data.vehicleCapacity) continue;
                const double removalV = refDetour(data, route2.getPrevId(j), v, v, route2.getNextId(j));
                double insertU = std::numeric_limits<double>::infinity();
                size_t posU = INVALID_INDEX;
                int tail = route2.source;
                size_t pos = 0;
                for (size_t k = 0; k <= route2.size(); ++k) {
                    if (k == j) continue;
                    const int head = k == route2.size() ? route2.source : route2[k];
                    const double add = refDetour(data, tail, u, u, head);
                    if (add < insertU) {
                        insertU = add;
                        posU = pos;
                    }
                    tail = head;
                    ++pos;
                }
                const double partial = insertU - removalU - removalV;
                for (size_t r = 0; r < sol.size(); ++r) {
                    const auto& route3 = sol[r];
                    if (r == r1 || r == r2 || route3.empty()) continue;
                    if (route3.load() + demandV > data.vehicleCapacity) continue;
                    int prev = route3.source;
                    for (size_t k = 0; k <= route3.size(); ++k) {
                        const int next = k == route3.size() ? route3.source : route3[k];
                        const double delta = partial + refDetour(data, prev, v, v, next);
                        if (delta < bestChain) {
                            bestChain = delta;
                            bestU = i;
                            bestV = j;
                            bestPosU = posU;
                            bestR3 = r;
                            bestPosV = k;
                        }
                        prev = next;
                    }
                }
            }
        }
        if (bestU == INVALID_INDEX) return false;
        auto &source = sol[r1], &middle = sol[r2], &last = sol[bestR3];
        const int u = source[bestU];
        const int v = middle[bestV];
        last.insert(last.begin() + bestPosV, v);
        middle.erase(middle.begin() + bestV);
        middle.insert(middle.begin() + bestPosU, u);
        source.erase(source.begin() + bestU);
        source.syncStats(data);
        middle.syncStats(data);
        last.syncStats(data);
        return true;
    }

    return false;
}

EchelonData randomEuclideanData(std::mt19937& rng, int nbSats, int nbCusts, int capacity) {
    const int n = 1 + nbSats + nbCusts;
    std::uniform_real_distribution<double> coord(0.0, 100.0);
    std::uniform_int_distribution<int> demDist(5, 25);
    std::vector<double> xs(n), ys(n);
    std::vector<int> demands(n, 0);
    for (int i = 0; i < n; ++i) {
        xs[i] = coord(rng);
        ys[i] = coord(rng);
        if (i > nbSats) demands[i] = demDist(rng);
    }
    std::vector<std::vector<double>> dist(n, std::vector<double>(n, 0.0));
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            dist[i][j] = std::hypot(xs[i] - xs[j], ys[i] - ys[j]);
        }
    }
    return EchelonData(
        nbSats,
        nbCusts,
        nbCusts,
        nbCusts,
        capacity,
        std::move(dist),
        std::move(demands),
        std::views::iota(1, nbSats + 1),
        std::views::iota(nbSats + 1, n)
    );
}
}  // namespace

// Verifies exact optimal-cost parity against an exhaustive reference on random Euclidean solutions,
// covering both < 10 routes (bounds off) and >= 10 routes (geometric insertionFloor bounds on),
// including capacity-tight regimes that force ejection chains.
TEST(InterReinsertionNeighExactnessTest, MatchesExhaustiveReferenceOnEuclideanInstances) {
    std::mt19937 rng(20261222);
    InterReinsertionNeigh<1> neigh1;
    InterReinsertionNeigh<2> neigh2;
    int totalChainMoves = 0;
    int totalReloc1Moves = 0;
    int totalReloc2Moves = 0;

    auto totalCostViol = [](const EchelonSolution<int>& sol) {
        CostViol total(0.0, 0);
        for (const auto& route : sol) total += route.costViol;
        return total;
    };

    for (const int nbRoutes : {6, 14}) {
        const int nbSats = 3;
        const int nbCusts = nbRoutes * 5;
        const int capacity = 85;
        const auto data = randomEuclideanData(rng, nbSats, nbCusts, capacity);
        SearchContext context(std::views::iota(1, nbSats + 1), nbCusts);

        for (int trial = 0; trial < 4; ++trial) {
            Solution base(nbSats);
            std::vector<int> custs(nbCusts);
            for (int i = 0; i < nbCusts; ++i) custs[i] = nbSats + 1 + i;
            std::shuffle(custs.begin(), custs.end(), rng);
            int idx = 0;
            for (int r = 0; r < nbRoutes; ++r) {
                auto& route = base.se.newRoute(1 + (r % nbSats));
                for (int c = 0; c < 5; ++c) route.push_back(custs[idx++]);
                // Make each route intra-2-opt optimal (as in RVND) so in-place block reversal
                // during B > 1 relocation cannot improve r1 alone past the inter-route gain.
                bool improved = true;
                while (improved) {
                    improved = false;
                    for (size_t a = 0; a < route.size(); ++a) {
                        for (size_t b = a + 1; b < route.size(); ++b) {
                            const double before =
                                data.distance(route.getPrevId(a), route[a]) +
                                data.distance(route[b], route.getNextId(b));
                            const double after =
                                data.distance(route.getPrevId(a), route[b]) +
                                data.distance(route[a], route.getNextId(b));
                            if (after < before - 1e-9) {
                                std::reverse(route.begin() + a, route.begin() + b + 1);
                                improved = true;
                            }
                        }
                    }
                }
                route.syncStats(data);
            }
            base.syncStats();

            for (size_t r1 = 0; r1 < base.se.size(); ++r1) {
                for (size_t r2 = 0; r2 < base.se.size(); ++r2) {
                    if (r1 == r2) continue;

                    // Test B = 1 (direct relocation + ejection chain)
                    auto solFast = base.se;
                    auto solRef = base.se;
                    const bool okFast = neigh1.explore(data, context, solFast, r1, r2);
                    const bool okRef = referenceExploreSE<1>(data, solRef, r1, r2);
                    ASSERT_EQ(okFast, okRef);
                    if (okFast) {
                        const CostViol cvFast = totalCostViol(solFast);
                        const CostViol cvRef = totalCostViol(solRef);
                        EXPECT_EQ(cvFast.violation, cvRef.violation);
                        EXPECT_NEAR(cvFast.cost, cvRef.cost, 1e-9);
                        if (solFast[r2].size() == base.se[r2].size()) {
                            ++totalChainMoves;
                        } else {
                            ++totalReloc1Moves;
                        }
                    }

                    // Test B = 2 (block relocation with reversal)
                    auto solFast2 = base.se;
                    auto solRef2 = base.se;
                    const bool okFast2 = neigh2.explore(data, context, solFast2, r1, r2);
                    const bool okRef2 = referenceExploreSE<2>(data, solRef2, r1, r2);
                    ASSERT_EQ(okFast2, okRef2);
                    if (okFast2) {
                        const CostViol cvFast2 = totalCostViol(solFast2);
                        const CostViol cvRef2 = totalCostViol(solRef2);
                        EXPECT_EQ(cvFast2.violation, cvRef2.violation);
                        EXPECT_NEAR(cvFast2.cost, cvRef2.cost, 1e-9);
                        ++totalReloc2Moves;
                    }
                }
            }
        }
    }

    EXPECT_GT(totalReloc1Moves, 0);
    EXPECT_GT(totalChainMoves, 0);
    EXPECT_GT(totalReloc2Moves, 0);
}
