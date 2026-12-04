#pragma once
#include <algorithm>
#include <limits>
#include <vector>

#include "InterNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Vertex.h"

/**
 * @brief SWAP* inter-route neighborhood for the 2EVRP
 *
 * SWAP* (Vidal 2022): swap a customer u in route 1 with a customer v in
 * route 2, but — unlike a classical swap — the reinsertion position of u
 * in route 2 (and of v in route 1) is FREE: each customer is reinserted at
 * its best position in the other route. This catches pairs of relocate
 * moves that are individually improving but capacity-infeasible on their
 * own, which is exactly the regime of short second-echelon routes.
 *
 * This skeleton is a CORRECT but deliberately simple implementation:
 * granular partner filter (K nearest), exact simulation of both routes for
 * every candidate (vector copies, full reinsertion scans). Speed is the
 * evolution space (top-3 reinsertion candidates, delta evaluation,
 * polar-sector route filtering).
 */
struct InterSwapStarNeigh : public InterNeighborhood {
    static constexpr int K_NEAREST = 10;  // granular partner limit

    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &routeA = sol[r1], &routeB = sol[r2];
        const int srcA = routeA.source, srcB = routeB.source;
        const int curViol = routeA.costViol.violation + routeB.costViol.violation;
        const int capacity = data.vehicleCapacity;
        const size_t na = routeA.size(), nb = routeB.size();
        if (na == 0 || nb == 0) return false;

        const double INF = std::numeric_limits<double>::max();
        const int    INFi = std::numeric_limits<int>::max();
        const int T = 3;

        // Vertex ids and demands of both routes (avoids repeated lookups).
        std::vector<int> idsA(na), idsB(nb);
        std::vector<int> demA(na), demB(nb);
        for (size_t i = 0; i < na; ++i) { idsA[i] = VertexTraits<V>::id(routeA[i]); demA[i] = data.getDeliveredDemand(routeA[i]); }
        for (size_t i = 0; i < nb; ++i) { idsB[i] = VertexTraits<V>::id(routeB[i]); demB[i] = data.getDeliveredDemand(routeB[i]); }

        // Removal cost-change per position (<= 0 for metric instances). Since every
        // insertion cost is >= 0, delta >= gainA + gainB is a sound lower bound.
        std::vector<double> gainA(na), gainB(nb);
        for (size_t pu = 0; pu < na; ++pu) {
            const int prev = (pu == 0) ? srcA : idsA[pu - 1];
            const int next = (pu + 1 == na) ? srcA : idsA[pu + 1];
            gainA[pu] = data.distance(prev, next) - data.distance(prev, idsA[pu]) - data.distance(idsA[pu], next);
        }
        double globalMinGainB = INF;  // most negative gainB anywhere in B -> global LB on gainB
        int minDemV_pos = 0, maxDemV_pos = 0;
        for (size_t pv = 0; pv < nb; ++pv) {
            const int prev = (pv == 0) ? srcB : idsB[pv - 1];
            const int next = (pv + 1 == nb) ? srcB : idsB[pv + 1];
            gainB[pv] = data.distance(prev, next) - data.distance(prev, idsB[pv]) - data.distance(idsB[pv], next);
            if (gainB[pv] < globalMinGainB) globalMinGainB = gainB[pv];
            if (demB[pv] < demB[minDemV_pos]) minDemV_pos = static_cast<int>(pv);
            if (demB[pv] > demB[maxDemV_pos]) maxDemV_pos = static_cast<int>(pv);
        }

        // Keep the best-3 (cost, slot) pairs seen so far.
        auto keep3 = [](double c, int q, double& c0, double& c1, double& c2,
                        int& s0, int& s1, int& s2) {
            if (c < c0)      { c2 = c1; s2 = s1; c1 = c0; s1 = s0; c0 = c; s0 = q; }
            else if (c < c1) { c2 = c1; s2 = s1; c1 = c; s1 = q; }
            else if (c < c2) { c2 = c; s2 = q; }
        };

        // Position map of routeB, built once per explore call.
        std::vector<int> posInB(data.destinations.back() + 1, -1);
        for (size_t pv = 0; pv < nb; ++pv) posInB[idsB[pv]] = static_cast<int>(pv);

        // Lazy topV: 3 cheapest insertions of each REFERENCED B-vertex into full route A,
        // built only for partners that actually survive the pruning.
        std::vector<double> topVc(nb * T, INF);
        std::vector<int>    topVs(nb * T, -1);
        std::vector<char>   topVDone(nb, 0);

        CostViol best(0.0, curViol);  // status quo as the baseline "move"
        int bestU = -1, bestV = -1;
        int bestQV = -1, bestQU = -1;  // winning insertion positions in the minus-one routes

        const int loadA0 = routeA.load();
        const int loadB0 = routeB.load();
        const bool feasiblePair = (curViol == 0);

        // Adaptive partner limit: SHORT route pairs are cheap to explore exhaustively and
        // are exactly the regime where SWAP* dominates, so widen the granular list there.
        const size_t tot = na + nb;
        int kLimit;
        if (tot <= 8)       kLimit = K_NEAREST + 20;
        else if (tot <= 16) kLimit = K_NEAREST + 10;
        else                kLimit = K_NEAREST;

        std::vector<int> cand;
        cand.reserve(static_cast<size_t>(kLimit) + 2);

        // Visit the most profitable removals (ascending gainA) first so the incumbent cost
        // tightens immediately and the lower-bound prune bites early.
        std::vector<int> uOrder(na);
        for (size_t i = 0; i < na; ++i) uOrder[i] = static_cast<int>(i);
        std::sort(uOrder.begin(), uOrder.end(),
                  [&](int x, int y) { return gainA[x] < gainA[y]; });

        for (int puInt : uOrder) {
            const size_t pu = static_cast<size_t>(puInt);
            const int uid = idsA[pu];
            const int demU = demA[pu];

            // Global early termination (valid for feasible pairs only; uOrder ascending in
            // gainA, so once this optimistic bound fails it fails for every later u too).
            if (feasiblePair && gainA[pu] + globalMinGainB >= best.cost) break;

            // Gather granular candidates of this u that actually lie in route B.
            cand.clear();
            {
                int considered = 0;
                for (int nn : data.neighborsByDistance[uid]) {
                    if (considered >= kLimit) break;
                    if (nn == uid) continue;
                    const int pv = posInB[nn];
                    if (pv < 0) continue;
                    ++considered;
                    cand.push_back(pv);
                }
            }
            if (cand.empty()) continue;  // no partner -> skip this u entirely

            // Capacity-directed augmentation: on infeasible pairs, load rebalancing can
            // dominate proximity, so also admit the lightest and heaviest demand vertices
            // of B as partners (still exact SWAP* evaluations).
            if (!feasiblePair) {
                if (std::find(cand.begin(), cand.end(), minDemV_pos) == cand.end())
                    cand.push_back(minDemV_pos);
                if (maxDemV_pos != minDemV_pos &&
                    std::find(cand.begin(), cand.end(), maxDemV_pos) == cand.end())
                    cand.push_back(maxDemV_pos);
            }

            // Per-u bound + capacity oracle, computed cheaply over the small candidate set
            // BEFORE the O(|route|) top-3 precomputation for u.
            double minGain = INF;
            int    minViol = INFi;
            for (int pv : cand) {
                if (gainB[pv] < minGain) minGain = gainB[pv];
                const int nlA = loadA0 - demU + demB[pv];
                const int nlB = loadB0 - demB[pv] + demU;
                const int nv = std::max(0, nlA - capacity) + std::max(0, nlB - capacity);
                if (nv < minViol) minViol = nv;
            }

            // Gate: if no candidate of u can even match the incumbent, skip the expensive
            // per-u top-3 scan entirely (this preserves the exact set of improving moves).
            if (minViol > best.violation) continue;
            if (minViol == best.violation && gainA[pu] + minGain >= best.cost) continue;

            // Cheapest partner removals (ascending gainB) first for fast inner pruning.
            std::sort(cand.begin(), cand.end(),
                      [&](int x, int y) { return gainB[x] < gainB[y]; });

            // topU: 3 cheapest insertions of u into full route B (only when actually needed).
            double u0 = INF, u1 = INF, u2 = INF; int us0 = -1, us1 = -1, us2 = -1;
            for (size_t q = 0; q <= nb; ++q) {
                const int a = (q == 0) ? srcB : idsB[q - 1];
                const int b = (q == nb) ? srcB : idsB[q];
                const double c = data.distance(a, uid) + data.distance(uid, b) - data.distance(a, b);
                keep3(c, static_cast<int>(q), u0, u1, u2, us0, us1, us2);
            }
            const double uc[3] = {u0, u1, u2};
            const int    usl[3] = {us0, us1, us2};

            const int au = (pu == 0) ? srcA : idsA[pu - 1];
            const int bu = (pu + 1 == na) ? srcA : idsA[pu + 1];

            for (int pv : cand) {
                // Capacity-first pruning: a candidate whose violation is worse than the
                // incumbent cannot win (violation is compared lexicographically first).
                const int newLoadA = loadA0 - demU + demB[pv];
                const int newLoadB = loadB0 - demB[pv] + demU;
                const int newViol = std::max(0, newLoadA - capacity) + std::max(0, newLoadB - capacity);
                if (newViol > best.violation) continue;

                // Cost lower bound: delta >= gainA + gainB (all insertion costs >= 0).
                // Candidates are sorted by ascending gainB; on a FEASIBLE pair a bound
                // failure on the incumbent-violation level dooms every later partner too.
                if (newViol == best.violation && gainA[pu] + gainB[pv] >= best.cost) {
                    if (feasiblePair) break;
                    continue;
                }

                const int vid = idsB[pv];
                const int av = (pv == 0) ? srcB : idsB[pv - 1];
                const int bv = (pv + 1 == static_cast<int>(nb)) ? srcB : idsB[pv + 1];

                // Best insertion of v into A-minus-u, tracking the winning slot. Merged
                // slot (au-bu) sits at position pu; surviving top-3 slots shift if > pu.
                double insVA = data.distance(au, vid) + data.distance(vid, bu) - data.distance(au, bu);
                int qvCand = puInt;
                if (!topVDone[pv]) {
                    double c0 = INF, c1 = INF, c2 = INF; int s0 = -1, s1 = -1, s2 = -1;
                    for (size_t q = 0; q <= na; ++q) {
                        const int a = (q == 0) ? srcA : idsA[q - 1];
                        const int b = (q == na) ? srcA : idsA[q];
                        const double c = data.distance(a, vid) + data.distance(vid, b) - data.distance(a, b);
                        keep3(c, static_cast<int>(q), c0, c1, c2, s0, s1, s2);
                    }
                    topVc[pv * T] = c0; topVc[pv * T + 1] = c1; topVc[pv * T + 2] = c2;
                    topVs[pv * T] = s0; topVs[pv * T + 1] = s1; topVs[pv * T + 2] = s2;
                    topVDone[pv] = 1;
                }
                for (int t = 0; t < T; ++t) {
                    const int s = topVs[pv * T + t];
                    if (s < 0) break;
                    if (s == puInt || s == puInt + 1) continue;  // destroyed by removing u
                    if (topVc[pv * T + t] < insVA) {
                        insVA = topVc[pv * T + t];
                        qvCand = (s < puInt) ? s : s - 1;
                    }
                    break;
                }

                // Best insertion of u into B-minus-v, tracking the winning slot.
                double insUB = data.distance(av, uid) + data.distance(uid, bv) - data.distance(av, bv);
                int quCand = pv;
                for (int t = 0; t < T; ++t) {
                    const int s = usl[t];
                    if (s < 0) break;
                    if (s == pv || s == pv + 1) continue;  // destroyed by removing v
                    if (uc[t] < insUB) {
                        insUB = uc[t];
                        quCand = (s < pv) ? s : s - 1;
                    }
                    break;
                }

                const double delta = gainA[pu] + gainB[pv] + insVA + insUB;

                const CostViol candidate(delta, newViol);
                if (candidate < best) {
                    best = candidate;
                    bestU = puInt;
                    bestV = pv;
                    bestQV = qvCand;
                    bestQU = quCand;
                }
            }
        }

        if (bestU < 0) return false;

        // Apply the winning pair directly at the recorded slots — these are exactly the
        // best insertions in the minus-one routes (top-3 theorem), so no rescan is needed.
        const V u = routeA[static_cast<size_t>(bestU)];
        const V v = routeB[static_cast<size_t>(bestV)];
        routeA.erase(routeA.begin() + bestU);
        routeA.insert(routeA.begin() + bestQV, v);
        routeB.erase(routeB.begin() + bestV);
        routeB.insert(routeB.begin() + bestQU, u);
        routeA.syncStats(data);
        routeB.syncStats(data);
        return true;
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
};