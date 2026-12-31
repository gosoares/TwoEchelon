#pragma once

#include <cstdint>
#include <ranges>
#include <type_traits>
#include <unordered_set>
#include <vector>

#include "data/Vertex.h"

/**
 * @brief Holds dynamic state information relevant to the current search process.
 *
 * This context object is managed by the main search algorithm (e.g., ILS)
 * and passed down to components like perturbation and repair operators
 * to provide context about the ongoing search state (e.g., which
 * satellites are temporarily closed, iteration counts).
 */
struct SearchContext {
    /**
     * @brief Constructor that initializes available satellites from an iota_view
     */
    SearchContext(const std::ranges::iota_view<int, int>& satellites, int gracePeriodThreshold)
        : gracePeriodThreshold(gracePeriodThreshold)
        , availableSatellites(satellites.begin(), satellites.end()) {
        closedSatellites.reserve(availableSatellites.size());
    };

    /**
     * @brief Counter for iterations since the last global improvement was found.
     * Managed by ILS. Used to determine overall stagnation.
     */
    int iterationsWithoutImprovement = 0;

    /**
     * @brief Counter for iterations since the grace period was last triggered OR successfully acted upon.
     * Managed by ILS. Used to periodically trigger the grace period condition.
     */
    int iterationsSinceGraceTrigger = 0;

    /**
     * @brief Ruin operators that removed vertices in the last perturbation (bit i: operator registered at position i).
     * Set by the ruin coordinator and read by the ILS, which credits the outcome of the iteration to them.
     */
    uint32_t ruinOperators = 0;

    /**
     * @brief True while a restart holds a fixed satellite subset, pausing satellite ruin operators.
     */
    bool satelliteHoldActive = false;

    // --- Satellite Availability Management ---

    /**
     * @brief Flag indicating if the grace period condition was met in the current iteration.
     * Checked by diversification operators (like CloseSatellite) to see if they *can* run.
     */
    bool inGracePeriod() { return iterationsSinceGraceTrigger < gracePeriodThreshold; };

    /**
     * @brief Resets the satellite availability state by moving all closed satellites back to the available list.
     */
    void openAllSatellites();

    /**
     * @brief Reopens all closed satellites and restores canonical ascending satellite order.
     */
    void openAllSatellitesSorted();

    /**
     * @brief Marks a satellite as closed.
     * Adds the satelliteId to closedSatellites and removes it from availableSatellites.
     * @param satelliteId The ID of the satellite to close.
     */
    void closeSatellite(int satelliteId);

    /**
     * @brief Marks a satellite as open.
     * Removes the satelliteId from closedSatellites and adds it back to availableSatellites.
     * @param satelliteId The ID of the satellite to open.
     */
    void openSatellite(int satelliteId);

    /**
     * @brief Checks if there are any satellites currently marked as closed.
     * @return true if the closedSatellites set is not empty, false otherwise.
     */
    bool hasClosedSatellites() const;

    /**
     * @brief Gets a vector of available source IDs based on the echelon context.
     *
     * @tparam V Vertex type (FeVertex or int) to determine the echelon.
     * @return For FE (FeVertex), returns {0} (depot). For SE (int), returns the current availableSatellites.
     */
    template <typename V>
    std::vector<int> getAvailableSources() const {
        if constexpr (std::is_same_v<V, FeVertex>) {
            return {0};  // Depot is the only source for FE
        } else {         // Assuming V is int for SE
            return availableSatellites;
        }
    }

    /**
     * @brief Checks if a given source ID is available based on the current context.
     *
     * For the first echelon (FeVertex), the source (depot 0) is always available.
     * For the second echelon (int), checks if the source (satellite ID) is in the closedSatellites set.
     *
     * @tparam V Vertex type (FeVertex or int) to determine the echelon context.
     * @param sourceId The ID of the source (depot or satellite) to check.
     * @return true if the source is available, false otherwise.
     */
    template <typename V>
    bool isSourceAvailable(int sourceId) const {
        if constexpr (std::is_same_v<V, FeVertex>) {
            return true;  // Depot (source 0) is always available for FE
        } else {          // Assuming V is int for SE
            return closedSatellites.find(sourceId) == closedSatellites.end();
        }
    }

   private:
    const int gracePeriodThreshold;  ///< Iterations w/o improvement to exit grace period

    /**
     * @brief Vector storing the IDs of satellites currently considered available.
     * Kept synchronized with closedSatellites.
     */
    std::vector<int> availableSatellites;

    /**
     * @brief Set of satellite IDs that are currently considered "closed".
     * Routes associated with these satellites should not be used or created
     * during repair or local search phases that respect this context.
     */
    std::unordered_set<int> closedSatellites;
};
