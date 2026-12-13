#pragma once

#include <cstdint>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

#include "InterNeighborhood.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/intra/IntraRVND.h"
#include "util/RNG.h"

/**
 * Random Variable Neighborhood Descent for inter-route improvements.
 * Explores neighborhoods between pairs of routes to find better solutions.
 * After each successful inter-route move, applies intra-route optimization
 * on both modified routes. Uses random shuffling of neighborhoods and route
 * pairs to diversify the search.
 *
 * The descent is called after every perturbation, which touches only a few routes, so two
 * bounded memos keyed by a content signature of the routes avoid re-proving what is known:
 * route contents already at an intra-route local optimum are not descended again, and route
 * pairs with no improving move in any neighbourhood are not re-explored until one changes.
 */
struct InterRVND {
    RNG& rng;  // Random number generator for shuffling neighborhoods and route pairs
    std::vector<std::unique_ptr<InterNeighborhood>> neighborhoods;  // Collection of inter-route neighborhood operations
    IntraRVND& intraRVND;  // Reference to intra-route optimizer for post-move improvements

    ///< Pairs of route indices (i,j) where i < j, used for route-based local search moves
    std::vector<std::pair<int, int>> routePairs;

    /// Persistent memo of route-content pairs with no improving inter-route move.
    std::unordered_set<uint64_t> cleanPairs;
    /// Persistent memo of route contents already at an intra-route local optimum.
    std::unordered_set<uint64_t> intraClean;
    /// The memos are cleared when they reach this size, which bounds the memory they use.
    static constexpr size_t MAX_MEMO_SIZE = 400000;

    explicit InterRVND(RNG& rng, std::vector<std::unique_ptr<InterNeighborhood>>& neighborhoods, IntraRVND& intraRVND)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods))
        , intraRVND(intraRVND) {};

    static uint64_t mix64(uint64_t x) {
        x ^= x >> 33;
        x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33;
        x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33;
        return x;
    }

    /// Content signature of a route: source, visiting order and delivered quantities.
    template <typename Rt>
    static uint64_t routeSig(const EchelonData& data, const Rt& route) {
        uint64_t h = mix64(static_cast<uint64_t>(route.source) + 0x1234567ULL);
        const int len = static_cast<int>(route.size());
        for (int i = 0; i < len; ++i) {
            h = mix64(h ^ (static_cast<uint64_t>(route.id(i)) + 0x9e3779b97f4a7c15ULL));
            h = mix64(h ^ (static_cast<uint64_t>(route.demand(i, data)) + 0x2545f4914f6cdd1dULL));
        }
        return h;
    }

    /// Order-independent key of a pair of route signatures.
    static uint64_t pairKey(uint64_t a, uint64_t b) {
        if (a > b) std::swap(a, b);
        return mix64(a * 0x9e3779b97f4a7c15ULL + b + 0x7f4a7c15ULL);
    }

    /**
     * Attempts to improve a solution by exploring exchanges between pairs of routes.
     * For each successful inter-route move, applies intra-route optimization on
     * the modified routes. Uses random neighborhood and route pair ordering to
     * diversify the search space exploration.
     * @param data The echelon data containing distance information
     * @param context The search context containing dynamic search information
     * @param solution The echelon solution to be improved
     * @return true if any improvement was found, false otherwise
     */
    template <typename V>
    bool improve(const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution) {
        bool foundAnyImprovement = false;

        if (this->intraClean.size() > MAX_MEMO_SIZE) this->intraClean.clear();
        if (this->cleanPairs.size() > MAX_MEMO_SIZE) this->cleanPairs.clear();

        // Initial intra-route RVND on every route whose contents are not yet at a local optimum.
        for (int r = 0; r < static_cast<int>(solution.size()); ++r) {
            if (solution[r].empty()) continue;
            if (this->intraClean.count(routeSig(data, solution[r]))) continue;
            this->intraRVND.improve(data, context, solution, r);
            if (!solution[r].empty()) this->intraClean.insert(routeSig(data, solution[r]));
        }

        // A route is dirty while it may still participate in an improving move.
        // The vector is kept in exact index correspondence with solution routes.
        std::vector<char> dirty(solution.size(), 1);
        std::vector<int> candidates;
        std::vector<int> partners;

        // Two-tier partner prioritization. The priority tier is tried before the
        // fallback tier, but all partners are still considered before a route is
        // marked clean, so pair coverage is unchanged.
        std::vector<int> hotPartners;
        std::vector<int> coldPartners;
        std::vector<char> prio;
        std::vector<int> vertexToRoute;
        bool mapStale = true;

        // Content signatures of the routes, recomputed lazily after a move.
        std::vector<uint64_t> sig;
        bool sigStale = true;

        // Route to retry first after a successful move (localized cascade bias).
        // Consumed at the top of the main loop; -1 means "pick randomly".
        int forcedRoute = -1;

        // Keep dirty-vector bookkeeping aligned if a move inserts new routes.
        auto syncNewRoutes = [&]() -> bool {
            bool changed = false;

            while (dirty.size() < solution.size()) {
                dirty.push_back(1);
                changed = true;
            }

            if (dirty.size() != solution.size()) {
                dirty.resize(solution.size(), 1);
                changed = true;
            }

            if (changed) {
                // Route insertion/removal can shift indices. Be conservative and
                // give all routes one additional look after such a rare event.
                for (int i = 0; i < static_cast<int>(dirty.size()); ++i) dirty[i] = 1;
                mapStale = true;
                sigStale = true;
            }

            return changed;
        };

        // Apply post-move cleanup and re-dirty the touched routes.
        // a and b are the two routes affected by the successful inter move.
        auto cleanupMove = [&](int a, int b) {
            bool resetAll = syncNewRoutes();
            mapStale = true;
            sigStale = true;
            forcedRoute = -1;

            if (a > b) std::swap(a, b);

            if (a == b) {
                bool removed = false;

                if (a >= 0 && a < static_cast<int>(solution.size())) {
                    if (solution[a].empty()) {
                        solution.removeRoute(a);
                        if (a < static_cast<int>(dirty.size())) dirty.erase(dirty.begin() + a);
                        removed = true;
                    } else {
                        this->intraRVND.improve(data, context, solution, a);
                        if (a < static_cast<int>(dirty.size())) dirty[a] = 1;
                    }
                }

                if (dirty.size() != solution.size()) {
                    dirty.resize(solution.size(), 1);
                    resetAll = true;
                }

                if (resetAll) {
                    for (int i = 0; i < static_cast<int>(dirty.size()); ++i) dirty[i] = 1;
                } else if (!removed && a >= 0 && a < static_cast<int>(dirty.size()) && dirty[a]) {
                    // Cascade: retry this route first if it is still a live candidate.
                    forcedRoute = a;
                }
                return;
            }

            bool removedB = false;
            bool removedA = false;

            // Remove/repair the higher-index route first so the lower index stays valid.
            if (b >= 0 && b < static_cast<int>(solution.size())) {
                if (solution[b].empty()) {
                    solution.removeRoute(b);
                    if (b < static_cast<int>(dirty.size())) dirty.erase(dirty.begin() + b);
                    removedB = true;
                } else {
                    this->intraRVND.improve(data, context, solution, b);
                }
            }

            if (a >= 0 && a < static_cast<int>(solution.size())) {
                if (solution[a].empty()) {
                    solution.removeRoute(a);
                    if (a < static_cast<int>(dirty.size())) dirty.erase(dirty.begin() + a);
                    removedA = true;
                } else {
                    this->intraRVND.improve(data, context, solution, a);
                }
            }

            // Mark surviving touched routes dirty. If a lower route disappeared,
            // the higher route's index has shifted down by one.
            if (!removedA && a >= 0 && a < static_cast<int>(dirty.size())) dirty[a] = 1;
            if (!removedB) {
                int bIdx = b - (removedA ? 1 : 0);
                if (bIdx >= 0 && bIdx < static_cast<int>(dirty.size())) dirty[bIdx] = 1;
            }

            if (dirty.size() != solution.size()) {
                dirty.resize(solution.size(), 1);
                resetAll = true;
            }

            if (resetAll) {
                for (int i = 0; i < static_cast<int>(dirty.size()); ++i) dirty[i] = 1;
            } else {
                // Cascade: retry the surviving touched route first (prefer the
                // lower index, which just received intra polish).
                if (!removedA && a >= 0 && a < static_cast<int>(dirty.size()) && dirty[a]) {
                    forcedRoute = a;
                } else if (!removedB) {
                    int bIdx = b - (removedA ? 1 : 0);
                    if (bIdx >= 0 && bIdx < static_cast<int>(dirty.size()) && dirty[bIdx]) {
                        forcedRoute = bIdx;
                    }
                }
            }
        };

        while (true) {
            if (syncNewRoutes()) forcedRoute = -1;

            // Choose a random dirty route.
            candidates.clear();
            const int R = static_cast<int>(solution.size());
            for (int i = 0; i < R; ++i) {
                if (i < static_cast<int>(dirty.size()) && dirty[i] && !solution[i].empty()) {
                    candidates.push_back(i);
                }
            }
            if (candidates.empty()) break;

            // Prefer the forced cascade route when it is still dirty; this
            // exploits freshly freed slack/geometry right after a move.
            int r;
            if (forcedRoute >= 0 &&
                forcedRoute < R &&
                forcedRoute < static_cast<int>(dirty.size()) &&
                dirty[forcedRoute] &&
                !solution[forcedRoute].empty()) {
                r = forcedRoute;
            } else {
                this->rng.shuffle(candidates.begin(), candidates.end());
                r = candidates.front();
            }
            forcedRoute = -1;

            if (sigStale) {
                sig.assign(static_cast<size_t>(R), 0);
                for (int ri = 0; ri < R; ++ri) sig[ri] = routeSig(data, solution[ri]);
                sigStale = false;
            }

            // Two-tier partner prioritization for many-route solutions: partners
            // that share r's source, are infeasible, or hold one of r's closest
            // vertices are tried before the remaining fallback partners. Small
            // solutions skip this entirely. The fallback tier is always explored
            // before r is marked clean, so pairwise coverage is unchanged.
            const bool useTiers = R > 8;
            if (useTiers) {
                if (mapStale) {
                    // Rebuild the vertex -> route index map (lazily sized by vertex id).
                    for (size_t i = 0; i < vertexToRoute.size(); ++i) vertexToRoute[i] = -1;
                    for (int ri = 0; ri < R; ++ri) {
                        const int len = static_cast<int>(solution[ri].size());
                        for (int i = 0; i < len; ++i) {
                            const int vid = solution[ri].id(i);
                            if (vid < 0) continue;
                            if (vid >= static_cast<int>(vertexToRoute.size())) {
                                vertexToRoute.resize(static_cast<size_t>(vid) + 1, -1);
                            }
                            vertexToRoute[static_cast<size_t>(vid)] = ri;
                        }
                    }
                    mapStale = false;
                }

                prio.assign(static_cast<size_t>(R), 0);
                const bool rInfeasible = !solution[r].isFeasible();
                for (int p = 0; p < R; ++p) {
                    if (p == r) continue;
                    if (rInfeasible || !solution[p].isFeasible() || solution[p].source == solution[r].source) {
                        prio[p] = 1;
                    }
                }

                // Granular closeness: flag partners containing one of r's nearest vertices.
                const int rLen = static_cast<int>(solution[r].size());
                const int nbrTables = static_cast<int>(data.neighborsByDistance.size());
                for (int i = 0; i < rLen; ++i) {
                    const int vid = solution[r].id(i);
                    if (vid < 0 || vid >= nbrTables) continue;
                    const auto& nbrs = data.neighborsByDistance[static_cast<size_t>(vid)];
                    size_t lim = nbrs.size();
                    if (lim > 12) lim = 12;
                    for (size_t k = 0; k < lim; ++k) {
                        const int nv = static_cast<int>(nbrs[k]);
                        if (nv < 0 || nv >= static_cast<int>(vertexToRoute.size())) continue;
                        const int pr = vertexToRoute[static_cast<size_t>(nv)];
                        if (pr >= 0 && pr < R && pr != r) prio[pr] = 1;
                    }
                }
            }

            bool routeImproved = false;
            int touchedA = -1;
            int touchedB = -1;

            // Randomize neighborhood order for this route.
            this->rng.shuffle(this->neighborhoods.begin(), this->neighborhoods.end());

            for (const auto& neighborhood : this->neighborhoods) {
                partners.clear();
                const int Rnow = static_cast<int>(solution.size());

                // Only clean partners must be checked here. If a partner is still
                // dirty, it will test this route when it is processed. This avoids
                // checking the same route pair twice in the same descent phase.
                for (int p = 0; p < Rnow; ++p) {
                    if (p == r) continue;
                    if (p < static_cast<int>(dirty.size()) && dirty[p]) continue;
                    if (solution[p].empty()) continue;
                    // The pair was already proven non-improving for these exact contents.
                    if (this->cleanPairs.count(pairKey(sig[r], sig[p]))) continue;
                    partners.push_back(p);
                }

                if (partners.empty()) continue;

                if (useTiers) {
                    // Split into a priority tier and a fallback tier, shuffle each
                    // on its own, and try the priority tier first.
                    hotPartners.clear();
                    coldPartners.clear();
                    for (int p : partners) {
                        if (p >= 0 && p < static_cast<int>(prio.size()) && prio[p]) {
                            hotPartners.push_back(p);
                        } else {
                            coldPartners.push_back(p);
                        }
                    }

                    if (!hotPartners.empty()) this->rng.shuffle(hotPartners.begin(), hotPartners.end());
                    if (!coldPartners.empty()) this->rng.shuffle(coldPartners.begin(), coldPartners.end());

                    partners.clear();
                    partners.insert(partners.end(), hotPartners.begin(), hotPartners.end());
                    partners.insert(partners.end(), coldPartners.begin(), coldPartners.end());
                } else {
                    this->rng.shuffle(partners.begin(), partners.end());
                }

                for (int p : partners) {
                    if (r >= static_cast<int>(solution.size()) || p >= static_cast<int>(solution.size())) continue;
                    if (r == p || solution[r].empty() || solution[p].empty()) continue;

                    if (neighborhood->explore(data, context, solution, r, p)) {
                        touchedA = r;
                        touchedB = p;
                        routeImproved = true;
                        break;
                    }

                    if (!neighborhood->symmetric()) {
                        if (neighborhood->explore(data, context, solution, p, r)) {
                            touchedA = p;
                            touchedB = r;
                            routeImproved = true;
                            break;
                        }
                    }
                }

                if (routeImproved) break;
            }

            if (routeImproved) {
                cleanupMove(touchedA, touchedB);
                foundAnyImprovement = true;
                continue;
            }

            // No improving move involving r exists against currently clean routes.
            // Any still-dirty partner will initiate the missing pair checks later.
            for (int p = 0; p < R; ++p) {
                if (p == r || p >= static_cast<int>(dirty.size()) || dirty[p] || solution[p].empty()) continue;
                this->cleanPairs.insert(pairKey(sig[r], sig[p]));
            }
            if (r >= 0 && r < static_cast<int>(dirty.size())) dirty[r] = 0;
        }

        return foundAnyImprovement;
    }

    /** @brief Synchronize `this->routePairs` with the current routes */
    template <typename V>
    const std::vector<std::pair<int, int>>& shuffledRoutePairs(const EchelonSolution<V>& sol, bool symmetric) {
        this->routePairs.clear();
        for (int i = 0; i < sol.size(); ++i) {
            for (int j = i + 1; j < sol.size(); ++j) {
                this->routePairs.emplace_back(i, j);
            }
        }

        if (!symmetric) {
            // If not symmetric, we can also add the reverse pairs
            for (int i = 1; i < sol.size(); ++i) {
                for (int j = 0; j < i; ++j) {
                    this->routePairs.emplace_back(i, j);
                }
            }
        }

        this->rng.shuffle(this->routePairs.begin(), this->routePairs.end());
        return this->routePairs;
    }
};