#pragma once

#include <algorithm>
#include <numeric>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "data/Vertex.h"

/**
 * @brief Inter-route block reinsertion neighborhood for the 2EVRP
 *
 * This neighborhood evaluates moving a block of consecutive vertices from one route
 * to another route at all possible insertion positions. The implementation uses
 * compile-time optimizations:
 *
 * - Template parameter B: Defines block size known at compile time
 * - Insertion positions use edge-based indexing (inserting at position P means inserting
 *   between vertices P-1 and P)
 * - Efficient block moves using erase/insert operations
 * - Compile-time unrolled loops for load updates
 */
template <std::size_t B = 1>
struct InterReinsertionNeigh : public InterNeighborhood {
    static_assert(B > 0, "Block size must be greater than zero");

    InterReinsertionNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * Systematically evaluates moving blocks between pairs of routes:
     * For each route pair (r1,r2):
     *   For each block position i in r1:
     *     For each insertion position j in r2:
     *       Evaluate and apply if improving
     *
     * Routes are processed in random order to diversify the search.
     *
     * @param sol Current solution
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, Route<V>& route1, Route<V>& route2) {
        CostViol bestCost = route1.costViol + route2.costViol;  // Initialize with current cost
        size_t bestSourcePos = -1, bestDstPos = -1;
        bool fromRoute1 = true;

        // Try moving blocks from route1 to route2
        for (size_t sourcePos = 0; sourcePos + B <= route1.size(); sourcePos++) {
            for (size_t dstPos = 0; dstPos <= route2.size(); dstPos++) {
                CostViol eval = this->evaluate(data, route1, route2, sourcePos, dstPos);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestSourcePos = sourcePos, bestDstPos = dstPos;
                    fromRoute1 = true;
                }
            }
        }

        // Try moving blocks from route2 to route1
        for (size_t sourcePos = 0; sourcePos + B <= route2.size(); sourcePos++) {
            for (size_t dstPost = 0; dstPost <= route1.size(); dstPost++) {
                CostViol eval = this->evaluate(data, route2, route1, sourcePos, dstPost);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestSourcePos = sourcePos, bestDstPos = dstPost;
                    fromRoute1 = false;
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestSourcePos != -1 && bestDstPos != -1) {
            if (fromRoute1) {
                this->apply(data, route1, route2, bestSourcePos, bestDstPos);
            } else {
                this->apply(data, route2, route1, bestSourcePos, bestDstPos);
            }
            return true;  // Move was applied
        }

        return false;
    }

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
     * @param i Starting position of block in source route
     * @param j Insertion position in destination route
     * @return CostViol the sum of the cost and capacity violations
     */
    template <typename V>
    inline CostViol evaluate(const EchelonData& data, Route<V>& srcRoute, Route<V>& dstRoute, int srcPos, int dstPos) {
        // Cache endpoints for efficient access
        const auto blockPrev = srcRoute.getPrevId(srcPos);          // Vertex before block in source
        const auto blockNext = srcRoute.getNextId(srcPos + B - 1);  // Vertex after block in source
        const auto blockFirst = srcRoute[srcPos];                   // First vertex in block
        const auto blockLast = srcRoute[srcPos + B - 1];            // Last vertex in block
        const auto dstPrev = dstRoute.getPrevId(dstPos);            // Vertex before insertion in destination
        const auto dstNext = dstRoute.getNextId(dstPos - 1);        // Vertex after insertion in destination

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

        const auto blockLoad = [&]<size_t... I>(std::index_sequence<I...>) {
            return (... + data.getDeliveredDemand(srcRoute[srcPos + I]));
        }(std::make_index_sequence<B>{});

        // Check capacity violations
        const auto srcNewViol = std::max(0, srcRoute.load - blockLoad - data.vehicleCapacity);
        const auto dstNewViol = std::max(0, dstRoute.load + blockLoad - data.vehicleCapacity);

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
    inline void apply(const EchelonData& data, Route<V>& srcRoute, Route<V>& dstRoute, int i, int j) {
        // Extract block from source route
        auto first = srcRoute.begin() + i;
        auto last = srcRoute.begin() + i + B;

        // Insert block into destination route
        dstRoute.insert(dstRoute.begin() + j, first, last);
        srcRoute.erase(first, last);

        // Update route statistics
        srcRoute.syncStats(data);
        dstRoute.syncStats(data);
    }

    bool explore(const EchelonData& data, Route<FeVertex>& route1, Route<FeVertex>& route2) {
        return explore<FeVertex>(data, route1, route2);
    }
    bool explore(const EchelonData& data, Route<int>& route1, Route<int>& route2) {
        return explore<int>(data, route1, route2);
    }
};
