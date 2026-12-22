#include "IteratedLocalSearchAlgo.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <ranges>
#include <vector>

#include "util/Logger.h"
#include "util/Validators.h"

/**
 * @brief Runs the multi-start ILS: each restart builds a fresh construction solution and improves it with
 * runIteration() until stagnation, the time limit or the global deadline.
 * @param data Instance data (both echelons, elapsed-time clock).
 * @param timeLimit Time limit in milliseconds, compared with data.elapsedTime().
 * @return The best solution over all restarts (lexicographic violation, then cost).
 */
Solution IteratedLocalSearchAlgo::run(const Data& data, int timeLimit) {
    SPDLOG_LOGGER_INFO(Logger::algo(), "Starting ILS Algorithm");

    // Start from an infinitely bad solution so that the first restart always replaces it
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

/**
 * @brief One ILS trajectory: local search (RVND), threshold-accepting acceptance and perturbation (ruin and
 * recreate), repeated until stagnation.
 *
 * Each loop turn: (1) improve the second echelon, rebuild and improve the first echelon; (2) update the best
 * solution; (3) decide whether the new local optimum replaces the previous incumbent (acceptance, below);
 * (4) periodically reset the search to the best solution; (5) perturb the second echelon.
 *
 * Acceptance compares CostViol values lexicographically: a lower violation always wins, and only for equal
 * violation is the cost compared. A worse cost is accepted with probability exp(-delta / T), where T follows a
 * geometric cooling driven by the fraction of the time limit already used (not by the iteration count).
 *
 * The stagnation limit (maxNoImprovementIterations) grows up to 7x as the run advances, so late iterations
 * tolerate longer plateaus.
 *
 * @param data Instance data.
 * @param currentSolution Starting solution; it is modified in place and ends in an arbitrary state.
 * @param timeLimit Time limit in milliseconds; std::numeric_limits<int>::max() means "no limit", and the
 * cooling is then kept at its final (coldest) temperature.
 * @return The best solution found during this trajectory.
 */
Solution IteratedLocalSearchAlgo::runIteration(const Data& data, Solution& currentSolution, int timeLimit) {
    Solution bestSolution = currentSolution;
    SPDLOG_LOGGER_DEBUG(Logger::algo(), "Initial solution: {}", currentSolution.costViol);

    // Reset context state at the start of each outer iteration
    this->context.openAllSatellites();
    this->context.iterationsWithoutImprovement = 0;
    this->context.iterationsSinceGraceTrigger = 0;
    this->context.ruinOperators = 0;  // the first local optimum does not come from a perturbation

    RestartStatistics restart;
    restart.startMs = restart.bestMs = static_cast<int>(data.elapsedTime());

    // Acceptance parameters (threshold accepting with geometric, time-driven cooling)
    const double t0Rel = 4e-3;   // initial temperature, relative to the cost of the best solution
    const double tfRel = 1e-5;   // final temperature, relative to the cost of the best solution
    const double coolExp = 1.3;  // exponent of the time curve: > 1 keeps the temperature high for longer
    // Reset-to-best period (iterations without a new best before the search returns to the best solution)
    const int baseResetPeriod = std::max(40, this->maxNoImprovementIterations / 6);
    int resetPeriod = baseResetPeriod;
    int sinceReset = 0;             // iterations without a new best since the last reset
    int sinceResetTotal = 1000000;  // iterations since the last reset-to-best (large: no reheating at start)
    bool havePrev = false;          // false until a first incumbent cost (prevCV) exists

    // Fraction of the run already spent, which drives the cooling. Without a time limit the call is an
    // intensification around a given solution (set-partitioning incumbents), made at the end of the run.
    const auto progress = [&data, timeLimit] {
        if (timeLimit == std::numeric_limits<int>::max()) return 1.0;
        return std::clamp(static_cast<double>(data.elapsedTime()) / std::max(1, timeLimit), 0.0, 1.0);
    };

    Solution incumbent = currentSolution;    // accepted local optimum used for rollback
    CostViol prevCV = CostViol::infinite();  // cost of the incumbent after the previous local search

    // Stop on stagnation (limit grows with elapsed time), on the time limit or on the global deadline
    while (this->context.iterationsWithoutImprovement <
               static_cast<int>(this->maxNoImprovementIterations *
                                (1.0 + 6.0 * std::min(1.0, static_cast<double>(data.elapsedTime()) /
                                                               std::max(1, timeLimit)))) &&
           data.elapsedTime() < std::min(timeLimit, this->deadlineMs)) {
        // Perform local search on the second echelon routes
        this->statistics.timePhase(SearchPhase::SecondEchelonDescent, [&] {
            this->localSearchAlgo.improve(data.se, context, currentSolution.se, this->seDescentState);
        });

        // Reconstruct first echelon routes and improve them
        this->statistics.timePhase(SearchPhase::FirstEchelonRebuild, [&] {
            this->repairAlgo.reconstructFirstEchelon(currentSolution, data, context);
        });
        this->statistics.timePhase(SearchPhase::FirstEchelonDescent, [&] {
            this->localSearchAlgo.improve(data.fe, context, currentSolution.fe, this->feDescentState);
        });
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
            restart.newBests++;
            restart.bestMs = static_cast<int>(data.elapsedTime());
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
        // A new best is always kept; otherwise the threshold-accepting rule below decides.
        if (!newBest && havePrev) {
            const CostViol& nv = currentSolution.costViol;
            bool accept;
            if (nv.violation != prevCV.violation) {
                // Lexicographic order: violation dominates cost, so a less violated solution is always accepted
                accept = nv.violation < prevCV.violation;
            } else if (nv.cost <= prevCV.cost + CostViol::EPSILON) {
                // Same violation and no worse cost (within tolerance): always accepted
                accept = true;
            } else {
                // Same violation, worse cost: accept with probability exp(-delta / temp)
                const double frac = progress();
                double scale = std::max(1.0, bestSolution.costViol.cost);
                // Geometric cooling from t0Rel to tfRel (times scale) along the curve frac^coolExp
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
                // Near-best accepted optimum (within 0.3% of the best cost): keep its routes for the
                // set-partitioning pool
                routePools.push(currentSolution);
            }
        }

        restart.iterations++;
        restart.accepted += changed;
        this->statistics.recordRuin(context.ruinOperators, changed, newBest);

        // Periodic reset of the incumbent to the best solution; period shrinks late in the run (intensification)
        {
            const double fr = progress();
            resetPeriod = std::max(25, static_cast<int>(baseResetPeriod * (1.0 - 0.5 * fr)));
        }
        sinceResetTotal++;
        if (sinceReset >= resetPeriod) {
            // Too long without a new best: restart the trajectory from the best solution. Resetting the grace
            // counter also restarts the grace period of the satellite closure/reopening logic.
            currentSolution = bestSolution;
            sinceReset = 0;
            sinceResetTotal = 0;  // triggers the temporary reheating in the acceptance rule
            context.iterationsSinceGraceTrigger = 0;
            changed = true;
            restart.resets++;
        }

        // Remember the (possibly new) incumbent for the next rollback and acceptance comparison
        if (changed) {
            incumbent = currentSolution;
        }
        prevCV = currentSolution.costViol;
        havePrev = true;

        // Perturb the second echelon (ruin and recreate); the first echelon is rebuilt after the next local search
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Performing perturbation (inGracePeriod={}).", context.inGracePeriod());
        this->statistics.timePhase(SearchPhase::Perturbation, [&] {
            this->perturbationAlgo.perturb(currentSolution.se, context, data.se);
        });
    }

    restart.endMs = static_cast<int>(data.elapsedTime());
    restart.bestCost = bestSolution.costViol.cost;
    this->statistics.restarts.push_back(restart);
    return bestSolution;
}
