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
 * @brief SWAP* with ejection chains for the 2EVRP, organised as move generators
 *
 *  1) exact SWAP* over every customer pair (top-3 insertion positions), then on
 *     the second echelon SWAP* with blocks of two consecutive customers;
 *  2) second echelon, feasible and adjacent pair, no direct exchange improves:
 *     a) cyclic exchange u -> Y (replacing v), v -> third route;
 *     b) three-route exchange u -> Y, v -> Z (replacing a close customer z), z -> X;
 *     c) capacity-blocked exchange u <-> v, ejecting a further customer w to
 *        the other route of the pair or to a third route.
 * Failed direct searches are memoised on the pair contents, failed ejection
 * searches on the pair and the whole echelon solution.
 */
struct InterSwapStarNeigh : public InterNeighborhood {
    static constexpr double MIN_GAIN = 1e-7;
    static constexpr size_t MEMO_LIMIT = 1u << 20;
    static constexpr int CHAIN_NEIGHBOURS = 12;  // granularity of the three-route exchange
    static constexpr int NEAR_NEIGHBOURS = 10;   // route adjacency for the ejection stage
    struct Slot {
        double cost = std::numeric_limits<double>::max();
        int pos = -1;
        int route = -1;
    };
    struct Top3 {
        Slot s[3];
        bool done = false;
        void add(double c, int q) {
            if (c < s[0].cost)      { s[2] = s[1]; s[1] = s[0]; s[0] = {c, q}; }
            else if (c < s[1].cost) { s[2] = s[1]; s[1] = {c, q}; }
            else if (c < s[2].cost) { s[2] = {c, q}; }
        }
    };
    /** One route of the explored pair, with lazy insertion caches for its customers. */
    struct Side {
        size_t r = 0;
        int source = 0, load = 0, n = 0;
        std::vector<int> id, dem;
        std::vector<double> gain;  // cost change of removing each customer
        double maxSaving = 0.0;
        std::vector<Top3> top;  // insertions into the other route of the pair
        std::vector<Slot> ext;  // best feasible insertion into a third route
        std::vector<char> extDone;
        int prev(int i) const { return i == 0 ? source : id[i - 1]; }
        int next(int i) const { return i + 1 >= n ? source : id[i + 1]; }
    };
    /** Incumbent compound move: new customer sequences of up to three routes. */
    struct Plan {
        double delta = -MIN_GAIN;
        int count = 0;
        std::array<size_t, 3> route{};
        std::array<std::vector<int>, 3> seq;
    };
    struct Location {
        int route = -1, pos = -1;
    };
    static double detour(const EchelonData& data, int a, int x, int b) {
        return data.distance(a, x) + data.distance(x, b) - data.distance(a, b);
    }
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
            v.gain[i] = -detour(data, v.prev(i), v.id[i], v.next(i));
            v.maxSaving = std::max(v.maxSaving, -v.gain[i]);
        }
        v.top.assign(v.n, Top3{});
        v.ext.assign(v.n, Slot{});
        v.extDone.assign(v.n, 0);
    }
    /** Best insertion of customer i of `from` into route `to` deprived of its customer w. */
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
        Slot best{detour(data, to.prev(w), x, to.next(w)), w};
        for (const Slot& s : top.s) {
            if (s.pos < 0) break;
            if (s.pos == w || s.pos == w + 1) continue;
            if (s.cost < best.cost) best = {s.cost, s.pos < w ? s.pos : s.pos - 1};
            break;
        }
        return best;
    }
    /** Best insertion of x into a sequence deprived of position `skip` (-1: none). */
    static Slot scan(const EchelonData& data, int source, const std::vector<int>& seq, int x, int skip) {
        Slot best;
        const int n = static_cast<int>(seq.size());
        int a = source, pos = 0;
        for (int q = 0; q <= n; ++q) {
            if (q == skip && q < n) continue;
            const int b = q == n ? source : seq[q];
            const double c = detour(data, a, x, b);
            if (c < best.cost) best = {c, pos};
            a = b;
            ++pos;
        }
        return best;
    }
    /** Copy of seq without position `out`, with `in` (if >= 0) inserted at `pos`. */
    static std::vector<int> replaced(const std::vector<int>& seq, int out, int in, int pos) {
        std::vector<int> result = seq;
        result.erase(result.begin() + out);
        if (in >= 0) result.insert(result.begin() + pos, in);
        return result;
    }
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
    /** Exact SWAP* over all customer pairs; applied if strictly improving. */
    template <typename V>
    static bool swapStar(const EchelonData& data, Route<V>& routeA, Route<V>& routeB, Side& A, Side& B) {
        const int capacity = data.vehicleCapacity;
        CostViol best(-MIN_GAIN, routeA.costViol.violation + routeB.costViol.violation);
        int bu = -1, bv = -1, posU = -1, posV = -1;
        for (int i = 0; i < A.n; ++i) {
            for (int j = 0; j < B.n; ++j) {
                const int viol = std::max(0, A.load - A.dem[i] + B.dem[j] - capacity) +
                                 std::max(0, B.load - B.dem[j] + A.dem[i] - capacity);
                if (viol > best.violation) continue;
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
    /** One or two consecutive customers of a route. */
    struct Block {
        int start = 0, len = 1, head = 0, tail = 0, load = 0;
        double gain = 0.0;  // cost change of removing the block
        bool done = false;
        std::array<Placement, 4> top{};  // cheapest insertions into the other route
    };
    static Placement placeBlock(const EchelonData& data, int a, int b, const Block& u, int pos) {
        if (u.len == 1) return {detour(data, a, u.head, b), pos, false};
        const double fwd = data.distance(a, u.head) + data.distance(u.tail, b);
        const double bwd = data.distance(a, u.tail) + data.distance(u.head, b);
        const double base = data.distance(u.head, u.tail) - data.distance(a, b);
        return {std::min(fwd, bwd) + base, pos, bwd < fwd};
    }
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
    /** Best insertion of block u into route `to` deprived of its block w. */
    static Placement insertBlock(const EchelonData& data, Block& u, const Side& to, const Block& w) {
        if (!u.done) {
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
        const int end = w.start + w.len;
        Placement best = placeBlock(data, to.prev(w.start), to.next(end - 1), u, w.start);
        for (const Placement& s : u.top) {
            if (s.pos < 0) break;
            if (s.pos >= w.start && s.pos <= end) continue;
            if (s.cost < best.cost) best = {s.cost, s.pos < w.start ? s.pos : s.pos - w.len, s.rev};
            break;
        }
        return best;
    }
    /** Best 2-1, 1-2 or 2-2 SWAP* of the pair; applied if strictly improving. */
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
    /** x_i enters Y in place of y_j; y_j goes to a third route, possibly pushing one of its customers into X. */
    void cycles(const EchelonData& data, const EchelonSolution<int>& sol, Side& X, Side& Y, Plan& plan) const {
        const int capacity = data.vehicleCapacity;
        for (int i = 0; i < X.n; ++i) {
            for (int j = 0; j < Y.n; ++j) {
                if (Y.load - Y.dem[j] + X.dem[i] > capacity) continue;
                const double removal = X.gain[i] + Y.gain[j];
                if (removal >= plan.delta) continue;
                const Slot in = insertReplacing(data, X, i, Y, j);
                const double partial = removal + in.cost;
                if (partial >= plan.delta) continue;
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
                    const auto& third = sol[rz];
                    const int demZ = data.getDeliveredDemand(third[at.pos]);
                    if (third.load() - demZ + Y.dem[j] > capacity) continue;
                    if (X.load - X.dem[i] + demZ > capacity) continue;
                    const int n = static_cast<int>(third.size());
                    const int p = at.pos == 0 ? third.source : third[at.pos - 1];
                    const int q = at.pos + 1 == n ? third.source : third[at.pos + 1];
                    const double base = partial - detour(data, p, z, q);
                    if (base >= plan.delta) continue;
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
    /** Exchange x_i <-> y_j overloading Y only: another customer of Y is ejected. */
    static void blocked(const EchelonData& data, const EchelonSolution<int>& sol, Side& X, Side& Y, Plan& plan) {
        const int capacity = data.vehicleCapacity;
        for (int i = 0; i < X.n; ++i) {
            for (int j = 0; j < Y.n; ++j) {
                const int excess = Y.load - Y.dem[j] + X.dem[i] - capacity;
                const int loadX = X.load - X.dem[i] + Y.dem[j];
                if (excess <= 0 || loadX > capacity) continue;
                const double removal = X.gain[i] + Y.gain[j];
                if (removal >= plan.delta + Y.maxSaving) continue;
                const Slot u = insertReplacing(data, X, i, Y, j);
                if (removal + u.cost >= plan.delta + Y.maxSaving) continue;
                const Slot v = insertReplacing(data, Y, j, X, i);
                const double swapDelta = removal + u.cost + v.cost;
                if (swapDelta >= plan.delta + Y.maxSaving) continue;
                const std::vector<int> newY = replaced(Y.id, j, X.id[i], u.pos);
                const std::vector<int> newX = replaced(X.id, i, Y.id[j], v.pos);
                for (int k = 0; k < Y.n; ++k) {
                    if (k == j || Y.dem[k] < excess) continue;
                    int p = k < j ? k : k - 1;  // position of y_k in the exchanged sequence
                    if (p >= u.pos) ++p;
                    const int w = Y.id[k];
                    const int prev = p == 0 ? Y.source : newY[p - 1];
                    const int next = p + 1 == Y.n ? Y.source : newY[p + 1];
                    const double delta = swapDelta - detour(data, prev, w, next);
                    if (delta >= plan.delta) continue;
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
                if (r < 0) continue;
                if (static_cast<size_t>(r) == Y.r) return true;
                ++seen;
            }
        }
        return false;
    }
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
        for (int k = 0; k < plan.count; ++k) {
            auto& route = sol[plan.route[k]];
            route.clear();
            for (int x : plan.seq[k]) route.push_back(x);
            route.syncStats(data);
        }
        return true;
    }
    static uint64_t mix(uint64_t h, uint64_t x) {
        x += 0x9e3779b97f4a7c15ULL + h;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }
    static uint64_t routeHash(const Route<int>& route) {
        uint64_t h = mix(0, static_cast<uint64_t>(route.source));
        for (int v : route) h = mix(h, static_cast<uint64_t>(v));
        return h;
    }
    static void remember(std::unordered_set<uint64_t>& memo, uint64_t key) {
        if (memo.size() >= MEMO_LIMIT) memo.clear();
        memo.insert(key);
    }
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &routeA = sol[r1], &routeB = sol[r2];
        if (routeA.empty() || routeB.empty()) return false;
        if constexpr (std::is_same_v<V, int>) {
            if (memoData != &data) {
                directFailed.clear();
                ejectFailed.clear();
                memoData = &data;
            }
            const uint64_t ha = routeHash(routeA), hb = routeHash(routeB);
            const uint64_t pairKey = mix(std::min(ha, hb), std::max(ha, hb));
            const bool skipDirect = directFailed.contains(pairKey);
            const bool canEject = routeA.costViol.violation + routeB.costViol.violation == 0 && sol.size() > 2;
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
    mutable std::vector<int> buffer;
    mutable std::unordered_set<uint64_t> directFailed, ejectFailed;
    mutable const EchelonData* memoData = nullptr;
};
