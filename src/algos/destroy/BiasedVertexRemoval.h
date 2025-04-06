#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "algos/SearchContext.h"  // Include SearchContext
#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/RNG.h"

/**
 * @brief Destroy algorithm that removes nodes based on their removal cost impact
 *
 * For each customer j located between nodes i and k, calculates the removal cost:
 * δj = cik - (cij + cjk), where cij is the travel cost between nodes i and j.
 * Due to triangular inequality, δj is always non-positive (removing a vertex never
 * decreases total distance).
 *
 * The probability of selecting a node for removal is proportional to -δj
 * (the smaller the increase in total distance, the more likely to be selected).
 * A random percentage of customers from [0, maxPercentage] is removed.
 */
struct BiasedVertexRemoval : public DestroyAlgo {
    RNG& rng;              ///< Random number generator
    double maxPercentage;  ///< Maximum percentage of nodes to remove [0,1]

    /**
     * @brief Construct a new Biased Node Removal algorithm
     *
     * @param rng Random number generator to use
     * @param maxPercentage Maximum percentage of nodes that can be removed [0,1]
     */
    BiasedVertexRemoval(RNG& rng, double maxPercentage)
        : rng(rng)
        , maxPercentage(maxPercentage) {
        if (maxPercentage <= 0.0 || maxPercentage > 1.0) {
            throw std::invalid_argument("maxPercentage must be between 0 and 1");
        }
    }

    /**
     * @brief Template implementation for both echelon types
     */
    template <typename V>
    std::vector<V> destroy(const EchelonData& data, EchelonSolution<V>& solution) {
        std::vector<V> removedVertices;
        if (solution.empty()) return removedVertices;

        // 1. Calculate number of vertices to remove
        const int maxToRemove = static_cast<int>(std::ceil(data.nbDestinations * maxPercentage));
        const int numToRemove = rng.getRandomInt(1, maxToRemove);

        // 2. Calculate removal costs for all vertices
        std::vector<double> removalWeights;
        std::vector<V> candidateVertices;

        for (const auto& route : solution) {
            for (size_t pos = 0; pos < route.size(); pos++) {
                const auto prevId = route.getPrevId(pos);
                const auto nextId = route.getNextId(pos);

                const double gain = std::max(
                    0.0,
                    data.distance(prevId, route[pos]) + data.distance(route[pos], nextId) -
                        data.distance(prevId, nextId)
                );

                removalWeights.push_back(gain);
                candidateVertices.push_back(route[pos]);
            }
        }

        if (candidateVertices.empty()) return removedVertices;

        // 3. Select and remove vertices based on costs
        while (!candidateVertices.empty() && removedVertices.size() < numToRemove) {
            // Select vertex based on weights
            const int selectedIdx = rng.getWeightedIndex(removalWeights);
            const auto selectedVertex = candidateVertices[selectedIdx];

            // Remove vertex from solution
            for (auto& route : solution) {
                auto it = std::find_if(route.begin(), route.end(), [&](const auto& v) {
                    return VertexTraits<V>::id(v) == VertexTraits<V>::id(selectedVertex);
                });
                if (it != route.end()) {
                    removedVertices.push_back(*it);
                    route.erase(it);
                    break;
                }
            }

            // Remove from candidates
            candidateVertices.erase(candidateVertices.begin() + selectedIdx);
            removalWeights.erase(removalWeights.begin() + selectedIdx);
        }

        // 4. Clean up empty routes
        solution.erase(
            std::remove_if(solution.begin(), solution.end(), [](const auto& route) { return route.empty(); }),
            solution.end()
        );

        return removedVertices;
    }

    /**
     * @brief Destroy method for first echelon solutions
     */
    std::vector<FeVertex> destroy(
        const EchelonData& data, SearchContext&, EchelonSolution<FeVertex>& solution
    ) override {
        return destroy<FeVertex>(data, solution);
    }

    /**
     * @brief Destroy method for second echelon solutions
     */
    std::vector<int> destroy(const EchelonData& data, SearchContext&, EchelonSolution<int>& solution) override {
        return destroy<int>(data, solution);
    }
};
