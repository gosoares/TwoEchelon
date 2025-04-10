#pragma once

#include "algos/perturbation/IPerturbationAlgo.h"
#include "algos/repair/IRepairAlgo.h"
#include "data/CostViol.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/SolutionHistory.h"
#include "local_search/MoveStatistics.h"
#include "local_search/inter/InterRVND.h"
#include "util/ExecutionParameters.h"
#include "util/RNG.h"

/**
 * Implements the Iterated Local Search meta-heuristic for the 2ECVRP.
 * Combines construction heuristic with local search and perturbation steps
 * to explore the solution space effectively. Manages search context including
 * grace period logic.
 */
struct IteratedLocalSearchAlgo {
    RNG& rng;                             ///< Random number generator
    IRepairAlgo& repairAlgo;              ///< Repair/Construction heuristic
    InterRVND& localSearchAlgo;           ///< Local search algorithm for solution improvement
    IPerturbationAlgo& perturbationAlgo;  ///< Perturbation algorithm (e.g., DestroyAndRepair)

    RoutePools& routePools;  ///< Route pools for storing routes

    SolutionHistory solutionHistory;

    const int maxIterations;               ///< Maximum number of iterations for the ILS algorithm
    const int maxNoImprovementIterations;  ///< Maximum iterations without improvement before termination

    const int timeLimit;  ///< Time limit for the algorithm in milliseconds

    SearchContext context;  ///< Holds dynamic search state (counters, flags, closed satellites)

    /**
     * Initialize the ILS algorithm with the given components and parameters.
     * @param rng Random number generator
     * @param repairAlgo Algorithm to generate initial/repaired solutions
     * @param localSearchAlgo Local search algorithm for solution improvement
     * @param perturbationAlgo Perturbation algorithm
     * @param routePools Route pool manager
     * @param params Execution parameters containing iteration limits, thresholds, etc.
     */
    IteratedLocalSearchAlgo(
        RNG& rng,
        IRepairAlgo& repairAlgo,
        InterRVND& localSearchAlgo,
        IPerturbationAlgo& perturbationAlgo,
        RoutePools& routePools,
        const std::ranges::iota_view<int, int>& satellites,
        const ExecutionParameters& params
    )
        : rng(rng)
        , repairAlgo(repairAlgo)
        , localSearchAlgo(localSearchAlgo)
        , perturbationAlgo(perturbationAlgo)
        , routePools(routePools)
        , maxIterations(params.maxIterations)
        , maxNoImprovementIterations(params.maxNoImprovementIterations)
        , timeLimit(params.timeLimit)
        , context(satellites, params.gracePeriodThreshold) {}

    /**
     * Execute the Iterated Local Search algorithm:
     * 1. Generate initial solution using construction heuristic
     * 2. Perform RVND-based local search
     * 3. Manage grace period context based on improvement counters
     * 4. Perturb solution and repeat until stopping criteria met
     * 5. Returns the best found solution.
     */
    Solution run(const Data& data);

    Solution runIteration(const Data& data, Solution& solution);
};
