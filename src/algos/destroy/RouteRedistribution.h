#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/RNG.h"

/**
 * @brief Moves customers from one satellite to others: removes a few of its routes and bars their customers from
 * returning to it in the next repair.
 *
 * After Route Redistribution and Greedy Insertion Forbidden of Hemmelmayr, Cordeau and Crainic (2012). They treat
 * every satellite in one call; here each call treats one random satellite, a milder perturbation.
 *
 * The other ruins seldom change the satellite of a group of customers, because the repair finds the cheapest places
 * near the ones they left. Barring the return forces another assignment, which the local search then improves.
 *
 * Acts on the second echelon only: first echelon routes have a single source.
 */
struct RouteRedistribution : public DestroyAlgo {
    static constexpr int MAX_ROUTES = 3;           ///< Largest number of routes removed in one call
    static constexpr double DISTANCE_NOISE = 0.2;  ///< Distances are multiplied by a random factor in [1 - x, 1 + x]

    RNG& rng;            ///< Random number generator
    double probability;  ///< Probability of acting in a call

    /**
     * @param rng Random number generator.
     * @param probability Probability of acting in a call, in [0, 1].
     */
    RouteRedistribution(RNG& rng, double probability)
        : rng(rng)
        , probability(probability) {}

    /**
     * @brief Removes 1 to MAX_ROUTES routes of one random satellite, those with a customer nearest to another used
     * satellite, and bars that satellite in the context.
     * @param data Echelon data (distances).
     * @param context Search context; `barredSatellite` is set when routes are removed.
     * @param solution Second echelon routes (modified in place).
     * @return The removed customers. Empty when the operator does not act or fewer than two satellites are used.
     */
    std::vector<int> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution) override {
        std::vector<int> removed;
        if (!rng.draw(probability)) return removed;

        std::vector<int> used;  // satellites with at least one route
        for (const auto& route : solution) {
            if (std::ranges::find(used, route.source) == used.end()) used.push_back(route.source);
        }
        if (used.size() < 2) return removed;
        const int from = rng.getRandomElement(used);

        // Routes of the satellite with the smallest perturbed distance between a customer and another used satellite
        std::vector<std::pair<double, std::size_t>> ranking;
        for (std::size_t r = 0; r < solution.size(); ++r) {
            if (solution[r].source != from) continue;
            double nearest = std::numeric_limits<double>::max();
            for (const int customer : solution[r]) {
                for (const int satellite : used) {
                    if (satellite == from) continue;
                    const double noise = 1.0 + DISTANCE_NOISE * (2.0 * rng.getRandomDouble() - 1.0);
                    nearest = std::min(nearest, noise * data.distance(satellite, customer));
                }
            }
            ranking.emplace_back(nearest, r);
        }
        std::ranges::sort(ranking);
        ranking.resize(std::min<std::size_t>(ranking.size(), rng.getRandomInt(1, MAX_ROUTES)));

        // Remove from the highest route index downwards so that pending indices stay valid
        std::ranges::sort(ranking, std::greater<>(), &std::pair<double, std::size_t>::second);
        for (const auto& [distance, r] : ranking) {
            removed.insert(removed.end(), solution[r].begin(), solution[r].end());
            solution.removeRoute(static_cast<int>(r));
        }
        if (!removed.empty()) context.barredSatellite = from;
        return removed;
    }

    /// First echelon routes all leave the depot, so there is nothing to redistribute.
    std::vector<FeVertex> destroy(const EchelonData&, SearchContext&, EchelonSolution<FeVertex>&) override {
        return {};
    }
};
