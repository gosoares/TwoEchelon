#pragma once

/**
 * @brief Intra-route block reinsertion neighborhood for the 2EVRP
 *
 * This neighborhood evaluates reinserting a block of consecutive vertices at all possible
 * positions within its route. A block is removed from one position and inserted at another.
 * The implementation uses efficient compile-time optimizations:
 *
 * - Template parameter B: Defines block size known at compile time
 * - std::rotate: Used for zero-allocation block movements
 * - Special cases for adjacent positions
 * - Compile-time optimizations for distance calculations
 */

#include <algorithm>
#include <vector>

#include "IntraNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"

template <std::size_t B = 1>
struct IntraReinsertionNeigh : public IntraNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    /**
     * @brief Constructs the neighborhood
     */
    IntraReinsertionNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * For each block position i, evaluates reinserting it at all other
     * positions j in the route.
     *
     * @param route Route to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, Route<V>& route) {
        CostViol bestCost = route.costViol;  // Initialize with current cost
        size_t bestSourcePos = -1, bestDstPos = -1;

        // For each block position
        for (size_t i = 0; i + B <= route.size(); i++) {
            // Evaluate positions before the block
            for (size_t j = 0; j < i; j++) {
                auto eval = this->evaluate(data, route, i, j);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestSourcePos = i, bestDstPos = j;
                }
            }

            // Evaluate positions after the block
            // Start at i+B+1 to skip the current position
            for (size_t j = i + B + 1; j <= route.size(); j++) {
                auto eval = this->evaluate(data, route, i, j);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestSourcePos = i, bestDstPos = j;
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestSourcePos != -1 && bestDstPos != -1) {
            this->apply(data, route, bestSourcePos, bestDstPos);
            return true;  // Move was applied
        }

        return false;
    }

    /**
     * @brief Evaluates reinserting a block at a new position
     */
    template <typename V>
    inline CostViol evaluate(const EchelonData& data, Route<V>& route, int i, int j) {
        // Cache endpoints for efficient access
        const auto bPrev = route.getPrevId(i);          // Vertex before block
        const auto bNext = route.getNextId(i + B - 1);  // Vertex after block
        const auto bFirst = route[i];                   // First vertex in block
        const auto bLast = route[i + B - 1];            // Last vertex in block
        const auto jPrev = route.getPrevId(j);          // Vertex before insertion point
        const auto jNext = route.getNextId(j - 1);      // Vertex after insertion point

        // Calculate cost change
        // Remove:
        // 1. Edge before block: (bPrev -> bFirst)
        // 2. Edge after block: (bLast -> bNext)
        // 3. Edge at insertion point: (jPrev -> jNext)
        const auto oldDist = data.distance(bPrev, bFirst) + data.distance(bLast, bNext) + data.distance(jPrev, jNext);

        // Add:
        // 1. Edge closing gap: (bPrev -> bNext)
        // 2. Edge before inserted block: (jPrev -> bFirst)
        // 3. Edge after inserted block: (bLast -> jNext)
        const auto newDist = data.distance(bPrev, bNext) + data.distance(jPrev, bFirst) + data.distance(bLast, jNext);
        const auto deltaCost = newDist - oldDist;

        return CostViol(route.costViol.cost + deltaCost, route.costViol.violation);
    }

    /**
     * @brief Applies a block reinsertion move
     */
    template <typename V>
    inline void apply(const EchelonData& data, Route<V>& route, int i, int j) {
        if (j < i) {
            // Moving block backwards
            std::rotate(route.begin() + j, route.begin() + i, route.begin() + i + B);
        } else {
            // Moving block forwards
            std::rotate(route.begin() + i, route.begin() + i + B, route.begin() + j);
        }

        route.syncStats(data);
    }

    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r_index) override {
        return explore<int>(data, sol[r_index]);
    }
    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r_index) override {
        return explore<FeVertex>(data, sol[r_index]);
    };
};
