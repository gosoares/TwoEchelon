#pragma once

#include <spdlog/spdlog.h>

#include <algorithm>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra/IntraNeighborhood.h"
#include "local_search/inter/InterNeighborhood.h"  // INVALID_INDEX
#include "local_search/intra_moves/NewRouteReinsertionMove.h"
#include "util/Logger.h"

template <std::size_t B>
struct NewRouteReinsertionNeigh : public IntraNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    template <typename V>
    inline bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<V>& sol, size_t r_index
    ) const {
        if (sol.size() >= data.nbVehicles) return false;  // No more vehicles available

        auto& route = sol[r_index];

        auto availableSources = context.getAvailableSources<V>() | std::views::filter([&](int s) {
                                    return sol.nbFromSource(s) < data.maxVehiclesPerSource;
                                });

        CostViol bestCost = route.costViol;
        NewRouteReinsertionMove<B> bestMove(INVALID_INDEX, -1);
        NewRouteReinsertionMove<B> move(0, 0);

        for (move.block.pos = 0; move.block.pos + B <= route.size(); move.block.pos++) {
            for (int source : availableSources) {
                move.source = source;  // Set the new source for the move
                auto eval = move.evaluate(data, route);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);  // Store the best move
                }
            }
        }

        if (bestMove.block.pos != INVALID_INDEX) {
            bestMove.apply(data, sol, r_index);
            return true;
        }

        return false;
    }

    bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<int>& sol, size_t r_index
    ) const override {
        return explore<int>(data, context, sol, r_index);
    }
    bool explore(
        const EchelonData& data, const SearchContext& context, EchelonSolution<FeVertex>& sol, size_t r_index
    ) const override {
        return explore<FeVertex>(data, context, sol, r_index);
    };
};
