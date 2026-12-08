#pragma once
#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

#include "InterNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/inter_moves/InterSwapMove.h"

/**
 * @brief Inter-route block swap neighborhood for the 2EVRP
 *
 * This neighborhood performs block swaps between two different routes. A block is a sequence
 * of consecutive vertices in a route. The neighborhood can handle blocks of different sizes
 * (B1 and B2) by using template parameters, allowing for flexible move operations.
 *
 * Template parameters B1 and B2 define the sizes of blocks to be swapped. The implementation
 * uses modern C++ features to generate efficient code at compile time:
 *
 * - Template parameters B1, B2: Define block sizes known at compile time
 * - Fold expressions: Used to unroll loops for block operations
 * - if constexpr: Enables conditional compilation for different block size cases
 * - std::index_sequence: Generates compile-time integer sequences for block indexing
 *
 * Key optimizations:
 * - Common elements (min(B1,B2)) are swapped in-place
 * - Remaining elements (|B1-B2|) are moved with minimal operations
 * - Block operations are unrolled at compile time
 * - Memory operations are minimized
 */
template <size_t B1 = 1, size_t B2 = 1>
struct InterSwapNeigh : public InterNeighborhood {
    static_assert(B1 > 0 && B2 > 0, "Block sizes must be greater than zero");

    InterSwapNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * Systematically evaluates block swaps between pairs of routes using compile-time block sizes.
     * For unequal block sizes (B1 != B2), also checks the reverse swap to ensure all possibilities.
     * Routes are processed in random order to diversify the search.
     *
     * @param sol Current solution
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r1, size_t r2) const {
        auto &route1 = sol[r1], &route2 = sol[r2];  // Get the routes to explore

        CostViol bestCost = route1.costViol + route2.costViol;         // Initialize with current cost
        InterSwapMove<B1, B2> bestMove(INVALID_INDEX, INVALID_INDEX);  // Initialize best move
        InterSwapMove<B1, B2> move(0, 0);                              // Reusable move object

        // evaluate swap move for each valid block position in the routes
        for (move.block1.pos = 0; move.block1.pos + B1 <= route1.size(); move.block1.pos++) {
            for (move.block2.pos = 0; move.block2.pos + B2 <= route2.size(); move.block2.pos++) {
                auto eval = move.evaluate(data, route1, route2);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestMove.block1.pos != INVALID_INDEX) {
            bestMove.apply(data, sol, r1, r2);
            return true;  // Move was applied
        }

        return false;
    }

    bool symmetric() const override { return B1 == B2; }

    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<FeVertex>& sol, size_t r1, size_t r2
    ) const override {
        return explore<FeVertex>(data, sol, r1, r2);
    }
    bool explore(
        const EchelonData& data, const SearchContext&, EchelonSolution<int>& sol, size_t r1, size_t r2
    ) const override {
        return explore<int>(data, sol, r1, r2);
    }
};
