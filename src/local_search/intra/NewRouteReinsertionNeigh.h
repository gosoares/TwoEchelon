#pragma once

#include <spdlog/spdlog.h>

#include <algorithm>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/IntraNeighborhood.h"
#include "local_search/intra_moves/NewRouteReinsertionMove.h"
#include "util/Logger.h"

template <std::size_t B>
struct NewRouteReinsertionNeigh : public IntraNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r_index) const {
        if (sol.size() >= data.nbVehicles) return false;  // No more vehicles available

        auto& route = sol[r_index];

        auto availableSatellites =
            data.sources | std::views::filter([&](int s) { return sol.nbFromSource(s) < data.maxVehiclesPerSource; });

        CostViol bestCost = route.costViol;
        std::unique_ptr<NewRouteReinsertionMove<B>> bestMove = nullptr;

        for (size_t pos = 0; pos + B <= route.size(); pos++) {
            for (int sat : availableSatellites) {
                auto move = std::make_unique<NewRouteReinsertionMove<B>>(pos, sat);
                auto eval = move->evaluate(data, route);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);  // Store the best move
                }
            }
        }

        if (bestMove != nullptr) {
            bestMove->apply(data, sol, r_index);
            return true;
        }

        return false;
    }

    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r_index) const override {
        return explore<int>(data, sol, r_index);
    }
    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r_index) const override {
        return explore<FeVertex>(data, sol, r_index);
    };
};
