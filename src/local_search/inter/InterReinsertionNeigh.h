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
 * @brief Inter-route block relocation with ejection chains
 *
 * Second echelon (plain customers):
 * - Relocation of a block of B consecutive customers from r1 to r2, in either orientation
 *   (the block is inserted as is, or reversed when that is shorter; the reversed variant only
 *   exists for B > 1). All insertion positions of r2 are tried and the best move is applied.
 * - For B = 1, when no relocation improves: ejection chain over three routes. Customer u goes
 *   from r1 to r2 (u: r1 -> r2), which ejects customer v from r2 into a third route r3
 *   (v: r2 -> r3). This reaches relocations that are blocked by the capacity of r2, because v
 *   frees the room that u needs.
 *
 * Every applied move strictly reduces the lexicographic objective (violation, distance), so the
 * descent terminates.
 *
 * First echelon (FeVertex): plain best-improvement relocation, evaluated move by move through
 * InterReinsertionMove (no orientation choice, no ejection chain).
 *
 * @tparam B Block size (number of consecutive customers relocated), known at compile time.
 */
template <size_t B = 1>
struct InterReinsertionNeigh : public InterNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    /** @brief Default constructor; the neighborhood is stateless. */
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
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }

    /**
     * @brief Second echelon: block relocation, then (B = 1) the ejection chain as a fallback.
     * @param data Echelon data (SE).
     * @param sol Second echelon solution.
     * @param r1 Source route index.
     * @param r2 Destination route index.
     * @return true if an improving move was applied.
     */
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        // r1 has too few customers to supply a block of B.
        if (sol[r1].size() < B) return false;

        if (relocate(data, sol, r1, r2)) return true;

        // The ejection chain is only tried when no direct relocation improves.
        if constexpr (B == 1) {
            return ejectionChain(data, sol, r1, r2);
        }

        return false;
    }

   private:
    /// Minimum distance reduction for a move to count as an improvement (guards against
    /// floating-point noise and cycling on zero-gain moves).
    static constexpr double MIN_GAIN = 1e-6;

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

            int tail = route2.source;
            for (size_t pos = 0; pos <= route2.size(); ++pos) {
                // head is the vertex currently at pos (the depot/satellite closes the route).
                const int head = pos == route2.size() ? route2.source : route2[pos];

                double insertion = detour(data, tail, first, last, head);
                bool flip = false;
                if constexpr (B > 1) {
                    // Try the reversed block and keep the shorter orientation.
                    const double other = detour(data, tail, last, first, head);
                    if (other < insertion) {
                        insertion = other;
                        flip = true;
                    }
                }
                tail = head;

                const double delta = insertion - removal;

                // At equal violation only a shorter solution is accepted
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

    /**
     * @brief Ejection chain u: r1 -> r2 and v: r2 -> r3, all three routes within capacity afterwards.
     *
     * Customer u of r1 is inserted into r2 and customer v of r2 is ejected into another route r3.
     * Only feasible routes are considered and only chains that reduce total distance by more
     * than MIN_GAIN are accepted; the best chain over all (u, v, r3, positions) is applied.
     *
     * @param data Echelon data (SE).
     * @param sol Second echelon solution, modified in place when a chain is applied.
     * @param r1 Route that gives up u.
     * @param r2 Route that receives u and gives up v.
     * @return true if an improving chain was applied.
     */
    bool ejectionChain(const EchelonData& data, EchelonSolution<int>& sol, size_t r1, size_t r2) const {
        const auto &route1 = sol[r1], &route2 = sol[r2];

        // Capacity checks below assume feasible routes; infeasible ones are left to relocate().
        if (!route1.isFeasible() || !route2.isFeasible()) return false;

        double bestDelta = -MIN_GAIN;  // a chain must beat this (negative) delta
        size_t bestU = INVALID_INDEX, bestV = 0, bestPosU = 0, bestR3 = 0, bestPosV = 0;

        for (size_t i = 0; i < route1.size(); ++i) {
            const int u = route1[i];
            const int demandU = data.getDeliveredDemand(u);
            // Distance saved by removing u from r1.
            const double removalU = detour(data, route1.getPrevId(i), u, u, route1.getNextId(i));

            for (size_t j = 0; j < route2.size(); ++j) {
                const int v = route2[j];
                const int demandV = data.getDeliveredDemand(v);

                // r2 must stay within capacity after swapping v out and u in.
                if (route2.load() + demandU - demandV > data.vehicleCapacity) continue;

                // Distance saved by removing v from r2.
                const double removalV = detour(data, route2.getPrevId(j), v, v, route2.getNextId(j));

                // Distance the insertion of u may add while the chain can still improve:
                // the total saving of both removals minus the best chain found so far.
                // Even a free insertion of v into r3 cannot help if this is not positive.
                const double slack = removalU + removalV + bestDelta;
                if (slack <= 0.0) continue;

                // Cheapest insertion of u into r2 without v. Only insertions cheaper than the
                // slack are of interest, so insertU starts at the slack as a bound.
                double insertU = slack;
                size_t posU = INVALID_INDEX;
                int tail = route2.source;
                size_t pos = 0;  // position in r2 after v has been erased
                for (size_t k = 0; k <= route2.size(); ++k) {
                    // v is leaving, so the gap around it is not a real insertion point.
                    if (k == j) continue;

                    const int head = k == route2.size() ? route2.source : route2[k];
                    const double add = detour(data, tail, u, u, head);
                    if (add < insertU) {
                        insertU = add;
                        posU = pos;
                    }
                    tail = head;
                    ++pos;
                }

                // No insertion of u within the slack: no chain with this (u, v) can improve.
                if (posU == INVALID_INDEX) continue;

                // Delta of the chain before the cost of inserting v into r3.
                const double partial = insertU - removalU - removalV;

                // Try every other non-empty route as the destination r3 of v.
                for (size_t r = 0; r < sol.size(); ++r) {
                    const auto& route3 = sol[r];
                    if (r == r1 || r == r2 || route3.empty()) continue;

                    // r3 must have room for v.
                    if (route3.load() + demandV > data.vehicleCapacity) continue;

                    int prev = route3.source;
                    for (size_t k = 0; k <= route3.size(); ++k) {
                        const int next = k == route3.size() ? route3.source : route3[k];
                        const double delta = partial + detour(data, prev, v, v, next);
                        if (delta < bestDelta) {
                            bestDelta = delta;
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

        // Apply the chain. Positions were computed on the original routes: v goes into r3 first,
        // then v is erased from r2 (bestPosU refers to r2 without v), then u enters r2 and
        // leaves r1.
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
};
