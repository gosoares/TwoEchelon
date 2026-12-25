#pragma once

#include <cstddef>

#include "local_search/IMove.h"

/**
 * @brief Inter-route block swap move implementation for 2EVRP local search
 *
 * This move swaps contiguous blocks of B1 and B2 vertices between two routes, handling:
 * - Equal block sizes (B1 == B2): Direct element swaps
 * - Unequal block sizes: Swaps common elements + moves remaining elements
 *
 * Template parameters:
 * - B1: Size of block to take from first route
 * - B2: Size of block to take from second route
 *
 * Implements CRTP pattern via IMove for efficient virtual dispatch. The move evaluation
 * calculates cost/violation changes while the application performs in-place route modifications
 * using compile-time optimizations:
 * - std::index_sequence for loop unrolling
 * - if constexpr for size-dependent logic elimination
 * - Block load caching for constraint checks
 *
 * No neighborhood of the descent generates this move: SWAP* exchanges short blocks instead. Its plain evaluation is
 * the reference against which the tests of InterSwapStarNeigh check that no such exchange is missed.
 *
 * @see IMove for interface requirements and CRTP documentation
 */
template <size_t B1, size_t B2>
struct InterSwapMove : public IMove<InterSwapMove<B1, B2>> {
    friend struct IMove<InterSwapMove>;

    Block<B1> block1;
    Block<B2> block2;

    InterSwapMove(size_t i, size_t j)
        : block1(i)
        , block2(j) {}

   protected:
    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& route1, const Route<V>& route2) const {
        // Cache endpoints to avoid repeated function calls
        const auto b1Prev = route1.getPrevId(block1.first());
        const auto b1Next = route1.getNextId(block1.last());
        const auto b1First = route1[block1.first()];
        const auto b1Last = route1[block1.last()];
        const auto b2Prev = route2.getPrevId(block2.first());
        const auto b2Next = route2.getNextId(block2.last());
        const auto b2First = route2[block2.first()];
        const auto b2Last = route2[block2.last()];

        // Group distance calculations for better instruction pipelining
        const auto oldDist1 = data.distance(b1Prev, b1First) + data.distance(b1Last, b1Next);
        const auto oldDist2 = data.distance(b2Prev, b2First) + data.distance(b2Last, b2Next);
        const auto newDist1 = data.distance(b1Prev, b2First) + data.distance(b2Last, b1Next);
        const auto newDist2 = data.distance(b2Prev, b1First) + data.distance(b1Last, b2Next);
        const auto deltaCost = newDist1 + newDist2 - oldDist1 - oldDist2;

        // Get block loads using the new cumulative load feature
        const auto block1Load = route1.getBlockLoad(block1);
        const auto block2Load = route2.getBlockLoad(block2);

        // Check capacity violations
        const auto r1Viol = std::max<int>(0, route1.load() - block1Load + block2Load - data.vehicleCapacity);
        const auto r2Viol = std::max<int>(0, route2.load() - block2Load + block1Load - data.vehicleCapacity);

        return CostViol(route1.costViol.cost + route2.costViol.cost + deltaCost, r1Viol + r2Viol);
    }

    template <typename V>
    void applyImpl(Route<V>& route1, Route<V>& route2) const {
        constexpr std::size_t common_size = std::min(B1, B2);

        // First swap common elements in-place
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (..., std::swap(route1[block1[I]], route2[block2[I]]));
        }(std::make_index_sequence<common_size>{});

        // Handle remaining elements if blocks have different sizes
        if constexpr (B1 > B2) {
            // Move remaining elements from route1 to route2
            const auto first = route1.begin() + block1.pos + B2;
            const auto last = route1.begin() + block1.pos + B1;
            route2.insert(route2.begin() + block2.pos + B2, first, last);
            route1.erase(first, last);
        } else if constexpr (B2 > B1) {
            // Move remaining elements from route2 to route1
            const auto first = route2.begin() + block2.pos + B1;
            const auto last = route2.begin() + block2.pos + B2;
            route1.insert(route1.begin() + block1.pos + B1, first, last);
            route2.erase(first, last);
        }
    }
};

template <size_t B1, size_t B2>
struct MoveTraits<InterSwapMove<B1, B2>> {
    static constexpr MoveType type() { return MoveType::Inter; }
    static const std::string name() { return fmt::format("InterSwap<{},{}>", B1, B2); }
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};

template <size_t B1, size_t B2>
std::ostream& operator<<(std::ostream& os, const InterSwapMove<B1, B2>& move) {
    return os << fmt::format(
               "{}(i={}, j={})", MoveTraits<InterSwapMove<B1, B2>>::name(), move.block1.pos, move.block2.pos
           );
}
template <size_t B1, size_t B2>
struct fmt::formatter<InterSwapMove<B1, B2>> : fmt::ostream_formatter {};
