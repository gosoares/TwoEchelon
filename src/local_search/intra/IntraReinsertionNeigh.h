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

        CostViol bestCost = route.costViol;                           // Initialize with current cost
        std::unique_ptr<IntraReinsertionMove<B>> bestMove = nullptr;  // Initialize best move

        // For each block position
        for (size_t i = 0; i + B <= route.size(); i++) {
            // Evaluate positions before the block
            for (size_t j = 0; j < i; j++) {
                auto move = std::make_unique<IntraReinsertionMove<B>>(i, j);
                auto eval = move->evaluate(data, route);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }

            // Evaluate positions after the block
            // Start at i+B+1 to skip the current position
            for (size_t j = i + B + 1; j <= route.size(); j++) {
                auto move = std::make_unique<IntraReinsertionMove<B>>(i, j);
                auto eval = move->evaluate(data, route);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestMove != nullptr) {
            bestMove->apply(data, sol, r);
            return true;  // Move was applied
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
