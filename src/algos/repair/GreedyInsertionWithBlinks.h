#pragma once

#include "algos/repair/IRepairAlgo.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/RNG.h"

struct GreedyInsertionWithBlinks : public IRepairAlgo {
    RNG& rng;  ///< Random number generator
    const double blinkProb;

    GreedyInsertionWithBlinks(RNG& rng, double blinkProb)
        : blinkProb(blinkProb)
        , rng(rng) {}

    template <typename V>
    void repair(
        EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, const std::vector<int>& demands
    );

    template <typename V>
    void doInsertion(EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, V vertex);

    template <typename V>
    void sortVertices(
        const EchelonData& data, const SearchContext& context, std::vector<V> vertices, std::vector<int> demands
    );

    // Override methods to match the new IRepairAlgo interface
    void repair(
        EchelonSolution<FeVertex>& sol,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) override {
        return repair<FeVertex>(sol, data, context, demands);
    }
    void repair(
        EchelonSolution<int>& sol,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) override {
        return repair<int>(sol, data, context, demands);
    }
};

template <typename V>
void GreedyInsertionWithBlinks::repair(
    EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, const std::vector<int>& demands
) {
    // Get vertices to insert based on remaining demands
    std::vector<V> unvisited = getMissingVertices(sol, data, demands);
    sortVertices(data, context, unvisited, demands);

    rng.shuffle(unvisited.begin(), unvisited.end());

    for (const auto vertex : unvisited) {
        doInsertion(sol, data, context, vertex);
    }
}

template <typename V>
void GreedyInsertionWithBlinks::doInsertion(
    EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, V vertex
) {
    auto cheapestInsertionCost = CostViol::infinite();
    Route<V>* insertionRoute = nullptr;  // route to insert the vertex, if nullptr, new route
    int insertionPos = -1;
    int insertionSource = -1;  // if new route, source to use

    for (auto& route : sol) {
        // compute the violation added to the route if the vertex is inserted
        int addedViol = std::max<int>(
            0,
            std::min<int>(route.load(), data.vehicleCapacity) + data.getDeliveredDemand(vertex) - data.vehicleCapacity
        );

        for (size_t pos = 0; pos <= route.size(); ++pos) {
            if (rng.draw(this->blinkProb)) continue;
            auto insertionCostViol = CostViol(getInsertionCost(route, data, vertex, pos), addedViol);
            if (insertionCostViol < cheapestInsertionCost) {
                cheapestInsertionCost = insertionCostViol;
                insertionRoute = &route;
                insertionPos = pos;
            }
        }
    }

    // if theres available vehicles, check the cost of inserting the vertex in a new route
    if (sol.size() < data.nbVehicles) {
        // Iterate over sources available in the current context for this echelon
        for (int source : context.getAvailableSources<V>()) {
            // No need to check isSourceAvailable here, as getAvailableSources handles it.
            // check if the source has available vehicles
            if (sol.nbFromSource(source) >= data.maxVehiclesPerSource) continue;

            double cost = data.distance(source, vertex) + data.distance(vertex, source);
            int viol = std::max<int>(0, data.getDeliveredDemand(vertex) - data.vehicleCapacity);
            CostViol newRouteCostViol(cost, viol);

            if (newRouteCostViol < cheapestInsertionCost) {
                cheapestInsertionCost = newRouteCostViol;
                insertionRoute = nullptr;
                insertionPos = 0;
                insertionSource = source;
            }
        }
    }

    // insert the vertex in the best position
    if (insertionRoute) {
        insertionRoute->insert(insertionRoute->begin() + insertionPos, vertex);
        insertionRoute->syncStats(data);
    } else {
        sol.newRoute(insertionSource, std::vector<V>{vertex});
        sol.back().syncStats(data);
    }
}

template <typename V>
void GreedyInsertionWithBlinks::sortVertices(
    const EchelonData& data, const SearchContext& context, std::vector<V> vertices, std::vector<int> demands
) {
    std::vector<double> weights({4, 4, 2, 1});
    int strategy = rng.getWeightedIndex(weights);

    if (strategy == 0) {  // Sort at random
        rng.shuffle(vertices.begin(), vertices.end());
        return;
    }

    if (strategy == 1) {  // Sort by demand
        std::sort(vertices.begin(), vertices.end(), [&](V a, V b) {
            return demands[VertexTraits<V>::id(a)] > demands[VertexTraits<V>::id(b)];
        });
        return;
    }

    // calculate the distance between each vertex and the closest source
    std::vector<double> distances(data.destinations.back() + 1, std::numeric_limits<double>::max());
    for (size_t i = 0; i < vertices.size(); ++i) {
        for (int source : context.getAvailableSources<V>()) {
            distances[i] = std::min(distances[i], data.distance(source, vertices[i]));
        }
    }

    if (strategy == 2) {  // Sort by Furthest distance to source
        std::sort(vertices.begin(), vertices.end(), [&](V a, V b) {
            return distances[VertexTraits<V>::id(a)] > distances[VertexTraits<V>::id(b)];
        });
        return;
    }

    if (strategy == 3) {  // Sort by Closest distance to source
        std::sort(vertices.begin(), vertices.end(), [&](V a, V b) {
            return distances[VertexTraits<V>::id(a)] < distances[VertexTraits<V>::id(b)];
        });
        return;
    }
}
