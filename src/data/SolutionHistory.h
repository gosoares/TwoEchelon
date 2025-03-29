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

    /** @brief Iteration when solution was found (>= 0 for ILS, SP_IT for Set Partitioning) */
    int iteration;

    /** @brief Time in milliseconds when this solution was found relative to algorithm start */
    int time;
};

/**
 * @brief Maintains a history of solutions found during algorithm execution
 *
 * Inherits privately from vector to control interface exposure while maintaining vector functionality.
 * Solutions can come from either iterative local search (iteration >= 0) or set partitioning (iteration = SP_IT).
 */
struct SolutionHistory : private std::vector<SolutionHistoryItem> {
    /** @brief Special iteration value (-1) indicating solution came from Set Partitioning algorithm */
    static constexpr int SP_IT = -1;

    using Base = std::vector<SolutionHistoryItem>;
    using Base::back;
    using Base::begin;
    using Base::clear;
    using Base::emplace_back;
    using Base::empty;
    using Base::end;
    using Base::erase;
    using Base::insert;
    using Base::pop_back;
    using Base::push_back;
    using Base::size;
    using Base::operator[];
};
