#pragma once

#include <memory>
#include <vector>

#include "InterNeighborhood.h"
#include "data/Solution.h"
#include "local_search/intra/IntraRVND.h"
#include "util/RNG.h"

/**
 * Random Variable Neighborhood Descent for inter-route improvements.
 * Explores neighborhoods between pairs of routes to find better solutions.
 * After each successful inter-route move, applies intra-route optimization
 * on both modified routes. Uses random shuffling of neighborhoods and route
 * pairs to diversify the search.
 */
struct InterRVND {
    RNG& rng;  // Random number generator for shuffling neighborhoods and route pairs
    std::vector<std::unique_ptr<InterNeighborhood>> neighborhoods;  // Collection of inter-route neighborhood operations
    IntraRVND& intraRVND;  // Reference to intra-route optimizer for post-move improvements

    explicit InterRVND(RNG& rng, std::vector<std::unique_ptr<InterNeighborhood>>& neighborhoods, IntraRVND& intraRVND)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods))
        , intraRVND(intraRVND) {};

    /**
     * Attempts to improve a solution by exploring exchanges between pairs of routes.
     * For each successful inter-route move, applies intra-route optimization on
     * the modified routes. Uses random neighborhood and route pair ordering to
     * diversify the search space exploration.
     * @param solution The echelon solution to be improved
     * @param data The echelon data containing distance information
     * @return true if any improvement was found, false otherwise
     */
    template <typename V>
    bool improve(EchelonSolution<V>& solution, const EchelonData& data) {
        bool foundAnyImprovement = false;
        bool improved = true;

        // starting with intra rvnd in each route
        for (size_t r = 0; r < solution.size(); ++r) {
            this->intraRVND.improve(data, solution, r);
        }

        solution.syncRoutePairs();

        // Continue until no improvement is found in any neighborhood
        while (improved) {
            improved = false;

            // Explore each neighborhood in a random order
            this->rng.shuffle(this->neighborhoods.begin(), this->neighborhoods.end());
            for (const auto& neighborhood : this->neighborhoods) {
                // Shuffle route pairs to explore in a random order
                this->rng.shuffle(solution.routePairs.begin(), solution.routePairs.end());

                for (const auto& [r1, r2] : solution.routePairs) {
                    if (neighborhood->explore(data, solution[r1], solution[r2])) {
                        // Delete route if empty after move, else apply intra-route improvement
                        if (solution[r2].empty()) {
                            solution.erase(solution.begin() + r2);
                            solution.syncRoutePairs();
                        } else {
                            this->intraRVND.improve(data, solution, r2);
                        }

                        if (solution[r1].empty()) {
                            solution.erase(solution.begin() + r1);
                            solution.syncRoutePairs();
                        } else {
                            this->intraRVND.improve(data, solution, r1);
                        }

                        improved = true;
                        foundAnyImprovement = true;
                        break;
                    }
                }

                if (improved) break;  // when improvement is found, reshuffle neighborhoods
            }
        }

        return foundAnyImprovement;
    }
};
