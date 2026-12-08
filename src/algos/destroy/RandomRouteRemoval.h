#pragma once

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/SearchContext.h"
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
        const int maxRoutes = static_cast<int>(round(data.minNbRoutes * routeRatio));
        const int solutionSize = static_cast<int>(solution.size());
        if (maxRoutes <= 0 || solutionSize == 0) return removedVertices;
        std::vector<size_t> selected;
        if (std::is_same_v<V, int> && solutionSize > 3) {
            if (this->rng.getRandomDouble() < 0.5) return removedVertices;
            selected = growRegion(data, solution, maxRoutes);
        } else {
            selected.resize(solution.size());
            std::iota(selected.begin(), selected.end(), 0);
            this->rng.shuffle(selected.begin(), selected.end());
            selected.resize(std::min(maxRoutes, solutionSize));
        }
        // Remove from the highest route index downwards so that pending indices stay valid
        std::sort(selected.begin(), selected.end(), std::greater<>());
        for (size_t r : selected) {
            const auto& route = solution[r];
            removedVertices.insert(removedVertices.end(), route.begin(), route.end());
        }
        for (size_t r : selected) {
            solution.removeRoute(r);
        }
        return removedVertices;
    }
    /// Indices of a set of routes grown by adjacency from the route of a random customer
    template <typename V>
    std::vector<size_t> growRegion(const EchelonData& data, EchelonSolution<V>& solution, int maxRoutes) {
        const int solutionSize = static_cast<int>(solution.size());
        std::vector<int> routeOf(data.destinations.back() + 1, -1);
        std::vector<int> served;
        served.reserve(data.destinations.size());
        for (int r = 0; r < solutionSize; ++r) {
            for (size_t pos = 0; pos < solution[r].size(); ++pos) {
                const int v = solution[r].id(pos);
                routeOf[v] = r;
                served.push_back(v);
            }
        }
        const int upper = std::min(std::max(2, maxRoutes), solutionSize);
        const int target = this->rng.getRandomInt(2, upper);
        // Beyond two routes, keep the ruined share of customers repairable
        const size_t customerLimit = served.size() / 4;
        std::vector<size_t> selected;
        std::vector<char> isSelected(solutionSize, 0);
        std::vector<int> region;
        auto select = [&](int r) {
            isSelected[r] = 1;
            selected.push_back(static_cast<size_t>(r));
            for (size_t pos = 0; pos < solution[r].size(); ++pos) {
                region.push_back(solution[r].id(pos));
            }
        };
        select(routeOf[this->rng.getRandomElement(served)]);
        while (static_cast<int>(selected.size()) < target && (selected.size() < 2 || region.size() < customerLimit)) {
            int next = -1;
            if (this->rng.getRandomDouble() >= 0.15) {
                // Closest intact route to a random customer on the ruined region
                const int anchor = this->rng.getRandomElement(region);
                for (int v : data.neighborsByDistance[anchor]) {
                    const int r = routeOf[v];
                    if (r >= 0 && !isSelected[r]) {
                        next = r;
                        break;
                    }
                }
            }
            if (next < 0) {
                // Uniform choice among the intact routes
                int skip = this->rng.getRandomInt(0, solutionSize - static_cast<int>(selected.size()) - 1);
                for (next = 0; isSelected[next] || skip-- > 0; ++next) {
                }
            }
            select(next);
        }
        return selected;
    }
    std::vector<FeVertex> destroy(const EchelonData& d, SearchContext&, EchelonSolution<FeVertex>& s) override {
        return destroy<FeVertex>(d, s);
    }
    std::vector<int> destroy(const EchelonData& d, SearchContext&, EchelonSolution<int>& s) override {
        return destroy<int>(d, s);
    }
};
