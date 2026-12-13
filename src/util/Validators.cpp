#include "Validators.h"

/**
 * Consistency checks of a complete solution. Each check guards an invariant that the search relies on: the
 * stored (incrementally maintained) statistics must match values recomputed from scratch, and the solution must
 * respect the structural constraints of the problem. Violating capacity is NOT an error here (it is penalized
 * through the violation component of CostViol); everything else is. Throws std::runtime_error on failure.
 */
bool Validators::validateSolution(const Solution& solution, const Data& data) {
    // Validate individual routes (stored cost/load/violation vs recomputed values, see validateRoute)
    try {
        for (const auto& route : solution.fe) {
            validateRoute(route, data.fe);
        }
        for (const auto& route : solution.se) {
            validateRoute(route, data.se);
        }
    } catch (const std::exception& e) {
        auto msg = fmt::format("Route validation failed: {}", e.what());
        Validators::throwValidationError(msg, solution);
    }

    // The demand stored for each satellite must equal the load of the second-echelon routes leaving it
    std::vector<int> calculatedSatelliteDemands(data.nbSatellites + 1, 0);
    for (const auto& route : solution.se) {
        calculatedSatelliteDemands[route.source] += route.load();
    }
    for (int i = 1; i <= data.nbSatellites; i++) {
        if (solution.satelliteDemands[i] != calculatedSatelliteDemands[i]) {
            auto msg = fmt::format(
                "Invalid satellite {} demand: stored demand is {} but calculated demand is {}",
                i,
                solution.satelliteDemands[i],
                calculatedSatelliteDemands[i]
            );
            Validators::throwValidationError(msg, solution);
        }
    }

    // The solution's CostViol must equal the sum of the CostViol of all routes of both echelons
    CostViol calculatedCostViol = CostViol::zero();
    for (const auto& route : solution.fe) {
        calculatedCostViol += route.costViol;
    }
    for (const auto& route : solution.se) {
        calculatedCostViol += route.costViol;
    }
    if (calculatedCostViol != solution.costViol) {
        auto msg = fmt::format(
            "Invalid solution cost/violation: stored (cost={}, viol={}) but calculated (cost={}, viol={})",
            solution.costViol.cost,
            solution.costViol.violation,
            calculatedCostViol.cost,
            calculatedCostViol.violation
        );
        Validators::throwValidationError(msg, solution);
    }

    // Check that all customers are visited exactly once (first pass catches repeats early, second catches omissions)
    std::vector<int> customerVisits(data.customers.back() + 1, 0);
    for (const auto& route : solution.se) {
        for (int customer : route) {
            customerVisits[customer]++;
            if (customerVisits[customer] > 1) {
                auto msg = fmt::format("Customer {} is visited {} times", customer, customerVisits[customer]);
                Validators::throwValidationError(msg, solution);
            }
        }
    }
    for (int customer : data.customers) {
        if (customerVisits[customer] != 1) {
            auto msg = fmt::format(
                "Customer {} is not visited or visited more than once: {} times", customer, customerVisits[customer]
            );
            Validators::throwValidationError(msg, solution);
        }
    }

    // Check satellite vehicle limits (at most maxVehiclesPerSource second-echelon routes start at each satellite)
    for (int satellite : data.satellites) {
        int routeCount = solution.satelliteRouteCount(satellite);
        if (routeCount > data.se.maxVehiclesPerSource) {
            auto msg = fmt::format(
                "Satellite {} has {} routes but maximum allowed is {}",
                satellite,
                routeCount,
                data.se.maxVehiclesPerSource
            );
            Validators::throwValidationError(msg, solution);
        }
    }

    // Check echelon vehicle limits (number of routes cannot exceed the number of vehicles)
    if (solution.fe.size() > data.fe.nbVehicles) {
        auto msg = fmt::format(
            "First echelon has {} routes but maximum allowed is {}", solution.fe.size(), data.fe.nbVehicles
        );
        Validators::throwValidationError(msg, solution);
    }
    if (solution.se.size() > data.se.nbVehicles) {
        auto msg = fmt::format(
            "Second echelon has {} routes but maximum allowed is {}", solution.se.size(), data.se.nbVehicles
        );
        Validators::throwValidationError(msg, solution);
    }

    // Check that all satellite demands are served by first echelon routes: the quantities delivered to a satellite
    // by the first-echelon vehicles (split deliveries are summed) must equal the demand it must forward
    std::vector<int> satelliteSupply(data.satellites.back() + 1, 0);
    for (const auto& route : solution.fe) {
        for (const auto& vertex : route) {
            satelliteSupply[vertex.id] += vertex.demand;
        }
    }
    for (int satellite : data.satellites) {
        if (satelliteSupply[satellite] != solution.satelliteDemands[satellite]) {
            const auto msg = fmt::format(
                "Satellite {} demand is {} but {} is served",
                satellite,
                solution.satelliteDemands[satellite],
                satelliteSupply[satellite]
            );
            Validators::throwValidationError(msg, solution);
        }
    }

    return true;
}
