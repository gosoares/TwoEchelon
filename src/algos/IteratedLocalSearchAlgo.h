#pragma once

#include "algos/AnnealingAcceptance.h"
#include "algos/SearchStatistics.h"
#include "algos/perturbation/IPerturbationAlgo.h"
#include "algos/repair/IRepairAlgo.h"
#include "data/CostViol.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/SolutionHistory.h"
#include "local_search/MoveStatistics.h"
#include "local_search/inter/DescentState.h"
#include "local_search/inter/InterRVND.h"
#include "util/ExecutionParameters.h"

/**
 * Implements the Iterated Local Search meta-heuristic for the 2ECVRP.
 * Combines construction heuristic with local search and perturbation steps
 * to explore the solution space effectively. Manages search context including
 * grace period logic.
 */
struct IteratedLocalSearchAlgo {
    IRepairAlgo& repairAlgo;              ///< Repair/Construction heuristic
    InterRVND& localSearchAlgo;           ///< Local search algorithm for solution improvement
    IPerturbationAlgo& perturbationAlgo;  ///< Perturbation algorithm (e.g., DestroyAndRepair)
    AnnealingAcceptance& acceptance;      ///< Decides whether a new local optimum replaces the incumbent

    DescentState feDescentState;  ///< What the local search has proved about first echelon routes
    DescentState seDescentState;  ///< What the local search has proved about second echelon routes

    RoutePools& routePools;  ///< Route pools for storing routes

    SolutionHistory solutionHistory;

    SearchStatistics statistics;  ///< Phase times, restarts and ruin outcomes of every search run so far

    const int nbRestarts;                  ///< Maximum number of iterations for the ILS algorithm
    const int maxNoImprovementIterations;  ///< Maximum iterations without improvement before termination
    const unsigned int scheduleSeed;       ///< Seed for the independent satellite-subset schedule

    SearchContext& context;  ///< Holds dynamic search state (counters, flags, closed satellites)

    /// Hard limit (ms since the start of the run) for every search, including the ones started from the set
    /// partitioning callbacks, which have no time limit of their own.
    int deadlineMs = std::numeric_limits<int>::max();

    /**
     * Initialize the ILS algorithm with the given components and parameters.
     * @param repairAlgo Algorithm to generate initial/repaired solutions
     * @param localSearchAlgo Local search algorithm for solution improvement
     * @param perturbationAlgo Perturbation algorithm
     * @param acceptance Acceptance rule for new local optima
     * @param routePools Route pool manager
     * @param params Execution parameters containing iteration limits, thresholds, etc.
     */
    IteratedLocalSearchAlgo(
        IRepairAlgo& repairAlgo,
        InterRVND& localSearchAlgo,
        IPerturbationAlgo& perturbationAlgo,
        AnnealingAcceptance& acceptance,
        RoutePools& routePools,
        SearchContext& context,
        const ExecutionParameters& params
    )
        : repairAlgo(repairAlgo)
        , localSearchAlgo(localSearchAlgo)
        , perturbationAlgo(perturbationAlgo)
        , acceptance(acceptance)
        , routePools(routePools)
        , nbRestarts(params.nbRestarts)
        , maxNoImprovementIterations(params.maxNoImprovementIterations)
        , scheduleSeed(params.seed)
        , context(context) {}

    /**
     * Execute the Iterated Local Search algorithm:
     * 1. Generate initial solution using construction heuristic
     * 2. Perform RVND-based local search
     * 3. Manage grace period context based on improvement counters
     * 4. Perturb solution and repeat until stopping criteria met
     * 5. Returns the best found solution.
     */
    Solution run(const Data& data, int timeLimit);

    /**
     * @brief Improves one construction, optionally restricting its initial satellite choices.
     * @param data Routing instance.
     * @param solution Starting solution, modified in place.
     * @param timeLimit Search deadline in milliseconds.
     * @param restrictedBest Receives the best restricted objective, or null for free search.
     * @return Best solution over the whole restart.
     */
    Solution runIteration(
        const Data& data,
        Solution& solution,
        int timeLimit = std::numeric_limits<int>::max(),
        CostViol* restrictedBest = nullptr
    );
};
