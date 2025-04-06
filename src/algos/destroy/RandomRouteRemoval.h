#pragma once

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "algos/SearchContext.h"
#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/Solution.h"
#include "util/RNG.h"

/**
 * @brief A destroy algorithm that removes random routes from a solution
 *
 * The number of routes to remove is calculated as `routeRatio * minNbRoutes`, where
 * minNbRoutes is the minimum number of routes needed to serve all customer demands
 * (ceil of total demand divided by vehicle capacity).
 *
 * For example, if routeRatio is 0.5 and minNbRoutes is 4, then 2 routes will be removed.
 * If there are fewer routes in the solution than calculated, it will remove as many as possible.
 */
struct RandomRouteRemoval : public DestroyAlgo {
    RandomRouteRemoval(RNG& rng, double routeRatio)
        : rng(rng)
        , routeRatio(routeRatio) {
        if (routeRatio < 0.0 || routeRatio > 1.0) {
            throw std::invalid_argument("routeRatio must be between 0 and 1");
        }
    }

    RNG& rng;           ///< Random number generator
    double routeRatio;  ///< Ratio of routes to be removed

    template <typename V>
    std::vector<V> destroy(const EchelonData& data, EchelonSolution<V>& solution) {
        std::vector<V> removedVertices;

        const int nbRoutes = static_cast<int>(round(data.minNbRoutes * routeRatio));

        // Generate indices vector
        std::vector<size_t> indices(solution.size());
        std::iota(indices.begin(), indices.end(), 0);

        // Shuffle indices
        this->rng.shuffle(indices.begin(), indices.end());

        // Calculate actual number of routes to remove (handle edge case)
        const int removeCount = std::min(nbRoutes, static_cast<int>(solution.size()));

        // Sort indices to be removed in reverse order to safely remove routes
        std::sort(indices.begin(), indices.begin() + removeCount, std::greater<>());

        // Collect vertices from routes to be removed
        for (int i = 0; i < removeCount; ++i) {
            const auto& route = solution[indices[i]];
            removedVertices.insert(removedVertices.end(), route.begin(), route.end());
        }

        // Remove routes starting from highest index
        for (int i = 0; i < removeCount; ++i) {
            solution.erase(solution.begin() + indices[i]);
        }

        return removedVertices;
    }

    std::vector<FeVertex> destroy(const EchelonData& d, SearchContext&, EchelonSolution<FeVertex>& s) override {
        return destroy<FeVertex>(d, s);
    }

    std::vector<int> destroy(const EchelonData& d, SearchContext&, EchelonSolution<int>& s) override {
        return destroy<int>(d, s);
    }
};
