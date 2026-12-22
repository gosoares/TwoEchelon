#pragma once

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/CallStatistics.h"

static constexpr size_t INVALID_INDEX = std::numeric_limits<size_t>::max();  ///< Invalid index constant

/**
 * @brief Base class for inter-route neighborhood structures in 2EVRP local search
 *
 * Defines the interface for neighborhoods that explore moves between pairs of routes.
 *
 * The class is templated on vertex type (int/FeVertex) to support both echelons.
 */
struct InterNeighborhood {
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

    virtual bool symmetric() const { return true; }  ///< Check if the neighborhood is symmetric
};
