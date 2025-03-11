#ifndef SOLUTION_H
#define SOLUTION_H

#include <ranges>
#include <vector>

#include "data/FeVertex.h"
#include "data/Route.h"

/**
 * @brief Solution representation for the Two-Echelon Vehicle Routing Problem
 *
 * Contains vectors of routes for both echelons:
 * - First echelon routes (feRoutes): depot to satellites using FeRoute
 * - Second echelon routes (seRoutes): satellites to customers using SeRoute
 */
struct Solution {
    std::vector<FeRoute> feRoutes;  ///< First echelon routes (depot to satellites)
    std::vector<SeRoute> seRoutes;  ///< Second echelon routes (satellites to customers)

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
    FeRoute& newFeRoute() {
        this->feRoutes.emplace_back(0);
        return this->feRoutes.back();
    }

    /** @brief Create and return a new Second Echelon Route */
    SeRoute& newSeRoute(int source) {
        this->seRoutes.emplace_back(source);
        return this->seRoutes.back();
    }

    /** @brief Counts how many routes in `routes` depart from `source` */
    int satelliteRouteCount(int satellite) const {
        return std::ranges::count_if(this->seRoutes, [satellite](const auto& route) {
            return route.source == satellite;
        });
    }

    /** @brief Synchronized computed data with the routes data, it considers that routes are already synchronized */
    void syncStats() {
        this->syncSatelliteDemands();
        this->syncCostViol();
    }

    /** @brief Synchronize `this->satelliteDemands` with the current routes  */
    void syncSatelliteDemands() {
        std::ranges::fill(this->satelliteDemands, 0);
        for (const auto& route : this->seRoutes) {
            this->satelliteDemands[route.source] += route.load;
        }
    }

    /** @brief Synchronize `this->costViol` with the current routes */
    void syncCostViol() {
        this->costViol = CostViol::zero();
        for (const auto& route : this->feRoutes) {
            this->costViol += route.costViol;
        }
        for (const auto& route : this->seRoutes) {
            this->costViol += route.costViol;
        }
    }
};

#endif  // SOLUTION_H
