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
    const auto& feData = data.fe;

    long long total = 0;
    for (const int satellite : data.satellites) total += solution.satelliteDemands[satellite];

    // Fleet too small for the total demand: greedy insertion minimises the violation
    if (total > static_cast<long long>(feData.vehicleCapacity) * feData.nbVehicles) {
        std::vector<int> demands = solution.satelliteDemands;
        for (const int satellite : data.satellites) {
            // back-and-forth full truckloads for demands above the vehicle capacity
            while (demands[satellite] > feData.vehicleCapacity) {
                solution.fe.newRoute(0, std::vector<FeVertex>{FeVertex{satellite, feData.vehicleCapacity}});
                solution.fe.back().syncStats(feData);
                demands[satellite] -= feData.vehicleCapacity;
            }
        }
        repair(solution.fe, feData, context, demands);
        return;
    }

    for (const auto& stops : firstEchelonSplit.solve(feData, solution.satelliteDemands)) {
        solution.fe.newRoute(0, std::vector<FeVertex>(stops));
        solution.fe.back().syncStats(feData);
    }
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
