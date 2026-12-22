#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "DescentState.h"
#include "InterNeighborhood.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/intra/IntraRVND.h"
#include "util/RNG.h"

/**
 * @brief Random Variable Neighborhood Descent for inter-route improvements.
 *
 * Explores neighborhoods between pairs of routes to find improving moves and applies
 * intra-route RVND after each accepted move. The descent keeps nothing between calls
 * except scratch buffers: what earlier descents proved (route contents at a local optimum,
 * route pairs without an improving move) is in the `DescentState` passed by the caller,
 * so only routes changed since the last descent of that echelon are explored again.
 *
 * Each echelon has its own neighborhoods in two tiers. Both tiers are visited in random
 * order (starting with the last improving neighborhood), the second one only after the
 * first finds nothing. On many-route customer solutions, the partners of a route are
 * explored in decreasing order of near-neighbor proximity.
 */
struct InterRVND {
    /// Neighborhoods explored on the routes of one echelon.
    struct Neighborhoods {
        std::vector<std::unique_ptr<InterNeighborhood>> core;      ///< Explored first
        std::vector<std::unique_ptr<InterNeighborhood>> deferred;  ///< Low-yield moves, explored after core fails
    };

    RNG& rng;                       ///< Random number generator for shuffling neighborhoods and routes
    Neighborhoods feNeighborhoods;  ///< Neighborhoods of the first-echelon supply routes
    Neighborhoods seNeighborhoods;  ///< Neighborhoods of the second-echelon customer routes
    IntraRVND& intraRVND;           ///< Intra-route optimizer applied after accepted moves

    /// Minimum route count at which Phase A restricts pivots to geographically close partners.
    static constexpr int GRANULAR_MIN_R = 9;
    /// Nearest-neighbor depth defining close partners during the Phase A hot cascade.
    static constexpr size_t GAMMA_HOT = 12;
    /// Extended granular depth used by the Phase B cold gate (Toth & Vigo 2003; Vidal 2022).
    static constexpr size_t GAMMA_COLD_GATE = 20;
    /// Minimum route count for Phase B cold-pair deferral; first-echelon solutions stay exact.
    static constexpr int COLD_GATE_MIN_R = 16;
    /// Every FULL_SWEEP_PERIOD-th descent of an echelon disables the cold gate to certify all deferred pairs.
    static constexpr uint64_t FULL_SWEEP_PERIOD = 10;

    /**
     * @brief Construct an inter-route RVND optimizer.
     * @param rng Random number generator used for neighborhood, pivot, and tie-break shuffling.
     * @param feNeighborhoods Neighborhoods explored on first-echelon routes.
     * @param seNeighborhoods Neighborhoods explored on second-echelon routes.
     * @param intraRVND Intra-route optimizer invoked on newly modified routes.
     */
    explicit InterRVND(
        RNG& rng, Neighborhoods feNeighborhoods, Neighborhoods seNeighborhoods, IntraRVND& intraRVND
    )
        : rng(rng)
        , feNeighborhoods(std::move(feNeighborhoods))
        , seNeighborhoods(std::move(seNeighborhoods))
        , intraRVND(intraRVND) {}

    /**
     * @brief Run two-phase certification descent on one echelon solution.
     *
     * Dirty routes are first explored against close partners, cascading immediately after
     * each accepted move (Phase A). Once no dirty route remains, hot-clean routes are
     * certified against their remaining distant partners (Phase B). On many-route solutions,
     * geographically disjoint pairs are deferred (recorded as pending, never memoized as
     * clean) until every `FULL_SWEEP_PERIOD`-th descent of that echelon certifies them.
     *
     * @tparam V Vertex type (`int` for customer routes, `FeVertex` for first-echelon routes).
     * @param data Echelon data containing distances, demands, and near-neighbor lists.
     * @param context Dynamic search context (satellite availability and grace periods).
     * @param solution Echelon solution improved in place.
     * @param state What earlier descents of this echelon proved; updated by this one.
     * @return true if at least one improving inter-route move was applied.
     */
    template <typename V>
    bool improve(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, DescentState& state
    ) {
        constexpr bool customerRoutes = std::is_same_v<V, int>;
        state.bind(data);
        const bool fullSweep = (++state.descentCount % FULL_SWEEP_PERIOD) == 0;

        this->openDescent(data, context, solution, state, fullSweep);

        bool improved = false;
        int forced = -1;  // Lower-index touched route to retry first after a move (cascade bias)

        while (true) {
            bool cold = false;
            const int r = this->selectPivot(state, solution, forced, cold);
            forced = -1;
            if (r < 0) break;

            const int R = static_cast<int>(solution.size());
            const bool granular = R >= GRANULAR_MIN_R;
            const bool gate = granular && cold && !fullSweep && R >= COLD_GATE_MIN_R;
            const bool ranked = granular && customerRoutes;

            const bool gated = this->listPartners(data, solution, state, r, cold, gate, ranked);

            int a = -1;
            int b = -1;
            if (!this->partners.empty() && this->explore(data, context, solution, state, r, a, b)) {
                forced = this->commitMove(data, context, solution, state, a, b);
                improved = true;
                continue;
            }

            // Pivot was exhausted against every listed partner under every scheduled neighborhood.
            for (const int p : this->partners) {
                state.cleanPairs.insert(DescentState::pairKey(state.routes[r].sig, state.routes[p].sig));
            }
            state.routes[r].state = cold ? (gated ? Certification::Gated : Certification::Clean)
                                       : (granular ? Certification::HotClean : Certification::Clean);
        }

        state.saveCertification();
        return improved;
    }

   private:
    using Certification = DescentState::Certification;

    /// Reusable descent scratch buffers.
    std::vector<int> candidates;
    std::vector<int> partners;
    std::vector<InterNeighborhood*> order;
    std::vector<int> proximity;

    /**
     * @brief Apply intra-route RVND to route `i` unless its current signature is memoized as optimal.
     * @param data Echelon data.
     * @param context Dynamic search context.
     * @param solution Echelon solution.
     * @param state Descent state of the echelon (record `i` must be up to date).
     * @param i Route index to polish.
     */
    template <typename V>
    void polish(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, DescentState& state, int i
    ) {
        if (solution[i].empty()) return;
        if (state.intraCleanStatistics.record(state.intraClean.contains(state.routes[i].sig))) return;

        this->intraRVND.improve(data, context, solution, i);
        if (i >= static_cast<int>(solution.size())) return;

        state.track(solution, i);
        if (!solution[i].empty()) state.intraClean.insert(state.routes[i].sig);
    }

    /**
     * @brief Sync the mirror with the entry solution, compact memos if needed, polish routes,
     *        and restore certification states from the previous descent of this echelon.
     * @param data Echelon data.
     * @param context Dynamic search context.
     * @param solution Current echelon solution.
     * @param state Descent state of the echelon.
     * @param fullSweep True on every `FULL_SWEEP_PERIOD`-th descent of this echelon.
     */
    template <typename V>
    void openDescent(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, DescentState& state,
        bool fullSweep
    ) {
        state.compactIntraClean(solution);

        // Track and polish every route; routes appended by an intra move are visited by the same loop.
        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            state.track(solution, i);
            this->polish(data, context, solution, state, i);
        }
        state.routes.resize(solution.size());

        state.compactCleanPairs();
        state.restoreCertification(fullSweep);
    }

    /**
     * @brief Select the next pivot route: dirty routes (Phase A) before hot-clean routes (Phase B).
     * @param state Descent state of the echelon.
     * @param solution Current echelon solution.
     * @param forced Preferred dirty route to retry immediately after a move, or -1.
     * @param cold Output flag set to true if a Phase B (`HotClean`) pivot was selected.
     * @return Selected pivot index, or -1 if no unproven route remains.
     */
    template <typename V>
    int selectPivot(const DescentState& state, const EchelonSolution<V>& solution, int forced, bool& cold) {
        const int R = static_cast<int>(solution.size());
        if (forced >= 0 && forced < R && state.routes[forced].state == Certification::Dirty &&
            !solution[forced].empty()) {
            return forced;
        }

        for (const Certification wanted : {Certification::Dirty, Certification::HotClean}) {
            this->candidates.clear();
            for (int i = 0; i < R; ++i) {
                if (state.routes[i].state == wanted && !solution[i].empty()) this->candidates.push_back(i);
            }
            if (!this->candidates.empty()) {
                cold = wanted == Certification::HotClean;
                this->rng.shuffle(this->candidates.begin(), this->candidates.end());
                return this->candidates.front();
            }
        }
        return -1;
    }

    /**
     * @brief Score the geographic proximity of every route to pivot `r`.
     *
     * Each near-neighbor link from a stop of `r` within `depth` adds its rank weight
     * (`depth - k`) to the route holding that neighbor. Same-source routes and routes
     * paired with an infeasible route receive a baseline score of 1; 0 denotes a distant route.
     *
     * @param data Echelon data with `neighborsByDistance`.
     * @param solution Current echelon solution.
     * @param state Descent state of the echelon.
     * @param r Pivot route index.
     * @param depth Near-neighbor cutoff (`GAMMA_HOT` or `GAMMA_COLD_GATE`).
     */
    template <typename V>
    void measureProximity(
        const EchelonData& data, const EchelonSolution<V>& solution, DescentState& state, int r, size_t depth
    ) {
        // First-echelon supply routes may share satellite stops, so refresh ownership in index order.
        if constexpr (!std::is_same_v<V, int>) state.reindex<V>();

        const int R = static_cast<int>(solution.size());
        const bool pivotInfeasible = !solution[r].isFeasible();
        this->proximity.assign(static_cast<size_t>(R), 0);
        for (int p = 0; p < R; ++p) {
            this->proximity[p] =
                pivotInfeasible || !solution[p].isFeasible() || solution[p].source == solution[r].source;
        }

        const int tables = static_cast<int>(data.neighborsByDistance.size());
        const int owners = static_cast<int>(state.owner.size());
        for (int i = 0; i < static_cast<int>(solution[r].size()); ++i) {
            const int vertex = solution[r].id(i);
            if (vertex < 0 || vertex >= tables) continue;

            const auto& neighbors = data.neighborsByDistance[vertex];
            const size_t limit = std::min<size_t>(neighbors.size(), depth);
            for (size_t k = 0; k < limit; ++k) {
                const int other = static_cast<int>(neighbors[k]);
                if (other < 0 || other >= owners) continue;
                const int route = state.owner[other];
                if (route >= 0 && route < R) this->proximity[route] += static_cast<int>(depth - k);
            }
        }
    }

    /**
     * @brief Populate `this->partners` with unproven non-dirty partners of pivot `r`.
     *
     * Dirty partners are skipped because they test the pair when selected as pivots
     * themselves. In Phase A, distant partners (`proximity == 0`) are filtered before
     * probing `cleanPairs`; in gated Phase B, unproven distant partners are deferred
     * rather than memoized. When `ranked` is true, partners are ordered closest first.
     *
     * @param data Echelon data.
     * @param solution Current echelon solution.
     * @param state Descent state of the echelon.
     * @param r Pivot route index.
     * @param cold True during Phase B certification.
     * @param gate True if distant Phase B partners should be deferred to a full sweep.
     * @param ranked True to sort partners by decreasing proximity score.
     * @return true if at least one unproven distant partner was deferred.
     */
    template <typename V>
    bool listPartners(
        const EchelonData& data, const EchelonSolution<V>& solution, DescentState& state, int r, bool cold, bool gate,
        bool ranked
    ) {
        const int R = static_cast<int>(solution.size());
        this->partners.clear();
        for (int p = 0; p < R; ++p) {
            if (p == r || state.routes[p].state == Certification::Dirty || solution[p].empty()) continue;
            this->partners.push_back(p);
        }
        if (this->partners.empty()) return false;

        const bool nearOnly = !cold && R >= GRANULAR_MIN_R;
        if (nearOnly || gate || ranked) {
            this->measureProximity(data, solution, state, r, cold ? GAMMA_COLD_GATE : GAMMA_HOT);
        }

        bool gated = false;
        size_t kept = 0;
        const uint64_t pivotSig = state.routes[r].sig;
        for (const int p : this->partners) {
            if (nearOnly && this->proximity[p] == 0) continue;  // Skip distant pairs before probing the memo
            const uint64_t key = DescentState::pairKey(pivotSig, state.routes[p].sig);
            if (state.cleanPairStatistics.record(state.cleanPairs.contains(key))) continue;
            if (gate && this->proximity[p] == 0) {
                gated = true;
                continue;
            }
            this->partners[kept++] = p;
        }
        this->partners.resize(kept);

        if (ranked && kept > 1) this->rankPartners();
        return gated;
    }

    /** @brief Order `this->partners` by decreasing proximity, random among ties (stable insertion sort). */
    void rankPartners() {
        this->rng.shuffle(this->partners.begin(), this->partners.end());
        for (size_t i = 1; i < this->partners.size(); ++i) {
            const int p = this->partners[i];
            size_t j = i;
            for (; j > 0 && this->proximity[this->partners[j - 1]] < this->proximity[p]; --j) {
                this->partners[j] = this->partners[j - 1];
            }
            this->partners[j] = p;
        }
    }

    /** @brief Append a neighborhood tier in random order, rotating `lastWin` to the front of its tier. */
    void appendTier(const std::vector<std::unique_ptr<InterNeighborhood>>& tier, const InterNeighborhood* lastWin) {
        const auto start = static_cast<std::ptrdiff_t>(this->order.size());
        for (const auto& neighborhood : tier) this->order.push_back(neighborhood.get());
        const auto begin = this->order.begin() + start;
        this->rng.shuffle(begin, this->order.end());
        const auto winner = std::find(begin, this->order.end(), lastWin);
        if (winner != this->order.end()) std::rotate(begin, winner, winner + 1);
    }

    /**
     * @brief Apply the first improving move between pivot `r` and `this->partners`, tier by tier.
     * @param data Echelon data.
     * @param context Dynamic search context.
     * @param solution Echelon solution improved in place.
     * @param state Descent state of the echelon.
     * @param r Pivot route index.
     * @param a Output first route index of the applied move.
     * @param b Output second route index of the applied move.
     * @return true if an improving move was applied.
     */
    template <typename V>
    bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, DescentState& state, int r,
        int& a, int& b
    ) {
        this->order.clear();
        const Neighborhoods& tiers = std::is_same_v<V, int> ? this->seNeighborhoods : this->feNeighborhoods;
        this->appendTier(tiers.core, state.lastWin);
        this->appendTier(tiers.deferred, state.lastWin);

        for (InterNeighborhood* neighborhood : this->order) {
            const bool symmetric = neighborhood->symmetric();
            for (const int p : this->partners) {
                if (neighborhood->search(data, context, solution, r, p)) {
                    a = r;
                    b = p;
                } else if (!symmetric && neighborhood->search(data, context, solution, p, r)) {
                    a = p;
                    b = r;
                } else {
                    continue;
                }
                state.lastWin = neighborhood;
                return true;
            }
        }
        return false;
    }

    /**
     * @brief Update the route table after a move: erase emptied routes while preserving surviving
     *        route states, then re-polish and mark dirty every route whose contents changed
     *        (including a third route modified by a compound move such as an ejection chain).
     * @param data Echelon data.
     * @param context Dynamic search context.
     * @param solution Current echelon solution.
     * @param state Descent state of the echelon.
     * @param a First route index reported by the move.
     * @param b Second route index reported by the move.
     * @return Route index to prioritize next (`min(a, b)`), or -1 if a route was removed.
     */
    template <typename V>
    int commitMove(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, DescentState& state, int a,
        int b
    ) {
        if (a >= 0 && a < static_cast<int>(state.routes.size())) state.routes[a].state = Certification::Dirty;
        if (b >= 0 && b < static_cast<int>(state.routes.size())) state.routes[b].state = Certification::Dirty;

        bool removed = false;
        for (int i = static_cast<int>(solution.size()) - 1; i >= 0; --i) {
            if (!solution[i].empty() || (i != a && i != b)) continue;
            solution.removeRoute(i);
            if (i < static_cast<int>(state.routes.size())) state.routes.erase(state.routes.begin() + i);
            removed = true;
        }
        if (removed) state.reindex<V>();

        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            if (!state.track(solution, i)) continue;
            state.routes[i].state = Certification::Dirty;
            this->polish(data, context, solution, state, i);
        }
        state.routes.resize(solution.size());

        return removed ? -1 : std::min(a, b);
    }
};
