#ifndef DATA_H
#define DATA_H
#pragma once

#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

/**
 * @brief Data for a single echelon in the 2E-CVRP problem
 *
 * Each echelon has its own set of vehicles, sources (depot/satellites), and destinations (satellites/customers).
 * All indices are 0-based within each echelon to simplify data handling:
 *
 * First Echelon (depot -> satellites):
 * - Source (depot) index: 0
 * - Destination (satellite) indices: 1 to nbSatellites
 *
 * Second Echelon (satellites -> customers):
 * - Source (satellite) indices: 1 to nbSatellites
 * - Destination (customer) indices: nbSatellites+1 to nbCustomers
 */
class EchelonData {
   public:
    const int64_t nbSources;       // depot for L1, satellites for L2
    const int64_t nbDestinations;  // satellites for L1, customers for L2
    const int64_t nbVehicles;
    const int64_t maxVehiclesPerSource;
    const int64_t vehicleCapacity;

    const std::vector<std::vector<double>> distances;
    const std::vector<int64_t> demands;

    const std::ranges::iota_view<int64_t, int64_t> sources;
    const std::ranges::iota_view<int64_t, int64_t> destinations;

    EchelonData(
        int64_t nbSources,
        int64_t nbDestinations,
        int64_t nbVehicles,
        int64_t maxVehiclesPerSource,
        int64_t vehicleCapacity,
        std::vector<std::vector<double>> distances,
        std::vector<int64_t> demands,
        std::ranges::iota_view<int64_t, int64_t> sources,
        std::ranges::iota_view<int64_t, int64_t> destinations
    )
        : nbSources(nbSources)
        , nbDestinations(nbDestinations)
        , nbVehicles(nbVehicles)
        , maxVehiclesPerSource(maxVehiclesPerSource)
        , vehicleCapacity(vehicleCapacity)
        , distances(distances)
        , demands(demands)
        , sources(sources)
        , destinations(destinations) {};
};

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

    const int64_t nbSatellites = feData.nbDestinations;
    const int64_t nbCustomers = seData.nbDestinations;

    Data(const EchelonData& feData, const EchelonData& seData)
        : feData(feData)
        , seData(seData) {};

    /**
     * @brief Creates a Data instance from a problem file
     * @param path Path to the instance file
     * @return Data object containing first and second echelon data
     */
    static Data fromFile(const std::string& path);

    /**
     * @brief Prints instance information
     */
    void print() const;
};

#endif  // DATA_H
