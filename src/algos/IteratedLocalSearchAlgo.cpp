#include "IteratedLocalSearchAlgo.h"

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
            bestSolution, std::make_unique<MoveStatistics>(MoveStatistics::instance()), it + 1, data.elapsedTime()
        );
        MoveStatistics::reset();  // Reset stats for next outer iteration

        // Update the overall best global solution if the best from this iteration is better
        if (bestSolution.costViol < bestGlobalSolution.costViol) {
            SPDLOG_LOGGER_INFO(Logger::algo(), "{}", this->solutionHistory.back());  // Log details of new best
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

    while (this->context.iterationsWithoutImprovement < this->maxNoImprovementIterations &&
           data.elapsedTime() < timeLimit) {
        // Perform local search on the second echelon routes
        this->localSearchAlgo.improve(data.se, context, currentSolution.se);

        // Reconstruct first echelon routes and improve them
        this->repairAlgo.reconstructFirstEchelon(currentSolution, data, context);
        this->localSearchAlgo.improve(data.fe, context, currentSolution.fe);
        currentSolution.syncStats();
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "After local search: {}", currentSolution.costViol);

        // --- Check for Improvement ---
        if (currentSolution.costViol < bestSolution.costViol) {
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "Found better solution: {}", currentSolution.costViol);
            bestSolution = currentSolution;
            context.iterationsWithoutImprovement = 0;  // Reset stagnation counter

            routePools.push(bestSolution);  // Store the best solution in the route pools
        } else {
            // --- No Improvement Found ---
            context.iterationsWithoutImprovement++;  // Increment stagnation counter

            SPDLOG_LOGGER_DEBUG(
                Logger::algo(),
                "No improv: {}/{}, Grace counter: {}",
                context.iterationsWithoutImprovement,
                this->maxNoImprovementIterations,
                context.iterationsSinceGraceTrigger
            );
        }

#ifdef VALIDATE_SOLUTIONS
        Validators::validateSolution(currentSolution, data);
#endif

        context.iterationsSinceGraceTrigger++;  // Increment grace trigger counter

        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Performing perturbation (inGracePeriod={}).", context.inGracePeriod());
        this->perturbationAlgo.perturb(currentSolution.se, context, data.se);

        // Sync stats after perturbation/repair
        for (auto& route : currentSolution.se) route.syncStats(data.se);
    }

    return bestSolution;
}
