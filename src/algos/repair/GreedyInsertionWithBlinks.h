#pragma once

#include <algorithm>
#include <array>
#include <type_traits>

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
    const int delivered = data.getDeliveredDemand(vertex);
    const double capD = static_cast<double>(data.vehicleCapacity);
    constexpr int kMaxSources = 64;
    constexpr double kFillWeight = 0.004;
    constexpr double kBalanceWeight = 0.002;
    constexpr double kSatelliteWeight = 0.01;
    // Route-load and satellite-load statistics in one pass over the routes.
    std::array<double, kMaxSources> sourceLoad{};
    double maxSourceLoad = 0.0;
    double sumLoad = 0.0;
    int nbRoutes = 0;
    for (auto& route : sol) {
        sumLoad += route.load();
        ++nbRoutes;
        if constexpr (std::is_same_v<V, int>) {
            const int s = route.source;
            if (s >= 0 && s < kMaxSources) {
                sourceLoad[s] += route.load();
                maxSourceLoad = std::max(maxSourceLoad, sourceLoad[s]);
            }
        }
    }
    const double meanLoad = nbRoutes > 0 ? sumLoad / nbRoutes : 0.0;
    for (auto& route : sol) {
        const int load = route.load();
        // compute the violation added to the route if the vertex is inserted
        int addedViol = std::max<int>(0, std::min<int>(load, data.vehicleCapacity) + delivered - data.vehicleCapacity);
        // Slack bias: small surcharge on routes that would end up nearly full.
        double fill = capD > 0.0 ? std::min(1.0, (static_cast<double>(load) + delivered) / capD) : 0.0;
        // Balance bias: routes more loaded than the mean route are discouraged.
        double over = meanLoad > 0.0 ? std::max(0.0, (load - meanLoad) / meanLoad) : 0.0;
        double bias = 1.0 + kFillWeight * fill * fill + kBalanceWeight * std::min(over, 2.0);
        // Satellite consolidation bias (second echelon): routes of lightly loaded
        // satellites are discouraged, so that weak satellites tend to empty out.
        if constexpr (std::is_same_v<V, int>) {
            const int s = route.source;
            if (maxSourceLoad > 0.0 && s >= 0 && s < kMaxSources) {
                bias += kSatelliteWeight * (1.0 - sourceLoad[s] / maxSourceLoad);
            }
        }
        for (size_t pos = 0; pos <= route.size(); ++pos) {
            if (rng.draw(this->blinkProb)) continue;
            double c = getInsertionCost(route, data, vertex, pos);
            // multiplicative bias only on positive distance increase
            double biased = c > 0.0 ? c * bias : c;
            auto insertionCostViol = CostViol(biased, addedViol);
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
            // check if the source has available vehicles
            if (sol.nbFromSource(source) >= data.maxVehiclesPerSource) continue;
            double cost = data.distance(source, vertex) + data.distance(vertex, source);
            // Satellite activation surcharge (second echelon): serving from an unused
            // satellite adds a first-echelon stop, estimated from the detour to the
            // nearest satellite already in use.
            if constexpr (std::is_same_v<V, int>) {
                if (sol.nbFromSource(source) == 0) {
                    double nearestUsed = -1.0;
                    for (auto& route : sol) {
                        if (route.size() == 0) continue;
                        const double d = data.distance(source, route.source);
                        if (nearestUsed < 0.0 || d < nearestUsed) nearestUsed = d;
                    }
                    if (nearestUsed > 0.0) cost += nearestUsed;
                }
            }
            int viol = std::max<int>(0, delivered - data.vehicleCapacity);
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
