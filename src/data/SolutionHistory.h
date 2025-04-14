#pragma once

#include "data/Solution.h"
#include "local_search/MoveStatistics.h"

/**
 * @brief Represents a single solution state in the algorithm's history
 */
struct SolutionHistoryItem {
    /** @brief The actual solution state */
    Solution solution;

    /** @brief Statistics about the moves that led to this solution */
    std::unique_ptr<MoveStatistics> stats;

    std::string algo;  // Which algorithm produced this solution eg. "ILS", "SP"

    /** @brief Time in milliseconds when this solution was found relative to algorithm start */
    int time;
};

/**
 * @brief Maintains a history of solutions found during algorithm execution
 *
 * Inherits privately from vector to control interface exposure while maintaining vector functionality.
 * Solutions can come from either iterative local search (iteration >= 0) or set partitioning (iteration = SP_IT).
 */
typedef std::vector<SolutionHistoryItem> SolutionHistory;
