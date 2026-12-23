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
 * The ejection-chain delta decomposes into a pair term (u against v, involving only r1 and r2)
 * plus the insertion cost of v into r3, which does not depend on u. The chain is therefore
 * searched as a two-stage join: first the best partner u of every v using the top-3 surviving
 * insertion slots in r2, then the third-route exits in increasing order of partial delta.
 *
 * On larger solutions (at least MIN_ROUTES_FOR_BOUNDS routes), exact triangle-inequality lower
 * bounds (Euclidean distances) prune distant customers and routes without changing the optimal
 * move cost.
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

    /** @brief Identify relocation block sizes 1..3 for `InterRVND` route-pair pruning. */
    InterNeighborhoodKind kind() const override {
        if constexpr (B == 1) return InterNeighborhoodKind::Reinsertion1;
        if constexpr (B == 2) return InterNeighborhoodKind::Reinsertion2;
        if constexpr (B == 3) return InterNeighborhoodKind::Reinsertion3;
        return InterNeighborhoodKind::Other;
    }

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
    bool explore(const EchelonData& data, const SearchContext& context, EchelonSolution<int>& sol, size_t r1, size_t r2)
        const override {
        InterPairContext empty;
        return exploreWithContext(data, context, sol, r1, r2, empty);
    }

    /**
     * @brief Second echelon with `InterRVND` hints: skips the 3-route ejection chain when SWAP*
     *        already exhausted it for this route pair in the current `explore()` pass.
     */
    bool exploreWithContext(
        const EchelonData& data,
        const SearchContext&,
        EchelonSolution<int>& sol,
        size_t r1,
        size_t r2,
        InterPairContext& pairContext
    ) const override {
        // r1 has too few customers to supply a block of B.
        if (sol[r1].size() < B) return false;

        if (relocate(data, sol, r1, r2)) return true;

        // The ejection chain is only tried when no direct relocation improves and SWAP* has not
        // already exhausted the same 3-route chain for this pair.
        if constexpr (B == 1) {
            if (pairContext.skipEjectionChain) return false;
            return ejectionChain(data, sol, r1, r2);
        }

        return false;
    }

   private:
    /// Minimum distance reduction for a move to count as an improvement (guards against
    /// floating-point noise and cycling on zero-gain moves).
    static constexpr double MIN_GAIN = 1e-6;

    /// Route count from which geometric route lower bounds are enabled; smaller solutions
    /// (including small non-metric synthetic test graphs) are searched without them.
    static constexpr size_t MIN_ROUTES_FOR_BOUNDS = 10;

    /** @brief One insertion slot of a customer in a route (slot k precedes position k). */
    struct Slot {
        double add = std::numeric_limits<double>::infinity();
        size_t pos = INVALID_INDEX;
    };

    /** @brief Per-call data of an ejection candidate v of r2 and its best partner u. */
    struct Ejectee {
        int id, prev, next, demand;
        double removal, bridge;
        double partial;  // insertion of u minus both removal savings, for the best partner u
        size_t u = INVALID_INDEX, posU = 0;
    };

    /** @brief Destination of an ejected customer: route r3, position and insertion cost. */
    struct Exit {
        double add;
        size_t route = INVALID_INDEX, pos = 0;
    };

    /// Temporary per-call buffer reused across calls to avoid heap allocations.
    mutable std::vector<Ejectee> ejectees;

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
        const bool bounded = data.metricDistances && sol.size() >= MIN_ROUTES_FOR_BOUNDS;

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

    /**
     * @brief The three cheapest insertion slots of a customer in a route, by increasing cost.
     *
     * Removing one customer v from the route destroys at most two adjacent slots (j and j + 1),
     * so at least one of these three slots survives and gives the cheapest non-gap insertion.
     *
     * @param data Echelon data (distances).
     * @param route Target route before removing v.
     * @param rowU Distance row of the customer to insert.
     * @return Top three insertion slots sorted by ascending detour.
     */
    static std::array<Slot, 3> cheapestSlots(
        const EchelonData& data, const Route<int>& route, const double* rowU
    ) {
        std::array<Slot, 3> top{};
        int tail = route.source;
        for (size_t k = 0; k <= route.size(); ++k) {
            const int head = k == route.size() ? route.source : route[k];
            const double add = rowU[tail] + rowU[head] - data.distances[tail][head];
            tail = head;
            if (add >= top[2].add) continue;
            if (add < top[0].add) {
                top = {Slot{add, k}, top[0], top[1]};
            } else if (add < top[1].add) {
                top = {top[0], Slot{add, k}, top[1]};
            } else {
                top[2] = {add, k};
            }
        }
        return top;
    }

    /**
     * @brief Cheapest feasible insertion of v costing strictly less than `cap` into a third route.
     *
     * Searches all non-empty routes other than r1 and r2 with spare capacity for v.
     *
     * @param data Echelon data (distances, capacity).
     * @param sol Second echelon solution.
     * @param v Ejected customer descriptor.
     * @param r1 Source route index (excluded).
     * @param r2 Middle route index (excluded).
     * @param cap Strict upper bound on acceptable insertion cost.
     * @return Best exit found, or an Exit with route == INVALID_INDEX if none beats cap.
     */
    static Exit findExit(
        const EchelonData& data, const EchelonSolution<int>& sol, const Ejectee& v, size_t r1, size_t r2,
        double cap
    ) {
        Exit best{cap};
        const bool bounded = data.metricDistances && sol.size() >= MIN_ROUTES_FOR_BOUNDS;
        const double* rowV = data.distances[v.id].data();
        const int maxLoad = data.vehicleCapacity - v.demand;

        for (size_t r = 0; r < sol.size(); ++r) {
            const auto& route = sol[r];
            if (r == r1 || r == r2 || route.empty() || route.load() > maxLoad) continue;

            // Too far from this route to beat the cheapest insertion found so far.
            if (bounded && insertionFloor(route, rowV, rowV) >= best.add) continue;

            int tail = route.source;
            double toTail = rowV[tail];
            const size_t size = route.size();
            for (size_t k = 0; k <= size; ++k) {
                const int head = k == size ? route.source : route[k];
                const double toHead = rowV[head];
                const double add = toTail + toHead - data.distances[tail][head];
                if (add < best.add) best = {add, r, k};
                tail = head;
                toTail = toHead;
            }
        }
        return best;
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
        if (sol.size() < 3 || route2.empty() || !route1.isFeasible() || !route2.isFeasible()) return false;

        // Pair stage: for every v in r2, find the partner u in r1 minimizing the partial delta
        // before v is placed into r3.
        ejectees.clear();
        int maxDemandV = 0;
        const int spare = data.vehicleCapacity - route2.load();
        const bool bounded = data.metricDistances && sol.size() >= MIN_ROUTES_FOR_BOUNDS;

        for (size_t i = 0; i < route1.size(); ++i) {
            const int u = route1[i];
            const double* rowU = data.distances[u].data();
            // Distance saved by removing u from r1.
            const double removalU = detour(data, route1.getPrevId(i), u, u, route1.getNextId(i));

            // Regardless of which v is ejected, the final length of r2 (serving u) is at least
            // 2 * d(source2, u), so insertU - removalV >= insertionFloor(route2, u, u).
            if (bounded && insertionFloor(route2, rowU, rowU) - removalU >= -CHAIN_MIN_GAIN) continue;

            // Build the ejection table of r2 lazily, only if at least one u passes the bound.
            if (ejectees.empty()) {
                for (size_t j = 0; j < route2.size(); ++j) {
                    const int v = route2[j];
                    const int prev = route2.getPrevId(j), next = route2.getNextId(j);
                    const int demand = data.getDeliveredDemand(v);
                    const double bridge = data.distances[prev][next];
                    const double removal = data.distances[prev][v] + data.distances[v][next] - bridge;
                    maxDemandV = std::max(maxDemandV, demand);
                    ejectees.push_back({v, prev, next, demand, removal, bridge, -CHAIN_MIN_GAIN});
                }
            }

            const int demandU = data.getDeliveredDemand(u);
            // No v frees enough room in r2 for u.
            if (demandU - maxDemandV > spare) continue;

            std::array<Slot, 3> slots{};
            bool ranked = false;  // top-3 slots of u are computed only if some v needs them
            for (size_t j = 0; j < ejectees.size(); ++j) {
                Ejectee& v = ejectees[j];
                // r2 must stay within capacity, and even a zero-cost insertion of u must be able
                // to improve on the current best partner of v.
                if (demandU - v.demand > spare || -removalU - v.removal >= v.partial) continue;

                if (!ranked) {
                    slots = cheapestSlots(data, route2, rowU);
                    ranked = true;
                }

                // Cheapest insertion of u into r2 without v: either the gap left by v, or the
                // first surviving top-3 slot. Positions refer to r2 after erasing v.
                double insertU = rowU[v.prev] + rowU[v.next] - v.bridge;
                size_t posU = j;
                for (const Slot& slot : slots) {
                    if (slot.pos == j || slot.pos == j + 1) continue;
                    if (slot.add < insertU) {
                        insertU = slot.add;
                        posU = slot.pos < j ? slot.pos : slot.pos - 1;
                    }
                    break;  // slots are sorted: the first surviving one is the cheapest
                }

                const double partial = insertU - removalU - v.removal;
                if (partial < v.partial) {
                    v.partial = partial;
                    v.u = i;
                    v.posU = posU;
                }
            }
        }

        // Exit stage: inserting v into r3 adds a non-negative detour, so partial alone must beat
        // the best complete chain. Pricing v in ascending order of partial tightens bestDelta early.
        double bestDelta = -CHAIN_MIN_GAIN;  // a chain must beat this (negative) delta
        size_t bestU = INVALID_INDEX, bestV = 0, bestPosU = 0, bestR3 = 0, bestPosV = 0;
        while (true) {
            size_t j = INVALID_INDEX;
            double lowest = bestDelta;
            for (size_t k = 0; k < ejectees.size(); ++k) {
                if (ejectees[k].partial < lowest) {
                    lowest = ejectees[k].partial;
                    j = k;
                }
            }
            if (j == INVALID_INDEX) break;

            Ejectee& v = ejectees[j];
            const Exit exit = findExit(data, sol, v, r1, r2, bestDelta - v.partial);
            if (exit.route != INVALID_INDEX) {
                bestDelta = v.partial + exit.add;
                bestU = v.u;
                bestV = j;
                bestPosU = v.posU;
                bestR3 = exit.route;
                bestPosV = exit.pos;
            }
            v.partial = std::numeric_limits<double>::infinity();  // done with v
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
