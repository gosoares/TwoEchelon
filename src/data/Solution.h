#ifndef SOLUTION_H
#define SOLUTION_H

#include <memory>
#include <ranges>
#include <vector>

#include "data/FeVertex.h"
#include "data/Route.h"

/**
 * @brief Solution representation for the Two-Echelon Vehicle Routing Problem
 *
 * Contains vectors of smart pointers to routes for both echelons:
 * - First echelon routes (feRoutes): depot to satellites using FeRoute
 * - Second echelon routes (seRoutes): satellites to customers using SeRoute
 */
struct Solution {
    std::vector<std::unique_ptr<FeRoute>> feRoutes;  ///< First echelon routes (depot to satellites)
    std::vector<std::unique_ptr<SeRoute>> seRoutes;  ///< Second echelon routes (satellites to customers)

    // Computed values
    std::vector<int> satelliteDemands;  ///< Total demand of each satellite (sum of customer demands assigned to it)
    CostViol costViol;                  ///< Cost and violation of the solution

    Solution(int nbSatellites)
        : feRoutes()
        , seRoutes()
        , satelliteDemands(nbSatellites + 1, 0)
        , costViol(CostViol::zero()) {}

    /** @brief Check if the solution is feasible */
    bool isFeasible() const { return costViol.isFeasible(); }

    /** @brief Create and return a new First Echelon Route */
    Route<FeVertex>& newFeRoute() {
        feRoutes.push_back(std::make_unique<Route<FeVertex>>(0));
        return *feRoutes.back();
    }

    /** @brief Create and return a new Second Echelon Route */
    Route<int>& newSeRoute(int source) {
        seRoutes.push_back(std::make_unique<Route<int>>(source));
        return *seRoutes.back();
    }

    /** @brief Counts how many routes in `routes` depart from `source` */
    int satelliteRouteCount(int satellite) const {
        return std::ranges::count_if(seRoutes, [satellite](const auto& route) { return route->source == satellite; });
    }

    /** @brief Synchronized computed data with the routes data, it considers that routes are already synchronized */
    void syncStats() {
        this->syncSatelliteDemands();
        this->syncCostViol();
    }

    /** @brief Synchronize `this->satelliteDemands` with the current routes  */
    void syncSatelliteDemands() {
        std::ranges::fill(this->satelliteDemands, 0);
        for (const auto& route : seRoutes) {
            this->satelliteDemands[route->source] += route->load;
        }
    }

    /** @brief Synchronize `this->costViol` with the current routes */
    void syncCostViol() {
        this->costViol = CostViol::zero();
        for (const auto& route : feRoutes) {
            this->costViol += route->costViol;
        }
        for (const auto& route : seRoutes) {
            this->costViol += route->costViol;
        }
    }
};

#endif  // SOLUTION_H
