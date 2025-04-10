#pragma once

#include <unordered_map>
#include <vector>

#include "data/Route.h"
#include "data/Solution.h"

/**
 * @brief Storage for route information in a route pool
 *
 * Stores the essential information about a route including its vertices,
 * load, cost, and the best solution cost that contains this route.
 */
struct PoolRoute {
    int source;
    std::vector<int> vertices;
    int load;
    double routeCost;
    double solutionCost;  // cost of the best solution that contains this route
};

/**
 * @brief Pool for storing and managing routes of an echelon
 *
 * @tparam V The vertex type for routes (FeVertex for first echelon, int for second)
 *
 * Maintains a collection of unique routes indexed by their hash values.
 * When a route is pushed to the pool, it either:
 * - Creates a new entry if the route doesn't exist
 * - Updates the solution cost if the route exists and new cost is better
 */
template <typename V>
struct RoutePool {
    std::unordered_map<size_t, PoolRoute> routes;  // key: hash of the route

    void push(const Route<V>& route, double solutionCost) {
        auto hash = std::hash<Route<V>>{}(route);

        auto it = routes.find(hash);
        if (it == routes.end()) {
            // Insert new route
            std::vector<int> vertices;
            vertices.reserve(route.size());
            for (size_t i = 0; i < route.size(); ++i) {
                vertices.push_back(route.id(i));
            }

            routes[hash] = {route.source, vertices, route.load(), route.costViol.cost, solutionCost};
        } else {
            // Update existing route
            it->second.solutionCost = std::min(it->second.solutionCost, solutionCost);
        }
    }

    void push(const EchelonSolution<V>& solution, double solutionCost) {
        for (const auto& route : solution) {
            push(route, solutionCost);
        }
    }

    std::vector<PoolRoute> getRoutes() const {
        return this->routes | std::ranges::views::values | std::ranges::to<std::vector>();
    }

    std::vector<size_t> getHashes() const {
        return this->routes | std::ranges::views::keys | std::ranges::to<std::vector>();
    }
};

/**
 * @brief Container for both first and second echelon route pools
 *
 * Manages separate pools for first echelon (depot to satellites) and
 * second echelon (satellites to customers) routes. Only feasible solutions
 * are added to the pools.
 */
struct RoutePools {
    RoutePool<FeVertex> fe;  ///< First echelon route pool
    RoutePool<int> se;       ///< Second echelon route pool

    /** @brief Add routes from a solution to both pools if the solution is feasible */
    void push(const Solution& solution) {
        if (!solution.isFeasible()) return;
        fe.push(solution.fe, solution.costViol.cost);
        se.push(solution.se, solution.costViol.cost);
    }
};
