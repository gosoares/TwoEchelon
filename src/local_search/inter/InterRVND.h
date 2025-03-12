#pragma once

#include <memory>
#include <vector>

#include "InterNeighborhood.h"
#include "data/Solution.h"
#include "local_search/intra/IntraRVND.h"
#include "util/RNG.h"

struct InterRVND {
    RNG& rng;
    std::vector<std::unique_ptr<InterNeighborhood>> neighborhoods;
    IntraRVND& intraRVND;

    explicit InterRVND(RNG& rng, std::vector<std::unique_ptr<InterNeighborhood>>& neighborhoods, IntraRVND& intraRVND)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods))
        , intraRVND(intraRVND) {};

    template <typename V>
    bool improve(EchelonSolution<V>& solution, const EchelonData& data) {
        bool foundAnyImprovement = false;
        bool improved = true;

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
                        // Apply intra-route optimization on both modified routes
                        this->intraRVND.improve(solution[r1], data);
                        this->intraRVND.improve(solution[r2], data);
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
