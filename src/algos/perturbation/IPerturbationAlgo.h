#pragma once

#include "algos/SearchContext.h"
#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Solution.h"

/**
 * @brief Interface for perturbation algorithms used in 2EVRP
 *
 * A perturbation algorithm modifies an existing solution to explore different
 * areas of the solution space. This is typically used in metaheuristic approaches
 * to escape local optima.
 */
class IPerturbationAlgo {
   public:
    virtual ~IPerturbationAlgo() = default;

    /**
     * @brief Perturbs an echelon solution (first echelon)
     *
     * @param solution The first echelon solution to be perturbed
     * @param context The current search context (e.g., closed satellites)
     * @param data The echelon data
     */
    virtual void perturb(EchelonSolution<FeVertex>& solution, SearchContext& context, const EchelonData& data) = 0;

    /**
     * @brief Perturbs an echelon solution (second echelon)
     *
     * @param solution The second echelon solution to be perturbed
     * @param context The current search context (e.g., closed satellites)
     * @param data The echelon data
     */
    virtual void perturb(EchelonSolution<int>& solution, SearchContext& context, const EchelonData& data) = 0;
};
