#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "InterNeighborhood.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/intra/IntraRVND.h"
#include "util/CallStatistics.h"
#include "util/FlatU64Set.h"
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

    /// Memo of route-content pairs with no improving inter-route move.
    FlatU64Set cleanPairs;
    /// Memo of route contents already at an intra-route local optimum.
    FlatU64Set intraClean;

    MemoStatistics cleanPairStatistics;   ///< Lookups of `cleanPairs` when the partners of a route are listed
    MemoStatistics intraCleanStatistics;  ///< Lookups of `intraClean` before an intra-route descent

    /**
     * Contents that were fully certified at the end of the last descent.
     * Certification of a descent covers every pair among the contents present
     * at its end, so a route whose content is in this list can start the next
     * descent already clean: its pairs with other certified contents are
     * proven, and its pairs with new contents are explored from the new
     * contents' side.
     */
    std::vector<uint64_t> certifiedContents;

    /// Neighborhood that found the last improving move (move-to-front momentum).
    int lastWinNeigh = -1;

    /**
     * Contents whose cold (geographically unrelated) partners were gated out
     * of a Phase B certification instead of being exactly proven. They resume
     * the pending cold proof in the next descent (state 2) rather than being
     * marked certified, so a later full sweep still reaches those pairs.
     */
    std::vector<uint64_t> coldPendingContents;

    /// Extended granular depth of the Phase B cold gate (Toth & Vigo 2003;
    /// Vidal 2022 HGS-CVRP): a cold partner is explored only if it serves the
    /// same satellite, is infeasible, or holds one of the GAMMA_COLD_GATE
    /// nearest neighbors of a customer of the pivot. Geographically disjoint
    /// pairs almost never admit an improving move, yet proving them clean
    /// under all neighborhoods is the dominant descent cost on 200-300
    /// customer instances.
    static constexpr size_t GAMMA_COLD_GATE = 20;
    /// The cold gate only pays off on many-route solutions; below this route
    /// count Phase B stays exactly exhaustive (this also keeps the first
    /// echelon, R <= 10, fully exact).
    static constexpr int COLD_GATE_MIN_R = 16;
    /// Every FULL_SWEEP_PERIOD-th descent disables the cold gate and
    /// certifies every pending pair exactly, so long-range moves stay
    /// reachable without paying the O(R^2) cold proof every descent.
    static constexpr uint64_t FULL_SWEEP_PERIOD = 10;
    /// Descents run so far; drives the periodic full sweep.
    uint64_t descentCount = 0;

    /// Memos are compacted (keeping only entries describing the current route
    /// contents) when they reach this size, which bounds the memory they use.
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
     * Two-phase certification descent.
     *
     * Phase A (hot cascade): routes whose content changed are pivoted against
     * hot partners only (same satellite, infeasible, or sharing one of the 12
     * nearest neighbors of a customer of the pivot). Improving moves cascade
     * here at granular cost; the expensive geographically unrelated partners
     * are NOT re-proven after every cascade step.
     *
     * Phase B (cold certification): once no hot-dirty route remains, each
     * hot-clean route is certified against its remaining (cold) partners under
     * all neighborhoods. A cold move re-triggers Phase A. On many-route
     * solutions the cold proof is granular: partners that share the pivot's
     * satellite, are infeasible, or hold one of the GAMMA_COLD_GATE nearest
     * neighbors of a pivot customer are explored; geographically disjoint
     * pairs are deferred (recorded as pending, never memoized as clean), and
     * a periodic full sweep certifies them exactly. The descent therefore ends
     * with every pair of co-present contents either exactly explored under
     * every neighborhood with no improving move, or explicitly pending for a
     * full sweep — the same local-optimality guarantee at a fraction of the
     * cost, because intermediate cascade contents never pay the O(R) cold proof
     * and disjoint pairs never pay it on every descent.
     *
     * @param data The echelon data containing distance information
     * @param context The search context containing dynamic search information
     * @param solution The echelon solution to be improved
     * @return true if any improvement was found, false otherwise
     */
    template <typename V>
    bool improve(const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution) {
        bool foundAnyImprovement = false;

        // Periodic full sweep: every FULL_SWEEP_PERIOD-th descent disables the
        // granular cold gate so every deferred (gated) pair is certified exactly.
        ++this->descentCount;
        const bool fullSweep = (this->descentCount % FULL_SWEEP_PERIOD) == 0;

        // Bounded intra memo: compact to the entries describing current contents.
        if (this->intraClean.count > MAX_MEMO_SIZE) {
            FlatU64Set kept;
            const int Rv = static_cast<int>(solution.size());
            for (int i = 0; i < Rv; ++i) { const uint64_t s = routeSig(data, solution[i]); if (this->intraClean.contains(s)) kept.insert(s); }
            this->intraClean = std::move(kept);
        }

        // Initial intra-route RVND on every route whose contents are not yet at
        // a local optimum. Contents polished earlier (initial loop or post-move
        // cleanups of any descent) hit the memo and are skipped.
        for (int r = 0; r < static_cast<int>(solution.size()); ++r) {
            if (solution[r].empty()) continue;
            if (this->intraCleanStatistics.record(this->intraClean.contains(routeSig(data, solution[r])))) continue;
            this->intraRVND.improve(data, context, solution, r);
            if (r < static_cast<int>(solution.size()) && !solution[r].empty()) {
                this->intraClean.insert(routeSig(data, solution[r]));
            }
        }

        // Content signatures of the current routes.
        const int R0 = static_cast<int>(solution.size());
        std::vector<uint64_t> sig(static_cast<size_t>(R0), 0);
        for (int i = 0; i < R0; ++i) sig[static_cast<size_t>(i)] = routeSig(data, solution[i]);

        // Bounded pair memo: compact to the pairs of current route contents,
        // avoiding the abrupt full-flush re-proof spikes of a hard clear.
        if (this->cleanPairs.count > MAX_MEMO_SIZE) {
            FlatU64Set kept;
            for (int i = 0; i < R0; ++i) {
                for (int j = i + 1; j < R0; ++j) {
                    const uint64_t k = pairKey(sig[static_cast<size_t>(i)], sig[static_cast<size_t>(j)]); if (this->cleanPairs.contains(k)) kept.insert(k);
                }
            }
            this->cleanPairs = std::move(kept);
        }

        // Route certification states, in exact index correspondence with routes:
        //   0 = CLEAN      fully certified against every co-present content,
        //   1 = HOT_DIRTY   content changed, needs exploration against hot partners,
        //   2 = HOT_CLEAN   hot partners proven, cold certification pending,
        //   3 = GATED      cold partners gated out this descent, pending a full sweep.
        std::vector<uint8_t> state(static_cast<size_t>(R0), 1);
        for (int i = 0; i < R0; ++i) {
            if (solution[i].empty()) {
                state[static_cast<size_t>(i)] = 0;
                continue;
            }
            for (uint64_t c : this->certifiedContents) {
                if (c == sig[static_cast<size_t>(i)]) {
                    state[static_cast<size_t>(i)] = 0;
                    break;
                }
            }
            if (state[static_cast<size_t>(i)] == 1) {
                // Content was hot-proven but its cold partners were gated out of
                // the last descent's Phase B: resume the pending cold proof
                // (state 2) instead of re-running the hot phase.
                for (uint64_t c : this->coldPendingContents) {
                    if (c == sig[static_cast<size_t>(i)]) {
                        state[static_cast<size_t>(i)] = 2;
                        break;
                    }
                }
            }
        }

        std::vector<int> candidates;
        std::vector<int> partners;
        std::vector<char> prio;
        std::vector<int> vertexToRoute;
        bool mapStale = true;

        // Content signatures of the previous refresh, used to detect routes
        // silently modified by a compound move (e.g. a third route of swap*).
        std::vector<uint64_t> oldSig;
        bool sigStale = false;
        // Whether oldSig is index-aligned with the solution (no route insertion
        // or removal happened since the last refresh).
        bool sigDiffOk = true;

        // Route to retry first after a successful move (localized cascade bias).
        int forcedRoute = -1;

        // Neighborhood visiting order (indices into this->neighborhoods).
        std::vector<int> neighOrder;

        // Conservative reset: everything must be re-explored once. Used after
        // route insertions/removals, where index bookkeeping becomes unreliable.
        auto markAllDirty = [&]() {
            for (auto& s : state) s = 1;
            mapStale = true;
            sigStale = true;
            sigDiffOk = false;
        };

        // Keep the state vector in exact index correspondence with the routes.
        auto syncNewRoutes = [&]() -> bool {
            bool changed = false;
            while (state.size() < solution.size()) {
                state.push_back(1);
                changed = true;
            }
            if (state.size() != solution.size()) {
                state.resize(solution.size(), 1);
                changed = true;
            }
            if (changed) markAllDirty();
            return changed;
        };

        // Intra-route polish with memo: skip contents already at an intra local
        // optimum, and cache freshly polished contents so later descents skip them.
        auto polishRoute = [&](int x) {
            if (x < 0 || x >= static_cast<int>(solution.size())) return;
            if (solution[x].empty()) return;
            if (this->intraCleanStatistics.record(this->intraClean.contains(routeSig(data, solution[x])))) return;
            this->intraRVND.improve(data, context, solution, x);
            if (x < static_cast<int>(solution.size()) && !solution[x].empty()) {
                this->intraClean.insert(routeSig(data, solution[x]));
            }
        };

        // Apply post-move cleanup: polish the touched routes, re-dirty them, and
        // retry the lower-index one first (cascade bias). a and b are the two
        // routes reported by the successful neighborhood; a compound move may
        // have silently modified a third route, which the signature diff at the
        // next refresh will catch and re-dirty.
        auto cleanupMove = [&](int a, int b) {
            const bool structural = syncNewRoutes();
            mapStale = true;
            sigStale = true;
            forcedRoute = -1;

            if (a > b) std::swap(a, b);

            if (a == b) {
                bool removed = false;
                if (a >= 0 && a < static_cast<int>(solution.size())) {
                    if (solution[a].empty()) {
                        solution.removeRoute(a);
                        if (a < static_cast<int>(state.size())) state.erase(state.begin() + a);
                        removed = true;
                    } else {
                        polishRoute(a);
                        if (a < static_cast<int>(state.size())) state[static_cast<size_t>(a)] = 1;
                    }
                }
                if (state.size() != solution.size()) {
                    state.resize(solution.size(), 1);
                    markAllDirty();
                } else if (removed || structural) {
                    // Indices shifted: re-explore everything once (memo hits make it cheap).
                    markAllDirty();
                } else if (a >= 0 && a < static_cast<int>(state.size()) && state[static_cast<size_t>(a)] == 1) {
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
                    if (b < static_cast<int>(state.size())) state.erase(state.begin() + b);
                    removedB = true;
                } else {
                    polishRoute(b);
                }
            }

            if (a >= 0 && a < static_cast<int>(solution.size())) {
                if (solution[a].empty()) {
                    solution.removeRoute(a);
                    if (a < static_cast<int>(state.size())) state.erase(state.begin() + a);
                    removedA = true;
                } else {
                    polishRoute(a);
                }
            }

            if (removedA || removedB || structural) {
                if (state.size() != solution.size()) state.resize(solution.size(), 1);
                markAllDirty();
                return;
            }

            // Mark surviving touched routes hot-dirty.
            if (a >= 0 && a < static_cast<int>(state.size())) state[static_cast<size_t>(a)] = 1;
            if (b >= 0 && b < static_cast<int>(state.size())) state[static_cast<size_t>(b)] = 1;

            // Cascade: retry the surviving touched route first (prefer the lower
            // index, which just received intra polish).
            if (a >= 0 && a < static_cast<int>(state.size()) && state[static_cast<size_t>(a)] == 1) {
                forcedRoute = a;
            } else if (b >= 0 && b < static_cast<int>(state.size()) && state[static_cast<size_t>(b)] == 1) {
                forcedRoute = b;
            }
        };

        while (true) {
            if (syncNewRoutes()) forcedRoute = -1;
            const int R = static_cast<int>(solution.size());

            // Refresh content signatures, diffed against the previous signatures
            // so that routes silently modified by a compound move (a third route
            // touched by swap*) are re-dirtied and intra-polished before they
            // take part in any further exploration or certification.
            if (sigStale) {
                oldSig.swap(sig);
                sig.assign(static_cast<size_t>(R), 0);
                for (int ri = 0; ri < R; ++ri) sig[static_cast<size_t>(ri)] = routeSig(data, solution[ri]);
                if (sigDiffOk && static_cast<int>(oldSig.size()) == R) {
                    for (int ri = 0; ri < R; ++ri) {
                        if (sig[static_cast<size_t>(ri)] != oldSig[static_cast<size_t>(ri)] &&
                            ri < static_cast<int>(state.size()) &&
                            state[static_cast<size_t>(ri)] != 1 &&
                            !solution[ri].empty()) {
                            state[static_cast<size_t>(ri)] = 1;
                            polishRoute(ri);
                            if (ri < static_cast<int>(solution.size()) && !solution[ri].empty()) {
                                sig[static_cast<size_t>(ri)] = routeSig(data, solution[ri]);
                            }
                        }
                    }
                }
                sigDiffOk = true;
                sigStale = false;
            }

            // Phase A has priority: while any route is hot-dirty, cascades run
            // against hot partners only. Phase B certifies the cold partners of
            // hot-clean routes once the hot descent has converged.
            candidates.clear();
            for (int i = 0; i < R; ++i) {
                if (i < static_cast<int>(state.size()) && state[static_cast<size_t>(i)] == 1 && !solution[i].empty()) {
                    candidates.push_back(i);
                }
            }
            bool phaseB = false;
            if (candidates.empty()) {
                phaseB = true;
                for (int i = 0; i < R; ++i) {
                    if (i < static_cast<int>(state.size()) && state[static_cast<size_t>(i)] == 2 && !solution[i].empty()) {
                        candidates.push_back(i);
                    }
                }
                if (candidates.empty()) break;
            }

            // Prefer the forced cascade route when it is still hot-dirty; this
            // exploits freshly freed slack/geometry right after a move.
            int r;
            if (!phaseB && forcedRoute >= 0 && forcedRoute < R &&
                forcedRoute < static_cast<int>(state.size()) &&
                state[static_cast<size_t>(forcedRoute)] == 1 &&
                !solution[forcedRoute].empty()) {
                r = forcedRoute;
            } else {
                this->rng.shuffle(candidates.begin(), candidates.end());
                r = candidates.front();
            }
            forcedRoute = -1;

            // Hot-partner classification for many-route solutions: partners that
            // share r's source, are infeasible, or hold one of r's closest
            // vertices. Small solutions skip this entirely and every partner is
            // hot, so the descent degenerates to the exact exhaustive scheme.
            // In Phase B the same flags act as a granular cold gate (extended
            // depth): geographically disjoint partners are deferred instead of
            // being exactly proven, and a periodic full sweep certifies them.
            const bool useTiers = R > 8;
            const bool coldGate = useTiers && phaseB && !fullSweep && R >= COLD_GATE_MIN_R;
            if (useTiers && (!phaseB || coldGate)) {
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
                        prio[static_cast<size_t>(p)] = 1;
                    }
                }

                // Granular closeness: flag partners containing one of r's nearest
                // vertices. The hot phase uses the tight granular depth (12);
                // the cold gate uses the extended depth so that only truly
                // disjoint pairs are deferred to a full sweep.
                const size_t gammaLim = phaseB ? GAMMA_COLD_GATE : static_cast<size_t>(12);
                const int rLen = static_cast<int>(solution[r].size());
                const int nbrTables = static_cast<int>(data.neighborsByDistance.size());
                for (int i = 0; i < rLen; ++i) {
                    const int vid = solution[r].id(i);
                    if (vid < 0 || vid >= nbrTables) continue;
                    const auto& nbrs = data.neighborsByDistance[static_cast<size_t>(vid)];
                    size_t lim = nbrs.size();
                    if (lim > gammaLim) lim = gammaLim;
                    for (size_t k = 0; k < lim; ++k) {
                        const int nv = static_cast<int>(nbrs[k]);
                        if (nv < 0 || nv >= static_cast<int>(vertexToRoute.size())) continue;
                        const int pr = vertexToRoute[static_cast<size_t>(nv)];
                        if (pr >= 0 && pr < R && pr != r) prio[static_cast<size_t>(pr)] = 1;
                    }
                }
            }

            // Partner list, built once per pivot and shared by all neighborhoods:
            // without a successful move neither the contents nor the route set
            // change. Hot-dirty partners are skipped: they will test this route
            // when they are processed as a pivot themselves, so no pair is ever
            // checked twice. In Phase A only hot partners are listed; the cold
            // ones are deferred to this route's Phase B certification. In
            // Phase B the memo filter leaves exactly the unproven (cold) pairs.
            partners.clear();
            bool gatedAny = false;
            for (int p = 0; p < R; ++p) {
                if (p == r) continue;
                if (p < static_cast<int>(state.size()) && state[static_cast<size_t>(p)] == 1) continue;
                if (solution[p].empty()) continue;
                // The pair was already proven non-improving for these exact contents.
                const uint64_t pair = pairKey(sig[static_cast<size_t>(r)], sig[static_cast<size_t>(p)]);
                if (this->cleanPairStatistics.record(this->cleanPairs.contains(pair))) continue;
                if (useTiers && !phaseB && !prio[static_cast<size_t>(p)]) continue;
                // Cold gate: geographically disjoint partners are deferred, NOT
                // memoized as clean, so a later full sweep still certifies this
                // pair exactly and the deferral is never silently dropped.
                if (coldGate && !prio[static_cast<size_t>(p)]) {
                    gatedAny = true;
                    continue;
                }
                partners.push_back(p);
            }

            bool routeImproved = false;
            int touchedA = -1;
            int touchedB = -1;

            if (!partners.empty()) {
                // Neighborhood visiting order: random (classic RVND
                // diversification), with the last successful neighborhood moved
                // to the front so productive move types (e.g. ejection chains)
                // are retried first during cascades. Full coverage is unchanged:
                // every neighborhood still runs before a pivot is certified.
                neighOrder.clear();
                for (size_t i = 0; i < this->neighborhoods.size(); ++i) neighOrder.push_back(static_cast<int>(i));
                this->rng.shuffle(neighOrder.begin(), neighOrder.end());
                if (this->lastWinNeigh >= 0 && this->lastWinNeigh < static_cast<int>(neighOrder.size())) {
                    for (size_t i = 0; i < neighOrder.size(); ++i) {
                        if (neighOrder[i] == this->lastWinNeigh) {
                            for (size_t j = i; j > 0; --j) neighOrder[j] = neighOrder[j - 1];
                            neighOrder[0] = this->lastWinNeigh;
                            break;
                        }
                    }
                }

                for (int ni : neighOrder) {
                    if (ni < 0 || ni >= static_cast<int>(this->neighborhoods.size())) continue;
                    const auto& neighborhood = this->neighborhoods[static_cast<size_t>(ni)];

                    for (int p : partners) {
                        if (r >= static_cast<int>(solution.size()) || p >= static_cast<int>(solution.size())) continue;
                        if (r == p || solution[r].empty() || solution[p].empty()) continue;

                        if (neighborhood->search(data, context, solution, r, p)) {
                            touchedA = r;
                            touchedB = p;
                            routeImproved = true;
                            this->lastWinNeigh = ni;
                            break;
                        }

                        if (!neighborhood->symmetric()) {
                            if (neighborhood->search(data, context, solution, p, r)) {
                                touchedA = p;
                                touchedB = r;
                                routeImproved = true;
                                this->lastWinNeigh = ni;
                                break;
                            }
                        }
                    }

                    if (routeImproved) break;
                }
            }

            if (routeImproved) {
                cleanupMove(touchedA, touchedB);
                foundAnyImprovement = true;
                continue;
            }

            // The pivot was fully explored against every listed partner under
            // every neighborhood: memoize those pairs and advance the
            // certification state. With tiers off (small solutions) the pivot
            // already covered every partner, so it is fully certified at once.
            for (int p : partners) {
                if (p < 0 || p >= static_cast<int>(solution.size()) || p == r) continue;
                if (solution[p].empty()) continue;
                this->cleanPairs.insert(pairKey(sig[static_cast<size_t>(r)], sig[static_cast<size_t>(p)]));
            }
            if (r >= 0 && r < static_cast<int>(state.size())) {
                if (phaseB) {
                    // Gated pairs were deferred, not proven: keep the content
                    // cold-pending (state 3) so a later full sweep certifies it
                    // exactly instead of the gate dropping the pair forever.
                    state[static_cast<size_t>(r)] = gatedAny ? 3 : 0;
                } else {
                    state[static_cast<size_t>(r)] = useTiers ? 2 : 0;
                }
            }
        }

        // Record the certification outcome per content: only contents that were
        // exactly certified may start the next descent clean; contents whose
        // cold partners were gated out stay pending and resume their cold proof
        // (state 2) next descent, so the periodic full sweep still reaches them.
        this->certifiedContents.clear();
        this->coldPendingContents.clear();
        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            if (solution[i].empty()) continue;
            if (i >= static_cast<int>(state.size())) continue;
            const uint64_t s = routeSig(data, solution[i]);
            if (state[static_cast<size_t>(i)] == 0) {
                this->certifiedContents.push_back(s);
            } else if (state[static_cast<size_t>(i)] >= 2) {
                this->coldPendingContents.push_back(s);
            }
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
