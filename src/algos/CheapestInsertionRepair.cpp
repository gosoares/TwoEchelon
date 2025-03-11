#include "CheapestInsertionRepair.h"

Solution CheapestInsertionRepair::construct(const Data& data) {
    auto solution = Solution(data.nbSatellites);
    this->repair(solution, data);
    solution.syncStats();
    return solution;
}

void CheapestInsertionRepair::repair(Solution& solution, const Data& data) {
    // repair second echelon routes
    repair(solution.seRoutes, data.seData, data.seData.demands);
    solution.syncSatelliteDemands();

    // Create back-and-forth full-truckload routes for each satellite that has demand bigger than vehicle capacity
    std::vector<int> demands = solution.satelliteDemands;
    const auto& feData = data.feData;
    for (auto satellite : data.satellites) {
        while (demands[satellite] > feData.vehicleCapacity) {
            solution.feRoutes.emplace_back(0, std::vector<FeVertex>{FeVertex(satellite, feData.vehicleCapacity)});
            demands[satellite] -= feData.vehicleCapacity;
        }
    }

    // repair first echelon routes
    repair(solution.feRoutes, data.feData, demands);
}

std::vector<FeVertex> CheapestInsertionRepair::getUnvisitedVertices(
    const std::vector<Route<FeVertex>>& routes, const EchelonData& data, const std::vector<int>& demands
) const {
    // Create visited flags array initialized to false
    std::vector<bool> visited(data.destinations.back() + 1, false);

    // Mark all vertices in routes as visited
    for (const auto& route : routes) {
        for (const auto vertex : route.vertices) {
            visited[vertex.id] = true;
        }
    }

    // Build result vector with unvisited destinations
    std::vector<FeVertex> unvisited;
    for (const int vertex : data.destinations) {
        if (!visited[vertex]) {
            unvisited.push_back(FeVertex(vertex, demands[vertex]));
        }
    }
    return unvisited;
}

std::vector<int> CheapestInsertionRepair::
    getUnvisitedVertices(const std::vector<Route<int>>& routes, const EchelonData& data, const std::vector<int>&)
        const {
    // Create visited flags array initialized to false
    std::vector<bool> visited(data.destinations.back() + 1, false);

    // Mark all vertices in routes as visited
    for (const auto& route : routes) {
        for (const auto vertex : route.vertices) {
            visited[vertex] = true;
        }
    }

    // Build result vector with unvisited destinations
    std::vector<int> unvisited;
    for (const int vertex : data.destinations) {
        if (!visited[vertex]) {
            unvisited.push_back(vertex);
        }
    }

    return unvisited;
}
