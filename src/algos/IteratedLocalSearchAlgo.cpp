#include "IteratedLocalSearchAlgo.h"

#include "util/Logger.h"

Solution IteratedLocalSearchAlgo::run(const Data& data) {
    SPDLOG_LOGGER_INFO(Logger::algo(), "Starting ILS Algorithm");

    Solution bestGlobalSolution(data.nbSatellites);
    bestGlobalSolution.costViol = CostViol::infinite();

    for (int it = 0; it < this->maxIterations && data.elapsedTime() < this->timeLimit; ++it) {
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Iteration {}/{}", it + 1, this->maxIterations);

        // Generate initial solution using construction heuristic
        Solution currentSolution = this->constructionAlgo.construct(data);
        Solution bestSolution = currentSolution;
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Initial solution: {}", currentSolution.costViol);

        // Local search iterations
        int noImprovementCount = 0;
        while (noImprovementCount < this->maxNoImprovementIterations && data.elapsedTime() < this->timeLimit) {
            // Perform local search on the second echelon routes
            this->localSearchAlgo.improve(currentSolution.se, data.se);

            // Reconstruct first echelon routes and improve them
            this->constructionAlgo.reconstructFirstEchelon(currentSolution, data);
            this->localSearchAlgo.improve(currentSolution.fe, data.fe);
            currentSolution.syncStats();
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "After local search: {}", currentSolution.costViol);

            // Check if the current solution is better than the best found so far
            if (currentSolution.costViol < bestSolution.costViol) {
                SPDLOG_LOGGER_DEBUG(Logger::algo(), "Found better solution: {}", currentSolution.costViol);
                bestSolution = currentSolution;
                noImprovementCount = 0;         // Reset counter on improvement
                routePools.push(bestSolution);  // Store the best solution in the route pools
            } else {
                ++noImprovementCount;  // Increment counter on no improvement
                SPDLOG_LOGGER_DEBUG(
                    Logger::algo(), "No improv: {}/{}", noImprovementCount, this->maxNoImprovementIterations
                );
            }

            SPDLOG_LOGGER_DEBUG(Logger::algo(), "Perturbing solution");
            this->perturbationAlgo.perturb(currentSolution.se, data.se);
            for (auto& route : currentSolution.se) route.syncStats(data.se);
        }

        // Update the best global solution if the current one is better
        this->solutionHistory.emplace_back(
            bestSolution, std::make_unique<MoveStatistics>(MoveStatistics::instance()), it + 1, data.elapsedTime()
        );
        MoveStatistics::reset();
        if (bestSolution.costViol < bestGlobalSolution.costViol) {
            SPDLOG_LOGGER_INFO(Logger::algo(), "{}", this->solutionHistory.back());
            bestGlobalSolution = bestSolution;
        }
    }

    SPDLOG_LOGGER_INFO(Logger::algo(), "ILS completed. Solution: {}", bestGlobalSolution);
    return bestGlobalSolution;
}
