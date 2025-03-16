#include "Validators.h"

bool Validators::validateSolution(const Solution& solution, const Data& data) {
    // Validate individual routes
    for (const auto& route : solution.fe) {
        validateRoute(route, data.feData);
    }
    for (const auto& route : solution.se) {
        validateRoute(route, data.seData);
    }

    // Validate satellite demands match the sum of delivered demands
    std::vector<int> calculatedSatelliteDemands(data.nbSatellites + 1, 0);
    for (const auto& route : solution.se) {
        calculatedSatelliteDemands[route.source] += route.load;
    }
    for (int i = 1; i <= data.nbSatellites; i++) {
        if (solution.satelliteDemands[i] != calculatedSatelliteDemands[i]) {
            auto msg = std::format(
                "Invalid satellite {} demand: stored demand is {} but calculated demand is {}",
                i,
                solution.satelliteDemands[i],
                calculatedSatelliteDemands[i]
            );
            SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
            throw std::runtime_error(msg);
        }
    }

    // Validate solution costViol matches sum of route costViols
    CostViol calculatedCostViol = CostViol::zero();
    for (const auto& route : solution.fe) {
        calculatedCostViol += route.costViol;
    }
    for (const auto& route : solution.se) {
        calculatedCostViol += route.costViol;
    }
    if (calculatedCostViol != solution.costViol) {
        auto msg = std::format(
            "Invalid solution cost/violation: stored (cost={}, viol={}) but calculated (cost={}, viol={})",
            solution.costViol.cost,
            solution.costViol.violation,
            calculatedCostViol.cost,
            calculatedCostViol.violation
        );
        SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
        throw std::runtime_error(msg);
    }

    // Check that all customers are visited exactly once
    std::vector<int> customerVisits(data.customers.back() + 1, 0);
    for (const auto& route : solution.se) {
        for (int customer : route) {
            customerVisits[customer]++;
            if (customerVisits[customer] > 1) {
                auto msg = std::format("Customer {} is visited {} times", customer, customerVisits[customer]);
                SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
                throw std::runtime_error(msg);
            }
        }
    }
    for (int customer : data.customers) {
        if (customerVisits[customer] != 1) {
            auto msg = std::format(
                "Customer {} is not visited or visited more than once: {} times", customer, customerVisits[customer]
            );
            SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
            throw std::runtime_error(msg);
        }
    }

    // Check satellite vehicle limits
    for (int satellite : data.satellites) {
        int routeCount = solution.satelliteRouteCount(satellite);
        if (routeCount > data.seData.maxVehiclesPerSource) {
            auto msg = std::format(
                "Satellite {} has {} routes but maximum allowed is {}",
                satellite,
                routeCount,
                data.seData.maxVehiclesPerSource
            );
            SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
            throw std::runtime_error(msg);
        }
    }

    // Check echelon vehicle limits
    if (solution.fe.size() > data.feData.nbVehicles) {
        auto msg = std::format(
            "First echelon has {} routes but maximum allowed is {}", solution.fe.size(), data.feData.nbVehicles
        );
        SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
        throw std::runtime_error(msg);
    }
    if (solution.se.size() > data.seData.nbVehicles) {
        auto msg = std::format(
            "Second echelon has {} routes but maximum allowed is {}", solution.se.size(), data.seData.nbVehicles
        );
        SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
        throw std::runtime_error(msg);
    }

    // Check that all satellite demands are served by first echelon routes
    std::vector<int> satelliteSupply(data.satellites.back() + 1, 0);
    for (const auto& route : solution.fe) {
        for (const auto& vertex : route) {
            satelliteSupply[vertex.id] += vertex.demand;
        }
    }
    for (int satellite : data.satellites) {
        if (satelliteSupply[satellite] != solution.satelliteDemands[satellite]) {
            const auto msg = std::format(
                "Satellite {} demand is {} but {} is served",
                satellite,
                solution.satelliteDemands[satellite],
                satelliteSupply[satellite]
            );
            SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
            throw std::runtime_error(msg);
        }
    }

    return true;
}
