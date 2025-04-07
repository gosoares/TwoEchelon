#pragma once

#include <memory>
#include <vector>

#include "IntraNeighborhood.h"
#include "data/Route.h"
#include "data/SearchContext.h"
#include "util/RNG.h"

/**
 * Random Variable Neighborhood Descent for intra-route improvements.
 * Explores different neighborhoods within a single route to find
 * better solutions by shuffling neighborhoods in random order.
 */
struct IntraRVND {
    RNG& rng;  // Random number generator for shuffling neighborhoods
    std::vector<std::unique_ptr<IntraNeighborhood>> neighborhoods;  // Collection of intra-route neighborhood operations

    explicit IntraRVND(RNG& rng, std::vector<std::unique_ptr<IntraNeighborhood>>& neighborhoods)
        : rng(rng)
        , neighborhoods(std::move(neighborhoods)) {};

    /**
     * Attempts to improve a single route by applying intra-route neighborhoods
     * in random order until no further improvements can be found.
     * @param route The route to be improved
     * @param data The echelon data containing distance information
     * @return true if any improvement was found, false otherwise
     */
    template <typename V>
    bool improve(const EchelonData& data, const SearchContext& context, EchelonSolution<V>& sol, size_t r_index);
};

template <typename V>
inline bool IntraRVND::improve(
    const EchelonData& data, const SearchContext& context, EchelonSolution<V>& sol, size_t r_index
) {
    bool foundAnyImprovement = false;
    bool improved = true;

    while (improved) {
        improved = false;
        this->rng.shuffle(this->neighborhoods.begin(), this->neighborhoods.end());

        for (const auto& neighborhood : this->neighborhoods) {
            if (neighborhood->explore(data, context, sol, r_index)) {
                improved = true;
                foundAnyImprovement = true;
                break;
            }
        }
    }

    return foundAnyImprovement;
}
