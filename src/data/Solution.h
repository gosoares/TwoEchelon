#ifndef SOLUTION_H
#define SOLUTION_H

#include <ranges>
#include <vector>

#include "data/FeVertex.h"
#include "data/Route.h"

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
struct EchelonSolution {
    std::vector<Route<V>> routes;  ///< Collection of routes in this echelon

    std::vector<std::pair<int, int>>
        routePairs;  ///< Pairs of route indices (i,j) where i < j, used for route-based local search moves

    EchelonSolution() = default;

    /** @brief Create and return a new Route */
    Route<V>& newRoute(int source) {
        this->routes.emplace_back(source);
        return this->routes.back();
    }

    /** @brief Synchronize `this->routePairs` with the current routes */
    void syncRoutePairs() {
        this->routePairs.clear();
        for (int i = 0; i < this->routes.size(); ++i) {
            for (int j = i + 1; j < this->routes.size(); ++j) {
                this->routePairs.emplace_back(i, j);
            }
        }
    }

    /** @brief Get the number of routes from a given source */
    int nbFromSource(int source) const {
        return std::ranges::count_if(this->routes, [source](const Route<V>& r) { return r.source == source; });
    }

    // Vector-like interface
    size_t size() const { return routes.size(); }
    void push_back(const V& vertex) { routes.push_back(vertex); }
    void push_back(V&& vertex) { routes.push_back(vertex); }
    void emplace_back(int source, std::vector<V>&& vertices = {}) { routes.emplace_back(source, vertices); }
    void pop_back() { routes.pop_back(); }
    bool empty() const { return routes.empty(); }
    void clear() { routes.clear(); }
    auto erase(const std::vector<Route<V>>::iterator& pos) { return routes.erase(pos); }
    auto erase(const std::vector<Route<V>>::iterator& first, const std::vector<Route<V>>::iterator& last) {
        return routes.erase(first, last);
    }
    auto& back() { return routes.back(); }
    const auto& back() const { return routes.back(); }
    auto insert(const std::vector<Route<V>>::iterator& pos, const V& vertex) { return routes.insert(pos, vertex); }
    auto insert(const std::vector<Route<V>>::iterator& pos, V&& vertex) { return routes.insert(pos, vertex); }
    template <typename InputIt>
    auto insert(const std::vector<Route<V>>::iterator& pos, InputIt first, InputIt last) {
        return routes.insert(pos, first, last);
    }
    auto& operator[](size_t index) { return routes[index]; }
    const auto& operator[](size_t index) const { return routes[index]; }
    const auto begin() const { return routes.begin(); }
    const auto end() const { return routes.end(); }
    auto begin() { return routes.begin(); }
    auto end() { return routes.end(); }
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
        this->fe.syncRoutePairs();
        this->se.syncRoutePairs();
    }

    /** @brief Synchronize `this->satelliteDemands` with the current routes  */
    void syncSatelliteDemands() {
        std::ranges::fill(this->satelliteDemands, 0);
        for (const auto& route : this->se.routes) {
            this->satelliteDemands[route.source] += route.load;
        }
    }

    /** @brief Synchronize `this->costViol` with the current routes */
    void syncCostViol() {
        this->costViol = CostViol::zero();
        for (const auto& route : this->fe.routes) {
            this->costViol += route.costViol;
        }
        for (const auto& route : this->se.routes) {
            this->costViol += route.costViol;
        }
    }
};

#endif  // SOLUTION_H
