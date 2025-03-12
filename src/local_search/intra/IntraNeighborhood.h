#pragma once

#include "data/EchelonData.h"
#include "data/Route.h"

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
     * @param route The route to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    virtual bool explore(Route<int>& route, const EchelonData& data) = 0;
    virtual bool explore(Route<FeVertex>& route, const EchelonData& data) = 0;
};
