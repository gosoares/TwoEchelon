#pragma once

#include <cstdint>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/CallStatistics.h"

static constexpr size_t INVALID_INDEX = std::numeric_limits<size_t>::max();  ///< Invalid index constant

/**
 * @brief Identifies second-echelon inter-route neighborhoods that participate in route-pair pruning
 *        or shared 3-route ejection-chain deduplication inside `InterRVND`.
 */
enum class InterNeighborhoodKind : uint8_t {
    Other,
    Reinsertion1,
    Reinsertion2,
    Reinsertion3,
    Swap13,
    Swap23,
    Swap33,
    SwapStar,
};

/**
 * @brief Per-call hints exchanged between `InterRVND` and cooperative second-echelon neighborhoods
 *        within one `explore()` pass (while no route in the solution has been modified).
 */
struct InterPairContext {
    bool skipEjectionChain = false;  ///< True if SWAP* already exhausted the 3-route chain for this pair
    bool skipCycleExit = false;      ///< True if `InterReinsertionNeigh<1>` already exhausted the 3-route chain
    bool searchedCycleExit = false;  ///< Output set by SWAP* when it entered and exhausted the 3-route chain
};

/**
 * @brief Base class for inter-route neighborhood structures in 2EVRP local search
 *
 * Defines the interface for neighborhoods that explore moves between pairs of routes.
 *
 * The class is templated on vertex type (int/FeVertex) to support both echelons.
 */
struct InterNeighborhood {
    /// Shared minimum distance improvement for the 3-route ejection chain searched by both
    /// `InterReinsertionNeigh<1>` and `InterSwapStarNeigh`.
    static constexpr double CHAIN_MIN_GAIN = 1e-7;

    EchelonCallStatistics statistics;  ///< Calls made through `search`, by echelon

    virtual ~InterNeighborhood() = default;

    /**
     * @brief Runs `explore` and records the call in `statistics`.
     * @return true if an improving move was found and applied
     */
    template <typename V>
    bool search(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& sol, size_t r1, size_t r2
    ) {
        return statistics.of<V>().measure([&] { return this->explore(data, context, sol, r1, r2); });
    }

    /**
     * @brief Runs second-echelon `explore` with per-pair cooperation hints and records the call.
     * @return true if an improving move was found and applied
     */
    bool search(
        const EchelonData& data,
        const SearchContext& context,
        EchelonSolution<int>& sol,
        size_t r1,
        size_t r2,
        InterPairContext& pairContext
    ) {
        return statistics.of<int>().measure([&] {
            return this->exploreWithContext(data, context, sol, r1, r2, pairContext);
        });
    }

    /**
     * @brief Explores the neighborhood for an improving move
     * @param sol Current solution containing routes to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    virtual bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<FeVertex>&, size_t r1, size_t r2
    ) const = 0;
    virtual bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<int>&, size_t r1, size_t r2
    ) const = 0;

    /**
     * @brief Second-echelon overload receiving per-pair hints from `InterRVND`; defaults to plain `explore`.
     */
    virtual bool
    exploreWithContext(const EchelonData& data, const SearchContext& context, EchelonSolution<int>& sol, size_t r1, size_t r2, InterPairContext&)
        const {
        return explore(data, context, sol, r1, r2);
    }

    virtual bool symmetric() const { return true; }  ///< Check if the neighborhood is symmetric

    /** @brief Tag identifying this neighborhood for `InterRVND` route-pair pruning. */
    virtual InterNeighborhoodKind kind() const { return InterNeighborhoodKind::Other; }
};
