#ifndef DATA_H
#define DATA_H
#pragma once

#include <chrono>
#include <ranges>
#include <string>
#include <vector>

#include "data/EchelonData.h"

/**
 * @brief Complete data for a 2E-CVRP instance split by echelon
 *
 * The problem instance uses separate indexing schemes for each echelon:
 *
 * First Echelon (L1):
 * - Single depot (index 0) to multiple satellites
 * - Can only visit satellite vertices (indices 1 to nbSatellites)
 * - Uses L1 vehicles with capacity l1VehicleCapacity
 * - All vehicles available at the depot
 * - Each satellite has a demand equal to the sum of demands of reachable customers
 * - Each satellite can be served by multiple vehicles (split delivery)
 *
 * Second Echelon (L2):
 * - Multiple satellites (indices 1 to nbSatellites) to multiple customers
 * - Can only visit customer vertices (indices nbSatellites+1 to nbSatellites+nbCustomers)
 * - Uses L2 vehicles with capacity l2VehicleCapacity
 * - Each satellite is limited to maxVehiclesPerSatellite vehicles
 * - Each customer must be served by exactly one vehicle
 *
 * The distance matrices follow these indexing schemes for each echelon.
 */
class Data {
   public:
    const EchelonData feData;  // first echelon data
    const EchelonData seData;  // second echelon data

    const std::ranges::iota_view<int, int>& satellites = feData.destinations;
    const std::ranges::iota_view<int, int>& customers = seData.destinations;

    const int nbSatellites = feData.nbDestinations;
    const int nbCustomers = seData.nbDestinations;

    const std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();

    Data(const EchelonData& feData, const EchelonData& seData)
        : feData(feData)
        , seData(seData) {};

    /**
     * @brief Creates a Data instance from a problem file
     * @param path Path to the instance file
     * @return Data object containing first and second echelon data
     */
    static Data fromFile(const std::string& path);

    auto elapsedTime() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime)
            .count();
    }

    /**
     * @brief Prints instance information
     */
    void print() const;
};

#endif  // DATA_H
