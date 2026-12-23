#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/inter_moves/InterSwapMove.h"

/**
 * @brief Inter-route block swap neighborhood for the 2E-CVRP.
 *
 * Evaluates all in-place swaps between a block of `B1` consecutive vertices in `r1` and a block
 * of `B2` consecutive vertices in `r2`, applying the best improving swap under the lexicographic
 * `CostViol` objective (capacity violation first, then distance).
 *
 * Exact pruning accelerates exploration without altering the optimal move cost:
 * - Route-pair source bound (`4 * d(s1, s2) >= 3 * (cost1 + cost2)`) when both routes are
 *   feasible and `data.metricDistances` holds.
 * - Capacity feasibility window filtering `r2` blocks before touching distance rows.
 * - Midpoint-anchored triangle-inequality per-block gain bound (`delta >= -(gain1 + gain2)`),
 *   sorting `r2` candidate blocks by decreasing gain to break early once no remaining block can
 *   beat the incumbent.
 * - Half-move non-negativity filter (`added1 - oldDist >= bestDelta - EPSILON`).
 *
 * When `data.metricDistances` is false (e.g. non-metric synthetic test matrices), geometric
 * bounds are disabled and every capacity-feasible pair is evaluated exactly.
 *
 * @tparam B1 Size of the block removed from the first route.
 * @tparam B2 Size of the block removed from the second route.
 */
template <size_t B1 = 1, size_t B2 = 1>
struct InterSwapNeigh : public InterNeighborhood {
    static_assert(B1 > 0 && B2 > 0, "Block sizes must be greater than zero");

    /** @brief Default constructor; no search state is carried between calls. */
    InterSwapNeigh() = default;

    /**
     * @brief Explores block swaps between routes `r1` and `r2` and applies the best improvement.
     *
     * @tparam V Vertex type of the echelon (`int` for second echelon, `FeVertex` for first).
     * @param data Echelon problem data (distances, demands, capacity, metricity flag).
     * @param sol Echelon solution modified in place when an improving move is applied.
     * @param r1 Index of the route supplying the block of size `B1`.
     * @param r2 Index of the route supplying the block of size `B2`.
     * @return true if an improving move was found and applied, false otherwise.
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &route1 = sol[r1], &route2 = sol[r2];
        const size_t size1 = route1.size();
        const size_t size2 = route2.size();
        if (size1 < B1 || size2 < B2) return false;

        int bestViol = route1.costViol.violation + route2.costViol.violation;
        const bool metric = data.metricDistances;

        // Under metric distances, every vertex lies within cost / 2 of its source, so each of the
        // four new edges satisfies d(x, y) >= d(s1, s2) - (cost1 + cost2) / 2, yielding
        // delta >= 4 * d(s1, s2) - 3 * (cost1 + cost2).
        if (metric && bestViol == 0 && route1.source != route2.source &&
            4.0 * data.distance(route1.source, route2.source) >=
                3.0 * (route1.costViol.cost + route2.costViol.cost)) {
            return false;
        }

        // Capacity window: with shift = load2 - load1, swap violation is
        // max(0, shift - slack1) + max(0, -shift - slack2).
        const int slack1 = data.vehicleCapacity - route1.load();
        const int slack2 = data.vehicleCapacity - route2.load();
        int minLoad1 = std::numeric_limits<int>::max();
        int maxLoad1 = std::numeric_limits<int>::min();
        for (size_t i = 0; i + B1 <= size1; ++i) {
            const int load = route1.cumulativeLoad[i + B1] - route1.cumulativeLoad[i];
            minLoad1 = std::min(minLoad1, load);
            maxLoad1 = std::max(maxLoad1, load);
        }

        // Only route2 blocks whose load can pair with at least one route1 block without exceeding bestViol survive.
        const int lowest2 = minLoad1 - slack2 - bestViol;
        const int highest2 = maxLoad1 + slack1 + bestViol;

        std::array<SwapBlock, STACK_BLOCKS> stack;
        std::vector<SwapBlock> heap;
        SwapBlock* blocks = stack.data();
        if (size2 - B2 + 1 > STACK_BLOCKS) {
            heap.resize(size2 - B2 + 1);
            blocks = heap.data();
        }

        // Midpoint-anchored triangle inequality: for any anchors c1, c2,
        // d(p, y) >= d(p, c2) - d(c2, y), so summing all four new edges gives delta >= -(gain1 + gain2).
        const double* anchor1 = metric ? data.distances[route1.id(size1 / 2)].data() : nullptr;
        const double* anchor2 = metric ? data.distances[route2.id(size2 / 2)].data() : nullptr;
        constexpr double NO_BOUND = std::numeric_limits<double>::infinity();

        // Collect surviving route2 blocks sorted by decreasing optimistic gain (insertion sort for tiny arrays).
        size_t count = 0;
        for (size_t j = 0; j + B2 <= size2; ++j) {
            const int load = route2.cumulativeLoad[j + B2] - route2.cumulativeLoad[j];
            if (load < lowest2 || load > highest2) continue;

            const int prev = route2.getPrevId(j);
            const int first = route2.id(j);
            const int last = route2.id(j + B2 - 1);
            const int next = route2.getNextId(j + B2 - 1);
            const double* prevRow = data.distances[prev].data();
            const double* lastRow = data.distances[last].data();
            const double removed = prevRow[first] + lastRow[next];
            const double gain =
                metric ? removed + anchor2[first] + anchor2[last] - anchor1[prev] - anchor1[next] : NO_BOUND;

            size_t k = count++;
            for (; k > 0 && blocks[k - 1].gain < gain; --k) blocks[k] = blocks[k - 1];
            blocks[k] = {prevRow, lastRow, j, first, next, load, removed, gain};
        }
        if (count == 0) return false;

        double bestDelta = 0.0;
        size_t bestI = INVALID_INDEX;
        size_t bestJ = INVALID_INDEX;

        for (size_t i = 0; i + B1 <= size1; ++i) {
            const int load = route1.cumulativeLoad[i + B1] - route1.cumulativeLoad[i];
            const int prev = route1.getPrevId(i);
            const int first = route1.id(i);
            const int last = route1.id(i + B1 - 1);
            const int next = route1.getNextId(i + B1 - 1);
            const double* prevRow = data.distances[prev].data();
            const double* lastRow = data.distances[last].data();
            const double removed = prevRow[first] + lastRow[next];
            const double gain =
                metric ? removed + anchor1[first] + anchor1[last] - anchor2[prev] - anchor2[next] : NO_BOUND;

            if (bestViol == 0 && gain + blocks[0].gain <= -bestDelta) continue;

            for (size_t k = 0; k < count; ++k) {
                const SwapBlock& b = blocks[k];
                const bool bounded = gain + b.gain <= -bestDelta;
                // Gains are non-increasing; when bestViol == 0 no remaining block can improve violation or cost.
                if (bounded && bestViol == 0) break;

                const int shift = b.load - load;
                const int viol = std::max(0, shift - slack1) + std::max(0, -shift - slack2);
                if (viol > bestViol || (bounded && viol == bestViol)) continue;

                const double oldDist = removed + b.removed;
                const double added1 = prevRow[b.first] + b.lastRow[next];
                // Under non-negative distances, the two remaining new edges cannot be negative.
                if (metric && viol == bestViol && added1 - oldDist >= bestDelta - CostViol::EPSILON) continue;

                const double delta = added1 + b.prevRow[first] + lastRow[b.next] - oldDist;
                if (viol < bestViol || delta < bestDelta - CostViol::EPSILON) {
                    bestViol = viol;
                    bestDelta = delta;
                    bestI = i;
                    bestJ = b.pos;
                }
            }
        }

        if (bestI != INVALID_INDEX) {
            InterSwapMove<B1, B2> bestMove(bestI, bestJ);
            bestMove.apply(data, sol, r1, r2);
            return true;
        }

        return false;
    }

    /** @brief True when swapping (r1, r2) explores the same moves as (r2, r1). */
    bool symmetric() const override { return B1 == B2; }

    /** @brief Identify deferred-tier 3-block swap neighborhoods for `InterRVND` route-pair pruning. */
    InterNeighborhoodKind kind() const override {
        if constexpr (B1 == 1 && B2 == 3) return InterNeighborhoodKind::Swap13;
        if constexpr (B1 == 2 && B2 == 3) return InterNeighborhoodKind::Swap23;
        if constexpr (B1 == 3 && B2 == 3) return InterNeighborhoodKind::Swap33;
        return InterNeighborhoodKind::Other;
    }

    /** @brief First-echelon virtual dispatch wrapper. */
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }

    /** @brief Second-echelon virtual dispatch wrapper. */
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        return explore<int>(data, sol, r1, r2);
    }

   private:
    static constexpr size_t STACK_BLOCKS = 64;

    /** @brief Precomputed endpoints, load, removed edge length, and optimistic gain of a route2 block. */
    struct SwapBlock {
        const double* prevRow;  ///< Distance row from the vertex preceding the block
        const double* lastRow;  ///< Distance row from the last vertex of the block
        size_t pos;             ///< Block starting index in route2
        int first;              ///< First vertex id of the block
        int next;               ///< Vertex id following the block
        int load;               ///< Total demand of the block
        double removed;         ///< Length of the two edges disconnected when removing the block
        double gain;            ///< Route2 block share of the triangle-inequality optimistic gain
    };
};
