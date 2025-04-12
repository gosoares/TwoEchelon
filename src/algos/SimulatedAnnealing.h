#pragma once

#include <cmath>

#include "algos/perturbation/IPerturbationAlgo.h"
#include "algos/repair/IRepairAlgo.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/Logger.h"
#include "util/RNG.h"

struct SimulatedAnnealing {
    RNG& rng;
    IPerturbationAlgo& perturbationAlgo;
    IRepairAlgo& repairAlgo;

    const double initialTemperature;
    const double finalTemperature;
    const int maxIterations;

    SearchContext& context;

    SimulatedAnnealing(
        RNG& rng,
        IPerturbationAlgo& perturb,
        IRepairAlgo& repair,
        double initialTemp,
        double finalTemperature,
        int maxIter,
        SearchContext& ctx
    )
        : rng(rng)
        , perturbationAlgo(perturb)
        , repairAlgo(repair)
        , initialTemperature(initialTemp)
        , finalTemperature(finalTemperature)
        , maxIterations(maxIter)
        , context(ctx) {}

    Solution run(const Data& data, Solution& bestSolution, int iterations = -1) {
        Solution solution = bestSolution;
        Solution currentSolution = solution;

        if (iterations == -1) iterations = this->maxIterations;

        const double coolingRate = std::pow(finalTemperature / initialTemperature, 1.0 / iterations);
        double temperature = initialTemperature;

        for (int it = 0; it < iterations; it++) {
            // Perform perturbation
            this->perturbationAlgo.perturb(solution.se, context, data.se);
            this->repairAlgo.reconstructFirstEchelon(solution, data, context);

            // Check if solution is better than the best solution
            if (solution.costViol < bestSolution.costViol) {
                bestSolution = solution;
            }

            // Check if solution should be accepted
            const double prob = std::exp((bestSolution.costViol.cost - solution.costViol.cost) / temperature);
            if (rng.draw(prob)) {
                currentSolution = solution;
            } else {
                solution = currentSolution;  // Keep same solution for next iteration
            }

            // Cool down the temperature
            temperature *= coolingRate;
        }

        return bestSolution;
    }
};
