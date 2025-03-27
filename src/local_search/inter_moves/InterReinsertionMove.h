#pragma once

#include "local_search/IMove.h"

template <size_t B>
struct InterReinsertionMove : public IMove<InterReinsertionMove<B>> {
    friend struct IMove<InterReinsertionMove<B>>;

    Block<B> srcBlock;
    size_t dstPos;

    InterReinsertionMove(size_t srcPos, size_t dstPos)
        : srcBlock(srcPos)
        , dstPos(dstPos) {}

    /**
     * @brief Evaluates moving a block from one route to another
     *
     * Uses compile-time evaluation of block operations:
     * 1. Computes cost changes from reconnecting route segments
     * 2. Updates route loads using fold expressions
     * 3. Checks capacity violations
     *
     * @param data Problem instance data
     * @param srcRoute Source route containing the block to move
     * @param dstRoute Destination route to insert the block
     * @return CostViol the sum of the cost and capacity violations
     */
    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& srcRoute, const Route<V>& dstRoute) const {
        // Cache endpoints for efficient access
        const auto blockPrev = srcRoute.getPrevId(srcBlock.first());  // Vertex before block in source
        const auto blockNext = srcRoute.getNextId(srcBlock.last());   // Vertex after block in source
        const auto blockFirst = srcRoute[srcBlock.first()];           // First vertex in block
        const auto blockLast = srcRoute[srcBlock.last()];             // Last vertex in block
        const auto dstPrev = dstRoute.getPrevId(dstPos);              // Vertex before insertion in destination
        const auto dstNext = dstRoute.getNextId(dstPos - 1);          // Vertex after insertion in destination

        // Calculate cost change
        // Remove:
        // 1. Edge before block in source: (blockPrev -> blockFirst)
        // 2. Edge after block in source: (blockLast -> blockNext)
        // 3. Edge at insertion point: (dstPrev -> dstNext)
        const auto oldDist = data.distance(blockPrev, blockFirst) + data.distance(blockLast, blockNext) +
                             data.distance(dstPrev, dstNext);

        // Add:
        // 1. Edge closing gap in source: (blockPrev -> blockNext)
        // 2. Edge before inserted block: (dstPrev -> blockFirst)
        // 3. Edge after inserted block: (blockLast -> dstNext)
        const auto newDist = data.distance(blockPrev, blockNext) + data.distance(dstPrev, blockFirst) +
                             data.distance(blockLast, dstNext);
        const auto deltaCost = newDist - oldDist;

        // Get block load using the new cumulative load feature
        const auto blockLoad = srcRoute.getBlockLoad(srcBlock);

        // Check capacity violations
        const auto srcNewViol = std::max(0, srcRoute.load() - blockLoad - data.vehicleCapacity);
        const auto dstNewViol = std::max(0, dstRoute.load() + blockLoad - data.vehicleCapacity);

        return CostViol(srcRoute.costViol.cost + dstRoute.costViol.cost + deltaCost, srcNewViol + dstNewViol);
    }

    /**
     * @brief Applies a block move between routes
     *
     * Efficiently moves the block using vector operations:
     * 1. Extract block from source route
     * 2. Insert block into destination route
     * 3. Update route statistics
     *
     * @param data Problem instance data
     * @param srcRoute Source route to remove block from
     * @param dstRoute Destination route to insert block into
     * @param i Starting position of block in source route
     * @param j Insertion position in destination route
     */
    template <typename V>
    inline void applyImpl(Route<V>& srcRoute, Route<V>& dstRoute) const {
        // Extract block from source route
        auto first = srcRoute.begin() + srcBlock.first();
        auto last = srcRoute.begin() + srcBlock.pos + B;

        // Insert block into destination route
        dstRoute.insert(dstRoute.begin() + dstPos, first, last);
        srcRoute.erase(first, last);
    }
};

template <size_t B>
struct MoveTraits<InterReinsertionMove<B>> {
    static constexpr MoveType type() { return MoveType::Inter; }
    static const std::string name() { return fmt::format("InterReinsertion<{}>", B); }
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};

template <size_t B>
std::ostream& operator<<(std::ostream& os, const InterReinsertionMove<B>& move) {
    return os << fmt::format(
               "{}(srcPos={}, dstPos={})", MoveTraits<InterReinsertionMove<B>>::name(), move.srcBlock.pos, move.dstPos
           );
}
template <size_t B>
struct fmt::formatter<InterReinsertionMove<B>> : fmt::ostream_formatter {};
