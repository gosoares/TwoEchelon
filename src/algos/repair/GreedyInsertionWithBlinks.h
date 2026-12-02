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
        : rng(rng)
        , blinkProb(blinkProb) {}

    template <typename V>
    void repair(
        EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, const std::vector<int>& demands
    );

    template <typename V>
    void doInsertion(EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, V vertex);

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
    // SISR canonical repair: reinsert removed vertices in random order, each at
    // its cheapest feasible position (with position blinks). No deterministic
    // ordering — random reinsertion order is the diversity motor of the ILS.
    // (Historical note: sortVertices() strategies used to run before the
    // shuffle, making them dead code; removed 2026-12-02 after A/B evidence.)
    std::vector<V> unvisited = getMissingVertices(sol, data, demands);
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

