#pragma once

#include "algos/IRepairAlgo.h"
#include "algos/perturbation/IPerturbationAlgo.h"
#include "data/CostViol.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/Solution.h"
#include "local_search/MoveStatistics.h"
#include "local_search/inter/InterRVND.h"

// Represents a solution that improved on the previous best solution
struct IlsImprovedSolution {
    Solution solution;  ///< The improved solution
    MoveStatistics stats;
    int iteration;  ///< The iteration number when the improvement was found
    int time;       ///< The time taken to find the improvement
};

/**
 * Implements the Iterated Local Search meta-heuristic for the 2ECVRP.
 * Combines construction heuristic with local search and perturbation steps
 * to explore the solution space effectively.
 */
struct IteratedLocalSearchAlgo {
    IRepairAlgo& constructionAlgo;        ///< Construction heuristic used to generate initial solutions
    InterRVND& localSearchAlgo;           ///< Local search algorithm for solution improvement
    IPerturbationAlgo& perturbationAlgo;  ///< Perturbation algorithm for solution diversification

    RoutePools& routePools;  ///< Route pools for storing routes

    /** Maximum number of iterations for the ILS algorithm */
    const int maxIterations;
    /** Maximum iterations without improvement before termination */
    const int maxNoImprovementIterations;

    std::vector<IlsImprovedSolution> improvedSolutions;  ///< List of improved solutions found during the run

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
        IPerturbationAlgo& perturbationAlgo,
        RoutePools& routePools,
        int maxIterations = 20,
        int maxNoImprovementIterations = 100
    )
        : constructionAlgo(constructionAlgo)
        , localSearchAlgo(localSearchAlgo)
        , perturbationAlgo(perturbationAlgo)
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
