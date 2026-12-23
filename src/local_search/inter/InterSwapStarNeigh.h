#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <type_traits>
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
 * When `data.metricDistances` is true (symmetric triangle-inequality distances), exact
 * anchor-based tour-length lower bounds prune hopeless single-customer, block, cyclic,
 * and capacity-blocked pairs before evaluating insertion positions. Non-metric inputs
 * bypass all triangle-inequality bounds and evaluate moves without metric pruning.
 *
 * No search history is kept across calls: only read-only instance adjacency bitsets,
 * self-validated customer location hints, and reusable scratch buffers are held.
 */
struct InterSwapStarNeigh : public InterNeighborhood {
    /** Minimum cost improvement for a move to be accepted (shared with `InterReinsertionNeigh<1>`). */
    static constexpr double MIN_GAIN = CHAIN_MIN_GAIN;

    /** Floating-point tolerance on triangle-inequality lower bounds. */
    static constexpr double FLOOR_EPS = 1e-9;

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
            if (c < s[0].cost) {
                s[2] = s[1];
                s[1] = s[0];
                s[0] = {c, q};
            } else if (c < s[1].cost) {
                s[2] = s[1];
                s[1] = {c, q};
            } else if (c < s[2].cost) {
                s[2] = {c, q};
            }
        }
    };

    /** One route of the explored pair, with precomputed arc lengths, metric floors, and lazy insertion caches. */
    struct Side {
        size_t r = 0;                // route index in the echelon solution
        int source = 0, load = 0, n = 0;
        std::vector<int> id, dem;    // customer ids and delivered demands, in route order
        std::vector<double> gain;    // cost change of removing each customer (<= 0 for metric costs)
        std::vector<double> edge;    // lengths of the n+1 arcs of the route
        std::vector<double> bridge;  // length of the arc closing the gap left by each customer
        double maxSaving = 0.0;      // largest saving obtained by removing any single customer
        int maxDem = 0;              // largest customer demand in the route
        double len = 0.0;            // total route length
        int w1 = -1, w2 = -1;        // positions of the two customers farthest from the source
        double dw1 = 0.0, dw2 = 0.0;            // distances from source to id[w1] and id[w2]
        std::vector<std::array<double, 3>> fl;  // length-change floors entering the other route (anchor w1 / w2 / none)
        std::vector<std::array<double, 3>> far;  // distances to other source and via its two anchors (for block floors)
        std::vector<int> live;       // indices in this route that can still participate in an improving move
        std::vector<Top3> top;       // insertions into the other route of the pair
        std::vector<Slot> ext;       // best feasible insertion into a third route (or lower bound when extDone == 2)
        std::vector<char> extDone;   // 0: uncomputed, 1: exact slot cached, 2: proven >= ext[i].cost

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

    /** Lightweight summary of a two-customer block used to check whether block SWAP* can improve. */
    struct Duo {
        int start = 0, load = 0;
        double gain = 0.0;
        std::array<double, 3> fl{};
    };

    /** Candidate third-route customer z that y_j may replace in a three-route cycle X -> Y -> Z -> X. */
    struct Exit3 {
        int z = -1, route = -1, pos = -1, dem = 0;
        double save = 0.0;  // saving from removing z from its third route
        double dT = 0.0;    // metric lower bound on the length change of the third route
        double f0 = 0.0;    // metric floor on X's change when z enters and anchor w1 stays
        double f1 = 0.0;    // metric floor on X's change when z enters and anchor w1 leaves
    };

    /** Pre-filtered third-route exit candidates for a single customer y_j of Y. */
    struct Exits {
        bool done = false;
        double best = 0.0;
        std::vector<Exit3> list;
    };

    /** Candidate third route with spare capacity for relocating a customer in compound moves. */
    struct OpenRoute {
        int route = -1, room = 0, source = 0;
        double len = 0.0;
    };

    /** Surviving (x_i -> Y in place of y_j) pair collected in stage 1 of cycles(). */
    struct CyclePair {
        double partial = 0.0;
        int i = 0, j = 0, pos = 0;
    };

    /** Insertion position of a block; rev: the block is traversed backwards. */
    struct Placement {
        double cost = std::numeric_limits<double>::max();
        int pos = -1;
        bool rev = false;
    };

    /** One or two consecutive customers of a route, moved as a unit. */
    struct Block {
        int start = 0, len = 1, head = 0, tail = 0, load = 0;
        double gain = 0.0;               // cost change of removing the block
        double inner = 0.0;              // length of the arc inside a two-customer block
        bool done = false;               // whether top has been computed
        std::array<double, 3> fl{};      // metric length-change floors entering the other route
        std::array<Placement, 4> top{};  // cheapest insertions into the other route
    };

    /** @brief Cost of inserting x between consecutive vertices a and b. */
    static double detour(const EchelonData& data, int a, int x, int b) {
        return data.distance(a, x) + data.distance(x, b) - data.distance(a, b);
    }

    /**
     * @brief Fill a Side view from a route: ids, demands, arc lengths, removal gains, anchors, and empty caches.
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
        v.edge.resize(v.n + 1);
        v.bridge.resize(v.n);
        v.maxSaving = 0.0;
        v.maxDem = 0;

        for (int i = 0; i < v.n; ++i) {
            v.id[i] = route.id(i);
            v.dem[i] = data.getDeliveredDemand(route[i]);
            v.maxDem = std::max(v.maxDem, v.dem[i]);
        }

        v.len = 0.0;
        for (int q = 0; q <= v.n; ++q) {
            v.edge[q] = data.distance(q == 0 ? v.source : v.id[q - 1], q == v.n ? v.source : v.id[q]);
            v.len += v.edge[q];
        }

        for (int i = 0; i < v.n; ++i) {
            // Removing i saves its detour: the gain is the (negative) cost change for metric distances.
            v.bridge[i] = data.distance(v.prev(i), v.next(i));
            v.gain[i] = -(v.edge[i] + v.edge[i + 1] - v.bridge[i]);
            v.maxSaving = std::max(v.maxSaving, -v.gain[i]);
        }

        // Identify the two customers farthest from the route's source (anchors for metric length floors).
        v.w1 = v.w2 = -1;
        v.dw1 = v.dw2 = -1.0;
        if (data.metricDistances) {
            const double* ds = data.distances[v.source].data();
            for (int i = 0; i < v.n; ++i) {
                const double d = ds[v.id[i]];
                if (d > v.dw1) {
                    v.w2 = v.w1;
                    v.dw2 = v.dw1;
                    v.w1 = i;
                    v.dw1 = d;
                } else if (d > v.dw2) {
                    v.w2 = i;
                    v.dw2 = d;
                }
            }
        }

        // Reset lazy insertion flags without reallocating vectors.
        if (static_cast<int>(v.top.size()) < v.n) {
            v.top.resize(v.n);
            v.ext.resize(v.n);
            v.extDone.resize(v.n);
        }
        for (int i = 0; i < v.n; ++i) {
            v.top[i].done = false;
            v.extDone[i] = 0;
        }
    }

    /**
     * @brief Precompute exact metric length-change floors for each customer of `from` entering `to`.
     *
     * By triangle inequality, any tour visiting `to.source`, inserted customer x, and a kept
     * anchor w of `to` has length at least d(s, x) + d(x, w) + d(w, s). Storing floors against
     * both farthest anchors (w1, w2) and the empty-route tour (2 d(s, x)) gives an O(1) lower
     * bound regardless of which customer or block leaves `to`.
     */
    static void fillFloors(const EchelonData& data, Side& from, const Side& to) {
        from.fl.resize(from.n);
        from.far.resize(from.n);
        const double* ds = data.distances[to.source].data();
        const double* d1 = data.distances[to.id[to.w1]].data();
        const double* d2 = to.w2 >= 0 ? data.distances[to.id[to.w2]].data() : ds;
        const double dw2 = to.w2 >= 0 ? to.dw2 : 0.0;
        for (int i = 0; i < from.n; ++i) {
            const int x = from.id[i];
            const double s0 = ds[x];
            const double s1 = d1[x] + to.dw1;
            const double s2 = d2[x] + dw2;
            const double a = s0 - to.len;
            from.far[i] = {s0, s1, s2};
            from.fl[i] = {a + s1, a + s2, a + s0};
        }
    }

    /**
     * @brief Populate `from.live` with customers that can participate in an improving move.
     *
     * For metric distances on feasible routes, insertion costs are non-negative so any move
     * sending customer i into `to` has total cost change at least gain[i] + min(fl[i][0], fl[i][1]).
     */
    static void fillLive(Side& from, bool metric) {
        from.live.clear();
        for (int i = 0; i < from.n; ++i) {
            if (!metric || from.gain[i] + std::min(from.fl[i][0], from.fl[i][1]) < -MIN_GAIN + FLOOR_EPS) {
                from.live.push_back(i);
            }
        }
    }

    /** @brief Metric floor of the length change of `to` when `from[i]` enters and `to[j]` leaves. */
    static double floorAt(const std::array<double, 3>& f, const Side& to, int j) { return j == to.w1 ? f[1] : f[0]; }

    /** @brief Metric floor of the length change of `to` when a two-customer block at `start` leaves `to`. */
    static double duoFloor(const std::array<double, 3>& f, const Side& to, int start) {
        const bool removesW1 = to.w1 == start || to.w1 == start + 1;
        if (!removesW1) return f[0];
        return (to.w2 == start || to.w2 == start + 1) ? f[2] : f[1];
    }

    /** @brief Build surviving two-customer block summaries of `from` for pre-filtering blockSwap(). */
    static void fillDuos(const EchelonData& data, const Side& from, const Side& to, std::vector<Duo>& out) {
        out.clear();
        for (int k = 0; k + 2 <= from.n; ++k) {
            const auto& h = from.far[k];
            const auto& t = from.far[k + 1];
            const double c = from.edge[k + 1] - to.len;
            const double f2 = c + h[0] + t[0];
            const double gain =
                data.distance(from.prev(k), from.next(k + 1)) - from.edge[k] - from.edge[k + 1] - from.edge[k + 2];
            if (gain + f2 >= -MIN_GAIN + FLOOR_EPS) continue;  // f2 is the weakest (empty-anchor) floor
            const double f0 = c + std::min(h[0] + t[1], t[0] + h[1]);
            const double f1 = c + std::min(h[0] + t[2], t[0] + h[2]);
            out.push_back({k, from.dem[k] + from.dem[k + 1], gain, {f0, f1, f2}});
        }
    }

    /**
     * @brief Exact metric pre-check for feasible 2-1, 1-2, and 2-2 block exchanges.
     *
     * Returning false proves that no improving block SWAP* move exists between feasible routes A and B,
     * avoiding full block construction and placement caching on 80-87% of calls.
     */
    bool blockCandidate(const EchelonData& data, const Side& A, const Side& B) const {
        const int cap = data.vehicleCapacity;
        fillDuos(data, A, B, duosA);
        fillDuos(data, B, A, duosB);
        const double lim = -MIN_GAIN + FLOOR_EPS;
        const int roomA = cap - A.load;
        const int roomB = cap - B.load;

        auto oneTwo = [&](const Side& P, const Side& Q, int roomP, int roomQ, const std::vector<Duo>& duos) {
            if (duos.empty()) return false;
            for (int i = 0; i < P.n; ++i) {
                if (P.gain[i] + P.fl[i][2] >= lim) continue;
                for (const Duo& v : duos) {
                    const int d = v.load - P.dem[i];
                    if (d > roomP || -d > roomQ) continue;
                    const double bound = std::max(duoFloor(P.fl[i], Q, v.start), v.gain) +
                                         std::max(i == P.w1 ? v.fl[1] : v.fl[0], P.gain[i]);
                    if (bound < lim) return true;
                }
            }
            return false;
        };

        if (oneTwo(A, B, roomA, roomB, duosB) || oneTwo(B, A, roomB, roomA, duosA)) return true;

        for (const Duo& u : duosA) {
            for (const Duo& v : duosB) {
                const int d = v.load - u.load;
                if (d > roomA || -d > roomB) continue;
                const double bound =
                    std::max(duoFloor(u.fl, B, v.start), v.gain) + std::max(duoFloor(v.fl, A, u.start), u.gain);
                if (bound < lim) return true;
            }
        }
        return false;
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
        const double* dx = data.distances[from.id[i]].data();
        Top3& top = from.top[i];

        if (!top.done) {
            top = Top3{};
            int a = to.source;
            for (int q = 0; q <= to.n; ++q) {
                const int b = q == to.n ? to.source : to.id[q];
                top.add(dx[a] + dx[b] - to.edge[q], q);
                a = b;
            }
            top.done = true;
        }

        // The slot created by closing the gap left by w.
        Slot best{dx[to.prev(w)] + dx[to.next(w)] - to.bridge[w], w};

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
    template <typename Seq>
    static Slot scan(const EchelonData& data, int source, const Seq& seq, int x, int skip) {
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

    /**
     * @brief Write seq into `result` without position `out` (if >= 0), then insert `in`
     *        (if >= 0) at `pos` (indexed after the removal).
     */
    template <typename Seq>
    static void replaced(std::vector<int>& result, const Seq& seq, int out, int in, int pos) {
        result.assign(seq.begin(), seq.end());
        if (out >= 0) result.erase(result.begin() + out);
        if (in >= 0) result.insert(result.begin() + pos, in);
    }

    /**
     * @brief Return the current route and position of customer z in `sol`, validating the hint on use.
     *
     * A single stale hint triggers one linear rebuild of `where` per compound-move call,
     * eliminating cross-call route snapshots and per-call synchronization scans.
     */
    Location locate(const EchelonSolution<int>& sol, int z) const {
        if (z < 0 || z >= static_cast<int>(where.size())) return Location{};
        const Location h = where[z];
        if (h.route >= 0 && h.route < static_cast<int>(sol.size()) && h.pos < static_cast<int>(sol[h.route].size()) &&
            sol[h.route][h.pos] == z) {
            return h;
        }
        if (!located) {
            located = true;
            std::fill(where.begin(), where.end(), Location{});
            for (size_t r = 0; r < sol.size(); ++r) {
                for (size_t i = 0; i < sol[r].size(); ++i) {
                    const int c = sol[r][i];
                    if (c >= 0 && c < static_cast<int>(where.size())) {
                        where[c] = {static_cast<int>(r), static_cast<int>(i)};
                    }
                }
            }
            return where[z];
        }
        return Location{};
    }

    /**
     * @brief Cheapest feasible insertion of customer i of `side` into any third route with cost < `cap`.
     *
     * Third routes with enough spare capacity for at least one customer of the pair are collected
     * lazily once per compound-move call. When `data.metricDistances` is true, routes whose
     * round-trip floor `2 d(source, x) - len` cannot beat the current best are skipped without scanning.
     * Returns an empty slot (`route == -1`) if no third-route insertion improves below `cap`.
     */
    Slot external(
        const EchelonData& data, const EchelonSolution<int>& sol, Side& side, int i, size_t r1, size_t r2, double cap
    ) const {
        if (!listed) {
            listed = true;
            open.clear();
            for (size_t r = 0; r < sol.size(); ++r) {
                if (r == r1 || r == r2 || sol[r].empty()) continue;
                const int room = data.vehicleCapacity - sol[r].load();
                if (room >= minDem) {
                    open.push_back({static_cast<int>(r), room, sol[r].source, sol[r].costViol.cost});
                }
            }
        }

        Slot& e = side.ext[i];
        if (side.extDone[i] == 1) return e;
        if (side.extDone[i] == 2 && cap <= e.cost) return Slot{};

        const bool metric = data.metricDistances;
        const double* dx = data.distances[side.id[i]].data();
        Slot best{cap, -1, -1};
        for (const OpenRoute& o : open) {
            if (o.room < side.dem[i]) continue;
            if (metric && 2.0 * dx[o.source] - o.len >= best.cost + FLOOR_EPS) continue;
            const auto& route = sol[o.route];
            const int n = static_cast<int>(route.size());
            int a = route.source;
            for (int q = 0; q <= n; ++q) {
                const int b = q == n ? route.source : route[q];
                const double cost = dx[a] + dx[b] - data.distance(a, b);
                if (cost < best.cost) best = {cost, q, o.route};
                a = b;
            }
        }

        e = best;
        side.extDone[i] = best.route >= 0 ? 1 : 2;
        return best.route >= 0 ? best : Slot{};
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
        const bool metric = data.metricDistances;
        CostViol best(-MIN_GAIN, routeA.costViol.violation + routeB.costViol.violation);
        int bu = -1, bv = -1, posU = -1, posV = -1;

        const bool feasible = best.violation == 0;
        for (int i = 0; i < A.n; ++i) {
            if (metric && feasible && A.gain[i] + std::min(A.fl[i][0], A.fl[i][1]) >= -MIN_GAIN + FLOOR_EPS) {
                continue;
            }
            for (int j = 0; j < B.n; ++j) {
                if (metric && feasible && B.gain[j] + std::min(B.fl[j][0], B.fl[j][1]) >= -MIN_GAIN + FLOOR_EPS) {
                    continue;
                }

                // Violation of the two routes after exchanging the customers.
                const int viol = std::max(0, A.load - A.dem[i] + B.dem[j] - capacity) +
                                 std::max(0, B.load - B.dem[j] + A.dem[i] - capacity);

                // Violation is compared first: a worse violation can never win.
                if (viol > best.violation) continue;

                // For metric costs, insertion costs are >= 0 and anchor floors lower-bound each route's change.
                const double removal = A.gain[i] + B.gain[j];
                if (metric && viol == best.violation) {
                    if (removal >= best.cost) continue;
                    const double bound =
                        std::max(floorAt(A.fl[i], B, j), B.gain[j]) + std::max(floorAt(B.fl[j], A, i), A.gain[i]);
                    if (bound >= best.cost + FLOOR_EPS) continue;
                }

                const Slot u = insertReplacing(data, A, i, B, j);
                if (metric && viol == best.violation) {
                    if (removal + u.cost >= best.cost) continue;
                    if (B.gain[j] + u.cost + floorAt(B.fl[j], A, i) >= best.cost + FLOOR_EPS) continue;
                }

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

    /**
     * @brief Cost of inserting block u between a and b (arc length ab), in the cheaper orientation.
     * @param pos Position index reported in the result.
     */
    static Placement placeBlock(const EchelonData& data, int a, int b, double ab, const Block& u, int pos) {
        const double* dh = data.distances[u.head].data();
        if (u.len == 1) return {dh[a] + dh[b] - ab, pos, false};

        const double* dt = data.distances[u.tail].data();
        const double fwd = dh[a] + dt[b];
        const double bwd = dt[a] + dh[b];
        const double base = u.inner - ab;
        return {std::min(fwd, bwd) + base, pos, bwd < fwd};
    }

    /** @brief Fill `blocks` with all one- and two-customer blocks of a side, with load and removal gain. */
    static void blocksOf(const EchelonData& data, const Side& s, std::vector<Block>& blocks) {
        blocks.clear();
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
                c.inner = len == 2 ? s.edge[start + 1] : 0.0;
                c.gain = data.distance(p, q) - s.edge[start] - c.inner - s.edge[start + len];
                blocks.push_back(c);
            }
        }
    }

    /** @brief Populate metric length-change floors for each block of `from` entering `to`. */
    static void fillBlockFloors(const EchelonData& data, std::vector<Block>& bs, const Side& from, const Side& to) {
        const double* ds = data.distances[to.source].data();
        for (Block& u : bs) {
            if (u.len == 1) {
                u.fl = from.fl[u.start];
                continue;
            }
            const double* dh = data.distances[u.head].data();
            const double* dt = data.distances[u.tail].data();
            const double c = u.inner - to.len;
            const double sh = ds[u.head];
            const double st = ds[u.tail];
            auto anchorFloor = [&](int w, double dw) {
                const int x = to.id[w];
                return c + dw + std::min(sh + dt[x], st + dh[x]);
            };
            u.fl[2] = c + sh + st;
            u.fl[0] = anchorFloor(to.w1, to.dw1);
            u.fl[1] = to.w2 >= 0 ? anchorFloor(to.w2, to.dw2) : u.fl[2];
        }
    }

    /** @brief Metric floor of the length change of `to` when block `u` enters and block `w` leaves `to`. */
    static double blockFloorAt(const Block& u, const Side& to, const Block& w) {
        auto removed = [&](int p) { return p >= w.start && p < w.start + w.len; };
        if (!removed(to.w1)) return u.fl[0];
        return (to.w2 >= 0 && !removed(to.w2)) ? u.fl[1] : u.fl[2];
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
                const Placement c = placeBlock(data, a, b, to.edge[q], u, q);
                if (c.cost >= u.top.back().cost) continue;
                int k = static_cast<int>(u.top.size()) - 1;
                for (; k > 0 && c.cost < u.top[k - 1].cost; --k) u.top[k] = u.top[k - 1];
                u.top[k] = c;
            }
            u.done = true;
        }

        // The merged slot left where block w stood.
        const int end = w.start + w.len;
        const int a = to.prev(w.start), b = to.next(end - 1);
        const double ab = w.len == 1 ? to.bridge[w.start] : data.distance(a, b);
        Placement best = placeBlock(data, a, b, ab, u, w.start);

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
    bool blockSwap(
        const EchelonData& data, Route<int>& routeA, Route<int>& routeB, const Side& A, const Side& B
    ) const {
        const int capacity = data.vehicleCapacity;
        const bool metric = data.metricDistances;
        blocksOf(data, A, blocksA);
        blocksOf(data, B, blocksB);
        if (metric) {
            fillBlockFloors(data, blocksA, A, B);
            fillBlockFloors(data, blocksB, B, A);
        }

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
                double floorA = 0.0;
                if (metric && viol == best.violation) {
                    if (removal >= best.cost) continue;
                    floorA = blockFloorAt(v, A, u);
                    if (std::max(blockFloorAt(u, B, v), v.gain) + std::max(floorA, u.gain) >= best.cost + FLOOR_EPS) {
                        continue;
                    }
                }

                const Placement inB = insertBlock(data, u, B, v);
                if (metric && viol == best.violation) {
                    if (removal + inB.cost >= best.cost) continue;
                    if (v.gain + inB.cost + floorA >= best.cost + FLOOR_EPS) continue;
                }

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
        auto rebuild = [&](Route<int>& route,
                           const Side& own,
                           const Block& out,
                           const Side& other,
                           const Block& in,
                           const Placement& at) {
            sequence.assign(own.id.begin(), own.id.end());
            sequence.erase(sequence.begin() + out.start, sequence.begin() + out.start + out.len);
            sequence.insert(
                sequence.begin() + at.pos, other.id.begin() + in.start, other.id.begin() + in.start + in.len
            );
            if (at.rev) std::reverse(sequence.begin() + at.pos, sequence.begin() + at.pos + in.len);
            route.clear();
            for (int x : sequence) route.push_back(x);
            route.syncStats(data);
        };
        rebuild(routeA, A, *bu, B, *bv, slotV);
        rebuild(routeB, B, *bv, A, *bu, slotU);
        return true;
    }

    /**
     * @brief Cyclic and three-route exchanges: x_i enters Y in place of y_j, and y_j is relocated.
     *
     * Stage 1 collects all capacity-feasible pairs (i, j) whose partial cost change
     * (x_i leaves X, y_j leaves Y, x_i enters Y) improves on the current threshold, recording
     * the best partner i for each y_j to tighten the cost cap in external().
     * Stage 2 iterates collected pairs in the exact (i, j) order, testing:
     * (a) y_j to the cheapest feasible slot of a third route (X -> Y -> third);
     * (b) y_j replacing a close customer z of a third route while z moves into X (X -> Y -> Z -> X),
     *     collecting y_j's third-route candidates once per j with metric floors on X and the third route.
     *
     * @param sol Echelon solution (read only).
     * @param X Route that gives x_i to Y.
     * @param Y Route receiving x_i.
     * @param plan Incumbent compound move, updated in place.
     */
    void cycles(const EchelonData& data, const EchelonSolution<int>& sol, Side& X, Side& Y, Plan& plan, bool skipExit)
        const {
        const int capacity = data.vehicleCapacity;
        const bool metric = data.metricDistances;
        cyclePairs.clear();
        bestPartnerOf.assign(Y.n, -1);

        for (const int i : X.live) {
            for (int j = 0; j < Y.n; ++j) {
                if (Y.load - Y.dem[j] + X.dem[i] > capacity) continue;
                const double removal = X.gain[i] + Y.gain[j];
                if (metric) {
                    if (removal >= plan.delta) continue;
                    if (X.gain[i] + floorAt(X.fl[i], Y, j) >= plan.delta + FLOOR_EPS) continue;
                }
                const Slot in = insertReplacing(data, X, i, Y, j);
                const double partial = removal + in.cost;
                if (metric && partial >= plan.delta) continue;

                const int idx = static_cast<int>(cyclePairs.size());
                if (bestPartnerOf[j] < 0 || partial < cyclePairs[bestPartnerOf[j]].partial) bestPartnerOf[j] = idx;
                cyclePairs.push_back({partial, i, j, in.pos});
            }
        }
        if (cyclePairs.empty()) return;

        if (static_cast<int>(exits.size()) < Y.n) exits.resize(Y.n);
        for (int j = 0; j < Y.n; ++j) exits[j].done = false;
        int roomMaxX = 0;
        for (const CyclePair& p : cyclePairs) roomMaxX = std::max(roomMaxX, capacity - X.load + X.dem[p.i]);

        for (const CyclePair& pr : cyclePairs) {
            const int i = pr.i, j = pr.j;
            const int y = Y.id[j];
            const double dY = pr.partial - X.gain[i];
            const int roomX = capacity - X.load + X.dem[i];
            if (metric && pr.partial >= plan.delta) continue;

            // (a) y_j to the cheapest feasible slot of a third route; skipped if InterReinsertion<1>
            // already exhausted the same 3-route chain for this pair during the current explore() pass.
            if (!skipExit) {
                const double extCap =
                    metric ? (plan.delta - cyclePairs[bestPartnerOf[j]].partial) : std::numeric_limits<double>::max();
                const Slot e = external(data, sol, Y, j, X.r, Y.r, extCap);
                if (e.route >= 0 && pr.partial + e.cost < plan.delta) {
                    plan.delta = pr.partial + e.cost;
                    plan.count = 3;
                    plan.route = {X.r, Y.r, static_cast<size_t>(e.route)};
                    replaced(plan.seq[0], X.id, i, -1, 0);
                    replaced(plan.seq[1], Y.id, j, X.id[i], pr.pos);
                    replaced(plan.seq[2], sol[e.route], -1, y, e.pos);
                }
            }

            // (b) Collect third-route neighbour exits of y_j once per j.
            Exits& ex = exits[j];
            if (!ex.done) {
                ex.done = true;
                ex.list.clear();
                ex.best = 0.0;
                int seen = 0;
                for (int z : data.neighborsByDistance[y]) {
                    if (seen >= CHAIN_NEIGHBOURS) break;
                    if (z == y || z < 0 || z >= static_cast<int>(where.size())) continue;

                    const int demZ = data.demands[z];
                    if (demZ > roomMaxX) {
                        // Fast path: if the hint already confirms z is routed, count it without rebuilding hints.
                        const Location h = where[z];
                        if (h.route >= 0 && h.route < static_cast<int>(sol.size()) &&
                            h.pos < static_cast<int>(sol[h.route].size()) && sol[h.route][h.pos] == z) {
                            ++seen;
                            continue;
                        }
                    }

                    const Location at = locate(sol, z);
                    if (at.route < 0) continue;
                    ++seen;
                    if (demZ > roomMaxX) continue;

                    const size_t rz = static_cast<size_t>(at.route);
                    if (rz == X.r || rz == Y.r) continue;
                    const auto& third = sol[rz];
                    if (third.load() - demZ + Y.dem[j] > capacity) continue;

                    const int n = static_cast<int>(third.size());
                    const int p = at.pos == 0 ? third.source : third[at.pos - 1];
                    const int q = at.pos + 1 == n ? third.source : third[at.pos + 1];
                    const double* dz = data.distances[z].data();
                    const double saveZ = data.distance(p, z) + dz[q] - data.distance(p, q);
                    double dT = -saveZ;
                    double f0 = 0.0, f1 = 0.0;
                    if (metric) {
                        dT = std::max(2.0 * data.distances[y][third.source] - third.costViol.cost, -saveZ);
                        ex.best = std::min(ex.best, dT);
                        const double s = dz[X.source] - X.len;
                        f0 = s + dz[X.id[X.w1]] + X.dw1;
                        f1 = X.w2 >= 0 ? (s + dz[X.id[X.w2]] + X.dw2) : (s + dz[X.source]);
                    }
                    ex.list.push_back({z, at.route, at.pos, demZ, saveZ, dT, f0, f1});
                }
            }

            if (metric && pr.partial + ex.best >= plan.delta + FLOOR_EPS) continue;
            for (const Exit3& c : ex.list) {
                if (c.dem > roomX) continue;
                const double base = pr.partial - c.save;
                if (metric) {
                    if (base >= plan.delta) continue;
                    if (dY + std::max(i == X.w1 ? c.f1 : c.f0, X.gain[i]) + c.dT >= plan.delta + FLOOR_EPS) continue;
                }

                const auto& third = sol[static_cast<size_t>(c.route)];
                const Slot back = scan(data, X.source, X.id, c.z, i);
                if (metric && base + back.cost >= plan.delta) continue;

                const Slot fwd = scan(data, third.source, third, y, c.pos);
                const double delta = base + back.cost + fwd.cost;
                if (delta >= plan.delta) continue;

                plan.delta = delta;
                plan.count = 3;
                plan.route = {X.r, Y.r, static_cast<size_t>(c.route)};
                replaced(plan.seq[0], X.id, i, c.z, back.pos);
                replaced(plan.seq[1], Y.id, j, X.id[i], pr.pos);
                replaced(plan.seq[2], third, c.pos, y, fwd.pos);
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
    void blocked(const EchelonData& data, const EchelonSolution<int>& sol, Side& X, Side& Y, Plan& plan) const {
        const int capacity = data.vehicleCapacity;
        const bool metric = data.metricDistances;

        for (int i = 0; i < X.n; ++i) {
            for (int j = 0; j < Y.n; ++j) {
                const int excess = Y.load - Y.dem[j] + X.dem[i] - capacity;
                const int loadX = X.load - X.dem[i] + Y.dem[j];
                // No single ejection can relieve an overload larger than Y's heaviest customer.
                if (excess <= 0 || excess > Y.maxDem || loadX > capacity) continue;

                // Optimistic metric bounds: the ejection saves at most Y.maxSaving and Y keeps at least x_i.
                const double removal = X.gain[i] + Y.gain[j];
                if (metric) {
                    if (removal >= plan.delta + Y.maxSaving) continue;
                    const double bound =
                        std::max(X.fl[i][2], Y.gain[j] - Y.maxSaving) + std::max(floorAt(Y.fl[j], X, i), X.gain[i]);
                    if (bound >= plan.delta + FLOOR_EPS) continue;
                }

                const Slot u = insertReplacing(data, X, i, Y, j);
                if (metric && removal + u.cost >= plan.delta + Y.maxSaving) continue;

                const Slot v = insertReplacing(data, Y, j, X, i);
                const double swapDelta = removal + u.cost + v.cost;
                if (metric && swapDelta >= plan.delta + Y.maxSaving) continue;

                // View Y after the exchange (before the ejection) without allocating a copy.
                const auto exchanged = [&](int q) {
                    if (q == u.pos) return X.id[i];
                    const int t = q < u.pos ? q : q - 1;
                    return Y.id[t < j ? t : t + 1];
                };
                bool builtX = false;  // whether newX holds X after the exchange

                for (int k = 0; k < Y.n; ++k) {
                    // The ejected customer must relieve the excess.
                    if (k == j || Y.dem[k] < excess) continue;

                    int p = k < j ? k : k - 1;  // position of y_k in the exchanged sequence
                    if (p >= u.pos) ++p;

                    // Saving from ejecting w from the exchanged route Y.
                    const int w = Y.id[k];
                    const int prev = p == 0 ? Y.source : exchanged(p - 1);
                    const int next = p + 1 == Y.n ? Y.source : exchanged(p + 1);
                    const double delta = swapDelta - detour(data, prev, w, next);
                    if (metric && delta >= plan.delta) continue;

                    // Destination of w: X (if it fits after the swap) or a third route.
                    Slot in;
                    if (loadX + Y.dem[k] <= capacity) {  // w follows y_j into X
                        if (!builtX) {
                            replaced(newX, X.id, i, Y.id[j], v.pos);
                            builtX = true;
                        }
                        in = scan(data, X.source, newX, w, -1);
                        in.route = static_cast<int>(X.r);
                    }
                    const double extCap =
                        metric ? std::min(in.cost, plan.delta - delta) : std::numeric_limits<double>::max();
                    const Slot e = external(data, sol, Y, k, X.r, Y.r, extCap);
                    if (e.route >= 0 && e.cost < in.cost) in = e;
                    if (in.route < 0 || delta + in.cost >= plan.delta) continue;

                    plan.delta = delta + in.cost;
                    plan.route = {X.r, Y.r, static_cast<size_t>(in.route)};
                    replaced(plan.seq[0], X.id, i, Y.id[j], v.pos);
                    replaced(plan.seq[1], Y.id, j, X.id[i], u.pos);
                    plan.seq[1].erase(plan.seq[1].begin() + p);
                    if (static_cast<size_t>(in.route) == X.r) {
                        plan.count = 2;
                        plan.seq[0].insert(plan.seq[0].begin() + in.pos, w);
                    } else {
                        plan.count = 3;
                        replaced(plan.seq[2], sol[in.route], -1, w, in.pos);
                    }
                }
            }
        }
    }

    /**
     * @brief Build symmetric mutual NEAR_NEIGHBOURS bitsets once per instance.
     *
     * When all destinations are routed (the invariant of full 2E-VRP solutions), two routes
     * are adjacent iff some customer of A has a customer of B set in its bitset row.
     */
    void buildNear(const EchelonData& data) const {
        const size_t ids = data.distances.size();
        words = static_cast<int>((ids + 63) / 64);
        nearBits.assign(ids * static_cast<size_t>(words), 0);
        for (int x : data.destinations) {
            if (x < 0 || static_cast<size_t>(x) >= data.neighborsByDistance.size()) continue;
            int seen = 0;
            for (int z : data.neighborsByDistance[x]) {
                if (z == x || z < 0 || static_cast<size_t>(z) >= ids) continue;
                if (seen++ >= NEAR_NEIGHBOURS) break;
                nearBits[static_cast<size_t>(x) * static_cast<size_t>(words) + static_cast<size_t>(z / 64)] |=
                    1ULL << (z % 64);
                nearBits[static_cast<size_t>(z) * static_cast<size_t>(words) + static_cast<size_t>(x / 64)] |=
                    1ULL << (x % 64);
            }
        }
    }

    /** @brief Return true if some customer of A and some customer of B are mutual NEAR_NEIGHBOURS. */
    bool close(const Side& A, const Side& B) const {
        for (int x : A.id) {
            const uint64_t* row = &nearBits[static_cast<size_t>(x) * static_cast<size_t>(words)];
            for (int b : B.id) {
                if ((row[b / 64] >> (b % 64)) & 1ULL) return true;
            }
        }
        return false;
    }

    /**
     * @brief Search compound moves (cyclic, three-route, capacity-blocked) for the pair A, B.
     *
     * Checks geometric adjacency via the precomputed instance bitsets before building any
     * third-route lists or refreshing customer locations, then collects the best plan across
     * all compound generators in both directions and applies it if strictly improving.
     *
     * @return true if the solution was modified.
     */
    bool eject(const EchelonData& data, EchelonSolution<int>& sol, Side& A, Side& B, InterPairContext& pairContext)
        const {
        if (!close(A, B)) return false;

        const bool skipExit = pairContext.skipCycleExit;
        if (!skipExit) pairContext.searchedCycleExit = true;

        listed = false;
        located = false;
        minDem = std::numeric_limits<int>::max();
        for (int d : A.dem) minDem = std::min(minDem, d);
        for (int d : B.dem) minDem = std::min(minDem, d);

        incumbent.delta = -MIN_GAIN;
        incumbent.count = 0;
        cycles(data, sol, A, B, incumbent, skipExit);
        cycles(data, sol, B, A, incumbent, skipExit);
        blocked(data, sol, A, B, incumbent);
        blocked(data, sol, B, A, incumbent);
        if (incumbent.count == 0) return false;

        // Write back the new sequences of the 2 or 3 affected routes.
        for (int k = 0; k < incumbent.count; ++k) {
            auto& route = sol[incumbent.route[k]];
            route.clear();
            for (int x : incumbent.seq[k]) route.push_back(x);
            route.syncStats(data);
        }
        return true;
    }

    /** @brief Refresh read-only instance adjacency bitsets and hint capacity when the instance changes. */
    void bind(const EchelonData& data) const {
        if (boundData == &data && boundDistances == data.distances.data() && boundIds == data.distances.size()) {
            return;
        }
        boundData = &data;
        boundDistances = data.distances.data();
        boundIds = data.distances.size();
        where.assign(boundIds, Location{});
        buildNear(data);
    }

    /**
     * @brief Explore the route pair (r1, r2): SWAP*, block SWAP*, then compound moves.
     *
     * First-echelon routes (FeVertex, split deliveries) only run plain SWAP*.
     * Second-echelon routes run plain SWAP*, block SWAP* (guarded by exact metric pre-filtering
     * on feasible routes), and compound moves (cyclic, three-route, capacity-blocked) when both
     * routes are feasible and at least one third route exists.
     *
     * @return true if the solution was improved.
     */
    template <typename V>
    inline bool explore(
        const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2, InterPairContext& pairContext
    ) const {
        auto &routeA = sol[r1], &routeB = sol[r2];
        if (routeA.empty() || routeB.empty()) return false;

        const bool metric = data.metricDistances;
        load(data, routeA, r1, sideA);
        load(data, routeB, r2, sideB);
        if (metric) {
            fillFloors(data, sideA, sideB);
            fillFloors(data, sideB, sideA);
        }

        if constexpr (std::is_same_v<V, int>) {
            bind(data);

            const bool feasible = routeA.costViol.violation + routeB.costViol.violation == 0;
            fillLive(sideA, metric && feasible);
            fillLive(sideB, metric && feasible);

            if ((!metric || !feasible || (!sideA.live.empty() && !sideB.live.empty())) &&
                swapStar(data, routeA, routeB, sideA, sideB)) {
                return true;
            }
            if ((!metric || !feasible || blockCandidate(data, sideA, sideB)) &&
                blockSwap(data, routeA, routeB, sideA, sideB)) {
                return true;
            }

            return feasible && sol.size() > 2 && eject(data, sol, sideA, sideB, pairContext);
        } else {
            return swapStar(data, routeA, routeB, sideA, sideB);
        }
    }

    bool symmetric() const override { return true; }

    /** @brief Identify SWAP* for `InterRVND` route-pair pruning and chain deduplication. */
    InterNeighborhoodKind kind() const override { return InterNeighborhoodKind::SwapStar; }

    /** @brief First-echelon entry point (plain SWAP* only). */
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        InterPairContext empty;
        return explore<FeVertex>(data, sol, r1, r2, empty);
    }

    /** @brief Second-echelon entry point without pair hints. */
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        InterPairContext empty;
        return explore<int>(data, sol, r1, r2, empty);
    }

    /** @brief Second-echelon entry point cooperating with `InterRVND` on the shared 3-route chain. */
    bool exploreWithContext(
        const EchelonData& data,
        const SearchContext&,
        EchelonSolution<int>& sol,
        size_t r1,
        size_t r2,
        InterPairContext& pairContext
    ) const override {
        return explore<int>(data, sol, r1, r2, pairContext);
    }

   private:
    mutable Side sideA, sideB;                    // scratch views, reused between calls
    mutable std::vector<Block> blocksA, blocksB;  // scratch blocks of the pair
    mutable std::vector<Duo> duosA, duosB;        // scratch 2-block summaries for blockCandidate()
    mutable std::vector<int> sequence, newX;      // scratch customer sequences
    mutable Plan incumbent;                       // best compound move of the current call
    mutable std::vector<CyclePair> cyclePairs;    // scratch stage-1 pairs in cycles()
    mutable std::vector<int> bestPartnerOf;       // scratch per-y_j best partner index in cycles()
    mutable std::vector<Exits> exits;             // scratch third-route exits per y_j in cycles()
    mutable std::vector<OpenRoute> open;          // scratch third routes with spare capacity
    mutable bool listed = false;                  // whether `open` was built for the current eject() call
    mutable bool located = false;                 // whether `where` was rebuilt for the current eject() call
    mutable int minDem = 0;                       // smallest demand among customers of the explored pair
    mutable std::vector<Location> where;          // self-validated route/position hints
    mutable std::vector<uint64_t> nearBits;       // read-only mutual NEAR_NEIGHBOURS bitsets
    mutable int words = 0;                        // 64-bit words per row in `nearBits`
    mutable const EchelonData* boundData = nullptr;
    mutable const std::vector<double>* boundDistances = nullptr;
    mutable size_t boundIds = 0;
};
