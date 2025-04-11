#ifndef SOLUTION_H
#define SOLUTION_H

#include <ranges>
#include <vector>

#include "data/Route.h"
#include "data/Vertex.h"

/**
 * @brief Generic solution representation for a single echelon in the 2ECVRP
 *
 * Contains routes starting from source vertices (depot or satellites) to target vertices.
 * Used to represent both first echelon (depot to satellites) and second echelon
 * (satellites to customers) solutions.
 *
 * @tparam V The vertex type stored in routes (FeVertex for first echelon, int for second)
 */
template <typename V>
struct EchelonSolution : private std::vector<Route<V>> {
    using Base = std::vector<Route<V>>;

    explicit EchelonSolution(std::vector<Route<V>>&& routes = {})
        : Base(std::move(routes)) {}

    /** @brief Create and return a new Route */
    Route<V>& newRoute(int source, std::vector<V>&& vertices = {}) {
        this->emplace_back(source, std::move(vertices));
        return this->back();
    }
    void removeRoute(int routeIndex) { this->erase(this->begin() + routeIndex); }

    void cleanEmptyRoutes() {
        for (int i = this->size() - 1; i >= 0; --i) {
            if (this->at(i).empty()) {
                this->removeRoute(i);
            }
        }
    }

    /** @brief Get the number of routes from a given source */
    int nbFromSource(int source) const {
        return std::ranges::count_if(*this, [source](const Route<V>& r) { return r.source == source; });
    }

    void clear() { Base::clear(); }

    // Make selected vector operations public
    using Base::back;
    using Base::begin;
    using Base::empty;
    using Base::end;
    using Base::size;
    using Base::operator[];
};

/**
 * @brief Solution representation for the Two-Echelon Vehicle Routing Problem
 *
 * Contains vectors of routes for both echelons:
 * - First echelon routes (feRoutes): depot to satellites using FeRoute
 * - Second echelon routes (seRoutes): satellites to customers using SeRoute
 */
struct Solution {
    EchelonSolution<FeVertex> fe;  ///< First echelon routes (depot to satellites)
    EchelonSolution<int> se;       ///< Second echelon routes (satellites to customers)

    // Computed values
    std::vector<int> satelliteDemands;  ///< Total demand of each satellite (sum of customer demands assigned to it)
    CostViol costViol;                  ///< Cost and violation of the solution

    Solution(int nbSatellites)
        : fe()
        , se()
        , satelliteDemands(nbSatellites + 1, 0)
        , costViol(CostViol::zero()) {}

    /** @brief Check if the solution is feasible */
    bool isFeasible() const { return costViol.isFeasible(); }

    /** @brief Counts how many routes in `routes` depart from `source` */
    int satelliteRouteCount(int satellite) const { return this->se.nbFromSource(satellite); }

    /** @brief Synchronized computed data with the routes data, it considers that routes are already synchronized */
    void syncStats() {
        this->syncSatelliteDemands();
        this->syncCostViol();
    }

    /** @brief Synchronize `this->satelliteDemands` with the current routes  */
    void syncSatelliteDemands() {
        std::ranges::fill(this->satelliteDemands, 0);
        for (const auto& route : this->se) {
            this->satelliteDemands[route.source] += route.load();
        }
    }

    /** @brief Synchronize `this->costViol` with the current routes */
    void syncCostViol() {
        this->costViol = CostViol::zero();
        for (const auto& route : this->fe) {
            this->costViol += route.costViol;
        }
        for (const auto& route : this->se) {
            this->costViol += route.costViol;
        }
    }
};

#endif  // SOLUTION_H
