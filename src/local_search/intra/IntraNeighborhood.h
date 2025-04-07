#pragma once

#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Solution.h"

/**
 * @brief Base class for intra-route neighborhood structures in 2EVRP local search
 *
 * Defines the interface for neighborhoods that explore moves within a single route.
 *
 * The class is templated on vertex type (int/FeVertex) to support both echelons.
 */
struct IntraNeighborhood {
    virtual ~IntraNeighborhood() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     * @param data Problem instance data
     * @param route The route to explore
     * @return true if an improving move was found and applied
     */
    virtual bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<int>& sol, size_t r_index
    ) const = 0;
    virtual bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<FeVertex>& sol, size_t r_index
    ) const = 0;
};
