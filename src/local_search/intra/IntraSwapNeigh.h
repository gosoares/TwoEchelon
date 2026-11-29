#pragma once

#include <algorithm>
#include <vector>

#include "IntraNeighborhood.h"
#include "local_search/inter/InterNeighborhood.h"  // INVALID_INDEX
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/IMove.h"
#include "local_search/intra_moves/IntraSwapMove.h"

/**
 * @brief Intra-route block swap neighborhood for the 2EVRP
 *
 * This neighborhood performs block swaps within a single route. A block is a sequence
 * of consecutive vertices. The neighborhood can handle blocks of different sizes
 * (B1 and B2) by using template parameters, allowing for flexible move operations.
 *
 * Template parameters B1, B2 define the sizes of blocks to be swapped. The implementation
 * uses similar optimizations as InterSwapNeigh for efficient compile-time evaluation:
 *
 * - Template parameters: Define block sizes known at compile time
 * - Fold expressions: Used to unroll operations on block elements
 * - if constexpr: Enables conditional compilation for different block sizes
 * - std::index_sequence: Generates compile-time integer sequences
 */
template <std::size_t B1 = 1, std::size_t B2 = 1>
struct IntraSwapNeigh : public IntraNeighborhood {
    static_assert(B1 > 0 && B2 > 0, "Block sizes must be greater than zero");
    static_assert(B1 <= B2, "Block sizes must be in non-decreasing order");

    /**
     * @brief Constructs the neighborhood
     */
    IntraSwapNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * Evaluates block swaps within the route, ensuring non-overlapping blocks
     * and maintaining route validity.
     *
     * @param data Problem instance data
     * @param sol Echelon solution containing the routes
     * @param r Index of the route to explore
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r) const {
        auto& route = sol[r];                      // Get the route to explore
        if (route.size() < B1 + B2) return false;  // Not enough vertices to swap

        CostViol bestCost = route.costViol;                            // Initialize with current cost
        IntraSwapMove<B1, B2> bestMove(INVALID_INDEX, INVALID_INDEX);  // Initialize best move
        IntraSwapMove<B1, B2> move(0, 0);                              // Reusable move object

        // First try blocks of size B1 swapping with blocks of size B2 after them
        for (move.block1.pos = 0; move.block1.pos + B1 <= route.size() - B2; move.block1.pos++) {
            for (move.block2.pos = move.block1.pos + B1; move.block2.pos + B2 <= route.size(); move.block2.pos++) {
                auto eval = move.evaluate(data, route);  // Evaluate the move
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }
        }

        // If B1 != B2, also try blocks of size B2 swapping with blocks of size B1 after them
        if constexpr (B1 != B2) {
            for (move.block2.pos = 0; move.block2.pos + B2 <= route.size() - B1; move.block2.pos++) {
                for (move.block1.pos = move.block2.pos + B2; move.block1.pos + B1 <= route.size(); move.block1.pos++) {
                    // Note: we swap the order of blocks in evaluate and apply
                    auto eval = move.evaluate(data, route);
                    if (eval < bestCost) {
                        bestCost = eval;
                        bestMove = std::move(move);
                    }
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestMove.block1.pos != INVALID_INDEX) {
            bestMove.apply(data, sol, r);  // Apply the best move
            return true;                   // Move was applied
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
