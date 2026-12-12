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
 * Second echelon:
 * - relocation of B customers, in either orientation, from r1 to r2;
 * - B = 1, when no relocation improves: ejection chain over three routes. Customer u goes from r1
 *   to r2, which ejects customer v into a third route. This reaches capacity-blocked relocations.
 * Every applied move strictly reduces (violation, distance), so the descent terminates.
 *
 * First echelon: plain best-improvement relocation.
 */
template <size_t B = 1>
struct InterReinsertionNeigh : public InterNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");
    InterReinsertionNeigh() = default;
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &route1 = sol[r1], &route2 = sol[r2];
        CostViol bestCost = route1.costViol + route2.costViol;
        InterReinsertionMove<B> bestMove(INVALID_INDEX, INVALID_INDEX);
        InterReinsertionMove<B> move(0, 0);
        for (move.srcBlock.pos = 0; move.srcBlock.pos + B <= route1.size(); move.srcBlock.pos++) {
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
    bool symmetric() const override { return false; }
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        if (sol[r1].size() < B) return false;
        if (relocate(data, sol, r1, r2)) return true;
        if constexpr (B == 1) {
            return ejectionChain(data, sol, r1, r2);
        }
        return false;
    }
   private:
    static constexpr double MIN_GAIN = 1e-6;
    /** @brief Added distance of serving the path first..last between tail and head */
    static double detour(const EchelonData& data, int tail, int first, int last, int head) {
        return data.distance(tail, first) + data.distance(last, head) - data.distance(tail, head);
    }
    bool relocate(const EchelonData& data, EchelonSolution<int>& sol, size_t r1, size_t r2) const {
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
            const double removal = detour(data, route1.getPrevId(i), first, last, route1.getNextId(i + B - 1));
            int tail = route2.source;
            for (size_t pos = 0; pos <= route2.size(); ++pos) {
                const int head = pos == route2.size() ? route2.source : route2[pos];
                double insertion = detour(data, tail, first, last, head);
                bool flip = false;
                if constexpr (B > 1) {
                    const double other = detour(data, tail, last, first, head);
                    if (other < insertion) {
                        insertion = other;
                        flip = true;
                    }
                }
                tail = head;
                const double delta = insertion - removal;
                // at equal violation only a shorter solution is accepted
                if (violation == currentViol && delta >= -MIN_GAIN) continue;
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
    /** @brief u: r1 -> r2 and v: r2 -> r3, all three routes within capacity afterwards */
    bool ejectionChain(const EchelonData& data, EchelonSolution<int>& sol, size_t r1, size_t r2) const {
        const auto &route1 = sol[r1], &route2 = sol[r2];
        if (!route1.isFeasible() || !route2.isFeasible()) return false;
        double bestDelta = -MIN_GAIN;
        size_t bestU = INVALID_INDEX, bestV = 0, bestPosU = 0, bestR3 = 0, bestPosV = 0;
        for (size_t i = 0; i < route1.size(); ++i) {
            const int u = route1[i];
            const int demandU = data.getDeliveredDemand(u);
            const double removalU = detour(data, route1.getPrevId(i), u, u, route1.getNextId(i));
            for (size_t j = 0; j < route2.size(); ++j) {
                const int v = route2[j];
                const int demandV = data.getDeliveredDemand(v);
                if (route2.load() + demandU - demandV > data.vehicleCapacity) continue;
                const double removalV = detour(data, route2.getPrevId(j), v, v, route2.getNextId(j));
                // distance the insertion of u may add while the chain can still improve
                const double slack = removalU + removalV + bestDelta;
                if (slack <= 0.0) continue;
                // cheapest insertion of u into r2 without v
                double insertU = slack;
                size_t posU = INVALID_INDEX;
                int tail = route2.source;
                size_t pos = 0;
                for (size_t k = 0; k <= route2.size(); ++k) {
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
                if (posU == INVALID_INDEX) continue;
                const double partial = insertU - removalU - removalV;
                for (size_t r = 0; r < sol.size(); ++r) {
                    const auto& route3 = sol[r];
                    if (r == r1 || r == r2 || route3.empty()) continue;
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
