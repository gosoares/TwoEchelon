#pragma once

#include "data/EchelonData.h"
#include "data/Solution.h"

/**
 * @brief Base class for inter-route neighborhood structures in 2EVRP local search
 *
 * Defines the interface for neighborhoods that explore moves between pairs of routes.
 *
 * The class is templated on vertex type (int/FeVertex) to support both echelons.
 */
struct InterNeighborhood {
    virtual ~InterNeighborhood() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     * @param sol Current solution containing routes to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    virtual bool explore(EchelonSolution<FeVertex>& sol, const EchelonData& data) = 0;
    virtual bool explore(EchelonSolution<int>& sol, const EchelonData& data) = 0;
};
