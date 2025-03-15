#pragma once

#include "algos/IRepairAlgo.h"
#include "data/CostViol.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/Solution.h"
#include "local_search/inter/InterRVND.h"

/**
 * Implements the Iterated Local Search meta-heuristic for the 2ECVRP.
 * Combines construction heuristic with local search and perturbation steps
 * to explore the solution space effectively.
 */
struct IteratedLocalSearchAlgo {
    /** Construction heuristic used to generate initial solutions */
    IRepairAlgo& constructionAlgo;
    /** Local search algorithm for solution improvement */
    InterRVND& localSearchAlgo;

    RoutePools& routePools;  ///< Route pools for storing routes

    /** Maximum number of iterations for the ILS algorithm */
    const int maxIterations;
    /** Maximum iterations without improvement before termination */
    const int maxNoImprovementIterations;

    /**
     * Initialize the ILS algorithm with the given components and parameters.
     * @param constructionAlgo Algorithm to generate initial solutions
     * @param localSearchAlgo Local search algorithm for solution improvement
     * @param maxIterations Maximum number of ILS iterations (default: 20)
     * @param maxNoImprovementIterations Maximum iterations without improvement (default: 100)
     */
    IteratedLocalSearchAlgo(
        IRepairAlgo& constructionAlgo,
        InterRVND& localSearchAlgo,
        RoutePools& routePools,
        int maxIterations = 20,
        int maxNoImprovementIterations = 100
    )
        : constructionAlgo(constructionAlgo)
        , localSearchAlgo(localSearchAlgo)
        , routePools(routePools)
        , maxIterations(maxIterations)
        , maxNoImprovementIterations(maxNoImprovementIterations) {}

    /**
     * Execute the Iterated Local Search algorithm:
     * 1. Generate initial solution using construction heuristic
     * 2. Perform RVND-based local search
     * 3. Perturb solution and repeat until stopping criteria met
     * 4. Returns the best found solution.
     */
    Solution run(const Data& data);
};
