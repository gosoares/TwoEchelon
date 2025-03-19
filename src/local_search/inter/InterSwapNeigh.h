#pragma once
#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

#include "InterNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"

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
template <std::size_t B1 = 1, std::size_t B2 = 1>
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
    inline bool explore(const EchelonData& data, Route<V>& route1, Route<V>& route2) {
        CostViol bestCost = route1.costViol + route2.costViol;  // Initialize with current cost
        size_t bestSourcePos = -1, bestDstPos = -1;
        bool fromRoute1 = true;

        // evaluate swap move for each valid block position in the routes
        for (size_t i = 0; i + B1 <= route1.size(); i++) {
            for (size_t j = 0; j + B2 <= route2.size(); j++) {
                auto eval = this->evaluate(data, route1, route2, i, j);
                if (eval < bestCost) {
                    bestCost = eval;
                    bestSourcePos = i;
                    bestDstPos = j;
                    fromRoute1 = true;
                }
            }
        }

        if constexpr (B1 != B2) {
            // If B1 != B2, we need to check the reverse order as well
            for (size_t j = 0; j + B1 <= route2.size(); j++) {
                for (size_t i = 0; i + B2 <= route1.size(); i++) {
                    auto eval = this->evaluate(data, route2, route1, j, i);
                    if (eval < bestCost) {
                        bestCost = eval;
                        bestSourcePos = j;
                        bestDstPos = i;
                        fromRoute1 = false;
                    }
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestSourcePos != -1 && bestDstPos != -1) {
            SPDLOG_LOGGER_DEBUG(
                Logger::algo(),
                "IntraSwapNeigh Move: {} -> {} ({}[{}] -> {}[{}])",
                route1.costViol + route2.costViol,
                bestCost,
                bestSourcePos,
                fromRoute1 ? B1 : B2,
                bestDstPos,
                fromRoute1 ? B2 : B1
            );
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "IntraSwapNeigh Move: Before: {}    {}", route1, route2);
            if (fromRoute1) {
                this->apply(data, route1, route2, bestSourcePos, bestDstPos);
            } else {
                this->apply(data, route2, route1, bestSourcePos, bestDstPos);
            }
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "IntraSwapNeigh Move: After : {}    {}", route1, route2);
            return true;  // Move was applied
        }

        return false;
    }

    /**
     * @brief Evaluates a block swap move between two routes
     *
     * Uses fold expressions to efficiently calculate route changes at compile time:
     * 1. Computes cost changes from reconnecting route segments
     * 2. Updates route loads using compile-time unrolled operations
     * 3. Checks capacity violations
     *
     * @param data Problem instance data
     * @param route1 First route (block size B1)
     * @param route2 Second route (block size B2)
     * @param i Position in route1
     * @param j Position in route2
     * @return CostViol the sum of the cost and capacity violations
     */
    template <typename V>
    inline CostViol evaluate(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j) {
        // Cache endpoints to avoid repeated function calls
        const auto b1Prev = route1.getPrevId(i);
        const auto b1Next = route1.getNextId(i + B1 - 1);
        const auto b1First = route1[i];
        const auto b1Last = route1[i + B1 - 1];
        const auto b2Prev = route2.getPrevId(j);
        const auto b2Next = route2.getNextId(j + B2 - 1);
        const auto b2First = route2[j];
        const auto b2Last = route2[j + B2 - 1];

        // Group distance calculations for better instruction pipelining
        const auto oldDist1 = data.distance(b1Prev, b1First) + data.distance(b1Last, b1Next);
        const auto oldDist2 = data.distance(b2Prev, b2First) + data.distance(b2Last, b2Next);
        const auto newDist1 = data.distance(b1Prev, b2First) + data.distance(b2Last, b1Next);
        const auto newDist2 = data.distance(b2Prev, b1First) + data.distance(b1Last, b2Next);
        const auto deltaCost = newDist1 + newDist2 - oldDist1 - oldDist2;

        // calculate load with fold expressions
        const auto block1Load = [&]<size_t... I>(std::index_sequence<I...>) {
            return (... + data.getDeliveredDemand(route1[i + I]));
        }(std::make_index_sequence<B1>{});
        const auto block2Load = [&]<size_t... I>(std::index_sequence<I...>) {
            return (... + data.getDeliveredDemand(route2[j + I]));
        }(std::make_index_sequence<B2>{});

        // Check capacity violations
        const auto r1Viol = std::max<int>(0, route1.load - block1Load + block2Load - data.vehicleCapacity);
        const auto r2Viol = std::max<int>(0, route2.load - block2Load + block1Load - data.vehicleCapacity);

        return CostViol(route1.costViol.cost + route2.costViol.cost + deltaCost, r1Viol + r2Viol);
    }

    /**
     * @brief Applies a block swap move between two routes
     *
     * Optimized implementation using compile-time evaluation:
     * 1. Swaps min(B1,B2) elements in-place with fold expressions
     * 2. Handles remaining elements if B1 != B2 with single insert/erase
     * 3. Uses if constexpr for efficient conditional compilation
     *
     * @param data Problem instance data
     * @param route1 First route to modify
     * @param route2 Second route to modify
     * @param i Position in route1
     * @param j Position in route2
     */
    template <typename V>
    void apply(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j) {
        constexpr std::size_t common_size = std::min(B1, B2);

        // First swap common elements in-place
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (..., std::swap(route1[i + I], route2[j + I]));
        }(std::make_index_sequence<common_size>{});

        // Handle remaining elements if blocks have different sizes
        if constexpr (B1 > B2) {
            // Move remaining elements from route1 to route2
            const auto first = route1.begin() + i + B2;
            const auto last = route1.begin() + i + B1;
            route2.insert(route2.begin() + j + B2, first, last);
            route1.erase(first, last);
        } else if constexpr (B2 > B1) {
            // Move remaining elements from route2 to route1
            const auto first = route2.begin() + j + B1;
            const auto last = route2.begin() + j + B2;
            route1.insert(route1.begin() + i + B1, first, last);
            route2.erase(first, last);
        }

        // Update route statistics
        route1.syncStats(data);
        route2.syncStats(data);
    }

    bool explore(const EchelonData& data, Route<FeVertex>& route1, Route<FeVertex>& route2) override {
        return explore<FeVertex>(data, route1, route2);
    }
    bool explore(const EchelonData& data, Route<int>& route1, Route<int>& route2) override {
        return explore<int>(data, route1, route2);
    }
};
