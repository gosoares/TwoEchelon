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
 * @brief Satellite configuration move with limited-tenure closures, seeded reopening, and swaps.
 *
 * - Every closure is a trial with a random tenure (in ILS iterations). A closure that
 *   is unused when a new best solution is found (the search just improved and the closed
 *   satellite serves no route) has its tenure renewed, since the closure seems to pay off.
 * - While the search is in the grace period after a satellite closure and has stagnated for
 *   `PAUSE_STAGNATION` iterations, the tenure countdown is paused, so that a further closure can
 *   stack on top of the current one instead of the first being reopened before it is explored.
 * - When the tenure expires, that satellite alone is reopened and the customers most
 *   attracted to it are removed ("seeding"), so that routes can actually form there instead of
 *   the repair simply refilling the old routes.
 * - With all satellites open (and outside the grace period), the operator occasionally
 *   reconfigures the active subset, scaling the trigger probability up under stagnation.
 *   Half the time (when capacity and minimum-open bounds allow) it performs a distance-weighted
 *   satellite swap (closing an active satellite and seeding a nearby, preferably unused one);
 *   otherwise it seeds one satellite area directly.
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

    /// Floor on the number of open satellites kept available after a satellite swap.
    static constexpr int MIN_OPEN_SATELLITES = 2;

    /// Stagnation scaling applied to the all-open reconfiguration probability: 1 + min(max, iwi / step).
    static constexpr double MAX_STAGNATION_BOOST = 8.0;
    static constexpr double STAGNATION_BOOST_STEP = 100.0;

    /// Iterations without improvement from which the closure tenure countdown pauses during a grace period.
    static constexpr int PAUSE_STAGNATION = 150;

    /// Probability of choosing a satellite swap over single-satellite seeding when all satellites are open.
    static constexpr double SWAP_PROBABILITY = 0.5;

    /// Preference multiplier for unused satellites in swap-target and single-seed roulette selection.
    static constexpr double UNUSED_SWAP_WEIGHT = 4.0;
    static constexpr double UNUSED_SEED_WEIGHT = 3.0;

    RNG& rng;
    const double probability;
    std::vector<int> tenure;  ///< remaining closed iterations per satellite (0: not closed)

   public:
    /**
     * @brief Construct the satellite configuration operator.
     * @param rng Reference to the random number generator.
     * @param probability Base probability of reconfiguring satellites when all are open.
     */
    OpenSatellites(RNG& rng, double probability)
        : rng(rng)
        , probability(probability) {}

    /**
     * @brief Reopens expired closures, swaps an active satellite, or seeds one satellite area.
     * @param data Echelon data (SE).
     * @param context Search context; satellites are opened/closed through it and the grace counter
     *                is reset when an all-open reconfiguration triggers.
     * @param solution Second echelon solution; removed/seeded customers are erased from it.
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
            // Otherwise hold the countdown during a stagnated grace period, or count the tenure down
            // and reopen the satellite when it reaches zero.
            if (tenure[s] == 0 || (context.iterationsWithoutImprovement == 0 && !used[s])) {
                tenure[s] = rng.getRandomInt(MIN_TENURE, MAX_TENURE);
            } else if (context.inGracePeriod() && context.iterationsWithoutImprovement >= PAUSE_STAGNATION) {
                // Closure stays in place: tenure is not decremented.
            } else if (--tenure[s] == 0) {
                reopened.push_back(s);
            }
        }

        // Reopen expired satellites one by one, each with its own seeding.
        for (int s : reopened) {
            context.openSatellite(s);
            seedSatellite(data, s, solution, removed);
        }

        // All satellites open: occasionally reconfigure the active satellite subset, scaling the
        // trigger probability up under stagnation so larger satellite counts still get perturbed.
        const double boost =
            1.0 + std::min(MAX_STAGNATION_BOOST, context.iterationsWithoutImprovement / STAGNATION_BOOST_STEP);
        if (!anyClosed && data.nbSources > 1 && !context.inGracePeriod() &&
            rng.draw(std::min(1.0, probability * boost))) {
            const int minOpen = std::max(
                MIN_OPEN_SATELLITES,
                (data.minNbRoutes + data.maxVehiclesPerSource - 1) / std::max(1, data.maxVehiclesPerSource)
            );
            const int openCount = static_cast<int>(context.getAvailableSources<int>().size());
            std::vector<int> usedSats;
            for (int s : data.sources) {
                if (used[s]) usedSats.push_back(s);
            }

            if (rng.draw(SWAP_PROBABILITY) && !usedSats.empty() && openCount - 1 >= minOpen) {
                swapSatellite(data, context, used, usedSats, solution, removed);
            } else {
                std::vector<int> satellites;
                std::vector<double> weights;
                for (int s : data.sources) {
                    satellites.push_back(s);
                    weights.push_back(used[s] ? 1.0 : UNUSED_SEED_WEIGHT);
                }
                seedSatellite(data, satellites[rng.getWeightedIndex(weights)], solution, removed);
            }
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
     * @brief Performs a distance-weighted satellite swap.
     *
     * Closes one randomly chosen active satellite (removing all customers served from it) and
     * seeds a replacement satellite selected by inverse-distance roulette (`(used ? 1 : 4) / d`),
     * preferring nearby unused satellites to shift demand across neighboring areas. The closed
     * satellite receives its random closure tenure on the next iteration.
     *
     * @param data Echelon data (SE).
     * @param context Search context; the closed satellite is marked unavailable here.
     * @param used Indicator array of satellites currently serving at least one route.
     * @param usedSats Non-empty list of currently active satellites eligible for closure.
     * @param solution Second echelon solution, modified in place.
     * @param removed Output list the removed customers are appended to.
     */
    void swapSatellite(
        const EchelonData& data,
        SearchContext& context,
        const std::vector<char>& used,
        const std::vector<int>& usedSats,
        EchelonSolution<int>& solution,
        std::vector<int>& removed
    ) {
        const int closing = rng.getRandomElement(usedSats);
        for (auto& route : solution) {
            if (route.source != closing) continue;
            for (int i = static_cast<int>(route.size()) - 1; i >= 0; --i) {
                removed.push_back(route[i]);
                route.erase(route.begin() + i);
            }
        }
        solution.cleanEmptyRoutes();
        context.closeSatellite(closing);

        std::vector<int> targets;
        std::vector<double> weights;
        for (int s : data.sources) {
            if (s == closing) continue;
            targets.push_back(s);
            weights.push_back((used[s] ? 1.0 : UNUSED_SWAP_WEIGHT) / std::max(1e-6, data.distance(closing, s)));
        }
        const int target = targets[rng.getWeightedIndex(weights)];
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "OpenSatellites: swapping satellite {} toward {}.", closing, target);
        seedSatellite(data, target, solution, removed);
    }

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
