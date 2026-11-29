#pragma once

/**
 * @brief Explores reinsertion moves within a single route
 *
 * Evaluates moving blocks of B consecutive vertices to different positions in their route.
 * Uses compile-time block size (B) and std::rotate for efficient moves. Implements:
 * - Forward/backward block movements
 * - Cost-based move selection
 * - Zero-allocation operations
 */

#include <algorithm>
#include <vector>

#include "IntraNeighborhood.h"
#include "local_search/inter/InterNeighborhood.h"  // INVALID_INDEX
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra_moves/IntraReinsertionMove.h"

template <std::size_t B>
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
     * @param data Problem instance data
     * @param sol Echelon solution containing the routes
     * @param r Index of the route to explore
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r) const {
        auto& route = sol[r];  // Get the route to explore

        CostViol bestCost = route.costViol;                              // Initialize with current cost
        IntraReinsertionMove<B> bestMove(INVALID_INDEX, INVALID_INDEX);  // Initialize best move
        IntraReinsertionMove<B> move(0, 0);                              // Reusable move object

        // For each block position
        for (move.block.pos = 0; move.block.pos + B <= route.size(); move.block.pos++) {
            // Evaluate positions before the block
            for (move.pos = 0; move.pos < move.block.pos; move.pos++) {
                auto eval = move.evaluate(data, route);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }

            // Evaluate positions after the block
            // Start at i+B+1 to skip the current position
            for (move.pos = move.block.pos + B + 1; move.pos <= route.size(); move.pos++) {
                auto eval = move.evaluate(data, route);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestMove.block.pos != INVALID_INDEX) {
            bestMove.apply(data, sol, r);
            return true;  // Move was applied
        }

        return false;
    }

    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r_index
    ) const override {
        return explore<int>(data, sol, r_index);
    }
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r_index
    ) const override {
        return explore<FeVertex>(data, sol, r_index);
    };
};
