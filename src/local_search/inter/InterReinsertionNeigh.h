#pragma once

#include <algorithm>
#include <numeric>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "local_search/inter_moves/InterReinsertionMove.h"

/**
 * @brief Inter-route block reinsertion neighborhood for the 2EVRP
 *
 * This neighborhood evaluates moving a block of consecutive vertices from one route
 * to another route at all possible insertion positions. The implementation uses
 * compile-time optimizations:
 *
 * - Template parameter B: Defines block size known at compile time
 * - Insertion positions use edge-based indexing (inserting at position P means inserting
 *   between vertices P-1 and P)
 * - Efficient block moves using erase/insert operations
 * - Compile-time unrolled loops for load updates
 */
template <std::size_t B = 1>
struct InterReinsertionNeigh : public InterNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    InterReinsertionNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * Systematically evaluates moving blocks between pairs of routes:
     * For each route pair (r1,r2):
     *   For each block position i in r1:
     *     For each insertion position j in r2:
     *       Evaluate and apply if improving
     *
     * Routes are processed in random order to diversify the search.
     *
     * @param sol Current solution
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &route1 = sol[r1], route2 = sol[r2];  // Get the routes to explore

        CostViol bestCost = route1.costViol + route2.costViol;        // Initialize with current cost
        std::unique_ptr<InterReinsertionMove<B>> bestMove = nullptr;  // Initialize best move

        // Try moving blocks from route1 to route2
        for (size_t sourcePos = 0; sourcePos + B <= route1.size(); sourcePos++) {
            for (size_t dstPos = 0; dstPos <= route2.size(); dstPos++) {
                auto move = std::make_unique<InterReinsertionMove<B>>(sourcePos, dstPos);
                auto eval = move->evaluate(data, route1, route2);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestMove != nullptr) {
            bestMove->apply(data, sol, r1, r2);
            return true;  // Move was applied
        }

        return false;
    }

    bool symmetric() const { return false; }

    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }
    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r1, size_t r2) const override {
        return explore<int>(data, sol, r1, r2);
    }
};
