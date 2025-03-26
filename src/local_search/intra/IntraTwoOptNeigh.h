#pragma once

#include <algorithm>
#include <vector>

#include "IntraNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"

/**
 * @brief Intra-route two-opt neighborhood for the 2EVRP
 *
 * This neighborhood performs two-opt moves within a single route by reversing
 * a segment of vertices. Two-opt removes two edges and reconnects the segments
 * in the only possible way to maintain a valid tour, which involves reversing
 * one of the segments.
 *
 * The implementation follows similar patterns to other neighborhoods:
 * - Efficient distance calculations
 * - Special cases for adjacent edges
 * - std::reverse for zero-allocation segment reversal
 */
class IntraTwoOptNeigh : public IntraNeighborhood {
   public:
    /**
     * @brief Constructs the neighborhood
     */
    IntraTwoOptNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * For each pair of edges, evaluates the two-opt move that would remove
     * those edges and reconnect the tour segments by reversing the segment
     * between them.
     *
     * @param route Route to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r) {
        Route<V>& route = sol[r];
        CostViol bestCost = route.costViol;  // Initialize with current cost
        size_t bestPos1 = -1, bestPos2 = -1;

        // For each first edge
        for (size_t pos1 = 0; pos1 < route.size(); pos1++) {
            // For each second edge
            for (size_t pos2 = pos1 + 3; pos2 < route.size(); pos2++) {
                auto eval = this->evaluate(data, route, pos1, pos2);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestPos1 = pos1;
                    bestPos2 = pos2;
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestPos1 != -1 && bestPos2 != -1) {
            this->apply(data, route, bestPos1, bestPos2);
            return true;  // Move was applied
        }

        return false;
    }

    /**
     * @brief Evaluates a two-opt move
     */
    template <typename V>
    inline CostViol evaluate(const EchelonData& data, Route<V>& route, int pos1, int pos2) {
        // Get vertex indices
        const auto pos1Prev = route.getPrevId(pos1);
        const auto pos2Next = route.getNextId(pos2);

        // Remove edges (i,i+1) and (j,j+1)
        // Add edges (i,j) and (i+1,j+1)
        const auto oldDist = data.distance(pos1Prev, route[pos1]) + data.distance(route[pos2], pos2Next);
        const auto newDist = data.distance(pos1Prev, route[pos2]) + data.distance(route[pos1], pos2Next);
        const auto deltaCost = newDist - oldDist;

        // Load/violation doesn't change since we're just reversing vertices
        return CostViol(route.costViol.cost + deltaCost, route.costViol.violation);
    }

    /**
     * @brief Applies a two-opt move
     */
    template <typename V>
    inline void apply(const EchelonData& data, Route<V>& route, int i, int j) {
        // Reverse the segment from i+1 to j
        std::reverse(route.begin() + i, route.begin() + j + 1);
        route.syncStats(data);
    }

    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r_index) override {
        return explore<int>(data, sol, r_index);
    }
    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r_index) override {
        return explore<FeVertex>(data, sol, r_index);
    };
};
