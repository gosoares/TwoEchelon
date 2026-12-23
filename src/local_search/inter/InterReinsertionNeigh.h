#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "local_search/inter_moves/InterReinsertionMove.h"

/**
 * @brief Inter-route block relocation
 *
 * Second echelon (plain customers):
 * - Relocation of a block of B consecutive customers from r1 to r2, in either orientation
 *   (the block is inserted as is, or reversed when that is shorter; the reversed variant only
 *   exists for B > 1). All insertion positions of r2 are tried and the best move is applied.
 *
 * Relocations blocked by the capacity of r2, which need a customer of r2 to move to a third route,
 * are left to the compound moves of InterSwapStarNeigh.
 *
 * On larger solutions (at least MIN_ROUTES_FOR_BOUNDS routes), exact triangle-inequality lower
 * bounds (Euclidean distances) prune distant customers and routes without changing the optimal
 * move cost.
 *
 * Every applied move strictly reduces the lexicographic objective (violation, distance), so the
 * descent terminates.
 *
 * First echelon (FeVertex): plain best-improvement relocation, evaluated move by move through
 * InterReinsertionMove (no orientation choice).
 *
 * @tparam B Block size (number of consecutive customers relocated), known at compile time.
 */
template <size_t B = 1>
struct InterReinsertionNeigh : public InterNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    /** @brief Default constructor; no search state is carried between calls. */
    InterReinsertionNeigh() = default;

    /**
     * @brief Plain best-improvement relocation of a block from r1 to r2 (first echelon).
     *
     * Evaluates every (block position in r1, insertion position in r2) pair and applies the
     * best one, if it improves the combined cost of the two routes. CostViol comparison is
     * lexicographic: smaller violation wins, and the cost only breaks ties in violation.
     *
     * @tparam V Vertex type of the echelon (FeVertex for the first echelon).
     * @param data Echelon data (distances, demands, capacity).
     * @param sol Echelon solution, modified in place when a move is applied.
     * @param r1 Source route index.
     * @param r2 Destination route index.
     * @return true if an improving move was found and applied.
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &route1 = sol[r1], &route2 = sol[r2];

        // A move is only accepted if it beats the current joint cost of the two routes.
        CostViol bestCost = route1.costViol + route2.costViol;
        InterReinsertionMove<B> bestMove(INVALID_INDEX, INVALID_INDEX);
        InterReinsertionMove<B> move(0, 0);  // reusable candidate

        for (move.srcBlock.pos = 0; move.srcBlock.pos + B <= route1.size(); move.srcBlock.pos++) {
            // dstPos == route2.size() appends the block at the end of r2.
            for (move.dstPos = 0; move.dstPos <= route2.size(); move.dstPos++) {
                const auto eval = move.evaluate(data, route1, route2);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove.srcBlock.pos = move.srcBlock.pos;
                    bestMove.dstPos = move.dstPos;
                }
            }
        }

        if (bestMove.dstPos == INVALID_INDEX) return false;

        bestMove.apply(data, sol, r1, r2);
        return true;
    }

    /** @brief The move is directional (r1 -> r2), so both route orders must be explored. */
    bool symmetric() const override { return false; }

    /**
     * @brief First echelon: plain best-improvement relocation.
     * @param data Echelon data (FE).
     * @param sol First echelon solution.
     * @param r1 Source route index.
     * @param r2 Destination route index.
     * @return true if an improving move was applied.
     */
    bool explore(const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2)
        const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }

    /**
     * @brief Second echelon: best block relocation.
     * @param data Echelon data (SE).
     * @param sol Second echelon solution.
     * @param r1 Source route index.
     * @param r2 Destination route index.
     * @return true if an improving move was applied.
     */
    bool explore(const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2)
        const override {
        // r1 has too few customers to supply a block of B.
        if (sol[r1].size() < B) return false;

        return relocate(data, sol, r1, r2);
    }

   private:
    /// Minimum distance reduction for a move to count as an improvement (guards against
    /// floating-point noise and cycling on zero-gain moves).
    static constexpr double MIN_GAIN = 1e-6;

    /// Route count from which geometric route lower bounds are enabled; smaller solutions
    /// (including small non-metric synthetic test graphs) are searched without them.
    static constexpr size_t MIN_ROUTES_FOR_BOUNDS = 10;

    /**
     * @brief Extra distance of serving the path first..last between tail and head.
     * @param data Echelon data (distances).
     * @param tail Vertex preceding the path.
     * @param first First vertex of the path.
     * @param last Last vertex of the path.
     * @param head Vertex following the path.
     * @return d(tail, first) + d(last, head) - d(tail, head); the same expression with the path
     *         removed is its (negated) saving.
     */
    static double detour(const EchelonData& data, int tail, int first, int last, int head) {
        return data.distance(tail, first) + data.distance(last, head) - data.distance(tail, head);
    }

    /**
     * @brief Lower bound on the extra distance of inserting a path into a route.
     *
     * Any route serving the path first..last starts at its source, reaches first, traverses the
     * path, and returns from last to its source. Under symmetric triangle-inequality distances,
     * the detour is therefore at least d(source, first) + d(source, last) - length(route).
     *
     * @param route Target route.
     * @param rowFirst Distance row of the first vertex of the path.
     * @param rowLast Distance row of the last vertex of the path.
     * @return Exact lower bound on the insertion detour.
     */
    static double insertionFloor(const Route<int>& route, const double* rowFirst, const double* rowLast) {
        return rowFirst[route.source] + rowLast[route.source] - route.costViol.cost;
    }

    /**
     * @brief Best relocation of a block of B customers from r1 to r2, in either orientation.
     *
     * Candidates are ordered lexicographically like CostViol: a lower capacity violation of the
     * two routes always wins, and distance only decides between candidates with the same
     * violation. Violation is computed from block loads and the distance delta from detours, so
     * no move object is built per candidate.
     *
     * @param data Echelon data (SE).
     * @param sol Second echelon solution, modified in place when a move is applied.
     * @param r1 Source route index.
     * @param r2 Destination route index.
     * @return true if an improving relocation was applied.
     */
    bool relocate(const EchelonData& data, EchelonSolution<int>& sol, size_t r1, size_t r2) const {
        const auto &route1 = sol[r1], &route2 = sol[r2];
        const bool bounded = sol.size() >= MIN_ROUTES_FOR_BOUNDS;

        const int currentViol = route1.costViol.violation + route2.costViol.violation;
        int bestViol = currentViol;
        double bestDelta = std::numeric_limits<double>::max();
        InterReinsertionMove<B> bestMove(INVALID_INDEX, INVALID_INDEX);
        bool reversed = false;  // whether the best block must be reversed before insertion

        for (size_t i = 0; i + B <= route1.size(); ++i) {
            // Capacity violation of both routes after moving the block (independent of the
            // insertion position and of the orientation).
            const int load = route1.getBlockLoad(i, i + B - 1);
            const int violation = std::max(0, route1.load() - load - data.vehicleCapacity) +
                                  std::max(0, route2.load() + load - data.vehicleCapacity);

            // Worse violation than the best so far (or than the current one): cannot be chosen.
            if (violation > bestViol) continue;

            const int first = route1[i], last = route1[i + B - 1];
            // Distance saved by cutting the block out of r1.
            const double removal = detour(data, route1.getPrevId(i), first, last, route1.getNextId(i + B - 1));
            const double* rowFirst = data.distances[first].data();
            const double* rowLast = data.distances[last].data();

            // At unchanged violation a distance gain is required: prune if r2 is too far.
            if (bounded && violation == currentViol &&
                insertionFloor(route2, rowFirst, rowLast) - removal >= std::min(bestDelta, -MIN_GAIN)) {
                continue;
            }

            int tail = route2.source;
            for (size_t pos = 0; pos <= route2.size(); ++pos) {
                // head is the vertex currently at pos (the depot/satellite closes the route).
                const int head = pos == route2.size() ? route2.source : route2[pos];
                const double arc = data.distances[tail][head];

                double insertion = rowFirst[tail] + rowLast[head] - arc;
                bool flip = false;
                if constexpr (B > 1) {
                    // Try the reversed block and keep the shorter orientation.
                    const double other = rowLast[tail] + rowFirst[head] - arc;
                    if (other < insertion) {
                        insertion = other;
                        flip = true;
                    }
                }
                tail = head;

                const double delta = insertion - removal;

                // At equal violation only a shorter solution is accepted.
                if (violation == currentViol && delta >= -MIN_GAIN) continue;

                // Strictly lower violation wins outright; otherwise the smaller delta wins.
                if (violation < bestViol || delta < bestDelta) {
                    bestViol = violation;
                    bestDelta = delta;
                    bestMove.srcBlock.pos = i;
                    bestMove.dstPos = pos;
                    reversed = flip;
                }
            }
        }

        if (bestMove.dstPos == INVALID_INDEX) return false;

        if constexpr (B > 1) {
            // Reverse the block in place in r1, so that the move then inserts it as is.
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
};
