#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "util/CallStatistics.h"

/** @brief Parts of one ILS iteration that are timed separately. */
enum class SearchPhase : size_t {
    SecondEchelonDescent,  ///< Local search on the second echelon routes
    FirstEchelonRebuild,   ///< Reconstruction of the first echelon for the new satellite demands
    FirstEchelonDescent,   ///< Local search on the first echelon routes
    Perturbation           ///< Ruin and recreate of the second echelon
};

/** @brief Progress of one ILS trajectory. Times are in milliseconds since the start of the run. */
struct RestartStatistics {
    int startMs = 0;     ///< Start of the trajectory
    int endMs = 0;       ///< End of the trajectory
    int bestMs = 0;      ///< When the best solution of the trajectory was found
    int iterations = 0;  ///< Iterations run
    int accepted = 0;    ///< Local optima that became the new incumbent, including the new bests
    int newBests = 0;    ///< Improvements of the best solution of the trajectory
    int resets = 0;      ///< Returns to the best solution after a period without improvement
    double bestCost = 0.0;  ///< Cost of the best solution of the trajectory
};

/** @brief Outcome of the iterations in which one ruin operator removed vertices. */
struct RuinStatistics {
    std::string name;       ///< Operator name
    uint64_t uses = 0;      ///< Iterations in which it removed at least one vertex
    uint64_t accepted = 0;  ///< Uses whose local optimum became the new incumbent
    uint64_t newBests = 0;  ///< Uses whose local optimum improved the best solution of the trajectory
};

/** @brief Statistics of one local search neighborhood. */
struct NeighborhoodStatistics {
    std::string name;             ///< Neighborhood name
    EchelonCallStatistics calls;  ///< Calls by echelon
};

/**
 * @brief Where the time of the search goes and which of its parts pay off.
 *
 * The ILS fills the phase times, the restarts and the outcome of the ruin operators. The other members are copied
 * from the components that own them when the ILS ends, before set partitioning starts further searches.
 */
struct SearchStatistics {
    std::array<std::chrono::nanoseconds, 4> phaseTime{};  ///< Time by SearchPhase
    std::vector<RestartStatistics> restarts;              ///< One entry per ILS trajectory
    std::vector<RuinStatistics> ruins;                    ///< One entry per ruin operator, in registration order

    MemoStatistics firstEchelonPlans;                   ///< Memo of first echelon plans by satellite demands
    MemoStatistics cleanPairs;                          ///< Memo of route pairs without improving moves
    MemoStatistics cleanRoutes;                         ///< Memo of routes at an intra-route local optimum
    std::vector<NeighborhoodStatistics> neighborhoods;  ///< Inter-route, then intra-route neighborhoods

    /** @brief Runs one phase of an iteration and adds its duration to the time of that phase. */
    template <typename Work>
    void timePhase(SearchPhase phase, Work&& work) {
        const auto start = std::chrono::steady_clock::now();
        work();
        phaseTime[static_cast<size_t>(phase)] += std::chrono::steady_clock::now() - start;
    }

    /** @brief Time spent in one phase, in milliseconds. */
    double phaseMs(SearchPhase phase) const {
        return std::chrono::duration<double, std::milli>(phaseTime[static_cast<size_t>(phase)]).count();
    }

    /**
     * @brief Credits the outcome of an iteration to the ruin operators that prepared it.
     * @param operators Bit i set: the operator registered at position i removed vertices
     * @param accepted Whether the local optimum became the new incumbent
     * @param newBest Whether it improved the best solution of the trajectory
     */
    void recordRuin(uint32_t operators, bool accepted, bool newBest) {
        for (size_t i = 0; operators != 0; ++i, operators >>= 1) {
            if ((operators & 1u) == 0) continue;
            if (i >= ruins.size()) ruins.resize(i + 1);
            ruins[i].uses++;
            ruins[i].accepted += accepted;
            ruins[i].newBests += newBest;
        }
    }
};
