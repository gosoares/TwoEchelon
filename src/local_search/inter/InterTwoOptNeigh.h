#pragma once

#include <algorithm>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "local_search/inter_moves/InterTwoOptMove.h"

/**
 * @brief Inter-route two-opt neighborhood for the 2EVRP
 *
 * This neighborhood performs two-opt moves between two different routes. After removing
 * two edges (one from each route), it evaluates two possible ways to reconnect:
 *
 * 1. Forward connection:
 *    Given positions i in route1 and j in route2, splits the routes into segments:
 *    Initial routes:
 *      route1: [0..i] -> [i+1..end]
 *      route2: [0..j] -> [j+1..end]
 *
 *    After move:
 *      route1: [0..i] -> [j+1..end of route2]
 *      route2: [0..j] -> [i+1..end of route1]
 *
 * 2. Crossed connection:
 *    Given positions i in route1 and j in route2, splits and reverses segments:
 *    Initial routes:
 *      route1: [0..i] -> [i+1..end]
 *      route2: [0..j] -> [j+1..end]
 *
 *    After move:
 *      route1: [0..i] -> reverse([0..j] from route2)
 *      route2: reverse([i+1..end] from route1) -> [j+1..end]
 *
 * The implementation evaluates both possibilities and chooses the best one if it
 * improves the solution, considering both cost and capacity violations.
 *
 * Example:
 * Initial routes:
 *   route1: 3 -> 5 -> 7 -> 9 -> 4
 *   route2: 6 -> 8 -> 10
 *
 * After forward move at i=1, j=1:
 *   route1: 3 -> 5 -> 10         (kept [3,5], added [10])
 *   route2: 6 -> 8 -> 7 -> 9 -> 4  (kept [6,8], added [7,9,4])
 *
 * After crossed move at i=2, j=1:
 *   route1: 3 -> 5 -> 7 -> 8 -> 6  (kept [3,5,7], added reversed [8,6])
 *   route2: 4 -> 9 -> 10           (added reversed [4,9], kept [10])
 */
class InterTwoOptNeigh : public InterNeighborhood {
   public:
    InterTwoOptNeigh() = default;

    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &route1 = sol[r1], &route2 = sol[r2];          // Get the routes to explore
        if (route1.source != route2.source) return false;  // Only consider routes from the same source

        CostViol bestCost = route1.costViol + route2.costViol;
        InterTwoOptMove bestMove(INVALID_INDEX, INVALID_INDEX);  // Initialize best move
        InterTwoOptMove move(0, 0);                              // Reusable move object

        // For each edge in first route
        for (move.i = 0; move.i < route1.size(); move.i++) {
            // For each edge in second route
            for (move.j = 0; move.j < route2.size(); move.j++) {
                auto eval = move.evaluate(data, route1, route2);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }
        }

        // Apply the best move if found
        if (bestMove.i != INVALID_INDEX) {
            bestMove.apply(data, sol, r1, r2);
            return true;
        }

        return false;
    }

    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        return explore<int>(data, sol, r1, r2);
    }

    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }
};
