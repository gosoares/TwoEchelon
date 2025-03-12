#ifndef CHEAPEST_INSERTION_REPAIR_H
#define CHEAPEST_INSERTION_REPAIR_H
#pragma once

#include <algorithm>  // for std::max and std::min

#include "data/CostViol.h"
#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "util/RNG.h"

/**
 * @brief Heuristic to construct and repair solutions using a cheapest insertion strategy.
 *
 * For each unassigned vertex, this class iteratively finds the cheapest feasible insertion
 * position across all available routes, or creates a new route if beneficial. The cost
 * considers both the increase in route distance and capacity violations.
 */
struct CheapestInsertionRepair {
    CheapestInsertionRepair(RNG& rng)
        : rng(rng) {};

    /**
     * @brief Constructs a new solution from scratch using cheapest insertion.
     */
    Solution construct(const Data& data);

    /**
     * @brief Repairs an existing solution by inserting unassigned vertices.
     * First repairs second echelon routes, then creates full-truckload routes for
     * satellites with excess demand, and finally repairs first echelon routes.
     */
    void repair(Solution& solution, const Data& data);

    /**
     * @brief Repairs the first echelon routes by first creating full-truckload routes for
     * satellites with excess demand, them calling the general repair method.
     * @param sol Solution to be repaired
     * @param data Data specific to the echelon
     */
    void repairFirstEchelon(Solution& solution, const Data& data);

    /**
     * @brief Repairs a set of routes by inserting unassigned vertices.
     * @tparam V Type of vertex (int for second echelon, FeVertex for first echelon)
     * @param routes Routes to be repaired
     * @param data Data specific to the echelon
     * @param demands Demand for each vertex
     */
    template <typename V>
    void repair(EchelonSolution<V>& sol, const EchelonData& data, const std::vector<int>& demands);

    /**
     * @brief Inserts a vertex in the cheapest feasible position among all routes.
     * Creates a new route if it's cheaper and vehicle limits allow.
     * @tparam V Type of vertex (int for second echelon, FeVertex for first echelon)
     */
    template <typename V>
    void cheapestInsertion(EchelonSolution<V>& sol, const EchelonData& data, V vertex) const;

   private:
    RNG& rng;

    /**
     * @brief Calculates the cost of inserting a vertex at a specific position in a route.
     * @tparam V Type of vertex (int for second echelon, FeVertex for first echelon)
     * @param route The route to calculate insertion cost for
     * @param data The echelon-specific data
     * @param vertex The vertex to be inserted
     * @param position The position to insert at
     * @return The change in total distance when inserting the vertex
     */
    template <typename V>
    inline double getInsertionCost(const Route<V>& route, const EchelonData& data, V vertex, int position) const;

    /**
     * @brief getUnvisitedVertices: Get the vertices from all destinations in `data` that is not visited by any route in
     * `routes`. Two implementations are provided, one for each echelon.
     * */
    std::vector<FeVertex> getUnvisitedVertices(
        const std::vector<Route<FeVertex>>& routes, const EchelonData& data, const std::vector<int>& demands
    ) const;
    std::vector<int> getUnvisitedVertices(
        const std::vector<Route<int>>& routes, const EchelonData& data, const std::vector<int>& demands
    ) const;
};

template <typename V>
void CheapestInsertionRepair::repair(
    EchelonSolution<V>& sol, const EchelonData& data, const std::vector<int>& demands
) {
    std::vector<V> unvisited = getUnvisitedVertices(sol.routes, data, demands);
    rng.shuffle(unvisited.begin(), unvisited.end());

    for (const auto vertex : unvisited) {
        cheapestInsertion(sol, data, vertex);
    }
}

template <typename V>
void CheapestInsertionRepair::cheapestInsertion(EchelonSolution<V>& sol, const EchelonData& data, V vertex) const {
    auto cheapestCostViol = CostViol::infinite();
    Route<V>* insertionRoute = nullptr;  // route to insert the vertex, if nullptr, new route
    int insertionPos = -1;
    int insertionSource = -1;  // if new route, source to use

    for (auto& route : sol) {
        // compute the violation added to the route if the vertex is inserted
        int addedViol = std::max<int>(
            0, std::min<int>(route.load, data.vehicleCapacity) + data.getDeliveredDemand(vertex) - data.vehicleCapacity
        );

        for (size_t pos = 0; pos <= route.vertices.size(); ++pos) {
            auto insertionCostViol = CostViol(getInsertionCost(route, data, vertex, pos), addedViol);
            if (insertionCostViol < cheapestCostViol) {
                cheapestCostViol = insertionCostViol;
                insertionRoute = &route;
                insertionPos = pos;
            }
        }
    }

    // if theres available vehicles, check the cost of inserting the vertex in a new route
    if (sol.size() < data.nbVehicles) {
        for (auto source : data.sources) {
            // check if the source has available vehicles
            if (sol.nbFromSource(source) >= data.maxVehiclesPerSource) continue;

            double cost = data.distance(source, vertex) + data.distance(vertex, source);
            int viol = std::max<int>(0, data.getDeliveredDemand(vertex) - data.vehicleCapacity);
            CostViol newRouteCostViol(cost, viol);

            if (newRouteCostViol < cheapestCostViol) {
                cheapestCostViol = newRouteCostViol;
                insertionRoute = nullptr;
                insertionPos = 0;
                insertionSource = source;
            }
        }
    }
    // insert the vertex in the best position
    if (insertionRoute) {
        insertionRoute->vertices.insert(insertionRoute->vertices.begin() + insertionPos, vertex);
        insertionRoute->costViol += cheapestCostViol;
        insertionRoute->load += data.getDeliveredDemand(vertex);
    } else {
        sol.emplace_back(insertionSource, std::vector<V>{vertex});
        sol.back().costViol = cheapestCostViol;
        sol.back().load = data.getDeliveredDemand(vertex);
    }
}

template <typename V>
inline double CheapestInsertionRepair::getInsertionCost(
    const Route<V>& route, const EchelonData& data, V vertex, int position
) const {
    int prev = route.getPrevId(position);
    int next = route.getNextId(position - 1);
    return data.distance(prev, vertex) + data.distance(vertex, next) - data.distance(prev, next);
}

#endif  // CHEAPEST_INSERTION_REPAIR_H
