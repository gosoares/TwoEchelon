#pragma once

#include <cmath>
#include <vector>

#include "algos/SearchContext.h"
#include "algos/destroy/DestroyAlgo.h"
#include "data/Data.h"
#include "data/Solution.h"
#include "util/Logger.h"
#include "util/RNG.h"

/**
 * @brief A destructor operator that opens all currently closed satellites.
 *
 * This operator checks if the search is in a grace period (`context.inGracePeriod()`).
 * If not, and if there are closed satellites, it attempts to open *all* of them
 * based on a probability derived from the closeSatelliteProbability parameter
 * and the total number of satellites.
 * If successful, it modifies the SearchContext by calling `openAllSatellites()`
 * and resets the grace counter.
 * This operator does not directly remove any vertices.
 */
class OpenSatellites : public DestroyAlgo {
    RNG& rng;
    const double probability;

   public:
    /**
     * @brief Construct a new Open Satellite destructor.
     * @param rng Reference to the random number generator.
     * @param probability Probability of opening all closed satellites.
     */
    OpenSatellites(RNG& rng, double probability)
        : rng(rng)
        , probability(probability) {}

    /**
     * @brief Attempts to open all closed satellites if not in grace period,
     *        if any are closed, and if probability allows.
     *        Only applicable to the second echelon.
     * @param data Echelon data (SE) - not directly used but required by interface.
     * @param context Current search context (used for checks and modified on success).
     * @param solution Second echelon solution (not modified).
     * @return Empty vector (no vertices are removed).
     */
    std::vector<int>
    destroy(const EchelonData& /*data*/, SearchContext& context, EchelonSolution<int>& /*solution*/) override {
        // 1. Check if grace period condition is met for this iteration
        if (context.inGracePeriod()) {
            return {};  // In grace period, do nothing
        }

        // 2. Check if there are any closed satellites
        if (!context.hasClosedSatellites()) {
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "OpenSatellite: Not in Grace period, but no satellites are closed.");
            return {};  // No satellites to open
        }

        // 3. Check probability - proceed only if the draw is within the probability
        if (!rng.draw(probability)) {
            SPDLOG_LOGGER_DEBUG(
                Logger::algo(), "OpenSatellite: Not in Grace period, satellites closed, but probability draw failed."
            );
            return {};  // Probability draw failed
        }

        SPDLOG_LOGGER_DEBUG(
            Logger::algo(),
            "OpenSatellite: Not in Grace period, satellites closed, probability draw succeeded. Opening all."
        );

        // 4. Open all satellites
        context.openAllSatellites();

        // 5. Reset grace period trigger counter
        context.iterationsSinceGraceTrigger = 0;

        return {};  // No vertices were removed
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
