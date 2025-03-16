#pragma once

#include <algorithm>
#include <vector>

#include "IntraNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"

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
     * @param route Route to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, Route<V>& route) {
        // Skip if route is too small for blocks
        if (route.size() < B1 + B2) {
            return false;
        }

        // First try blocks of size B1 swapping with blocks of size B2 after them
        for (size_t i = 0; i + B1 <= route.size() - B2; i++) {
            for (size_t j = i + B1; j + B2 <= route.size(); j++) {
                if (this->evaluate<B1, B2>(data, route, i, j)) {
                    this->apply<B1, B2>(data, route, i, j);
                    return true;
                }
            }
        }

        // If B1 != B2, also try blocks of size B2 swapping with blocks of size B1 after them
        if constexpr (B1 != B2) {
            for (size_t i = 0; i + B2 <= route.size() - B1; i++) {
                for (size_t j = i + B2; j + B1 <= route.size(); j++) {
                    // Note: we swap the order of blocks in evaluate and apply
                    if (this->evaluate<B2, B1>(data, route, i, j)) {
                        this->apply<B2, B1>(data, route, i, j);
                        return true;
                    }
                }
            }
        }

        return false;
    }

    /**
     * @brief Evaluates a block swap move within a route
     */
    template <std::size_t Block1, std::size_t Block2, typename V>
    inline bool evaluate(const EchelonData& data, Route<V>& route, int i, int j) {
        // Cache endpoints for efficient access
        const auto b1Prev = route.getPrevId(i);
        const auto b1Next = route.getNextId(i + Block1 - 1);
        const auto b1First = route[i];
        const auto b1Last = route[i + Block1 - 1];
        const auto b2Prev = route.getPrevId(j);
        const auto b2Next = route.getNextId(j + Block2 - 1);
        const auto b2First = route[j];
        const auto b2Last = route[j + Block2 - 1];

        int deltaCost;
        if (i + Block1 != j) {  // Non-adjacent blocks
            const auto oldDist = data.distance(b1Prev, b1First) + data.distance(b1Last, b1Next) +
                                 data.distance(b2Prev, b2First) + data.distance(b2Last, b2Next);
            const auto newDist = data.distance(b1Prev, b2First) + data.distance(b2Last, b1Next) +
                                 data.distance(b2Prev, b1First) + data.distance(b1Last, b2Next);
            deltaCost = newDist - oldDist;

        } else {  // Special case for adjacent blocks
            const auto oldDist =
                data.distance(b1Prev, b1First) + data.distance(b1Last, b2First) + data.distance(b2Last, b2Next);
            const auto newDist =
                data.distance(b1Prev, b2First) + data.distance(b2Last, b1First) + data.distance(b1Last, b2Next);
            deltaCost = newDist - oldDist;
        }

        const auto newCostViol = CostViol(route.costViol.cost + deltaCost, route.costViol.violation);
        return newCostViol < route.costViol;
    }

    /**
     * @brief Applies a block swap move within a route
     */
    template <std::size_t Block1, std::size_t Block2, typename V>
    inline void apply(const EchelonData& data, Route<V>& route, int i, int j) {
        // First swap common elements in-place using fold expressions
        constexpr std::size_t common_size = std::min(Block1, Block2);
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (..., std::swap(route[i + I], route[j + I]));
        }(std::make_index_sequence<common_size>{});

        if constexpr (Block1 > Block2) {  // Move extra elements from Block1 to Block2
            const auto first = route.begin() + i + common_size;
            const auto middle = route.begin() + i + Block1;
            const auto last = route.begin() + j + common_size;
            std::rotate(first, middle, last);    // Move extra elements left
        } else if constexpr (Block2 > Block1) {  // Move extra elements from Block2 to Block1
            const auto first = route.begin() + j + common_size;
            const auto middle = route.begin() + j + Block2;
            const auto last = route.begin() + i + common_size;
            std::rotate(last, first, middle);  // Move extra elements right
        }

        route.syncStats(data);
    }

    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r_index) override {
        return explore<int>(data, sol[r_index]);
    }
    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r_index) override {
        return explore<FeVertex>(data, sol[r_index]);
    };
};
