#include "IteratedLocalSearchAlgo.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <ranges>
#include <vector>

#include "util/Logger.h"
#include "util/Validators.h"

Solution IteratedLocalSearchAlgo::run(const Data& data, int timeLimit) {
    SPDLOG_LOGGER_INFO(Logger::algo(), "Starting ILS Algorithm");

    Solution bestGlobalSolution(data.nbSatellites);
    bestGlobalSolution.costViol = CostViol::infinite();

    for (int it = 0; it < this->nbRestarts && data.elapsedTime() < timeLimit; ++it) {
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Iteration {}/{}", it + 1, this->nbRestarts);

        // Generate initial solution using construction heuristic
        Solution currentSolution = this->repairAlgo.construct(data, context);
        Solution bestSolution = this->runIteration(data, currentSolution, timeLimit);

        // Record the best solution found *during this outer iteration*
        this->solutionHistory.emplace_back(
            bestSolution, std::make_unique<MoveStatistics>(MoveStatistics::instance()), "ILS", data.elapsedTime()
        );
        MoveStatistics::reset();  // Reset stats for next outer iteration

        // Update the overall best global solution if the best from this iteration is better
        if (bestSolution.costViol < bestGlobalSolution.costViol) {
            SPDLOG_LOGGER_INFO(
                Logger::algo(), "IT: {} {}", it + 1, this->solutionHistory.back()
            );  // Log details of new best
            bestGlobalSolution = bestSolution;
        }
    }

    SPDLOG_LOGGER_INFO(Logger::algo(), "ILS completed. Solution: {}", bestGlobalSolution);
    return bestGlobalSolution;
}

Solution IteratedLocalSearchAlgo::runIteration(const Data& data, Solution& currentSolution, int timeLimit) {
    Solution bestSolution = currentSolution;
    SPDLOG_LOGGER_DEBUG(Logger::algo(), "Initial solution: {}", currentSolution.costViol);
    // Reset context state at the start of each outer iteration
    this->context.openAllSatellites();
    this->context.iterationsWithoutImprovement = 0;
    this->context.iterationsSinceGraceTrigger = 0;
    // Acceptance parameters (threshold accepting with geometric, time-driven cooling)
    const double t0Rel = 4e-3;    // initial temperature relative to the cost scale
    const double tfRel = 1e-5;    // final temperature relative to the cost scale
    const double coolExp = 1.3;   // time-curve exponent
    const int baseResetPeriod = std::max(40, this->maxNoImprovementIterations / 6);  // reset-to-best period
    int resetPeriod = baseResetPeriod;
    int sinceReset = 0;
    int sinceResetTotal = 1000000;  // iterations since the last reset-to-best (large: no reheating at start)
    bool havePrev = false;
    // Fraction of the run already spent, which drives the cooling. Without a time limit the call is an
    // intensification around a given solution (set-partitioning incumbents), made at the end of the run.
    const auto progress = [&data, timeLimit] {
        if (timeLimit == std::numeric_limits<int>::max()) return 1.0;
        return std::clamp(static_cast<double>(data.elapsedTime()) / std::max(1, timeLimit), 0.0, 1.0);
    };
    Solution incumbent = currentSolution;  // accepted local optimum used for rollback
    CostViol prevCV = CostViol::infinite();  // cost of the incumbent after the previous local search
    while (this->context.iterationsWithoutImprovement <
               static_cast<int>(this->maxNoImprovementIterations *
                                (1.0 + 6.0 * std::min(1.0, static_cast<double>(data.elapsedTime()) /
                                                               std::max(1, timeLimit)))) &&
           data.elapsedTime() < std::min(timeLimit, this->deadlineMs)) {
        // Perform local search on the second echelon routes
        this->localSearchAlgo.improve(data.se, context, currentSolution.se);
        // Reconstruct first echelon routes and improve them
        this->repairAlgo.reconstructFirstEchelon(currentSolution, data, context);
        this->localSearchAlgo.improve(data.fe, context, currentSolution.fe);
        currentSolution.syncStats();
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "After local search: {}", currentSolution.costViol);
        // --- Check for Improvement ---
        bool newBest = false;
        if (currentSolution.costViol < bestSolution.costViol) {
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "Found better solution: {}", currentSolution.costViol);
            bestSolution = currentSolution;
            context.iterationsWithoutImprovement = 0;  // Reset stagnation counter
            sinceReset = 0;
            newBest = true;
            routePools.push(bestSolution);  // Store the best solution in the route pools
        } else {
            context.iterationsWithoutImprovement++;  // Increment stagnation counter
            sinceReset++;
        }
#ifdef VALIDATE_SOLUTIONS
        Validators::validateSolution(currentSolution, data);
#endif
        context.iterationsSinceGraceTrigger++;  // Increment grace trigger counter
        bool changed = true;  // whether the incumbent must be refreshed
        // --- Acceptance: compare the new local optimum with the previous incumbent ---
        if (!newBest && havePrev) {
            const CostViol& nv = currentSolution.costViol;
            bool accept;
            if (nv.violation != prevCV.violation) {
                accept = nv.violation < prevCV.violation;
            } else if (nv.cost <= prevCV.cost + CostViol::EPSILON) {
                accept = true;
            } else {
                const double frac = progress();
                double scale = std::max(1.0, bestSolution.costViol.cost);
                double temp = scale * t0Rel * std::pow(tfRel / t0Rel, std::pow(frac, coolExp));
                if (sinceResetTotal < 8) {
                    temp *= 2.0;  // strong reheating right after a reset
                } else if (sinceResetTotal < 20) {
                    temp *= 1.5;  // mild reheating
                }
                double prob = std::exp(-(nv.cost - prevCV.cost) / temp);
                accept = this->rng.draw(prob);
            }
            if (!accept) {
                // Roll back to the previous accepted incumbent
                currentSolution = incumbent;
                changed = false;
            } else if (nv.violation == bestSolution.costViol.violation &&
                       nv.cost <= bestSolution.costViol.cost * 1.003) {
                // Near-best accepted optimum: keep its routes for the set-partitioning pool
                routePools.push(currentSolution);
            }
        }
        // Periodic reset of the incumbent to the best solution; period shrinks late in the run (intensification)
        {
            const double fr = progress();
            resetPeriod = std::max(25, static_cast<int>(baseResetPeriod * (1.0 - 0.5 * fr)));
        }
        sinceResetTotal++;
        if (sinceReset >= resetPeriod) {
            currentSolution = bestSolution;
            sinceReset = 0;
            sinceResetTotal = 0;
            context.iterationsSinceGraceTrigger = 0;
            changed = true;
        }
        if (changed) {
            incumbent = currentSolution;
        }
        prevCV = currentSolution.costViol;
        havePrev = true;
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Performing perturbation (inGracePeriod={}).", context.inGracePeriod());
        this->perturbationAlgo.perturb(currentSolution.se, context, data.se);
    }
    return bestSolution;
}

