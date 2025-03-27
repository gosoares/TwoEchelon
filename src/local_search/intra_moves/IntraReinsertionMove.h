#pragma once

#include "data/Block.h"
#include "local_search/IMove.h"
#include "local_search/MoveTraits.h"

template <size_t B>
struct IntraReinsertionMove : public IMove<IntraReinsertionMove<B>> {
    friend struct IMove<IntraReinsertionMove<B>>;

    Block<B> block;  // Block to be reinserted
    size_t pos;      // Position to reinsert the block

    IntraReinsertionMove(size_t i, size_t j)
        : block(i)
        , pos(j) {}

    /**
     * @brief Evaluates moving a block to a new position within the same route
     *
     * Calculates cost changes by:
     * 1. Removing edges at block endpoints and insertion point
     * 2. Adding new edges to reconnect the route
     * 3. Computing total cost/violation delta
     *
     * @param data Problem data with distances
     * @param route Route being modified
     * @return Cost and violation changes from the move
     */
    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& route) const {
        // Cache endpoints for efficient access
        const auto bPrev = route.getPrevId(block.first());  // Vertex before block
        const auto bNext = route.getNextId(block.last());   // Vertex after block
        const auto bFirst = route[block.first()];           // First vertex in block
        const auto bLast = route[block.last()];             // Last vertex in block
        const auto jPrev = route.getPrevId(pos);            // Vertex before insertion point
        const auto jNext = route.getNextId(pos - 1);        // Vertex after insertion point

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
     * @brief Executes the block reinsertion move
     *
     * Uses std::rotate to efficiently move the block to its new position:
     * - Forward moves: rotate block forward to new position
     * - Backward moves: rotate block backward to new position
     *
     * @param route Route to modify
     */
    template <typename V>
    inline void applyImpl(Route<V>& route) {
        if (block.isBefore(pos)) {
            // Moving block forwards
            std::rotate(route.begin() + block.pos, route.begin() + block.pos + B, route.begin() + pos);
        } else {
            // Moving block backwards
            std::rotate(route.begin() + pos, route.begin() + block.pos, route.begin() + block.pos + B);
        }
    }
};

template <size_t B>
struct MoveTraits<IntraReinsertionMove<B>> {
    static constexpr MoveType type() { return MoveType::Intra; }
    static const std::string name() { return fmt::format("IntraReinsertion<{}>", B); }
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};

template <size_t B>
std::ostream& operator<<(std::ostream& os, const IntraReinsertionMove<B>& move) {
    return os << fmt::format("{}(i={}, j={})", MoveTraits<IntraReinsertionMove<B>>::name(), move.block.pos, move.pos);
}
template <size_t B>
struct fmt::formatter<IntraReinsertionMove<B>> : fmt::ostream_formatter {};
