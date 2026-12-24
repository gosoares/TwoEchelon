#pragma once

#include <algorithm>
#include <cmath>

#include "data/CostViol.h"
#include "util/RNG.h"

/**
 * @brief Simulated-annealing acceptance rule: decides whether a new local optimum replaces the incumbent.
 *
 * Violation is compared first and a lower one always wins. For equal violation, a cost that is not worse is always
 * accepted, and a worse one with probability exp(-delta / T). The temperature T is proportional to the cost of the
 * best solution and cools geometrically with the fraction of the run already used, so early iterations move between
 * different solutions and late ones refine a single solution. T rises again for a few iterations after the search
 * returned to the best solution, which helps it to leave that solution along another path.
 *
 * The rule keeps nothing between calls: the caller owns the search state and passes it in.
 */
struct AnnealingAcceptance {
    static constexpr double INITIAL_TEMPERATURE = 4e-3;  ///< Relative to the cost of the best solution
    static constexpr double FINAL_TEMPERATURE = 1e-5;    ///< Relative to the cost of the best solution
    static constexpr double COOLING_EXPONENT = 1.3;      ///< Above 1, the temperature stays high for longer

    static constexpr int STRONG_REHEATING_ITERATIONS = 8;  ///< Iterations after a reset with T times 2
    static constexpr int MILD_REHEATING_ITERATIONS = 20;   ///< Iterations after a reset until T is back to normal

    RNG& rng;  ///< Random number generator

    /** @param rng Random number generator, used only for solutions of equal violation and worse cost */
    explicit AnnealingAcceptance(RNG& rng)
        : rng(rng) {}

    /**
     * @brief Temperature of the acceptance rule, in cost units.
     * @param bestCost Cost of the best solution of the trajectory
     * @param progress Fraction of the time limit already used, in [0, 1]
     * @param iterationsSinceReset Iterations since the search last returned to the best solution
     * @return Temperature on the cooling curve, raised right after a reset
     */
    static double temperature(double bestCost, double progress, int iterationsSinceReset) {
        const double cooling = std::pow(FINAL_TEMPERATURE / INITIAL_TEMPERATURE, std::pow(progress, COOLING_EXPONENT));
        const double base = std::max(1.0, bestCost) * INITIAL_TEMPERATURE * cooling;

        if (iterationsSinceReset < STRONG_REHEATING_ITERATIONS) return base * 2.0;
        if (iterationsSinceReset < MILD_REHEATING_ITERATIONS) return base * 1.5;
        return base;
    }

    /**
     * @brief Decides whether a local optimum replaces the incumbent.
     * @param candidate Objective of the new local optimum
     * @param incumbent Objective of the incumbent
     * @param bestCost Cost of the best solution of the trajectory
     * @param progress Fraction of the time limit already used, in [0, 1]
     * @param iterationsSinceReset Iterations since the search last returned to the best solution
     * @return True if the search continues from the new local optimum, false if it goes back to the incumbent
     */
    bool accepts(
        const CostViol& candidate, const CostViol& incumbent, double bestCost, double progress, int iterationsSinceReset
    ) {
        if (candidate.violation != incumbent.violation) return candidate.violation < incumbent.violation;

        if (candidate.cost <= incumbent.cost + CostViol::EPSILON) return true;

        const double delta = candidate.cost - incumbent.cost;
        return rng.draw(std::exp(-delta / temperature(bestCost, progress, iterationsSinceReset)));
    }
};
