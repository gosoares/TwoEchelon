#include "IRepairAlgo.h"

#include "util/Validators.h"

Solution IRepairAlgo::construct(const Data& data, const SearchContext& context) {
    auto solution = Solution(data.nbSatellites);
    this->completeRepair(solution, data, context);
    solution.syncStats();
#ifdef VALIDATE_SOLUTIONS
    Validators::validateSolution(solution, data);
#endif
    return solution;
}

void IRepairAlgo::completeRepair(Solution& solution, const Data& data, const SearchContext& context) {
    // repair second echelon routes
    repair(solution.se, data.se, context, data.se.demands);
    solution.syncSatelliteDemands();

    // repair first echelon routes
    reconstructFirstEchelon(solution, data, context);
}

void IRepairAlgo::reconstructFirstEchelon(Solution& solution, const Data& data, const SearchContext& context) {
    solution.syncSatelliteDemands();
    solution.fe.clear();
    // Create back-and-forth full-truckload routes for each satellite that has demand bigger than vehicle capacity
    std::vector<int> demands = solution.satelliteDemands;
    const auto& feData = data.fe;
    for (auto satellite : data.satellites) {
        while (demands[satellite] > feData.vehicleCapacity) {
            solution.fe.newRoute(0, std::vector<FeVertex>{FeVertex(satellite, feData.vehicleCapacity)});
            solution.fe.back().syncStats(data.fe);
            demands[satellite] -= feData.vehicleCapacity;
        }
    }

    // repair first echelon routes with remaining demand
    // Pass the calculated remaining demands and a default context
    repair(solution.fe, data.fe, context, demands);
}

std::vector<FeVertex> IRepairAlgo::getMissingVertices(
    const EchelonSolution<FeVertex>&, const EchelonData& data, const std::vector<int>& demands
) const {
    // In the first echelon, the unvisited vertices are the destinations that still have demand to be delivered
    std::vector<FeVertex> unvisited;
    for (const int vertex : data.destinations) {
        if (demands[vertex] > 0) {
            unvisited.push_back(FeVertex(vertex, demands[vertex]));
        }
    }
    return unvisited;
}

std::vector<int> IRepairAlgo::getMissingVertices(
    const EchelonSolution<int>& solution, const EchelonData& data, const std::vector<int>&
) const {
    // Create visited flags array initialized to false
    std::vector<bool> visited(data.destinations.back() + 1, false);

    // Mark all vertices in routes as visited
    for (const auto& route : solution) {
        for (const auto vertex : route) {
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
