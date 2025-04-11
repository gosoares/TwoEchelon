#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "InterNeighborhood.h"
#include "data/SearchContext.h"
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

    ///< Pairs of route indices (i,j) where i < j, used for route-based local search moves
    std::vector<std::pair<int, int>> routePairs;

    explicit InterRVND(RNG& rng, std::vector<std::unique_ptr<InterNeighborhood>>& neighborhoods, IntraRVND& intraRVND)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods))
        , intraRVND(intraRVND) {};

    /**
     * Attempts to improve a solution by exploring exchanges between pairs of routes.
     * For each successful inter-route move, applies intra-route optimization on
     * the modified routes. Uses random neighborhood and route pair ordering to
     * diversify the search space exploration.
     * @param data The echelon data containing distance information
     * @param context The search context containing dynamic search information
     * @param solution The echelon solution to be improved
     * @return true if any improvement was found, false otherwise
     */
    template <typename V>
    bool improve(const EchelonData& data, const SearchContext& context, EchelonSolution<V>& solution) {
        bool foundAnyImprovement = false;
        bool improved = true;

        // starting with intra rvnd in each route
        for (size_t r = 0; r < solution.size(); ++r) {
            this->intraRVND.improve(data, context, solution, r);
        }

        // Continue until no improvement is found in any neighborhood
        while (improved) {
            improved = false;

            // Explore each neighborhood in a random order
            this->rng.shuffle(this->neighborhoods.begin(), this->neighborhoods.end());
            for (const auto& neighborhood : this->neighborhoods) {
                // Shuffle route pairs to explore in a random order

                for (auto [r1, r2] : shuffledRoutePairs(solution, neighborhood->symmetric())) {
                    if (neighborhood->explore(data, context, solution, r1, r2)) {
                        if (r1 > r2) std::swap(r1, r2);  // Ensure r1 < r2 for consistency

                        // Delete route if empty after move, else apply intra-route improvement
                        if (solution[r2].empty()) {
                            solution.removeRoute(r2);
                        } else {
                            this->intraRVND.improve(data, context, solution, r2);
                        }

                        if (solution[r1].empty()) {
                            solution.removeRoute(r1);
                        } else {
                            this->intraRVND.improve(data, context, solution, r1);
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

    /** @brief Synchronize `this->routePairs` with the current routes */
    template <typename V>
    const std::vector<std::pair<int, int>>& shuffledRoutePairs(const EchelonSolution<V>& sol, bool symmetric) {
        this->routePairs.clear();
        for (int i = 0; i < sol.size(); ++i) {
            for (int j = i + 1; j < sol.size(); ++j) {
                this->routePairs.emplace_back(i, j);
            }
        }

        if (!symmetric) {
            // If not symmetric, we can also add the reverse pairs
            for (int i = 1; i < sol.size(); ++i) {
                for (int j = 0; j < i; ++j) {
                    this->routePairs.emplace_back(i, j);
                }
            }
        }

        this->rng.shuffle(this->routePairs.begin(), this->routePairs.end());
        return this->routePairs;
    }
};
