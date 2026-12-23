#pragma once

#include <memory>
#include <string>
#include <vector>

#include "data/Solution.h"

/** @brief One incumbent of the set-partitioning MIP. */
struct SpIncumbent {
    int time;             ///< When its local search ended, in milliseconds since the start of the run
    double cost;          ///< Cost of the incumbent
    double improvedCost;  ///< Cost after the local search started from it
};

/** @brief Outcome of a set-partitioning run. */
struct SPResult {
    /// Best solution known at the end (ILS start solution, an ILS-improved incumbent or a MIP incumbent);
    /// falls back to the validated ILS warm-start solution when the time limit is hit without a MIP incumbent.
    std::shared_ptr<Solution> solution = nullptr;
    /// "Optimal", "TimeLimit:Feasible", "TimeLimit:NoSolution" or "UserAbort" (aborted by a callback).
    std::string terminationStatus;
    int executionTime = 0;                ///< CPLEX solve time, in milliseconds
    std::vector<SpIncumbent> incumbents;  ///< Incumbents found by the MIP, in order
};
