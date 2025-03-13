#include "IteratedLocalSearchAlgo.h"

#include <iostream>

Solution IteratedLocalSearchAlgo::run(const Data& data) {
    Solution bestGlobalSolution(data.nbSatellites);
    bestGlobalSolution.costViol = CostViol::infinite();

    for (int it = 0; it < this->maxIterations; ++it) {
        // Generate initial solution using construction heuristic
        Solution currentSolution = this->constructionAlgo.construct(data);
        Solution bestSolution = currentSolution;

        // Perturb solution if no improvement for a certain number of iterations
        int noImprovementCount = 0;
        while (noImprovementCount < this->maxNoImprovementIterations) {
            // Perform local search on second echelon routes
            this->localSearchAlgo.improve(currentSolution.se, data.seData);

            // Reconstruct and local search on first echelon routes
            this->constructionAlgo.reconstructFirstEchelon(currentSolution, data);
            this->localSearchAlgo.improve(currentSolution.fe, data.feData);
            currentSolution.syncStats();

            // Check if the current solution is better than the best found so far
            if (currentSolution.costViol < bestSolution.costViol) {
                bestSolution = currentSolution;
                noImprovementCount = 0;  // Reset counter on improvement
            } else {
                ++noImprovementCount;  // Increment counter on no improvement
            }

            // !FIXME perturbation
            currentSolution = this->constructionAlgo.construct(data);
        }

        // Update the best global solution if the current one is better
        if (bestSolution.costViol < bestGlobalSolution.costViol) {
            bestGlobalSolution = bestSolution;
            std::cout << it << ": " << bestSolution.costViol.cost;
            if (!bestSolution.isFeasible()) std::cout << "  viol: " << bestSolution.costViol.violation;
            std::cout << std::endl;
        }
    }

    return bestGlobalSolution;
}
