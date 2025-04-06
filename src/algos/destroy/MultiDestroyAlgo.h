#pragma once

#include <functional>
#include <iterator>
#include <vector>

#include "algos/SearchContext.h"
#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/Solution.h"
#include "data/Vertex.h"

/**
 * @brief A destroy algorithm that applies multiple destroy algorithms in sequence
 *
 * This algorithm contains multiple destroy algorithms and applies them in order.
 * When destroying a solution, it:
 * 1. Applies the first destroy algorithm
 * 2. Takes its output vertices and continues with the partially destroyed solution
 * 3. Applies the next destroy algorithm
 * 4. Continues until all algorithms have been applied
 * 5. Returns all removed vertices combined
 *
 * For example, if we have:
 * - Algorithm 1: removes 2 random vertices
 * - Algorithm 2: removes 3 related vertices
 * Then the MultiDestroyAlgo will:
 * 1. Remove 2 random vertices using Algorithm 1
 * 2. Remove 3 related vertices using Algorithm 2
 * 3. Return all 5 removed vertices
 */
struct MultiDestroyAlgo : public DestroyAlgo {
    std::vector<std::reference_wrapper<DestroyAlgo>> algorithms;

    /**
     * @brief Construct a new Multi Destroy Algorithm
     *
     * @param algorithms Vector of references to destroy algorithms to be applied in sequence
     */
    explicit MultiDestroyAlgo(std::vector<std::reference_wrapper<DestroyAlgo>> algorithms)
        : algorithms(std::move(algorithms)) {}

   private:
    /**
     * @brief Template implementation for both echelon types
     */
    template <typename V>
    std::vector<V> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<V>& solution) {
        std::vector<V> removedVertices;
        // Estimate required capacity, though exact count is unknown
        removedVertices.reserve(data.nbDestinations * 0.7);

        // Apply each algorithm in sequence
        for (DestroyAlgo& algo : algorithms) {
            auto newlyRemoved = algo.destroy(data, context, solution);
            removedVertices.insert(
                removedVertices.end(),
                std::make_move_iterator(newlyRemoved.begin()),
                std::make_move_iterator(newlyRemoved.end())
            );
        }

        return removedVertices;
    }

   public:
    /**
     * @brief Applies multiple destroy algorithms in sequence to a first echelon solution
     *
     * @param data The echelon data
     * @param context Current search context
     * @param solution The first echelon solution to be destroyed
     * @return std::vector<FeVertex> All vertices removed from the solution
     */
    std::vector<FeVertex> destroy(
        const EchelonData& data, SearchContext& context, EchelonSolution<FeVertex>& solution
    ) override {
        return destroy<FeVertex>(data, context, solution);
    }

    /**
     * @brief Applies multiple destroy algorithms in sequence to a second echelon solution
     *
     * @param data The echelon data
     * @param context Current search context
     * @param solution The second echelon solution to be destroyed
     * @return std::vector<int> All vertices removed from the solution
     */
    std::vector<int> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution) override {
        return destroy<int>(data, context, solution);
    }
};
