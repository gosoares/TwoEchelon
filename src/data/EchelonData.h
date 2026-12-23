#ifndef ECHELON_DATA_H
#define ECHELON_DATA_H
#pragma once

#include <algorithm>
#include <ranges>
#include <vector>

#include "data/Vertex.h"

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
struct EchelonData {
    const int nbSources;       // depot for L1, satellites for L2
    const int nbDestinations;  // satellites for L1, customers for L2
    const int nbVehicles;
    const int maxVehiclesPerSource;
    const int vehicleCapacity;

    const std::vector<std::vector<double>> distances;
    const std::vector<int> demands;

    const std::ranges::iota_view<int, int> sources;
    const std::ranges::iota_view<int, int> destinations;

    const int minNbRoutes;  // min number of routs calculates from customers demands and vehicle capacity

    /** True when `distances` is symmetric and satisfies the triangle inequality (e.g., Euclidean coordinates). */
    const bool metricDistances;

    /** For each destination vertex, contains all other destination vertices sorted by distance */
    const std::vector<std::vector<int>> neighborsByDistance;

    EchelonData(
        int nbSources,
        int nbDestinations,
        int nbVehicles,
        int maxVehiclesPerSource,
        int vehicleCapacity,
        std::vector<std::vector<double>> distances,
        std::vector<int> demands,
        std::ranges::iota_view<int, int> sources,
        std::ranges::iota_view<int, int> destinations,
        int minNbRoutes = 0,
        bool metricDistances = false
    )
        : nbSources(nbSources)
        , nbDestinations(nbDestinations)
        , nbVehicles(nbVehicles)
        , maxVehiclesPerSource(maxVehiclesPerSource)
        , vehicleCapacity(vehicleCapacity)
        , distances(distances)
        , demands(demands)
        , sources(sources)
        , destinations(destinations)
        , minNbRoutes(minNbRoutes)
        , metricDistances(metricDistances)
        , neighborsByDistance(initNeighborsByDistance(distances, destinations)) {};

    /** @brief get distance between two vertices, supports any combination of vertices types */
    double distance(int from, int to) const { return this->distances[from][to]; }
    double distance(FeVertex from, FeVertex to) const { return this->distances[from.id][to.id]; }
    double distance(int from, FeVertex to) const { return this->distances[from][to.id]; }
    double distance(FeVertex from, int to) const { return this->distances[from.id][to]; }

    int getDeliveredDemand(int vertex) const { return this->demands[vertex]; }
    int getDeliveredDemand(FeVertex vertex) const { return vertex.demand; }

   private:
    /** Helper function to initialize neighborsByDistance */
    static std::vector<std::vector<int>> initNeighborsByDistance(
        const std::vector<std::vector<double>>& distances, const std::ranges::iota_view<int, int>& destinations
    ) {
        const int listSize = destinations.back() + 1;
        std::vector<int> allDestinations(destinations.begin(), destinations.end());
        std::vector<std::vector<int>> neighborsByDistance(listSize, allDestinations);

        for (int v : destinations) {
            std::vector<int>& neighbors = neighborsByDistance[v];

            // Sort by distance to vertex v
            std::sort(neighbors.begin(), neighbors.end(), [&distances, v](int a, int b) {
                return distances[v][a] < distances[v][b];
            });
        }

        return neighborsByDistance;
    }
};

#endif  // ECHELON_DATA_H
