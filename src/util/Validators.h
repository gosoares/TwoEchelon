#pragma once

#include <numeric>
#include <vector>

#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "util/Logger.h"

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

    static bool throwValidationError(const std::string& msg, const Solution& solution) {
        SPDLOG_LOGGER_ERROR(Logger::algo(), "Validation error: {} ; Solution:\n{}", msg, solution);
        throw std::runtime_error(msg);
    }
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
        const auto msg = "Invalid route cost: stored cost is " + std::to_string(route.costViol.cost) +
                         " but calculated cost is " + std::to_string(calculatedCost);
        SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
        throw std::runtime_error(msg);
    }

    if (route.load() != calculatedLoad) {
        const auto msg = "Invalid route load: stored load is " + std::to_string(route.load()) +
                         " but calculated load is " + std::to_string(calculatedLoad);
        SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
        throw std::runtime_error(msg);
    }

    if (route.costViol.violation != calculatedViol) {
        const auto msg = "Invalid route violation: stored violation is " + std::to_string(route.costViol.violation) +
                         " but calculated violation is " + std::to_string(calculatedViol);
        SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
        throw std::runtime_error(msg);
    }

    return true;
}
