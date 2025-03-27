#pragma once

#include <cstddef>

#include "data/Block.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/IMove.h"

/**
 * @brief Implements an intra-route move that swaps blocks of vertices within a single route
 *
 * This move swaps two non-overlapping blocks of vertices within the same route:
 * - Block 1: size B1, starting at index i
 * - Block 2: size B2, starting at index j
 *
 * Handles both adjacent and non-adjacent block swaps efficiently:
 * - Adjacent: When blocks are consecutive (i + B1 == j) or (j + B2 == i)
 * - Non-adjacent: When blocks have other vertices between them
 *
 * @tparam B1 Size of the first block to swap
 * @tparam B2 Size of the second block to swap
 */

template <size_t B1, size_t B2>
struct IntraSwapMove : public IMove<IntraSwapMove<B1, B2>> {
    static_assert(B1 > 0 && B2 > 0, "Block sizes must be greater than zero");
    static_assert(B1 <= B2, "Block sizes must be in non-decreasing order");

    friend struct IMove<IntraSwapMove<B1, B2>>;

    Block<B1> block1;  // Block 1 to swap
    Block<B2> block2;  // Block 2 to swap

    IntraSwapMove(size_t i, size_t j)
        : block1(i)
        , block2(j) {}

   protected:
    /**
     * @brief Evaluates a block swap move within a route
     *
     * Calculates the cost difference when swapping two blocks:
     * - For adjacent blocks: Updates connections at block ends and between blocks
     * - For non-adjacent blocks: Updates all affected connections
     *
     * @tparam V The vertex type in the route
     * @param data Problem data containing distances
     * @param route The route to evaluate the move on
     * @return CostViol The change in cost and violation if move is applied
     */
    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& route) const {
        // Cache endpoints for efficient access
        const auto b1Prev = route.getPrevId(block1.first());
        const auto b1Next = route.getNextId(block1.last());
        const auto b1First = route[block1.first()];
        const auto b1Last = route[block1.last()];
        const auto b2Prev = route.getPrevId(block2.first());
        const auto b2Next = route.getNextId(block2.last());
        const auto b2First = route[block2.first()];
        const auto b2Last = route[block2.last()];
        const auto viol = route.costViol.violation;

        if (block1.adjacent(block2)) {
            // For adjacent blocks, we just need to consider the connections at the ends and between blocks
            if (block1.isBefore(block2)) {
                const auto d = data.distance(b1Prev, b2First) +  // Connection to second block (now first)
                               data.distance(b2Last, b1First) +  // New connection between swapped blocks
                               data.distance(b1Last, b2Next) -   // Connection from first block (now second)
                               data.distance(b1Prev, b1First) -  // Connection to first block
                               data.distance(b1Last, b2First) -  // Connection between blocks
                               data.distance(b2Last, b2Next);    // Connection from second block
                return CostViol(route.costViol.cost + d, viol);
            } else {
                const auto d = data.distance(b2Prev, b1First) +  // Connection to first block (now second)
                               data.distance(b1Last, b2First) +  // New connection between swapped blocks
                               data.distance(b2Last, b1Next) -   // Connection from second block (now first)
                               data.distance(b2Prev, b2First) -  // Connection to second block
                               data.distance(b2Last, b1First) -  // Connection between blocks
                               data.distance(b1Last, b1Next);    // Connection from first block
                return CostViol(route.costViol.cost + d, viol);
            }
        } else {
            const auto d = data.distance(b1Prev, b2First) + data.distance(b2Last, b1Next) +
                           data.distance(b2Prev, b1First) + data.distance(b1Last, b2Next) -
                           data.distance(b1Prev, b1First) - data.distance(b1Last, b1Next) -
                           data.distance(b2Prev, b2First) - data.distance(b2Last, b2Next);

            return CostViol(route.costViol.cost + d, viol);
        }
    }

    /**
     * @brief Applies a block swap move within a route
     *
     * Implementation handles blocks of different sizes efficiently:
     * 1. Swaps common elements using fold expressions
     * 2. Handles remaining elements if block sizes differ:
     *    - For B1 > B2: Rotates extra elements left
     *    - For B2 > B1: Rotates extra elements right
     *
     * @tparam V The vertex type in the route
     * @param route The route to modify
     */
    template <typename V>
    inline void applyImpl(Route<V>& route) const {
        // First swap common elements in-place using fold expressions
        constexpr std::size_t common_size = std::min(B1, B2);
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (..., std::swap(route[block1[I]], route[block2[I]]));
        }(std::make_index_sequence<common_size>{});

        if constexpr (B2 > B1) {  // Move extra elements from Block2 to Block1
            const auto first = route.begin() + block1.pos + common_size;
            const auto middle = route.begin() + block2.pos + common_size;
            const auto last = route.begin() + block2.pos + B2;
            if (block1.isBefore(block2)) {
                std::rotate(first, middle, last);  // Move extra elements left
            } else {
                std::rotate(middle, last, first);  // Move extra elements right
            }
        }
    }
};

template <size_t B1, size_t B2>
struct MoveTraits<IntraSwapMove<B1, B2>> {
    static constexpr MoveType type() { return MoveType::Intra; }
    static const std::string name() { return fmt::format("IntraSwap<{},{}>", B1, B2); }
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};

template <size_t B1, size_t B2>
std::ostream& operator<<(std::ostream& os, const IntraSwapMove<B1, B2>& move) {
    return os << fmt::format(
               "{}(i={}, j={})", MoveTraits<IntraSwapMove<B1, B2>>::name(), move.block1.pos, move.block2.pos
           );
}
template <size_t B1, size_t B2>
struct fmt::formatter<IntraSwapMove<B1, B2>> : fmt::ostream_formatter {};
