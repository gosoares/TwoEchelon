#pragma once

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

#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

#include "InterNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "util/RNG.h"

template <std::size_t B1 = 1, std::size_t B2 = 1>
struct InterSwapNeigh : public InterNeighborhood {
    static_assert(B1 > 0 && B2 > 0, "Block sizes must be greater than zero");

    /**
     * @brief Constructs the neighborhood with a random number generator
     * @param rng Random number generator used to shuffle route pairs
     */
    InterSwapNeigh(RNG& rng)
        : rng(rng) {}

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
    inline bool explore(EchelonSolution<V>& sol, const EchelonData& data);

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
     * @return true if move improves solution cost or reduces violations
     */
    template <typename V>
    inline bool evaluate(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j);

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
    void apply(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j);

    bool explore(EchelonSolution<FeVertex>& sol, const EchelonData& data) { return explore<FeVertex>(sol, data); }
    bool explore(EchelonSolution<int>& sol, const EchelonData& data) { return explore<int>(sol, data); }

   private:
    RNG& rng;
};

template <std::size_t B1, std::size_t B2>
template <typename V>
bool InterSwapNeigh<B1, B2>::explore(EchelonSolution<V>& sol, const EchelonData& data) {
    this->rng.shuffle(sol.routePairs.begin(), sol.routePairs.end());
    for (const auto& [r1, r2] : sol.routePairs) {
        auto& route1 = sol.routes[r1];
        auto& route2 = sol.routes[r2];
        // evaluate swap move for each valid block position in the routes
        for (size_t i = 0; i + B1 <= route1.size(); i++) {
            for (size_t j = 0; j + B2 <= route2.size(); j++) {
                if (this->evaluate(data, route1, route2, i, j)) {
                    this->apply(data, route1, route2, i, j);
                    return true;
                }
            }
        }

        if constexpr (B1 != B2) {
            // If B1 != B2, we need to check the reverse order as well
            for (size_t j = 0; j + B1 <= route2.size(); j++) {
                for (size_t i = 0; i + B2 <= route1.size(); i++) {
                    if (this->evaluate(data, route2, route1, j, i)) {
                        this->apply(data, route2, route1, j, i);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

template <std::size_t B1, std::size_t B2>
template <typename V>
bool InterSwapNeigh<B1, B2>::evaluate(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j) {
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

    // Initialize loads with current route loads
    auto r1Load = route1.load;
    auto r2Load = route2.load;

    // Update loads with fold expressions
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (..., (r1Load -= data.getDeliveredDemand(route1[i + I])));  // Remove block1 from route1
        (..., (r2Load += data.getDeliveredDemand(route1[i + I])));  // Add block1 to route2
    }(std::make_index_sequence<B1>{});

    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (..., (r1Load += data.getDeliveredDemand(route2[j + I])));  // Add block2 to route1
        (..., (r2Load -= data.getDeliveredDemand(route2[j + I])));  // Remove block2 from route2
    }(std::make_index_sequence<B2>{});

    // Check capacity violations
    const auto r1Viol = std::max<int>(0, r1Load - data.vehicleCapacity);
    const auto r2Viol = std::max<int>(0, r2Load - data.vehicleCapacity);

    const auto newCostViol = CostViol(route1.costViol.cost + route2.costViol.cost + deltaCost, r1Viol + r2Viol);

    return newCostViol < (route1.costViol + route2.costViol);
}

template <std::size_t B1, std::size_t B2>
template <typename V>
void InterSwapNeigh<B1, B2>::apply(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j) {
    constexpr std::size_t common_size = std::min(B1, B2);

    // First swap common elements in-place
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (..., std::swap(route1[i + I], route2[j + I]));
    }(std::make_index_sequence<common_size>{});

    // Handle remaining elements if blocks have different sizes
    if constexpr (B1 > B2) {
        // Move remaining elements from route1 to route2
        const auto first = route1.vertices.begin() + i + B2;
        const auto last = route1.vertices.begin() + i + B1;
        route2.vertices.insert(route2.vertices.begin() + j + B2, first, last);
        route1.vertices.erase(first, last);
    } else if constexpr (B2 > B1) {
        // Move remaining elements from route2 to route1
        const auto first = route2.vertices.begin() + j + B1;
        const auto last = route2.vertices.begin() + j + B2;
        route1.vertices.insert(route1.vertices.begin() + i + B1, first, last);
        route2.vertices.erase(first, last);
    }

    // Update route statistics
    route1.syncStats(data);
    route2.syncStats(data);
}
