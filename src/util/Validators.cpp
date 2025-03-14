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
            throw std::runtime_error(
                "Invalid satellite " + std::to_string(i) + " demand: stored demand is " +
                std::to_string(solution.satelliteDemands[i]) + " but calculated demand is " +
                std::to_string(calculatedSatelliteDemands[i])
            );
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
        throw std::runtime_error(
            "Invalid solution cost/violation: stored (cost=" + std::to_string(solution.costViol.cost) +
            ", viol=" + std::to_string(solution.costViol.violation) + ") but calculated (cost=" +
            std::to_string(calculatedCostViol.cost) + ", viol=" + std::to_string(calculatedCostViol.violation) + ")"
        );
    }

    // Check that all customers are visited exactly once
    std::vector<int> customerVisits(data.customers.back() + 1, 0);
    for (const auto& route : solution.se) {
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
    if (solution.fe.size() > data.feData.nbVehicles) {
        throw std::runtime_error(
            "First echelon has " + std::to_string(solution.fe.size()) + " routes but maximum allowed is " +
            std::to_string(data.feData.nbVehicles)
        );
    }
    if (solution.se.size() > data.seData.nbVehicles) {
        throw std::runtime_error(
            "Second echelon has " + std::to_string(solution.se.size()) + " routes but maximum allowed is " +
            std::to_string(data.seData.nbVehicles)
        );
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
            throw std::runtime_error(
                "Satellite " + std::to_string(satellite) + " demand is " +
                std::to_string(solution.satelliteDemands[satellite]) + " but " +
                std::to_string(satelliteSupply[satellite]) + " is served"
            );
        }
    }

    return true;
}
