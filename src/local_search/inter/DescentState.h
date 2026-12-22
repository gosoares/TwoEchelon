#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

#include "InterNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Solution.h"
#include "util/CallStatistics.h"
#include "util/FlatU64Set.h"

/**
 * @brief What the inter-route descent remembers about one echelon between two calls.
 *
 * A perturbation changes only a few routes, so most of what a descent proved is still valid when the next one
 * starts. The caller of `InterRVND::improve` owns one state per echelon and always passes the same one for the
 * same echelon: the descent itself remembers nothing, so descents on one echelon cannot disturb the other.
 *
 * Everything is checked against the contents of the routes, never against their indices or the identity of the
 * solution. The caller may therefore replace the solution between calls (rollback, reset to the best, restart).
 */
struct DescentState {
    /// How far a route has been proven to have no improving move with the other routes.
    enum class Certification : uint8_t {
        Clean,     ///< Proven against every co-present route
        Dirty,     ///< Contents changed: needs exploration against close partners
        HotClean,  ///< Proven against close partners, distant partners still to be explored
        Gated,     ///< Distant partners deferred to the next full sweep
    };

    /// Contents of one route as last seen by the descent.
    struct RouteRecord {
        int source = -1;
        uint64_t sig = 0;  ///< Content signature (`routeSig`)
        Certification state = Certification::Dirty;
        std::vector<int> stops;  ///< Customer ids, or (satellite id, delivered demand) pairs on the first echelon
    };

    /// Memos are compacted to the entries of the current routes once they exceed this size.
    static constexpr size_t MAX_MEMO_SIZE = 400000;

    std::vector<RouteRecord> routes;  ///< Mirror of the solution, index-aligned with its routes
    std::vector<int> owner;           ///< Current route index of each vertex id

    /// Pairs of route contents with no improving move. Moves that also change a third route (ejection chains and
    /// compound SWAP* moves) are proven only for the third routes present when the pair was explored.
    FlatU64Set cleanPairs;
    /// Route contents already at an intra-route local optimum.
    FlatU64Set intraClean;

    MemoStatistics cleanPairStatistics;   ///< Lookups of `cleanPairs` when listing pivot partners
    MemoStatistics intraCleanStatistics;  ///< Lookups of `intraClean` before an intra-route descent

    std::vector<uint64_t> certified;    ///< Sorted signatures of the routes that ended the last descent `Clean`
    std::vector<uint64_t> coldPending;  ///< Sorted signatures of the routes whose distant partners were deferred

    uint64_t descentCount = 0;                   ///< Descents run on this echelon; drives the periodic full sweep
    const InterNeighborhood* lastWin = nullptr;  ///< Neighborhood that found the last improving move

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

    /** @brief Forget everything, statistics included, if `data` is not the instance of the previous descent. */
    void bind(const EchelonData& data) {
        if (this->data == &data) return;
        *this = DescentState{};
        this->data = &data;
    }

    /**
     * @brief Synchronize the record of route `i` with the solution, updating vertex ownership on change.
     * @param solution Current echelon solution.
     * @param i Route index to compare and refresh; a missing record is created.
     * @return true if the source or the stops of the route changed (signature recomputed).
     */
    template <typename V>
    bool track(const EchelonSolution<V>& solution, int i) {
        if (i >= static_cast<int>(this->routes.size())) this->routes.resize(static_cast<size_t>(i) + 1);

        RouteRecord& record = this->routes[i];
        const auto& route = solution[i];
        const int len = static_cast<int>(route.size());

        bool same = record.source == route.source && static_cast<int>(record.stops.size()) == len * stride<V>;
        for (int k = 0; same && k < len; ++k) {
            same = record.stops[k * stride<V>] == route.id(k);
            if constexpr (stride<V> == 2) same = same && record.stops[k * 2 + 1] == route.demand(k, *this->data);
        }
        if (same) return false;

        record.source = route.source;
        record.sig = routeSig(*this->data, route);
        record.stops.resize(static_cast<size_t>(len * stride<V>));
        for (int k = 0; k < len; ++k) {
            record.stops[k * stride<V>] = route.id(k);
            if constexpr (stride<V> == 2) record.stops[k * 2 + 1] = route.demand(k, *this->data);
            this->own(route.id(k), i);
        }
        return true;
    }

    /** @brief Rebuild `owner` from the records, after index shifts or when routes may share stops. */
    template <typename V>
    void reindex() {
        for (int r = 0; r < static_cast<int>(this->routes.size()); ++r) {
            const auto& stops = this->routes[r].stops;
            for (size_t k = 0; k < stops.size(); k += stride<V>) this->own(stops[k], r);
        }
    }

    /**
     * @brief Bound `intraClean`: above `MAX_MEMO_SIZE`, keep only the entries of the current routes.
     * @param solution Current echelon solution.
     */
    template <typename V>
    void compactIntraClean(const EchelonSolution<V>& solution) {
        if (this->intraClean.count <= MAX_MEMO_SIZE) return;

        FlatU64Set kept;
        for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
            const uint64_t sig = routeSig(*this->data, solution[i]);
            if (this->intraClean.contains(sig)) kept.insert(sig);
        }
        this->intraClean = std::move(kept);
    }

    /** @brief Bound `cleanPairs`: above `MAX_MEMO_SIZE`, keep only the pairs of the recorded routes. */
    void compactCleanPairs() {
        if (this->cleanPairs.count <= MAX_MEMO_SIZE) return;

        FlatU64Set kept;
        for (size_t i = 0; i < this->routes.size(); ++i) {
            for (size_t j = i + 1; j < this->routes.size(); ++j) {
                const uint64_t key = pairKey(this->routes[i].sig, this->routes[j].sig);
                if (this->cleanPairs.contains(key)) kept.insert(key);
            }
        }
        this->cleanPairs = std::move(kept);
    }

    /**
     * @brief Give every recorded route the certification that its contents had at the end of the last descent.
     * @param fullSweep Whether this descent explores the distant partners deferred by earlier ones.
     */
    void restoreCertification(bool fullSweep) {
        const auto listed = [](const std::vector<uint64_t>& sigs, uint64_t sig) {
            return std::binary_search(sigs.begin(), sigs.end(), sig);
        };

        for (RouteRecord& record : this->routes) {
            if (record.stops.empty() || listed(this->certified, record.sig)) {
                record.state = Certification::Clean;
            } else if (listed(this->coldPending, record.sig)) {
                record.state = fullSweep ? Certification::HotClean : Certification::Gated;
            } else {
                record.state = Certification::Dirty;
            }
        }
    }

    /** @brief Save the signatures of the routes that ended the descent certified or deferred. */
    void saveCertification() {
        this->certified.clear();
        this->coldPending.clear();
        for (const RouteRecord& record : this->routes) {
            if (record.stops.empty()) continue;
            if (record.state == Certification::Clean) {
                this->certified.push_back(record.sig);
            } else if (record.state != Certification::Dirty) {
                this->coldPending.push_back(record.sig);
            }
        }
        std::sort(this->certified.begin(), this->certified.end());
        std::sort(this->coldPending.begin(), this->coldPending.end());
    }

   private:
    /// Integers stored per stop: the id, plus the delivered demand on the first echelon (split deliveries).
    template <typename V>
    static constexpr int stride = std::is_same_v<V, int> ? 1 : 2;

    const EchelonData* data = nullptr;  ///< Instance that the state describes

    /** @brief Record that `vertex` currently belongs to route index `route`. */
    void own(int vertex, int route) {
        if (vertex < 0) return;
        if (vertex >= static_cast<int>(this->owner.size())) this->owner.resize(static_cast<size_t>(vertex) + 1, -1);
        this->owner[vertex] = route;
    }
};
