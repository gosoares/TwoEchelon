#pragma once

#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "util/RNG.h"

struct InterSwapNeigh {
    InterSwapNeigh(RNG& rng)
        : rng(rng) {}

    template <typename V>
    bool explore(EchelonSolution<V>& sol, const EchelonData& data);

    template <typename V>
    bool evaluate(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j);

    template <typename V>
    void apply(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j);

   private:
    RNG& rng;
};

template <typename V>
bool InterSwapNeigh::explore(EchelonSolution<V>& sol, const EchelonData& data) {
    rng.shuffle(sol.routePairs.begin(), sol.routePairs.end());
    for (const auto& [i, j] : sol.routePairs) {
        auto& route1 = sol.routes[i];
        auto& route2 = sol.routes[j];
        // evaluate swap move for each pair of vertices in the route
        for (size_t i = 0; i < route1.size(); i++) {
            for (size_t j = 0; j < route2.size(); j++) {
                if (this->evaluate(data, route1, route2, i, j)) {
                    this->apply(data, route1, route2, i, j);
                    return true;
                }
            }
        }
    }
    return false;
}

template <typename V>
inline bool InterSwapNeigh::evaluate(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j) {
    auto iPrev = route1.getPrevId(i);
    auto iNext = route1.getNextId(i);
    auto jPrev = route2.getPrevId(j);
    auto jNext = route2.getNextId(j);
    auto iVertex = route1[i];
    auto jVertex = route2[j];

    auto deltaCost = data.distance(iPrev, jVertex) + data.distance(jVertex, iNext) - data.distance(iPrev, iVertex) -
                     data.distance(iVertex, iNext) +  // first route
                     data.distance(jPrev, iVertex) + data.distance(iVertex, jNext) - data.distance(jPrev, jVertex) -
                     data.distance(jVertex, jNext);  // second route

    auto r1Viol = std::max(
        0, route1.load - data.getDeliveredDemand(iVertex) + data.getDeliveredDemand(jVertex) - data.vehicleCapacity
    );
    auto r2Viol = std::max(
        0, route2.load - data.getDeliveredDemand(jVertex) + data.getDeliveredDemand(iVertex) - data.vehicleCapacity
    );

    auto newCostViol = CostViol(route1.costViol.cost + route2.costViol.cost + deltaCost, r1Viol + r2Viol);

    return newCostViol < (route1.costViol + route2.costViol);
}

template <typename V>
inline void InterSwapNeigh::apply(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j) {
    // Swap vertices between two routes
    std::swap(route1.vertices[i], route2.vertices[j]);
    route1.syncStats(data);
    route2.syncStats(data);
}
