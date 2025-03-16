#pragma once

#include <algorithm>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/IntraNeighborhood.h"

template <std::size_t B = 1>
struct NewRouteReinsertionNeigh : public IntraNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r_index) {
        if (sol.size() >= data.nbVehicles) return false;  // No more vehicles available

        auto availableSatellites =
            data.sources | std::views::filter([&](int s) { return sol.nbFromSource(s) < data.maxVehiclesPerSource; });

        for (size_t pos = 0; pos + B <= sol[r_index].size(); pos++) {
            for (int sat : availableSatellites) {
                if (this->evaluate(data, sol[r_index], pos, sat)) {
                    this->apply(data, sol, r_index, pos, sat);
                    return true;
                }
            }
        }
        return false;
    }

    template <typename V>
    inline bool evaluate(const EchelonData& data, Route<V>& route, int pos, int satellite) {
        const auto bPrev = route.getPrevId(pos);          // Vertex before block
        const auto bNext = route.getNextId(pos + B - 1);  // Vertex after block
        const auto bFirst = route[pos];                   // First vertex in block
        const auto bLast = route[pos + B - 1];            // Last vertex in block

        const auto oldDist = data.distance(bPrev, bFirst) + data.distance(bLast, bNext);
        const auto newDist =
            data.distance(satellite, bFirst) + data.distance(bLast, satellite) + data.distance(bPrev, bNext);
        const auto deltaCost = newDist - oldDist;

        const auto newRouteLoad = [&]<size_t... I>(std::index_sequence<I...>) {
            return (... + data.getDeliveredDemand(route[pos + I]));
        }(std::make_index_sequence<B>{});

        const auto newRouteViol = std::max<int>(0, newRouteLoad - data.vehicleCapacity);
        const auto sourceRouteViol = std::max<int>(0, route.load - newRouteLoad - data.vehicleCapacity);

        const auto newCostViol = CostViol(route.costViol.cost + deltaCost, newRouteViol + sourceRouteViol);
        return newCostViol < route.costViol;
    }

    template <typename V>
    inline void apply(const EchelonData& data, EchelonSolution<V>& sol, size_t r_index, size_t pos, int satellite) {
        const auto first = sol[r_index].begin() + pos;
        const auto last = sol[r_index].begin() + pos + B;

        // Insert block into new route
        auto& newRoute = sol.newRoute(satellite);
        newRoute.insert(newRoute.begin(), first, last);
        sol[r_index].erase(first, last);

        // Update route statistics
        newRoute.syncStats(data);
        if (sol[r_index].empty()) {
            sol.erase(sol.begin() + r_index);
        } else {
            sol[r_index].syncStats(data);
        }
    }

    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r_index) override {
        return explore<int>(data, sol, r_index);
    }
    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r_index) override {
        return explore<FeVertex>(data, sol, r_index);
    };
};
