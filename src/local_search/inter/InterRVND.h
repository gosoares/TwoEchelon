#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "InterNeighborhood.h"
#include "InterReinsertionNeigh.h"
#include "InterSwapNeigh.h"
#include "InterSwapStarNeigh.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "local_search/intra/IntraRVND.h"
#include "util/CallStatistics.h"
#include "util/FlatU64Set.h"
#include "util/RNG.h"

/**
 * @brief Random Variable Neighborhood Descent for inter-route improvements.
 *
 * Explores neighborhoods between pairs of routes to find improving moves and applies
 * intra-route RVND after each accepted move. Three mechanisms avoid redundant work
 * across consecutive descents:
 *  - Separate per-echelon route tables mirror each solution (stops, content signature,
 *    certification state, and vertex-to-route ownership) across alternating first- and
 *    second-echelon descents, so unchanged routes are never rehashed and surviving route
 *    states are preserved when an emptied route is removed.
 *  - Per-echelon neighborhood schedules built at construction run core moves in random
 *    order (with move-to-front momentum for the last improving neighborhood) before
 *    deferred long-block moves, and omit short swaps already covered by SWAP* on
 *    second-echelon customer routes while keeping all neighborhoods on supply routes.
 *  - Two bounded memos keyed by route signatures remember intra-route local optima and
 *    route pairs already proven non-improving; on many-route customer solutions, unproven
 *    partners are explored in decreasing order of near-neighbor proximity.
 */
struct InterRVND {
    RNG& rng;  ///< Random number generator for shuffling neighborhoods and route pairs
    std::vector<std::unique_ptr<InterNeighborhood>> neighborhoods;  ///< Inter-route neighborhood operators
    IntraRVND& intraRVND;  ///< Intra-route optimizer applied after accepted moves

    /// Pairs of route indices (i, j) where i < j, used for route-based local search moves.
    std::vector<std::pair<int, int>> routePairs;

    /// Memo of route-content pairs with no improving inter-route move.
    FlatU64Set cleanPairs;
    /// Memo of route contents already at an intra-route local optimum.
    FlatU64Set intraClean;

    MemoStatistics cleanPairStatistics;   ///< Lookups of `cleanPairs` when listing pivot partners
    MemoStatistics intraCleanStatistics;  ///< Lookups of `intraClean` before intra-route descent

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
    /// Memos are compacted to entries matching current routes once they exceed this size.
    static constexpr size_t MAX_MEMO_SIZE = 400000;

    /**
     * @brief Construct an inter-route RVND optimizer and precompute per-echelon schedules.
     * @param rng Random number generator used for neighborhood, pivot, and tie-break shuffling.
     * @param neighborhoods Inter-route neighborhoods owned by this descent.
     * @param intraRVND Intra-route optimizer invoked on newly modified routes.
     */
    explicit InterRVND(RNG& rng, std::vector<std::unique_ptr<InterNeighborhood>>& neighborhoods, IntraRVND& intraRVND)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods))
        , intraRVND(intraRVND) {
        this->buildSchedules();
    }

    /** @brief SplitMix64 finalizer used to combine route and pair signatures. */
    static uint64_t mix64(uint64_t x) {
        x ^= x >> 33;
        x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33;
        x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33;
        return x;
    }

    /**
     * @brief Compute a content signature of a route (source, visiting order, and delivered quantities).
     * @tparam Rt Route type (`Route<int>` or `Route<FeVertex>`).
     * @param data Echelon data providing delivered demands.
     * @param route Route to hash.
     * @return 64-bit content hash.
     */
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

    /**
     * @brief Compute an order-independent hash key for an unordered pair of route signatures.
     * @param a First route signature.
     * @param b Second route signature.
     * @return 64-bit unordered pair key.
     */
    static uint64_t pairKey(uint64_t a, uint64_t b) {
        if (a > b) std::swap(a, b);
        return mix64(a * 0x9e3779b97f4a7c15ULL + b + 0x7f4a7c15ULL);
    }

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
     * @return true if at least one improving inter-route move was applied.
     */
    template <typename V>
    bool improve(const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution) {
        constexpr bool customerRoutes = std::is_same_v<V, int>;
        Echelon& ech = customerRoutes ? this->customerEchelon : this->supplyEchelon;
        const bool fullSweep = (++ech.descentCount % FULL_SWEEP_PERIOD) == 0;

        this->openDescent(data, context, solution, ech, fullSweep);

        bool improved = false;
        int forced = -1;  // Lower-index touched route to retry first after a move (cascade bias)

        while (true) {
            bool cold = false;
            const int r = this->selectPivot(ech, solution, forced, cold);
            forced = -1;
            if (r < 0) break;

            const int R = static_cast<int>(solution.size());
            const bool granular = R >= GRANULAR_MIN_R;
            const bool gate = granular && cold && !fullSweep && R >= COLD_GATE_MIN_R;
            const bool ranked = granular && customerRoutes;

            const bool gated = this->listPartners(data, solution, ech, r, cold, gate, ranked);

            int a = -1;
            int b = -1;
            if (!this->partners.empty() && this->explore(data, context, solution, ech, r, a, b)) {
                forced = this->commitMove(data, context, solution, ech, a, b);
                improved = true;
                continue;
            }

            // Pivot was exhausted against every listed partner under every scheduled neighborhood.
            for (const int p : this->partners) {
                this->cleanPairs.insert(pairKey(ech.routes[r].sig, ech.routes[p].sig));
            }
            ech.routes[r].state = cold ? (gated ? State::Gated : State::Clean)
                                       : (granular ? State::HotClean : State::Clean);
        }

        this->closeDescent(ech, solution);
        return improved;
    }

    /**
     * @brief Build and shuffle all route index pairs for external callers.
     * @tparam V Vertex type of the solution.
     * @param sol Echelon solution whose route indices are paired.
     * @param symmetric If false, include both (i, j) and (j, i).
     * @return Reference to the shuffled `routePairs` buffer.
     */
    template <typename V>
    const std::vector<std::pair<int, int>>& shuffledRoutePairs(const EchelonSolution<V>& sol, bool symmetric) {
        this->routePairs.clear();
        for (int i = 0; i < sol.size(); ++i) {
            for (int j = i + 1; j < sol.size(); ++j) {
                this->routePairs.emplace_back(i, j);
            }
        }

        if (!symmetric) {
            for (int i = 1; i < sol.size(); ++i) {
                for (int j = 0; j < i; ++j) {
                    this->routePairs.emplace_back(i, j);
                }
            }
        }

        this->rng.shuffle(this->routePairs.begin(), this->routePairs.end());
        return this->routePairs;
    }

   private:
    /// Certification state of one route inside a descent.
    enum class State : uint8_t {
        Clean,     ///< Certified against every co-present route
        Dirty,     ///< Contents changed: needs exploration against close partners
        HotClean,  ///< Close partners proven, distant partners pending Phase B
        Gated,     ///< Distant partners deferred to the next full sweep
    };

    /// Persistent mirror of one route in an echelon solution.
    struct RouteRecord {
        int source = -1;
        uint64_t sig = 0;
        State state = State::Dirty;
        std::vector<int> stops;  ///< Customer ids (stride 1) or (id, demand) pairs (stride 2)
    };

    /// Two-tier neighborhood visiting schedule for one echelon.
    struct Schedule {
        std::vector<int> core;      ///< Explored first in random order
        std::vector<int> deferred;  ///< Low-yield long-block moves explored after core moves fail
    };

    /// Persistent state kept per echelon so alternating FE and SE descents never clobber each other.
    struct Echelon {
        std::vector<RouteRecord> routes;
        std::vector<int> owner;             ///< Current route index of each vertex id
        std::vector<uint64_t> certified;    ///< Sorted signatures fully certified by the last descent
        std::vector<uint64_t> coldPending;  ///< Sorted signatures whose distant partners were deferred
        Schedule schedule;
        const EchelonData* data = nullptr;  ///< Instance currently mirrored by `routes`
        uint64_t descentCount = 0;          ///< Per-echelon counter driving `FULL_SWEEP_PERIOD`
        int lastWin = -1;                   ///< Last improving neighborhood index for move-to-front momentum
    };

    Echelon supplyEchelon;    ///< First echelon (`FeVertex`)
    Echelon customerEchelon;  ///< Second echelon (`int`)

    /// Reusable descent scratch buffers.
    std::vector<int> candidates;
    std::vector<int> partners;
    std::vector<int> order;
    std::vector<int> proximity;

    /** @brief Test whether a neighborhood pointer matches any of the listed concrete types. */
    template <typename... Ns>
    static bool isAnyOf(const InterNeighborhood* n) {
        return (... || (dynamic_cast<const Ns*>(n) != nullptr));
    }

    /**
     * @brief Partition neighborhoods into per-echelon visiting tiers.
     *
     * First-echelon truck routes visit every neighborhood in a single tier (truck SWAP*
     * only covers 1-1 exchanges, so 1-2 and 2-2 swaps stay active there). On second-echelon
     * customer routes, 1-1, 1-2, and 2-2 swaps are omitted when `InterSwapStarNeigh` is
     * present because customer SWAP* subsumes them, and low-yield long-block moves
     * (`InterSwap<1,3>`, `<2,3>`, `<3,3>`, `InterReinsertion<2>`, `<3>`) run in a second
     * tier after core neighborhoods fail (Accorsi & Vigo 2021; Bezerra et al. 2023).
     */
    void buildSchedules() {
        bool hasSwapStar = false;
        for (const auto& n : this->neighborhoods) hasSwapStar |= isAnyOf<InterSwapStarNeigh>(n.get());

        for (int i = 0; i < static_cast<int>(this->neighborhoods.size()); ++i) {
            const InterNeighborhood* n = this->neighborhoods[i].get();
            this->supplyEchelon.schedule.core.push_back(i);

            Schedule& schedule = this->customerEchelon.schedule;
            if (isAnyOf<
                    InterSwapNeigh<1, 3>, InterSwapNeigh<2, 3>, InterSwapNeigh<3, 3>, InterReinsertionNeigh<2>,
                    InterReinsertionNeigh<3>>(n)) {
                schedule.deferred.push_back(i);
            } else if (
                !hasSwapStar || !isAnyOf<InterSwapNeigh<1, 1>, InterSwapNeigh<1, 2>, InterSwapNeigh<2, 2>>(n)
            ) {
                schedule.core.push_back(i);
            }
        }
    }

    /**
     * @brief Synchronize mirror record `i` with `solution[i]` and update vertex ownership on change.
     * @param data Echelon data providing delivered demands.
     * @param solution Current echelon solution.
     * @param ech Echelon state holding the route mirror.
     * @param i Route index to compare and refresh.
     * @return true if the route's source or stops changed (signature recomputed).
     */
    template <typename V>
    bool track(const EchelonData& data, const EchelonSolution<V>& solution, Echelon& ech, int i) {
        constexpr int stride = std::is_same_v<V, int> ? 1 : 2;
        if (i >= static_cast<int>(ech.routes.size())) ech.routes.resize(static_cast<size_t>(i) + 1);

        RouteRecord& record = ech.routes[i];
        const auto& route = solution[i];
        const int len = static_cast<int>(route.size());

        bool same = record.source == route.source && static_cast<int>(record.stops.size()) == len * stride;
        for (int k = 0; same && k < len; ++k) {
            same = record.stops[k * stride] == route.id(k);
            if constexpr (stride == 2) same = same && record.stops[k * stride + 1] == route.demand(k, data);
        }
        if (same) return false;

        record.source = route.source;
        record.sig = routeSig(data, route);
        record.stops.resize(static_cast<size_t>(len * stride));
        for (int k = 0; k < len; ++k) {
            const int vertex = route.id(k);
            record.stops[k * stride] = vertex;
            if constexpr (stride == 2) record.stops[k * stride + 1] = route.demand(k, data);
            own(ech, vertex, i);
        }
        return true;
    }

    /** @brief Record that `vertex` currently belongs to route index `route`. */
    static void own(Echelon& ech, int vertex, int route) {
        if (vertex < 0) return;
        if (vertex >= static_cast<int>(ech.owner.size())) ech.owner.resize(static_cast<size_t>(vertex) + 1, -1);
        ech.owner[vertex] = route;
    }

    /** @brief Rebuild `ech.owner` from all mirrored route records after index shifts or split stops. */
    static void reindex(Echelon& ech, int stride) {
        for (int r = 0; r < static_cast<int>(ech.routes.size()); ++r) {
            const auto& stops = ech.routes[r].stops;
            for (size_t k = 0; k < stops.size(); k += static_cast<size_t>(stride)) own(ech, stops[k], r);
        }
    }

    /**
     * @brief Apply intra-route RVND to route `i` unless its current signature is memoized as optimal.
     * @param data Echelon data.
     * @param context Dynamic search context.
     * @param solution Echelon solution.
     * @param ech Echelon mirror state (record `i` must be up to date).
     * @param i Route index to polish.
     */
    template <typename V>
    void polish(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, Echelon& ech, int i
    ) {
        if (solution[i].empty()) return;
        if (this->intraCleanStatistics.record(this->intraClean.contains(ech.routes[i].sig))) return;

        this->intraRVND.improve(data, context, solution, i);
        if (i < static_cast<int>(solution.size()) && !solution[i].empty()) {
            this->track(data, solution, ech, i);
            this->intraClean.insert(ech.routes[i].sig);
        }
    }

    /**
     * @brief Sync the mirror with the entry solution, compact memos if needed, polish routes,
     *        and restore certification states from the previous descent of this echelon.
     * @param data Echelon data.
     * @param context Dynamic search context.
     * @param solution Current echelon solution.
     * @param ech Per-echelon persistent state.
     * @param fullSweep True on every `FULL_SWEEP_PERIOD`-th descent of this echelon.
     */
    template <typename V>
    void openDescent(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, Echelon& ech,
        bool fullSweep
    ) {
        if (ech.data != &data) {
            ech.data = &data;
            ech.routes.clear();
            ech.owner.clear();
        }

        if (this->intraClean.count > MAX_MEMO_SIZE) {
            FlatU64Set kept;
            for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
                const uint64_t s = routeSig(data, solution[i]);
                if (this->intraClean.contains(s)) kept.insert(s);
            }
            this->intraClean = std::move(kept);
        }

        // Track and polish every route; routes appended by an intra move are visited by the same loop.
        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            this->track(data, solution, ech, i);
            this->polish(data, context, solution, ech, i);
        }
        ech.routes.resize(solution.size());

        if (this->cleanPairs.count > MAX_MEMO_SIZE) {
            FlatU64Set kept;
            for (size_t i = 0; i < ech.routes.size(); ++i) {
                for (size_t j = i + 1; j < ech.routes.size(); ++j) {
                    const uint64_t k = pairKey(ech.routes[i].sig, ech.routes[j].sig);
                    if (this->cleanPairs.contains(k)) kept.insert(k);
                }
            }
            this->cleanPairs = std::move(kept);
        }

        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            RouteRecord& record = ech.routes[i];
            if (solution[i].empty() || std::binary_search(ech.certified.begin(), ech.certified.end(), record.sig)) {
                record.state = State::Clean;
            } else if (std::binary_search(ech.coldPending.begin(), ech.coldPending.end(), record.sig)) {
                record.state = fullSweep ? State::HotClean : State::Gated;
            } else {
                record.state = State::Dirty;
            }
        }
    }

    /**
     * @brief Save sorted signatures of routes that ended certified or deferred for the next descent.
     * @param ech Per-echelon persistent state.
     * @param solution Final echelon solution of this descent.
     */
    template <typename V>
    static void closeDescent(Echelon& ech, const EchelonSolution<V>& solution) {
        ech.certified.clear();
        ech.coldPending.clear();
        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            if (solution[i].empty()) continue;
            const RouteRecord& record = ech.routes[i];
            if (record.state == State::Clean) {
                ech.certified.push_back(record.sig);
            } else if (record.state != State::Dirty) {
                ech.coldPending.push_back(record.sig);
            }
        }
        std::sort(ech.certified.begin(), ech.certified.end());
        std::sort(ech.coldPending.begin(), ech.coldPending.end());
    }

    /**
     * @brief Select the next pivot route: dirty routes (Phase A) before hot-clean routes (Phase B).
     * @param ech Per-echelon state.
     * @param solution Current echelon solution.
     * @param forced Preferred dirty route to retry immediately after a move, or -1.
     * @param cold Output flag set to true if a Phase B (`HotClean`) pivot was selected.
     * @return Selected pivot index, or -1 if no unproven route remains.
     */
    template <typename V>
    int selectPivot(const Echelon& ech, const EchelonSolution<V>& solution, int forced, bool& cold) {
        const int R = static_cast<int>(solution.size());
        if (forced >= 0 && forced < R && ech.routes[forced].state == State::Dirty && !solution[forced].empty()) {
            return forced;
        }

        for (const State wanted : {State::Dirty, State::HotClean}) {
            this->candidates.clear();
            for (int i = 0; i < R; ++i) {
                if (ech.routes[i].state == wanted && !solution[i].empty()) this->candidates.push_back(i);
            }
            if (!this->candidates.empty()) {
                cold = wanted == State::HotClean;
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
     * @param ech Per-echelon mirror holding `owner`.
     * @param r Pivot route index.
     * @param depth Near-neighbor cutoff (`GAMMA_HOT` or `GAMMA_COLD_GATE`).
     */
    template <typename V>
    void measureProximity(
        const EchelonData& data, const EchelonSolution<V>& solution, Echelon& ech, int r, size_t depth
    ) {
        // First-echelon supply routes may share satellite stops, so refresh ownership in index order.
        if constexpr (!std::is_same_v<V, int>) reindex(ech, 2);

        const int R = static_cast<int>(solution.size());
        const bool pivotInfeasible = !solution[r].isFeasible();
        this->proximity.assign(static_cast<size_t>(R), 0);
        for (int p = 0; p < R; ++p) {
            this->proximity[p] =
                pivotInfeasible || !solution[p].isFeasible() || solution[p].source == solution[r].source;
        }

        const int tables = static_cast<int>(data.neighborsByDistance.size());
        const int owners = static_cast<int>(ech.owner.size());
        for (int i = 0; i < static_cast<int>(solution[r].size()); ++i) {
            const int vertex = solution[r].id(i);
            if (vertex < 0 || vertex >= tables) continue;

            const auto& neighbors = data.neighborsByDistance[vertex];
            const size_t limit = std::min<size_t>(neighbors.size(), depth);
            for (size_t k = 0; k < limit; ++k) {
                const int other = static_cast<int>(neighbors[k]);
                if (other < 0 || other >= owners) continue;
                const int route = ech.owner[other];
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
     * @param ech Per-echelon state.
     * @param r Pivot route index.
     * @param cold True during Phase B certification.
     * @param gate True if distant Phase B partners should be deferred to a full sweep.
     * @param ranked True to sort partners by decreasing proximity score.
     * @return true if at least one unproven distant partner was deferred.
     */
    template <typename V>
    bool listPartners(
        const EchelonData& data, const EchelonSolution<V>& solution, Echelon& ech, int r, bool cold, bool gate,
        bool ranked
    ) {
        const int R = static_cast<int>(solution.size());
        this->partners.clear();
        for (int p = 0; p < R; ++p) {
            if (p != r && ech.routes[p].state != State::Dirty && !solution[p].empty()) this->partners.push_back(p);
        }
        if (this->partners.empty()) return false;

        const bool nearOnly = !cold && R >= GRANULAR_MIN_R;
        if (nearOnly || gate || ranked) {
            this->measureProximity(data, solution, ech, r, cold ? GAMMA_COLD_GATE : GAMMA_HOT);
        }

        bool gated = false;
        size_t kept = 0;
        const uint64_t pivotSig = ech.routes[r].sig;
        for (const int p : this->partners) {
            if (nearOnly && this->proximity[p] == 0) continue;  // Skip distant pairs before probing the memo
            const uint64_t key = pairKey(pivotSig, ech.routes[p].sig);
            if (this->cleanPairStatistics.record(this->cleanPairs.contains(key))) continue;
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
    void appendTier(const std::vector<int>& tier, int lastWin) {
        const auto start = static_cast<std::ptrdiff_t>(this->order.size());
        this->order.insert(this->order.end(), tier.begin(), tier.end());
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
     * @param ech Per-echelon schedule and momentum state.
     * @param r Pivot route index.
     * @param a Output first route index of the applied move.
     * @param b Output second route index of the applied move.
     * @return true if an improving move was applied.
     */
    template <typename V>
    bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, Echelon& ech, int r,
        int& a, int& b
    ) {
        this->order.clear();
        this->appendTier(ech.schedule.core, ech.lastWin);
        this->appendTier(ech.schedule.deferred, ech.lastWin);

        for (const int ni : this->order) {
            InterNeighborhood& neighborhood = *this->neighborhoods[ni];
            const bool symmetric = neighborhood.symmetric();
            for (const int p : this->partners) {
                if (neighborhood.search(data, context, solution, r, p)) {
                    a = r;
                    b = p;
                } else if (!symmetric && neighborhood.search(data, context, solution, p, r)) {
                    a = p;
                    b = r;
                } else {
                    continue;
                }
                ech.lastWin = ni;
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
     * @param ech Per-echelon mirror state.
     * @param a First route index reported by the move.
     * @param b Second route index reported by the move.
     * @return Route index to prioritize next (`min(a, b)`), or -1 if a route was removed.
     */
    template <typename V>
    int commitMove(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution, Echelon& ech, int a,
        int b
    ) {
        if (a >= 0 && a < static_cast<int>(ech.routes.size())) ech.routes[a].state = State::Dirty;
        if (b >= 0 && b < static_cast<int>(ech.routes.size())) ech.routes[b].state = State::Dirty;

        bool removed = false;
        for (int i = static_cast<int>(solution.size()) - 1; i >= 0; --i) {
            if (!solution[i].empty() || (i != a && i != b)) continue;
            solution.removeRoute(i);
            if (i < static_cast<int>(ech.routes.size())) ech.routes.erase(ech.routes.begin() + i);
            removed = true;
        }
        if (removed) reindex(ech, std::is_same_v<V, int> ? 1 : 2);

        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            if (!this->track(data, solution, ech, i)) continue;
            ech.routes[i].state = State::Dirty;
            this->polish(data, context, solution, ech, i);
        }
        ech.routes.resize(solution.size());

        return removed ? -1 : std::min(a, b);
    }
};
