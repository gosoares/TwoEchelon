#pragma once

#include "data/EchelonData.h"
#include "data/Solution.h"

/**
 * Interface for algorithms that partially destroy a solution in the 2EVRP.
 * Implementations should selectively remove vertices from routes to allow
 * for solution reconstruction and optimization.
 */
struct DestroyAlgo {
    /**
     * Partially destroys a solution
     * @param data Problem instance data
     * @param solution Solution to be partially destroyed
     * @return Vector of removed vertices
     */
    virtual std::vector<int> destroy(const EchelonData& data, EchelonSolution<int>& solution) = 0;
    virtual std::vector<FeVertex> destroy(const EchelonData& data, EchelonSolution<FeVertex>& solution) = 0;
};
