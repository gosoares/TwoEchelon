#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <unordered_set>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Vertex.h"

/**
 * @brief SWAP* inter-route neighborhood for the 2EVRP, extended with compound moves
 *
 * SWAP* (Vidal 2022): swap a customer u of route A with a customer v of route B, but,
 * unlike a classical swap, the reinsertion position of u in B (and of v in A) is FREE:
 * each customer goes to its cheapest position in the other route once the exchanged
 * customer has been removed. This catches pairs of relocations that are individually
 * capacity-infeasible but jointly fine. The cheapest positions are found in O(1) per
 * pair from the three best insertion slots of each customer, cached per route.
 *
 * Moves are tried in order for a pair of routes (r1, r2):
 *
 *  1) Exact SWAP* over every customer pair (1-1 exchange, top-3 insertion positions).
 *  2) Second echelon only: SWAP* with blocks of one or two consecutive customers
 *     (2-1, 1-2, 2-2), where a two-customer block may be reinserted reversed.
 *  3) Second echelon only, when both routes are feasible and some customer of one route
 *     has a customer of the other among its nearest neighbours; no direct exchange
 *     improved, so compound moves are searched:
 *     a) cyclic exchange: u enters Y in place of v, and v moves to a third route;
 *     b) three-route exchange: u enters Y in place of v, v replaces a close customer z of
 *        a third route, and z moves to X;
 *     c) capacity-blocked exchange u <-> v, where Y would be overloaded: a further
 *        customer w of Y is ejected to the other route of the pair or to a third route.
 *
 * Moves are compared with the lexicographic CostViol order: capacity violation first,
 * then cost. Compound moves (3) are only searched between feasible routes, so they
 * are compared on cost alone.
 *
 * Failed direct searches are memoised on the contents of the two routes; failed
 * compound searches are memoised on the pair and the whole echelon solution (a third
 * route may take part in the move).
 */
struct InterSwapStarNeigh : public InterNeighborhood {
    /** Minimum cost improvement for a move to be accepted. */
    static constexpr double MIN_GAIN = 1e-7;

    /** Memo size at which a failure set is flushed, to bound memory. */
    static constexpr size_t MEMO_LIMIT = 1u << 20;

    static constexpr int CHAIN_NEIGHBOURS = 12;  // granularity of the three-route exchange
    static constexpr int NEAR_NEIGHBOURS = 10;   // route adjacency for the compound-move stage

    /** An insertion slot: its cost, the position in the target route, and (optionally) that route. */
    struct Slot {
        double cost = std::numeric_limits<double>::max();
        int pos = -1;
        int route = -1;
    };

    /**
     * The three cheapest insertion slots of a customer into a route, in ascending cost.
     * Three suffice: removing one customer of the target route destroys at most two
     * adjacent slots, so one of the three always survives (SWAP* top-3 property).
     */
    struct Top3 {
        Slot s[3];
        bool done = false;  // filled lazily, on first use

        /** @brief Offer a slot of cost c at position q, keeping the three cheapest. */
        void add(double c, int q) {
            if (c < s[0].cost)      { s[2] = s[1]; s[1] = s[0]; s[0] = {c, q}; }
            else if (c < s[1].cost) { s[2] = s[1]; s[1] = {c, q}; }
            else if (c < s[2].cost) { s[2] = {c, q}; }
        }
    };

    /** One route of the explored pair, with lazy insertion caches for its customers. */
    struct Side {
        size_t r = 0;                // route index in the echelon solution
        int source = 0, load = 0, n = 0;
        std::vector<int> id, dem;    // customer ids and delivered demands, in route order
        std::vector<double> gain;    // cost change of removing each customer (<= 0 for metric costs)
        double maxSaving = 0.0;      // largest saving obtained by removing any single customer
        std::vector<Top3> top;       // insertions into the other route of the pair
        std::vector<Slot> ext;       // best feasible insertion into a third route
        std::vector<char> extDone;   // whether ext[i] has been computed

        /** @brief Vertex before position i (the source for the first customer). */
        int prev(int i) const { return i == 0 ? source : id[i - 1]; }

        /** @brief Vertex after position i (the source for the last customer). */
        int next(int i) const { return i + 1 >= n ? source : id[i + 1]; }
    };

    /** Incumbent compound move: new customer sequences of up to three routes. */
    struct Plan {
        double delta = -MIN_GAIN;  // total cost change; starts at the improvement threshold
        int count = 0;             // number of routes rewritten (0: no move found)
        std::array<size_t, 3> route{};
        std::array<std::vector<int>, 3> seq;
    };

    /** Route and position of a customer in the echelon solution (route -1: unrouted). */
    struct Location {
        int route = -1, pos = -1;
    };

    /** @brief Cost of inserting x between consecutive vertices a and b. */
    static double detour(const EchelonData& data, int a, int x, int b) {
        return data.distance(a, x) + data.distance(x, b) - data.distance(a, b);
    }

    /**
     * @brief Fill a Side view from a route: ids, demands, removal gains, empty caches.
     * @param data Echelon data.
     * @param route Route to read.
     * @param r Index of the route in the solution.
     * @param v Side to (re)fill; its buffers are reused between calls.
     */
    template <typename V>
    static void load(const EchelonData& data, const Route<V>& route, size_t r, Side& v) {
        v.r = r;
        v.source = route.source;
        v.load = route.load();
        v.n = static_cast<int>(route.size());
        v.id.resize(v.n);
        v.dem.resize(v.n);
        v.gain.resize(v.n);
        v.maxSaving = 0.0;

        for (int i = 0; i < v.n; ++i) {
            v.id[i] = route.id(i);
            v.dem[i] = data.getDeliveredDemand(route[i]);
        }

        for (int i = 0; i < v.n; ++i) {
            // Removing i saves its detour: the gain is the (negative) cost change.
            v.gain[i] = -detour(data, v.prev(i), v.id[i], v.next(i));
            v.maxSaving = std::max(v.maxSaving, -v.gain[i]);
        }

        // Invalidate the lazy insertion caches.
        v.top.assign(v.n, Top3{});
        v.ext.assign(v.n, Slot{});
        v.extDone.assign(v.n, 0);
    }

    /**
     * @brief Best insertion of customer i of `from` into route `to` deprived of its customer w.
     *
     * Uses the cached top-3 slots of i in the full route `to`: slots adjacent to w are
     * destroyed by its removal and skipped, surviving positions after w shift by one.
     * The merged slot left where w stood is evaluated explicitly.
     *
     * @param from Side owning customer i (its top-3 cache is filled on first use).
     * @param i Position of the inserted customer in `from`.
     * @param to Target side.
     * @param w Position in `to` of the customer being removed.
     * @return Cost and position (in `to` after removing w) of the cheapest insertion.
     */
    static Slot insertReplacing(const EchelonData& data, Side& from, int i, const Side& to, int w) {
        const int x = from.id[i];
        Top3& top = from.top[i];

        if (!top.done) {
            for (int q = 0; q <= to.n; ++q) {
                const int a = q == 0 ? to.source : to.id[q - 1];
                const int b = q == to.n ? to.source : to.id[q];
                top.add(detour(data, a, x, b), q);
            }
            top.done = true;
        }

        // The slot created by closing the gap left by w.
        Slot best{detour(data, to.prev(w), x, to.next(w)), w};

        // First surviving cached slot (slots w and w+1 touch the removed customer).
        for (const Slot& s : top.s) {
            if (s.pos < 0) break;
            if (s.pos == w || s.pos == w + 1) continue;
            if (s.cost < best.cost) best = {s.cost, s.pos < w ? s.pos : s.pos - 1};
            break;
        }
        return best;
    }

    /**
     * @brief Best insertion of x into a sequence deprived of position `skip`.
     * @param source Depot/satellite at both ends of the sequence.
     * @param seq Customer sequence.
     * @param x Customer to insert.
     * @param skip Position of seq to ignore as if removed (-1: none).
     * @return Cost and position of the cheapest slot in the sequence without `skip`.
     */
    static Slot scan(const EchelonData& data, int source, const std::vector<int>& seq, int x, int skip) {
        Slot best;
        const int n = static_cast<int>(seq.size());
        int a = source, pos = 0;
        for (int q = 0; q <= n; ++q) {
            // Slot q is the one before seq[q]; skip it when seq[q] is the removed customer.
            if (q == skip && q < n) continue;
            const int b = q == n ? source : seq[q];
            const double c = detour(data, a, x, b);
            if (c < best.cost) best = {c, pos};
            a = b;
            ++pos;
        }
        return best;
    }

    /** Copy of seq without position `out`, with `in` (if >= 0) inserted at `pos` (indexed after the removal). */
    static std::vector<int> replaced(const std::vector<int>& seq, int out, int in, int pos) {
        std::vector<int> result = seq;
        result.erase(result.begin() + out);
        if (in >= 0) result.insert(result.begin() + pos, in);
        return result;
    }

    /**
     * @brief Cheapest feasible insertion of customer i of `side` into any third route.
     *
     * Routes r1 and r2 (the explored pair) and empty routes are excluded; a route is
     * considered only if it can absorb the customer's demand. The result is cached per
     * customer; route is -1 in the slot if no route qualifies.
     */
    static const Slot& external(
        const EchelonData& data, const EchelonSolution<int>& sol, Side& side, int i, size_t r1, size_t r2
    ) {
        Slot& e = side.ext[i];
        if (side.extDone[i]) return e;
        side.extDone[i] = 1;

        const int x = side.id[i];
        for (size_t r = 0; r < sol.size(); ++r) {
            const auto& route = sol[r];
            if (r == r1 || r == r2 || route.empty()) continue;
            if (route.load() + side.dem[i] > data.vehicleCapacity) continue;

            const int n = static_cast<int>(route.size());
            int a = route.source;
            for (int q = 0; q <= n; ++q) {
                const int b = q == n ? route.source : route[q];
                const double c = detour(data, a, x, b);
                if (c < e.cost) e = {c, q, static_cast<int>(r)};
                a = b;
            }
        }
        return e;
    }

    /**
     * @brief Exact SWAP* over all customer pairs of two routes; applies the best move if strictly improving.
     *
     * Every pair (u in A, v in B) is evaluated with each customer at its cheapest
     * position in the other route. Candidates are ranked by CostViol: total capacity
     * violation first, then cost change. The incumbent starts at "no violation change,
     * cost -MIN_GAIN", so only strictly improving exchanges are applied.
     *
     * @return true if the routes were modified.
     */
    template <typename V>
    static bool swapStar(const EchelonData& data, Route<V>& routeA, Route<V>& routeB, Side& A, Side& B) {
        const int capacity = data.vehicleCapacity;
        CostViol best(-MIN_GAIN, routeA.costViol.violation + routeB.costViol.violation);
        int bu = -1, bv = -1, posU = -1, posV = -1;

        for (int i = 0; i < A.n; ++i) {
            for (int j = 0; j < B.n; ++j) {
                // Violation of the two routes after exchanging the customers.
                const int viol = std::max(0, A.load - A.dem[i] + B.dem[j] - capacity) +
                                 std::max(0, B.load - B.dem[j] + A.dem[i] - capacity);

                // Violation is compared first: a worse violation can never win.
                if (viol > best.violation) continue;

                // Insertion costs are >= 0, so removal gains alone bound the cost change from below.
                const double removal = A.gain[i] + B.gain[j];
                if (viol == best.violation && removal >= best.cost) continue;

                const Slot u = insertReplacing(data, A, i, B, j);
                if (viol == best.violation && removal + u.cost >= best.cost) continue;

                const Slot v = insertReplacing(data, B, j, A, i);
                const CostViol cand(removal + u.cost + v.cost, viol);
                if (cand < best) {
                    best = cand;
                    bu = i;
                    bv = j;
                    posU = u.pos;
                    posV = v.pos;
                }
            }
        }
        if (bu < 0) return false;

        // Apply at the recorded slots (positions are relative to the routes minus the removed customer).
        const V u = routeA[bu];
        const V v = routeB[bv];
        routeA.erase(routeA.begin() + bu);
        routeA.insert(routeA.begin() + posV, v);
        routeB.erase(routeB.begin() + bv);
        routeB.insert(routeB.begin() + posU, u);
        routeA.syncStats(data);
        routeB.syncStats(data);
        return true;
    }

    /** Insertion position of a block; rev: the block is traversed backwards. */
    struct Placement {
        double cost = std::numeric_limits<double>::max();
        int pos = -1;
        bool rev = false;
    };

    /** One or two consecutive customers of a route, moved as a unit. */
    struct Block {
        int start = 0, len = 1, head = 0, tail = 0, load = 0;
        double gain = 0.0;  // cost change of removing the block
        bool done = false;  // whether top has been computed
        std::array<Placement, 4> top{};  // cheapest insertions into the other route
    };

    /**
     * @brief Cost of inserting block u between a and b, in the cheaper orientation.
     * @param pos Position index reported in the result.
     */
    static Placement placeBlock(const EchelonData& data, int a, int b, const Block& u, int pos) {
        if (u.len == 1) return {detour(data, a, u.head, b), pos, false};

        const double fwd = data.distance(a, u.head) + data.distance(u.tail, b);
        const double bwd = data.distance(a, u.tail) + data.distance(u.head, b);
        const double base = data.distance(u.head, u.tail) - data.distance(a, b);
        return {std::min(fwd, bwd) + base, pos, bwd < fwd};
    }

    /** @brief All one- and two-customer blocks of a side, with load and removal gain. */
    static std::vector<Block> blocksOf(const EchelonData& data, const Side& s) {
        std::vector<Block> blocks;
        blocks.reserve(2 * s.n);
        for (int len = 1; len <= 2; ++len) {
            for (int start = 0; start + len <= s.n; ++start) {
                Block c;
                c.start = start;
                c.len = len;
                c.head = s.id[start];
                c.tail = s.id[start + len - 1];
                c.load = s.dem[start] + (len == 2 ? s.dem[start + 1] : 0);

                const int p = s.prev(start);
                const int q = s.next(start + len - 1);
                const double inner = len == 2 ? data.distance(c.head, c.tail) : 0.0;
                c.gain = data.distance(p, q) - data.distance(p, c.head) - inner - data.distance(c.tail, q);
                blocks.push_back(c);
            }
        }
        return blocks;
    }

    /**
     * @brief Best insertion of block u into route `to` deprived of its block w.
     *
     * Same top-k scheme as insertReplacing, with four cached slots because removing a
     * block of up to two customers can destroy more slots (those between start and end).
     */
    static Placement insertBlock(const EchelonData& data, Block& u, const Side& to, const Block& w) {
        if (!u.done) {
            // Maintain the four cheapest placements, sorted ascending (insertion sort).
            for (int q = 0; q <= to.n; ++q) {
                const int a = q == 0 ? to.source : to.id[q - 1];
                const int b = q == to.n ? to.source : to.id[q];
                const Placement c = placeBlock(data, a, b, u, q);
                if (c.cost >= u.top.back().cost) continue;
                int k = static_cast<int>(u.top.size()) - 1;
                for (; k > 0 && c.cost < u.top[k - 1].cost; --k) u.top[k] = u.top[k - 1];
                u.top[k] = c;
            }
            u.done = true;
        }

        // The merged slot left where block w stood.
        const int end = w.start + w.len;
        Placement best = placeBlock(data, to.prev(w.start), to.next(end - 1), u, w.start);

        // First cached slot not touching w; later positions shift by the block length.
        for (const Placement& s : u.top) {
            if (s.pos < 0) break;
            if (s.pos >= w.start && s.pos <= end) continue;
            if (s.cost < best.cost) best = {s.cost, s.pos < w.start ? s.pos : s.pos - w.len, s.rev};
            break;
        }
        return best;
    }

    /**
     * @brief Best 2-1, 1-2 or 2-2 SWAP* of the pair; applied if strictly improving.
     *
     * 1-1 exchanges are skipped (handled by swapStar). Candidates are compared by
     * CostViol, as in swapStar.
     *
     * @return true if the routes were modified.
     */
    static bool blockSwap(
        const EchelonData& data, Route<int>& routeA, Route<int>& routeB, const Side& A, const Side& B
    ) {
        const int capacity = data.vehicleCapacity;
        std::vector<Block> blocksA = blocksOf(data, A), blocksB = blocksOf(data, B);
        CostViol best(-MIN_GAIN, routeA.costViol.violation + routeB.costViol.violation);
        const Block *bu = nullptr, *bv = nullptr;
        Placement slotU, slotV;

        for (Block& u : blocksA) {
            for (Block& v : blocksB) {
                if (u.len == 1 && v.len == 1) continue;  // covered by the 1-1 SWAP*

                const int viol = std::max(0, A.load - u.load + v.load - capacity) +
                                 std::max(0, B.load - v.load + u.load - capacity);
                if (viol > best.violation) continue;

                const double removal = u.gain + v.gain;
                if (viol == best.violation && removal >= best.cost) continue;

                const Placement inB = insertBlock(data, u, B, v);
                if (viol == best.violation && removal + inB.cost >= best.cost) continue;

                const Placement inA = insertBlock(data, v, A, u);
                const CostViol cand(removal + inB.cost + inA.cost, viol);
                if (cand < best) {
                    best = cand;
                    bu = &u;
                    bv = &v;
                    slotU = inB;
                    slotV = inA;
                }
            }
        }
        if (bu == nullptr) return false;

        // Rebuild a route: drop its outgoing block, insert the incoming one (reversed if needed).
        auto rebuild = [&](Route<int>& route, const Side& own, const Block& out, const Side& other,
                           const Block& in, const Placement& at) {
            std::vector<int> seq = own.id;
            seq.erase(seq.begin() + out.start, seq.begin() + out.start + out.len);
            std::vector<int> part(other.id.begin() + in.start, other.id.begin() + in.start + in.len);
            if (at.rev) std::reverse(part.begin(), part.end());
            seq.insert(seq.begin() + at.pos, part.begin(), part.end());
            route.clear();
            for (int x : seq) route.push_back(x);
            route.syncStats(data);
        };
        rebuild(routeA, A, *bu, B, *bv, slotV);
        rebuild(routeB, B, *bv, A, *bu, slotU);
        return true;
    }

    /**
     * @brief Cyclic and three-route exchanges: x_i enters Y in place of y_j, and y_j is relocated.
     *
     * (a) y_j goes to the cheapest feasible slot of a third route (2 customers change route
     *     besides the pair: a three-route cyclic exchange X -> Y -> third).
     * (b) y_j replaces a customer z among its nearest neighbours in a third route, and z
     *     moves into X (in place of x_i): X -> Y -> Z -> X.
     * Capacity is respected on every route. The best move found so far is kept in `plan`
     * and only strictly better cost changes replace it.
     *
     * @param sol Echelon solution (read only).
     * @param X Route that gives x_i to Y.
     * @param Y Route receiving x_i.
     * @param plan Incumbent compound move, updated in place.
     */
    void cycles(const EchelonData& data, const EchelonSolution<int>& sol, Side& X, Side& Y, Plan& plan) const {
        const int capacity = data.vehicleCapacity;
        for (int i = 0; i < X.n; ++i) {
            for (int j = 0; j < Y.n; ++j) {
                // Y must be able to hold x_i after losing y_j.
                if (Y.load - Y.dem[j] + X.dem[i] > capacity) continue;

                // Bounds: insertion costs are >= 0, so partial sums only grow.
                const double removal = X.gain[i] + Y.gain[j];
                if (removal >= plan.delta) continue;

                const Slot in = insertReplacing(data, X, i, Y, j);
                const double partial = removal + in.cost;
                if (partial >= plan.delta) continue;

                // (a) y_j to the cheapest slot of a third route.
                const Slot& e = external(data, sol, Y, j, X.r, Y.r);
                if (e.route >= 0 && partial + e.cost < plan.delta) {
                    plan.delta = partial + e.cost;
                    plan.count = 3;
                    plan.route = {X.r, Y.r, static_cast<size_t>(e.route)};
                    plan.seq[0] = replaced(X.id, i, -1, 0);
                    plan.seq[1] = replaced(Y.id, j, X.id[i], in.pos);
                    plan.seq[2].assign(sol[e.route].begin(), sol[e.route].end());
                    plan.seq[2].insert(plan.seq[2].begin() + e.pos, Y.id[j]);
                }

                // (b) y_j replaces a close customer z of a third route; z moves into X.
                const int y = Y.id[j];
                int seen = 0;
                for (int z : data.neighborsByDistance[y]) {
                    if (seen >= CHAIN_NEIGHBOURS) break;
                    if (z == y || z < 0 || z >= static_cast<int>(where.size())) continue;
                    const Location at = where[z];
                    if (at.route < 0) continue;
                    ++seen;

                    const size_t rz = static_cast<size_t>(at.route);
                    if (rz == X.r || rz == Y.r) continue;

                    // Capacity of the third route (y_j replaces z) and of X (z replaces x_i).
                    const auto& third = sol[rz];
                    const int demZ = data.getDeliveredDemand(third[at.pos]);
                    if (third.load() - demZ + Y.dem[j] > capacity) continue;
                    if (X.load - X.dem[i] + demZ > capacity) continue;

                    // Saving from removing z from its route.
                    const int n = static_cast<int>(third.size());
                    const int p = at.pos == 0 ? third.source : third[at.pos - 1];
                    const int q = at.pos + 1 == n ? third.source : third[at.pos + 1];
                    const double base = partial - detour(data, p, z, q);
                    if (base >= plan.delta) continue;

                    // z into X (without x_i), then y into the third route (without z).
                    const Slot back = scan(data, X.source, X.id, z, i);
                    if (base + back.cost >= plan.delta) continue;

                    buffer.assign(third.begin(), third.end());
                    const Slot fwd = scan(data, third.source, buffer, y, at.pos);
                    const double delta = base + back.cost + fwd.cost;
                    if (delta >= plan.delta) continue;

                    plan.delta = delta;
                    plan.count = 3;
                    plan.route = {X.r, Y.r, rz};
                    plan.seq[0] = replaced(X.id, i, z, back.pos);
                    plan.seq[1] = replaced(Y.id, j, X.id[i], in.pos);
                    plan.seq[2] = replaced(buffer, at.pos, y, fwd.pos);
                }
            }
        }
    }

    /**
     * @brief Capacity-blocked exchange x_i <-> y_j that overloads Y only; a customer of Y is ejected.
     *
     * The plain swap is infeasible because Y would exceed capacity by `excess`. Another
     * customer w of Y with demand >= excess is removed from Y and placed either in X
     * (after the swap, if it fits) or in the cheapest slot of a third route.
     * The incumbent `plan.delta` is compared against the swap cost minus the largest
     * possible ejection saving (Y.maxSaving) as an optimistic bound.
     *
     * @param sol Echelon solution (read only).
     * @param X Route that stays within capacity after the swap.
     * @param Y Route that would be overloaded by the swap.
     * @param plan Incumbent compound move, updated in place.
     */
    static void blocked(const EchelonData& data, const EchelonSolution<int>& sol, Side& X, Side& Y, Plan& plan) {
        const int capacity = data.vehicleCapacity;
        for (int i = 0; i < X.n; ++i) {
            for (int j = 0; j < Y.n; ++j) {
                const int excess = Y.load - Y.dem[j] + X.dem[i] - capacity;
                const int loadX = X.load - X.dem[i] + Y.dem[j];
                if (excess <= 0 || loadX > capacity) continue;

                // Optimistic bounds: the ejection can save at most Y.maxSaving.
                const double removal = X.gain[i] + Y.gain[j];
                if (removal >= plan.delta + Y.maxSaving) continue;

                const Slot u = insertReplacing(data, X, i, Y, j);
                if (removal + u.cost >= plan.delta + Y.maxSaving) continue;

                const Slot v = insertReplacing(data, Y, j, X, i);
                const double swapDelta = removal + u.cost + v.cost;
                if (swapDelta >= plan.delta + Y.maxSaving) continue;

                // Routes after the exchange (before the ejection).
                const std::vector<int> newY = replaced(Y.id, j, X.id[i], u.pos);
                const std::vector<int> newX = replaced(X.id, i, Y.id[j], v.pos);

                for (int k = 0; k < Y.n; ++k) {
                    // The ejected customer must relieve the excess.
                    if (k == j || Y.dem[k] < excess) continue;

                    int p = k < j ? k : k - 1;  // position of y_k in the exchanged sequence
                    if (p >= u.pos) ++p;

                    // Saving from ejecting w from the exchanged route Y.
                    const int w = Y.id[k];
                    const int prev = p == 0 ? Y.source : newY[p - 1];
                    const int next = p + 1 == Y.n ? Y.source : newY[p + 1];
                    const double delta = swapDelta - detour(data, prev, w, next);
                    if (delta >= plan.delta) continue;

                    // Destination of w: X (if it fits after the swap) or a third route.
                    Slot in;
                    if (loadX + Y.dem[k] <= capacity) {  // w follows y_j into X
                        in = scan(data, X.source, newX, w, -1);
                        in.route = static_cast<int>(X.r);
                    }
                    const Slot& e = external(data, sol, Y, k, X.r, Y.r);
                    if (e.route >= 0 && e.cost < in.cost) in = e;
                    if (in.route < 0 || delta + in.cost >= plan.delta) continue;

                    plan.delta = delta + in.cost;
                    plan.route = {X.r, Y.r, static_cast<size_t>(in.route)};
                    plan.seq[0] = newX;
                    plan.seq[1] = replaced(newY, p, -1, 0);
                    if (static_cast<size_t>(in.route) == X.r) {
                        plan.count = 2;
                        plan.seq[0].insert(plan.seq[0].begin() + in.pos, w);
                    } else {
                        plan.count = 3;
                        plan.seq[2].assign(sol[in.route].begin(), sol[in.route].end());
                        plan.seq[2].insert(plan.seq[2].begin() + in.pos, w);
                    }
                }
            }
        }
    }

    /** Some customer of X has a customer of Y among its nearest routed customers. */
    bool adjacent(const EchelonData& data, const Side& X, const Side& Y) const {
        for (int x : X.id) {
            int seen = 0;
            for (int z : data.neighborsByDistance[x]) {
                if (seen >= NEAR_NEIGHBOURS) break;
                if (z == x || z < 0 || z >= static_cast<int>(where.size())) continue;
                const int r = where[z].route;
                if (r < 0) continue;  // not routed: does not count as a neighbour
                if (static_cast<size_t>(r) == Y.r) return true;
                ++seen;
            }
        }
        return false;
    }

    /**
     * @brief Search compound moves (cyclic, three-route, capacity-blocked) for the pair A, B.
     *
     * Builds the customer location map, requires the routes to be geometrically
     * adjacent, collects the best plan over all move generators in both directions and
     * applies it if one improves the cost.
     *
     * @return true if the solution was modified.
     */
    bool eject(const EchelonData& data, EchelonSolution<int>& sol, Side& A, Side& B) const {
        where.assign(data.destinations.back() + 1, Location{});
        for (size_t r = 0; r < sol.size(); ++r) {
            for (size_t i = 0; i < sol[r].size(); ++i) {
                where[sol[r][i]] = {static_cast<int>(r), static_cast<int>(i)};
            }
        }
        if (!adjacent(data, A, B) && !adjacent(data, B, A)) return false;

        Plan plan;
        cycles(data, sol, A, B, plan);
        cycles(data, sol, B, A, plan);
        blocked(data, sol, A, B, plan);
        blocked(data, sol, B, A, plan);
        if (plan.count == 0) return false;

        // Write back the new sequences of the 2 or 3 affected routes.
        for (int k = 0; k < plan.count; ++k) {
            auto& route = sol[plan.route[k]];
            route.clear();
            for (int x : plan.seq[k]) route.push_back(x);
            route.syncStats(data);
        }
        return true;
    }

    /** @brief 64-bit mixing step (splitmix64 finaliser) used to hash routes. */
    static uint64_t mix(uint64_t h, uint64_t x) {
        x += 0x9e3779b97f4a7c15ULL + h;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }

    /** @brief Hash of a route's source and customer sequence (order sensitive). */
    static uint64_t routeHash(const Route<int>& route) {
        uint64_t h = mix(0, static_cast<uint64_t>(route.source));
        for (int v : route) h = mix(h, static_cast<uint64_t>(v));
        return h;
    }

    /** @brief Add a key to a failure memo, flushing the memo first if it is full. */
    static void remember(std::unordered_set<uint64_t>& memo, uint64_t key) {
        if (memo.size() >= MEMO_LIMIT) memo.clear();
        memo.insert(key);
    }

    /**
     * @brief Explore the route pair (r1, r2): SWAP*, block SWAP*, then compound moves.
     *
     * First-echelon routes (FeVertex, split deliveries) only get the plain SWAP*.
     * Second-echelon routes use the memos: a pair whose direct search failed is not
     * searched again until one of its routes changes; compound moves are tried only when
     * both routes are feasible, and are memoised on the whole echelon solution.
     *
     * @return true if the solution was improved.
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &routeA = sol[r1], &routeB = sol[r2];
        if (routeA.empty() || routeB.empty()) return false;

        if constexpr (std::is_same_v<V, int>) {
            // Memos are only valid for one instance.
            if (memoData != &data) {
                directFailed.clear();
                ejectFailed.clear();
                memoData = &data;
            }

            // Key of the pair, independent of the order of the two routes.
            const uint64_t ha = routeHash(routeA), hb = routeHash(routeB);
            const uint64_t pairKey = mix(std::min(ha, hb), std::max(ha, hb));
            const bool skipDirect = directFailed.contains(pairKey);
            const bool canEject = routeA.costViol.violation + routeB.costViol.violation == 0 && sol.size() > 2;

            // Compound moves may involve a third route: key on the whole solution.
            uint64_t fullKey = 0;
            if (canEject) {
                uint64_t total = 0;  // independent of the route order
                for (const auto& route : sol) {
                    if (!route.empty()) total += routeHash(route);
                }
                fullKey = mix(pairKey, total);
                if (skipDirect && ejectFailed.contains(fullKey)) return false;
            } else if (skipDirect) {
                return false;
            }

            load(data, routeA, r1, sideA);
            load(data, routeB, r2, sideB);

            if (!skipDirect) {
                if (swapStar(data, routeA, routeB, sideA, sideB)) return true;
                if (blockSwap(data, routeA, routeB, sideA, sideB)) return true;
                remember(directFailed, pairKey);
            }

            if (!canEject) return false;
            if (eject(data, sol, sideA, sideB)) return true;
            remember(ejectFailed, fullKey);
            return false;
        } else {
            load(data, routeA, r1, sideA);
            load(data, routeB, r2, sideB);
            return swapStar(data, routeA, routeB, sideA, sideB);
        }
    }

    bool symmetric() const override { return true; }

    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }

    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        return explore<int>(data, sol, r1, r2);
    }

   private:
    mutable Side sideA, sideB;            // scratch views, reused between calls
    mutable std::vector<Location> where;  // route and position of every customer
    mutable std::vector<int> buffer;      // scratch copy of a third route
    mutable std::unordered_set<uint64_t> directFailed, ejectFailed;  // failure memos (pair / whole solution)
    mutable const EchelonData* memoData = nullptr;  // instance the memos belong to
};
