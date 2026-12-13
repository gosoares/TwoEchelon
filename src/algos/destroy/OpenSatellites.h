#pragma once

#include <algorithm>
#include <utility>
#include <vector>

#include "algos/destroy/DestroyAlgo.h"
#include "data/Data.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "util/Logger.h"
#include "util/RNG.h"

/**
 * @brief Satellite configuration move with limited-tenure closures and seeded reopening.
 *
 * - Every closure is a trial with a random tenure (in ILS iterations). A closure that
 *   is unused when a new best solution is found (the search just improved and the closed
 *   satellite serves no route) has its tenure renewed, since the closure seems to pay off.
 * - When the tenure expires, that satellite alone is reopened and the customers most
 *   attracted to it are removed ("seeding"), so that routes can actually form there instead of
 *   the repair simply refilling the old routes.
 * - With all satellites open (and outside the grace period), the same seeding is occasionally
 *   applied to one satellite, preferably an unused one, to rebuild its area.
 *
 * Only the second echelon is affected; the first echelon destroy is a no-op.
 */
class OpenSatellites : public DestroyAlgo {
    /// Range (in ILS iterations) of the random closure tenure drawn for each closed satellite.
    static constexpr int MIN_TENURE = 15;
    static constexpr int MAX_TENURE = 60;

    /// Bounds on the number of customers removed when seeding a satellite.
    static constexpr int MIN_SEED = 5;
    static constexpr int MAX_SEED = 30;

    RNG& rng;
    const double probability;
    std::vector<int> tenure;  ///< remaining closed iterations per satellite (0: not closed)

   public:
    /**
     * @brief Construct the satellite configuration operator.
     * @param rng Reference to the random number generator.
     * @param probability Probability of repopulating one satellite area when all are open.
     */
    OpenSatellites(RNG& rng, double probability)
        : rng(rng)
        , probability(probability) {}

    /**
     * @brief Reopens satellites whose closure expired, or repopulates one satellite area.
     * @param data Echelon data (SE).
     * @param context Search context; satellites are reopened through it and the grace counter
     *                is reset when a satellite area is repopulated.
     * @param solution Second echelon solution; the seeded customers are removed from it.
     * @return Customers removed from the second echelon solution.
     */
    std::vector<int>
    destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution) override {
        std::vector<int> removed;

        const int end = data.sources.back() + 1;
        tenure.resize(end, 0);

        // Satellites that currently serve at least one route.
        std::vector<char> used(end, 0);
        for (const auto& route : solution) used[route.source] = 1;

        std::vector<int> reopened;
        bool anyClosed = false;
        for (int s : data.sources) {
            // Open satellites carry no tenure (also clears stale tenures of reopened ones).
            if (context.isSourceAvailable<int>(s)) {
                tenure[s] = 0;
                continue;
            }

            anyClosed = true;

            // Start a new tenure on a fresh closure, or renew it when a new best solution was
            // just found (no iterations without improvement) and the closed satellite is unused.
            // Otherwise count the tenure down and reopen the satellite when it reaches zero.
            if (tenure[s] == 0 || (context.iterationsWithoutImprovement == 0 && !used[s])) {
                tenure[s] = rng.getRandomInt(MIN_TENURE, MAX_TENURE);
            } else if (--tenure[s] == 0) {
                reopened.push_back(s);
            }
        }

        // Reopen expired satellites one by one, each with its own seeding.
        for (int s : reopened) {
            context.openSatellite(s);
            seedSatellite(data, s, solution, removed);
        }

        // All satellites open: occasionally rebuild the area of one of them. Unused satellites
        // are three times as likely to be picked as used ones.
        if (!anyClosed && data.nbSources > 1 && !context.inGracePeriod() && rng.draw(probability)) {
            std::vector<int> satellites;
            std::vector<double> weights;
            for (int s : data.sources) {
                satellites.push_back(s);
                weights.push_back(used[s] ? 1.0 : 3.0);
            }
            seedSatellite(data, satellites[rng.getWeightedIndex(weights)], solution, removed);
            context.iterationsSinceGraceTrigger = 0;
        }

        return removed;
    }

    /** @brief First echelon destroy is a no-op for this operator. */
    std::vector<FeVertex> destroy(const EchelonData&, SearchContext&, EchelonSolution<FeVertex>&) override {
        return {};
    }

   private:
    /**
     * @brief Removes the customers with the smallest (randomized) extra radial distance
     *        to `satellite` compared with the satellite currently serving them.
     *
     * The score d(satellite, c) - d(current source, c) is negative for customers closer to
     * `satellite` than to their own satellite; multiplying the first term by a noise factor in
     * [0.8, 1.2] randomizes the ranking. The removed customers are erased from the routes, empty
     * routes are dropped and the removed ids are appended to `removed`.
     *
     * @param data Echelon data (SE).
     * @param satellite Satellite to seed.
     * @param solution Second echelon solution, modified in place.
     * @param removed Output list the removed customers are appended to.
     */
    void seedSatellite(
        const EchelonData& data, int satellite, EchelonSolution<int>& solution, std::vector<int>& removed
    ) {
        // (score, customer) for every customer not already served from this satellite.
        std::vector<std::pair<double, int>> candidates;
        for (const auto& route : solution) {
            if (route.source == satellite) continue;
            for (int c : route) {
                const double noise = 0.8 + 0.4 * rng.getRandomDouble();
                candidates.emplace_back(noise * data.distance(satellite, c) - data.distance(route.source, c), c);
            }
        }
        if (candidates.empty()) return;

        // Seed size: the average number of customers per satellite, clamped to
        // [MIN_SEED, MAX_SEED], then a random count between half of it and all of it.
        const int share = std::clamp(data.nbDestinations / data.nbSources, MIN_SEED, MAX_SEED);
        const int count =
            std::min(static_cast<int>(candidates.size()), rng.getRandomInt((share + 1) / 2, share));

        // Keep the `count` smallest scores (most attracted to the satellite).
        std::partial_sort(candidates.begin(), candidates.begin() + count, candidates.end());
        std::vector<char> selected(data.destinations.back() + 1, 0);
        for (int i = 0; i < count; ++i) {
            selected[candidates[i].second] = 1;
            removed.push_back(candidates[i].second);
        }

        // Erase the selected customers, iterating backwards so indices stay valid.
        for (auto& route : solution) {
            for (int i = static_cast<int>(route.size()) - 1; i >= 0; --i) {
                if (selected[route[i]]) route.erase(route.begin() + i);
            }
        }
        solution.cleanEmptyRoutes();

        SPDLOG_LOGGER_DEBUG(Logger::algo(), "OpenSatellites: seeding satellite {} with {} customers.", satellite, count);
    }
};
