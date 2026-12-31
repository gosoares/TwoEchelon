#include "data/SearchContext.h"

#include <algorithm>
#include <cassert>
#include <numeric>
#include <stdexcept>

void SearchContext::closeSatellite(int satelliteId) {
    // Remove from available vector
    auto it = std::remove(availableSatellites.begin(), availableSatellites.end(), satelliteId);
    assert(it != availableSatellites.end() && "Satellite ID not found in available list");
    availableSatellites.erase(it, availableSatellites.end());

    // Add to closed set
    assert(closedSatellites.find(satelliteId) == closedSatellites.end() && "Satellite ID already in closed list");
    closedSatellites.insert(satelliteId);
}

void SearchContext::openSatellite(int satelliteId) {
    // Remove from closed set
    size_t removedCount = closedSatellites.erase(satelliteId);
    assert(removedCount > 0 && "Satellite ID not found in closed list");

    // Add to available vector
    assert(
        std::find(availableSatellites.begin(), availableSatellites.end(), satelliteId) == availableSatellites.end() &&
        "Satellite ID already in available list"
    );
    availableSatellites.push_back(satelliteId);
}

// Resets the state to make all satellites available.
void SearchContext::openAllSatellites() {
    // Add all currently closed satellites back to the available list
    for (int satelliteId : closedSatellites) {
        assert(
            std::find(availableSatellites.begin(), availableSatellites.end(), satelliteId) ==
                availableSatellites.end() &&
            "Satellite ID already in available list"
        );
        // Add to available vector
        availableSatellites.push_back(satelliteId);
    }
    closedSatellites.clear();
}

/** @brief Restore a reproducible order after a restricted restart. */
void SearchContext::openAllSatellitesSorted() {
    openAllSatellites();
    std::sort(availableSatellites.begin(), availableSatellites.end());
}

bool SearchContext::hasClosedSatellites() const { return !closedSatellites.empty(); }
