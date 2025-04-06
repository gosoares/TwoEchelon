#pragma once

#include <algorithm>
#include <iterator>
#include <numeric>
#include <unordered_set>
#include <utility>
#include <vector>

#include "algos/SearchContext.h"
#include "algos/destroy/DestroyAlgo.h"
#include "data/Data.h"
#include "data/Solution.h"
#include "util/Logger.h"
#include "util/RNG.h"

/**
 * @brief A destructor operator that closes a randomly chosen, currently open satellite.
 *
 * This operator checks if the search is in a grace period (`context.inGracePeriod()`).
 * If not, it attempts to close an open satellite based on a probability.
 * If successful, it modifies the SearchContext by adding the chosen satellite to the
 * `closedSatellites` set and resets the grace counter.
 * It then removes all second-echelon routes associated with that satellite.
 */
class CloseSatellite : public DestroyAlgo {
    RNG& rng;
    double closeSatelliteProbability;

   public:
    /**
     * @brief Construct a new Close Satellite destructor.
     * @param rng Reference to the random number generator.
     * @param params Const reference to execution parameters (for probability).
     */
    CloseSatellite(RNG& rng, double closeSatelliteProbability)
        : rng(rng)
        , closeSatelliteProbability(closeSatelliteProbability) {}

    /**
     * @brief Attempts to close a satellite if not in grace period and probability allows.
     * Only applicable to the second echelon.
     * @param data Echelon data (SE).
     * @param context Current search context (used for checks and modified on success).
     * @param solution Second echelon solution to modify.
     * @return Vector of removed customer vertices if successful, empty otherwise.
     */
    std::vector<int> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution) override {
        // 1. Check if grace period condition is met for this iteration
        if (context.inGracePeriod() || context.getAvailableSources<int>().size() < 2) {
            return {};  // In grace period, or not enough satellites to close, do nothing
        }

        // 2. Check probability
        if (!rng.draw(closeSatelliteProbability)) {
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "CloseSatellite: Not in Grace period, but probability draw failed.");
            return {};  // Probability draw failed
        }
        SPDLOG_LOGGER_DEBUG(
            Logger::algo(), "CloseSatellite: Not in Grace period, probability draw succeeded. Attempting closure."
        );

        // 3. Get available satellites from context
        const auto& availableSatellites = context.getAvailableSources<int>();

        if (availableSatellites.empty()) {
            // Cannot succeed if no satellites are open
            return {};
        }

        // 4. Select and close satellite
        int satelliteToClose = rng.getRandomElement(availableSatellites);
        context.closeSatellite(satelliteToClose);

        SPDLOG_LOGGER_DEBUG(Logger::algo(), "CloseSatellite: Closing satellite {}.", satelliteToClose);

        // 5. Reset grace period
        context.iterationsSinceGraceTrigger = 0;

        // 6. Remove associated routes and collect removed vertices
        std::vector<int> removedCustomers;

        for (int i = static_cast<int>(solution.size()) - 1; i >= 0; i--) {
            const auto& route = solution[i];
            if (route.source != satelliteToClose) continue;

            removedCustomers.insert(removedCustomers.end(), route.begin(), route.end());
            solution.erase(solution.begin() + i);
        }
        SPDLOG_LOGGER_DEBUG(
            Logger::algo(),
            "CloseSatellite: Removed {} customers for satellite {}.",
            removedCustomers.size(),
            satelliteToClose
        );

        return removedCustomers;
    }

    /**
     * @brief First echelon destroy is a no-op for this destructor.
     * @param data Echelon data (FE).
     * @param solution First echelon solution.
     * @param context Current search context.
     * @return Empty vector.
     */
    std::vector<FeVertex> destroy(const EchelonData&, SearchContext&, EchelonSolution<FeVertex>&) override {
        // This operator does not affect the first echelon.
        return {};
    }
};
