#pragma once

#include <numeric>
#include <vector>

#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"

/**
 * @brief Utility class for validating routes and solutions in the Two-Echelon VRP.
 *
 * Provides static methods to validate routes and complete solutions, ensuring they meet
 * all problem constraints including:
 * - Route costs are correctly calculated
 * - Route loads match actual delivered demands
 * - Vehicle capacity constraints
 * - All customers are visited exactly once
 * - Satellite demands match first echelon deliveries
 * - Vehicle count limits per satellite and echelon
 */
struct Validators {
    /**
     * @brief Validates a route's cost, load, and capacity constraints.
     *
     * @tparam V The vertex type (int for second echelon, FeVertex for first echelon)
     * @param route The route to validate
     * @param data The echelon data containing distances, demands and constraints
     * @return true if route is valid
     * @throws std::runtime_error if any validation fails
     */
    template <typename V>
    static bool validateRoute(const Route<V>& route, const EchelonData& data);

    /**
     * @brief Validates a complete 2E-VRP solution.
     *
     * @param solution The solution to validate
     * @param data The problem instance data
     * @return true if solution is valid
     * @throws std::runtime_error if any validation fails
     */
    static bool validateSolution(const Solution& solution, const Data& data);
};

template <typename V>
bool Validators::validateRoute(const Route<V>& route, const EchelonData& data) {
    if (route.empty()) throw std::runtime_error("Route is empty");

    // Validate cost
    double calculatedCost = data.distance(route.source, route[0]) + data.distance(route.back(), route.source);
    for (int i = 1; i < route.size(); ++i) {
        calculatedCost += data.distance(route[i - 1], route[i]);
    }
    int calculatedLoad = std::accumulate(route.begin(), route.end(), 0, [&data](int sum, V vertex) {
        return sum + data.getDeliveredDemand(vertex);
    });
    int calculatedViol = std::max(0, calculatedLoad - data.vehicleCapacity);

    // Use small epsilon for double comparison
    const double epsilon = 1e-10;
    if (std::abs(route.costViol.cost - calculatedCost) > epsilon) {
        throw std::runtime_error(
            "Invalid route cost: stored cost is " + std::to_string(route.costViol.cost) + " but calculated cost is " +
            std::to_string(calculatedCost)
        );
    }

    if (route.load != calculatedLoad) {
        throw std::runtime_error(
            "Invalid route load: stored load is " + std::to_string(route.load) + " but calculated load is " +
            std::to_string(calculatedLoad)
        );
    }

    if (route.costViol.violation != calculatedViol) {
        throw std::runtime_error(
            "Invalid route violation: stored violation is " + std::to_string(route.costViol.violation) +
            " but calculated violation is " + std::to_string(calculatedViol)
        );
    }

    return true;
}

bool Validators::validateSolution(const Solution& solution, const Data& data) {
    // Validate individual routes
    for (const auto& route : solution.feRoutes) {
        validateRoute(route, data.feData);
    }
    for (const auto& route : solution.seRoutes) {
        validateRoute(route, data.seData);
    }

    // Validate satellite demands match the sum of delivered demands
    std::vector<int> calculatedSatelliteDemands(data.nbSatellites + 1, 0);
    for (const auto& route : solution.seRoutes) {
        calculatedSatelliteDemands[route.source] += route.load;
    }
    for (int i = 1; i <= data.nbSatellites; i++) {
        if (solution.satelliteDemands[i] != calculatedSatelliteDemands[i]) {
            throw std::runtime_error(
                "Invalid satellite " + std::to_string(i) + " demand: stored demand is " +
                std::to_string(solution.satelliteDemands[i]) + " but calculated demand is " +
                std::to_string(calculatedSatelliteDemands[i])
            );
        }
    }

    // Validate solution costViol matches sum of route costViols
    CostViol calculatedCostViol = CostViol::zero();
    for (const auto& route : solution.feRoutes) {
        calculatedCostViol += route.costViol;
    }
    for (const auto& route : solution.seRoutes) {
        calculatedCostViol += route.costViol;
    }
    if (calculatedCostViol != solution.costViol) {
        throw std::runtime_error(
            "Invalid solution cost/violation: stored (cost=" + std::to_string(solution.costViol.cost) +
            ", viol=" + std::to_string(solution.costViol.violation) + ") but calculated (cost=" +
            std::to_string(calculatedCostViol.cost) + ", viol=" + std::to_string(calculatedCostViol.violation) + ")"
        );
    }

    // Check that all customers are visited exactly once
    std::vector<int> customerVisits(data.customers.back() + 1, 0);
    for (const auto& route : solution.seRoutes) {
        for (int customer : route) {
            customerVisits[customer]++;
            if (customerVisits[customer] > 1) {
                throw std::runtime_error("Customer " + std::to_string(customer) + " is visited more than once");
            }
        }
    }
    for (int customer : data.customers) {
        if (customerVisits[customer] != 1) {
            throw std::runtime_error(
                "Customer " + std::to_string(customer) +
                " is not visited or visited more than once: " + std::to_string(customerVisits[customer]) + " times"
            );
        }
    }

    // Check satellite vehicle limits
    for (int satellite : data.satellites) {
        int routeCount = solution.satelliteRouteCount(satellite);
        if (routeCount > data.seData.maxVehiclesPerSource) {
            throw std::runtime_error(
                "Satellite " + std::to_string(satellite) + " has " + std::to_string(routeCount) +
                " routes but maximum allowed is " + std::to_string(data.seData.maxVehiclesPerSource)
            );
        }
    }

    // Check echelon vehicle limits
    if (solution.feRoutes.size() > data.feData.nbVehicles) {
        throw std::runtime_error(
            "First echelon has " + std::to_string(solution.feRoutes.size()) + " routes but maximum allowed is " +
            std::to_string(data.feData.nbVehicles)
        );
    }
    if (solution.seRoutes.size() > data.seData.nbVehicles) {
        throw std::runtime_error(
            "Second echelon has " + std::to_string(solution.seRoutes.size()) + " routes but maximum allowed is " +
            std::to_string(data.seData.nbVehicles)
        );
    }

    // Check that all satellite demands are served by first echelon routes
    std::vector<int> satelliteSupply(data.satellites.back() + 1, 0);
    for (const auto& route : solution.feRoutes) {
        for (const auto& vertex : route) {
            satelliteSupply[vertex.id] += vertex.demand;
        }
    }
    for (int satellite : data.satellites) {
        if (satelliteSupply[satellite] != solution.satelliteDemands[satellite]) {
            throw std::runtime_error(
                "Satellite " + std::to_string(satellite) + " demand is " +
                std::to_string(solution.satelliteDemands[satellite]) + " but " +
                std::to_string(satelliteSupply[satellite]) + " is served"
            );
        }
    }

    return true;
}
