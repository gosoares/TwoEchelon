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
 * @brief A destroy algorithm that removes whole routes from a solution
 *
 * The number of routes to remove is calculated as `routeRatio * minNbRoutes`, where
 * minNbRoutes is the minimum number of routes needed to serve all customer demands
 * (ceil of total demand divided by vehicle capacity).
 *
 * For example, if routeRatio is 0.5 and minNbRoutes is 4, then 2 routes will be removed.
 * If there are fewer routes in the solution than calculated, it will remove as many as possible.
 *
 * Second echelon (int vertices, more than 3 routes): half of the calls do nothing; otherwise a spatially
 * compact group of 2 or more routes is removed (see growRegion()), so that the repair can re-partition
 * neighbouring routes. Otherwise (first echelon, or at most 3 routes) the routes are chosen uniformly at
 * random.
 */
struct RandomRouteRemoval : public DestroyAlgo {
    /**
     * @param rng Random number generator.
     * @param routeRatio Fraction of minNbRoutes to remove, in [0, 1].
     * @throws std::invalid_argument if routeRatio is outside [0, 1].
     */
    RandomRouteRemoval(RNG& rng, double routeRatio)
        : rng(rng)
        , routeRatio(routeRatio) {
        if (routeRatio < 0.0 || routeRatio > 1.0) {
            throw std::invalid_argument("routeRatio must be between 0 and 1");
        }
    }

    RNG& rng;           ///< Random number generator
    double routeRatio;  ///< Ratio of routes to be removed

    /**
     * @brief Removes the selected routes and returns the vertices they served.
     * @param data Echelon data (minimum number of routes, neighbour lists).
     * @param solution Solution to ruin (modified in place; routes are erased).
     * @return The removed vertices, to be reinserted by a repair algorithm. Empty if nothing is removed.
     */
    template <typename V>
    std::vector<V> destroy(const EchelonData& data, EchelonSolution<V>& solution) {
        std::vector<V> removedVertices;
        // Number of routes to remove, rounded to the nearest integer
        const int maxRoutes = static_cast<int>(round(data.minNbRoutes * routeRatio));
        const int solutionSize = static_cast<int>(solution.size());
        if (maxRoutes <= 0 || solutionSize == 0) return removedVertices;

        std::vector<size_t> selected;
        if (std::is_same_v<V, int> && solutionSize > 3) {
            // Second echelon: skip the removal in half of the calls (a milder perturbation on average),
            // otherwise remove a group of neighbouring routes
            if (this->rng.getRandomDouble() < 0.5) return removedVertices;
            selected = growRegion(data, solution, maxRoutes);
        } else {
            // Uniformly random routes: shuffle the indices and keep the first maxRoutes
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

    /**
     * @brief Indices of a set of routes grown by adjacency from the route of a random customer
     *
     * Starts from the route of a random served customer and repeatedly adds one more route: with probability
     * 0.85 the intact route closest to a random customer of the region grown so far (nearest-neighbour
     * scan), otherwise a uniformly random intact route (jump, to avoid always ruining the same area).
     * Growth stops at a random target of 2..max(2, maxRoutes) routes, or earlier once the region holds a
     * quarter of the served customers (the limit is not applied while fewer than 2 routes are selected).
     *
     * @param data Echelon data (customer neighbour lists sorted by distance).
     * @param solution Current solution (not modified).
     * @param maxRoutes Maximum number of routes to select.
     * @return Indices of the selected routes in the solution.
     */
    template <typename V>
    std::vector<size_t> growRegion(const EchelonData& data, EchelonSolution<V>& solution, int maxRoutes) {
        const int solutionSize = static_cast<int>(solution.size());

        // Map each customer to the index of its route, and list all served customers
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
        std::vector<int> region;  // customers of the selected routes
        auto select = [&](int r) {
            isSelected[r] = 1;
            selected.push_back(static_cast<size_t>(r));
            for (size_t pos = 0; pos < solution[r].size(); ++pos) {
                region.push_back(solution[r].id(pos));
            }
        };

        // Seed route: the route of a uniformly random served customer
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
                // Uniform choice among the intact routes (also the fallback when no neighbour route is intact)
                int skip = this->rng.getRandomInt(0, solutionSize - static_cast<int>(selected.size()) - 1);
                for (next = 0; isSelected[next] || skip-- > 0; ++next) {
                }
            }
            select(next);
        }
        return selected;
    }

    /// First-echelon overload of the DestroyAlgo interface; forwards to the template.
    std::vector<FeVertex> destroy(const EchelonData& d, SearchContext&, EchelonSolution<FeVertex>& s) override {
        return destroy<FeVertex>(d, s);
    }

    /// Second-echelon overload of the DestroyAlgo interface; forwards to the template.
    std::vector<int> destroy(const EchelonData& d, SearchContext&, EchelonSolution<int>& s) override {
        return destroy<int>(d, s);
    }
};
